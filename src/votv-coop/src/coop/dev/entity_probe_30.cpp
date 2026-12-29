// coop/dev/entity_probe_30.cpp -- the entity probe's rufusgrab arm (coop/creatures/hunt_target's Rufus row and
// coop/player/player_damage's Rufus delivery).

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

// VOTVCOOP_ENTITY_PROBE=rufusgrab: Rufus grab the player beside them. HOST, once slot 1's world is ready and t >= 60 s:
// slot 1 sent 25 m from the host; 6 s on, three Rufus on a 1.5 m ring around slot 1. Every peer counts the Rufus's damage verb on its own player (Add Player Damage with a rufus_C caller):
// delivered (applied by player_hit) or its own copy's; the host also counts the Rufus grabbing (`grabb`). Each 3 s to
// 40 s after the break (`[RGRAB]`); 32 s after it the host's Rufus end. Fixed: the host's own player takes none, slot 1's arrives delivered, its copies make
// none. Red (rufus_hunt_off): the grab beside slot 1 holds and hurts the host, and slot 1's copies hurt slot 1.
bool RufusGrabMode() {
    return ArmIs("rufusgrab");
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
    if (host && s_did == 4 && t >= s_at + 40000u) ArmDone();
}

}  // namespace coop::dev::entity_probe::detail
