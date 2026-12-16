// src/coop/dev/entity_probe_18.cpp -- part 18 of entity_probe (see coop/dev/entity_probe.h); its arms are told where
// each is defined. TEST-ONLY.

#include "entity_probe_detail.h"   // co-located private header

#include "coop/player/player_hit.h"
#include "ue_wrap/actors/puppet.h"
#include "ue_wrap/core/script_gate.h"

#include <string>

namespace coop::dev::entity_probe::detail {

// VOTVCOOP_CHURCH_STORM=1, HOST from the lightning probe on: the angry outside church's own bolt at the host's player
// (its `angry` set, then fireLightningAtPlayer), three times 3 s apart.
void ChurchBolts(uint64_t t) {
    static const bool s_storm = coop::config::ReadEnv("VOTVCOOP_CHURCH_STORM") == "1";
    static int s_n = 0;
    static uint64_t s_next = 0;
    if (!s_storm || s_n >= 3 || t < s_next) return;
    s_next = t + 3000u;
    ++s_n;
    void* church = nullptr;
    for (void* o : R::FindObjectsByClass(L"outsideChurch_C"))
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) church = o;
    int32_t off = -1;
    uint8_t mask = 0;
    const bool angry = church && R::FindBoolProperty(R::ClassOf(church), L"angry", off, mask) && off >= 0;
    if (angry) static_cast<uint8_t*>(church)[off] |= mask;
    ue_wrap::ParamFrame f(church ? R::FindDispatchFunctionCached(R::ClassOf(church), L"fireLightningAtPlayer") : nullptr);
    const bool ran = f.valid() && ue_wrap::Call(church, f);
    UE_LOGI("[CHURCH] host: the angry church's bolt %d (church=%d angry=%d ran=%d)", s_n, church ? 1 : 0, angry ? 1 : 0,
            ran ? 1 : 0);
}

void ChurchStep(bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static int s_did = 0;
    static ue_wrap::FVector s_base{};
    const auto count = [](const wchar_t* cls) {
        int n = 0;
        for (void* o : R::FindObjectsByClass(cls)) n += o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__");
        return n;
    };
    const auto church = []() -> void* {
        for (void* o : R::FindObjectsByClass(L"church_C"))
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) return o;
        return nullptr;
    };
    if (host && s_did == 0 && t >= 60000u) {
        s_did = 1;
        E::TryGetActorLocation(me, s_base);
        // Its own wander (tp): a random place on the ground while it is not seen, which prank_sync watches.
        UE_LOGI("[CHURCH] host: the church's own wander (tp ran=%d)", BaskCall(church(), L"tp") ? 1 : 0);
    } else if (host && s_did == 1 && t >= 66000u) {
        s_did = 2;
        UE_LOGI("[CHURCH] host: a lightning probe (ok=%d)",
                SpawnStamped(L"lightningHeightAnalyzer_C", ue_wrap::FVector{s_base.X + 1500.f, s_base.Y, s_base.Z}) ? 1 : 0);    } else if (host && s_did == 2 && t >= 72000u) {
        s_did = 3;
        UE_LOGI("[CHURCH] host: a green fire (ok=%d)",
                SpawnStamped(L"greenfire_C", ue_wrap::FVector{s_base.X + 600.f, s_base.Y, s_base.Z}) ? 1 : 0);
    } else if (host && s_did == 3 && t >= 84000u) {
        s_did = 4;
        UE_LOGI("[CHURCH] host: the green fire ended (ok=%d)", E::DestroyActor(Tools2NearestOf(L"greenfire_C", s_base, 3000.f)) ? 1 : 0);
    }
    if (host && s_did >= 2) ChurchBolts(t);
    static uint64_t s_report = 0;
    if (t < 62000u || t > 102000u || t < s_report) return;
    s_report = t + 2000u;
    ue_wrap::FVector at{};
    if (void* const c = church()) E::TryGetActorLocation(c, at);
    UE_LOGI("[CHURCH] %s t=%llu: church at (%.0f, %.0f, %.0f) | green fires %d | strikes %d | probes %d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), at.X, at.Y, at.Z, count(L"greenfire_C"), count(L"lightningStrike_C"),
            count(L"lightningHeightAnalyzer_C"));
    if (host && t >= 100000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=apparitions: the world's movers the host's, the falling sky each player's (coop/world/prank_sync).
// HOST 60 s: the wandering graffiti moved 3 m; 66 s: the falling sky's trigger touched by slot 1's puppet (refused).
// Every peer, each 2 s from 62 s (`[APPAR]`): the graffiti's place, falling-sky triggers and skies, mannequin movers,
// spookers.
bool ApparMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "apparitions";
    return v;
}

void ApparStep(bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static int s_did = 0;
    const auto first = [](const wchar_t* cls) -> void* {
        for (void* o : R::FindObjectsByClass(cls))
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) return o;
        return nullptr;
    };
    const auto count = [](const wchar_t* cls) {
        int n = 0;
        for (void* o : R::FindObjectsByClass(cls)) n += o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__");
        return n;
    };
    if (host && s_did == 0 && t >= 60000u) {
        s_did = 1;
        void* const g = first(L"rorGraf_C");
        ue_wrap::FVector at{};
        const bool ok = g && E::TryGetActorLocation(g, at) && E::SetActorLocation(g, ue_wrap::FVector{at.X + 300.f, at.Y, at.Z});
        UE_LOGI("[APPAR] host: the graffiti moved 3 m (ok=%d)", ok ? 1 : 0);
    } else if (host && s_did == 1 && t >= 66000u) {
        s_did = 2;
        coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(1);
        void* const body = rp && rp->valid() ? rp->GetActor() : nullptr;
        void* const trig = first(L"triggerFallingSky_C");
        const bool ran = body && BaskCall(trig,
            L"BndEvt__triggerFallingSky_Sphere_K2Node_ComponentBoundEvent_0_ComponentBeginOverlapSignature__DelegateSignature",
            [&](ue_wrap::ParamFrame& f) { f.Set<void*>(L"OtherActor", body); });
        UE_LOGI("[APPAR] host: slot 1's puppet touches the falling sky's trigger (trigger=%d ran=%d)", trig ? 1 : 0, ran ? 1 : 0);
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 90000u || t < s_report) return;
    s_report = t + 2000u;
    ue_wrap::FVector at{};
    if (void* const g = first(L"rorGraf_C")) E::TryGetActorLocation(g, at);
    UE_LOGI("[APPAR] %s t=%llu: graffiti at (%.0f, %.0f, %.0f) | sky triggers %d, skies %d | mannequin movers %d | spookers %d",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), at.X, at.Y, at.Z, count(L"triggerFallingSky_C"),
            count(L"skyFallingEvent_C"), count(L"mannequinTp_C"), count(L"spooker_C"));
    if (host && t >= 88000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=hunt: the host's hunters go for the nearest player (coop/creatures/hunt_target). HOST 60 s: slot 1
// sent 25 m away; 64 s: a wasp swarm 5 m from slot 1 and a Krampus 1 m from it, in its attack radius; 96 s: both ended. Every peer, each 2 s from 62 s
// (`[HUNT]`): the swarm's and the Krampus's distance to the host's player and to slot 1's, and the player Krampus's attack
// radius stabs (its `stabplayer`: the host, slot 1 or none yet; Ghezra/Multivoid issue 81). VOTVCOOP_HUNT_CHASE=1: the
// Krampus is born 15 m past slot 1 (40 m from the host) and left to run, so the report shows whom its chase closes on.
bool HuntMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "hunt";
    return v;
}

void HuntStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static int s_did = 0;
    static ue_wrap::FVector s_base{};
    const ue_wrap::FVector away{s_base.X + 2500.f, s_base.Y, s_base.Z + 20.f};
    if (host && s_did == 0 && t >= 60000u) {
        s_did = 1;
        E::TryGetActorLocation(me, s_base);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_base.X + 2500.f, s_base.Y, s_base.Z + 20.f}, ue_wrap::FRotator{});
        UE_LOGI("[HUNT] host: slot 1 sent 25 m away");
    } else if (host && s_did == 1 && t >= 64000u) {
        s_did = 2;
        const bool w = SpawnStamped(L"waspSwarm_C", ue_wrap::FVector{away.X + 300.f, away.Y + 300.f, away.Z + 100.f}) != nullptr;
        // Krampus beside slot 1's puppet where it stands (not the point it was sent to), inside its attack radius.
        coop::RemotePlayer* const rp1 = coop::players::Registry::Get().Puppet(1);
        ue_wrap::FVector p1at = away;
        if (rp1 && rp1->valid()) E::TryGetActorLocation(rp1->GetActor(), p1at);
        static const bool s_chase = coop::config::ReadEnv("VOTVCOOP_HUNT_CHASE") == "1";
        const bool k = SpawnStamped(L"npc_krampus_C", ue_wrap::FVector{p1at.X + (s_chase ? 1500.f : 80.f), p1at.Y, p1at.Z + 20.f}) !=
                       nullptr;
        if (s_chase) s_did = 4;   // no freeze, no forced overlap: the chase runs on its own
        UE_LOGI("[HUNT] host: a wasp swarm (ok=%d) and a Krampus (ok=%d) by slot 1", w ? 1 : 0, k ? 1 : 0);
    } else if (host && s_did == 2 && t >= 67000u) {
        // Served by now. Krampus is frozen on slot 1's puppet, then its own playeroverlap runs: its stab takes the player its
        // lib.getMainPlayer read names (slot 1 when served; the host, out of sight here, under hunt_stab_off).
        s_did = 3;
        coop::RemotePlayer* const rp1 = coop::players::Registry::Get().Puppet(1);
        void* const kr = Tools2NearestOf(L"npc_krampus_C", away, 1e6f);
        ue_wrap::FVector p1at{};
        bool moved = rp1 && rp1->valid() && kr && E::TryGetActorLocation(rp1->GetActor(), p1at);
        if (moved) {
            ue_wrap::puppet::DisableCharacterTicks(kr);
            moved = E::SetActorLocation(kr, ue_wrap::FVector{p1at.X + 60.f, p1at.Y, p1at.Z + 20.f});
        }
        UE_LOGI("[HUNT] host: Krampus frozen on slot 1 (ok=%d)", moved ? 1 : 0);
    } else if (host && s_did == 3 && t >= 69000u) {
        s_did = 4;
        void* const kr = Tools2NearestOf(L"npc_krampus_C", away, 1e6f);
        // Its stab runs only in mode 0 or 1 (walking); one frozen mid-leap is in another.
        const int32_t modeOff = kr ? R::FindPropertyOffset(R::ClassOf(kr), L"mode") : -1;
        if (modeOff >= 0) static_cast<uint8_t*>(kr)[modeOff] = 0;
        ue_wrap::ParamFrame f(kr ? R::FindDispatchFunctionCached(R::ClassOf(kr), L"playeroverlap") : nullptr);
        const bool ran = f.valid() && ue_wrap::Call(kr, f);
        UE_LOGI("[HUNT] host: Krampus's playeroverlap run (ok=%d)", ran ? 1 : 0);
    } else if (host && s_did == 4 && t >= 96000u) {
        s_did = 5;
        E::DestroyActor(Tools2NearestOf(L"waspSwarm_C", away, 1e6f));
        E::DestroyActor(Tools2NearestOf(L"npc_krampus_C", away, 1e6f));
        UE_LOGI("[HUNT] host: both ended");
    }
    if (!host || s_did < 2) return;
    static uint64_t s_report = 0;
    if (t < 62000u || t > 100000u || t < s_report) return;
    s_report = t + 2000u;
    coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(1);
    void* const p1 = rp && rp->valid() ? rp->GetActor() : nullptr;
    const auto dist = [](void* a, void* b) {
        ue_wrap::FVector p{}, q{};
        if (!a || !b || !E::TryGetActorLocation(a, p) || !E::TryGetActorLocation(b, q)) return -1.f;
        return std::sqrt((p.X - q.X) * (p.X - q.X) + (p.Y - q.Y) * (p.Y - q.Y) + (p.Z - q.Z) * (p.Z - q.Z)) / 100.f;
    };
    void* const w = Tools2NearestOf(L"waspSwarm_C", away, 1e6f);
    void* const k = Tools2NearestOf(L"npc_krampus_C", away, 1e6f);
    void* const* const stab = k ? ProbeRef(k, L"stabplayer") : nullptr;
    const char* const stabs = !stab || !*stab ? "none" : *stab == me ? "THE HOST" : *stab == p1 ? "slot 1" : "another";
    UE_LOGI("[HUNT] host t=%llu: swarm to host %.1f m, to slot 1 %.1f m | Krampus to host %.1f m, to slot 1 %.1f m, stabs %s",
            static_cast<unsigned long long>(t / 1000u), dist(w, me), dist(w, p1), dist(k, me), dist(k, p1), stabs);
    if (t >= 98000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=krampushit: whether a client's copy of a Krampus hurts that client (Ghezra/Multivoid bg436: every
// player). HOST, once both clients' worlds are ready (or 180 s): slots 1 and 2 sent 25 m away, 1.2 m apart; 6 s on, a
// Krampus 4 m from them, held there (its own ticks off), so the host's own stab takes no one; 40 s on, it ends. CLIENT, 8 s
// and 20 s after its copy appears: the copy's own playerOverlap is run (its stab target: getMainPlayer, this machine's
// player) and this player steps onto the copy, so the copy's stab radius begins to overlap it. Every peer counts the
// punches on its own player (mainPlayer_C::punch): delivered (the host's hit, applied by player_hit) or its own (a copy's),
// each 3 s (`[KHIT]`). Fixed: a copy punches no one (own 0). Red: krampus_park_off, the copy stabs its player.
bool KrampusHitMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "krampushit";
    return v;
}

namespace {

UE_FACT_FN(kRowKhitPunch, "entity_probe", L"mainPlayer_C", L"punch", Declared);
constexpr int kTagKhit = 0x4B484954;   // 'KHIT'
uint32_t g_khitDelivered = 0, g_khitOwn = 0;
std::wstring g_khitLastBy;

ue_wrap::script_gate::Verdict KhitPre(const ue_wrap::script_gate::Call& c) {
    if (!c.object || !coop::players::Registry::Get().IsLocal(c.object)) return ue_wrap::script_gate::Verdict::Run;
    if (coop::player_hit::InApply()) {
        ++g_khitDelivered;
    } else {
        ++g_khitOwn;
        g_khitLastBy = c.callerObject ? R::ClassNameOf(c.callerObject) : L"?";
    }
    return ue_wrap::script_gate::Verdict::Run;
}

}  // namespace

void KrampusHitStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    namespace sg = ue_wrap::script_gate;
    static bool s_watched = false;
    if (!s_watched) {
        s_watched = true;
        UE_LOGI("[KHIT] %s: the punch watch %s", host ? "host" : "client",
                sg::WatchName(kRowKhitPunch, kTagKhit, &KhitPre, nullptr) ? "taken" : "REFUSED");
    }
    sg::ResolvePendingNames();
    static int s_did = 0;
    static uint64_t s_at = 0;
    static ue_wrap::FVector s_away{};
    if (host && s_did == 0 && t >= 60000u &&
        ((session.IsSlotWorldReady(1) && session.IsSlotWorldReady(2)) || t >= 180000u)) {
        s_did = 1;
        s_at = t;
        ue_wrap::FVector base{};
        E::TryGetActorLocation(me, base);
        s_away = ue_wrap::FVector{base.X + 2500.f, base.Y, base.Z + 20.f};
        const bool a = coop::teleport_client::OrderToPose(session, 1, s_away, ue_wrap::FRotator{});
        const bool b = coop::teleport_client::OrderToPose(session, 2, ue_wrap::FVector{s_away.X, s_away.Y + 120.f, s_away.Z},
                                                          ue_wrap::FRotator{});
        UE_LOGI("[KHIT] host: slots 1 and 2 sent 25 m away (ok=%d%d)", a ? 1 : 0, b ? 1 : 0);
    } else if (host && s_did == 1 && t >= s_at + 6000u) {
        s_did = 2;
        s_at = t;
        const bool k = SpawnStamped(L"npc_krampus_C", ue_wrap::FVector{s_away.X + 400.f, s_away.Y + 60.f, s_away.Z}) != nullptr;
        UE_LOGI("[KHIT] host: a Krampus 4 m from slots 1 and 2 (ok=%d)", k ? 1 : 0);
    } else if (host && s_did == 2 && t >= s_at + 3000u) {
        // Held where it was made, 4 m off: the host's own stab radius reaches no one.
        static uint64_t s_hold = 0;
        if (t >= s_hold) {
            s_hold = t + 500u;
            void* const kr = Tools2NearestOf(L"npc_krampus_C", s_away, 1e6f);
            if (kr) {
                ue_wrap::puppet::DisableCharacterTicks(kr);
                E::SetActorLocation(kr, ue_wrap::FVector{s_away.X + 400.f, s_away.Y + 60.f, s_away.Z});
            }
        }
        if (t >= s_at + 40000u) {
            s_did = 3;
            E::DestroyActor(Tools2NearestOf(L"npc_krampus_C", s_away, 1e6f));
            UE_LOGI("[KHIT] host: the Krampus ended");
        }
    }
    // CLIENT: onto its own copy, after the copy's own target read, twice.
    static uint64_t s_seen = 0;
    static int s_steps = 0;
    if (!host && s_steps < 2) {
        void* const kr = Tools2NearestOf(L"npc_krampus_C", ue_wrap::FVector{}, 1e9f);
        if (kr && !s_seen) s_seen = t;
        if (kr && t >= s_seen + (s_steps == 0 ? 8000u : 20000u)) {
            const int32_t modeOff = R::FindPropertyOffset(R::ClassOf(kr), L"mode");
            if (modeOff >= 0) static_cast<uint8_t*>(kr)[modeOff] = 0;
            ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(kr), L"playeroverlap"));
            const bool ran = f.valid() && ue_wrap::Call(kr, f);
            ue_wrap::FVector at{};
            E::TryGetActorLocation(kr, at);
            const bool moved = E::TeleportTo(me, ue_wrap::FVector{at.X - 70.f, at.Y, at.Z + 10.f}, ue_wrap::FRotator{});
            ++s_steps;
            UE_LOGI("[KHIT] client: step %d onto its Krampus copy (its playerOverlap ran %d, moved %d)", s_steps, ran ? 1 : 0,
                    moved ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 240000u || t < s_report) return;
    s_report = t + 3000u;
    const uint8_t slot = coop::players::Registry::Get().LocalPeerId();
    UE_LOGI("[KHIT] slot %u t=%llu: punched delivered %u, own %u%s%ls", static_cast<unsigned>(slot),
            static_cast<unsigned long long>(t / 1000u), g_khitDelivered, g_khitOwn, g_khitOwn ? " (last by " : "",
            g_khitOwn ? (g_khitLastBy + L")").c_str() : L"");
    if (host && s_did == 3 && t >= s_at + 4000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=charge: the two battery chargers. HOST 60 s: a battery charger 2 m before it, powered, slot 1 at
// 20; a car battery charger 1.5 m to its side, its cord in by its own cordPlugged; an ATV battery beside that at 10.
// Slot 1, 80 s: its take of the battery charger's slot 1 (lookingAt 0, its press); 95 s: both clips of the car charger on
// the battery, red on red and blue on blue. Every peer, each 5 s from 62 s (`[CHARGE]`): the charger's slots, powered and
// plugged; the car charger's clips, done and cord; the battery's charge and pins.
bool ChargeMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "charge";
    return v;
}

bool ProbeSetBool(void* o, const wchar_t* n, bool v) {
    int32_t off = -1;
    uint8_t mask = 0;
    if (!o || !R::FindBoolProperty(R::ClassOf(o), n, off, mask) || off < 0) return false;
    uint8_t& b = static_cast<uint8_t*>(o)[off];
    b = v ? static_cast<uint8_t>(b | mask) : static_cast<uint8_t>(b & ~mask);
    return true;
}

int ProbeGetBool(void* o, const wchar_t* n) {
    int32_t off = -1;
    uint8_t mask = 0;
    if (!o || !R::FindBoolProperty(R::ClassOf(o), n, off, mask) || off < 0) return -1;
    return (static_cast<uint8_t*>(o)[off] & mask) ? 1 : 0;
}

float ProbeGetFloat(void* o, const wchar_t* n) {
    const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), n) : -1;
    float v = -99.f;
    if (off >= 0) std::memcpy(&v, static_cast<uint8_t*>(o) + off, sizeof(v));
    return v;
}

void** ProbeRef(void* o, const wchar_t* n) {
    const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), n) : -1;
    return off >= 0 ? reinterpret_cast<void**>(static_cast<uint8_t*>(o) + off) : nullptr;
}

unsigned ProbeEid(void* o) {
    return o && R::IsLive(o) ? static_cast<unsigned>(coop::element::Registry::Get().EidForActor(o)) : 0u;
}

void ChargeStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_haveBase = false;
    static int s_step = 0;
    auto spot = [&](int k) {
        return ue_wrap::FVector{s_base.X, s_base.Y + 150.f * static_cast<float>(k), s_base.Z + 30.f};
    };
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 200.f, at.Y, at.Z};
        s_haveBase = true;
        void* const ch = SpawnStamped(L"prop_batteryCharger_C", spot(0));
        void* const car = SpawnStamped(L"prop_carBatteryCharger_C", spot(1));
        void* const bat = SpawnStamped(L"prop_atvcarbattery_C", spot(2));
        const bool b1 = SetFloat(ch, L"b1", 20.f) && ProbeSetBool(ch, L"powered", true);
        // The cord's own event: it sets `plugged` and turns the charger's tick on, which the flag alone does not.
        ue_wrap::ParamFrame cf(car ? R::FindDispatchFunctionCached(R::ClassOf(car), L"cordPlugged") : nullptr);
        const bool cord = cf.valid() && ue_wrap::Call(car, cf);
        const bool charge = SetFloat(bat, L"battery", 10.f);
        UE_LOGI("[CHARGE] host: laid charger=%d car=%d battery=%d (slot 1 at 20 and powered=%d, cord=%d, charge 10=%d)",
                ch ? 1 : 0, car ? 1 : 0, bat ? 1 : 0, b1 ? 1 : 0, cord ? 1 : 0, charge ? 1 : 0);
        for (int k = 1; k <= 2; ++k)
            coop::teleport_client::OrderToPose(session, k, ue_wrap::FVector{at.X + 80.f, at.Y + 60.f * k, at.Z + 20.f},
                                               ue_wrap::FRotator{});
    }
    if (!host && !s_haveBase) {
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 200.f, at.Y, at.Z};
                s_haveBase = WireNearest(L"prop_batteryCharger_C", spot(0)) != nullptr;
            }
        }
    }
    if (!s_haveBase) return;
    void* const ch = WireNearest(L"prop_batteryCharger_C", spot(0));
    void* const car = WireNearest(L"prop_carBatteryCharger_C", spot(1));
    void* const bat = WireNearest(L"prop_atvcarbattery_C", spot(2));
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        if (s_step == 0 && t >= 80000u && ch) {
            s_step = 1;
            const int32_t lo = R::FindPropertyOffset(R::ClassOf(ch), L"lookingAt");
            if (lo >= 0) *reinterpret_cast<int32_t*>(static_cast<uint8_t*>(ch) + lo) = 0;
            ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(ch), L"actionOptionIndex"));
            bool ran = false;
            if (f.valid()) {
                f.Set<void*>(L"player", me);
                f.Set<uint8_t>(L"action", 4);
                ran = ue_wrap::Call(ch, f);
            }
            UE_LOGI("[CHARGE] slot 1: its take of the charger's slot 1 (lookingAt=%d, ran=%d)", lo >= 0 ? 1 : 0, ran ? 1 : 0);
        }
        if (s_step == 1 && t >= 95000u && car && bat) {
            s_step = 2;
            void** const red = ProbeRef(car, L"carBatteryRed");
            void** const blue = ProbeRef(car, L"carBatteryBlue");
            if (red) *red = bat;
            if (blue) *blue = bat;
            const bool ok = red && blue && ProbeSetBool(car, L"pluggedRedToRed", true) &&
                            ProbeSetBool(car, L"pluggedBlueToRed", false);
            // The release's own end: used runs Setup (setBulb with it), which car_charger_sync watches.
            UE_LOGI("[CHARGE] slot 1: both clips of the car charger on the battery, red on red (ok=%d, setup=%d)", ok ? 1 : 0,
                    BaskCall(car, L"Setup") ? 1 : 0);
        }
    }
    static uint64_t s_next = 0;
    if (t < 62000u || t > 200000u || t < s_next) return;
    s_next = t + 5000u;
    void** const red = ProbeRef(car, L"carBatteryRed");
    void** const blue = ProbeRef(car, L"carBatteryBlue");
    const int32_t po = ch ? R::FindPropertyOffset(R::ClassOf(ch), L"plugged") : -1;
    UE_LOGI("[CHARGE] %s t=%llu: charger eid=%u slots %.1f %.1f %.1f %.1f powered=%d plugged=%d | car eid=%u red=%u "
            "blue=%u redToRed=%d blueToRed=%d done=%d cord=%d | battery eid=%u charge=%.2f pins %d/%d",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), ProbeEid(ch), ProbeGetFloat(ch, L"b1"),
            ProbeGetFloat(ch, L"b2"), ProbeGetFloat(ch, L"b3"), ProbeGetFloat(ch, L"b4"), ProbeGetBool(ch, L"powered"),
            po >= 0 ? *reinterpret_cast<int32_t*>(static_cast<uint8_t*>(ch) + po) : -1, ProbeEid(car),
            ProbeEid(red ? *red : nullptr), ProbeEid(blue ? *blue : nullptr), ProbeGetBool(car, L"pluggedRedToRed"),
            ProbeGetBool(car, L"pluggedBlueToRed"), ProbeGetBool(car, L"doneCharging"), ProbeGetBool(car, L"plugged"),
            ProbeEid(bat), ProbeGetFloat(bat, L"battery"), ProbeGetBool(bat, L"plugged_red"),
            ProbeGetBool(bat, L"plugged_blue"));
    if (host && t >= 160000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=spray: the save's fridge's doors and a pressure washer's spray. Every peer, 35 s: the save's fridge
// nearest the host's spot and the cleanable stain nearest it. Slot 1: 40 s beside the fridge; 50 s its open of the bottom
// door, 58 s its close; the host 64 s its open of the top door, 72 s its close. Slot 1: 80 s 3 m from the stain, a pressure
// washer in its hand, filled; 82-90 s its left button held at the stain. The host: 96 s the same, 98-106 s. Every peer, each
// 2 s (`[SPRAY]`): each door's `opened`, the fridge's `openedtop`/`openedbottom`, the stain's process and the judge's counts.
bool SprayMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "spray";
    return v;
}

void* SprayDoor(void* fridge, const wchar_t* comp) {
    const int32_t co = fridge ? R::FindPropertyOffset(R::ClassOf(fridge), comp) : -1;
    void* const c = co >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(fridge) + co) : nullptr;
    const int32_t ao = c ? R::FindPropertyOffset(R::ClassOf(c), L"ChildActor") : -1;
    void* const a = ao >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(c) + ao) : nullptr;
    return a && R::IsLive(a) ? a : nullptr;
}

void SprayStep(bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    static void* s_fridge = nullptr;
    static ue_wrap::FVector s_stain{};
    static bool s_have = false, s_haveStain = false;
    static int s_step = 0;
    const ue_wrap::FVector spot{-1044.f, 576.f, 6651.f};
    if (!s_have && t >= 35000u) {
        s_have = true;
        s_fridge = WireNearest(L"prop_fridge_C", spot);
        if (!s_fridge) {
            float best = 1e18f;
            for (void* o : R::FindObjectsByClass(L"prop_fridge_C")) {
                ue_wrap::FVector q{};
                if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
                const float d = (q.X - spot.X) * (q.X - spot.X) + (q.Y - spot.Y) * (q.Y - spot.Y);
                if (d < best) { best = d; s_fridge = o; }
            }
        }
        void* const d = NearestStain(spot, 50.f);
        s_haveStain = d && E::TryGetActorLocation(d, s_stain);
        ue_wrap::FVector f{};
        if (s_fridge) E::TryGetActorLocation(s_fridge, f);
        void* const db = SprayDoor(s_fridge, L"door_b");
        void* const dt = SprayDoor(s_fridge, L"door_t");
        UE_LOGI("[SPRAY] %s: the fridge %p at (%.0f,%.0f,%.0f), doors b=%p '%ls' t=%p '%ls'; the stain %ls at (%.0f,%.0f,%.0f)",
                host ? "host" : "client", s_fridge, f.X, f.Y, f.Z, db, db ? ue_wrap::prop::GetKeyString(db).c_str() : L"",
                dt, dt ? ue_wrap::prop::GetKeyString(dt).c_str() : L"", d ? R::ClassNameOf(d).c_str() : L"(none)",
                s_stain.X, s_stain.Y, s_stain.Z);
    }
    if (!s_have) return;
    void* const doorB = SprayDoor(s_fridge, L"door_b");
    void* const doorT = SprayDoor(s_fridge, L"door_t");
    auto stand = [&](const ue_wrap::FVector& at, float off) {
        ue_wrap::FVector body{};
        E::TryGetActorLocation(me, body);
        return E::TeleportTo(me, ue_wrap::FVector{at.X + off, at.Y, at.Z + 100.f}, ue_wrap::FRotator{});
    };
    auto door = [](void* d, bool open) {
        return d && (open ? ue_wrap::swinger::CallOpen(d, false) : ue_wrap::swinger::CallClose(d));
    };
    auto lmb = [&](const wchar_t* fn) {
        void* const hand = coop::hand_item::LocalHandActor();
        ue_wrap::ParamFrame f(hand ? R::FindDispatchFunctionCached(R::ClassOf(hand), fn) : nullptr);
        if (!f.valid()) return false;
        f.Set<void*>(L"player", me);
        return ue_wrap::Call(hand, f);
    };
    auto aim = [&]() {
        ue_wrap::FVector eye{};
        if (s_haveStain && E::ReadMainPlayerCameraLocation(me, eye))
            E::SetControlRotation(E::GetController(me), coop::director::LookAt(eye, s_stain));
    };
    // The sprayer's own timeline: slot 1 from 80 s, the host from 96 s.
    const uint64_t base = slot1 ? 80000u : 96000u;
    if ((slot1 || host) && s_haveStain) {
        if (s_step == 10 && t >= base) {
            s_step = 11;
            const bool st = stand(s_stain, 300.f);
            const bool in = coop::dev::drill_hand::TakeIntoHandNow(L"rifle_4", L"prop_waterShooter_C");
            void* const hand = coop::hand_item::LocalHandActor();
            const bool full = hand && SetFloat(hand, L"level", 100.f);
            UE_LOGI("[SPRAY] %s: 3 m from the stain (ok=%d), a pressure washer in hand (ok=%d, %ls), filled (ok=%d)",
                    host ? "host" : "slot 1", st ? 1 : 0, in ? 1 : 0,
                    hand ? R::ClassNameOf(hand).c_str() : L"nothing", full ? 1 : 0);
        }
        if (s_step == 11 && t >= base + 2000u) { s_step = 12; aim(); UE_LOGI("[SPRAY] %s: its button down (ran=%d)", host ? "host" : "slot 1", lmb(L"playerHandUse_LMB") ? 1 : 0); }
        if (s_step == 12) aim();
        if (s_step == 12 && t >= base + 10000u) { s_step = 13; UE_LOGI("[SPRAY] %s: its button up (ran=%d)", host ? "host" : "slot 1", lmb(L"playerHandRelease_LMB") ? 1 : 0); }
    }
    if (slot1 && s_fridge) {
        ue_wrap::FVector f{};
        E::TryGetActorLocation(s_fridge, f);
        if (s_step == 0 && t >= 40000u) { s_step = 1; UE_LOGI("[SPRAY] slot 1: beside the fridge (ok=%d)", stand(f, 200.f) ? 1 : 0); }
        if (s_step == 1 && t >= 50000u) { s_step = 2; UE_LOGI("[SPRAY] slot 1: its open of the bottom door (ran=%d)", door(doorB, true) ? 1 : 0); }
        if (s_step == 2 && t >= 58000u) { s_step = 10; UE_LOGI("[SPRAY] slot 1: its close of the bottom door (ran=%d)", door(doorB, false) ? 1 : 0); }
    }
    if (host && s_fridge) {
        if (s_step == 0 && t >= 64000u) { s_step = 1; UE_LOGI("[SPRAY] host: its open of the top door (ran=%d)", door(doorT, true) ? 1 : 0); }
        if (s_step == 1 && t >= 72000u) { s_step = 10; UE_LOGI("[SPRAY] host: its close of the top door (ran=%d)", door(doorT, false) ? 1 : 0); }
    }
    static uint64_t s_next = 0;
    if (t < 44000u || t > 125000u || t < s_next) return;
    s_next = t + 2000u;
    auto flag = [](void* o, const wchar_t* n) {
        int32_t off = -1;
        uint8_t mask = 0;
        return o && R::FindBoolProperty(R::ClassOf(o), n, off, mask) ? ((*(static_cast<uint8_t*>(o) + off) & mask) ? 1 : 0) : -1;
    };
    float process = -1.f;
    if (s_haveStain) {
        void* const d = NearestStain(s_stain, 0.f);
        ue_wrap::FVector q{};
        if (d && E::TryGetActorLocation(d, q) && std::fabs(q.X - s_stain.X) < 5.f && std::fabs(q.Y - s_stain.Y) < 5.f)
            ue_wrap::grime::ReadProcess(d, process);
    }
    const coop::grime_judge::Stats j = coop::grime_judge::GetStats();
    UE_LOGI("[SPRAY] %s t=%llu: doors b %d t %d; the fridge's bottom %d top %d powered %d; the stain %.1f; drops %zu; judge "
            "asked %llu granted %llu tool %llu notool %llu reach %llu",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), flag(doorB, L"opened"),
            flag(doorT, L"opened"), flag(s_fridge, L"openedbottom"), flag(s_fridge, L"openedtop"), flag(s_fridge, L"powered"),
            process, R::FindObjectsByClass(L"prop_sponge_p_C").size(), static_cast<unsigned long long>(j.asked),
            static_cast<unsigned long long>(j.granted), static_cast<unsigned long long>(j.toolGrants),
            static_cast<unsigned long long>(j.refusedNotool), static_cast<unsigned long long>(j.refusedReach));
    if (host && t >= 118000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=rake: a rake's swing over fallen leaves. Every peer, 35 s: two fallen-leaves decals laid on the floor
// beside the host's spot, the same places on every peer. Slot 1: 50 s 1.2 m off the leaf,
// a rake in its hand (0.5 m off); from 52 s its view on the leaf; 54 s and 60 s its RMB (the swing whose `clean` notify rakes). The host:
// 72 s the same on the leaf nearest that one, 76 s and 82 s its RMB. Every peer, each 2 s (`[RAKE]`): whether each leaf still
// stands, the leaf clumps within 1 m of it and the grime judge's held destroys.
bool RakeMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "rake";
    return v;
}

void* RakeLeafNear(const ue_wrap::FVector& at, float within, const ue_wrap::FVector* not_at) {
    void* best = nullptr;
    float bestD = within * within;
    for (void* o : R::FindObjectsByClass(L"grime_fallenLeaves_C")) {
        ue_wrap::FVector q{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
        if (not_at && std::fabs(q.X - not_at->X) < 30.f && std::fabs(q.Y - not_at->Y) < 30.f) continue;
        const float d = (q.X - at.X) * (q.X - at.X) + (q.Y - at.Y) * (q.Y - at.Y) + (q.Z - at.Z) * (q.Z - at.Z);
        if (d < bestD) { bestD = d; best = o; }
    }
    return best;
}

void RakeStep(bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    static ue_wrap::FVector s_leaf[2]{};
    static bool s_have[2] = {false, false};
    static int s_step = 0;
    static uint64_t s_tryAt = 0;
    const ue_wrap::FVector spot{-1044.f, 576.f, 6651.f};
    // Two leaves on the floor beside the host's spot, laid by every peer at the same place, as a save's leaves stand: the same
    // position, so the same grime key on each machine (the spill lane takes only a leaf spawner's own).
    if (!s_have[0] && t >= 35000u && t >= s_tryAt) {
        s_tryAt = t + 1000u;
        const CR::Resolved rc = CR::ResolveClass(L"grime_fallenLeaves_C", CR::AnyFamily(), CR::Load::Immediate);
        for (int i = 0; i < 2 && rc.cls; ++i) {
            // The first 1.5 m off the spot (slot 1 is moved beside it), the second 0.5 m behind it (the host stays where it is:
            // a teleport of the host's own body measured landing it under the world).
            s_leaf[i] = ue_wrap::FVector{i == 0 ? spot.X + 150.f : spot.X - 50.f, spot.Y, spot.Z - 88.f};
            void* const l = E::SpawnActor(rc.cls, s_leaf[i]);
            s_have[i] = l != nullptr;
            UE_LOGI("[RAKE] %s: leaf %d laid at (%.0f,%.0f,%.0f) (ok=%d)", host ? "host" : "client", i + 1, s_leaf[i].X,
                    s_leaf[i].Y, s_leaf[i].Z, l ? 1 : 0);
        }
    }
    auto rmb = [&](const wchar_t* fn) {
        void* const hand = coop::hand_item::LocalHandActor();
        ue_wrap::ParamFrame f(hand ? R::FindDispatchFunctionCached(R::ClassOf(hand), fn) : nullptr);
        if (!f.valid()) return false;
        f.Set<void*>(L"player", me);
        return ue_wrap::Call(hand, f);
    };
    const int k = slot1 ? 0 : 1;
    const uint64_t base = slot1 ? 50000u : 72000u;
    if ((slot1 || host) && s_have[k]) {
        const ue_wrap::FVector& at = s_leaf[k];
        if (s_step == 0 && t >= base) {
            s_step = 1;
            const bool st = host || E::TeleportTo(me, ue_wrap::FVector{at.X + 50.f, at.Y, spot.Z}, ue_wrap::FRotator{});
            UE_LOGI("[RAKE] %s: 0.5 m off its leaf (ok=%d), a rake in hand (ok=%d)", host ? "host" : "slot 1", st ? 1 : 0,
                    coop::dev::drill_hand::TakeIntoHandNow(L"rake", L"prop_rake_C") ? 1 : 0);
        }
        if (s_step >= 1 && s_step < 9 && t >= base + 2000u) {
            ue_wrap::FVector eye{};
            if (E::ReadMainPlayerCameraLocation(me, eye))
                E::SetControlRotation(E::GetController(me), coop::director::LookAt(eye, at));
        }
        if ((s_step == 1 && t >= base + 4000u) || (s_step == 3 && t >= base + 10000u)) {
            ++s_step;
            const bool ran = rmb(L"playerHandUse_RMB");
            void* const rake = coop::hand_item::LocalHandActor();   // the swing's montage runs the clean notify itself
            UE_LOGI("[RAKE] %s: its RMB (ran=%d)", host ? "host" : "slot 1", ran ? 1 : 0);
            {   // what the rake's own trace meets: the view, the arm's 200, WorldStatic and WorldDynamic
                ue_wrap::FVector eye{}, body{};
                E::ReadMainPlayerCameraLocation(me, eye);
                E::TryGetActorLocation(me, body);
                const ue_wrap::FRotator rot = E::GetControlRotation(E::GetController(me));
                const float pr = rot.Pitch * 0.0174533f, yr = rot.Yaw * 0.0174533f;
                const ue_wrap::FVector end{eye.X + 200.f * std::cos(pr) * std::cos(yr), eye.Y + 200.f * std::cos(pr) * std::sin(yr),
                                           eye.Z + 200.f * std::sin(pr)};
                const uint8_t types[2] = {0, 1};
                void* const ign[1] = {me};
                ue_wrap::trace::Hit h;
                const bool tr = ue_wrap::trace::LineHitForObjects(rake ? rake : me, eye, end, types, 2, ign, 1, &h);
                UE_LOGI("[RAKE] %s: body (%.0f,%.0f,%.0f) eye (%.0f,%.0f,%.0f) pitch %.0f; trace %d blocked %d by %ls at (%.0f,%.0f,%.0f), "
                        "%.0f from the leaf", host ? "host" : "slot 1", body.X, body.Y, body.Z, eye.X, eye.Y, eye.Z, rot.Pitch, tr ? 1 : 0,
                        h.blocked ? 1 : 0, h.actor ? R::ClassNameOf(h.actor).c_str() : L"-", h.point.X, h.point.Y, h.point.Z,
                        std::sqrt((h.point.X - at.X) * (h.point.X - at.X) + (h.point.Y - at.Y) * (h.point.Y - at.Y) +
                                  (h.point.Z - at.Z) * (h.point.Z - at.Z)));
            }
        }
        if ((s_step == 2 && t >= base + 6000u) || (s_step == 4 && t >= base + 12000u)) {
            ++s_step;
            if (s_step == 5) s_step = 9;
            rmb(L"playerHandRelease_RMB");
        }
    }
    static uint64_t s_next = 0;
    if (t < 44000u || t > 125000u || t < s_next) return;
    s_next = t + 2000u;
    int stands[2] = {-1, -1};
    size_t clumps[2] = {0, 0};
    for (int i = 0; i < 2; ++i) {
        if (!s_have[i]) continue;
        void* const l = RakeLeafNear(s_leaf[i], 30.f, nullptr);
        stands[i] = l ? 1 : 0;
        for (void* o : R::FindObjectsByClass(L"prop_garbageClump_leaves_C")) {
            ue_wrap::FVector q{};
            if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
            if ((q.X - s_leaf[i].X) * (q.X - s_leaf[i].X) + (q.Y - s_leaf[i].Y) * (q.Y - s_leaf[i].Y) < 100.f * 100.f) ++clumps[i];
        }
    }
    const coop::grime_judge::Stats j = coop::grime_judge::GetStats();
    UE_LOGI("[RAKE] %s t=%llu: leaf 1 stands %d, clumps %zu; leaf 2 stands %d, clumps %zu; judge held %llu asked %llu granted "
            "%llu notool %llu",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), stands[0], clumps[0], stands[1], clumps[1],
            static_cast<unsigned long long>(j.held), static_cast<unsigned long long>(j.asked),
            static_cast<unsigned long long>(j.granted), static_cast<unsigned long long>(j.refusedNotool));
    if (host && t >= 100000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=feed: a player feeding the hunting Ariral (npc_arirFollower_C). The follower's loop takes the
// item from the hand of the first mainPlayer_C within 1 m of it (its pickup: a shrimp pack +20, other food +3) and
// punches an empty hand. The timeline is FeedStep's own comment. Every peer, each 0.5 s (`[FEED]`): the followers, the
// nearest one's distance to this player, its `fed`, `eat`, `eat_s` and `slapped`, the montage its `throwhands` plays,
// this player's hand and the reputation; the host also each puppet's holding_actor.
bool FeedMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "feed";
    return v;
}

void* FeedObj(void* o, const wchar_t* n) {
    const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), n) : -1;
    void* const v = off >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(o) + off) : nullptr;
    return v && R::IsLive(v) ? v : nullptr;
}

int FeedFlag(void* o, const wchar_t* n) {
    int32_t off = -1;
    uint8_t mask = 0;
    return o && R::FindBoolProperty(R::ClassOf(o), n, off, mask) ? ((*(static_cast<uint8_t*>(o) + off) & mask) ? 1 : 0) : -1;
}

// The montage the follower's `throwhands` plays now, by name, or empty.
std::wstring FeedMontage(void* follower) {
    void* const mesh = FeedObj(follower, L"throwhands");
    if (!mesh) return L"";
    ue_wrap::ParamFrame g(R::FindDispatchFunctionCached(R::ClassOf(mesh), L"GetAnimInstance"));
    void* const anim = g.valid() && ue_wrap::Call(mesh, g) ? g.Get<void*>(L"ReturnValue") : nullptr;
    if (!anim) return L"";
    ue_wrap::ParamFrame m(R::FindDispatchFunctionCached(R::ClassOf(anim), L"GetCurrentActiveMontage"));
    void* const montage = m.valid() && ue_wrap::Call(anim, m) ? m.Get<void*>(L"ReturnValue") : nullptr;
    return montage ? R::ToString(R::NameOf(montage)) : L"";
}

}  // namespace coop::dev::entity_probe::detail
