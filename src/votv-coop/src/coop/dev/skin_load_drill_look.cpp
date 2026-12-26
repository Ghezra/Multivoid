// coop/dev/skin_load_drill_look.cpp -- the skin load drill's look arm (coop/dev/skin_load_drill.h): the viewer is held in the
// air over the landscape, where nothing stands between him and two bodies at his own height, the shipped scientist left and the
// custom skin right, at 2, 10 and 30 m. Two window shots at each distance, the view turned by 0.2 degrees between them, so a
// surface that shimmers shows as a difference of the two.

#include "skin_load_drill_detail.h"

#include "frame_window.h"

#include "coop/dev/director/director.h"
#include "coop/dev/frame_gaps.h"
#include "coop/dev/set_clock.h"
#include "coop/player/client_model.h"
#include "coop/player/local_body.h"
#include "coop/player/skin_effects.h"
#include "coop/session/teleport_client.h"
#include "harness/screenshot.h"

#include "ue_wrap/actors/puppet.h"
#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_component.h"
#include "ue_wrap/engine/engine_pawn.h"

#include <cmath>
#include <cstdio>
#include <cwchar>
#include <iterator>

namespace coop::dev::skin_load_drill::detail {
namespace {

namespace E = ue_wrap::engine;
namespace R = ue_wrap::reflection;
namespace Pup = ue_wrap::puppet;
namespace FG = coop::dev::frame_gaps;
namespace FW = coop::dev::frame_window;
using ue_wrap::FVector;

constexpr float kLookCm[3] = {200.f, 1000.f, 3000.f};
constexpr float kLookSideCm = 60.f;
constexpr float kNoon = 0.5f;       // the arm's time of day: a picture at 30 m needs daylight
constexpr float kAloftCm = 6000.f;  // the viewer's height over the landscape
constexpr float kThereCm = 100.f;   // within this of where he was put, he is there
constexpr float kTurnDeg = 0.2f;    // the view's turn between the two shots of a distance
constexpr uint64_t kShotFrames = 30, kTurnFrames = 3;
constexpr const char* kScientist = "sci_v1sc";

enum class Look { Noon, Land, Landed, Aloft, Place, Settle, Turn, Second, Next };

Look g_look = Look::Noon;
int g_at = 0;                 // the distance, an index of kLookCm
uint64_t g_mark = 0;
float g_yaw = 0.f;
FVector g_landAt{}, g_eye{};  // the stand on the landscape, and the viewer's place in the air
FVector g_middle{};           // between the two bodies
bool g_clockOn = false;
ue_wrap::CachedObjRef g_bodies[2], g_heldMovement;

void Frames(uint64_t n) { g_mark = FG::Serial() + n; }
bool FramesPassed() { return FG::Serial() >= g_mark; }

bool There(void* local, const FVector& want) {
    FVector at{};
    return E::TryGetActorLocation(local, at) && std::hypot(at.X - want.X, at.Y - want.Y) < kThereCm &&
           std::fabs(at.Z - want.Z) < kThereCm;
}

// The viewer's movement stops ticking, so that nothing pulls him down, and he is put over the landscape.
bool GoAloft(void* local) {
    void* const movement = E::GetCharacterMovementComponent(local);
    if (!movement || !E::SetComponentTickEnabled(movement, false)) {
        Invalid("the viewer's movement could not be held");
        return false;
    }
    g_heldMovement.Set(movement);
    void* const ctrl = E::GetController(local);
    g_yaw = ctrl ? E::GetControlRotation(ctrl).Yaw : 0.f;
    g_eye = {g_landAt.X, g_landAt.Y, g_landAt.Z + kAloftCm};
    coop::teleport_client::ApplyArgs args{};
    args.locX = g_eye.X;
    args.locY = g_eye.Y;
    args.locZ = g_eye.Z;
    args.rotYaw = g_yaw;
    if (!coop::teleport_client::ApplyLocally(args)) {
        Invalid("the game's teleport did not put the viewer in the air");
        return false;
    }
    return true;
}

// The scientist left and the custom skin right, at distance g_at ahead, at the viewer's own height and facing him.
bool PlacePair(void* local) {
    const float rad = g_yaw * 0.01745329252f;
    const FVector f{std::cos(rad), std::sin(rad), 0.f}, r{-f.Y, f.X, 0.f};
    const float dist = kLookCm[g_at];
    g_middle = {g_eye.X + f.X * dist, g_eye.Y + f.Y * dist, g_eye.Z};
    for (int side = 0; side < 2; ++side) {
        const float s = side ? kLookSideCm : -kLookSideCm;
        const FVector at{g_middle.X + r.X * s, g_middle.Y + r.Y * s, g_middle.Z};
        void* body = g_bodies[side].Get();
        if (body) {
            E::SetActorLocationAndRotation(body, at, ue_wrap::FRotator{0.f, g_yaw + 180.f, 0.f});
            continue;
        }
        body = SpawnBody(local, at, g_yaw + 180.f);
        if (!body) {
            Invalid("body %d did not spawn", side);
            return false;
        }
        g_bodies[side].Set(body);
        double ms = 0.0;
        if (side == 0 && !coop::client_model::ApplySkinToBody(body, kScientist, coop::local_body::NativeBodyMesh())) {
            Fail("the left body did not wear %s", kScientist);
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

float FloatOf(void* object, const wchar_t* property) {
    const int32_t off = object ? R::FindPropertyOffset(R::ClassOf(object), property) : -1;
    return off < 0 ? -1.f : *reinterpret_cast<const float*>(static_cast<const uint8_t*>(object) + off);
}

// What the engine says of the two bodies: rendered just now, and the draw distances that could keep a mesh out.
bool BothDrawn(int metres) {
    bool both = true;
    for (int side = 0; side < 2; ++side) {
        void* const body = g_bodies[side].Get();
        const int drawn = body ? Drawn(body) : 0;
        void* const mesh = body ? Pup::GetMeshPlayerVisibleComponent(body) : nullptr;
        Fact("look %d m: %s body drawn=%d (-1: not checked), draw distance set %.0f, in force %.0f (-1: unread)", metres,
             side ? "custom" : "scientist", drawn, static_cast<double>(FloatOf(mesh, L"LDMaxDrawDistance")),
             static_cast<double>(FloatOf(mesh, L"CachedMaxDrawDistance")));
        if (drawn == 0) both = false;
    }
    return both;
}

bool Shot(int metres, const char* which) {
    wchar_t file[40];
    std::swprintf(file, 40, L"skin_look_%d%hs.png", metres, which);
    const bool saved = harness::screenshot::CaptureNamed(file);
    UE_LOGI("rig: SHOT-READY skin_look_%d%s -> coop-screenshots/skin_look_%d%s.png saved=%d", metres, which, metres, which,
            saved ? 1 : 0);
    if (!saved) Invalid("the window shot at %d m could not be taken", metres);
    return saved;
}

}  // namespace

void LookTick(void* local) {
    void* const ctrl = E::GetController(local);
    if (!ctrl) {
        Invalid("the local player has no controller to turn");
        return;
    }
    const int metres = static_cast<int>(std::lround(kLookCm[g_at] / 100.f));
    switch (g_look) {
    case Look::Noon:
        if (!coop::dev::set_clock::ApplyTimeFraction(kNoon)) {
            Invalid("the clock was not set to noon");
            return;
        }
        FG::Start();
        g_clockOn = true;
        g_look = Look::Land;
        return;
    case Look::Land:
        if (!FW::LandOnLandscape(local, &g_landAt, "skin_load_drill")) {
            Invalid("no stand on the landscape was found");
            return;
        }
        g_look = Look::Landed;
        return;
    case Look::Landed:
        if (!There(local, g_landAt)) return;
        if (!GoAloft(local)) return;
        g_look = Look::Aloft;
        return;
    case Look::Aloft:
        if (!There(local, g_eye)) return;
        Fact("the viewer stands in the air at (%.0f,%.0f,%.0f)", static_cast<double>(g_eye.X), static_cast<double>(g_eye.Y),
             static_cast<double>(g_eye.Z));
        g_look = Look::Place;
        return;
    case Look::Place:
        if (!PlacePair(local)) return;
        E::SetControlRotation(ctrl, coop::director::LookAt(E::GetCameraLocation(), g_middle));
        Frames(FW::kWarmFrames);
        g_look = Look::Settle;
        return;
    case Look::Settle:
        if (!FramesPassed()) return;
        if (!There(local, g_eye)) {
            Invalid("the viewer fell from his place in the air");
            return;
        }
        if (!BothDrawn(metres)) {
            Invalid("at %d m a body was not drawn", metres);
            return;
        }
        if (!Shot(metres, "a")) return;
        Frames(kShotFrames);
        g_look = Look::Turn;
        return;
    case Look::Turn: {
        if (!FramesPassed()) return;
        ue_wrap::FRotator view = E::GetControlRotation(ctrl);
        view.Yaw += kTurnDeg;
        E::SetControlRotation(ctrl, view);
        Frames(kTurnFrames);
        g_look = Look::Second;
        return;
    }
    case Look::Second:
        if (!FramesPassed() || !Shot(metres, "b")) return;
        Frames(kShotFrames);
        g_look = Look::Next;
        return;
    case Look::Next:
        if (!FramesPassed()) return;
        if (++g_at < static_cast<int>(std::size(kLookCm))) {
            g_look = Look::Place;
            return;
        }
        Pass("look: two shots at each of 2, 10 and 30 m, a scientist left and %s right", SkinFile(0));
        return;
    }
}

void LookCleanup() {
    for (ue_wrap::CachedObjRef& body : g_bodies) {
        if (void* const actor = body.Get()) {
            coop::skin_effects::OnBodyDestroyed(actor);
            E::DestroyActor(actor);
        }
        body.Reset();
    }
    if (void* const movement = g_heldMovement.Get()) {  // down to his stand first, so he does not fall from the air
        coop::teleport_client::ApplyLocally({g_landAt.X, g_landAt.Y, g_landAt.Z, 0.f, g_yaw, 0.f});
        E::SetComponentTickEnabled(movement, true);
    }
    g_heldMovement.Reset();
    if (g_clockOn) FG::Stop();
    g_clockOn = false;
}

void LookReset() {
    g_look = Look::Noon;
    g_at = 0;
    g_mark = 0;
}

}  // namespace coop::dev::skin_load_drill::detail
