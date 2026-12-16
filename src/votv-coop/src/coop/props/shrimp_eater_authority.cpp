// coop/props/shrimp_eater_authority.cpp -- see coop/props/shrimp_eater_authority.h.
//
// shrimpEaterMaster_C.eat (0.9.0n): the shrimp is lib.closestActor(gamemode.shrimps, lastloc); a prop_food_C at or
// above 60 C, at or below 0 C, or under water is skipped, and so is one with player 0 within 10000 of lastloc, one
// wasRecentlyRendered(5), or a day too early. The host's check here reads the same spot for every client's player, from
// the same nearest shrimp, at the eat itself: a client's player near the spot or with the shrimp in view now keeps it.
// The game's five seconds of having seen it are not kept for a client (that would be a view read on a timer), so a
// shrimp a client looked away from a moment before the eat can go.

#include "coop/props/shrimp_eater_authority.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/net/session.h"
#include "coop/player/puppet_drive.h"
#include "coop/player/remote_player.h"
#include "coop/player/slot_count.h"
#include "coop/world/spawn_authority.h"

#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/core/types.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/facts/function_row.h"
#include "ue_wrap/world/world_singleton.h"

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace coop::shrimp_eater_authority {
namespace {

namespace N  = coop::net;
namespace R  = ue_wrap::reflection;
namespace sg = ue_wrap::script_gate;

UE_FACT_FN(kRowEat, "shrimp_eater_authority", L"shrimpEaterMaster_C", L"eat", Declared);
constexpr int kTag = 0x53484500;   // 'SHE'

constexpr float kNearCm = 10000.f;      // the game's own 100 m round the last spot
constexpr float kViewCm = 30000.f;      // how far a client's player is taken to see a shrimp pack
constexpr float kViewCos = 0.5f;        // within 60 degrees of its aim

std::atomic<N::Session*> g_session{nullptr};
bool g_registered = false;

bool IsHost() {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    return s && s->running() && s->role() == N::Role::Host;
}

float Dist(const ue_wrap::FVector& a, const ue_wrap::FVector& b) {
    return std::sqrt((a.X - b.X) * (a.X - b.X) + (a.Y - b.Y) * (a.Y - b.Y) + (a.Z - b.Z) * (a.Z - b.Z));
}

// The gamemode's `shrimps`, the shrimp packs the eater picks from.
struct Arr { void** data; int32_t num; int32_t max; };
const Arr* Shrimps() {
    void* const gm = ue_wrap::world_singleton::Gamemode();
    const int32_t off = gm ? R::FindPropertyOffset(R::ClassOf(gm), L"shrimps") : -1;
    return off < 0 ? nullptr : reinterpret_cast<const Arr*>(static_cast<const uint8_t*>(gm) + off);
}

bool ReadVec(void* obj, const wchar_t* field, ue_wrap::FVector& out) {
    const int32_t off = obj ? R::FindPropertyOffset(R::ClassOf(obj), field) : -1;
    if (off < 0) return false;
    std::memcpy(&out, static_cast<const uint8_t*>(obj) + off, sizeof(out));
    return true;
}

// HOST: a client's player has the shrimp at `at` in view now.
bool InClientView(const ue_wrap::FVector& at) {
    for (int slot = 1; slot < coop::players::kMaxPeers; ++slot) {
        coop::RemotePlayer& rp = coop::puppet_drive::Puppet(slot);
        ue_wrap::FVector eye{};
        if (!rp.valid() || !rp.TryGetEyePosition(eye)) continue;
        const ue_wrap::FVector aim = rp.GetLatestAimDirection();
        const float d = Dist(at, eye);
        if (d > kViewCm || d < 1.f) continue;
        if ((aim.X * (at.X - eye.X) + aim.Y * (at.Y - eye.Y) + aim.Z * (at.Z - eye.Z)) / d > kViewCos) return true;
    }
    return false;
}

// HOST: the shrimp this eat would take, and why a client's player keeps it, or null.
const char* KeptByClient(void* master, void*& shrimp) {
    shrimp = nullptr;
    const Arr* a = Shrimps();
    ue_wrap::FVector last{};
    if (!a || !a->data || !ReadVec(master, L"lastloc", last)) return nullptr;
    float best = 1e30f;
    ue_wrap::FVector shrimpAt{};
    for (int32_t i = 0; i < a->num; ++i) {
        ue_wrap::FVector at{};
        void* const o = a->data[i];
        if (!o || !R::IsLive(o) || !ue_wrap::engine::TryGetActorLocation(o, at)) continue;
        const float d = Dist(at, last);
        if (d < best) { best = d; shrimp = o; shrimpAt = at; }
    }
    if (!shrimp) return nullptr;
    for (int slot = 1; slot < coop::players::kMaxPeers; ++slot) {
        coop::RemotePlayer& rp = coop::puppet_drive::Puppet(slot);
        ue_wrap::FVector eye{};
        if (rp.valid() && rp.TryGetEyePosition(eye) && Dist(eye, last) < kNearCm) return "a client's player is near";
    }
    if (InClientView(shrimpAt)) return "a client's player sees it";
    return nullptr;
}

sg::Verdict OnEatPre(const sg::Call& call) {
    if (call.tag != kTag) return sg::Verdict::Run;
    // [dev] week2_red=shrimp_open, the week two drill's red arm: every peer's eater runs as the game's own.
    static const bool s_open = coop::config::ResolveEnum(coop::config_registry::rows::week2_red) == "shrimp_open";
    if (s_open) return sg::Verdict::Run;
    if (coop::spawn_authority::IsActiveClientSession()) return sg::Verdict::Cancel;   // the host's Arirals eat
    if (!IsHost()) return sg::Verdict::Run;
    void* shrimp = nullptr;
    const char* why = KeptByClient(call.object, shrimp);
    if (!why) return sg::Verdict::Run;
    static void* s_lastShrimp = nullptr;
    static const char* s_lastWhy = nullptr;
    if (shrimp != s_lastShrimp || why != s_lastWhy)   // said once a shrimp and reason, not at every 15 s eat
        UE_LOGI("shrimp_eater: the Arirals leave shrimp %p -- %s", shrimp, why);
    s_lastShrimp = shrimp;
    s_lastWhy = why;
    return sg::Verdict::Cancel;
}

}  // namespace

void Install(N::Session* session) {
    g_session.store(session, std::memory_order_release);
    if (g_registered) return;
    if ((g_registered = sg::WatchName(kRowEat, kTag, &OnEatPre, nullptr)))
        UE_LOGI("shrimp_eater: the Arirals' eat is watched");
    else
        UE_LOGE("shrimp_eater: the gate took no watch on the Arirals' eat -- each peer's Arirals eat their own");
}

void OnDisconnect() {}   // nothing is kept between eats

}  // namespace coop::shrimp_eater_authority
