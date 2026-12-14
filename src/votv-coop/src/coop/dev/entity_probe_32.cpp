// coop/dev/entity_probe_32.cpp -- the entity probe's krampusfire arm (coop/creatures/npc_world_enum's Krampus row) and its
// wispzap arm (coop/creatures/wisp_zap_sync).

#include "entity_probe_detail.h"   // co-located private header
#include "coop/config/config.h"
#include "coop/creatures/wisp_zap_sync.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/puppet_drive.h"
#include "coop/session/teleport_client.h"
#include "ue_wrap/actors/wisp_zap.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/engine/engine.h"

#include <cstdint>

namespace coop::dev::entity_probe::detail {

namespace E = ue_wrap::engine;
namespace R = ue_wrap::reflection;

// VOTVCOOP_ENTITY_PROBE=krampusfire: a Krampus's fireballs reach the clients. HOST, once slot 1's world is ready and
// t >= 60 s: slot 1 sent 25 m from the host; 6 s on, a Krampus 12 m from slot 1; 4 s on and each 6 s after, three times,
// its `fireball` event (the throw its chase makes at range). Every peer, each second (`[KFIRE]`): the fireballs it holds
// and the most it has seen at once. 34 s after the Krampus it ends. Fixed: each client holds the host's fireballs. Red
// (krampus_fireball_off): a client holds none.
bool KrampusFireMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "krampusfire";
    return v;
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
        UE_LOGI("[ENTITY] done");
    }
    if (t < 66000u || t < s_next) return;
    s_next = t + 1000u;
    const int n = Live(L"fireball_C");
    if (n > s_peak) s_peak = n;
    UE_LOGI("[KFIRE] slot %u t=%llu: fireballs %d (most at once %d), Krampus %d",
            static_cast<unsigned>(coop::players::Registry::Get().LocalPeerId()), static_cast<unsigned long long>(t / 1000u), n,
            s_peak, Live(L"npc_krampus_C"));
}

// VOTVCOOP_ENTITY_PROBE=wispzap: the Thunder Wisp's zap is seen by every player. HOST, once slot 1's world is ready and
// t >= 60 s: slot 1 sent 25 m from the host; 6 s on and each 4 s after, four times, a zap 15 m above slot 1 struck at
// its feet (a zap the host spawns runs the BeginPlay a Wisp's attackBeam starts). Every peer, each second (`[WZAP]`): the
// zaps it sent or showed and the most zap actors it held at once. 26 s after the first it ends. Fixed: each client shows
// four. Red (wisp_zap_off): a client shows none.
bool WispZapMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "wispzap";
    return v;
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
        UE_LOGI("[ENTITY] done");
    }
    if (t < 60000u || t < s_next) return;
    s_next = t + 1000u;
    const int n = Live(ue_wrap::wisp_zap::kZapClass);
    if (n > s_peak) s_peak = n;
    UE_LOGI("[WZAP] slot %u t=%llu: zaps counted %u, zap actors %d (most at once %d)",
            static_cast<unsigned>(coop::players::Registry::Get().LocalPeerId()), static_cast<unsigned long long>(t / 1000u),
            coop::wisp_zap_sync::DevZapCount(), n, s_peak);
}

}  // namespace coop::dev::entity_probe::detail
