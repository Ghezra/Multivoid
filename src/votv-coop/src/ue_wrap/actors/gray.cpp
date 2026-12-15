// ue_wrap/actors/gray.cpp -- see ue_wrap/actors/gray.h.

#include "ue_wrap/actors/gray.h"

#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/sdk_profile.h"
#include "ue_wrap/engine/engine_component.h"
#include "ue_wrap/engine/engine_skel_physics.h"

#include <cstddef>
#include <cstdint>

namespace ue_wrap::gray {
namespace {

namespace P = profile;
namespace R = reflection;

R::InstanceOffset g_springArm{L"SpringArm"};
R::InstanceOffset g_audio{L"Audio"};

bool g_failSaid = false;

void* LiveAt(void* base, size_t off) {
    void* const v = base ? *reinterpret_cast<void* const*>(static_cast<const uint8_t*>(base) + off) : nullptr;
    return v && R::IsLive(v) ? v : nullptr;
}

void* Component(void* gray, R::InstanceOffset& at) {
    const int32_t off = at.Of(gray);
    return off >= 0 ? LiveAt(gray, static_cast<size_t>(off)) : nullptr;
}

bool Failed(const char* step) {
    if (!g_failSaid) {
        g_failSaid = true;
        UE_LOGW("gray: the mirror's BeginPlay presentation did not run its %s -- said once", step);
    }
    return false;
}

}  // namespace

bool ApplyBeginPlayPresentation(void* gray) {
    if (!gray || !R::IsLive(gray)) return false;
    void* const mesh = LiveAt(gray, P::off::ACharacter_Mesh);
    void* const arm = Component(gray, g_springArm);
    if (!mesh || !arm) return Failed("mesh attach (no mesh or spring arm)");
    ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(mesh), L"K2_AttachToComponent"));
    if (!f.valid() || !f.Set<void*>(L"Parent", arm) || !f.Set<uint8_t>(L"LocationRule", 0) ||
        !f.Set<uint8_t>(L"RotationRule", 0) || !f.Set<uint8_t>(L"ScaleRule", 0) || !f.Set<bool>(L"bWeldSimulatedBodies", true) ||
        !Call(mesh, f))
        return Failed("mesh attach");
    ParamFrame sound(R::FindDispatchFunctionCached(R::ClassOf(gray), L"sound"));
    if (!sound.valid() || !Call(gray, sound)) return Failed("sound");
    return true;
}

bool MeshOnArm(void* gray) {
    if (!gray || !R::IsLive(gray)) return false;
    void* const mesh = LiveAt(gray, P::off::ACharacter_Mesh);
    void* const arm = Component(gray, g_springArm);
    return mesh && arm && engine::GetComponentAttachParent(mesh) == arm;
}

bool HumPlaying(void* gray) {
    if (!gray || !R::IsLive(gray)) return false;
    return engine::IsAudioComponentPlaying(Component(gray, g_audio));
}

}  // namespace ue_wrap::gray
