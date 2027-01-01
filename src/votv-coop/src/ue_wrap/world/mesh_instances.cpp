// Instance transforms in world coordinates, independent of the owning actor's pivot.
#include "ue_wrap/world/mesh_instances.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/reflection_props.h"

namespace ue_wrap::mesh_instances {
namespace R = reflection;

void* Component(void* actor, const wchar_t* name) {
    const int off = actor ? R::FindPropertyOffset(R::ClassOf(actor), name) : -1;
    void* c = off >= 0 ? *reinterpret_cast<void**>(static_cast<uint8_t*>(actor) + off) : nullptr;
    return c && R::IsLive(c) ? c : nullptr;
}

int Count(void* c) {
    ParamFrame pf(c ? R::FindDispatchFunctionCached(R::ClassOf(c), L"GetInstanceCount") : nullptr);
    return pf.valid() && Call(c, pf) ? pf.Get<int32_t>(L"ReturnValue") : -1;
}

bool Read(void* c, int index, FTransform& out) {
    ParamFrame pf(c ? R::FindDispatchFunctionCached(R::ClassOf(c), L"GetInstanceTransform") : nullptr);
    if (!pf.valid() || !pf.Set<int32_t>(L"InstanceIndex", index) || !pf.Set<bool>(L"bWorldSpace", true) ||
        !Call(c, pf) || !pf.Get<bool>(L"ReturnValue")) return false;
    return pf.GetRaw(L"OutInstanceTransform", &out, sizeof(out));
}

bool Add(void* c, const FTransform& world) {
    ParamFrame pf(c ? R::FindDispatchFunctionCached(R::ClassOf(c), L"AddInstanceWorldSpace") : nullptr);
    return pf.valid() && pf.Set<FTransform>(L"WorldTransform", world) && Call(c, pf) &&
           pf.Get<int32_t>(L"ReturnValue") >= 0;
}

}  // namespace ue_wrap::mesh_instances
