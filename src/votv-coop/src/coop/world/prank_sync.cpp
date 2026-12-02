// coop/world/prank_sync.cpp -- see coop/world/prank_sync.h.
//
// 0.9.0n alienJump_C: begin play sets a 0.1 s looping `throw` timer and owns the camera of player 0; its box's overlap
// (and begin play when `debug`) shows the actor, sets `canJump` and activates its `audio`. `throw`, once it may jump and
// its trace to that camera is clear, spawns the props at it, hides, and 3 s later ends.

#include "coop/world/prank_sync.h"

#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/engine/engine.h"

#include <windows.h>

#include <cmath>
#include <cstring>
#include <unordered_set>
#include <vector>

namespace coop::prank_sync {
namespace {

namespace E = ue_wrap::engine;
namespace N = coop::net;
namespace R = ue_wrap::reflection;

constexpr const wchar_t* kAlien = L"alienJump_C";
constexpr uint64_t kPollMs = 250;
constexpr float kFindCm = 300.f;

N::Session* g_session = nullptr;
std::unordered_set<void*> g_shown;   // HOST: the aliens whose show was sent
bool g_ready[N::kMaxPeers] = {};
uint64_t g_next = 0;

bool IsHost() { return g_session && g_session->running() && g_session->role() == N::Role::Host; }
bool IsClient() { return g_session && g_session->connected() && g_session->role() == N::Role::Client; }

bool Hidden(void* a) {
    int32_t off = -1;
    uint8_t mask = 0;
    return R::FindBoolProperty(R::ClassOf(a), L"bHidden", off, mask) && off >= 0 &&
           (static_cast<const uint8_t*>(a)[off] & mask) != 0;
}

std::vector<void*>& Aliens(std::vector<void*>& out) {
    out.clear();
    void* const base = ue_wrap::object_index::IsSeeded() ? ue_wrap::object_index::ClassByName(kAlien) : nullptr;
    if (base)
        ue_wrap::object_index::ForEachInstanceOfKind(
            base, [](void* ctx, void* o, int32_t) { static_cast<std::vector<void*>*>(ctx)->push_back(o); }, &out);
    return out;
}

void HostPoll() {
    // A joiner at its world-ready: every shown alien's show again (a copy that already shows is unchanged by it).
    for (int slot = 1; slot < static_cast<int>(N::kMaxPeers); ++slot) {
        const bool ready = g_session->connected() && g_session->IsSlotWorldReady(slot);
        if (ready && !g_ready[slot]) g_shown.clear();
        g_ready[slot] = ready;
    }
    const uint64_t now = ::GetTickCount64();
    if (now < g_next) return;
    g_next = now + kPollMs;
    static std::vector<void*> s_aliens;
    std::unordered_set<void*> live;
    for (void* a : Aliens(s_aliens)) {
        if (!a || !R::IsLive(a) || R::NameStartsWith(R::NameOf(a), L"Default__")) continue;
        live.insert(a);
        if (Hidden(a) || g_shown.count(a)) continue;
        ue_wrap::FVector at{};
        if (!E::TryGetActorLocation(a, at) || !g_session->connected()) continue;
        N::EventCuePayload p{};
        p.cueId = kCueAlienShow;
        p.x = at.X;
        p.y = at.Y;
        p.z = at.Z;
        if (g_session->SendReliable(N::ReliableKind::EventCue, &p, sizeof(p))) {
            g_shown.insert(a);
            UE_LOGI("prank_sync: HOST the jumping alien shows at (%.0f, %.0f, %.0f) -- sent to every client", at.X, at.Y, at.Z);
        }
    }
    for (auto it = g_shown.begin(); it != g_shown.end();) it = live.count(*it) ? std::next(it) : g_shown.erase(it);
}

}  // namespace

void Install(N::Session* session) { g_session = session; }

void Tick() {
    if (IsHost()) HostPoll();
}

bool OnCue(const N::EventCuePayload& p) {
    if (p.cueId != kCueAlienShow) return false;
    if (!IsClient() || !std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return true;
    static std::vector<void*> s_aliens;
    void* best = nullptr;
    float bestD = kFindCm * kFindCm;
    for (void* a : Aliens(s_aliens)) {
        ue_wrap::FVector at{};
        if (!a || !R::IsLive(a) || !E::TryGetActorLocation(a, at)) continue;
        const float dx = at.X - p.x, dy = at.Y - p.y, dz = at.Z - p.z, d = dx * dx + dy * dy + dz * dz;
        if (d < bestD) {
            bestD = d;
            best = a;
        }
    }
    if (!best) {
        UE_LOGW("prank_sync: CLIENT the host's jumping alien at (%.0f, %.0f, %.0f) has no copy here", p.x, p.y, p.z);
        return true;
    }
    E::SetActorHiddenInGame(best, false);
    const int32_t off = R::FindPropertyOffset(R::ClassOf(best), L"audio");
    void* audio = nullptr;
    if (off >= 0) std::memcpy(&audio, static_cast<const uint8_t*>(best) + off, sizeof(audio));
    bool hum = false;
    if (audio && R::IsLive(audio)) {
        void* const f = R::FindDispatchFunctionCached(R::ClassOf(audio), L"Activate");
        ue_wrap::ParamFrame pf(f);
        if (f && pf.valid()) {
            pf.Set<bool>(L"bReset", false);
            hum = ue_wrap::Call(audio, pf);
        }
    }
    UE_LOGI("prank_sync: CLIENT the jumping alien shows here, as the host's (hum=%d)", hum ? 1 : 0);
    return true;
}

void OnDisconnect() {
    g_shown.clear();
    for (bool& r : g_ready) r = false;
    g_session = nullptr;
}

}  // namespace coop::prank_sync
