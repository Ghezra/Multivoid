#include "ue_wrap/engine/scene_capture.h"

#include "ue_wrap/core/call.h"
#include "ue_wrap/core/field_io.h"
#include "ue_wrap/core/fstring_utils.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/sdk_profile_names.h"
#include "ue_wrap/engine/engine_component.h"

#include <array>
#include <cstring>

namespace ue_wrap::scene_capture {
namespace {

namespace R = reflection;
namespace N = profile::name;
using field_io::TArrayView;
constexpr float kStudioSpecular = .4f;

ParamFrame Frame(void* obj, const wchar_t* function) {
    return ParamFrame(obj ? R::FindDispatchFunctionCached(R::ClassOf(obj), function) : nullptr);
}

template<class T>
bool Write(void* obj, const wchar_t* name, const T& value) {
    const int32_t off = R::FindPropertyOffset(R::ClassOf(obj), name);
    if (off < 0) return false;
    std::memcpy(static_cast<uint8_t*>(obj) + off, &value, sizeof(value));
    return true;
}

bool SetFlag(void* obj, const wchar_t* name, bool value) {
    int32_t off = -1;
    uint8_t mask = 0;
    if (!R::FindBoolProperty(R::ClassOf(obj), name, off, mask)) return false;
    uint8_t& byte = static_cast<uint8_t*>(obj)[off];
    byte = value ? byte | mask : byte & ~mask;
    return true;
}

bool SetStudioChannel(void* component) {
    auto f = Frame(component, N::SetLightingChannelsFn);
    return f.valid() && f.Set<bool>(L"bChannel0", false) && f.Set<bool>(L"bChannel1", false) &&
           f.Set<bool>(L"bChannel2", true) && Call(component, f);
}

// OnRegister translates ShowFlagSettings into the renderer's native ShowFlags.
bool SetShowFlags(void* capture) {
    auto* cls = R::ClassOf(capture);
    const int32_t offset = R::FindPropertyOffset(cls, L"ShowFlagSettings");
    void* row = R::PropertyArrayInnerStruct(cls, L"ShowFlagSettings");
    if (offset < 0 || !row) return false;
    const int32_t stride = R::StructSize(row);
    const int32_t nameOff = R::FindPropertyOffset(row, L"ShowFlagName");
    int32_t flagOff = -1;
    uint8_t mask = 0;
    if (nameOff < 0 || stride < nameOff + static_cast<int32_t>(sizeof(field_io::FStringView)) ||
        !R::FindBoolProperty(row, L"Enabled", flagOff, mask) || flagOff >= stride) return false;

    constexpr std::array names{L"Atmosphere", L"Fog", L"EyeAdaptation", L"SkyLighting",
                               L"DynamicShadows", L"AmbientOcclusion"};
    auto* slot = static_cast<uint8_t*>(capture) + offset;
    TArrayView old{};
    std::memcpy(&old, slot, sizeof(old));
    if (old.num != 0) return false;  // a fresh native component owns no overrides
    const size_t bytes = stride * names.size();
    auto* data = static_cast<uint8_t*>(R::EngineAlloc(bytes));
    if (!data) return false;
    std::memset(data, 0, bytes);
    for (size_t i = 0; i < names.size(); ++i) {
        if (fstring_utils::MintFString(names[i], data + stride * i + nameOff)) continue;
        for (size_t j = 0; j < i; ++j) {
            field_io::FStringView name{};
            std::memcpy(&name, data + stride * j + nameOff, sizeof(name));
            R::EngineFree(name.data);
        }
        R::EngineFree(data);
        return false;
    }
    const int32_t count = static_cast<int32_t>(names.size());
    const TArrayView flags{data, count, count};
    std::memcpy(slot, &flags, sizeof(flags));
    if (old.data) R::EngineFree(old.data);
    return true;
}

void* AddDeferred(void* owner, const wchar_t* componentClass) {
    void* cls = R::FindClass(componentClass);
    auto f = Frame(owner, N::AddComponentByClassFn);
    const FTransform identity{};
    if (!cls || !f.valid() || !f.Set<void*>(L"Class", cls) || !f.Set<bool>(L"bManualAttachment", true) ||
        !f.Set(L"RelativeTransform", identity) || !f.Set<bool>(L"bDeferredFinish", true) || !Call(owner, f)) return nullptr;
    return f.Get<void*>(L"ReturnValue");
}

bool Finish(void* owner, void* component) {
    auto f = Frame(owner, N::FinishAddComponentFn);
    const FTransform identity{};
    return f.valid() && f.Set<void*>(L"Component", component) && f.Set<bool>(L"bManualAttachment", true) &&
           f.Set(L"RelativeTransform", identity) && Call(owner, f);
}

}  // namespace

void* AddCapture(void* owner, void* target) {
    void* cap = AddDeferred(owner, N::SceneCaptureComponent2DClass);
    constexpr uint8_t kPerspective = 0, kUseShowOnly = 2;
    if (!cap || !Write(cap, L"TextureTarget", target) ||
        !Write(cap, L"ProjectionType", kPerspective) || !Write(cap, L"FOVAngle", 30.f) ||
        !Write(cap, L"PrimitiveRenderMode", kUseShowOnly) || !SetFlag(cap, L"bCaptureEveryFrame", false) ||
        !SetFlag(cap, L"bCaptureOnMovement", false) || !SetShowFlags(cap) || !Finish(owner, cap)) return nullptr;
    return cap;
}

void* AddPointLight(void* owner, float candelas) {
    void* light = AddDeferred(owner, N::PointLightComponentClass);
    constexpr uint8_t kCandelas = 1;
    if (!light || !Write(light, L"IntensityUnits", kCandelas) || !Write(light, L"Intensity", candelas) ||
        !SetFlag(light, L"bUseInverseSquaredFalloff", true) || !Write(light, L"AttenuationRadius", 1200.f) ||
        !Write(light, L"SoftSourceRadius", 45.f) || !Write(light, L"SpecularScale", kStudioSpecular) ||
        !SetFlag(light, L"CastShadows", false) || !SetStudioChannel(light) || !Finish(owner, light)) return nullptr;
    return light;
}

bool SetDiffuseOnly(void* light, bool diffuseOnly) {
    auto f = Frame(light, L"SetSpecularScale");
    return f.valid() && f.Set<float>(L"NewValue", diffuseOnly ? 0.f : kStudioSpecular) && Call(light, f);
}

bool HasExpectedSpecular(void* light, bool diffuseOnly) {
    if (!light) return false;
    const int32_t off = R::FindPropertyOffset(R::ClassOf(light), L"SpecularScale");
    if (off < 0) return false;
    float value;
    std::memcpy(&value, static_cast<uint8_t*>(light) + off, sizeof(value));
    return value == (diffuseOnly ? 0.f : kStudioSpecular);
}

bool SetPosition(void* component, const FVector& loc, const FRotator& rot) {
    auto f = Frame(component, L"K2_SetWorldLocationAndRotation");
    return f.valid() && f.Set(L"NewLocation", loc) && f.Set(L"NewRotation", rot) &&
           f.Set<bool>(L"bTeleport", true) && Call(component, f);
}

bool ClearPrimitives(void* capture) {
    auto clear = Frame(capture, N::ClearShowOnlyComponentsFn);
    return Call(capture, clear);
}

bool AddPrimitive(void* capture, void* primitive) {
    auto f = Frame(capture, N::ShowOnlyComponentFn);
    return f.valid() && f.Set<void*>(L"InComponent", primitive) && Call(capture, f);
}

bool IsolatePrimitive(void* primitive) {
    auto onlyOwnerSee = Frame(primitive, L"SetOnlyOwnerSee");
    auto ownerNoSee = Frame(primitive, L"SetOwnerNoSee");
    return onlyOwnerSee.Set<bool>(L"bNewOnlyOwnerSee", false) && Call(primitive, onlyOwnerSee) &&
           ownerNoSee.Set<bool>(L"bNewOwnerNoSee", false) && Call(primitive, ownerNoSee) && SetStudioChannel(primitive);
}

bool CaptureScene(void* capture) {
    auto f = Frame(capture, N::CaptureSceneFn);
    return f.valid() && Call(capture, f);
}

bool CaptureScene(void* capture, Source source) {
    return Write(capture, L"CaptureSource", source) && CaptureScene(capture);
}

void ReleaseTarget(void* target) {
    void* cdo = R::FindClassDefaultObject(L"KismetRenderingLibrary");
    auto f = Frame(cdo, L"ReleaseRenderTarget2D");
    if (!f.valid() || !f.Set<void*>(L"TextureRenderTarget", target) || !Call(cdo, f))
        UE_LOGW("scene_capture: render target release did not dispatch");
}

bool GetBounds(void* component, FVector& origin, FVector& extent) {
    void* cdo = R::FindClassDefaultObject(N::KismetSystemLibraryClass);
    auto f = Frame(cdo, N::GetComponentBoundsFn);
    return f.valid() && f.Set<void*>(L"Component", component) && Call(cdo, f) &&
           f.GetRaw(L"Origin", &origin, sizeof(origin)) && f.GetRaw(L"BoxExtent", &extent, sizeof(extent));
}

bool PauseAnims(void* component, bool paused) { return SetFlag(component, L"bPauseAnims", paused); }

bool PreparePose(void* component) {
    return engine::SetAnimTickAlways(component) && engine::SetComponentTickEnabled(component, true) &&
           SetFlag(component, L"bEnableUpdateRateOptimizations", false) && PauseAnims(component, false);
}

bool PrepareStill(void* mesh, void* animation, void* capture) {
    // Stop the single-node player, leaving the mesh free to evaluate the pose offscreen.
    // The caller renders the nested target once after pose evaluation.
    auto play = Frame(mesh, L"PlayAnimation");
    auto stop = Frame(mesh, L"Stop");
    auto seek = Frame(mesh, L"SetPosition");
    return animation && capture && PreparePose(mesh) &&
           play.valid() && play.Set<void*>(L"NewAnimToPlay", animation) && play.Set<bool>(L"bLooping", false) &&
           Call(mesh, play) && stop.valid() && Call(mesh, stop) &&
           seek.valid() && seek.Set<float>(L"InPos", 0.f) && seek.Set<bool>(L"bFireNotifies", false) &&
           Call(mesh, seek) && SetFlag(capture, L"bCaptureEveryFrame", false) &&
           SetFlag(capture, L"bCaptureOnMovement", false);
}

}  // namespace ue_wrap::scene_capture
