// ue_wrap/actors/rufus.cpp -- see ue_wrap/actors/rufus.h.

#include "ue_wrap/actors/rufus.h"

#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/sdk_profile.h"

#include <cstddef>
#include <cstdint>

namespace ue_wrap::rufus {
namespace {

namespace P = profile;
namespace R = reflection;

bool g_failSaid = false;

void* LiveAt(void* base, size_t off) {
    void* const v = base ? *reinterpret_cast<void* const*>(static_cast<const uint8_t*>(base) + off) : nullptr;
    return v && R::IsLive(v) ? v : nullptr;
}

void* LiveNamed(void* base, R::InstanceOffset& off) {
    const int32_t o = off.Of(base);
    return o >= 0 ? LiveAt(base, static_cast<size_t>(o)) : nullptr;
}

bool Failed(const char* step) {
    if (!g_failSaid) {
        g_failSaid = true;
        UE_LOGW("rufus: the mirror's BeginPlay presentation did not run its %s -- said once", step);
    }
    return false;
}

}  // namespace

bool ApplyBeginPlayPresentation(void* rufus) {
    if (!rufus || !R::IsLive(rufus)) return false;
    static R::InstanceOffset s_arm(L"springArm");
    static R::InstanceOffset s_audio(L"audio");
    void* const mesh = LiveAt(rufus, P::off::ACharacter_Mesh);
    void* const arm = LiveNamed(rufus, s_arm);
    if (!mesh || !arm) return Failed("mesh attach (no mesh or spring arm)");
    ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(mesh), L"K2_AttachToComponent"));
    if (!f.valid() || !f.Set<void*>(L"Parent", arm) || !f.Set<uint8_t>(L"LocationRule", 0) ||
        !f.Set<uint8_t>(L"RotationRule", 0) || !f.Set<uint8_t>(L"ScaleRule", 0) || !f.Set<bool>(L"bWeldSimulatedBodies", true) ||
        !Call(mesh, f))
        return Failed("mesh attach");
    void* const audio = LiveNamed(rufus, s_audio);
    ParamFrame a(audio ? R::FindDispatchFunctionCached(R::ClassOf(audio), L"Activate") : nullptr);
    if (!audio || !a.valid() || !a.Set<bool>(L"bReset", true) || !Call(audio, a)) return Failed("audio");
    return true;
}

}  // namespace ue_wrap::rufus
