// coop/dev/frame_window.cpp -- see coop/dev/frame_window.h. The landing is the shape of cheats/self_teleport's LandNear.

#include "frame_window.h"

#include "coop/dev/frame_gaps.h"
#include "coop/session/teleport_client.h"

#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/trace.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_cvar.h"
#include "ue_wrap/engine/engine_nav.h"
#include "ue_wrap/engine/engine_pawn.h"

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <vector>

namespace coop::dev::frame_window {
namespace {

namespace R = ue_wrap::reflection;
namespace E = ue_wrap::engine;
namespace FG = coop::dev::frame_gaps;
using ue_wrap::FVector;

constexpr FVector kNavExtent{150.f, 150.f, 250.f};
constexpr float kRingCm = 200.f;      // the floor is read at the stand and at this distance around it
constexpr float kNavSlackCm = 300.f;  // how far the NavMesh point may sit from the wanted one
constexpr float kMinNormalZ = 0.9f;   // a floor flatter than this is not a stand

// Whether the floor at `floor` and at four points kRingCm around it is the Landscape: a trace down from just above each hits
// an actor of that class, and the stand's own hit is flat.
bool FloorIsLandscape(void* ctx, const FVector& floor) {
    const FVector pts[5] = {floor, {floor.X + kRingCm, floor.Y, floor.Z}, {floor.X - kRingCm, floor.Y, floor.Z},
                            {floor.X, floor.Y + kRingCm, floor.Z}, {floor.X, floor.Y - kRingCm, floor.Z}};
    for (int i = 0; i < 5; ++i) {
        ue_wrap::trace::Hit hit;
        if (!ue_wrap::trace::LineHitStatDyn(ctx, {pts[i].X, pts[i].Y, floor.Z + 100.f}, {pts[i].X, pts[i].Y, floor.Z - 250.f},
                                            &hit) ||
            !hit.blocked || !hit.actor || R::ClassNameOf(hit.actor) != L"Landscape")
            return false;
        if (i == 0 && hit.normal.Z < kMinNormalZ) return false;
    }
    return true;
}

}  // namespace

bool Collect(uint64_t s0, uint64_t s1, Stats& out, size_t& frames) {
    std::vector<float> g;
    const bool got = FG::Read(s0, s1, g);
    frames = g.size();
    if (!got || g.size() < kMinFrames) return false;
    double sum = 0;
    size_t band = 0;
    for (const float v : g) {
        sum += static_cast<double>(v);
        if (v >= 15.f && v <= 18.5f) ++band;
    }
    out.n = g.size();
    out.mean = sum / static_cast<double>(out.n);
    out.inBand = static_cast<double>(band) / static_cast<double>(out.n);
    const auto at = [&g](double q) {
        const size_t k = static_cast<size_t>(q * static_cast<double>(g.size() - 1) + 0.5);
        std::nth_element(g.begin(), g.begin() + static_cast<std::ptrdiff_t>(k), g.end());
        return static_cast<double>(g[k]);
    };
    out.median = at(0.5);
    out.p95 = at(0.95);
    return true;
}

bool Capped(const Stats& s) { return s.mean >= 16.0 && s.inBand >= 0.8; }

bool Uncap::Lift() {
    read = E::ReadConsoleVariableFloat(L"t.MaxFPS", fps) && E::ReadConsoleVariableFloat(L"r.VSync", vsync);
    lifted = true;  // before the calls: the give-back undoes whatever was tried
    if (!E::ExecuteConsoleCommand(L"r.VSync 0") || !E::ExecuteConsoleCommand(L"t.MaxFPS 0")) return false;
    FG::Start();
    return true;
}

bool Uncap::GiveBack() {
    if (!lifted) return true;
    FG::Stop();
    lifted = false;
    if (!read) return false;
    wchar_t cmd[64];
    std::swprintf(cmd, 64, L"t.MaxFPS %g", static_cast<double>(fps));
    const bool fpsBack = E::ExecuteConsoleCommand(cmd);
    std::swprintf(cmd, 64, L"r.VSync %d", static_cast<int>(std::lround(vsync)));
    return E::ExecuteConsoleCommand(cmd) && fpsBack;
}

bool LandOnLandscape(void* local, FVector* at, const char* who) {
    FVector from{};
    const float half = E::GetActorCharacterHalfHeight(local);
    if (!E::TryGetActorLocation(local, from) || !(half > 0.f)) return false;
    constexpr float kDistances[] = {1800.f, 1500.f, 2000.f};
    constexpr int kDirections = 16;
    constexpr float kTwoPi = 6.28318531f;
    for (const float dist : kDistances) {
        for (int i = 0; i < kDirections; ++i) {
            const float a = kTwoPi * static_cast<float>(i) / kDirections;
            const FVector want{from.X + std::cos(a) * dist, from.Y + std::sin(a) * dist, from.Z - half};
            FVector floor{};
            if (!E::ProjectToNav(local, want, kNavExtent, &floor)) continue;
            if (std::hypot(floor.X - want.X, floor.Y - want.Y) > kNavSlackCm || !FloorIsLandscape(local, floor)) continue;
            ue_wrap::FRotator view{};
            if (void* const ctrl = E::GetController(local)) view = E::GetControlRotation(ctrl);
            coop::teleport_client::ApplyArgs args{};
            args.locX = floor.X;
            args.locY = floor.Y;
            args.locZ = floor.Z + half;
            args.rotPitch = view.Pitch;
            args.rotYaw = view.Yaw;
            args.rotRoll = view.Roll;
            if (!coop::teleport_client::ApplyLocally(args)) {
                UE_LOGW("%s: [stand] the game's teleport to (%.0f, %.0f, %.0f) reported failure", who, args.locX, args.locY,
                        args.locZ);
                return false;
            }
            *at = FVector{args.locX, args.locY, args.locZ};
            return true;
        }
    }
    return false;
}

}  // namespace coop::dev::frame_window
