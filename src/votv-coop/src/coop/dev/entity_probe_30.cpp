// coop/dev/entity_probe_30.cpp -- the entity probe's rufusgrab arm (coop/creatures/hunt_target's Rufus row and
// coop/player/player_damage's Rufus delivery), and the sleepev arm's late legs (coop/world/sleep_events' claim judge,
// coop/creatures/nisse_sync's midnight wake judge).

#include "entity_probe_detail.h"   // co-located private header
#include "coop/config/config.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/player/player_hit.h"
#include "coop/player/players_registry.h"
#include "coop/player/puppet_drive.h"
#include "coop/session/teleport_client.h"
#include "ue_wrap/actors/sleep.h"
#include "ue_wrap/actors/vitals.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/facts/function_row.h"
#include "ue_wrap/world/daynightcycle.h"
#include "ue_wrap/world/world_singleton.h"

#include <cmath>
#include <cstdint>

namespace coop::dev::entity_probe::detail {

namespace E = ue_wrap::engine;
namespace R = ue_wrap::reflection;

namespace {
bool CallOn(void* o, const wchar_t* fn) {
    ue_wrap::ParamFrame f(o ? R::FindDispatchFunctionCached(R::ClassOf(o), fn) : nullptr);
    return f.valid() && ue_wrap::Call(o, f);
}
void* Tree() {
    for (void* o : R::FindObjectsByClass(L"prop_xmastree_C"))
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) return o;
    return nullptr;
}
// Slot 1's tree's night marked (as its tick marks it while its player sleeps past midnight), then its woken.
bool WakeTree() {
    void* const tree = Tree();
    int32_t off = -1;
    uint8_t mask = 0;
    if (!tree || !R::FindBoolProperty(R::ClassOf(tree), L"sleptThroughMidnight", off, mask)) return false;
    static_cast<uint8_t*>(tree)[off] |= mask;
    return CallOn(tree, L"woken");
}
}  // namespace

// The sleepev arm's late legs. SLOT 1 140 s, awake: a dream claim sent raw, which the host refuses (the slot is awake).
// 146 s: a Christmas tree stands by it and it sleeps. HOST 150 s: a day onto its clock (the cheat menu's day button, as
// midnight_drill writes it), so slot 1's rest crosses midnight; 154 s: its own tree stands. SLOT 1 158 s: wakes, its
// tree's night marked and its woken run, which is asked of the host and runs the host's tree; 164 s: the same again,
// refused (this rest's wake was asked already). Green: the host logs the claim refused, the tree woken once and the
// second wake refused.
void SleepEvLate(coop::net::Session& session, bool host, bool slot1, uint64_t t, const ue_wrap::FVector& at) {
    static int s_c = 0, s_h = 0;
    if (slot1 && s_c == 0 && t >= 140000u) {
        s_c = 1;
        coop::net::DreamerPayload p{0, {0, 0, 0}};
        UE_LOGI("[SLEEPEV] slot 1: awake, a dream claim sent raw (sent=%d)",
                session.SendReliable(coop::net::ReliableKind::DreamerClaim, &p, sizeof(p)) ? 1 : 0);
    } else if (slot1 && s_c == 1 && t >= 146000u) {
        s_c = 2;
        const bool stood = SpawnStamped(L"prop_xmastree_C", ue_wrap::FVector{at.X + 600.f, at.Y, at.Z}) != nullptr;
        void* const bed = ue_wrap::sleep::NearestBed(at);
        ue_wrap::vitals::Write(ue_wrap::vitals::Field::Sleep, 80.f);
        UE_LOGI("[SLEEPEV] slot 1: a tree (ok=%d); sleeps in %ls (ran=%d)", stood ? 1 : 0,
                bed ? R::ToString(R::NameOf(bed)).c_str() : L"none", bed && ue_wrap::sleep::CallSleep(bed) ? 1 : 0);
    } else if (slot1 && s_c == 2 && t >= 158000u) {
        s_c = 3;
        const bool woke = CallOn(ue_wrap::world_singleton::Gamemode(), L"wakeup");
        if (!Tree()) SpawnStamped(L"prop_xmastree_C", ue_wrap::FVector{at.X + 600.f, at.Y, at.Z});
        UE_LOGI("[SLEEPEV] slot 1: wakes (ran=%d); its tree's woken (ran=%d)", woke ? 1 : 0, WakeTree() ? 1 : 0);
    } else if (slot1 && s_c == 3 && t >= 164000u) {
        s_c = 4;
        if (!Tree()) SpawnStamped(L"prop_xmastree_C", ue_wrap::FVector{at.X + 600.f, at.Y, at.Z});
        UE_LOGI("[SLEEPEV] slot 1: its tree's woken again, the same rest (ran=%d)", WakeTree() ? 1 : 0);
    }
    if (!host) return;
    namespace DNC = ue_wrap::daynightcycle;
    if (s_h == 0 && t >= 150000u) {
        s_h = 1;
        float total = 0.f, day = 0.f, scale = 0.f, maxT = 0.f;
        int32_t h = 0, m = 0, z = -1;
        const bool read = DNC::ReadClock(total, day, scale) && DNC::ReadMaxTime(maxT) && maxT > 0.f && DNC::ReadTimeZ(h, m, z);
        if (read) DNC::ApplyClock(total + maxT, day + maxT);
        UE_LOGI("[SLEEPEV] host: a day onto the clock (read=%d, day number %d at %d:%02d)", read ? 1 : 0, z, h, m);
    } else if (s_h == 1 && t >= 154000u) {
        s_h = 2;
        int32_t h = 0, m = 0, z = -1;
        DNC::ReadTimeZ(h, m, z);
        const bool stood = Tree() || SpawnStamped(L"prop_xmastree_C", ue_wrap::FVector{at.X + 600.f, at.Y, at.Z});
        UE_LOGI("[SLEEPEV] host: day number %d now; a tree here (ok=%d)", z, stood ? 1 : 0);
    } else if (s_h == 2 && t >= 160000u) {
        s_h = 3;
        if (!Tree()) SpawnStamped(L"prop_xmastree_C", ue_wrap::FVector{at.X + 600.f, at.Y, at.Z});
    }
}

// VOTVCOOP_ENTITY_PROBE=rufusgrab: Rufus grab the player beside them. HOST, once slot 1's world is ready and t >= 60 s:
// slot 1 sent 25 m from the host; 6 s on, three Rufus on a 1.5 m ring around slot 1. Every peer counts the Rufus's damage verb on its own player (Add Player Damage with a rufus_C caller):
// delivered (applied by player_hit) or its own copy's; the host also counts the Rufus grabbing (`grabb`). Each 3 s to
// 40 s after the break (`[RGRAB]`); 32 s after it the host's Rufus end. Fixed: the host's own player takes none, slot 1's arrives delivered, its copies make
// none. Red (rufus_hunt_off): the grab beside slot 1 holds and hurts the host, and slot 1's copies hurt slot 1.
bool RufusGrabMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "rufusgrab";
    return v;
}

namespace {

UE_FACT_FN(kRowRgrabDamage, "entity_probe", nullptr, L"Add Player Damage", AnyClass);
constexpr int kTagRgrab = 0x52475242;   // 'RGRB'
uint32_t g_rgDelivered = 0, g_rgOwn = 0;

ue_wrap::script_gate::Verdict RgrabPre(const ue_wrap::script_gate::Call& c) {
    if (!c.object || !coop::players::Registry::Get().IsLocal(c.object)) return ue_wrap::script_gate::Verdict::Run;
    if (coop::player_hit::InApply()) ++g_rgDelivered;
    else if (c.callerObject && R::ClassNameOf(c.callerObject) == L"rufus_C") ++g_rgOwn;
    return ue_wrap::script_gate::Verdict::Run;
}

int RufusGrabbing(int& live) {
    int n = 0;
    live = 0;
    int32_t off = -1;
    uint8_t mask = 0;
    for (void* o : R::FindObjectsByClass(L"rufus_C")) {
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__")) continue;
        ++live;
        if (off < 0 && !R::FindBoolProperty(R::ClassOf(o), L"grabb", off, mask)) return -1;
        n += (static_cast<const uint8_t*>(o)[off] & mask) ? 1 : 0;
    }
    return n;
}

}  // namespace

void RufusGrabStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    namespace sg = ue_wrap::script_gate;
    static bool s_watched = false;
    if (!s_watched) {
        s_watched = true;
        UE_LOGI("[RGRAB] %s: the damage watch %s", host ? "host" : "client",
                sg::WatchName(kRowRgrabDamage, kTagRgrab, &RgrabPre, nullptr) ? "taken" : "REFUSED");
    }
    sg::ResolvePendingNames();
    static int s_did = 0;
    static uint64_t s_at = 0;
    static ue_wrap::FVector s_away{};
    if (host && s_did == 0 && t >= 60000u && session.IsSlotWorldReady(1)) {
        s_did = 1;
        s_at = t;
        ue_wrap::FVector base{};
        E::TryGetActorLocation(me, base);
        s_away = ue_wrap::FVector{base.X + 2500.f, base.Y, base.Z + 20.f};
        UE_LOGI("[RGRAB] host: slot 1 sent 25 m away (ok=%d)",
                coop::teleport_client::OrderToPose(session, 1, s_away, ue_wrap::FRotator{}) ? 1 : 0);
    } else if (host && s_did == 1 && t >= s_at + 6000u) {
        // Three Rufus on a 1.5 m ring around slot 1 (a goose's break scatters its hundred far off, so they come to no one).
        s_did = 3;
        s_at = t;
        ue_wrap::FVector p1{};
        void* const pup = coop::puppet_drive::Puppet(1).GetActor();
        if (!pup || !E::TryGetActorLocation(pup, p1)) p1 = s_away;
        int made = 0;
        for (int i = 0; i < 3; ++i) {
            const float a = 6.2831853f * static_cast<float>(i) / 3.f;
            made += SpawnStamped(L"rufus_C", ue_wrap::FVector{p1.X + 150.f * std::cos(a), p1.Y + 150.f * std::sin(a), p1.Z + 20.f})
                        ? 1
                        : 0;
        }
        UE_LOGI("[RGRAB] host: %d Rufus on a 1.5 m ring around slot 1 at %.0f %.0f %.0f", made, p1.X, p1.Y, p1.Z);
    } else if (host && s_did == 3 && t >= s_at + 32000u) {
        // The host's Rufus ended, so each client's copies go too (their ReceiveDestroyed).
        s_did = 4;
        int n = 0;
        for (void* o : R::FindObjectsByClass(L"rufus_C"))
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) n += E::DestroyActor(o) ? 1 : 0;
        UE_LOGI("[RGRAB] host: %d Rufus ended", n);
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t < s_report) return;
    s_report = t + 3000u;
    int live = 0;
    const int grabbing = RufusGrabbing(live);
    float sum = 0.f;
    int n = 0;
    ue_wrap::FVector p1{};
    void* const pup1 = host ? coop::puppet_drive::Puppet(1).GetActor() : me;
    if (pup1 && E::TryGetActorLocation(pup1, p1))
        for (void* o : R::FindObjectsByClass(L"rufus_C")) {
            ue_wrap::FVector q{};
            if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
            sum += std::sqrt((q.X - p1.X) * (q.X - p1.X) + (q.Y - p1.Y) * (q.Y - p1.Y)) / 100.f;
            ++n;
        }
    const uint8_t slot = coop::players::Registry::Get().LocalPeerId();
    UE_LOGI("[RGRAB] slot %u t=%llu: rufus %d (%.1f m from slot 1 on average), grabbing %d; damage on this player delivered "
            "%u, own copies' %u; alive %d",
            static_cast<unsigned>(slot), static_cast<unsigned long long>(t / 1000u), live, n ? sum / n : -1.f, grabbing,
            g_rgDelivered, g_rgOwn,
            coop::players::Registry::Get().SlotAlive(slot) ? 1 : 0);
    if (host && s_did == 4 && t >= s_at + 40000u) UE_LOGI("[ENTITY] done");
}

}  // namespace coop::dev::entity_probe::detail
