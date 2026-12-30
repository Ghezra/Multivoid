// coop/dev/entity_probe_ticklooks.cpp -- part of entity_probe (see coop/dev/entity_probe.h): the ticklooks arm. TEST-ONLY.

#include "entity_probe_detail.h"   // co-located private header
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/trace.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_component.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>

namespace coop::dev::entity_probe::detail {

namespace E = ue_wrap::engine;
namespace R = ue_wrap::reflection;

// The ticklooks arm: what an egg's and a green-fire puddle's own tick shows, on every peer. HOST, once slot 1 is ready: an
// egg 60 m off, told to stay (`debug`), and a puddle on the steepest ground found about it. Each peer reads the egg's mesh
// over its bob, the puddle's decal against the ground under it, and `loc`, which the tick writes as it starts its sound.
// Red, on a guest: ambient_creature_red=no_looks, which must FAIL.
bool TickLooksMode() { return ArmIs("ticklooks"); }

namespace {

constexpr float kDeg = 57.29578f;

void* OneLive(const wchar_t* cls) {
    for (void* o : R::FindObjectsByClass(cls))
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) return o;
    return nullptr;
}

bool VectorOf(void* o, const wchar_t* name, ue_wrap::FVector& out) {
    const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), name) : -1;
    if (off < 0) return false;
    std::memcpy(&out, static_cast<const uint8_t*>(o) + off, sizeof(out));
    return true;
}

bool Ground(void* me, const ue_wrap::FVector& at, ue_wrap::trace::Hit& hit) {
    constexpr uint8_t kStatic = 0;
    return ue_wrap::trace::LineHitForObjects(me, {at.X, at.Y, at.Z + 300.f}, {at.X, at.Y, at.Z - 1500.f}, &kStatic, 1, nullptr, 0,
                                             &hit) && hit.blocked;
}

float Slope(const ue_wrap::FVector& normal) { return std::acos(std::clamp(normal.Z, -1.f, 1.f)) * kDeg; }

// The steepest ground a walker still stands on, 50 to 70 m from `at`.
ue_wrap::FVector Steep(void* me, const ue_wrap::FVector& at) {
    ue_wrap::FVector best{at.X + 6000.f, at.Y, at.Z + 100.f};
    float slope = -1.f;
    for (int i = 0; i < 72; ++i) {
        const float a = static_cast<float>(i) * 5.f / kDeg, r = 5000.f + 1000.f * static_cast<float>(i % 3);
        ue_wrap::trace::Hit hit{};
        if (!Ground(me, {at.X + r * std::cos(a), at.Y + r * std::sin(a), at.Z + 600.f}, hit)) continue;
        const float s = Slope(hit.normal);
        if (s > 32.f || s <= slope) continue;
        slope = s;
        best = {hit.point.X, hit.point.Y, hit.point.Z + 60.f};
    }
    UE_LOGI("[TLOOK] host: the steepest ground found is %.0f degrees", slope);
    return best;
}

}  // namespace

void TickLooksStep(coop::net::Session& session, bool host, uint64_t t) {
    static uint64_t s_bornAt = 0, s_seenAt = 0, s_next = 0;
    static bool s_said = false;
    static float s_low = 1e9f, s_high = -1e9f, s_walked = 0.f, s_slopes = 0.f, s_offs = 0.f;
    static int s_eggs = 0, s_puddles = 0, s_steep = 0, s_sounds = 0;
    static ue_wrap::FVector s_loc{}, s_at{}, s_normal{};
    static uint64_t s_steadyAt = 0;   // the ground under the puddle has kept its slope since; the tick turns the decal slowly
    auto& reg = coop::players::Registry::Get();
    void* const me = reg.Local();
    if (!me || t < 5000u) return;
    if (host && !s_bornAt && session.IsSlotWorldReady(1)) {
        s_bornAt = t;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        void* const egg = SpawnStamped(L"eg_C", {at.X + 6000.f, at.Y, at.Z + 300.f});
        static R::BoolOffset debug{L"debug"};
        int32_t off = -1;
        uint8_t mask = 0;
        const bool stays = egg && debug.Of(egg, off, mask);
        if (stays) static_cast<uint8_t*>(egg)[off] |= mask;
        void* const puddle = SpawnStamped(L"puddle_C", Steep(me, at));
        UE_LOGI("[TLOOK] host: an egg (%d, stays %d) and a puddle (%d)", egg ? 1 : 0, stays ? 1 : 0, puddle ? 1 : 0);
    }
    if (host && s_bornAt && t > s_bornAt + 40000u) return ArmDone();
    if (s_said) return;
    static void* s_egg = nullptr;
    static void* s_puddle = nullptr;
    if (t >= s_next) {
        s_next = t + 500u;
        if (!s_egg || !R::IsLive(s_egg)) s_egg = OneLive(L"eg_C");
        if (!s_puddle) s_puddle = OneLive(L"puddle_C");   // the first alone: a caught guest has a second one of its own
    }
    if (!s_seenAt && s_egg && s_puddle) s_seenAt = t;
    if (!s_seenAt || t < s_seenAt + 1500u) return;
    ue_wrap::FVector v{};
    if (s_egg && R::IsLive(s_egg)) {
        void** const mesh = ProbeRef(s_egg, L"StaticMesh");
        if (mesh && *mesh && VectorOf(*mesh, L"RelativeLocation", v)) {
            ++s_eggs;
            s_low = (std::min)(s_low, v.Z);
            s_high = (std::max)(s_high, v.Z);
        }
    }
    if (s_puddle && R::IsLive(s_puddle)) {
        ue_wrap::FVector at{};
        ue_wrap::FRotator turn{};
        ue_wrap::trace::Hit hit{};
        void** const decal = ProbeRef(s_puddle, L"Decal");
        if (E::TryGetActorLocation(s_puddle, at) && VectorOf(s_puddle, L"loc", v)) {
            if (s_puddles++) {
                s_walked += std::hypot(at.X - s_at.X, at.Y - s_at.Y);
                if (v.X != s_loc.X || v.Y != s_loc.Y) ++s_sounds;
            }
            s_at = at;
            s_loc = v;
            if (decal && *decal && E::TryGetComponentWorldRotation(*decal, turn) && Ground(me, at, hit)) {
                const float same = hit.normal.X * s_normal.X + hit.normal.Y * s_normal.Y + hit.normal.Z * s_normal.Z;
                if (same < std::cos(3.f / kDeg)) {
                    s_normal = hit.normal;
                    s_steadyAt = t;
                }
                const float p = turn.Pitch / kDeg, y = turn.Yaw / kDeg;
                const float dot = std::cos(p) * std::cos(y) * hit.normal.X + std::cos(p) * std::sin(y) * hit.normal.Y + std::sin(p) * hit.normal.Z;
                if (Slope(hit.normal) >= 5.f && t >= s_steadyAt + 600u) {
                    ++s_steep;
                    s_slopes += Slope(hit.normal);
                    s_offs += std::acos((std::min)(std::fabs(dot), 1.f)) * kDeg;   // a decal is the same seen from either end
                }
            }
        }
    }
    if (t < s_seenAt + 16500u) return;
    s_said = true;
    const std::string who = host ? "host" : "slot " + std::to_string(reg.LocalPeerId());
    const float slope = s_steep ? s_slopes / static_cast<float>(s_steep) : 0.f, off = s_steep ? s_offs / static_cast<float>(s_steep) : 0.f;
    const bool bobs = s_high - s_low >= 40.f, sounds = static_cast<float>(s_sounds) >= s_walked / 200.f, tilts = off < slope * 0.6f;
    const bool read = s_eggs > 100 && s_puddles > 100 && s_steep > 30 && s_walked > 500.f;
    UE_LOGI("rig: VERDICT ticklooks %s -- %s: the egg's mesh moves %.0f cm over its bob (%d looks); the puddle walked %.0f cm and sounded "
            "%d times (%d looks); on steady ground of %.1f degrees its decal is %.1f off it (%d looks)",
            !read ? "INVALID" : bobs && sounds && tilts ? "PASS" : "FAIL", who.c_str(), s_eggs ? s_high - s_low : 0.f, s_eggs, s_walked,
            s_sounds, s_puddles, slope, off, s_steep);
}

}  // namespace coop::dev::entity_probe::detail
