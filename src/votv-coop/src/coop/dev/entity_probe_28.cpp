// src/coop/dev/entity_probe_28.cpp -- part 28 of entity_probe (see coop/dev/entity_probe.h); its arms are told where each is
// defined. TEST-ONLY.

#include "entity_probe_detail.h"   // co-located private header

#include "coop/player/puppet_drive.h"
#include "coop/world/bed_fire.h"
#include "coop/creatures/served_player.h"
#include "coop/player/player_hit.h"
#include "ue_wrap/actors/prop_use.h"
#include "coop/dev/drill_hand.h"
#include "coop/session/teleport_client.h"
#include "coop/world/world_actor_sync.h"
#include "coop/world/sleep_events.h"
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
    return ArmIs("lakeglow");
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
    if (host && t >= 102000u) ArmDone();
}

// VOTVCOOP_ENTITY_PROBE=lockerhead: the gamemode's locker head is the host's, and its scare the opener's
// (coop/interactables/interactable_sync's locker head lane). HOST 60 s: the locker nearest slot 1 given the head flag,
// closed, and the lane told as after the gamemode's roll; SLOT 1 at 68 s opens the locker nearest it. Every peer each 3 s
// from 62 s (`[LHEAD]`): its lockers with the head flag, and the head scares (lockerguy_C begin plays) it spawned.
bool LockerHeadMode() {
    return ArmIs("lockerhead");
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
    if (host && t >= 92000u) ArmDone();
}

// VOTVCOOP_ENTITY_PROBE=bedfire: a client's cigarette fire in the bed is the host's (coop/world/bed_fire). SLOT 1 58 s:
// moved beside the gamemode's bed; 64 s: a cig_C spawned on it, and its first tick run with the gamemode asleep, again
// and again (its health filled after each) until the tick's 4% roll starts its fire. Every peer each 3 s from 62 s
// (`[BFIRE]`): its live fire_C and the lane's counts. Green: one fire on every peer, the client's own ended; red
// (bed_fire_off): the client's fire alone.
bool BedFireMode() {
    return ArmIs("bedfire");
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
    if (host && t >= 112000u) ArmDone();
}

// VOTVCOOP_ENTITY_PROBE=sleepev: the eventer's sleep events taken by a client (coop/world/sleep_events). HOST 60 s: a
// bedEvent_C 10 m from slot 1; SLOT 1 64 s sleeps in the bed nearest it, 74 s wakes (the gamemode's wakeup). HOST 90 s:
// an event_arirTreehouseSleep_C; SLOT 1 94 s sleeps, 104 s wakes. HOST 120 s: a dreamer_dreambase_C; SLOT 1 124 s
// sleeps, 128 s has a nightmare as its roll's win makes one, 134 s wakes; then the claim and Nisse legs
// (SleepEvLate). Every peer each 3 s from 62 s (`[SLEEPEV]`): the events and dreamers here, its own place, the dreams
// it holds and the lane's counts. Green: slot 1 lands by the bed event, then at the pillow, then dreams the dreambase
// while the host's dreamer ends; red (sleep_events_off): none of it.
bool SleepEvMode() {
    return ArmIs("sleepev");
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
    if (host && t >= 176000u) ArmDone();
}

// VOTVCOOP_ENTITY_PROBE=bunnyhit: whether the angry bunny's lasers hurt a client. HOST 50 s: an angry bunny 8 m past slot 1
// (away from the host) and 3 m up, served slot 1; 50 s on, it ends. Every peer, each 3 s
// (`[BUNNY]`): the lasers begun here, its own and the host's mirrors, and the damage on its own player, delivered by the
// host or its own (the caller named), and on the host the slot the bunny is served. Fixed: slot 1 is delivered the host's
// hits and begins no laser of its own. Red (laser_hit_off): slot 1 takes nothing.
bool BunnyHitMode() {
    return ArmIs("bunnyhit");
}

namespace {
UE_FACT_FN(kRowBunnyLaserBegin, "entity_probe", L"doohickeyLazer_C", L"ReceiveBeginPlay", Declared);
UE_FACT_FN(kRowBunnyAddDamage, "entity_probe", L"mainPlayer_C", L"addDamage", Declared);
constexpr int kTagBunny = 0x42554E59;   // 'BUNY'
uint32_t g_bLaserOwn = 0, g_bLaserMirror = 0, g_bDelivered = 0, g_bOwnHit = 0;
std::wstring g_bOwnBy;
ue_wrap::script_gate::Verdict BunnyLaserPre(const ue_wrap::script_gate::Call& c) {
    if (c.object && (coop::world_actor_sync::IsMirroredActor(c.object) || coop::world_actor_sync::MaterializingActor() == c.object))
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
                s_bunny ? coop::world_actor_sync::HostEnroll(s_bunny) : 0u);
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
    if (host && s_did == 2 && t >= s_at + 4000u) ArmDone();
}


// VOTVCOOP_ENTITY_PROBE=nesthunt: whether a woken wasp nest mints swarms for a client beside it. HOST 50 s: slot 1 sent 80 m
// off; 8 s on, a wasp nest 3 m from it, woken by its own `hitted`; 60 s on, it ends. HOST each 3 s (`[NEST]`): the swarms
// alive, the slot the nest is served and how far the host stands from it. Fixed: swarms rise while the host stands past
// 50 m. Red (hunt_nest_off): none.
bool NestHuntMode() {
    return ArmIs("nesthunt");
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
    if (s_did == 3) ArmDone();
}

}  // namespace coop::dev::entity_probe::detail
