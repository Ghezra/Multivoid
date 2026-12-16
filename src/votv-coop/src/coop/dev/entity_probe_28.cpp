// src/coop/dev/entity_probe_28.cpp -- part 28 of entity_probe (see coop/dev/entity_probe.h); its arms are told where each is
// defined. TEST-ONLY.

#include "entity_probe_detail.h"   // co-located private header

#include "coop/player/puppet_drive.h"
#include "coop/world/bed_fire.h"
#include "coop/creatures/furfur_haunt.h"
#include "coop/creatures/served_player.h"
#include "coop/player/player_hit.h"
#include "coop/props/prop_act_kitchen.h"
#include "ue_wrap/actors/prop_use.h"
#include "coop/dev/drill_hand.h"
#include "coop/creatures/furfur_sight.h"
#include "coop/session/teleport_client.h"
#include "coop/world/world_actor_sync.h"
#include "coop/world/sleep_events.h"
#include "ue_wrap/actors/furfur.h"
#include "ue_wrap/engine/engine_pawn.h"
#include "ue_wrap/actors/sleep.h"
#include "ue_wrap/actors/sleep_event_actors.h"
#include "ue_wrap/actors/vitals.h"
#include "ue_wrap/actors/lake_glow.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/devices/door_box.h"
#include "ue_wrap/engine/engine_component.h"
#include "ue_wrap/world/world_singleton.h"

#include <cmath>

namespace coop::dev::entity_probe::detail {

namespace {

float Dist(void* a, void* b) {
    ue_wrap::FVector p{}, q{};
    if (!a || !b || !E::TryGetActorLocation(a, p) || !E::TryGetActorLocation(b, q)) return -1.f;
    return std::sqrt((p.X - q.X) * (p.X - q.X) + (p.Y - q.Y) * (p.Y - q.Y) + (p.Z - q.Z) * (p.Z - q.Z)) / 100.f;
}

int CountLive(const wchar_t* cls) {
    int n = 0;
    for (void* o : R::FindObjectsByClass(cls)) n += o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__");
    return n;
}

void* CompOf(void* actor, const wchar_t* name) {
    const int32_t off = actor ? R::FindPropertyOffset(R::ClassOf(actor), name) : -1;
    void* const c = off >= 0 ? *reinterpret_cast<void* const*>(static_cast<const char*>(actor) + off) : nullptr;
    return c && R::IsLive(c) ? c : nullptr;
}

}  // namespace

// VOTVCOOP_ENTITY_PROBE=lakeglow: the lake glow is the host's (coop/interactables/interactable_sync's lake glow lane) and
// its pull takes each machine's own player (coop/player/puppet_identity). HOST 60 s: its glow's SetActive(true); 66 s:
// slot 1 sent into the glow's pulling box; 85 s: SetActive(false). Every peer each 3 s from 62 s (`[LGLOW]`): its glow's
// isActive. Each peer's [PI] lines say the puppet touches of the pull box it refused.
bool LakeGlowMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "lakeglow";
    return v;
}

void LakeGlowStep(coop::net::Session& session, bool host, uint64_t t) {
    namespace LG = ue_wrap::lake_glow;
    if (!LG::EnsureResolved()) return;
    void* const glow = Tools2NearestOf(L"lakeglow_C", ue_wrap::FVector{}, 1e9f);
    static int s_did = 0;
    if (host && glow && s_did == 0 && t >= 60000u && session.IsSlotWorldReady(1)) {
        s_did = 1;
        UE_LOGI("[LGLOW] host: SetActive(true) on %ls (ran=%d)", LG::GetNameKey(glow).c_str(), LG::ApplyActive(glow, true) ? 1 : 0);
    } else if (host && glow && s_did == 1 && t >= 66000u) {
        s_did = 2;
        ue_wrap::FVector at{};
        void* const box = CompOf(glow, L"pulling");
        if (box && E::TryGetComponentLocation(box, at))
            UE_LOGI("[LGLOW] host: slot 1 sent into the pull box at %.0f %.0f %.0f (ok=%d)", at.X, at.Y, at.Z,
                    coop::teleport_client::OrderToPose(session, 1, at, ue_wrap::FRotator{}) ? 1 : 0);
        else
            UE_LOGI("[LGLOW] host: the glow's pull box did not resolve");
    } else if (host && glow && s_did == 2 && t >= 85000u) {
        s_did = 3;
        UE_LOGI("[LGLOW] host: SetActive(false) (ran=%d)", LG::ApplyActive(glow, false) ? 1 : 0);
    }
    static uint64_t s_report = 0;
    if (t >= 56000u && t <= 100000u && t >= s_report) {
        s_report = t + 3000u;
        bool on = false;
        const bool read = glow && LG::TryReadActive(glow, on);
        UE_LOGI("[LGLOW] %s t=%llu: glow here %d, active %d", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u),
                glow ? 1 : 0, read ? (on ? 1 : 0) : -1);
    }
    if (host && t >= 102000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=lockerhead: the gamemode's locker head is the host's, and its scare the opener's
// (coop/interactables/interactable_sync's locker head lane). HOST 60 s: the locker nearest slot 1 given the head flag,
// closed, and the lane told as after the gamemode's roll; SLOT 1 at 68 s opens the locker nearest it. Every peer each 3 s
// from 62 s (`[LHEAD]`): its lockers with the head flag, and the head scares (lockerguy_C begin plays) it spawned.
bool LockerHeadMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "lockerhead";
    return v;
}

namespace {
UE_FACT_FN(kRowLheadGuy, "entity_probe", L"lockerguy_C", L"ReceiveBeginPlay", Declared);
constexpr int kTagLhead = 0x4C484447;   // 'LHDG'
uint32_t g_lheadGuys = 0;
ue_wrap::script_gate::Verdict LheadGuyPre(const ue_wrap::script_gate::Call&) {
    ++g_lheadGuys;
    return ue_wrap::script_gate::Verdict::Run;
}

int HeadsHere() {
    int n = 0;
    for (void* o : R::FindObjectsByClass(L"locker_C")) {
        bool h = false;
        n += o && R::IsLive(o) && ue_wrap::door_box::TryReadHead(o, h) && h;
    }
    return n;
}
}  // namespace

void LockerHeadStep(coop::net::Session& session, bool host, uint64_t t) {
    namespace sg = ue_wrap::script_gate;
    namespace DB = ue_wrap::door_box;
    void* const me = coop::players::Registry::Get().Local();
    if (!me || !DB::EnsureResolved()) return;
    static bool s_watched = false;
    if (!s_watched) {
        s_watched = true;
        UE_LOGI("[LHEAD] the scare watch %s", sg::WatchName(kRowLheadGuy, kTagLhead, &LheadGuyPre, nullptr) ? "taken" : "REFUSED");
    }
    sg::ResolvePendingNames();
    static int s_did = 0;
    if (host && s_did == 0 && t >= 60000u && session.IsSlotWorldReady(1)) {
        ue_wrap::FVector p1{};
        void* const p = coop::puppet_drive::Puppet(1).GetActor();
        void* const locker = p && E::TryGetActorLocation(p, p1) ? Tools2NearestOf(L"locker_C", p1, 1e9f) : nullptr;
        if (locker) {
            s_did = 1;
            bool opened = false;
            DB::TryReadOpened(locker, opened);
            if (opened) DB::ApplyOpened(locker, false);
            const bool wrote = DB::WriteHead(locker, true);
            coop::interactable_sync::OnLockerHeadRoll(ue_wrap::world_singleton::Gamemode());
            UE_LOGI("[LHEAD] host: the head given to %ls, %.1f m from slot 1 (written=%d, was open %d)",
                    DB::GetNameKey(locker).c_str(), Dist(locker, p), wrote ? 1 : 0, opened ? 1 : 0);
        }
    }
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1 && s_did == 0 && t >= 68000u) {
        s_did = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        void* const locker = Tools2NearestOf(L"locker_C", at, 1e9f);
        bool head = false;
        if (locker) DB::TryReadHead(locker, head);
        UE_LOGI("[LHEAD] slot 1: opens %ls, its head here %d (ran=%d)", locker ? DB::GetNameKey(locker).c_str() : L"none",
                head ? 1 : 0, locker && DB::CallAction(locker, me, DB::kToggleAction) ? 1 : 0);
    }
    static uint64_t s_report = 0;
    if (t >= 62000u && t <= 90000u && t >= s_report) {
        s_report = t + 3000u;
        UE_LOGI("[LHEAD] %s t=%llu: heads %d, scares %u", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u),
                HeadsHere(), g_lheadGuys);
    }
    if (host && t >= 92000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=bedfire: a client's cigarette fire in the bed is the host's (coop/world/bed_fire). SLOT 1 58 s:
// moved beside the gamemode's bed; 64 s: a cig_C spawned on it, and its first tick run with the gamemode asleep, again
// and again (its health filled after each) until the tick's 4% roll starts its fire. Every peer each 3 s from 62 s
// (`[BFIRE]`): its live fire_C and the lane's counts. Green: one fire on every peer, the client's own ended; red
// (bed_fire_off): the client's fire alone.
bool BedFireMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "bedfire";
    return v;
}

namespace {
void* GmField(const wchar_t* name, int32_t* offOut = nullptr) {
    void* const gm = ue_wrap::world_singleton::Gamemode();
    const int32_t off = gm ? R::FindPropertyOffset(R::ClassOf(gm), name) : -1;
    if (offOut) *offOut = off;
    return off >= 0 ? *reinterpret_cast<void* const*>(static_cast<const char*>(gm) + off) : nullptr;
}
// The gamemode's bed is a bed_C; the map's beds are its subclasses as well, and the object walk names one class.
void* NearestBed(const ue_wrap::FVector& at) {
    void* best = nullptr;
    float bd = 1e18f;
    for (const wchar_t* cls : {L"bed_C", L"bed_bunkMattress_C", L"prop_bunkbedSleepable_C"}) {
        void* const b = Tools2NearestOf(cls, at, 1e9f);
        ue_wrap::FVector q{};
        if (!b || !E::TryGetActorLocation(b, q)) continue;
        const float d = (q.X - at.X) * (q.X - at.X) + (q.Y - at.Y) * (q.Y - at.Y) + (q.Z - at.Z) * (q.Z - at.Z);
        if (d < bd) {
            bd = d;
            best = b;
        }
    }
    return best;
}
}  // namespace

void BedFireStep(coop::net::Session& session, bool host, uint64_t t) {
    namespace V = ue_wrap::vitals;
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static int s_did = 0;
    static void* s_cig = nullptr;
    static int s_tries = 0;
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    int32_t offBed = -1;
    void* bed = GmField(L"bed", &offBed);
    if (slot1 && s_did == 0 && t >= 58000u) {
        s_did = 1;
        // The gamemode's bed is the one its player sleeps in, set by the sleep and cleared at the wake: the drill's sleep
        // takes the bed nearest the player.
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        void* const gm = ue_wrap::world_singleton::Gamemode();
        if (!bed && gm && offBed >= 0) {
            bed = NearestBed(at);
            *reinterpret_cast<void**>(static_cast<char*>(gm) + offBed) = bed;
        }
        ue_wrap::FVector b{};
        const bool ok = bed && E::TryGetActorLocation(bed, b) &&
                        (E::TeleportTo(me, ue_wrap::FVector{b.X + 120.f, b.Y, b.Z + 60.f}, ue_wrap::FRotator{}) ||
                         E::SetActorLocation(me, ue_wrap::FVector{b.X + 120.f, b.Y, b.Z + 60.f}));
        UE_LOGI("[BFIRE] slot 1: moved beside the bed (ok=%d)", ok ? 1 : 0);
    } else if (slot1 && s_did == 1 && t >= 64000u) {
        s_did = 2;
        ue_wrap::FVector b{};
        if (bed) E::TryGetActorLocation(bed, b);
        s_cig = SpawnStamped(L"cig_C", ue_wrap::FVector{b.X + 80.f, b.Y, b.Z + 80.f});
        const int32_t offGm = s_cig ? R::FindPropertyOffset(R::ClassOf(s_cig), L"gamemode") : -1;
        void** const cigGm = offGm >= 0 ? reinterpret_cast<void**>(static_cast<char*>(s_cig) + offGm) : nullptr;
        const bool hadGm = cigGm && *cigGm;
        if (cigGm && !*cigGm) *cigGm = ue_wrap::world_singleton::Gamemode();
        UE_LOGI("[BFIRE] slot 1: a cigarette spawned (ok=%d, its gamemode %s), the bed %ls", s_cig ? 1 : 0,
                hadGm ? "set" : "written", bed ? R::ToString(R::NameOf(bed)).c_str() : L"none");
    } else if (slot1 && s_did == 2 && s_cig && R::IsLive(s_cig)) {
        void* const gm = ue_wrap::world_singleton::Gamemode();
        if (gm && offBed >= 0 && !bed) {   // a wake clears it: the drill's sleep takes it again
            ue_wrap::FVector at{};
            E::TryGetActorLocation(me, at);
            *reinterpret_cast<void**>(static_cast<char*>(gm) + offBed) = NearestBed(at);
        }
        const int32_t offSleep = gm ? R::FindPropertyOffset(R::ClassOf(gm), L"isSleep") : -1;
        const int32_t offFirst = R::FindPropertyOffset(R::ClassOf(s_cig), L"firstTick");
        ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(s_cig), L"ReceiveTick"));
        const int before = CountLive(L"fire_C");
        for (int k = 0; k < 10 && s_tries < 300 && offSleep >= 0 && offFirst >= 0 && f.valid(); ++k) {
            ++s_tries;
            *reinterpret_cast<bool*>(static_cast<char*>(s_cig) + offFirst) = true;   // the body runs while it is set
            *reinterpret_cast<bool*>(static_cast<char*>(gm) + offSleep) = true;
            f.Set<float>(L"DeltaSeconds", 0.01f);
            ue_wrap::Call(s_cig, f);
            *reinterpret_cast<bool*>(static_cast<char*>(gm) + offSleep) = false;
            V::Write(V::Field::MaxHealth, 100.f);
            V::Write(V::Field::Health, 100.f);
            if (CountLive(L"fire_C") > before || coop::bed_fire::DevRead().asked > 0) {
                s_did = 3;
                UE_LOGI("[BFIRE] slot 1: the cigarette's fire after %d tick(s)", s_tries);
                break;
            }
        }
        if (s_did == 2 && (s_tries >= 300 || offSleep < 0 || offFirst < 0 || !f.valid())) {
            s_did = 3;
            UE_LOGI("[BFIRE] slot 1: no fire after %d tick(s) (isSleep@%d firstTick@%d tick %d)", s_tries, offSleep,
                    offFirst, f.valid() ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t >= 62000u && t <= 110000u && t >= s_report) {
        s_report = t + 3000u;
        const coop::bed_fire::DevCounts c = coop::bed_fire::DevRead();
        UE_LOGI("[BFIRE] %s t=%llu: fires %d, asked %u, started %u, refused %u", host ? "host" : "client",
                static_cast<unsigned long long>(t / 1000u), CountLive(L"fire_C"), c.asked, c.started, c.refused);
    }
    (void)session;
    if (host && t >= 112000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=sleepev: the eventer's sleep events taken by a client (coop/world/sleep_events). HOST 60 s: a
// bedEvent_C 10 m from slot 1; SLOT 1 64 s sleeps in the bed nearest it, 74 s wakes (the gamemode's wakeup). HOST 90 s:
// an event_arirTreehouseSleep_C; SLOT 1 94 s sleeps, 104 s wakes. HOST 120 s: a dreamer_dreambase_C; SLOT 1 124 s
// sleeps, 128 s has a nightmare as its roll's win makes one, 134 s wakes; then the claim and Nisse legs
// (SleepEvLate). Every peer each 3 s from 62 s (`[SLEEPEV]`): the events and dreamers here, its own place, the dreams
// it holds and the lane's counts. Green: slot 1 lands by the bed event, then at the pillow, then dreams the dreambase
// while the host's dreamer ends; red (sleep_events_off): none of it.
bool SleepEvMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "sleepev";
    return v;
}

namespace {
bool GmCall(const wchar_t* fn) {
    void* const gm = ue_wrap::world_singleton::Gamemode();
    ue_wrap::ParamFrame f(gm ? R::FindDispatchFunctionCached(R::ClassOf(gm), fn) : nullptr);
    return f.valid() && ue_wrap::Call(gm, f);
}
ue_wrap::FVector g_bedEvAt{};
}  // namespace

void SleepEvStep(coop::net::Session& session, bool host, uint64_t t) {
    namespace SEA = ue_wrap::sleep_event_actors;
    namespace SLP = ue_wrap::sleep;
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    static int s_h = 0, s_c = 0;
    ue_wrap::FVector at{};
    E::TryGetActorLocation(me, at);
    if (host && s_h == 0 && t >= 60000u && session.IsSlotWorldReady(1)) {
        ue_wrap::FVector p1{};
        void* const p = coop::puppet_drive::Puppet(1).GetActor();
        if (p && E::TryGetActorLocation(p, p1)) {
            s_h = 1;
            g_bedEvAt = ue_wrap::FVector{p1.X + 1000.f, p1.Y, p1.Z};
            UE_LOGI("[SLEEPEV] host: a bed event at %.0f %.0f %.0f (ok=%d)", g_bedEvAt.X, g_bedEvAt.Y, g_bedEvAt.Z,
                    SpawnStamped(L"bedEvent_C", g_bedEvAt) ? 1 : 0);
        }
    } else if (host && s_h == 1 && t >= 90000u) {
        s_h = 2;
        UE_LOGI("[SLEEPEV] host: a treehouse sleep event (ok=%d), a treehouse here %d",
                SpawnStamped(L"event_arirTreehouseSleep_C", at) ? 1 : 0, CountLive(L"treehouse_C"));
    } else if (host && s_h == 2 && t >= 120000u) {
        s_h = 3;
        UE_LOGI("[SLEEPEV] host: a dreambase dreamer (ok=%d)", SpawnStamped(L"dreamer_dreambase_C", at) ? 1 : 0);
    }
    if (slot1) {
        const uint64_t sleepAt[3] = {64000u, 94000u, 124000u};
        for (int k = 0; k < 3; ++k) {
            if (s_c == 2 * k && t >= sleepAt[k]) {
                s_c = 2 * k + 1;
                void* const bed = SLP::NearestBed(at);
                ue_wrap::vitals::Write(ue_wrap::vitals::Field::Sleep, 80.f);  // a bed refuses a rested player
                UE_LOGI("[SLEEPEV] slot 1: sleeps in %ls (ran=%d)", bed ? R::ToString(R::NameOf(bed)).c_str() : L"none",
                        bed && SLP::CallSleep(bed) ? 1 : 0);
            } else if (s_c == 2 * k + 1 && t >= sleepAt[k] + 10000u) {
                s_c = 2 * k + 2;
                UE_LOGI("[SLEEPEV] slot 1: wakes (asleep %d, ran=%d)", SLP::IsSleeping() ? 1 : 0, GmCall(L"wakeup") ? 1 : 0);
            }
        }
        static bool s_dreamt = false;
        if (s_c == 5 && !s_dreamt && t >= 128000u) {
            s_dreamt = true;
            UE_LOGI("[SLEEPEV] slot 1: a nightmare (began=%d)", SLP::BeginNightmare(coop::sleep_events::TakeWaitingDream()) ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    SleepEvLate(session, host, slot1, t, at);
    if (t >= 62000u && t <= 172000u && t >= s_report) {
        s_report = t + 3000u;
        const coop::sleep_events::DevCounts c = coop::sleep_events::DevRead();
        UE_LOGI("[SLEEPEV] %s t=%llu: bed events %d, treehouse events %d, dreamers %d, at %.0f %.0f %.0f, dreambase dream %d, "
                "dreaming %d; ran %u taken %u claims %u", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u),
                CountLive(L"bedEvent_C"), CountLive(L"event_arirTreehouseSleep_C"), SEA::DreamerCount(), at.X, at.Y, at.Z,
                CountLive(L"dream_dreambase_C"), SLP::IsDreaming() ? 1 : 0, c.wakeEventsRun, c.dreamsTaken, c.claimsTaken);
    }
    if (host && t >= 176000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=furfur: a client's sighting of the Furfur. HOST 40 s: slot 1 sent 80 m off, a wendussy_C 10 m
// before it, left hidden here. Slot 1, from 44 s: its view on its copy; 48 s: its copy's appear; 56 s: its copy's
// disappear run, if its own sight test has not. Slot 1, 80 s: its nightmare's dream. Every peer, each 2 s (`[FURFUR]`):
// the Furfur nearest it, hidden or not, the props within 5 m of it, and furfur_sight's counters. Green: the copy fades
// on slot 1, the host drops the bones there and they cross, slot 1 dreams dream_wend_C; red (furfur_sight_off): the
// copy stays shown and no bones drop. VOTVCOOP_FURFUR_HOST_SHOWN=1: the host's Furfur is shown too (its appear at 47 s,
// its own sight test held off), so slot 1's sighting runs the host's own disappear.
bool FurfurMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "furfur";
    return v;
}

namespace {
void* FirstFurfur(const ue_wrap::FVector& at) {
    void* best = nullptr;
    float bd = 1e30f;
    for (void* o : R::FindObjectsByClass(L"wendussy_C")) {
        ue_wrap::FVector q{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
        const float d = (q.X - at.X) * (q.X - at.X) + (q.Y - at.Y) * (q.Y - at.Y);
        if (d < bd) {
            bd = d;
            best = o;
        }
    }
    return best;
}
bool RunOn(void* o, const wchar_t* fn) {
    ue_wrap::ParamFrame f(o ? R::FindDispatchFunctionCached(R::ClassOf(o), fn) : nullptr);
    return f.valid() && ue_wrap::Call(o, f);
}
ue_wrap::FVector g_ffLast{};
}  // namespace

void FurfurStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    static int s_h = 0, s_c = 0;
    ue_wrap::FVector at{};
    E::TryGetActorLocation(me, at);
    if (host && s_h == 0 && t >= 40000u && session.IsSlotWorldReady(1)) {
        s_h = 1;
        const ue_wrap::FVector off{at.X + 8000.f, at.Y, at.Z + 30.f};
        coop::teleport_client::OrderToPose(session, 1, off, ue_wrap::FRotator{});
        void* const ff = SpawnStamped(L"wendussy_C", ue_wrap::FVector{off.X + 1000.f, off.Y, off.Z});
        UE_LOGI("[FURFUR] host: slot 1 sent to %.0f %.0f %.0f; a Furfur (ok=%d, element %u)", off.X, off.Y, off.Z,
                ff ? 1 : 0, ff ? coop::world_actor_sync::HostEnrollExSpawn(ff) : 0u);
    }
    void* const ff = FirstFurfur(at);
    ue_wrap::FVector fa{};
    const bool haveFf = ff && E::TryGetActorLocation(ff, fa);
    if (haveFf) g_ffLast = fa;
    static const bool hostShown = coop::config::ReadEnv("VOTVCOOP_FURFUR_HOST_SHOWN") == "1";
    static int s_hs = 0;
    if (host && hostShown && s_h == 1 && t >= 44000u && t < 60000u) {
        if (void* const ctrl = E::GetController(me)) E::SetControlRotation(ctrl, ue_wrap::FRotator{0.f, 180.f, 0.f});
        if (s_hs == 0 && t >= 47000u && ff) {
            s_hs = 1;
            coop::furfur_sight::DevHoldOwnSight(true);
            UE_LOGI("[FURFUR] host: its own copy's appear (ran=%d)", RunOn(ff, L"appear") ? 1 : 0);
        }
    }
    if (slot1 && s_c == 0 && t >= 48000u && ff) {
        s_c = 1;
        UE_LOGI("[FURFUR] slot 1: its copy's appear (ran=%d)", RunOn(ff, L"appear") ? 1 : 0);
    }
    if (slot1 && s_c < 3 && haveFf && t >= 44000u && t < 60000u) {
        const ue_wrap::FVector cam = E::GetCameraLocation();
        const float dx = fa.X - cam.X, dy = fa.Y - cam.Y, dz = fa.Z + 100.f - cam.Z;
        const float yaw = std::atan2(dy, dx) * 57.2957795f;
        const float pitch = std::atan2(dz, std::sqrt(dx * dx + dy * dy)) * 57.2957795f;
        if (void* const ctrl = E::GetController(me)) E::SetControlRotation(ctrl, ue_wrap::FRotator{pitch, yaw, 0.f});
    }
    if (slot1 && s_c == 1 && t >= 56000u) {
        s_c = 2;
        const bool shown = ff && !ue_wrap::furfur::IsHidden(ff);
        const uint32_t sent = coop::furfur_sight::DevRead().sent;
        UE_LOGI("[FURFUR] slot 1: its own sight test sent %u; its copy shown %d -- disappear run (ran=%d)", sent,
                shown ? 1 : 0, sent == 0 && shown && RunOn(ff, L"disappear") ? 1 : 0);
    }
    if (slot1 && s_c == 2 && t >= 80000u) {
        s_c = 3;
        void* const d = coop::furfur_sight::TakeDream();
        UE_LOGI("[FURFUR] slot 1: its nightmare's dream %ls (began=%d)", d ? R::ToString(R::NameOf(d)).c_str() : L"none",
                ue_wrap::sleep::BeginNightmare(d) ? 1 : 0);
    }
    static uint64_t s_next = 0;
    if (t < 44000u || t > 100000u || t < s_next) return;
    s_next = t + 2000u;
    int bones = 0;
    for (void* o : R::FindObjectsByClass(L"prop_C")) {
        ue_wrap::FVector q{};
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") && E::TryGetActorLocation(o, q) &&
            (q.X - g_ffLast.X) * (q.X - g_ffLast.X) + (q.Y - g_ffLast.Y) * (q.Y - g_ffLast.Y) < 500.f * 500.f)
            ++bones;
    }
    const auto c = coop::furfur_sight::DevRead();
    UE_LOGI("[FURFUR] %s t=%llu: furfurs %d, hidden %d at %.0f %.0f %.0f, seen here %d; props within 5 m %d, totems %d; "
            "sent %u vanished %u boned %u totems %u refused %u", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u),
            CountLive(L"wendussy_C"), haveFf && ue_wrap::furfur::IsHidden(ff) ? 1 : 0, g_ffLast.X, g_ffLast.Y, g_ffLast.Z,
            haveFf && ue_wrap::furfur::WasSeen(ff) ? 1 : 0, bones, CountLive(L"prop_wtotem_1_C"), c.sent, c.vanished,
            c.boned, c.totems, c.refused);
    if (host && t >= 96000u) UE_LOGI("[ENTITY] done");
}


// VOTVCOOP_ENTITY_PROBE=furfurhaunt: a Furfur haunts one player, seen by it alone. HOST 40 s: slot 1 sent 80 m off.
// VOTVCOOP_FURFUR_DRILL=natural (the default): a wendussy_C 10 m past slot 1, made to haunt slot 1 at 42 s, its appear
// at 47 s. =skull: slot 1 takes a wend skull into its hand at 44 s and drops it at 48 s; the host sets it alight at
// once the host has it as slot 1's, so its ten haunt slot 1 whoever stands nearest; 15 s later they step 15 m off it.
// =microwave: slot 1 starts a powered microwave the host put beside it; the skull's own `microwave` then runs with it.
// =microwaverun: the skull stands inside the microwave's box when slot 1 starts it, and the run itself microwaves it.
// =far: as natural, the Furfur 80 m past slot 1, past the 50 m its dream reaches; the host's own sight held.
// =random: the map's own Furfur picks a player each time it hides; its tries are made each 8 s and always taken, and
// each peer's view turns on its own shown copy. Slot 1, 44 s to
// 100 s: its view on its nearest shown copy. Slot 1, 104 s: its nightmare's dream. Every peer, each 2 s
// (`[FURFUR-H]`): the Furfurs here, those shown, those shown and drawn, the props within 5 m of the last one shown, the
// totems, and the haunt's and the sight's counters. Green: only slot 1 has one shown and drawn, the host's is shown but
// not drawn; it vanishes and its bones and totem cross; slot 1 dreams dream_wend_C. Red (furfur_haunt_off): the host
// draws it, slot 1's copy never shows.
bool FurfurHauntMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "furfurhaunt";
    return v;
}

namespace {
bool MeshDrawn(void* f) {
    const int32_t off = R::FindPropertyOffset(R::ClassOf(f), L"skeletalMesh");
    void* const mesh = off >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(f) + off) : nullptr;
    if (!mesh || !R::IsLive(mesh)) return false;
    ue_wrap::ParamFrame fr(R::FindDispatchFunctionCached(R::ClassOf(mesh), L"IsVisible"));
    return fr.valid() && ue_wrap::Call(mesh, fr) && fr.Get<bool>(L"ReturnValue");
}
ue_wrap::FVector g_fhLast{};
ue_wrap::FVector g_fhSlot1{};
// HOST: a Furfur moves only once its player stands 5 m from it, and a teleport can drop slot 1 through the world: the
// ten haunting slot 1 step 15 m off instead, as slot 1 walking away would leave them.
void StepOffSlot1() {
    int n = 0;
    for (void* o : R::FindObjectsByClass(L"wendussy_C")) {
        ue_wrap::FVector q{};
        if (!o || !R::IsLive(o) || coop::furfur_haunt::HauntedSlot(o) != 1 || !E::TryGetActorLocation(o, q)) continue;
        E::SetActorLocation(o, ue_wrap::FVector{q.X, q.Y + 1500.f, q.Z});
        ++n;
    }
    UE_LOGI("[FURFUR-H] host: %d Furfurs haunting slot 1 stepped 15 m from it", n);
}
// HOST: a skull slot 1 last held.
void* SlotOnesSkull() {
    for (void* o : R::FindObjectsByClass(L"prop_wendSkull_C"))
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") && coop::furfur_haunt::DevHandler(o) == 1)
            return o;
    return nullptr;
}
}  // namespace

void FurfurHauntStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    static const bool skull = coop::config::ReadEnv("VOTVCOOP_FURFUR_DRILL") == "skull";
    static const bool roam = coop::config::ReadEnv("VOTVCOOP_FURFUR_DRILL") == "random";
    static const bool microRun = coop::config::ReadEnv("VOTVCOOP_FURFUR_DRILL") == "microwaverun";
    static const bool micro = microRun || coop::config::ReadEnv("VOTVCOOP_FURFUR_DRILL") == "microwave";
    static int s_h = 0, s_c = 0;
    static void* s_ff = nullptr;
    static void* s_skull = nullptr;
    ue_wrap::FVector at{};
    E::TryGetActorLocation(me, at);
    // =random: the map's own Furfur, left to pick its players; only its tries made more often.
    static int s_r = 0;
    if (roam && host && s_r == 0 && t >= 40000u && session.IsSlotWorldReady(1)) {
        s_r = 1;
        int n = 0;
        for (void* o : R::FindObjectsByClass(L"wendussy_C")) {
            if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || ue_wrap::furfur::IsSkullBorn(o)) continue;
            const int32_t co = R::FindPropertyOffset(R::ClassOf(o), L"chance");
            const int32_t dl = R::FindPropertyOffset(R::ClassOf(o), L"delay");
            if (co >= 0) *reinterpret_cast<float*>(static_cast<char*>(o) + co) = 1.f;
            if (dl >= 0) *reinterpret_cast<float*>(static_cast<char*>(o) + dl) = 8.f;
            ++n;
        }
        UE_LOGI("[FURFUR-H] host: %d natural Furfur(s) try each 8 s, every try taken", n);
    }
    if (!micro && !roam && host && s_h == 0 && t >= 40000u && session.IsSlotWorldReady(1)) {
        s_h = 1;
        if (skull) {  // at slot 1's own spot: the game places a Furfur only where its player's view is blocked
            coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(1);
            if (rp && rp->valid()) E::TryGetActorLocation(rp->GetActor(), g_fhSlot1);
            UE_LOGI("[FURFUR-H] host: slot 1 at %.0f %.0f %.0f takes the skull", g_fhSlot1.X, g_fhSlot1.Y, g_fhSlot1.Z);
        } else {
            const ue_wrap::FVector off{at.X + 8000.f, at.Y, at.Z + 30.f};
            coop::teleport_client::OrderToPose(session, 1, off, ue_wrap::FRotator{});
            static const bool farArm = coop::config::ReadEnv("VOTVCOOP_FURFUR_DRILL") == "far";
            s_ff = SpawnStamped(L"wendussy_C", ue_wrap::FVector{off.X + (farArm ? 8000.f : 1000.f), off.Y, off.Z});
            UE_LOGI("[FURFUR-H] host: slot 1 sent to %.0f %.0f %.0f; a Furfur (ok=%d, element %u)", off.X, off.Y, off.Z,
                    s_ff ? 1 : 0, s_ff ? coop::world_actor_sync::HostEnrollExSpawn(s_ff) : 0u);
        }
    }
    if (host && s_h == 1 && t >= 42000u) {
        s_h = 2;
        if (s_ff && R::IsLive(s_ff)) coop::furfur_haunt::DevHaunt(s_ff, 1);
    }
    if (host && s_h == 2 && (skull ? t >= 50000u && SlotOnesSkull() : t >= 47000u)) {
        s_h = 3;
        if (skull) {
            // The skull slot 1 dropped, set alight as a fire would: no light and no microwave name its burner.
            s_skull = SlotOnesSkull();
            ue_wrap::FVector q{};
            float bd = 0.f;
            if (s_skull && E::TryGetActorLocation(s_skull, q))
                bd = (q.X - g_fhSlot1.X) * (q.X - g_fhSlot1.X) + (q.Y - g_fhSlot1.Y) * (q.Y - g_fhSlot1.Y);
            bool ok = false;
            if (s_skull) {
                ue_wrap::ParamFrame fr(R::FindDispatchFunctionCached(R::ClassOf(s_skull), L"ignite"));
                ok = fr.valid() && fr.Set<float>(L"fuel", 60.f) && ue_wrap::Call(s_skull, fr);
            }
            UE_LOGI("[FURFUR-H] host: the skull slot 1 dropped (%.0f cm off) burns (ran=%d)", s_skull ? std::sqrt(bd) : -1.f,
                    ok ? 1 : 0);
        } else if (s_ff && R::IsLive(s_ff)) {
            // =far: the host's own sight held, so slot 1's own view spots it on screen at 80 m.
            if (coop::config::ReadEnv("VOTVCOOP_FURFUR_DRILL") == "far") coop::furfur_sight::DevHoldOwnSight(true);
            const bool ran = RunOn(s_ff, L"appear");
            UE_LOGI("[FURFUR-H] host: its Furfur's appear (ran=%d), haunting slot %u: shown %d, drawn here %d", ran ? 1 : 0,
                    coop::furfur_haunt::HauntedSlot(s_ff), ue_wrap::furfur::IsHidden(s_ff) ? 0 : 1, MeshDrawn(s_ff) ? 1 : 0);
        }
    }
    // A Furfur moves only once its player stands 5 m from it: the skull's ten are born at the skull, so slot 1 walks off.
    static uint64_t s_burnT = 0;
    if (host && skull && s_h == 3 && !s_burnT) s_burnT = t;
    if (host && skull && s_h == 3 && t >= s_burnT + 15000u) {
        s_h = 4;
        StepOffSlot1();
    }
    // Slot 1 takes the skull into its hand and lets it go: the host's birth of it names slot 1 its last handler.
    static int s_l = 0;
    if (slot1 && skull && s_l == 0 && t >= 44000u) {
        s_l = 1;
        UE_LOGI("[FURFUR-H] slot 1: a skull in its hand (ok=%d)",
                coop::dev::drill_hand::TakeIntoHandNow(L"animalhead_0", L"prop_wendSkull_C") ? 1 : 0);
    }
    if (slot1 && skull && s_l == 1 && t >= 48000u) {
        s_l = 2;
        void* const fn = R::FindDispatchFunctionCached(R::ClassOf(me), L"simulateDrop");
        ue_wrap::ParamFrame fr(fn);
        UE_LOGI("[FURFUR-H] slot 1: its drop (ran=%d)",
                fn && fr.valid() && fr.Set<bool>(L"dontCollect", true) && ue_wrap::Call(me, fr) ? 1 : 0);
    }
    // =microwave: slot 1 starts a microwave beside it; the host then runs the skull's own `microwave` with it, a call a
    // second until the skull's roll (one in ten) sets it alight, so its ten haunt slot 1 whoever stands nearest.
    static int s_m = 0, s_mc = 0, s_mCalls = 0;
    static void* s_mw = nullptr;
    static uint64_t s_mNext = 0, s_mBurnT = 0;
    coop::RemotePlayer* const rp1 = host ? coop::players::Registry::Get().Puppet(1) : nullptr;
    if (micro && host && s_m == 0 && t >= 40000u && session.IsSlotWorldReady(1) && rp1 && rp1->valid() && rp1->HasPose() &&
        E::TryGetActorLocation(rp1->GetActor(), g_fhSlot1)) {
        s_m = 1;
        s_mw = SpawnStamped(L"prop_microwave_C", ue_wrap::FVector{g_fhSlot1.X + 150.f, g_fhSlot1.Y, g_fhSlot1.Z});
        int32_t off = -1;
        uint8_t mask = 0;
        if (s_mw && R::FindBoolProperty(R::ClassOf(s_mw), L"powered", off, mask) && off >= 0)
            static_cast<uint8_t*>(s_mw)[off] |= mask;  // as a cord would
        UE_LOGI("[FURFUR-H] host: a powered microwave 1.5 m from slot 1 at %.0f %.0f %.0f (ok=%d)", g_fhSlot1.X,
                g_fhSlot1.Y, g_fhSlot1.Z, s_mw ? 1 : 0);
    }
    // =microwaverun: the skull inside the microwave's box once it stands, so its own run microwaves it.
    static uint64_t s_mwT = 0;
    if (microRun && host && s_m == 1 && s_mw && !s_skull) {
        if (!s_mwT) s_mwT = t;
        const int32_t bo = R::FindPropertyOffset(R::ClassOf(s_mw), L"Box");
        void* const box = bo >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(s_mw) + bo) : nullptr;
        ue_wrap::FVector in{};
        if (t >= s_mwT + 2000u && box && E::TryGetComponentLocation(box, in)) {
            s_skull = SpawnStamped(L"prop_wendSkull_C", in);
            UE_LOGI("[FURFUR-H] host: a skull inside the microwave's box at %.0f %.0f %.0f (ok=%d)", in.X, in.Y, in.Z,
                    s_skull ? 1 : 0);
        }
    }
    if (microRun && host && s_mw && t >= s_mNext && s_m >= 1 && s_m < 3) {
        s_mNext = t + 2000u;
        const int32_t oo = R::FindPropertyOffset(R::ClassOf(s_mw), L"objectsInside");
        const int32_t n = oo >= 0 ? *reinterpret_cast<int32_t*>(static_cast<char*>(s_mw) + oo + 8) : -1;
        int32_t ao = -1, to = R::FindPropertyOffset(R::ClassOf(s_mw), L"time");
        uint8_t am = 0;
        const bool active = R::FindBoolProperty(R::ClassOf(s_mw), L"active", ao, am) && ao >= 0 &&
                            (static_cast<uint8_t*>(s_mw)[ao] & am);
        UE_LOGI("[FURFUR-H] host: the microwave %s, %.1f s left, %d inside; the skull %s", active ? "runs" : "is off",
                to >= 0 ? *reinterpret_cast<float*>(static_cast<char*>(s_mw) + to) : -1.f, n,
                s_skull && R::IsLive(s_skull) ? "stands" : "is gone");
        if (s_m == 2 && (!s_skull || !R::IsLive(s_skull) || t >= s_mBurnT + 120000u)) {
            s_m = 3;
            s_mBurnT = t;
        }
    }
    if (micro && host && s_m == 1 && s_mw && coop::prop_act_kitchen::MicrowaveStarter(s_mw) == 1) {
        s_m = 2;
        s_mBurnT = t;
        if (!microRun)
            s_skull = SpawnStamped(L"prop_wendSkull_C", ue_wrap::FVector{g_fhSlot1.X + 150.f, g_fhSlot1.Y + 100.f, g_fhSlot1.Z});
        UE_LOGI("[FURFUR-H] host: slot 1 started the microwave%s (ok=%d)", microRun ? " with the skull inside" : "; a skull beside it",
                s_skull ? 1 : 0);
    }
    if (micro && !microRun && host && s_m == 2 && t >= s_mNext) {
        s_mNext = t + 1500u;
        if (!s_skull || !R::IsLive(s_skull) || s_mCalls >= 60) {
            s_m = 3;
            s_mBurnT = t;
            UE_LOGI("[FURFUR-H] host: the skull's microwave run %d times; the skull %s", s_mCalls,
                    s_skull && R::IsLive(s_skull) ? "still stands" : "burned and is gone");
        } else {
            ue_wrap::ParamFrame fr(R::FindDispatchFunctionCached(R::ClassOf(s_skull), L"microwave"));
            if (fr.valid() && fr.Set<void*>(L"microwave", s_mw) && ue_wrap::Call(s_skull, fr)) ++s_mCalls;
        }
    }
    if (micro && host && s_m == 3 && t >= s_mBurnT + 15000u) {
        s_m = 4;
        StepOffSlot1();
    }
    if (micro && slot1 && s_mc < (microRun ? 10 : 3) &&
        t >= (microRun ? 50000u : 46000u) + (microRun ? 7000u : 4000u) * static_cast<uint64_t>(s_mc)) {
        ++s_mc;
        void* mw = nullptr;
        float md = 1e30f;
        for (void* o : R::FindObjectsByClass(L"prop_microwave_C")) {
            ue_wrap::FVector q{};
            if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
            const float d = (q.X - at.X) * (q.X - at.X) + (q.Y - at.Y) * (q.Y - at.Y);
            if (d < md) { md = d; mw = o; }
        }
        ue_wrap::FVector q{};
        bool ok = false;
        if (mw && E::TryGetActorLocation(mw, q)) {
            int32_t off = -1;
            uint8_t mask = 0;
            if (R::FindBoolProperty(R::ClassOf(mw), L"powered", off, mask) && off >= 0) static_cast<uint8_t*>(mw)[off] |= mask;
            ok = ue_wrap::prop_use::CallActionOptionIndex(mw, me, nullptr, q, 8, nullptr);
        }
        UE_LOGI("[FURFUR-H] slot 1: its start of the microwave %.0f cm off (ran=%d)", mw ? std::sqrt(md) : -1.f, ok ? 1 : 0);
    }
    // Every Furfur here: the nearest shown one, and the counts.
    int all = 0, shown = 0, drawn = 0, haunting1 = 0;
    void* nearF = nullptr;
    float nd = 1e30f;
    for (void* o : R::FindObjectsByClass(L"wendussy_C")) {
        ue_wrap::FVector q{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
        ++all;
        if (host && coop::furfur_haunt::HauntedSlot(o) == 1) ++haunting1;
        if (ue_wrap::furfur::IsHidden(o)) continue;
        ++shown;
        if (MeshDrawn(o)) ++drawn;
        const float d = (q.X - at.X) * (q.X - at.X) + (q.Y - at.Y) * (q.Y - at.Y);
        if (d < nd) {
            nd = d;
            nearF = o;
            g_fhLast = q;
        }
    }
    if ((slot1 || roam) && nearF && t >= 44000u && t < (roam ? 380000u : skull || micro ? 260000u : 100000u)) {
        const ue_wrap::FVector cam = E::GetCameraLocation();
        const float dx = g_fhLast.X - cam.X, dy = g_fhLast.Y - cam.Y, dz = g_fhLast.Z + 100.f - cam.Z;
        const float yaw = std::atan2(dy, dx) * 57.2957795f;
        const float pitch = std::atan2(dz, std::sqrt(dx * dx + dy * dy)) * 57.2957795f;
        if (void* const ctrl = E::GetController(me)) E::SetControlRotation(ctrl, ue_wrap::FRotator{pitch, yaw, 0.f});
    }
    if (slot1 && s_c == 0 && t >= (roam ? 384000u : skull || micro ? 204000u : 104000u)) {
        s_c = 1;
        void* const d = coop::furfur_sight::TakeDream();
        UE_LOGI("[FURFUR-H] slot 1: its nightmare's dream %ls (began=%d)", d ? R::ToString(R::NameOf(d)).c_str() : L"none",
                ue_wrap::sleep::BeginNightmare(d) ? 1 : 0);
    }
    static uint64_t s_next = 0;
    if (t < 44000u || t > 420000u || t < s_next) return;
    s_next = t + 2000u;
    int bones = 0;
    for (void* o : R::FindObjectsByClass(L"prop_C")) {
        ue_wrap::FVector q{};
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") && E::TryGetActorLocation(o, q) &&
            (q.X - g_fhLast.X) * (q.X - g_fhLast.X) + (q.Y - g_fhLast.Y) * (q.Y - g_fhLast.Y) < 500.f * 500.f)
            ++bones;
    }
    const auto h = coop::furfur_haunt::DevRead();
    const auto c = coop::furfur_sight::DevRead();
    UE_LOGI("[FURFUR-H] %s t=%llu: furfurs %d (haunting slot 1: %d), shown %d, drawn %d, last at %.0f %.0f %.0f; props "
            "within 5 m %d, totems %d; shows sent %u hides sent %u shown %u faded %u moves %u cam %llu; seen sent %u "
            "vanished %u boned %u; here at %.0f %.0f %.0f",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), all, haunting1, shown, drawn, g_fhLast.X,
            g_fhLast.Y, g_fhLast.Z, bones, CountLive(L"prop_wtotem_1_C"), h.showsSent, h.hidesSent, h.shown, h.faded,
            h.moves, coop::served_player::DevCameraAnswers(), c.sent, c.vanished, c.boned, at.X, at.Y, at.Z);
    if (host && t >= (roam ? 406000u : skull || micro ? 226000u : 126000u)) UE_LOGI("[ENTITY] done");
}


// VOTVCOOP_ENTITY_PROBE=bunnyhit: whether the angry bunny's lasers hurt a client. HOST 50 s: an angry bunny 8 m past slot 1
// (away from the host) and 3 m up, served slot 1; 50 s on, it ends. Every peer, each 3 s
// (`[BUNNY]`): the lasers begun here, its own and the host's mirrors, and the damage on its own player, delivered by the
// host or its own (the caller named), and on the host the slot the bunny is served. Fixed: slot 1 is delivered the host's
// hits and begins no laser of its own. Red (laser_hit_off): slot 1 takes nothing.
bool BunnyHitMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "bunnyhit";
    return v;
}

namespace {
UE_FACT_FN(kRowBunnyLaserBegin, "entity_probe", L"doohickeyLazer_C", L"ReceiveBeginPlay", Declared);
UE_FACT_FN(kRowBunnyAddDamage, "entity_probe", L"mainPlayer_C", L"addDamage", Declared);
constexpr int kTagBunny = 0x42554E59;   // 'BUNY'
uint32_t g_bLaserOwn = 0, g_bLaserMirror = 0, g_bDelivered = 0, g_bOwnHit = 0;
std::wstring g_bOwnBy;
ue_wrap::script_gate::Verdict BunnyLaserPre(const ue_wrap::script_gate::Call& c) {
    if (c.object && (coop::world_actor_sync::IsMirroredActor(c.object) || coop::world_actor_sync::IsMaterializingMirror()))
        ++g_bLaserMirror;
    else if (c.object)
        ++g_bLaserOwn;
    return ue_wrap::script_gate::Verdict::Run;
}
ue_wrap::script_gate::Verdict BunnyDamagePre(const ue_wrap::script_gate::Call& c) {
    if (!c.object || !coop::players::Registry::Get().IsLocal(c.object)) return ue_wrap::script_gate::Verdict::Run;
    if (coop::player_hit::InApply()) {
        ++g_bDelivered;
    } else {
        ++g_bOwnHit;
        g_bOwnBy = c.callerObject ? R::ClassNameOf(c.callerObject) : L"?";
    }
    return ue_wrap::script_gate::Verdict::Run;
}
}  // namespace

void BunnyHitStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    namespace sg = ue_wrap::script_gate;
    static bool s_watched = false;
    if (!s_watched) {
        s_watched = true;
        const bool a = sg::WatchName(kRowBunnyLaserBegin, kTagBunny, &BunnyLaserPre, nullptr);
        const bool b = sg::WatchName(kRowBunnyAddDamage, kTagBunny + 1, &BunnyDamagePre, nullptr);
        UE_LOGI("[BUNNY] %s: the watches %s %s", host ? "host" : "client", a ? "taken" : "REFUSED", b ? "taken" : "REFUSED");
    }
    sg::ResolvePendingNames();
    static int s_did = 0;
    static uint64_t s_at = 0;
    static void* s_bunny = nullptr;
    coop::RemotePlayer* const rp = host ? coop::players::Registry::Get().Puppet(1) : nullptr;
    ue_wrap::FVector p1{}, ph{};
    if (host && s_did == 0 && t >= 50000u && session.IsSlotWorldReady(1) && rp && rp->valid() && rp->HasPose() &&
        E::TryGetActorLocation(rp->GetActor(), p1) && E::TryGetActorLocation(me, ph)) {
        s_did = 1;
        s_at = t;
        float dx = p1.X - ph.X, dy = p1.Y - ph.Y;
        const float d = std::sqrt(dx * dx + dy * dy);
        if (d < 50.f) { dx = 1.f; dy = 0.f; } else { dx /= d; dy /= d; }
        s_bunny = SpawnStamped(L"superHolyShitAngryBunny_C", ue_wrap::FVector{p1.X + dx * 800.f, p1.Y + dy * 800.f, p1.Z + 300.f});
        UE_LOGI("[BUNNY] host: an angry bunny 8 m past slot 1 (ok=%d, element %u)", s_bunny ? 1 : 0,
                s_bunny ? coop::world_actor_sync::HostEnrollExSpawn(s_bunny) : 0u);
    } else if (host && s_did == 1 && t < s_at + 50000u) {
        // The players stand together at the base, and its hunt keeps a target until another is 3 m nearer: served slot 1
        // here, it keeps slot 1.
        if (s_bunny && R::IsLive(s_bunny) && coop::served_player::ServedSlot(s_bunny) != 1)
            coop::served_player::Serve(s_bunny, 1, coop::served_player::kPlayerPawn);
    } else if (host && s_did == 1 && t >= s_at + 50000u) {
        s_did = 2;
        if (s_bunny && R::IsLive(s_bunny)) E::DestroyActor(s_bunny);
        UE_LOGI("[BUNNY] host: the bunny ended");
    }
    static uint64_t s_report = 0;
    if (t < 52000u || t > 200000u || t < s_report) return;
    s_report = t + 3000u;
    UE_LOGI("[BUNNY] slot %u t=%llu: lasers own %u mirror %u; damage delivered %u, own %u%s%ls; served %d", 
            static_cast<unsigned>(coop::players::Registry::Get().LocalPeerId()), static_cast<unsigned long long>(t / 1000u),
            g_bLaserOwn, g_bLaserMirror, g_bDelivered, g_bOwnHit, g_bOwnHit ? " (last by " : "",
            g_bOwnHit ? (g_bOwnBy + L")").c_str() : L"",
            host && s_bunny && R::IsLive(s_bunny) ? static_cast<int>(coop::served_player::ServedSlot(s_bunny)) : -1);
    if (host && s_did == 2 && t >= s_at + 4000u) UE_LOGI("[ENTITY] done");
}


// VOTVCOOP_ENTITY_PROBE=nesthunt: whether a woken wasp nest mints swarms for a client beside it. HOST 50 s: slot 1 sent 80 m
// off; 8 s on, a wasp nest 3 m from it, woken by its own `hitted`; 60 s on, it ends. HOST each 3 s (`[NEST]`): the swarms
// alive, the slot the nest is served and how far the host stands from it. Fixed: swarms rise while the host stands past
// 50 m. Red (hunt_nest_off): none.
bool NestHuntMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "nesthunt";
    return v;
}

void NestHuntStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    if (!host) {
        // The sting that follows: this player's health and the swarms its machine holds, each 3 s from 58 s.
        static uint64_t s_next = 0;
        if (t < 58000u || t > 130000u || t < s_next) return;
        s_next = t + 3000u;
        float health = -1.f;
        ue_wrap::vitals::Read(ue_wrap::vitals::Field::Health, &health);
        UE_LOGI("[NEST] slot %u t=%llu: health %.0f, swarms here %d",
                static_cast<unsigned>(coop::players::Registry::Get().LocalPeerId()),
                static_cast<unsigned long long>(t / 1000u), health, CountLive(L"waspSwarm_C"));
        return;
    }
    static int s_did = 0;
    static uint64_t s_at = 0;
    static void* s_nest = nullptr;
    static ue_wrap::FVector s_off{};
    static int s_peak = 0;
    ue_wrap::FVector at{};
    E::TryGetActorLocation(me, at);
    if (s_did == 0 && t >= 50000u && session.IsSlotWorldReady(1)) {
        s_did = 1;
        s_at = t;
        s_off = ue_wrap::FVector{at.X + 8000.f, at.Y, at.Z + 30.f};
        UE_LOGI("[NEST] host: slot 1 sent to %.0f %.0f %.0f (ok=%d)", s_off.X, s_off.Y, s_off.Z,
                coop::teleport_client::OrderToPose(session, 1, s_off, ue_wrap::FRotator{}) ? 1 : 0);
    } else if (s_did == 1 && t >= s_at + 8000u) {
        s_did = 2;
        s_at = t;
        s_nest = SpawnStamped(L"prop_waspnest_C", ue_wrap::FVector{s_off.X + 300.f, s_off.Y, s_off.Z + 50.f});
        bool woke = false;
        if (s_nest) {
            ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(s_nest), L"hitted"));
            woke = f.valid() && ue_wrap::Call(s_nest, f);
        }
        UE_LOGI("[NEST] host: a wasp nest 3 m from slot 1 (ok=%d), woken (ran=%d)", s_nest ? 1 : 0, woke ? 1 : 0);
    } else if (s_did == 2 && t >= s_at + 60000u) {
        s_did = 3;
        if (s_nest && R::IsLive(s_nest)) E::DestroyActor(s_nest);
        UE_LOGI("[NEST] host: the nest ended; swarms at their most %d", s_peak);
    }
    static uint64_t s_report = 0;
    if (s_did < 2 || t < s_report) return;
    s_report = t + 3000u;
    const int swarms = CountLive(L"waspSwarm_C");
    if (s_did == 2 && swarms > s_peak) s_peak = swarms;
    ue_wrap::FVector n{};
    const bool live = s_nest && R::IsLive(s_nest) && E::TryGetActorLocation(s_nest, n);
    const float d = live ? std::sqrt((n.X - at.X) * (n.X - at.X) + (n.Y - at.Y) * (n.Y - at.Y)) / 100.f : -1.f;
    UE_LOGI("[NEST] host t=%llu: swarms %d (most %d); the nest served %d, the host %.0f m from it",
            static_cast<unsigned long long>(t / 1000u), swarms, s_peak,
            live ? static_cast<int>(coop::served_player::ServedSlot(s_nest)) : -1, d);
    if (s_did == 3) UE_LOGI("[ENTITY] done");
}

}  // namespace coop::dev::entity_probe::detail
