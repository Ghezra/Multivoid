// coop/creatures/hunt_target.cpp -- see coop/creatures/hunt_target.h.

#include "coop/creatures/hunt_target.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/creatures/erie_hunt_sync.h"
#include "coop/creatures/nisse_sync.h"
#include "coop/creatures/scout_target.h"
#include "coop/creatures/served_player.h"
#include "coop/element/registry.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"
#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/core/game_thread.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_component.h"

#include <cmath>
#include <initializer_list>
#include <cwchar>
#include <unordered_map>
#include <vector>

namespace coop::hunt_target {
namespace {

namespace N  = coop::net;
namespace R  = ue_wrap::reflection;
namespace SP = coop::served_player;

// The hunters, each with the player-0 reads its graph makes. Krampus reads two: GetPlayerPawn(0) for its chase and its
// fireballs' aim, and lib.getMainPlayer for the player its attack radius stabs (`stabplayer`); both answer the one it hunts,
// or its stab lands on the host wherever the host stands (Ghezra/Multivoid issue 81).
struct Hunter {
    const wchar_t* cls;
    uint8_t seams;
    const wchar_t* holdFlag = nullptr;   // a bool of the hunter's that, while set, keeps the player it has
    const wchar_t* fromComp = nullptr;   // a component of the hunter's whose place the nearest is measured from, not its own
    SP::PickFn pick = nullptr;           // a choice of the hunter's own, in place of Pick
};
constexpr Hunter kHunters[] = {
    // Krampus's camera read is its morning despawn: gone once GetPlayerCameraManager(0) is 50 m off and it is unseen.
    {L"npc_krampus_C", static_cast<uint8_t>(SP::kPlayerPawn | SP::kMainPlayer | SP::kPlayerCamera)},
    {L"superHolyShitAngryBunny_C", SP::kPlayerPawn},
    {L"waspSwarm_C", SP::kPlayerCharacter},
    // The Furfur (wendussy_C) is not one: it haunts one player, chosen by coop/creatures/furfur_haunt.
    // The hunting Ariral (the arirFollower event's): its getTarget is GetPlayerPawn(0) unless a specificTarget is set, and its
    // playerspd matches GetPlayerCharacter(0)'s speed. Served the host alone, it walked off to the host after a client fed it,
    // where in single player it stays with the player.
    {L"npc_arirFollower_C", SP::kPlayerPawn},
    // The rock thrower throws each few seconds while GetPlayerPawn(0) stands in its box: served the host alone, a client in
    // its box drew no rocks. Served the nearest living player, the one in its box.
    {L"rockThrower_C", SP::kPlayerPawn},
    // A woken wasp nest mints a swarm each few seconds while GetPlayerCharacter(0) stands within 50 m of it: served the host
    // alone, a client by the nest drew no swarm. Served the nearest living player, the one beside it.
    {L"prop_waspnest_C", SP::kPlayerCharacter},
    // A goose plush's hundred Rufus walk to GetPlayerCameraManager(0), grab a player within 1.5 m in clear view of that
    // camera, and hold, bleed and hurt lib.getMainPlayer, at GetPlayerCharacter(0), until it reads dead. Served the host
    // alone, a Rufus by a client walked to the host and its grab held and hurt the host wherever the host stood. Served
    // the nearest living player, it walks to and grabs the one beside it; its tick's GetPlayerPawn(0), which only shows its
    // screen overlay by the host's distance, stays the host's.
    // While its `grabb` is set it keeps the player it holds, dead or not: the grab ends only when that player reads dead,
    // and its tick pulls getMainPlayer into its arms for as long as `grabb` stays set, so a switch would pull and hurt another.
    {L"rufus_C", static_cast<uint8_t>(SP::kPlayerCamera | SP::kPlayerCharacter | SP::kMainPlayer), L"grabb"},
    // An angry Killer Birch steps toward GetPlayerPawn(0) while time runs fast (a sleep) and its step spot is unseen: served
    // the host alone, it walked to the host while a client slept by it. Served the nearest living player.
    {L"birch_C", SP::kPlayerPawn},
    // The dead deer's night stalker walks to GetPlayerCameraManager(0), strikes when GetPlayerCharacter(0) is near, and
    // hurts and punches lib.getMainPlayer: served the host alone, one by a client walked to the host and struck the host
    // wherever the host stood. Served the nearest living player, it stalks and strikes the one beside it.
    {L"deer_ded_C", static_cast<uint8_t>(SP::kPlayerCamera | SP::kPlayerCharacter | SP::kMainPlayer)},
    // The cave Antibreather wanders about GetPlayerPawn(0) and sets its event by GetPlayerCameraManager(0)'s distance; its
    // spawner mints it out of that camera's sight and ends it once GetPlayerPawn(0) is 50 m from the spawner and 25 m from
    // it. Served the host alone, one by a client ended within seconds. Served the nearest player, it stays while one is near.
    {L"antibreather_C", static_cast<uint8_t>(SP::kPlayerPawn | SP::kPlayerCamera)},
    {L"antibreatherSPawner_C", static_cast<uint8_t>(SP::kPlayerPawn | SP::kPlayerCamera)},
    // The Erie zone eats a buried garbage bag while GetPlayerPawn(0) stands within 10 m, its rise facing
    // GetPlayerCameraManager(0) (coop/creatures/erie_hunt_sync). Served the host alone, a client by the zone woke nothing.
    {L"erieZone_C", static_cast<uint8_t>(SP::kPlayerPawn | SP::kPlayerCamera)},
    // The angry flesh's trail grows toward GetPlayerPawn(0) and its kill punches lib.getMainPlayer; its camera read is the
    // host's own dizziness and stays the host's (coop/creatures/erie_hunt_sync).
    {L"npc_angryErieFlesh_C", static_cast<uint8_t>(SP::kPlayerPawn | SP::kMainPlayer)},
    // A Nisse ends itself each 10 s once GetPlayerCameraManager(0) is 10 m off: served the host alone, the Nisse of a client's
    // tree ended within seconds of their birth. Served the nearest player, they stay while one is near (coop/creatures/nisse_sync).
    {L"tomtenisse_C", SP::kPlayerCamera},
    // A radar blip of the lantern prank ends itself, every 2 to 5 s, once GetPlayerCameraManager(0) is within 100 m: served the
    // host alone, a client who walked up to one never ended it. Served the nearest player, it ends for whoever comes.
    {L"fakeRadarWalker_C", SP::kPlayerCamera},
    // The trashBase event's Ariral (arirTrasher_C, minted at the world's origin) throws the props in its `box`, the base,
    // each second while GetPlayerPawn(0) stands 50 m or more from that box: served the host alone, it wrecked the base while
    // a client stood in it. Served the player nearest its box, it waits while anyone is at the base.
    {L"arirTrasher_C", SP::kPlayerPawn, nullptr, L"box"},
    // A Rozital scout chases GetPlayerPawn(0) and tests its camera for open sky; once it chases it keeps its player.
    {L"tentacleBall_C", static_cast<uint8_t>(SP::kPlayerPawn | SP::kPlayerCamera), nullptr, nullptr, &coop::scout_target::Pick},
};
// [dev] the hunt probe's red (config_registry_rows_dev.inc): Krampus is served through GetPlayerPawn(0) alone.
bool StabOff() {
    static const bool s = coop::config::ResolveFlag(coop::config_registry::rows::hunt_stab_off);
    return s;
}
// [dev] the feedstay probe's red: the hunting Ariral is not served.
bool ArirOff() {
    static const bool s = coop::config::ResolveFlag(coop::config_registry::rows::hunt_arir_off);
    return s;
}
// [dev] the nesthunt probe's red: the wasp nest is not served.
bool NestOff() {
    static const bool s = coop::config::ResolveFlag(coop::config_registry::rows::hunt_nest_off);
    return s;
}
// [dev] the rufusgrab probe's red: the Rufus are not served.
bool RufusOff() {
    static const bool s = coop::config::ResolveFlag(coop::config_registry::rows::rufus_hunt_off);
    return s;
}
// [dev] the birchgaze probe's red: the Killer Birch is not served.
bool BirchOff() {
    static const bool s = coop::config::ResolveFlag(coop::config_registry::rows::birch_gaze_off);
    return s;
}
// [dev] the deerhunt probe's red: the dead deer's stalker is not served.
bool DeerOff() {
    static const bool s = coop::config::ResolveFlag(coop::config_registry::rows::hunt_deer_off);
    return s;
}
// [dev] the hunt5 probe's red: the Antibreather and its spawner are not served, nor Krampus's camera read.
bool MoreOff() {
    static const bool s = coop::config::ResolveFlag(coop::config_registry::rows::hunt_more_off);
    return s;
}
// [dev] the rockthrow probe's red: the rock thrower is not served.
// [dev] the p5 probe's red: the trashBase Ariral is not served.
bool TrasherOff() {
    static const bool s = coop::config::ResolveFlag(coop::config_registry::rows::trasher_hunt_off);
    return s;
}
bool RockOff() {
    static const bool s = coop::config::ResolveFlag(coop::config_registry::rows::hunt_rock_off);
    return s;
}
// The choice is made as the hunter reads the player (served_player's ServePicked), so nothing runs for one that reads none; the
// hunters are met at their birth, by the object index's own events.
constexpr float kSwitchCm = 300.f;   // a new target must be this much nearer than the one it has

N::Session* g_session = nullptr;
uint32_t g_switches = 0;
bool g_listening = false;
bool g_met = false;   // the hunters that stood when this link came up are enrolled
struct Born {
    void* actor;
    R::SlotId idx;
    const Hunter* h;
};
std::vector<Born> g_born;                                // born since the last tick, or their seam not ready yet
std::unordered_map<void*, const Hunter*> g_hunterOf;     // each listed class that is a hunter's or a child of one

// Whether `hunter`'s bool `flag` is set.
bool Holding(void* hunter, const wchar_t* flag) {
    int32_t off = -1;
    uint8_t mask = 0;
    return R::FindBoolProperty(R::ClassOf(hunter), flag, off, mask) && (static_cast<const uint8_t*>(hunter)[off] & mask) != 0;
}

bool Distance2(void* body, const ue_wrap::FVector& at, float& out) {
    ue_wrap::FVector p{};
    if (!body || !ue_wrap::engine::TryGetActorLocation(body, p)) return false;
    const float dx = p.X - at.X, dy = p.Y - at.Y, dz = p.Z - at.Z;
    out = dx * dx + dy * dy + dz * dz;
    return true;
}

// Slot `slot`'s body while its player lives: the host's own player for 0, else a puppet with a body and a pose. A dead
// player's is none, so a hunter whose target died turns to the nearest living one at once.
void* BodyOf(uint8_t slot) {
    auto& reg = coop::players::Registry::Get();
    if (!reg.SlotAlive(slot)) return nullptr;
    if (slot == 0) return reg.Local();
    coop::RemotePlayer* const rp = reg.Puppet(slot);
    return rp && rp->valid() && rp->HasPose() ? rp->GetActor() : nullptr;
}

// The slot a hunter is served after this read: `had` kept unless a living player stands more than kSwitchCm nearer, and
// replaced by the nearest living one when `had` no longer reads (dead, gone, bodiless). `d2[slot]` is that player's squared
// distance, negative for one that does not count. A pure function: its boot selftest is Selftest.
uint8_t Choose(uint8_t had, const float (&d2)[N::kMaxPeers]) {
    const float hadD = had < N::kMaxPeers && d2[had] >= 0.f ? d2[had] : 3.4e38f;
    uint8_t want = had;
    float wantD = hadD;
    for (uint8_t slot = 0; slot < N::kMaxPeers; ++slot) {
        const float d = d2[slot];
        if (slot == had || d < 0.f) continue;
        if (d < wantD && (hadD >= 3.3e38f || std::sqrt(hadD) - std::sqrt(d) > kSwitchCm)) {
            want = slot;
            wantD = d;
        }
    }
    return want;
}

// Boot selftest of Choose, once a process on the host; a failure is said and the lane runs on.
void Selftest() {
    int fails = 0, checks = 0;
    auto check = [&](bool ok, const char* what) {
        ++checks;
        if (!ok) {
            ++fails;
            UE_LOGE("hunt_target selftest: FAIL -- %s", what);
        }
    };
    auto row = [](std::initializer_list<float> v) {
        float d2[N::kMaxPeers];
        for (float& x : d2) x = -1.f;
        uint8_t i = 0;
        for (float x : v) d2[i++] = x < 0.f ? -1.f : x * x;
        return std::vector<float>(d2, d2 + N::kMaxPeers);
    };
    auto choose = [](uint8_t had, const std::vector<float>& v) {
        float d2[N::kMaxPeers];
        for (size_t i = 0; i < N::kMaxPeers; ++i) d2[i] = v[i];
        return Choose(had, d2);
    };
    check(choose(1, row({2000.f, 500.f, 450.f})) == 1, "a target is kept while another stands less than 3 m nearer");
    check(choose(1, row({2000.f, 900.f, 400.f})) == 2, "a target is left for a player more than 3 m nearer");
    check(choose(1, row({2000.f, -1.f, 600.f})) == 2, "a dead target is left for the nearest living player at once");
    check(choose(0, row({-1.f, 300.f, 900.f})) == 1, "a dead host is left for the nearest living client");
    check(choose(1, row({-1.f, -1.f, -1.f})) == 1, "with nobody living the served slot is left as it is");
    UE_LOGI("hunt_target selftest: %s (%d checks)", fails ? "FAIL" : "ALL PASS", checks);
}

const Hunter* HunterOfClass(void* cls) {
    const Hunter* h = nullptr;
    for (void* c = cls; c && !h; c = R::SuperStructOf(c))
        for (const Hunter& k : kHunters)
            if (R::NameEquals(R::NameOf(c), k.cls)) h = &k;
    return h;
}

// [dev] The rows a probe's red takes out, and the lanes switched off.
// [dev] the radar blip drill's red: a blip's near check reads the host's camera alone.
bool BlipOff() {
    static const bool s = coop::config::ResolveEnum(coop::config_registry::rows::week3_red) == "blip_host_near";
    return s;
}
bool Off(const Hunter& h) {
    const auto is = [&](const wchar_t* cls) { return std::wcscmp(h.cls, cls) == 0; };
    return (ArirOff() && is(L"npc_arirFollower_C")) || (RockOff() && is(L"rockThrower_C")) ||
           (TrasherOff() && is(L"arirTrasher_C")) || (NestOff() && is(L"prop_waspnest_C")) || (RufusOff() && is(L"rufus_C")) ||
           (BirchOff() && is(L"birch_C")) || (BlipOff() && is(L"fakeRadarWalker_C")) || (DeerOff() && is(L"deer_ded_C")) ||
           (MoreOff() && (is(L"antibreather_C") || is(L"antibreatherSPawner_C"))) ||
           (!coop::scout_target::Active() && is(L"tentacleBall_C")) ||
           (!coop::nisse_sync::LookActive() && is(coop::nisse_sync::kNisseClass)) ||
           (!coop::erie_hunt_sync::Active() && (is(L"erieZone_C") || is(coop::erie_hunt_sync::kAngerClass)));
}

uint8_t SeamsOf(const Hunter& h) {
    uint8_t seams = StabOff() ? static_cast<uint8_t>(h.seams & ~SP::kMainPlayer) : h.seams;
    if (MoreOff() && std::wcscmp(h.cls, L"npc_krampus_C") == 0) seams = static_cast<uint8_t>(seams & ~SP::kPlayerCamera);
    return seams;
}

// The slot hunter `a` hunts, picked inside its own read of the player (served_player::PickFn).
uint8_t Pick(void* a, uint8_t had) {
    void* const cls = R::ClassOf(a);
    const auto it = g_hunterOf.find(cls);
    const Hunter* const h = it != g_hunterOf.end() ? it->second : HunterOfClass(cls);
    ue_wrap::FVector at{};
    if (!h || !ue_wrap::engine::TryGetActorLocation(a, at)) return had;
    if (h->fromComp) {
        const int32_t off = R::FindPropertyOffset(cls, h->fromComp);
        void* const comp = off >= 0 ? *reinterpret_cast<void**>(static_cast<uint8_t*>(a) + off) : nullptr;
        if (!comp || !R::IsLive(comp) || !ue_wrap::engine::TryGetComponentLocation(comp, at)) return had;
    }
    // An Ariral with no element is the host's own (the treehouse's slapper), which no guest sees: it stays the host's.
    if (had == 0 && std::wcscmp(h->cls, L"npc_arirFollower_C") == 0 &&
        coop::element::Registry::Get().EidForActor(a) == coop::element::kInvalidId)
        return had;
    if (h->holdFlag && had != 0 && Holding(a, h->holdFlag)) return had;
    float d2[N::kMaxPeers];
    for (uint8_t slot = 0; slot < N::kMaxPeers; ++slot)
        if (!Distance2(BodyOf(slot), at, d2[slot])) d2[slot] = -1.f;
    const uint8_t want = Choose(had, d2);
    if (want == had) return had;
    ++g_switches;
    if (std::wcscmp(h->cls, coop::erie_hunt_sync::kAngerClass) == 0) {
        ue_wrap::CachedObjRef flesh;
        flesh.Set(a);   // its walk is stopped, which a read may not do
        ue_wrap::game_thread::Post([flesh, want]() mutable {
            if (void* const f = flesh.Get()) coop::erie_hunt_sync::OnAngerServed(f, want);
        });
    }
    UE_LOGI("hunt_target: HOST %ls hunts %s%u", h->cls, want ? "slot " : "the host ", static_cast<unsigned>(want));
    return want;
}

bool Linked() { return g_session && g_session->running() && g_session->connected() && g_session->role() == N::Role::Host; }

void OnClassAppeared(void*, void* cls, void*) {
    if (const Hunter* const h = HunterOfClass(cls)) g_hunterOf[cls] = h;
}
void OnClassUnlisted(void*, void* cls, uint64_t) { g_hunterOf.erase(cls); }
void OnCreated(void*, void* obj, void* cls, int32_t) {
    if (!g_met || g_hunterOf.empty()) return;
    const auto it = g_hunterOf.find(cls);
    if (it != g_hunterOf.end()) g_born.push_back({obj, R::SlotOf(obj), it->second});
}

void MeetStanding() {
    for (const auto& [cls, h] : g_hunterOf)
        ue_wrap::object_index::ForEachInstance(
            cls, [](void* ctx, void* o, int32_t) { g_born.push_back({o, R::SlotOf(o), static_cast<const Hunter*>(ctx)}); },
            const_cast<Hunter*>(h));
}

void EnrolBorn() {
    std::vector<Born> wait;
    for (const Born& b : g_born) {
        if (!R::IsLiveAt(b.actor, b.idx) || R::NameStartsWith(R::NameOf(b.actor), L"Default__") || Off(*b.h)) continue;
        const uint8_t seams = SeamsOf(*b.h);
        if (SP::ServePicked(b.actor, b.h->pick ? b.h->pick : &Pick, seams)) continue;
        if (!SP::SeamsReady(seams) && !SP::SeamsRefused(seams)) wait.push_back(b);
    }
    g_born.swap(wait);
}

}  // namespace

void Install(N::Session* session) {
    g_session = session;
    static bool s_tested = false;
    if (!s_tested && session && session->role() == N::Role::Host) {
        s_tested = true;
        Selftest();
    }
}

void Tick() {
    if (!Linked()) {
        if (!g_met) return;
        g_met = false;
        g_born.clear();
        SP::UnservePicked();
        return;
    }
    if (!g_met && ue_wrap::object_index::IsSeeded()) {
        if (!g_listening)
            g_listening = ue_wrap::object_index::AddListener(ue_wrap::object_index::Listener{
                nullptr, &OnCreated, nullptr, &OnClassAppeared, nullptr, nullptr, &OnClassUnlisted});
        if (!g_listening) return;
        g_met = true;
        MeetStanding();
    }
    if (!g_born.empty()) EnrolBorn();
}

void OnDisconnect() {
    if (g_switches) UE_LOGI("hunt_target: session end -- %u target switch(es)", g_switches);
    g_switches = 0;
    g_met = false;
    g_born.clear();
    SP::UnservePicked();
    g_session = nullptr;
}

}  // namespace coop::hunt_target
