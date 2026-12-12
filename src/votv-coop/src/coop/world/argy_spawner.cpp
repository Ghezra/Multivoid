// coop/world/argy_spawner.cpp -- see coop/world/argy_spawner.h.

#include "coop/world/argy_spawner.h"

#include "coop/creatures/served_player.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/puppet_drive.h"
#include "coop/player/remote_player.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/engine/engine.h"

#include <chrono>
#include <cstdint>
#include <limits>

namespace coop::argy_spawner {
namespace {

namespace N = coop::net;
namespace R = ue_wrap::reflection;
namespace E = ue_wrap::engine;
using Clock = std::chrono::steady_clock;

N::Session* g_session = nullptr;
Clock::time_point g_nextPoll{};

float Dist2(void* a, const ue_wrap::FVector& p) {
    ue_wrap::FVector q{};
    if (!a || !E::TryGetActorLocation(a, q)) return std::numeric_limits<float>::max();
    return (p.X - q.X) * (p.X - q.X) + (p.Y - q.Y) * (p.Y - q.Y) + (p.Z - q.Z) * (p.Z - q.Z);
}

}  // namespace

void Install(N::Session* session) { g_session = session; }

void Tick() {
    if (!g_session || !g_session->connected() || g_session->role() != N::Role::Host) return;
    const Clock::time_point now = Clock::now();
    if (now < g_nextPoll) return;
    g_nextPoll = now + std::chrono::seconds(1);
    for (void* sp : R::FindObjectsByClass(L"NewBlueprint11_C")) {
        if (!sp || !R::IsLive(sp) || R::NameStartsWith(R::NameOf(sp), L"Default__")) continue;
        ue_wrap::FVector at{};
        if (!E::TryGetActorLocation(sp, at)) continue;
        uint8_t best = 0;
        float bestD = Dist2(coop::players::Registry::Get().Local(), at);
        for (int slot = 1; slot < static_cast<int>(N::kMaxPeers); ++slot) {
            if (!g_session->IsSlotWorldReady(slot)) continue;
            const float d = Dist2(coop::puppet_drive::Puppet(static_cast<uint8_t>(slot)).GetActor(), at);
            if (d < bestD) { bestD = d; best = static_cast<uint8_t>(slot); }
        }
        if (coop::served_player::ServedSlot(sp) == best) continue;
        if (best == 0) coop::served_player::Unserve(sp);
        else if (!coop::served_player::Serve(sp, best, coop::served_player::kPlayerCharacter)) continue;
        UE_LOGI("[ARGY] host: the argy spawner now reads slot %u as its player (nearest)", static_cast<unsigned>(best));
    }
}

void OnDisconnect() { g_nextPoll = {}; }

}  // namespace coop::argy_spawner
