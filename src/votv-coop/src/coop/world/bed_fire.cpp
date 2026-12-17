// coop/world/bed_fire.cpp -- see coop/world/bed_fire.h.

#include "coop/world/bed_fire.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/creatures/npc_sync.h"
#include "coop/element/intent_authority.h"
#include "coop/net/intent_bucket.h"
#include "coop/net/net_clock.h"
#include "coop/net/protocol.h"
#include "coop/net/refusal_tally.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"
#include "coop/world/world_actor_sync.h"

#include "ue_wrap/actors/ground_fire.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/engine/engine.h"

#include <chrono>
#include <cmath>

namespace coop::bed_fire {
namespace {

constexpr float kReachCm = 600.f;         // the asker's body to the fire: the bed it slept in, and some slack
constexpr coop::net::IntentBudget kBudget{1.0f, 0.2f};   // one ask a slot in 5 s
constexpr float kMaxFuel = 100.f;         // cig_C writes 15
constexpr float kMaxExtentCm = 2000.f;    // cig_C writes the bed's bounds and a metre

DevCounts g_dev;
coop::net::IntentBucket g_bucket[coop::players::kMaxPeers];
coop::net::RefusalTally g_refusals{"bed_fire"};   // no tick of its own: flushed at each ask

long long NowMs() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

bool Finite(float v) { return std::isfinite(v); }

}  // namespace

bool AskFromClient(void* fire) {
    static const bool off = coop::config::ResolveFlag(coop::config_registry::rows::bed_fire_off);
    if (off) return false;
    auto* s = coop::npc_sync::GetSession();
    if (!s || !s->connected() || s->role() != coop::net::Role::Client) return false;
    ue_wrap::FVector at{}, ext{};
    float fuel = 0.f;
    if (!ue_wrap::ground_fire::Read(fire, at, fuel, ext)) return false;
    coop::net::FireAskPayload p{at.X, at.Y, at.Z, fuel, ext.X, ext.Y, ext.Z, 0};
    if (!s->SendReliable(coop::net::ReliableKind::FireAsk, &p, sizeof(p))) return false;
    ++g_dev.asked;
    UE_LOGI("bed_fire: this client's cigarette fire at %.0f %.0f %.0f (fuel %.1f) asked of the host", at.X, at.Y, at.Z, fuel);
    return true;
}

void OnAsk(const coop::net::FireAskPayload& p, uint8_t senderSlot) {
    const auto tnow = coop::net::RefusalTally::Clock::now();
    g_refusals.Flush(tnow);
    auto refuse = [&](const char* why) {
        ++g_dev.refused;
        g_refusals.Note(senderSlot, why, tnow);
    };
    if (senderSlot < 1 || senderSlot >= coop::players::kMaxPeers) return refuse("not a client slot");
    if (!Finite(p.x) || !Finite(p.y) || !Finite(p.z) || !Finite(p.fuel) || !(p.fuel > 0.f) || p.fuel > kMaxFuel ||
        !Finite(p.ex) || !Finite(p.ey) || !Finite(p.ez) || !(p.ex > 0.f) || !(p.ey > 0.f) || !(p.ez > 0.f) ||
        p.ex > kMaxExtentCm || p.ey > kMaxExtentCm || p.ez > kMaxExtentCm)
        return refuse("a value out of range");
    auto* const s = coop::npc_sync::GetSession();
    if (!s) return refuse("no session");
    const ue_wrap::FVector at{p.x, p.y, p.z};
    const auto reach = coop::element::IntentTarget::ForClientIntent(*s, senderSlot, kReachCm).AuthorizeSegment(at, at);
    if (reach.outcome == coop::element::IntentOutcome::NoBody) return refuse("the asker has no body here");
    if (!reach) return refuse("the asker's body is too far from the fire");
    if (!g_bucket[senderSlot].Take(kBudget, coop::net::NowMs())) return refuse("asked again too soon");
    void* const fire = ue_wrap::ground_fire::Spawn(ue_wrap::FVector{p.x, p.y, p.z}, p.fuel, ue_wrap::FVector{p.ex, p.ey, p.ez});
    if (!fire) return refuse("the fire did not spawn");
    const unsigned eid = coop::world_actor_sync::HostEnrollExSpawn(fire);
    ++g_dev.started;
    UE_LOGI("bed_fire: slot %u's cigarette fire started at %.0f %.0f %.0f (fuel %.1f, element %u)", senderSlot, p.x, p.y,
            p.z, p.fuel, eid);
}

DevCounts DevRead() { return g_dev; }

}  // namespace coop::bed_fire
