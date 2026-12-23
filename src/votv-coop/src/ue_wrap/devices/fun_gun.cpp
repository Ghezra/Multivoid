#include "ue_wrap/devices/fun_gun.h"

#include "ue_wrap/core/asset_load.h"
#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/sdk_profile_names.h"
#include "ue_wrap/core/trace.h"
#include "ue_wrap/engine/engine.h"

#include <cmath>
#include <cstring>

namespace ue_wrap::fun_gun {
namespace {

bool ReadView(void* actor, const wchar_t* function, FVector& location, FRotator& rotation) {
    if (!actor) return false;
    namespace R = reflection;
    void* fn = R::FindDispatchFunctionCached(R::ClassOf(actor), function);
    if (!fn || R::FindParamSize(fn, L"OutLocation") != sizeof(location) ||
        R::FindParamSize(fn, L"OutRotation") != sizeof(rotation)) return false;
    ParamFrame frame(fn);
    return Call(actor, frame) && frame.GetRaw(L"OutLocation", &location, sizeof(location)) &&
           frame.GetRaw(L"OutRotation", &rotation, sizeof(rotation));
}

}  // namespace

void* MuzzleComponent(void* gun) {
    if (!gun) return nullptr;
    static reflection::InstanceOffset muzzle{L"muzzle"};
    const int32_t offset = muzzle.Of(gun);
    if (offset < 0) return nullptr;
    void* component = nullptr;
    std::memcpy(&component, static_cast<const uint8_t*>(gun) + offset, sizeof(component));
    return component && reflection::IsLive(component) ? component : nullptr;
}

bool ReadGunView(void* gun, FVector& location, FRotator& rotation) {
    return ReadView(gun, L"getView", location, rotation);
}

bool ReadEyeView(void* actor, FVector& location, FRotator& rotation) {
    return ReadView(actor, L"GetActorEyesViewPoint", location, rotation);
}

bool ReadMuzzleView(void* gun, FVector& location, FRotator& rotation) {
    void* component = MuzzleComponent(gun);
    return component && engine::TryGetComponentLocation(component, location) &&
           engine::TryGetComponentWorldRotation(component, rotation);
}

// Their fire body's cosmetic: eff_kavotiaShoot attached at the muzzle, its beam (emitter 5) to the first static or dynamic
// surface along the aim within 500 m, else the trace's end, as the body draws it (prop_funGun_kavotia / _igetis,
// fireBulletPrimary 14-17).
bool PlayBeam(void* gun, const float origin[3], const float dir[3]) {
    static CachedObjRef s_beam;
    static bool s_beamSaid = false;
    if (!s_beam.Alive()) s_beam.Set(ue_wrap::asset_load::LoadObjectByPath(L"/Game/particles/eff_kavotiaShoot.eff_kavotiaShoot"));
    void* const beam = s_beam.Get();
    if (!beam) {
        if (!s_beamSaid) UE_LOGW("shots: the fun guns' beam asset did not load -- their shots show no beam");
        s_beamSaid = true;
        return false;
    }
    void* comp = MuzzleComponent(gun);
    if (!comp) return false;
    const FVector from{origin[0], origin[1], origin[2]};
    const FVector to{origin[0] + dir[0] * 50000.f, origin[1] + dir[1] * 50000.f, origin[2] + dir[2] * 50000.f};
    ue_wrap::trace::Hit hit{};
    const FVector end = ue_wrap::trace::LineHitStatDyn(gun, from, to, &hit) && hit.blocked ? hit.point : to;
    namespace R = reflection;
    static void* s_statics = nullptr;
    if (!s_statics) s_statics = R::FindClassDefaultObject(ue_wrap::profile::name::GameplayStaticsClass);
    ue_wrap::ParamFrame f(s_statics ? R::FindDispatchFunctionCached(R::ClassOf(s_statics), L"SpawnEmitterAttached") : nullptr);
    if (!f.valid()) return false;
    const FVector none{0.f, 0.f, 0.f}, one{1.f, 1.f, 1.f};
    const FRotator noRot{};
    f.Set<void*>(L"EmitterTemplate", beam);
    f.Set<void*>(L"AttachToComponent", comp);
    f.SetRaw(L"Location", &none, sizeof(none));
    f.SetRaw(L"Rotation", &noRot, sizeof(noRot));
    f.SetRaw(L"Scale", &one, sizeof(one));
    f.Set<uint8_t>(L"LocationType", 0);
    f.Set<bool>(L"bAutoDestroy", true);
    f.Set<uint8_t>(L"PoolingMethod", 0);
    f.Set<bool>(L"bAutoActivate", true);
    if (!ue_wrap::Call(s_statics, f)) return false;
    void* const psc = f.Get<void*>(L"ReturnValue");
    ue_wrap::ParamFrame t(psc ? R::FindDispatchFunctionCached(R::ClassOf(psc), L"SetBeamTargetPoint") : nullptr);
    const bool ok = t.valid() && t.Set<int32_t>(L"EmitterIndex", 5) && t.SetRaw(L"NewTargetPoint", &end, sizeof(end)) &&
                    t.Set<int32_t>(L"TargetIndex", 0) && ue_wrap::Call(psc, t);
    static uint32_t s_drawn = 0;
    if (ok && ++s_drawn <= 3)
        UE_LOGI("shots: a fun gun's beam drawn to (%.0f,%.0f,%.0f), %.0f cm (#%u)", end.X, end.Y, end.Z,
                std::sqrt((end.X - from.X) * (end.X - from.X) + (end.Y - from.Y) * (end.Y - from.Y) + (end.Z - from.Z) * (end.Z - from.Z)),
                s_drawn);
    return ok;
}

}  // namespace ue_wrap::fun_gun
