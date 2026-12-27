// coop/dev/entity_probe_32.cpp -- the entity probe's krampusfire arm (coop/creatures/npc_world_enum's Krampus row) and its
// wispzap arm (coop/creatures/wisp_zap_sync), its fakelmaos arm, its snowman arm (coop/props/prop_act_snowman), its arirship arm, its
// fleshrain arm, its xmasgifts arm (the tree's gifts, coop/creatures/nisse_sync; game mode 5's Furfur, npc_world_enum) and
// its madness arm (coop/world/madness_sync).

#include "entity_probe_detail.h"   // co-located private header
#include "coop/config/config.h"
#include "coop/creatures/nisse_sync.h"
#include "coop/creatures/served_player.h"
#include "coop/creatures/wisp_zap_sync.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/puppet_drive.h"
#include "coop/session/teleport_client.h"
#include "coop/world/flesh_rain_sync.h"
#include "coop/world/madness_sync.h"
#include "ue_wrap/actors/wisp_zap.h"
#include "ue_wrap/devices/serverbox.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/trace.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_component.h"
#include "ue_wrap/engine/engine_pawn.h"
#include "ue_wrap/engine/engine_pose_follower.h"
#include "ue_wrap/world/flesh_rain.h"
#include "harness/screenshot.h"
#include "ue_wrap/world/world_singleton.h"

#include <cmath>
#include <cstdlib>
#include <string>
#include <cstdint>
#include <cstring>

namespace coop::dev::entity_probe::detail {

namespace E = ue_wrap::engine;
namespace R = ue_wrap::reflection;

// VOTVCOOP_ENTITY_PROBE=krampusfire: a Krampus's fireballs reach the clients. HOST, once slot 1's world is ready and
// t >= 60 s: slot 1 sent 25 m from the host; 6 s on, a Krampus 12 m from slot 1; 4 s on and each 6 s after, three times,
// its `fireball` event (the throw its chase makes at range). Every peer, each second (`[KFIRE]`): the fireballs it holds
// and the most it has seen at once. 34 s after the Krampus it ends. Fixed: each client holds the host's fireballs. Red
// (krampus_fireball_off): a client holds none.
bool KrampusFireMode() {
    return ArmIs("krampusfire");
}

namespace {

int Live(const wchar_t* cls) {
    int n = 0;
    for (void* o : R::FindObjectsByClass(cls))
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) ++n;
    return n;
}

}  // namespace

void KrampusFireStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static int s_did = 0, s_peak = 0, s_throws = 0;
    static uint64_t s_at = 0, s_next = 0, s_throwAt = 0;
    if (host && s_did == 0 && t >= 60000u && session.IsSlotWorldReady(1)) {
        s_did = 1;
        s_at = t;
        ue_wrap::FVector base{};
        E::TryGetActorLocation(me, base);
        UE_LOGI("[KFIRE] host: slot 1 sent 25 m away (ok=%d)",
                coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{base.X + 2500.f, base.Y, base.Z + 20.f},
                                                   ue_wrap::FRotator{}) ? 1 : 0);
    } else if (host && s_did == 1 && t >= s_at + 6000u) {
        s_did = 2;
        s_at = t;
        s_throwAt = t + 4000u;
        ue_wrap::FVector p1{};
        void* const pup = coop::puppet_drive::Puppet(1).GetActor();
        if (pup) E::TryGetActorLocation(pup, p1);
        UE_LOGI("[KFIRE] host: a Krampus 12 m from slot 1 (ok=%d)",
                SpawnStamped(L"npc_krampus_C", ue_wrap::FVector{p1.X + 1200.f, p1.Y, p1.Z + 20.f}) ? 1 : 0);
    } else if (host && s_did == 2 && s_throws < 3 && t >= s_throwAt) {
        ++s_throws;
        s_throwAt = t + 6000u;
        UE_LOGI("[KFIRE] host: the Krampus's fireball %d (ran=%d)", s_throws, RunOn(L"npc_krampus_C", L"fireball") ? 1 : 0);
    } else if (host && s_did == 2 && t >= s_at + 34000u) {
        s_did = 3;
        void* const k = First(L"npc_krampus_C");
        if (k) E::DestroyActor(k);
        UE_LOGI("[KFIRE] host: the Krampus ended");
        ArmDone();
    }
    if (t < 66000u || t < s_next) return;
    s_next = t + 1000u;
    const int n = Live(L"fireball_C");
    if (n > s_peak) s_peak = n;
    UE_LOGI("[KFIRE] slot %u t=%llu: fireballs %d (most at once %d), Krampus %d",
            static_cast<unsigned>(coop::players::Registry::Get().LocalPeerId()), static_cast<unsigned long long>(t / 1000u), n,
            s_peak, Live(L"npc_krampus_C"));
}

// VOTVCOOP_ENTITY_PROBE=krampustree: the Krampus a Christmas tree calls is seen by every player. HOST, once slot 1's world is
// ready and t >= 50 s: a tree beside it and the tree's own spawnKrampus (its birth 500 m up; before the 5th day that calls none,
// and one is spawned at such a place instead). Every peer, each 2 s (`[KTREE]`): its Krampus's place, its mesh's place from the
// actor's, whether actor and mesh are shown, and, each player turned to face him, the camera's angle
// off him and whether this peer's game drew him, and as a control another player's body, lately; six pictures while near. Its
// verdict: his mesh shows to his owner alone and his owner is this player (red on a client: krampus_owner_off). 70 s on it ends.
bool KrampusTreeMode() {
    return ArmIs("krampustree");
}

void KrampusTreeStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static int s_did = 0;
    static uint64_t s_at = 0, s_next = 0;
    ue_wrap::FVector mine{};
    E::TryGetActorLocation(me, mine);
    if (host && s_did == 0 && t >= 50000u && session.IsSlotWorldReady(1)) {
        s_did = 1;
        s_at = t;
        void* const tree = SpawnStamped(L"prop_xmastree_C", ue_wrap::FVector{mine.X + 200.f, mine.Y, mine.Z});
        const bool ran = tree && RunOn(L"prop_xmastree_C", L"spawnKrampus");
        const bool called = First(L"npc_krampus_C") != nullptr;
        const bool put = !called && SpawnStamped(L"npc_krampus_C", ue_wrap::FVector{mine.X + 1500.f, mine.Y, 50000.f});
        UE_LOGI("[KTREE] host: a tree (ok=%d), its spawnKrampus (ran=%d) called one %d; put one instead %d", tree ? 1 : 0, ran ? 1 : 0,
                called ? 1 : 0, put ? 1 : 0);
    } else if (host && s_did == 1 && t >= s_at + 70000u) {
        s_did = 2;
        if (void* const k = First(L"npc_krampus_C")) E::DestroyActor(k);
        UE_LOGI("[KTREE] host: the Krampus ended");
        ArmDone();
    }
    static uint64_t s_look = 0;
    if (t < s_look) return;
    s_look = t + 100u;
    void* const k = First(L"npc_krampus_C");
    if (!k) return;
    ue_wrap::FVector at{}, meshAt{};
    E::TryGetActorLocation(k, at);
    constexpr float kDeg = 57.29578f;
    const float lx = at.X - mine.X, ly = at.Y - mine.Y, lz = at.Z - mine.Z - 60.f;
    E::SetControlRotation(E::GetController(me), ue_wrap::FRotator{std::atan2(lz, std::hypot(lx, ly)) * kDeg, std::atan2(ly, lx) * kDeg, 0.f});
    if (t < s_next) return;
    s_next = t + 2000u;
    const int n = Live(L"npc_krampus_C");
    const int32_t mo = R::FindPropertyOffset(R::ClassOf(k), L"Mesh");
    void* const mesh = mo >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(k) + mo) : nullptr;
    if (mesh) E::TryGetComponentLocation(mesh, meshAt);
    int32_t ho = -1;
    uint8_t hm = 0;
    const int hidden = R::FindBoolProperty(R::ClassOf(k), L"bHidden", ho, hm) ? ((static_cast<const uint8_t*>(k)[ho] & hm) ? 1 : 0) : -1;
    bool seen = false, other = false;
    const bool asked = E::WasRecentlyRendered(k, 0.5f, seen);
    float otherM = -1.f;
    for (uint8_t s = 0; s < 3 && !other; ++s) {
        void* const body = coop::puppet_drive::Puppet(s).GetActor();
        ue_wrap::FVector b{};
        if (!body || body == me || !E::TryGetActorLocation(body, b)) continue;
        otherM = std::hypot(b.X - mine.X, b.Y - mine.Y) / 100.f;
        E::WasRecentlyRendered(body, 0.5f, other);
    }
    bool ownerNoSee = false, onlyOwner = false;
    const bool sight = mesh && E::ReadSight(mesh, ownerNoSee, onlyOwner);
    const int32_t oo = R::FindPropertyOffset(R::ClassOf(k), L"Owner");
    const bool mineOwned = oo >= 0 && *reinterpret_cast<void**>(static_cast<char*>(k) + oo) == me;
    static bool s_judged = false;
    if (!s_judged && !hidden) {
        s_judged = true;
        UE_LOGI("[KTREE] slot %u verdict %s -- his mesh shows to his owner alone %d (read %d), his owner is this player %d",
                static_cast<unsigned>(coop::players::Registry::Get().LocalPeerId()), sight && (!onlyOwner || mineOwned) ? "PASS" : "FAIL",
                onlyOwner ? 1 : 0, sight ? 1 : 0, mineOwned ? 1 : 0);
    }
    const ue_wrap::FVector cam = E::GetCameraLocation();
    const ue_wrap::FRotator view = E::GetCameraRotation();
    const float cx = at.X - cam.X, cy = at.Y - cam.Y, cz = at.Z - cam.Z;
    const float yawOff = std::remainder(std::atan2(cy, cx) * kDeg - view.Yaw, 360.f);
    const float away = std::sqrt(cx * cx + cy * cy + cz * cz) / 100.f;
    const unsigned slot = static_cast<unsigned>(coop::players::Registry::Get().LocalPeerId());
    static int s_pics = 0;
    if (away < 16.f && s_pics < 6) {
        const std::wstring file = L"ktree-" + std::to_wstring(slot) + L"-" + std::to_wstring(++s_pics) + L".png";
        UE_LOGI("[KTREE] slot %u picture %d (ok=%d)", slot, s_pics, harness::screenshot::CaptureNamed(file.c_str()) ? 1 : 0);
    }
    UE_LOGI("[KTREE] slot %u t=%llu: %d Krampus, at (%.0f,%.0f,%.0f), %.0f m off, %.0f deg off the view, mesh from it (%.0f,%.0f,%.0f), "
            "hidden %d, mesh shown %d, drawn %d (asked %d); another player %.0f m off drawn %d", slot,
            static_cast<unsigned long long>(t / 1000u), n, at.X, at.Y, at.Z, away, yawOff, meshAt.X - at.X, meshAt.Y - at.Y,
            meshAt.Z - at.Z, hidden, mesh && E::IsComponentVisible(mesh) ? 1 : 0, seen ? 1 : 0, asked ? 1 : 0, otherM, other ? 1 : 0);
}

// VOTVCOOP_ENTITY_PROBE=wispzap: the Thunder Wisp's zap is seen by every player. HOST, once slot 1's world is ready and
// t >= 60 s: slot 1 sent 25 m from the host; 6 s on and each 4 s after, four times, a zap 15 m above slot 1 struck at
// its feet (a zap the host spawns runs the BeginPlay a Wisp's attackBeam starts). Every peer, each second (`[WZAP]`): the
// zaps it sent or showed and the most zap actors it held at once. 26 s after the first it ends. Fixed: each client shows
// four. Red (wisp_zap_off): a client shows none.
bool WispZapMode() {
    return ArmIs("wispzap");
}

void WispZapStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static int s_did = 0, s_peak = 0, s_zaps = 0;
    static uint64_t s_at = 0, s_next = 0, s_zapAt = 0;
    if (host && s_did == 0 && t >= 60000u && session.IsSlotWorldReady(1)) {
        s_did = 1;
        s_at = t;
        s_zapAt = t + 6000u;
        ue_wrap::FVector base{};
        E::TryGetActorLocation(me, base);
        UE_LOGI("[WZAP] host: slot 1 sent 25 m away (ok=%d)",
                coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{base.X + 2500.f, base.Y, base.Z + 20.f},
                                                   ue_wrap::FRotator{}) ? 1 : 0);
    } else if (host && s_did == 1 && s_zaps < 4 && t >= s_zapAt) {
        ++s_zaps;
        s_zapAt = t + 4000u;
        ue_wrap::FVector p1{};
        void* const pup = coop::puppet_drive::Puppet(1).GetActor();
        if (pup) E::TryGetActorLocation(pup, p1);
        UE_LOGI("[WZAP] host: zap %d over slot 1 (ok=%d)", s_zaps,
                ue_wrap::wisp_zap::SpawnShow(ue_wrap::FVector{p1.X, p1.Y, p1.Z + 1500.f}, p1) ? 1 : 0);
    } else if (host && s_did == 1 && t >= s_at + 32000u) {
        s_did = 2;
        ArmDone();
    }
    if (t < 60000u || t < s_next) return;
    s_next = t + 1000u;
    const int n = Live(ue_wrap::wisp_zap::kZapClass);
    if (n > s_peak) s_peak = n;
    UE_LOGI("[WZAP] slot %u t=%llu: zaps counted %u, zap actors %d (most at once %d)",
            static_cast<unsigned>(coop::players::Registry::Get().LocalPeerId()), static_cast<unsigned long long>(t / 1000u),
            coop::wisp_zap_sync::DevZapCount(), n, s_peak);
}

// VOTVCOOP_ENTITY_PROBE=fakelmaos: a client's fakeGrays trigger breaks the host's server. HOST, once slot 1's world is
// ready and t >= 60 s: slot 1 sent to the trigger_fakeLmaos. SLOT 1, 3 s after it stands within 5 m of its trigger (its
// body there on the host too): the trigger's runTrigger, once (as its volume's entry runs it). Every peer, each 2 s (`[FLMAO]`): the trigger's dish, its server's
// broken flag and the dish's calibration. 40 s after the send it ends. Fixed: the host's server breaks and its dish
// zeroes, on every peer. Red (fake_trigger_ask_off): nothing changes on any peer.
bool FakeLmaosMode() {
    return ArmIs("fakelmaos");
}

namespace {

void* FieldObj(void* obj, const wchar_t* name) {
    if (!obj) return nullptr;
    const int32_t off = R::FindPropertyOffset(R::ClassOf(obj), name);
    void* v = nullptr;
    if (off >= 0) std::memcpy(&v, static_cast<const char*>(obj) + off, sizeof(v));
    return v;
}

float FieldFloat(void* obj, const wchar_t* name) {
    if (!obj) return -1.f;
    const int32_t off = R::FindPropertyOffset(R::ClassOf(obj), name);
    float v = -1.f;
    if (off >= 0) std::memcpy(&v, static_cast<const char*>(obj) + off, sizeof(v));
    return v;
}

}  // namespace

void FakeLmaosStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    void* const trig = First(L"trigger_fakeLmaos_C");
    if (!me) return;
    static int s_did = 0;
    static bool s_ran = false;
    static uint64_t s_at = 0, s_next = 0, s_arrived = 0;
    ue_wrap::FVector at{}, mine{};
    if (trig) E::TryGetActorLocation(trig, at);
    E::TryGetActorLocation(me, mine);
    if (host && s_did == 0 && t >= 60000u && session.IsSlotWorldReady(1)) {
        s_did = 1;
        s_at = t;
        UE_LOGI("[FLMAO] host: trigger %s at (%.0f, %.0f, %.0f); slot 1 sent to it (ok=%d)", trig ? "found" : "MISSING",
                at.X, at.Y, at.Z,
                trig && coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X, at.Y, at.Z + 50.f},
                                                           ue_wrap::FRotator{}) ? 1 : 0);
    } else if (host && s_did == 1 && t >= s_at + 40000u) {
        s_did = 2;
        ArmDone();
    }
    const float dx = mine.X - at.X, dy = mine.Y - at.Y;
    if (!host && trig && !s_arrived && dx * dx + dy * dy < 500.f * 500.f) s_arrived = t;
    if (!host && trig && !s_ran && s_arrived && t >= s_arrived + 3000u) {
        s_ran = true;
        UE_LOGI("[FLMAO] slot %u: at the trigger -- its runTrigger (ran=%d)",
                static_cast<unsigned>(coop::players::Registry::Get().LocalPeerId()),
                RunOn(L"trigger_fakeLmaos_C", L"runTrigger") ? 1 : 0);
    }
    if (t < 60000u || t < s_next) return;
    s_next = t + 2000u;
    void* const dish = FieldObj(trig, L"dish");
    void* const server = FieldObj(dish, L"server");
    UE_LOGI("[FLMAO] slot %u t=%llu: dish %p, server broken %d, calibration %.2f",
            static_cast<unsigned>(coop::players::Registry::Get().LocalPeerId()), static_cast<unsigned long long>(t / 1000u),
            dish, server ? (ue_wrap::serverbox::ReadIsBroken(server) ? 1 : 0) : -1, FieldFloat(dish, L"calibration"));
}

// VOTVCOOP_ENTITY_PROBE=snowman: a client's decoration and break of the host's snowman (coop/props/prop_act_snowman). HOST, once
// slot 1's world is ready and t >= 60 s: a snowman 4 m before it and slot 1 sent 2.5 m before it; 4 s on, its stage set to 2 and
// its upd run (the look every peer is told). SLOT 1, once its copy shows stage 2: 1 s on a rock into its hand, 3 s on its
// playerUsedOn on the copy; 8 s and 10 s on, the same again; 16 s on, the copy's `broken`. Every peer, each 2 s (`[SNOWMAN]`):
// the snowmen there, the first's stage and decorations, and the props within 6 m of it. 45 s after the snowman it ends. Fixed:
// every peer shows stage 2 and the buttons and face, then no snowman and the same parts. Red (snowman_ask_off): the
// decorations and the break stay on slot 1.
bool SnowmanMode() {
    return ArmIs("snowman");
}

namespace {

int SnowBits(void* sm) {
    static const wchar_t* const kF[] = {L"has_hat", L"has_nose", L"has_stickr", L"has_stickl", L"has_buttons", L"has_face"};
    int bits = 0;
    for (int i = 0; i < 6; ++i) {
        int32_t off = -1;
        uint8_t mask = 0;
        if (sm && R::FindBoolProperty(R::ClassOf(sm), kF[i], off, mask) && (static_cast<const uint8_t*>(sm)[off] & mask)) bits |= 1 << i;
    }
    return bits;
}

int32_t* SnowStage(void* sm) {
    const int32_t off = sm ? R::FindPropertyOffset(R::ClassOf(sm), L"stage") : -1;
    return off >= 0 ? reinterpret_cast<int32_t*>(static_cast<char*>(sm) + off) : nullptr;
}

bool SnowUseOn(void* player, void* target) {
    void* const hand = coop::hand_item::LocalHandActor();
    ue_wrap::ParamFrame f(target ? R::FindDispatchFunctionCached(R::ClassOf(target), L"playerUsedOn") : nullptr);
    const int32_t off = player ? R::FindPropertyOffset(R::ClassOf(player), L"holding_name") : -1;
    if (!f.valid() || off < 0 || !hand) return false;
    R::FName held;
    std::memcpy(&held, static_cast<const char*>(player) + off, sizeof(held));
    return f.Set<void*>(L"player", player) && f.Set<void*>(L"holdObject", hand) &&
           f.SetRaw(L"holdPropName", &held, sizeof(held)) && ue_wrap::Call(target, f);
}

}  // namespace

void SnowmanStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static int s_did = 0, s_c = 0;
    static uint64_t s_at = 0, s_next = 0, s_seen = 0;
    static ue_wrap::FVector s_spot{};
    if (host && s_did == 0 && t >= 60000u && session.IsSlotWorldReady(1)) {
        s_did = 1;
        s_at = t;
        ue_wrap::FVector base{};
        E::TryGetActorLocation(me, base);
        s_spot = ue_wrap::FVector{base.X + 400.f, base.Y, base.Z};
        UE_LOGI("[SNOWMAN] host: a snowman (ok=%d); slot 1 sent beside it (ok=%d)", SpawnStamped(L"snowman_C", s_spot) ? 1 : 0,
                coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{base.X + 250.f, base.Y, base.Z + 20.f},
                                                   ue_wrap::FRotator{}) ? 1 : 0);
    } else if (host && s_did == 1 && t >= s_at + 4000u) {
        s_did = 2;
        void* const sm = First(L"snowman_C");
        int32_t* const st = SnowStage(sm);
        if (st) *st = 2;
        ue_wrap::ParamFrame f(sm ? R::FindDispatchFunctionCached(R::ClassOf(sm), L"upd") : nullptr);
        UE_LOGI("[SNOWMAN] host: stage 2 and its upd (ran=%d)", st && f.valid() && ue_wrap::Call(sm, f) ? 1 : 0);
    } else if (host && s_did == 2 && t >= s_at + 45000u) {
        s_did = 3;
        ArmDone();
    }
    void* const sm = First(L"snowman_C");
    if (!host && sm && !s_spot.X && !s_spot.Y) E::TryGetActorLocation(sm, s_spot);
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        int32_t* const st = SnowStage(sm);
        if (!s_seen && st && *st == 2) s_seen = t;
        const uint64_t at[] = {1000u, 3000u, 8000u, 10000u, 16000u};
        if (s_seen && s_c < 5 && t >= s_seen + at[s_c]) {
            const int step = s_c++;
            if (step == 0 || step == 2)
                UE_LOGI("[SNOWMAN] slot 1: a rock into its hand (ok=%d)",
                        coop::dev::drill_hand::TakeIntoHandNow(L"rock", L"prop_C") ? 1 : 0);
            else if (step == 1 || step == 3)
                UE_LOGI("[SNOWMAN] slot 1: its playerUsedOn on the snowman (ran=%d)", sm && SnowUseOn(me, sm) ? 1 : 0);
            else
            {
                // Its own body's hard blow: the impact component breaks the copy and the break is asked of the host.
                ue_wrap::ParamFrame f(sm ? R::FindDispatchFunctionCached(R::ClassOf(sm), L"impactDamageCPP") : nullptr);
                const bool ran = f.valid() && f.Set<float>(L"damage", 100000.f) && f.Set<void*>(L"actor", me) &&
                                 f.Set<ue_wrap::FVector>(L"impact", ue_wrap::FVector{0.f, 0.f, -5000.f}) && ue_wrap::Call(sm, f);
                UE_LOGI("[SNOWMAN] slot 1: the snowman struck by its own body (ran=%d)", ran ? 1 : 0);
            }
        }
    }
    if (t < 60000u || t < s_next) return;
    s_next = t + 2000u;
    int props = 0, snowmen = 0;
    for (void* o : R::FindObjectsByClass(L"snowman_C"))
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) ++snowmen;
    for (void* o : R::FindObjectsByClass(L"prop_C")) {
        ue_wrap::FVector q{};
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") && E::TryGetActorLocation(o, q) &&
            (q.X - s_spot.X) * (q.X - s_spot.X) + (q.Y - s_spot.Y) * (q.Y - s_spot.Y) < 600.f * 600.f)
            ++props;
    }
    const int32_t* const st = SnowStage(sm);
    UE_LOGI("[SNOWMAN] slot %u t=%llu: snowmen %d, stage %d, decorations 0x%02x, props near %d",
            static_cast<unsigned>(coop::players::Registry::Get().LocalPeerId()), static_cast<unsigned long long>(t / 1000u), snowmen,
            st ? *st : -1, sm ? SnowBits(sm) : -1, props);
}

// VOTVCOOP_ENTITY_PROBE=arirship: the Ariral warp ship reaches the clients and plays its show there. HOST, once slot 1's world
// is ready and t >= 60 s: an arirShip_C 30 m from slot 1. Every peer, each second (`[ARIRSHIP]`): the ships it holds, the
// first's place, whether it is hidden, and its scan's `size` (its timeline's own write). 30 s after the ship it ends.
bool ArirShipMode() {
    return ArmIs("arirship");
}

namespace {

int ActorHidden(void* a) {
    int32_t off = -1;
    uint8_t mask = 0;
    if (!a || !R::FindBoolProperty(R::ClassOf(a), L"bHidden", off, mask)) return -1;
    return (static_cast<const uint8_t*>(a)[off] & mask) ? 1 : 0;
}

}  // namespace

// VOTVCOOP_ENTITY_PROBE=deerhunt: the dead deer's stalker served the player beside it (coop/creatures/hunt_target). HOST
// 50 s: slot 1 ordered 80 m off; 60 s: a stalker 5 m behind slot 1 (one in its sight fades). Every peer each 2 s to 120 s (`[DEERHUNT]`):
// stalkers, the nearest one's distance to this player, this player's health, and on the host the slot it is served.
bool DeerHuntMode() {
    return ArmIs("deerhunt");
}

void DeerHuntStep(coop::net::Session& session, bool host, uint64_t t) {
    static int s_did = 0;
    static uint64_t s_next = 0;
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    ue_wrap::FVector mine{};
    E::TryGetActorLocation(me, mine);
    if (host && s_did == 0 && t >= 50000u && session.IsSlotWorldReady(1)) {
        s_did = 1;
        UE_LOGI("[DEERHUNT] host: slot 1 ordered 80 m off (ok=%d)",
                coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{mine.X + 8000.f, mine.Y, mine.Z + 100.f},
                                                   ue_wrap::FRotator{}) ? 1 : 0);
    } else if (host && s_did == 1 && t >= 60000u) {
        s_did = 2;
        ue_wrap::FVector p1{};
        void* const pup = coop::puppet_drive::Puppet(1).GetActor();
        if (pup) E::TryGetActorLocation(pup, p1);
        UE_LOGI("[DEERHUNT] host: a stalker 5 m behind slot 1 (ok=%d)",
                SpawnStamped(L"deer_ded_C", ue_wrap::FVector{p1.X - 500.f, p1.Y, p1.Z + 100.f}) ? 1 : 0);
    } else if (host && s_did == 2 && t >= 120000u) {
        s_did = 3;
        ArmDone();
    }
    if (t < 58000u || t > 120000u || t < s_next) return;
    s_next = t + 2000u;
    int n = 0;
    void* nearest = nullptr;
    float best = -1.f;
    for (void* o : R::FindObjectsByClass(L"deer_ded_C")) {
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__")) continue;
        ++n;
        ue_wrap::FVector at{};
        if (!E::TryGetActorLocation(o, at)) continue;
        const float d = std::sqrt((at.X - mine.X) * (at.X - mine.X) + (at.Y - mine.Y) * (at.Y - mine.Y));
        if (best < 0.f || d < best) best = d, nearest = o;
    }
    void* const gm = ue_wrap::world_singleton::Gamemode();
    void* slotObj = nullptr;
    if (const int32_t so = gm ? R::FindPropertyOffset(R::ClassOf(gm), L"saveSlot") : -1; so >= 0)
        std::memcpy(&slotObj, static_cast<uint8_t*>(gm) + so, sizeof(slotObj));
    UE_LOGI("[DEERHUNT] slot %u t=%llu: stalkers %d, nearest %.0f cm, health %.0f, served %d",
            static_cast<unsigned>(coop::players::Registry::Get().LocalPeerId()), static_cast<unsigned long long>(t / 1000u), n,
            best, slotObj && R::IsLive(slotObj) ? FieldFloat(slotObj, L"health") : -1.f,
            host && nearest ? static_cast<int>(coop::served_player::ServedSlot(nearest)) : -1);
    if (!host || !nearest) return;
    // Why a stalker stands: its controller, its speed, its walk and strike flags, and how far slot 1 stands.
    ue_wrap::FVector at{}, p1{};
    E::TryGetActorLocation(nearest, at);
    void* const pup = coop::puppet_drive::Puppet(1).GetActor();
    const bool havePup = pup && E::TryGetActorLocation(pup, p1);
    const ue_wrap::FVector v = E::GetActorVelocity(nearest);
    UE_LOGI("[DEERHUNT] host stalker: controller %d, speed %.0f, walkr %d, dmg %d, z %.0f, to slot 1 %.0f cm",
            E::GetController(nearest) ? 1 : 0, std::sqrt(v.X * v.X + v.Y * v.Y), BoolOf(nearest, L"walkr"),
            BoolOf(nearest, L"dmg"), at.Z,
            havePup ? std::sqrt((at.X - p1.X) * (at.X - p1.X) + (at.Y - p1.Y) * (at.Y - p1.Y)) : -1.f);
}

// VOTVCOOP_ENTITY_PROBE=fleshrain: the host's flesh rain falls on every player (coop/world/flesh_rain_sync). HOST 50 s:
// slot 1 ordered VOTVCOOP_RAIN_FAR_M (400 by default) m off; 60 s: a rain begun as the day cycle begins one. Every peer each 5 s to 160 s (`[RAIN]`): the
// garbage clumps within 150 m of this player, the most seen at once, and the module's counts.
bool FleshRainMode() {
    return ArmIs("fleshrain");
}

void FleshRainStep(coop::net::Session& session, bool host, uint64_t t) {
    static int s_did = 0;
    static uint64_t s_next = 0;
    static int s_most = 0;
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    ue_wrap::FVector mine{};
    E::TryGetActorLocation(me, mine);
    if (host && s_did == 0 && t >= 50000u && session.IsSlotWorldReady(1)) {
        s_did = 1;
        const std::string farEnv = coop::config::ReadEnv("VOTVCOOP_RAIN_FAR_M");
        const float farM = farEnv.empty() ? 400.f : static_cast<float>(std::atof(farEnv.c_str()));
        // The ground there, traced down from a kilometre up: a spot at the host's height can be inside a hill.
        static const uint8_t kStatic[] = {0};
        ue_wrap::trace::Hit ground{};
        const float gx = mine.X + farM * 100.f;
        const bool traced = ue_wrap::trace::LineHitForObjects(me, ue_wrap::FVector{gx, mine.Y, mine.Z + 100000.f},
                                                              ue_wrap::FVector{gx, mine.Y, mine.Z - 100000.f}, kStatic, 1,
                                                              nullptr, 0, &ground) && ground.blocked;
        const float gz = traced ? ground.point.Z + 200.f : mine.Z + 2000.f;
        UE_LOGI("[RAIN] host: slot 1 ordered %.0f m off, ground %d at z %.0f (ok=%d)", farM, traced ? 1 : 0, gz,
                coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{gx, mine.Y, gz},
                                                   ue_wrap::FRotator{}) ? 1 : 0);
    } else if (host && s_did == 1 && t >= 60000u) {
        s_did = 2;
        void* const rain = ue_wrap::flesh_rain::Begin();
        UE_LOGI("[RAIN] host: a flesh rain begun (ok=%d)", rain && ue_wrap::flesh_rain::Finish(rain, true) ? 1 : 0);
    } else if (host && s_did == 2 && t >= 160000u) {
        s_did = 3;
        ArmDone();
    }
    if (t < 58000u || t > 160000u || t < s_next) return;
    s_next = t + 5000u;
    int n = 0;
    for (void* o : R::FindObjectsByClass(L"prop_garbageClump_C")) {
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__")) continue;
        ue_wrap::FVector at{};
        if (!E::TryGetActorLocation(o, at)) continue;
        if ((at.X - mine.X) * (at.X - mine.X) + (at.Y - mine.Y) * (at.Y - mine.Y) < 15000.f * 15000.f) ++n;
    }
    if (n > s_most) s_most = n;
    if (host) {
        // Where the host's clumps fall: about the host, or about slot 1's puppet; and the camera reads answered with a client.
        ue_wrap::FVector p1{};
        void* const pup = coop::puppet_drive::Puppet(1).GetActor();
        const bool havePup = pup && E::TryGetActorLocation(pup, p1);
        int byHost = 0, bySlot1 = 0, elsewhere = 0;
        for (void* o : R::FindObjectsByClass(L"prop_garbageClump_C")) {
            if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__")) continue;
            ue_wrap::FVector at{};
            if (!E::TryGetActorLocation(o, at)) continue;
            const float dh = (at.X - mine.X) * (at.X - mine.X) + (at.Y - mine.Y) * (at.Y - mine.Y);
            const float d1 = havePup ? (at.X - p1.X) * (at.X - p1.X) + (at.Y - p1.Y) * (at.Y - p1.Y) : 1e30f;
            if (dh < 15000.f * 15000.f) ++byHost;
            else if (d1 < 15000.f * 15000.f) ++bySlot1;
            else ++elsewhere;
        }
        UE_LOGI("[RAIN] host t=%llu: clumps by the host %d, by slot 1 %d, elsewhere %d | slot 1 at (%.0f, %.0f, %.0f) | "
                "camera reads answered with a client %llu",
                static_cast<unsigned long long>(t / 1000u), byHost, bySlot1, elsewhere, p1.X, p1.Y, p1.Z,
                coop::served_player::DevCameraAnswers());
    }
    UE_LOGI("[RAIN] slot %u t=%llu: clumps within 150 m %d (most %d) | host rains for clients %u, cues played %u, own refused %u",
            static_cast<unsigned>(coop::players::Registry::Get().LocalPeerId()), static_cast<unsigned long long>(t / 1000u), n,
            s_most, coop::flesh_rain_sync::DevServed(), coop::flesh_rain_sync::DevPlayed(), coop::flesh_rain_sync::DevRefused());
}

// The xmasgifts arm. 50 s: each side stands its own Christmas tree (a raw tree lasts seconds), and slot 1 runs its tree's
// spawnGifts, which is asked of the host. 90 s: the host runs its own tree's, the same night, which is refused.
// 100 s: every peer spawns a game mode 5 master, which mints a Furfur at once; the host's crosses and the clients' end.
bool XmasGiftsMode() {
    return ArmIs("xmasgifts");
}

void XmasGiftsStep(coop::net::Session& session, bool host, uint64_t t) {
    static int s_did = 0;
    static uint64_t s_next = 0;
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    ue_wrap::FVector mine{};
    E::TryGetActorLocation(me, mine);
    const CR::Resolved tree = CR::ResolveClass(L"prop_xmastree_C", CR::AnyFamily(), CR::Load::Immediate);
    const auto standTree = [&]() {
        if (First(L"prop_xmastree_C") || !tree.cls) return First(L"prop_xmastree_C") != nullptr;
        return E::SpawnActor(tree.cls, ue_wrap::FVector{mine.X + 600.f, mine.Y, mine.Z}) != nullptr;
    };
    if (s_did == 0 && t >= 50000u && (host || session.IsSlotWorldReady(0))) {
        s_did = 1;
        UE_LOGI("[GIFTS] %s: a Christmas tree stands (ok=%d)", host ? "host" : "client", standTree() ? 1 : 0);
    } else if (slot1 && s_did == 1 && t >= 52000u) {
        s_did = 2;
        UE_LOGI("[GIFTS] slot 1: its own tree's spawnGifts (ran=%d)", RunOn(L"prop_xmastree_C", L"spawnGifts") ? 1 : 0);
    } else if (host && s_did == 1 && t >= 90000u) {
        s_did = 2;
        const bool stood = standTree();
        UE_LOGI("[GIFTS] host: its tree (ok=%d) runs spawnGifts the same night (ran=%d)", stood ? 1 : 0,
                RunOn(L"prop_xmastree_C", L"spawnGifts") ? 1 : 0);
    } else if (s_did == 2 && t >= 100000u) {
        s_did = 3;
        void* const m = SpawnStamped(L"halloweenMaster_C", ue_wrap::FVector{mine.X, mine.Y, mine.Z - 500.f});
        UE_LOGI("[GIFTS] %s: a game mode 5 master spawned here (ok=%d)", host ? "host" : "client", m ? 1 : 0);
    } else if (host && s_did == 3 && t >= 145000u) {
        s_did = 4;
        ArmDone();
    }
    if (t < 48000u || t > 145000u || t < s_next) return;
    s_next = t + 5000u;
    UE_LOGI("[GIFTS] slot %u t=%llu: gifts %d, furfurs %d, trees %d | gifts asked %u, run %u, refused %u",
            static_cast<unsigned>(coop::players::Registry::Get().LocalPeerId()), static_cast<unsigned long long>(t / 1000u),
            Live(L"prop_xmasgift_C"), Live(L"wendussy_C"), Live(L"prop_xmastree_C"), coop::nisse_sync::DevGiftsAsked(),
            coop::nisse_sync::DevGiftsRun(), coop::nisse_sync::DevGiftsRefused());
}

// The madness arm. 45 s: slot 1 is ordered 300 m off (client2 stays by the host: two zones). 60 s: the host starts the
// madness combat. 110 s: three grunts are destroyed (three kills). 125 s: the host's track end runs. Every 5 s each
// peer says its master, its track, its kill count, the grunts within 60 m and the fun guns within 10 m of it.
bool MadnessMode() {
    return ArmIs("madness");
}

namespace {

void* MadField(void* obj, const wchar_t* name) {
    const int32_t off = obj ? R::FindPropertyOffset(R::ClassOf(obj), name) : -1;
    return off >= 0 ? *reinterpret_cast<void**>(static_cast<uint8_t*>(obj) + off) : nullptr;
}

int MadNear(const wchar_t* cls, const ue_wrap::FVector& at, float reach) {
    int n = 0;
    for (void* o : R::FindObjectsByClass(cls)) {
        ue_wrap::FVector p{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, p)) continue;
        if ((p.X - at.X) * (p.X - at.X) + (p.Y - at.Y) * (p.Y - at.Y) < reach * reach) ++n;
    }
    return n;
}

}  // namespace

void MadnessStep(coop::net::Session& session, bool host, uint64_t t) {
    static int s_did = 0;
    static uint64_t s_next = 0;
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    ue_wrap::FVector mine{};
    E::TryGetActorLocation(me, mine);
    if (host && s_did == 0 && t >= 45000u && session.IsSlotWorldReady(1)) {
        s_did = 1;
        static const uint8_t kStatic[] = {0};
        ue_wrap::trace::Hit ground{};
        const float gx = mine.X + 30000.f;
        const bool traced = ue_wrap::trace::LineHitForObjects(me, ue_wrap::FVector{gx, mine.Y, mine.Z + 100000.f},
                                                              ue_wrap::FVector{gx, mine.Y, mine.Z - 100000.f}, kStatic, 1,
                                                              nullptr, 0, &ground) && ground.blocked;
        const float gz = traced ? ground.point.Z + 200.f : mine.Z + 2000.f;
        UE_LOGI("[MAD] host: slot 1 ordered 300 m off, ground %d (ok=%d)", traced ? 1 : 0,
                coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{gx, mine.Y, gz}, ue_wrap::FRotator{}) ? 1 : 0);
    } else if (host && s_did == 1 && t >= 60000u) {
        s_did = 2;
        UE_LOGI("[MAD] host: the madness combat started (ok=%d)",
                SpawnStamped(L"madnessCombatMaster_C", ue_wrap::FVector{mine.X, mine.Y, mine.Z}) ? 1 : 0);
    } else if (host && s_did == 2 && t >= 110000u) {
        s_did = 3;
        int killed = 0;
        for (void* g : R::FindObjectsByClass(L"prop_grunt_C"))
            if (killed < 3 && g && R::IsLive(g) && !R::NameStartsWith(R::NameOf(g), L"Default__") && E::DestroyActor(g))
                ++killed;
        UE_LOGI("[MAD] host: %d grunt(s) destroyed", killed);
    } else if (host && s_did == 3 && t >= 125000u) {
        s_did = 4;
        UE_LOGI("[MAD] host: the track's end (ran=%d)", RunOn(L"madnessCombatMaster_C",
                L"BndEvt__madnessCombatMaster_MC_music_K2Node_ComponentBoundEvent_0_OnAudioFinished__DelegateSignature") ? 1 : 0);
    } else if (host && s_did == 4 && t >= 145000u) {
        s_did = 5;
        ArmDone();
    }
    if (t < 55000u || t > 145000u || t < s_next) return;
    s_next = t + 5000u;
    void* const master = First(L"madnessCombatMaster_C");
    void* const widget = MadField(master, L"killcount");
    const int32_t co = widget ? R::FindPropertyOffset(R::ClassOf(widget), L"count") : -1;
    const int count = co >= 0 ? *reinterpret_cast<int32_t*>(static_cast<uint8_t*>(widget) + co) : -1;
    static const wchar_t* const kGuns[] = {L"prop_funGun_auto_mc_C", L"prop_funGun_mc_C", L"prop_funGun_minigun_mc_C",
                                           L"prop_funGun_pistol_mc_C", L"prop_funGun_shotgun_mc_C"};
    int guns = 0;
    for (const wchar_t* g : kGuns) guns += MadNear(g, mine, 1000.f);
    UE_LOGI("[MAD] slot %u t=%llu: master %d, track %d, kills %d, grunts within 60 m %d (all %d), guns within 10 m %d | "
            "zones %u, grunts served %u, guns made %u, scores applied %u",
            static_cast<unsigned>(coop::players::Registry::Get().LocalPeerId()), static_cast<unsigned long long>(t / 1000u),
            master ? 1 : 0, ue_wrap::engine::IsAudioComponentPlaying(MadField(master, L"MC_music")) ? 1 : 0, count,
            MadNear(L"prop_grunt_C", mine, 6000.f), Live(L"prop_grunt_C"), guns, coop::madness_sync::DevZones(),
            coop::madness_sync::DevGruntsServed(), coop::madness_sync::DevGunCopies(), coop::madness_sync::DevScoresApplied());
}

void ArirShipStep(coop::net::Session& session, bool host, uint64_t t) {
    static int s_did = 0;
    static uint64_t s_at = 0, s_next = 0;
    if (host && s_did == 0 && t >= 60000u && session.IsSlotWorldReady(1)) {
        s_did = 1;
        s_at = t;
        ue_wrap::FVector p1{};
        void* const pup = coop::puppet_drive::Puppet(1).GetActor();
        if (pup) E::TryGetActorLocation(pup, p1);
        UE_LOGI("[ARIRSHIP] host: a ship 30 m from slot 1 (ok=%d)",
                SpawnStamped(L"arirShip_C", ue_wrap::FVector{p1.X + 3000.f, p1.Y, p1.Z + 1500.f}) ? 1 : 0);
    } else if (host && s_did == 1 && t >= s_at + 30000u) {
        s_did = 2;
        ArmDone();
    }
    if (t < 60000u || t < s_next) return;
    s_next = t + 1000u;
    int n = 0;
    void* first = nullptr;
    for (void* o : R::FindObjectsByClass(L"arirShip_C"))
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) {
            ++n;
            if (!first) first = o;
        }
    ue_wrap::FVector at{};
    if (first) E::TryGetActorLocation(first, at);
    UE_LOGI("[ARIRSHIP] slot %u t=%llu: ships %d at (%.0f, %.0f, %.0f), hidden %d, size %.2f",
            static_cast<unsigned>(coop::players::Registry::Get().LocalPeerId()), static_cast<unsigned long long>(t / 1000u), n,
            at.X, at.Y, at.Z, ActorHidden(first), FieldFloat(first, L"size"));
}

}  // namespace coop::dev::entity_probe::detail
