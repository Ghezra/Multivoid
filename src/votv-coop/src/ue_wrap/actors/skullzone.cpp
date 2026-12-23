// ue_wrap/actors/skullzone.cpp -- see ue_wrap/actors/skullzone.h.

#include "ue_wrap/core/object_index.h"
#include "ue_wrap/actors/skullzone.h"

#include "ue_wrap/core/call.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"

#include <cstdint>

namespace ue_wrap::skullzone {
namespace {

namespace R = reflection;

bool CallNoArgs(void* zone, const wchar_t* fn) {
    if (!zone || !R::IsLive(zone)) return false;
    ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(zone), fn));
    return f.valid() && Call(zone, f);
}

}  // namespace

void* Find() {
    for (void* o : ue_wrap::object_index::InstancesOf(L"skullzone_C"))
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) return o;
    return nullptr;
}

bool IsActive(void* zone) {
    int32_t off = -1;
    uint8_t mask = 0;
    if (!zone || !R::FindBoolProperty(R::ClassOf(zone), L"active", off, mask) || off < 0) return false;
    return (static_cast<const uint8_t*>(zone)[off] & mask) != 0;
}

bool CallActivate(void* zone) { return CallNoArgs(zone, L"Activate"); }
bool CallBhole(void* zone) { return CallNoArgs(zone, L"bhole"); }

}  // namespace ue_wrap::skullzone
