// src/coop/dev/entity_probe_20.cpp -- part 20 of entity_probe (see coop/dev/entity_probe.h); its arms are told where each is
// defined. TEST-ONLY.

#include "entity_probe_detail.h"   // co-located private header

#include "ue_wrap/desk/console_desk.h"
#include "ue_wrap/desk/phys_mods.h"
#include "ue_wrap/desk/sat_console.h"
#include "coop/creatures/furfur_haunt.h"
#include "coop/world/madness_sync.h"
#include "coop/world/shared_scare_sync.h"
#include "coop/dev/director/director.h"
#include "coop/dev/set_clock.h"
#include "harness/screenshot.h"
#include "ue_wrap/actors/vitals.h"
#include "ue_wrap/engine/engine_pawn.h"
#include "ue_wrap/engine/screen_state.h"
#include "ue_wrap/world/bad_sun.h"
#include "ue_wrap/core/script_fingerprint.h"

#include <fstream>
#include <memory>
#include "ue_wrap/actors/vitals.h"

namespace coop::dev::entity_probe::detail {

// VOTVCOOP_ENTITY_PROBE=skerf: the skerfuro (Ghezra/Multivoid issue 76). HOST 40 s: an Omega spawned. Every peer, 50 s: the
// Kerfus possessor's own skerfuro, which a client refuses. HOST 52 s: its view turned away, so the Omega it picked goes
// unseen and the event runs. Every peer, each 3 s from 45 s (`[SKERF]`): the live Omegas' places and each possessor's pick.
// VOTVCOOP_SKERF_DIG=1: every peer, 56 s, its possessor's manualSpawnMurderfur, which a client refuses; the report adds
// the murderfur digs standing here.
bool SkerfMode() {
    return ArmIs("skerf");
}

void SkerfStep(bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static int s_step = 0;
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        coop::dev::spawn_npc::SpawnKerfurOmega();
        UE_LOGI("[SKERF] host: an Omega spawned");
    }
    static bool s_rolled = false;
    if (!s_rolled && t >= 50000u) {
        s_rolled = true;
        int ran = 0, n = 0;
        for (void* p : R::FindObjectsByClass(L"kerfusPossessor_C")) {
            if (!p || !R::IsLive(p) || R::NameStartsWith(R::NameOf(p), L"Default__")) continue;
            ++n;
            ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(p), L"skerfuro"));
            if (f.valid() && ue_wrap::Call(p, f)) ++ran;
        }
        UE_LOGI("[SKERF] %s: skerfuro called on %d of %d possessor(s)", host ? "host" : "client", ran, n);
    }
    static const bool s_dig = coop::config::ReadEnv("VOTVCOOP_SKERF_DIG") == "1";
    static bool s_dug = false;
    if (s_dig && !s_dug && t >= 56000u) {
        s_dug = true;
        int ran = 0;
        for (void* p : R::FindObjectsByClass(L"kerfusPossessor_C")) {
            if (!p || !R::IsLive(p) || R::NameStartsWith(R::NameOf(p), L"Default__")) continue;
            ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(p), L"manualSpawnMurderfur"));
            if (f.valid() && ue_wrap::Call(p, f)) ++ran;
        }
        UE_LOGI("[SKERF] %s: manualSpawnMurderfur called on %d possessor(s)", host ? "host" : "client", ran);
    }
    if (host && s_step == 1 && t >= 52000u) {
        s_step = 2;
        void* const ctl = E::GetController(me);
        ue_wrap::FRotator r = ctl ? E::GetControlRotation(ctl) : ue_wrap::FRotator{};
        r.Yaw += 180.f;
        r.Pitch = 80.f;
        if (ctl) E::SetControlRotation(ctl, r);
        UE_LOGI("[SKERF] host: looks away (ok=%d)", ctl ? 1 : 0);
    }
    static uint64_t s_report = 0;
    if (t < 45000u || t > 120000u || t < s_report) return;
    s_report = t + 3000u;
    std::string out;
    for (void* o : R::FindObjectsByClass(L"kerfurOmega_C")) {
        ue_wrap::FVector q{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
        char b[96];
        std::snprintf(b, sizeof(b), " %p(%.0f,%.0f,%.0f)", o, q.X, q.Y, q.Z);
        out += b;
    }
    std::string picks;
    for (void* p : R::FindObjectsByClass(L"kerfusPossessor_C")) {
        if (!p || !R::IsLive(p) || R::NameStartsWith(R::NameOf(p), L"Default__")) continue;
        void* const* const pick = ProbeRef(p, L"kerfuOm");
        char b[48];
        std::snprintf(b, sizeof(b), " %p", pick ? *pick : nullptr);
        picks += b;
    }
    int digs = 0;
    for (void* o : R::FindObjectsByClass(L"murderKerfuroDig_C"))
        digs += o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__");
    UE_LOGI("[SKERF] %s t=%llu: Omegas%s; possessor picks%s; murderfur digs %d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), out.c_str(), picks.c_str(), digs);
    if (host && t >= 117000u) ArmDone();
}

// VOTVCOOP_ENTITY_PROBE=radarmod: the radar's module slots (Ghezra/Multivoid issue 74). HOST 50 s: a colour module spawned and
// put in the radar's first slot by its own setUpgSlot, as a dropped module's overlap does. Slot 1, 58 s: the same on its copy,
// which a client refuses. HOST 60 s: slot 1 sent before the radar. Slot 1, 66 s: its pull of the host's module (lookAtSlot and lookAtModule set, its action 4). Every
// peer, each 3 s from 45 s (`[RADARMOD]`): the radar's four slots.
bool RadarModMode() {
    return ArmIs("radarmod");
}

namespace {
void* Radar() {
    for (void* r : R::FindObjectsByClass(L"panel_radar_C"))
        if (r && R::IsLive(r) && !R::NameStartsWith(R::NameOf(r), L"Default__")) return r;
    return nullptr;
}
std::string RadarSlots(void* radar) {
    struct Arr {
        uint8_t* data;
        int32_t num, max;
    };
    const int32_t off = radar ? R::FindPropertyOffset(R::ClassOf(radar), L"upgrades") : -1;
    if (off < 0) return "unread";
    const Arr* const a = reinterpret_cast<const Arr*>(static_cast<char*>(radar) + off);
    std::string out;
    for (int32_t i = 0; i < a->num && i < 8; ++i) out += std::to_string(a->data[i]) + (i + 1 < a->num ? "," : "");
    return out;
}
// A colour module, spawned at the radar and put in its first slot by the radar's own setUpgSlot.
bool PlugColours(void* radar, const char* who) {
    void** const mesh = radar ? ProbeRef(radar, L"meshModule1") : nullptr;
    ue_wrap::FVector at{};
    if (!mesh || !*mesh || !E::TryGetActorLocation(radar, at)) return false;
    void* const module = SpawnStamped(L"prop_physModule_radarColors_C", ue_wrap::FVector{at.X, at.Y, at.Z + 80.f});
    ue_wrap::ParamFrame f(module ? R::FindDispatchFunctionCached(R::ClassOf(radar), L"setUpgSlot") : nullptr);
    const bool ran = f.valid() && f.Set<void*>(L"upgrade", module) && f.Set<void*>(L"slotComponent", *mesh) && ue_wrap::Call(radar, f);
    UE_LOGI("[RADARMOD] %s: a colour module put in the radar's first slot (ran=%d)", who, ran ? 1 : 0);
    return ran;
}
}  // namespace

void RadarModStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    void* const radar = Radar();
    static int s_step = 0;
    if (host && s_step == 0 && t >= 50000u) {
        s_step = 1;
        PlugColours(radar, "host");
    } else if (host && s_step == 1 && t >= 60000u && radar) {
        // Slot 1 sent to stand before the radar, as the pull's reach asks.
        s_step = 2;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(radar, at);
        const ue_wrap::FVector fwd = E::GetActorForwardVector(radar);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + fwd.X * 150.f, at.Y + fwd.Y * 150.f, at.Z + 60.f},
                                           ue_wrap::FRotator{});
        UE_LOGI("[RADARMOD] host: slot 1 sent before the radar");
    }
    if (slot1 && s_step == 0 && t >= 58000u) {
        s_step = 2;
        PlugColours(radar, "client");
    } else if (slot1 && s_step == 2 && t >= 66000u && radar) {
        s_step = 3;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(radar, at);
        int32_t off = -1;
        uint8_t mask = 0;
        if (R::FindBoolProperty(R::ClassOf(radar), L"lookAtSlot", off, mask) && off >= 0) static_cast<uint8_t*>(radar)[off] |= mask;
        const int32_t mo = R::FindPropertyOffset(R::ClassOf(radar), L"lookAtModule");
        const int32_t uo = R::FindPropertyOffset(R::ClassOf(radar), L"upgrades");
        uint8_t first = 0;
        if (uo >= 0) {
            const uint8_t* const data = *reinterpret_cast<uint8_t* const*>(static_cast<char*>(radar) + uo);
            first = data ? data[0] : 0;
        }
        if (mo >= 0) static_cast<uint8_t*>(radar)[mo] = first;
        const bool ran = ue_wrap::prop_use::CallActionOptionIndex(radar, me, nullptr, at, 4, nullptr);
        UE_LOGI("[RADARMOD] client: pulls module %u from the radar (ran=%d)", static_cast<unsigned>(first), ran ? 1 : 0);
    }
    static uint64_t s_report = 0;
    if (t < 45000u || t > 100000u || t < s_report) return;
    s_report = t + 3000u;
    static bool s_listed = false;
    if (!s_listed) {
        s_listed = true;
        for (void* r : R::FindObjectsByClass(L"panel_radar_C")) {
            ue_wrap::FVector q{};
            if (!r || !R::IsLive(r) || R::NameStartsWith(R::NameOf(r), L"Default__")) continue;
            E::TryGetActorLocation(r, q);
            UE_LOGI("[RADARMOD] a radar %p at (%.0f,%.0f,%.0f) slots %s", r, q.X, q.Y, q.Z, RadarSlots(r).c_str());
        }
    }
    UE_LOGI("[RADARMOD] %s t=%llu: radar %p slots %s", host ? "host" : (slot1 ? "client" : "client2"),
            static_cast<unsigned long long>(t / 1000u), radar, RadarSlots(radar).c_str());
    if (host && t >= 97000u) ArmDone();
}

// VOTVCOOP_ENTITY_PROBE=srvalert: the desk's Server Alert module sounds for every player (Ghezra/Multivoid issue 73). HOST
// 50 s: the module (byte 1) plugged into a free desk slot through the desk's own plugInModule, and the console turned on. HOST
// 60 s: the first whole server broken. The clients say whether their console's server alarm sounded (serverbox_sync's line).
bool SrvAlertMode() {
    return ArmIs("srvalert");
}

void SrvAlertStep(bool host, uint64_t t) {
    namespace PM = ue_wrap::phys_mods;
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static uint64_t s_report = 0;
    if (t >= 55000u && t <= 80000u && t >= s_report) {
        s_report = t + 3000u;
        std::vector<ue_wrap::serverbox::FarmBox> boxes;
        ue_wrap::serverbox::ReadFarm(boxes);
        int broken = 0;
        for (const auto& b : boxes)
            if (ue_wrap::serverbox::ReadIsBroken(b.box)) ++broken;
        UE_LOGI("[SRVALERT] %s t=%llu: broken %d of %zu", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), broken,
                boxes.size());
        // The alert's console line, on this machine's own terminal (what its player reads), and the console it shows.
        std::wstring log, used;
        void* const term = ue_wrap::sat_console::LocalTerminal();
        const bool read = term && ue_wrap::sat_console::ReadLog(term, log);
        void* const usedPanel = term ? ue_wrap::sat_console::ReadUsed(term) : nullptr;
        if (usedPanel) used = ue_wrap::sat_console::PanelName(usedPanel);
        UE_LOGI("[SRVALERT] %s t=%llu: terminal %s, its log has the alert line %d, shows console '%ls'", host ? "host" : "client",
                static_cast<unsigned long long>(t / 1000u), term ? (read ? "read" : "unread") : "none",
                log.find(L"requires mai") != std::wstring::npos ? 1 : 0, used.empty() ? L"(none)" : used.c_str());
    }
    void* const desk = ue_wrap::console_desk::EnsureResolved() ? ue_wrap::console_desk::Instance() : nullptr;
    static bool s_on = false;
    if (!s_on && t >= 50000u && desk) {   // the console on, on every peer, as a powered desk's
        s_on = true;
        int32_t off = -1;
        uint8_t mask = 0;
        if (R::FindBoolProperty(R::ClassOf(desk), L"active_console", off, mask) && off >= 0) static_cast<uint8_t*>(desk)[off] |= mask;
    }
    if (!host) return;
    static int s_step = 0;
    if (s_step == 0 && t >= 50000u && desk && PM::EnsureResolved()) {
        s_step = 1;
        uint8_t mods[PM::kSlots] = {};
        PM::ReadArray(mods);
        int slot = -1;
        for (int i = 0; i < PM::kSlots && slot < 0; ++i)
            if (mods[i] == 0) slot = i;
        void* const cls = PM::ClassForByte(1);
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        void* const module = cls && slot >= 0 ? E::SpawnActor(cls, ue_wrap::FVector{at.X, at.Y, at.Z + 50.f}) : nullptr;
        // The desk refuses a module plugged while it runs unless cold swap is off (the physmods drill's guard).
        int32_t co = -1;
        uint8_t cm = 0;
        const bool haveCold = R::FindBoolProperty(R::ClassOf(desk), L"coldswapEnabled", co, cm) && co >= 0;
        const bool wasCold = haveCold && (static_cast<uint8_t*>(desk)[co] & cm);
        if (haveCold) static_cast<uint8_t*>(desk)[co] &= static_cast<uint8_t>(~cm);
        const bool plugged = module && PM::IsModuleAllowed(1) && PM::CallPlugInModule(desk, module, slot, me);
        if (haveCold && wasCold) static_cast<uint8_t*>(desk)[co] |= cm;
        int32_t off = -1;
        uint8_t mask = 0;
        if (R::FindBoolProperty(R::ClassOf(desk), L"active_console", off, mask) && off >= 0) static_cast<uint8_t*>(desk)[off] |= mask;
        uint8_t after[PM::kSlots] = {};
        PM::ReadArray(after);
        UE_LOGI("[SRVALERT] host: the Server Alert module into desk slot %d (plugged=%d; the array now %u,%u,%u,%u), the console on", slot,
                plugged ? 1 : 0, after[0], after[1], after[2], after[3]);
    } else if (s_step == 1 && t >= 60000u) {
        s_step = 2;
        std::vector<ue_wrap::serverbox::FarmBox> boxes;
        ue_wrap::serverbox::ReadFarm(boxes);
        bool broke = false;
        // The server breaker's own path, break_type(its type), which calls the console's Server Alert (breakServer does not).
        for (const auto& fb : boxes) {
            void* const b = fb.box;
            if (broke || ue_wrap::serverbox::ReadIsBroken(b)) continue;
            const int32_t to = R::FindPropertyOffset(R::ClassOf(b), L"type");
            ue_wrap::ParamFrame f(to >= 0 ? R::FindDispatchFunctionCached(R::ClassOf(b), L"break_type") : nullptr);
            if (f.valid() && f.Set<int32_t>(L"type", *reinterpret_cast<int32_t*>(static_cast<char*>(b) + to)) && ue_wrap::Call(b, f))
                broke = ue_wrap::serverbox::ReadIsBroken(b);   // a resistant box stays whole
        }
        UE_LOGI("[SRVALERT] host: a server broken (ok=%d)", broke ? 1 : 0);
    }
    if (t >= 80000u && s_step == 2) {
        s_step = 3;
        ArmDone();
    }
}


// VOTVCOOP_ENTITY_PROBE=feedstay: a client feeds the hunting Ariral (npc_arirFollower_C). In single player a held food is
// taken (its forceDrop, then its pickup; coop/creatures/follower_host) and nothing slaps; the punch branch, which a puppet's empty hand drew, slaps and
// runs the follower off. Slot 1, 30 s: a shrimp pack in hand. HOST 35 s: the arirFollower event, its followers held on the
// act drill's pad, 29 m from the host. HOST, once its hand lane says slot 1 holds a food: slot 1 sent 2 m off the follower
// (inside the host's 3 m lend), 1.5 s later beside it; the follower let go 1 s after. HOST 1 and 3 s after (`[FEEDSTAY]`):
// the follower's distance to slot 1's puppet and to the host and its `slapped`; at 3 s the verdict: it took the food
// without a slap and stands within 3 m of slot 1. Red: follower_red "request".
bool FeedStayMode() {
    return ArmIs("feedstay");
}

void FeedStayStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    // The act drill's flat pad, 29 m from the host's start: the follower is held there and slot 1 is sent beside it (the
    // host's own teleport to open ground drops it out of the world; the order to a client does not).
    const ue_wrap::FVector pin{-750.f, 3460.f, 6330.f};
    static int s_step = 0;
    static uint64_t s_sentAt = 0;
    auto followers = [] {
        std::vector<void*> v;
        for (void* o : R::FindObjectsByClass(L"npc_arirFollower_C"))
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) v.push_back(o);
        return v;
    };
    if (slot1 && s_step == 0 && t >= 30000u) {
        s_step = 1;
        UE_LOGI("[FEEDSTAY] slot 1: a shrimp pack in hand (ok=%d)",
                coop::dev::drill_hand::TakeIntoHandNow(L"shrimp", L"prop_food_shrimp_C") ? 1 : 0);
    }
    if (host && s_step == 0 && t >= 35000u) {
        s_step = 1;
        bool ok = false;
        for (const auto& ev : coop::dev::event_trigger::Events())
            if (std::strcmp(ev.name, "arirFollower") == 0) ok = coop::dev::event_trigger::Trigger(ev);
        UE_LOGI("[FEEDSTAY] host: the arirFollower event (ok=%d)", ok ? 1 : 0);
    }
    // Slot 1 is sent once the host's hand lane says it holds a food, so the follower's first reach of it is the feed.
    // Slot 1 comes in as a walk does: first 2 m off the follower (outside its 1 m mug, inside the host's 3 m lend), then,
    // 1.5 s later, beside it.
    static uint64_t s_nearAt = 0;
    if (host && s_step == 1 && t >= 40000u && coop::hand_item::HeldClassIsA(1, L"prop_food_C")) {
        s_step = 10;
        s_nearAt = t;
        UE_LOGI("[FEEDSTAY] host: slot 1 holds a food; sent 2 m off the follower (ok=%d)",
                coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{pin.X + 200.f, pin.Y, pin.Z},
                                                   ue_wrap::FRotator{0.f, 180.f, 0.f}) ? 1 : 0);
    }
    if (host && s_step == 10 && t >= s_nearAt + 1500u) {
        s_step = 2;
        s_sentAt = t;
        UE_LOGI("[FEEDSTAY] host: slot 1 sent beside the follower (ok=%d)",
                coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{pin.X + 60.f, pin.Y, pin.Z},
                                                   ue_wrap::FRotator{0.f, 180.f, 0.f}) ? 1 : 0);
    }
    if (host && t >= 38000u && (s_step < 2 || s_step == 10 || t < s_sentAt + 1000u))
        for (void* f : followers()) E::TeleportTo(f, pin, ue_wrap::FRotator{});
    if (!host || s_step < 2 || t < s_sentAt + 1000u || t > s_sentAt + 4000u) return;
    static uint64_t s_next = 0;
    if (t < s_next) return;
    s_next = t + 2000u;
    coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(1);
    void* const puppet = rp ? rp->actor() : nullptr;
    ue_wrap::FVector mine{}, theirs{};
    const bool haveMe = E::TryGetActorLocation(me, mine), haveThem = puppet && E::TryGetActorLocation(puppet, theirs);
    float toSlot = -1.f, toHost = -1.f;
    int fed = -1, slapped = -1, buster = -1, safe = -1;
    for (void* f : followers()) {
        ue_wrap::FVector q{};
        if (!E::TryGetActorLocation(f, q)) continue;
        const auto dist = [&](const ue_wrap::FVector& a) {
            return std::sqrt((q.X - a.X) * (q.X - a.X) + (q.Y - a.Y) * (q.Y - a.Y) + (q.Z - a.Z) * (q.Z - a.Z));
        };
        const float d = haveThem ? dist(theirs) : -1.f;
        if (toSlot < 0.f || (d >= 0.f && d < toSlot)) {
            toSlot = d;
            toHost = haveMe ? dist(mine) : -1.f;
            const int32_t off = R::FindPropertyOffset(R::ClassOf(f), L"fed");
            if (off >= 0) std::memcpy(&fed, static_cast<char*>(f) + off, sizeof(fed));
            slapped = FeedFlag(f, L"slapped");
            buster = FeedFlag(f, L"buster");
            const int32_t so = R::FindPropertyOffset(R::ClassOf(f), L"safeErrors");
            if (so >= 0) std::memcpy(&safe, static_cast<char*>(f) + so, sizeof(safe));
        }
    }
    UE_LOGI("[FEEDSTAY] host t=%llu: the follower stands %.0f cm from slot 1 and %.0f cm from the host; fed %d slapped %d buster %d safeErrors %d",
            static_cast<unsigned long long>(t / 1000u), toSlot, toHost, fed, slapped, buster, safe);
    // The game's own rule after a take: an empty hand within 1 m is slapped next, and the slap runs the follower off. The
    // feed itself must not: 3 s after it (a punch path sets slapped at once) the follower has not slapped and stands beside the feeder.
    if (t >= s_sentAt + 3000u) {
        const bool stays = slapped == 0 && toSlot >= 0.f && toSlot <= 300.f;
        UE_LOGI("[FEEDSTAY] verdict %s -- the follower %s slot 1's feed (slapped %d, %.0f cm from it, %.0f cm from the host)",
                stays ? "PASS" : "FAIL", stays ? "took, and stays beside it after" : "slapped or walked off at", slapped, toSlot,
                toHost);
        ArmDone();
    }
}


// VOTVCOOP_ENTITY_PROBE=deadtarget: whether the host reads a player's death, the read a hunter's target choice now asks
// (Registry::SlotAlive; the choice itself is hunt_target's and walker_target_rule's boot selftests). Slot 1, 60 s of its
// own: its player's own `kill` (mainPlayer_C.kill, the game's death), which leaves its health: the host reads it by the
// pose's dead bit. HOST 100 s: its own `kill`. HOST each 1 s from 60 s
// to 140 s (`[DEADTARGET]`): SlotAlive of the host, slot 1 and slot 2; at 140 s the verdict: the host and slot 1 each read
// dead after its kill, and slot 2 never. Red: slot_life_off.
bool DeadTargetMode() {
    return ArmIs("deadtarget");
}

bool KillSelf(void* me) {
    ue_wrap::ParamFrame f(me ? R::FindDispatchFunctionCached(R::ClassOf(me), L"kill") : nullptr);
    return f.valid() && ue_wrap::Call(me, f);
}

void DeadTargetStep(coop::net::Session& /*session*/, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    auto& reg = coop::players::Registry::Get();
    static bool s_killed = false;
    if (!host && reg.LocalPeerId() == 1 && !s_killed && t >= 60000u) {
        s_killed = true;
        // A bare kill: its health stays, so the host reads its death by the pose's dead bit.
        UE_LOGI("[DEADTARGET] slot 1: its own kill, its health left (ok=%d)", KillSelf(me) ? 1 : 0);
    }
    if (!host) return;
    if (!s_killed && t >= 100000u) {
        s_killed = true;
        UE_LOGI("[DEADTARGET] host: its own kill (ok=%d)", KillSelf(me) ? 1 : 0);
    }
    static bool s_hostDead = false, s_slot1Dead = false, s_slot2Died = false;
    static uint64_t s_report = 0;
    if (t < 60000u || t > 141000u || t < s_report) return;
    s_report = t + 1000u;
    const bool a0 = reg.SlotAlive(0), a1 = reg.SlotAlive(1), a2 = reg.SlotAlive(2);
    if (!a1 && reg.Puppet(1)) s_slot1Dead = true;
    if (!a0) s_hostDead = true;
    if (!a2 && reg.Puppet(2) && reg.LifeOf(2) == coop::players::PuppetLife::Dead) s_slot2Died = true;
    // The lanes that pick a player of their own: no pick may be a dead one, and none is empty while anybody lives.
    static uint32_t s_deadPicked = 0, s_nobody = 0;
    const uint64_t dead = (a0 ? 0u : 1u) | (a1 ? 0u : 2u) | (a2 ? 0u : 4u);
    const uint64_t picks[] = {coop::furfur_haunt::DevTargets(), coop::madness_sync::DevTargets(), coop::shared_scare_sync::DevTargets()};
    for (const uint64_t p : picks) {
        if (p & dead) ++s_deadPicked;
        if (!p && (a0 || a1 || a2)) ++s_nobody;
    }
    UE_LOGI("[DEADTARGET] host t=%llu: alive host %d, slot 1 %d, slot 2 %d; may be picked: furfur %llx, madness %llx, noiser %llx",
            static_cast<unsigned long long>(t / 1000u), a0 ? 1 : 0, a1 ? 1 : 0, a2 ? 1 : 0, static_cast<unsigned long long>(picks[0]),
            static_cast<unsigned long long>(picks[1]), static_cast<unsigned long long>(picks[2]));
    if (t >= 140000u) {
        const bool pass = s_slot1Dead && s_hostDead && !s_slot2Died && !s_deadPicked && !s_nobody;
        UE_LOGI("[DEADTARGET] verdict %s -- slot 1's death read %d, the host's %d, slot 2 read dead %d; a dead player pickable %u, "
                "nobody pickable %u", pass ? "PASS" : "FAIL", s_slot1Dead ? 1 : 0, s_hostDead ? 1 : 0, s_slot2Died ? 1 : 0, s_deadPicked,
                s_nobody);
        ArmDone();
    }
}

// VOTVCOOP_ENTITY_PROBE=badsundeath: a client killed by the Bad Sun comes back to a working game. The sun's widget hurts
// the local player whenever a trace from its camera back along the sun's direction is clear (it stands in the open),
// and at 0 health spawns the game-over text sequence (gameover_C), whose travel to the menu coop/player/run_end_travel
// refuses and coop/player/death_revive answers with a revive. HOST, once slot 1 lives and t >= 45 s: slot 1 sent to the
// KPP gate, under open sky; 3 s later the clock to 08:00 and the gamemode's Spawn Bad Sun (active at once). Slot 1: 5 s
// after its sun's copy appears, its health to 10; every 2 s (`[BADSUNDEATH]`) its health, dead flag, place, the black
// screens and blurs on its viewport and its view target, with screenshots at its death, 20 s after it and 10 s after its
// respawn. 15 s after the respawn a 3 m walk by the bot director; the verdict: the game-over sequence ran, the walk
// arrived, no black screen or game-over screen is on the viewport, no sequence is left, the view is its own player's and
// the game is not paused.
// The game-over screens on this viewport (ui_gameoverscreen_C, by its own IsInViewport) and the live sequences.
int GameOverOnScreen(int& sequences) {
    int on = 0;
    sequences = 0;
    for (void* o : R::FindObjectsByClass(L"gameover_C"))
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) ++sequences;
    for (void* w : R::FindObjectsByClass(L"ui_gameoverscreen_C")) {
        if (!w || !R::IsLive(w) || R::NameStartsWith(R::NameOf(w), L"Default__")) continue;
        ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(w), L"IsInViewport"));
        if (f.valid() && ue_wrap::Call(w, f) && f.Get<bool>(L"ReturnValue")) ++on;
    }
    return on;
}

bool BadSunDeathMode() {
    return ArmIs("badsundeath");
}

void BadSunDeathStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    auto& reg = coop::players::Registry::Get();
    static int s_hostStep = 0;
    static uint64_t s_sentAt = 0;
    if (host) {
        if (s_hostStep == 0 && t >= 45000u && reg.SlotAlive(1)) {
            s_hostStep = 1;
            s_sentAt = t;
            UE_LOGI("[BADSUNDEATH] host: slot 1 sent to the KPP gate, under open sky (ok=%d)",
                    coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{-37695.f, 69978.f, 6420.f}, ue_wrap::FRotator{}) ? 1 : 0);
        } else if (s_hostStep == 1 && t >= s_sentAt + 3000u) {
            s_hostStep = 2;
            const bool clock = coop::dev::set_clock::ApplyTimeFraction((8 * 60) / 1440.f);
            UE_LOGI("[BADSUNDEATH] host: clock to 08:00 (ok=%d), Spawn Bad Sun (ok=%d)", clock ? 1 : 0,
                    ue_wrap::bad_sun::CallSpawn() ? 1 : 0);
        }
        static uint64_t s_next = 0;
        if (s_hostStep >= 2 && t >= s_next && t < s_sentAt + 400000u) {
            s_next = t + 5000u;
            UE_LOGI("[BADSUNDEATH] host t=%llu: slot 1 alive %d", static_cast<unsigned long long>(t / 1000u), reg.SlotAlive(1) ? 1 : 0);
        }
        return;
    }
    if (reg.LocalPeerId() != 1 || !me) return;
    static uint64_t s_firstSun = 0, s_diedAt = 0, s_backAt = 0, s_next = 0;
    static bool s_shot20 = false, s_shotBack = false, s_done = false;
    static std::shared_ptr<coop::director::BackgroundWalk> s_walk;
    static void* s_pawnAtDeath = nullptr;
    void* sun = nullptr;
    for (void* o : R::FindObjectsByClass(L"badSun_C"))
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) sun = o;
    if (!s_firstSun && sun) {
        s_firstSun = t;
        ue_wrap::FVector sat{};
        E::TryGetActorLocation(sun, sat);
        UE_LOGI("[BADSUNDEATH] slot 1: a Bad Sun at (%.0f,%.0f,%.0f)", sat.X, sat.Y, sat.Z);
    }
    if (!s_firstSun || s_done) return;
    // VOTVCOOP_BADSUN_SCRIPT_OUT: 5 s after the sun's copy appears, its widget's script (ui_badsun_C, loaded by then) as text.
    static bool s_dumped = false;
    if (!s_dumped && t >= s_firstSun + 5000u) {
        s_dumped = true;
        const std::string out = coop::config::ReadEnv("VOTVCOOP_BADSUN_SCRIPT_OUT");
        void* const cls = out.empty() ? nullptr : R::FindClass(L"ui_badsun_C");
        if (cls) {
            std::ofstream f(out, std::ios::binary | std::ios::trunc);
            for (const R::ObjectRef& o : R::ChildObjectsOf(cls)) {
                if (o.className != L"Function") continue;
                const ue_wrap::script_fingerprint::Result r = ue_wrap::script_fingerprint::Of(o.object);
                f << "=== " << std::string(o.name.begin(), o.name.end()) << "\n" << r.text << "\n";
            }
        }
        UE_LOGI("[BADSUNDEATH] slot 1: ui_badsun_C's script %s", cls ? "written" : "not written (no path or class)");
    }
    float health = -1.f, dead = 0.f;
    ue_wrap::vitals::Read(ue_wrap::vitals::Field::Health, &health);
    ue_wrap::vitals::Read(ue_wrap::vitals::Field::Dead, &dead);
    const bool isDead = dead != 0.f || health <= 0.f;
    // 5 s after the sun's copy appears its health goes to 10, so its own sun damage (2-3 a hit in the open) ends it soon.
    static bool s_lowered = false;
    if (!s_lowered && t >= s_firstSun + 5000u) {
        s_lowered = true;
        UE_LOGI("[BADSUNDEATH] slot 1: health to 10 (ok=%d)", ue_wrap::vitals::Write(ue_wrap::vitals::Field::Health, 10.f) ? 1 : 0);
    }
    // The run-ending the sun's kill spawns: its game-over text sequence (gameover_C), whose travel to the menu is refused.
    static bool s_sawGameover = false;
    if (!s_sawGameover && !R::FindObjectsByClass(L"gameover_C").empty()) {
        for (void* o : R::FindObjectsByClass(L"gameover_C"))
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) s_sawGameover = true;
        if (s_sawGameover) UE_LOGI("[BADSUNDEATH] slot 1: the game-over sequence began at t=%llu", static_cast<unsigned long long>(t / 1000u));
    }
    if (isDead && !s_diedAt) {
        s_diedAt = t;
        s_pawnAtDeath = me;
        UE_LOGI("[BADSUNDEATH] slot 1: dead at t=%llu (screenshot=%d)", static_cast<unsigned long long>(t / 1000u),
                harness::screenshot::Capture(L"badsun-death") ? 1 : 0);
    }
    if (s_diedAt && !s_shot20 && t >= s_diedAt + 20000u) {
        s_shot20 = true;
        UE_LOGI("[BADSUNDEATH] slot 1: 20 s after its death (screenshot=%d)", harness::screenshot::Capture(L"badsun-after20") ? 1 : 0);
    }
    if (s_diedAt && !isDead && !s_backAt) {
        s_backAt = t;
        UE_LOGI("[BADSUNDEATH] slot 1: alive again at t=%llu, %llu s after its death; pawn %s", static_cast<unsigned long long>(t / 1000u),
                static_cast<unsigned long long>((t - s_diedAt) / 1000u), me == s_pawnAtDeath ? "the same" : "a new one");
    }
    if (s_backAt && !s_shotBack && t >= s_backAt + 10000u) {
        s_shotBack = true;
        UE_LOGI("[BADSUNDEATH] slot 1: 10 s after its respawn (screenshot=%d)", harness::screenshot::Capture(L"badsun-respawn10") ? 1 : 0);
    }
    if (s_backAt && !s_walk && t >= s_backAt + 15000u) {
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_walk = coop::director::StartBackgroundWalk(ue_wrap::FVector{at.X + 300.f, at.Y, at.Z}, 100.f, 30, false, nullptr, false, true);
        UE_LOGI("[BADSUNDEATH] slot 1: a 3 m walk from (%.0f,%.0f,%.0f)", at.X, at.Y, at.Z);
    }
    const ue_wrap::engine::ScreenState scr = ue_wrap::engine::ReadScreenState();
    if (s_walk && s_walk->state.load() != 0) {
        const bool arrived = s_walk->state.load() == 1;
        const bool clear = scr.blackOnScreen == 0;
        const bool own = scr.viewTarget.find(L"mainPlayer") != std::wstring::npos;
        const bool paused = E::IsGamePaused();
        int sequences = 0;
        const int overOn = GameOverOnScreen(sequences);
        const bool pass = s_sawGameover && arrived && clear && own && !paused && overOn == 0 && sequences == 0;
        UE_LOGI("[BADSUNDEATH] verdict %s -- the sun's game-over sequence %s; after the respawn the walk %s, black screens on the "
                "viewport %d, game-over screens on it %d, sequences left %d, view target '%ls', paused %d", pass ? "PASS" : "FAIL",
                s_sawGameover ? "ran" : "never ran", arrived ? "arrived" : "did not arrive", scr.blackOnScreen, overOn, sequences,
                scr.viewTarget.c_str(), paused ? 1 : 0);
        UE_LOGI("[BADSUNDEATH] slot 1: at the verdict (screenshot=%d)", harness::screenshot::Capture(L"badsun-verdict") ? 1 : 0);
        ArmDone();
        s_done = true;
        return;
    }
    if (t < s_next) return;
    s_next = t + 2000u;
    ue_wrap::FVector at{};
    E::TryGetActorLocation(me, at);
    int sequences = 0;
    const int overOn = GameOverOnScreen(sequences);
    UE_LOGI("[BADSUNDEATH] slot 1 t=%llu: health %.0f dead %d at (%.0f,%.0f,%.0f); black %d on screen %d, blur %d; game-over screens "
            "on screen %d, sequences %d; view '%ls'", static_cast<unsigned long long>(t / 1000u), health, dead != 0.f ? 1 : 0, at.X, at.Y,
            at.Z, scr.blackLive, scr.blackOnScreen, scr.blurOnScreen, overOn, sequences, scr.viewTarget.c_str());
}

}  // namespace coop::dev::entity_probe::detail
