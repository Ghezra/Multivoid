// coop/dev/skin_load_drill_steps.cpp -- the skin load drill's arms (coop/dev/skin_load_drill.h), a step a tick. Both wait for a
// host's world, read Dr. Kel's skeleton off a component with no anim class and have the skins made. cost then lands on the
// landscape, uncaps, measures the windows, lets the skins go and reads the memory, and mounts one again. look stands a
// scientist and a custom skin side by side at three distances and takes a window shot of each. A step ends on an event or on a
// count of presented frames; a time bound says INVALID only.

#include "skin_load_drill_detail.h"

#include "frame_window.h"

#include "coop/dev/director/director.h"
#include "coop/dev/frame_gaps.h"
#include "coop/dev/set_clock.h"
#include "coop/net/session.h"
#include "coop/player/client_model.h"
#include "coop/player/local_body.h"
#include "coop/player/players_registry.h"
#include "coop/player/skin_effects.h"
#include "coop/session/host_world_settle.h"
#include "harness/screenshot.h"

#include "ue_wrap/actors/puppet.h"
#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/pak_mount.h"
#include "ue_wrap/core/asset_load.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/trace.h"
#include "ue_wrap/cooked/live_skeleton.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_component.h"
#include "ue_wrap/engine/engine_pawn.h"
#include "ue_wrap/engine/world_identity.h"

#include <windows.h>
#include <psapi.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

namespace coop::dev::skin_load_drill::detail {
namespace {

namespace E = ue_wrap::engine;
namespace R = ue_wrap::reflection;
namespace Pup = ue_wrap::puppet;
namespace FG = coop::dev::frame_gaps;
namespace FW = coop::dev::frame_window;
namespace fs = std::filesystem;
using ue_wrap::FVector;

constexpr uint64_t kWorldBoundMs = 300000, kStepBoundMs = 120000, kMakeBoundMs = 900000, kWindowMs = 10000;
constexpr uint64_t kGcFrames = 30, kWornFrames = 120, kShotFrames = 30;
constexpr int kSettleTicks = 5;                 // ticks for a spawned component to stand in its pose, and for a moved camera
constexpr int kRows = 3, kCols = 5;
constexpr float kRowFirstCm = 500.f, kRowStepCm = 200.f, kColStepCm = 150.f, kLandedCm = 100.f;
constexpr float kLookCm[3] = {200.f, 1000.f, 3000.f};
constexpr float kLookSideCm = 60.f;
constexpr float kNoon = 0.5f;                   // the look arm's time of day: a picture at 30 m needs daylight
constexpr float kFloorNormalZ = 0.7f;           // a hit steeper than this is no floor to stand on
constexpr const char* kScientists[4] = {"sci_v1sc", "walter_v1sc", "rvi_scientist_v1sc", "luther_v1sc"};

enum class Step {
    World, Skeleton, SkeletonRead, Make,
    // cost
    Land, View, Uncap, Warm, Spawn, Dress, Settle, Measure, Release, Collect2, AfterCollect, Unmounted, Collect3, Collect4,
    Remount, RemountSettle, Worn,
    // look
    LookView, LookPlace, LookSettle, LookNext,
    Done
};

enum class Dress { None, Kel, Scientists, OneCustom, AllCustom };
struct Window {
    const char* name;
    Dress dress;
};
constexpr Window kWindows[] = {{"E0 no bodies", Dress::None},          {"K Dr. Kel", Dress::Kel},
                               {"S the scientists", Dress::Scientists}, {"C1 one custom skin", Dress::OneCustom},
                               {"C15 fifteen skins", Dress::AllCustom}, {"K2 Dr. Kel again", Dress::Kel}};
constexpr int kWindowCount = static_cast<int>(std::size(kWindows));
constexpr int kKel = 1;   // the window every other one is compared with

Step g_step = Step::World;
uint64_t g_stepMs = 0, g_mark = 0, g_serial0 = 0;
int g_ticks = 0, g_window = 0, g_body = 0, g_look = 0;
bool g_clockOn = false, g_landTried = false, g_drawnUnchecked = false, g_secondMount = false;
float g_yaw = 0.f, g_half = 0.f;
FVector g_landAt{}, g_stand{};
std::vector<FVector> g_spots;            // where the bodies stand: the cost arm's 15, or the look arm's pair at each distance
std::vector<double> g_wears;             // the ms of each custom wear of the window being dressed
FW::Stats g_stats[kWindowCount];
FW::Uncap g_cap;
ue_wrap::CachedObjRef g_native, g_skeletonActor, g_skeletonComp;
ue_wrap::CachedObjRef g_bodies[kSkins];

void Next(Step s) {
    g_step = s;
    g_stepMs = NowMs();
    g_ticks = 0;
}

void Clock() {
    FG::Start();
    g_clockOn = true;
}

void Frames(uint64_t n) { g_mark = FG::Serial() + n; }
bool FramesPassed() { return FG::Serial() >= g_mark; }

void* Local() {
    void* const local = coop::players::Registry::Get().Local();
    return local && R::IsLive(local) ? local : nullptr;
}

void Nothing(void*, void*, int32_t) {}

size_t CountOf(const wchar_t* cls) {
    void* const c = ue_wrap::object_index::ClassByName(cls);
    return c ? ue_wrap::object_index::ForEachInstance(c, &Nothing, nullptr) : 0;
}

void MemLine(const char* when) {
    PROCESS_MEMORY_COUNTERS_EX pmc{};
    pmc.cb = sizeof(pmc);
    double mb = -1.0;
    if (::K32GetProcessMemoryInfo(::GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc), sizeof(pmc)))
        mb = pmc.PrivateUsage / 1048576.0;
    Fact("mem %s: private %.1f MB, SkeletalMesh objects %zu, Texture2D objects %zu, our meshes alive %d of %d, our textures alive "
         "%d of %d",
         when, mb, CountOf(L"SkeletalMesh"), CountOf(L"Texture2D"), SkinsMeshesAlive(), SkinsCount(), SkinsTexturesAlive(),
         SkinsCount());
}

// 1 when a body mesh of `body` was drawn in the last 0.2 s, 0 when neither was, -1 when the engine cannot be asked.
int Drawn(void* body) {
    int answer = -1;
    for (void* const comp : {Pup::GetMeshPlayerVisibleComponent(body), Pup::GetNativeBodyMeshComponent(body)}) {
        if (!comp) continue;
        void* const fn = R::FindDispatchFunctionCached(R::ClassOf(comp), L"WasRecentlyRendered");
        if (!fn) continue;
        ue_wrap::ParamFrame f(fn);
        if (!f.valid() || !f.Set<float>(L"Tolerance", 0.2f) || !ue_wrap::Call(comp, f)) continue;
        if (f.Get<bool>(L"ReturnValue")) return 1;
        answer = 0;
    }
    return answer;
}

FVector Forward(float yaw) {
    const float rad = yaw * 0.01745329252f;
    return {std::cos(rad), std::sin(rad), 0.f};
}

// The spot `dist` ahead and `side` to the right of the stand in the view `yaw`: where a body of half height g_half stands on the
// floor there. False with no floor, or with something between the camera and the body.
bool Spot(void* local, float yaw, float dist, float side, FVector& out) {
    const FVector f = Forward(yaw), r{-f.Y, f.X, 0.f};
    const float x = g_stand.X + f.X * dist + r.X * side, y = g_stand.Y + f.Y * dist + r.Y * side;
    ue_wrap::trace::Hit floor;
    if (!ue_wrap::trace::LineHitStatDyn(local, {x, y, g_stand.Z + 600.f}, {x, y, g_stand.Z - 1500.f}, &floor) || !floor.blocked ||
        floor.normal.Z < kFloorNormalZ)
        return false;
    out = {x, y, floor.point.Z + g_half};
    const FVector camera = E::GetCameraLocation();
    for (const float lift : {0.f, 60.f}) {
        ue_wrap::trace::Hit block;
        if (ue_wrap::trace::LineHitStatDyn(local, camera, {out.X, out.Y, out.Z + lift}, &block) && block.blocked) return false;
    }
    return true;
}

// The first of sixteen directions from the current view with a floor and a clear sight for every one of `places`
// (distance, side), the camera turned to it, level. False, INVALID said, when none has.
bool PickView(void* local, const std::vector<std::pair<float, float>>& places) {
    void* const ctrl = E::GetController(local);
    if (!ctrl) {
        Invalid("the local player has no controller to turn");
        return false;
    }
    const float first = E::GetControlRotation(ctrl).Yaw;
    for (int k = 0; k < 16; ++k) {
        const float yaw = first + 22.5f * static_cast<float>(k);
        std::vector<FVector> spots;
        for (const auto& [dist, side] : places) {
            FVector at{};
            if (!Spot(local, yaw, dist, side, at)) break;
            spots.push_back(at);
        }
        if (spots.size() != places.size()) continue;
        g_spots = std::move(spots);
        g_yaw = yaw;
        E::SetControlRotation(ctrl, ue_wrap::FRotator{0.f, yaw, 0.f});
        Fact("view: yaw %.0f from (%.0f,%.0f,%.0f) holds %zu spots with a floor and a clear sight", static_cast<double>(yaw),
             static_cast<double>(g_stand.X), static_cast<double>(g_stand.Y), static_cast<double>(g_stand.Z), places.size());
        return true;
    }
    Invalid("no direction has a floor and a clear sight for the bodies");
    return false;
}

// A standing body at `at`, facing the camera, collision off, in Dr. Kel's mesh and the local player's animation.
void* SpawnBody(void* local, const FVector& at) {
    void* const actor = Pup::SpawnPuppet(at, g_native.Get(), Pup::GetMeshPlayerVisibleAnimClass(local));
    if (!actor) return nullptr;
    E::SetActorEnableCollision(actor, false);
    E::SetActorRotation(actor, ue_wrap::FRotator{0.f, g_yaw + 180.f, 0.f});
    return actor;
}

// One body into what the window wears. False after a FAIL.
bool DressBody(Dress dress, int j) {
    void* const body = g_bodies[j].Get();
    if (!body) {
        Invalid("body %d is gone", j);
        return false;
    }
    switch (dress) {
    case Dress::None: return true;
    case Dress::Kel:
        if (coop::client_model::ApplySkinToBody(body, "dr_kel", g_native.Get())) return true;
        Fail("body %d did not wear Dr. Kel", j);
        return false;
    case Dress::Scientists:
        if (coop::client_model::ApplySkinToBody(body, kScientists[j % 4], g_native.Get())) return true;
        Fail("body %d did not wear %s", j, kScientists[j % 4]);
        return false;
    case Dress::OneCustom:
    case Dress::AllCustom: {
        const int skin = dress == Dress::OneCustom ? 0 : j;
        double ms = 0.0;
        if (!SkinWear(body, skin, ms)) {
            Fail("%s was not worn by body %d", SkinFile(skin), j);
            return false;
        }
        g_wears.push_back(ms);
        if (dress == Dress::AllCustom) Fact("wear %s on body %d: %.2f ms", SkinFile(skin), j, ms);
        return true;
    }
    }
    return true;
}

void SayWears() {
    if (g_wears.empty()) return;
    double lo = g_wears[0], hi = g_wears[0], sum = 0.0;
    for (const double ms : g_wears) {
        lo = ms < lo ? ms : lo;
        hi = ms > hi ? ms : hi;
        sum += ms;
    }
    Fact("window %s: %zu wears, mean %.2f ms, least %.2f, most %.2f", kWindows[g_window].name, g_wears.size(),
         sum / static_cast<double>(g_wears.size()), lo, hi);
}

// The bodies the window's end holds drawn; false after an INVALID.
bool CheckDrawn() {
    int drawn = 0, asked = 0;
    for (int j = 0; j < kSkins; ++j) {
        void* const body = g_bodies[j].Get();
        const int d = body ? Drawn(body) : 0;
        if (d >= 0) ++asked;
        if (d == 1) ++drawn;
    }
    if (asked == 0) {
        if (!g_drawnUnchecked) Fact("drawn: not checked, the engine has no WasRecentlyRendered for the body meshes");
        g_drawnUnchecked = true;
        return true;
    }
    if (drawn != kSkins) {
        Invalid("window %s: only %d of %d bodies were drawn", kWindows[g_window].name, drawn, kSkins);
        return false;
    }
    return true;
}

void SayResults() {
    const FW::Stats& k = g_stats[kKel];
    for (int i = 0; i < kWindowCount; ++i) {
        const FW::Stats& s = g_stats[i];
        Fact("result %s: mean %.2f ms, median %.2f, p95 %.2f, %zu frames; against K: mean %+.2f, median %+.2f, p95 %+.2f ms",
             kWindows[i].name, s.mean, s.median, s.p95, s.n, s.mean - k.mean, s.median - k.median, s.p95 - k.p95);
    }
}

double Diff(int window) { return g_stats[window].mean - g_stats[kKel].mean; }

void PassCost(bool stands, bool drawnAfter) {
    Pass("cost measured: K %.2f ms; against K: E0 %+.2f, S %+.2f, C1 %+.2f, C15 %+.2f, K2 %+.2f ms; second mount works %s; unmounted "
         "while worn the body stands %s, drawn %s",
         g_stats[kKel].mean, Diff(0), Diff(2), Diff(3), Diff(4), Diff(5), g_secondMount ? "yes" : "no",
         g_secondMount ? (stands ? "yes" : "no") : "not measured", g_secondMount ? (drawnAfter ? "yes" : "no") : "not measured");
}

// The preconditions of the arm, then the wait for a host's world with its player. False after an INVALID or while waiting.
bool WorldReady(coop::net::Session& session) {
    if (!session.running() || session.role() != coop::net::Role::Host || !coop::host_world_settle::Settled() || !Local() ||
        ue_wrap::world_identity::CurrentWorldKind() != ue_wrap::world_identity::WorldKind::Gameplay ||
        !coop::local_body::NativeBodyMesh()) {
        if (NowMs() - g_stepMs > kWorldBoundMs)
            Invalid("no host world with its dressed player within %llu s", static_cast<unsigned long long>(kWorldBoundMs / 1000));
        return false;
    }
    const std::wstring dir = SkinDir();
    std::error_code ec;
    if (dir.empty() || !fs::is_directory(dir, ec)) {
        Invalid("the folder of skin files (VOTVCOOP_SKIN_LOAD_DIR) is %s", dir.empty() ? "not set" : "not a folder");
        return false;
    }
    std::vector<std::string> files;
    if (ArmOf() == Arm::Cost) {
        for (int i = 0; i < kSkins; ++i) {
            char name[24];
            std::snprintf(name, sizeof(name), "load%02d.mvskin", i);
            files.push_back(name);
        }
    } else {
        files.push_back("sci.mvskin");
    }
    for (const std::string& f : files) {
        if (!fs::is_regular_file(fs::path(dir) / std::wstring(f.begin(), f.end()), ec)) {
            Invalid("the folder has no %s", f.c_str());
            return false;
        }
    }
    const ue_wrap::pak_mount::Functions paks = ue_wrap::pak_mount::Found();
    if (!paks.mountAt || !paks.unmount || !ue_wrap::asset_load::Available()) {
        Invalid("the game's pak or asset loading functions are missing");
        return false;
    }
    const int scientists = ArmOf() == Arm::Cost ? 4 : 1;
    for (int i = 0; i < scientists; ++i) {
        if (!coop::client_model::CanWearSkin(kScientists[i])) {
            Invalid("the shipped scientist %s does not load", kScientists[i]);
            return false;
        }
    }
    if (E::IsGamePaused()) {
        Fact("the game was paused: unpaused");
        E::SetGamePaused(false);
    }
    g_native.Set(coop::local_body::NativeBodyMesh());
    return true;
}

// The skeleton actor's component given Dr. Kel's mesh. False after an INVALID.
bool SpawnSkeleton() {
    void* const local = Local();
    void* const cls = R::FindClass(L"SkeletalMeshActor");
    FVector at{};
    void* const actor = cls && local && E::TryGetActorLocation(local, at) ? E::SpawnActor(cls, {at.X, at.Y, at.Z + 300.f}) : nullptr;
    g_skeletonActor.Set(actor);
    const int32_t off = actor ? R::FindPropertyOffset(R::ClassOf(actor), L"SkeletalMeshComponent") : -1;
    void* const comp = off >= 0 ? *reinterpret_cast<void**>(static_cast<uint8_t*>(actor) + off) : nullptr;
    void* const mesh = g_native.Get();
    if (!comp || !mesh || !E::SetSkeletalMesh(comp, mesh)) {
        Invalid("no component with Dr. Kel's mesh could be stood (actor %d, component %d, mesh %d)", actor != nullptr,
                comp != nullptr, mesh != nullptr);
        return false;
    }
    g_skeletonComp.Set(comp);
    return true;
}

void ReadAndMake() {
    void* const comp = g_skeletonComp.Get();
    void* const mesh = g_native.Get();
    ue_wrap::skeletal_mesh_package::SkeletonData skeleton;
    const auto t0 = std::chrono::steady_clock::now();
    const bool read = comp && ue_wrap::live_skeleton::ReadSkeleton(comp, skeleton);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    const std::wstring name = mesh ? R::ToString(R::NameOf(mesh)) : L"?";
    if (void* const actor = g_skeletonActor.Get()) E::DestroyActor(actor);
    g_skeletonActor.Reset();
    g_skeletonComp.Reset();
    if (!read) {
        Fail("Dr. Kel's skeleton was not read off a component");
        return;
    }
    Fact("skeleton: %zu bones of '%ls' read off a component with no anim class in %.3f ms", skeleton.size(), name.c_str(), ms);
    std::vector<std::string> files;
    if (ArmOf() == Arm::Cost) {
        for (int i = 0; i < kSkins; ++i) {
            char file[24];
            std::snprintf(file, sizeof(file), "load%02d.mvskin", i);
            files.push_back(file);
        }
    } else {
        files.push_back("sci.mvskin");
    }
    SkinsBegin(files, skeleton);
}

// The player put on the landscape by the game's own teleport, then the step `then` once the body stands there.
void LandTick(void* local, Step then) {
    if (!g_landTried) {
        g_landTried = true;
        if (!FW::LandOnLandscape(local, &g_landAt, "skin_load_drill")) {
            Invalid("no stand on the landscape was found");
            return;
        }
    }
    FVector at{};
    if (!E::TryGetActorLocation(local, at) || std::hypot(at.X - g_landAt.X, at.Y - g_landAt.Y) >= kLandedCm) return;
    g_stand = at;
    g_half = E::GetActorCharacterHalfHeight(local);
    Fact("placed on the landscape at (%.0f,%.0f,%.0f)", static_cast<double>(at.X), static_cast<double>(at.Y),
         static_cast<double>(at.Z));
    Next(then);
}

void CostTick() {
    void* const local = Local();
    if (!local) {
        Invalid("the local player is gone");
        return;
    }
    switch (g_step) {
    case Step::Land: LandTick(local, Step::View); return;
    case Step::View: {
        if (++g_ticks < kSettleTicks) return;   // the camera follows the landed body
        std::vector<std::pair<float, float>> places;
        for (int row = 0; row < kRows; ++row)
            for (int col = 0; col < kCols; ++col)
                places.push_back({kRowFirstCm + kRowStepCm * static_cast<float>(row),
                                  kColStepCm * static_cast<float>(col - kCols / 2)});
        if (PickView(local, places)) Next(Step::Uncap);
        return;
    }
    case Step::Uncap:
        if (!g_cap.Lift()) {
            Invalid("the console did not take the uncap");
            return;
        }
        g_clockOn = true;
        g_serial0 = FG::Serial();
        Fact("uncapped (t.MaxFPS was %s%.0f, r.VSync %s%.0f); the frame clock runs", g_cap.read ? "" : "unread ",
             static_cast<double>(g_cap.fps), g_cap.read ? "" : "unread ", static_cast<double>(g_cap.vsync));
        g_window = 0;
        Next(Step::Warm);
        return;
    case Step::Warm:
        if (FG::Serial() < g_serial0 + FW::kWarmFrames) return;
        Frames(0);
        Next(Step::Settle);
        return;
    case Step::Spawn: {
        if (g_body < kSkins) {
            void* const actor = SpawnBody(local, g_spots[static_cast<size_t>(g_body)]);
            if (!actor) {
                Invalid("body %d did not spawn", g_body);
                return;
            }
            g_bodies[g_body++].Set(actor);
            return;
        }
        g_window = kKel;
        g_body = 0;
        g_wears.clear();
        Next(Step::Dress);
        return;
    }
    case Step::Dress:
        if (g_body < kSkins) {
            if (DressBody(kWindows[g_window].dress, g_body)) ++g_body;
            g_stepMs = NowMs();
            return;
        }
        SayWears();
        Frames(FW::kWarmFrames);
        Next(Step::Settle);
        return;
    case Step::Settle:
        if (!FramesPassed()) return;
        if (E::IsGamePaused()) {
            Invalid("the game paused before window %s", kWindows[g_window].name);
            return;
        }
        g_mark = FG::Serial();
        Next(Step::Measure);
        return;
    case Step::Measure: {
        if (NowMs() - g_stepMs < kWindowMs) return;
        size_t frames = 0;
        if (!FW::Collect(g_mark, FG::Serial(), g_stats[g_window], frames)) {
            Invalid("window %s held %zu presented frames of the %llu it needs", kWindows[g_window].name, frames,
                    static_cast<unsigned long long>(FW::kMinFrames));
            return;
        }
        const FW::Stats& s = g_stats[g_window];
        if (E::IsGamePaused()) {
            Invalid("the game paused during window %s", kWindows[g_window].name);
            return;
        }
        if (g_window == 0 && FW::Capped(s)) {
            Invalid("the frame rate stayed capped: E0 mean %.2f ms with %.0f%% of its frames 15 to 18.5 ms long", s.mean,
                    s.inBand * 100.0);
            return;
        }
        if (g_window > 0 && !CheckDrawn()) return;
        Fact("window %s: mean %.2f ms, median %.2f, p95 %.2f over %zu frames", kWindows[g_window].name, s.mean, s.median, s.p95,
             s.n);
        if (g_window == 0) {
            g_body = 0;
            Next(Step::Spawn);
            return;
        }
        if (kWindows[g_window].dress == Dress::AllCustom) MemLine("after C15");
        if (++g_window < kWindowCount) {
            g_body = 0;
            g_wears.clear();
            Next(Step::Dress);
            return;
        }
        SayResults();
        if (!g_cap.GiveBack()) Fact("the console variables were not given back");
        g_clockOn = false;
        Clock();   // the waits below count presented frames
        Next(Step::Release);
        return;
    }
    case Step::Release:
        SkinsDropPins();   // the bodies wear Dr. Kel since K2, so nothing holds the custom meshes or pictures
        E::ForceGarbageCollection();
        Frames(kGcFrames);
        Next(Step::Collect2);
        return;
    case Step::Collect2:
        if (!FramesPassed()) return;
        E::ForceGarbageCollection();
        Frames(kGcFrames);
        Next(Step::AfterCollect);
        return;
    case Step::AfterCollect:
        if (!FramesPassed()) return;
        MemLine("after all wear Dr. Kel, pins dropped, two collections");
        Fact("the mounted list names %d of the %d paks before the unmount", SkinsListed(), SkinsCount());
        SkinsUnmountAll();
        Frames(kGcFrames);
        Next(Step::Unmounted);
        return;
    case Step::Unmounted:
        if (!FramesPassed()) return;
        MemLine("after unmount of all");
        Fact("the mounted list names %d of the %d paks after the unmount", SkinsListed(), SkinsCount());
        E::ForceGarbageCollection();
        Frames(kGcFrames);
        Next(Step::Collect3);
        return;
    case Step::Collect3:
        if (!FramesPassed()) return;
        E::ForceGarbageCollection();
        Frames(kGcFrames);
        Next(Step::Collect4);
        return;
    case Step::Collect4:
        if (!FramesPassed()) return;
        MemLine("after two more collections");
        Next(Step::Remount);
        return;
    case Step::Remount: {
        std::string why;
        if (!SkinRemount(why)) {
            if (why.empty()) return;
            Fact("U5 second mount: works=0, %s", why.c_str());
            PassCost(false, false);
            return;
        }
        void* const body = g_bodies[0].Get();
        double ms = 0.0;
        if (!body || !SkinWear(body, 0, ms)) {
            Fact("U5 second mount: works=0, the body did not wear it");
            PassCost(false, false);
            return;
        }
        Fact("U5 second mount: worn by body 0 in %.2f ms", ms);
        g_secondMount = true;
        Frames(FW::kWarmFrames);
        Next(Step::RemountSettle);
        return;
    }
    case Step::RemountSettle: {
        if (!FramesPassed()) return;
        void* const body = g_bodies[0].Get();
        Fact("U5 second mount: works=1, drawn=%d", body ? Drawn(body) : 0);
        const bool answered = SkinUnmountFirst();
        Fact("U5 unmount while worn: the unmount answered %d; waiting %llu frames", answered ? 1 : 0,
             static_cast<unsigned long long>(kWornFrames));
        Frames(kWornFrames);
        Next(Step::Worn);
        return;
    }
    case Step::Worn: {
        if (!FramesPassed()) return;
        void* const body = g_bodies[0].Get();
        void* const mesh = SkinMesh(0);
        const bool worn = body && mesh && Pup::GetComponentSkeletalMeshAsset(Pup::GetMeshPlayerVisibleComponent(body)) == mesh;
        const int drawn = body ? Drawn(body) : 0;
        Fact("U5 unmount while worn: %llu frames later the body stands=%d, wears the mesh=%d, mesh alive=%d, drawn=%d",
             static_cast<unsigned long long>(kWornFrames), body ? 1 : 0, worn ? 1 : 0, mesh ? 1 : 0, drawn);
        PassCost(body && worn, drawn == 1);
        return;
    }
    default: return;
    }
}

// The look arm's pair: the scientist left of the custom skin, at the spots of distance g_look.
bool PlacePair(void* local) {
    for (int side = 0; side < 2; ++side) {
        const FVector at = g_spots[static_cast<size_t>(side)];
        void* body = g_bodies[side].Get();
        if (body) {
            E::SetActorLocationAndRotation(body, at, ue_wrap::FRotator{0.f, g_yaw + 180.f, 0.f});
            continue;
        }
        body = SpawnBody(local, at);
        if (!body) {
            Invalid("body %d did not spawn", side);
            return false;
        }
        g_bodies[side].Set(body);
        double ms = 0.0;
        if (side == 0 && !coop::client_model::ApplySkinToBody(body, kScientists[0], g_native.Get())) {
            Fail("the left body did not wear %s", kScientists[0]);
            return false;
        }
        if (side == 1 && !SkinWear(body, 0, ms)) {
            Fail("%s was not worn", SkinFile(0));
            return false;
        }
        if (side == 1) Fact("wear %s: %.2f ms", SkinFile(0), ms);
    }
    return true;
}

void LookTick() {
    void* const local = Local();
    void* const ctrl = local ? E::GetController(local) : nullptr;
    if (!ctrl) {
        Invalid("the local player is gone");
        return;
    }
    switch (g_step) {
    case Step::Land: LandTick(local, Step::LookView); return;
    case Step::LookView:
        if (g_look == 0 && g_ticks == 0 && !coop::dev::set_clock::ApplyTimeFraction(kNoon)) {
            Invalid("the clock was not set to noon");
            return;
        }
        if (++g_ticks < kSettleTicks) return;   // the camera follows the landed body
        if (!PickView(local, {{kLookCm[g_look], -kLookSideCm}, {kLookCm[g_look], kLookSideCm}})) return;
        if (!g_clockOn) Clock();
        Next(Step::LookPlace);
        return;
    case Step::LookPlace: {
        if (!PlacePair(local)) return;
        const FVector l = g_spots[0], r = g_spots[1];
        const FVector middle{(l.X + r.X) * 0.5f, (l.Y + r.Y) * 0.5f, (l.Z + r.Z) * 0.5f};
        E::SetControlRotation(ctrl, coop::director::LookAt(E::GetCameraLocation(), middle));
        Frames(FW::kWarmFrames);
        Next(Step::LookSettle);
        return;
    }
    case Step::LookSettle: {
        if (!FramesPassed()) return;
        const int metres = static_cast<int>(std::lround(kLookCm[g_look] / 100.f));
        void* const left = g_bodies[0].Get();
        void* const right = g_bodies[1].Get();
        const int dl = left ? Drawn(left) : 0, dr = right ? Drawn(right) : 0;
        Fact("look %d m: drawn left=%d right=%d (-1: not checked)", metres, dl, dr);
        if (dl == 0 || dr == 0) {
            Invalid("at %d m a body was not drawn", metres);
            return;
        }
        wchar_t file[40];
        std::swprintf(file, 40, L"skin_look_%d.png", metres);
        const bool saved = harness::screenshot::CaptureNamed(file);
        UE_LOGI("rig: SHOT-READY skin_look_%d -> coop-screenshots/skin_look_%d.png saved=%d", metres, metres, saved ? 1 : 0);
        if (!saved) {
            Invalid("the window shot at %d m could not be taken", metres);
            return;
        }
        Frames(kShotFrames);
        Next(Step::LookNext);
        return;
    }
    case Step::LookNext:
        if (!FramesPassed()) return;
        if (++g_look < static_cast<int>(std::size(kLookCm))) {
            Next(Step::LookView);
            return;
        }
        Pass("look: three shots, a scientist left and %s right, at 2, 10 and 30 m", SkinFile(0));
        return;
    default: return;
    }
}

}  // namespace

void StepsTick(coop::net::Session& session) {
    if (g_step == Step::Done || (session.running() && session.role() != coop::net::Role::Host)) return;   // the host measures
    if (g_stepMs == 0) g_stepMs = NowMs();
    if (session.connectedPeerCount() > 0) {
        Invalid("a client is connected: the drill measures a host alone");
        return;
    }
    if (g_step != Step::World) {
        const uint64_t bound = g_step == Step::Make ? kMakeBoundMs : kStepBoundMs;
        if (NowMs() - g_stepMs > bound) {
            Invalid("step %d did not complete in %llu s", static_cast<int>(g_step), static_cast<unsigned long long>(bound / 1000));
            return;
        }
    }
    switch (g_step) {
    case Step::World:
        if (!WorldReady(session)) return;
        Fact("ready: arm %s, the folder holds its files", ArmOf() == Arm::Cost ? "cost" : "look");
        if (ArmOf() == Arm::Cost) MemLine("before the skeleton");
        Next(Step::Skeleton);
        return;
    case Step::Skeleton:
        if (SpawnSkeleton()) Next(Step::SkeletonRead);
        return;
    case Step::SkeletonRead:
        if (++g_ticks < kSettleTicks) return;
        ReadAndMake();
        if (!Finished()) Next(Step::Make);
        return;
    case Step::Make:
        if (SkinsTick() != Making::Done) return;
        Next(Step::Land);
        return;
    default:
        if (ArmOf() == Arm::Cost) CostTick();
        else LookTick();
        return;
    }
}

void StepsCleanup() {
    for (ue_wrap::CachedObjRef& body : g_bodies) {
        if (void* const actor = body.Get()) {
            coop::skin_effects::OnBodyDestroyed(actor);
            E::DestroyActor(actor);
        }
        body.Reset();
    }
    if (void* const actor = g_skeletonActor.Get()) E::DestroyActor(actor);
    g_skeletonActor.Reset();
    g_skeletonComp.Reset();
    if (!g_cap.GiveBack()) Fact("the console variables were not given back");
    else if (g_clockOn) FG::Stop();
    g_clockOn = false;
    g_step = Step::Done;
}

void StepsReset() {
    g_step = Step::World;
    g_stepMs = g_mark = g_serial0 = 0;
    g_ticks = g_window = g_body = g_look = 0;
    g_landTried = g_drawnUnchecked = g_secondMount = false;
    g_spots.clear();
    g_wears.clear();
    for (FW::Stats& s : g_stats) s = {};
    g_cap = {};
    g_native.Reset();
}

}  // namespace coop::dev::skin_load_drill::detail
