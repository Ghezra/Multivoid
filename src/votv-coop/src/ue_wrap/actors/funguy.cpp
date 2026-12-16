// ue_wrap/actors/funguy.cpp -- see ue_wrap/actors/funguy.h.

#include "ue_wrap/actors/funguy.h"

#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/sdk_profile.h"

#include <cstddef>
#include <cstdint>

namespace ue_wrap::funguy {
namespace {

namespace P = profile;
namespace R = reflection;

bool g_failSaid = false;

void* LiveAt(void* base, size_t off) {
    void* const v = base ? *reinterpret_cast<void* const*>(static_cast<const uint8_t*>(base) + off) : nullptr;
    return v && R::IsLive(v) ? v : nullptr;
}

bool Failed(const char* step) {
    if (!g_failSaid) {
        g_failSaid = true;
        UE_LOGW("funguy: the mirror's BeginPlay presentation did not run its %s -- said once", step);
    }
    return false;
}

void* Mesh(void* funguy) { return funguy && R::IsLive(funguy) ? LiveAt(funguy, P::off::ACharacter_Mesh) : nullptr; }

}  // namespace

bool ApplyBeginPlayPresentation(void* funguy) {
    static R::InstanceOffset s_arm(L"springarm");
    void* const mesh = Mesh(funguy);
    const int32_t armOff = funguy ? s_arm.Of(funguy) : -1;
    void* const arm = armOff >= 0 ? LiveAt(funguy, static_cast<size_t>(armOff)) : nullptr;
    if (!mesh || !arm) return Failed("mesh attach (no mesh or springarm)");
    ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(mesh), L"K2_AttachToComponent"));
    if (!f.valid() || !f.Set<void*>(L"Parent", arm) || !f.Set<uint8_t>(L"LocationRule", 0) ||
        !f.Set<uint8_t>(L"RotationRule", 0) || !f.Set<uint8_t>(L"ScaleRule", 0) || !f.Set<bool>(L"bWeldSimulatedBodies", true) ||
        !Call(mesh, f))
        return Failed("mesh attach");
    return true;
}

bool SetAwake(void* funguy) {
    void* const mesh = Mesh(funguy);
    ParamFrame g(mesh ? R::FindDispatchFunctionCached(R::ClassOf(mesh), L"GetAnimInstance") : nullptr);
    void* const anim = g.valid() && Call(mesh, g) ? g.Get<void*>(L"ReturnValue") : nullptr;
    int32_t off = -1;
    uint8_t mask = 0;
    if (!anim || !R::IsLive(anim) || !R::FindBoolProperty(R::ClassOf(anim), L"inground", off, mask) || off < 0) return false;
    uint8_t* const b = static_cast<uint8_t*>(anim) + off;
    *b = static_cast<uint8_t>(*b & ~mask);
    return true;
}

bool PlayVoice(void* funguy, int mode) {
    if (!funguy || !R::IsLive(funguy) || mode < 0 || mode > 2) return false;
    const int32_t off = R::FindPropertyOffset(R::ClassOf(funguy), L"voicemode");
    if (off < 0) return false;
    *reinterpret_cast<int32_t*>(static_cast<uint8_t*>(funguy) + off) = mode;
    ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(funguy), L"setVoice"));
    return f.valid() && Call(funguy, f);
}

int VoiceMode(void* funguy) {
    const int32_t off = funguy && R::IsLive(funguy) ? R::FindPropertyOffset(R::ClassOf(funguy), L"voicemode") : -1;
    return off >= 0 ? *reinterpret_cast<const int32_t*>(static_cast<const uint8_t*>(funguy) + off) : -1;
}

}  // namespace ue_wrap::funguy
