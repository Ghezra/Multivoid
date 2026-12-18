#include "coop/player/skin_thumbnails.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/player/client_model.h"
#include "coop/player/local_body.h"
#include "coop/player/players_registry.h"
#include "coop/player/skin_effects.h"
#include "coop/player/skin_registry.h"
#include "ue_wrap/actors/puppet.h"
#include "ue_wrap/actors/whiteboard.h"
#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/core/gc_pin.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_component.h"
#include "ue_wrap/engine/scene_capture.h"
#include "ue_wrap/engine/world_identity.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <limits>
#include <mutex>
#include <utility>

namespace coop::skin_thumbnails {
namespace {

namespace E = ue_wrap::engine;
namespace P = ue_wrap::puppet;
namespace C = ue_wrap::scene_capture;
namespace W = ue_wrap::world_identity;
namespace RT = ue_wrap::whiteboard_draw;
using ue_wrap::FVector;
using Clock = std::chrono::steady_clock;

const std::string& ProbeArm() {
    static const auto arm = config::ResolveEnum(config_registry::rows::overlay_texture_probe);
    return arm;
}

std::mutex g_mailbox;
std::optional<Snapshot> g_request, g_result;
std::atomic<uint64_t> g_generation{1}, g_worldGeneration{1};
std::atomic<bool> g_accepting{false};
std::atomic<ProbeFault> g_fault{ProbeFault::None};
std::atomic<bool> g_poseHeld{false};
std::atomic<uint64_t> g_present{0};
std::atomic<bool> g_closePending{false};
std::atomic<StudioEvent> g_event{StudioEvent::None};
Clock::time_point g_requestedAt;  // protected by g_mailbox

struct Studio {
    ue_wrap::CachedObjRef body, capture, keyLight, fillLight, target, native;
    ue_wrap::GcPin targetPin;
    std::vector<uint8_t> depth;
    std::string posedAppearance;
    uint64_t generation = 0;
    bool hasFace = false;
    bool posePending = false;
    float poseStart = 0.f;
};
Studio g_studio;
std::optional<Snapshot> g_work;
Clock::time_point g_deadline;
constexpr auto kReadyBudget = std::chrono::seconds(5);
constexpr auto kIdleBudget = std::chrono::seconds(5);
uint64_t g_nextPass = 0;  // survives a refresh, a failed pass and studio recreation

// Far beyond gameplay view, above KillZ and within UE4's world bounds.
constexpr FVector kStage{0.f, 0.f, 150000.f};

bool DestroyStudio() {
    coop::skin_effects::OnBodyDestroyed(g_studio.body.Raw());
    // The capture and both lights are components owned by the mannequin.
    const bool released = !g_studio.body.Is(g_studio.body.Raw()) || E::DestroyActor(g_studio.body.Raw());
    if (!released) UE_LOGW("skin_thumbnails: studio actor destruction did not dispatch");
    if (g_studio.target.Is(g_studio.target.Raw())) C::ReleaseTarget(g_studio.target.Raw());
    g_studio = {};
    return released;
}

void RetireStudio(StudioEvent reason) {
    const auto red = reason == StudioEvent::Closed ? "hard_close" : "hard_idle";
    const bool released = ProbeArm() != red && DestroyStudio();
    g_event = released && !g_studio.targetPin.Held() ? reason : StudioEvent::Retained;
}

void ResetStudio() {
    g_accepting.store(false, std::memory_order_release);
    g_poseHeld = false;
    g_fault = ProbeFault::None;
    DestroyStudio();
    g_work.reset();
    std::lock_guard lock(g_mailbox);
    g_request.reset();
    g_result.reset();
    ++g_generation;
}

void WorldChanged() noexcept {
    ResetStudio();
    ++g_worldGeneration;
}

void* StudioMesh() { return P::GetNativeBodyMeshComponent(g_studio.body.Get()); }

bool SpawnStudio(void* native, void* anim) {
    g_event = StudioEvent::None;
    bool collisionOff = false;
    void* body = P::SpawnPuppet(kStage, native, anim, [](void* ctx, void* actor) {
        *static_cast<bool*>(ctx) = E::SetActorEnableCollision(actor, false);
    }, &collisionOff);
    if (!body) return false;
    g_studio.body.Set(body);
    void* mesh = StudioMesh();  // the body slot with head and arms
    void* underlay = P::GetMeshPlayerVisibleComponent(body);
    if (!mesh || !underlay || !collisionOff || !E::SetComponentTickEnabled(underlay, false) ||
        !C::IsolatePrimitive(mesh)) return false;
    P::DriveCharacterMovement(body, {}, false);
    g_studio.native.Set(native);
    void* target = RT::CreateTarget(E::GetWorldContext(), kWidth, kHeight);
    g_studio.target.Set(target);
    if (!target || !g_studio.targetPin.Pin(target)) return false;
    g_studio.capture.Set(C::AddCapture(body, target));
    g_studio.keyLight.Set(C::AddPointLight(body, 16.f));
    g_studio.fillLight.Set(C::AddPointLight(body, 9.f));
    return g_studio.capture.Raw() && g_studio.keyLight.Raw() && g_studio.fillLight.Raw();
}

void Publish() {
    std::lock_guard lock(g_mailbox);
    g_result = std::exchange(g_work, std::nullopt);
    g_studio.posePending = false;
}

void Fail(const char* why) {
    g_work->failure = why;
    if (g_fault == ProbeFault::None)
        UE_LOGW("skin_thumbnails: '%s' frame %u unavailable (%s)", g_work->skin.c_str(), g_work->frame, why);
    else
        UE_LOGI("[TEX-PROBE] injected failure: %s", why);
    DestroyStudio();
    g_work->bgra.clear();
    Publish();
}

// Skeletal bounds include empty space around the posed mesh. Fit the visible silhouette
// in a square UV window. Device depth is packed in RGB, independent of material color
// and the opaque alpha returned by the pixel reader. The framing margin leaves (0,0) clear.
bool FramePortrait(Snapshot& out, const std::vector<uint8_t>& depth) {
    int left = kWidth, right = -1, top = kHeight, bottom = -1;
    constexpr int kGraphite = 56;
    for (int y = 0; y < kHeight; ++y) {
        for (int x = 0; x < kWidth; ++x) {
            const int offset = 4 * (y * kWidth + x);
            auto* pixel = out.bgra.data() + offset;
            if (std::equal(depth.data(), depth.data() + 3, depth.data() + offset)) {
                std::fill_n(pixel, 3, kGraphite);
            } else {
                left = std::min(left, x);
                right = std::max(right, x);
                top = std::min(top, y);
                bottom = y;
            }
            pixel[3] = 255;
        }
    }
    if (right < left) return false;
    constexpr float kCoverage = .88f;
    const float side = std::min(float(kWidth), (std::max(right - left, bottom - top) + 1) / kCoverage);
    out.u = std::clamp((left + right + 1 - side) * .5f, 0.f, kWidth - side) / kWidth;
    out.v = std::clamp((top + bottom + 1 - side) * .5f, 0.f, kHeight - side) / kHeight;
    out.span = side / kWidth;
    return true;
}

const char* ReadPass(void* cap, void* target, C::Source source, std::vector<uint8_t>& pixels, float& readbackMs) {
    if (!C::CaptureScene(cap, source)) return "CaptureScene did not run";
    const auto start = Clock::now();
    int32_t w = 0, h = 0;
    const char* why = nullptr;
    if (!RT::ReadTargetPixels(target, pixels, w, h, &why)) return why ? why : "pixel readback failed";
    readbackMs += std::chrono::duration<float, std::milli>(Clock::now() - start).count();
    if (w != kWidth || h != kHeight || pixels.size() != 4u * kWidth * kHeight)
        return "unexpected render target dimensions";
    return nullptr;
}

const char* FrameStudio(const Snapshot& out, void* mesh) {
    FVector origin{}, extent{};
    void* cap = g_studio.capture.Get();
    void* keyLight = g_studio.keyLight.Get();
    void* fillLight = g_studio.fillLight.Get();
    void* target = g_studio.target.Get();
    if (!cap || !keyLight || !fillLight || !target || !mesh ||
        !C::PauseAnims(mesh, true) || !C::GetBounds(mesh, origin, extent))
        return "capture objects or bounds unavailable";
    constexpr float kHorizontalTan = .2679492f;  // tan(FOVAngle / 2)
    const float halfWidth = std::max(extent.Y, extent.Z);
    for (void* light : {keyLight, fillLight}) {
        if (!C::SetDiffuseOnly(light, g_studio.hasFace && ProbeArm() != "hard_face") ||
            !C::HasExpectedSpecular(light, g_studio.hasFace)) return "studio light adjustment failed";
    }
    if (g_fault == ProbeFault::Bounds) origin.X = std::numeric_limits<float>::quiet_NaN();
    if ((ProbeArm() != "hard_bounds" &&
         (!std::isfinite(origin.X) || !std::isfinite(origin.Y) || !std::isfinite(origin.Z))) ||
        !std::isfinite(extent.X) || !std::isfinite(extent.Y) || !std::isfinite(extent.Z) ||
        extent.X < 0.f || extent.Y < 0.f || extent.Z <= 0.f)
        return "invalid body bounds";
    if (g_fault == ProbeFault::Bounds) return "probe stopped invalid transform";
    // The posed silhouette can extend past the physics bounds. Reserve a border
    // before FramePortrait crops the image to the actual depth silhouette.
    constexpr float kBoundsCoverage = .75f;
    const float distance = extent.X + std::max(12.f, halfWidth / (kBoundsCoverage * kHorizontalTan));
    const FVector camera{origin.X + distance, origin.Y, origin.Z};
    const FVector key{origin.X + 250.f, origin.Y - 105.f, origin.Z + 135.f};
    const FVector fill{origin.X + 230.f, origin.Y + 115.f, origin.Z - 85.f};
    if (!std::isfinite(camera.X)) return "invalid camera distance";
    if (!C::SetPosition(cap, camera, {0.f, 180.f, 0.f}) ||
        !C::SetPosition(keyLight, key, {}) || !C::SetPosition(fillLight, fill, {}) ||
        !C::ClearPrimitives(cap) || !C::AddPrimitive(cap, mesh)) return "studio framing failed";
    if (skins::BaseSkin(out.skin) == "kerfur_gamer") {
        const double phase = ProbeArm() == "skins_frozen" ? 0.0 : double(out.frame) / kGamerFrames;
        if (!skin_effects::PaintCapture(g_studio.body.Raw(), phase)) return "Gamer color unavailable";
    }
    if (!coop::skin_effects::AddCapturePrimitives(g_studio.body.Raw(), cap)) return "skin effect capture failed";

    return nullptr;
}

void Capture(void* mesh) {
    // Pump ticks can share a presented frame. Keep the pose, camera and hue fixed
    // across the nested face camera, device depth and color passes.
    if (g_present.load() < g_nextPass) return;
    auto& out = *g_work;
    auto& depth = g_studio.depth;
    const auto start = Clock::now();
    const uint64_t spacing = ProbeArm() == "skins_pacing" ? 0 : kPassSpacing;
    if (depth.empty() && !out.facePresent) {
        if (g_studio.hasFace) out.facePresent = g_present.load();
        const char* why = FrameStudio(out, mesh);
        if (out.facePresent) g_nextPass = g_present.load() + spacing;
        if (why) return Fail(why);
        if (out.facePresent) {
            out.captureMs += std::chrono::duration<float, std::milli>(Clock::now() - start).count();
            return;
        }
    }
    void* cap = g_studio.capture.Get();
    void* target = g_studio.target.Get();
    if (!cap || !target || !g_studio.keyLight.Get() || !g_studio.fillLight.Get())
        return Fail("capture objects unavailable");
    if (depth.empty()) {
        out.depthPresent = g_present.load();
        const char* why = ReadPass(cap, target, C::Source::DeviceDepth, depth, out.readbackMs);
        g_nextPass = g_present.load() + spacing;
        if (why) return Fail(why);
        if (g_present.load() < g_nextPass) {
            out.captureMs += std::chrono::duration<float, std::milli>(Clock::now() - start).count();
            return;
        }
    }
    out.colorPresent = g_present.load();
    const char* why = ReadPass(cap, target, C::Source::FinalColorLdr, out.bgra, out.readbackMs);
    g_nextPass = g_present.load() + spacing;
    if (why) return Fail(why);
    if (!FramePortrait(out, depth)) return Fail("empty studio silhouette");
    out.captureMs += std::chrono::duration<float, std::milli>(Clock::now() - start).count();
    depth.clear();
    Publish();
}

}  // namespace

void NotePresent(uint64_t serial) { g_present.store(serial, std::memory_order_relaxed); }
void ClosePanel() { g_closePending = true; }
StudioEvent LastStudioEvent() { return g_event.load(); }

bool Request(const std::string& skin, unsigned frame) {
    if (!g_accepting.load(std::memory_order_acquire)) return false;
    std::lock_guard lock(g_mailbox);
    if (!g_accepting.load(std::memory_order_relaxed) || g_closePending || g_request || g_result) return false;
    g_requestedAt = Clock::now();
    g_request.emplace();
    g_request->skin = skin;
    g_request->frame = frame;
    g_request->generation = g_generation;
    return true;
}

bool ResultReady() {
    std::lock_guard lock(g_mailbox);
    return g_result.has_value();
}

std::optional<Snapshot> TakeResult() {
    std::lock_guard lock(g_mailbox);
    if (!g_result) return std::nullopt;
    g_request.reset();
    return std::exchange(g_result, std::nullopt);
}

uint64_t Generation() { return g_generation.load(std::memory_order_acquire); }
uint64_t WorldGeneration() { return g_worldGeneration.load(std::memory_order_acquire); }

void Inject(ProbeFault fault) { g_fault = fault; }
bool PoseHeld() { return g_poseHeld.load(); }

void Refresh() {
    if (!g_poseHeld || ProbeArm() != "hard_refresh") ++g_generation;
    g_fault = ProbeFault::None;
    g_poseHeld = false;
}

void OnDisconnect() {
    if (ProbeArm() != "hard_disconnect") ResetStudio();
}

void Tick() {
    static const bool s_listening = W::AddWorldChangeListener(&WorldChanged);
    (void)s_listening;
    if (g_closePending.load()) {
        g_poseHeld = false;
        g_fault = ProbeFault::None;
        g_work.reset();
        {
            std::lock_guard lock(g_mailbox);
            g_request.reset();
            g_result.reset();
            g_closePending = false;
        }
        RetireStudio(StudioEvent::Closed);
    }
    if (W::CurrentWorldKind() != W::WorldKind::Gameplay) return;
    const auto generation = Generation();
    if (g_studio.generation != generation) {
        DestroyStudio();
        g_studio.generation = generation;
    }
    coop::skins::ResolvePending(2);
    g_accepting.store(true, std::memory_order_release);
    if (!g_work) {
        {
            std::lock_guard lock(g_mailbox);
            if (g_request && !g_result && generation == Generation()) {
                g_work = g_request;
                g_deadline = g_requestedAt + kReadyBudget;
            } else if (!g_studio.body.Raw() || Clock::now() - g_requestedAt < kIdleBudget) {
                return;
            }
        }
        if (!g_work) return RetireStudio(StudioEvent::Idle);
    }
    if (g_work->generation != generation) return Publish();
    // A missing pawn or a stalled AnimInstance must not monopolize the mailbox.
    const bool stalled = g_studio.posePending && g_fault == ProbeFault::Stall;
    const auto now = stalled ? g_deadline : Clock::now();
    if (now >= g_deadline && ProbeArm() != "hard_ready") return Fail("studio readiness expired");
    if (stalled) return Fail("probe stopped blocked mailbox");

    if (!g_studio.body.Raw()) {
        void* local = coop::players::Registry::Get().Local();
        if (!local) return;
        void* native = coop::local_body::NativeBodyMesh();
        if (!native) native = P::GetMeshPlayerVisibleAsset(local);
        void* anim = P::GetMeshPlayerVisibleAnimClass(local);
        if (!native || !anim) return;
        if (!SpawnStudio(native, anim)) return Fail("studio creation failed");
    }
    void* body = g_studio.body.Get();
    void* mesh = StudioMesh();
    if (!body || !mesh) return Fail("studio creation failed");

    // Consecutive hues reuse the paused body, face and dress.
    if (g_studio.posedAppearance == g_work->skin) return Capture(mesh);
    P::SeatPoseState pose{};
    if (!g_studio.posePending) {
        g_studio.posedAppearance.clear();
        if (!C::PreparePose(mesh)) return Fail("the studio mesh cannot tick its pose");
        const auto base = skins::BaseSkin(g_work->skin);
        const auto& appearance = ProbeArm() == "skins_plain" ? base : g_work->skin;
        if (!client_model::ApplySkinToBody(body, appearance, g_studio.native.Get())) return Fail("skin apply failed");
        if (skins::OutfitOf(appearance) == skins::Outfit::Maid && !skin_effects::PrepareCaptureDress(body, mesh))
            return Fail("dress pose unavailable");
        if (!coop::skin_effects::PrepareCaptureFace(body, base, g_studio.hasFace)) return Fail("face pose unavailable");
        // Aim along the camera axis before the new AnimInstance evaluates. A distant
        // target keeps the gaze level even though the lens is centered on the torso.
        P::DriveHeadLookAtWorld(body, {kStage.X + 20000.f, kStage.Y, kStage.Z});
        if (!P::ReadSeatPoseState(mesh, pose)) return Fail("standing pose state unavailable");
        g_studio.poseStart = pose.inStateSec;
        g_studio.posePending = true;
        if (g_fault == ProbeFault::HoldPose) g_poseHeld = true;
        return;
    }
    if (g_poseHeld) return;
    if (!P::ReadSeatPoseState(mesh, pose)) return Fail("standing pose state was lost");
    if (!std::isfinite(pose.inStateSec) || !std::isfinite(g_studio.poseStart)) return Fail("invalid pose time");
    if (pose.inAtvState || pose.inStateSec == g_studio.poseStart) return;
    g_studio.posedAppearance = g_work->skin;
    g_studio.posePending = false;
    Capture(mesh);
}

}  // namespace coop::skin_thumbnails
