#pragma once
#include "ue_wrap/core/types.h"

namespace ue_wrap::mesh_instances {

void* Component(void* actor, const wchar_t* name);
int Count(void* component);
bool Read(void* component, int index, FTransform& out);
bool Add(void* component, const FTransform& world);

}  // namespace ue_wrap::mesh_instances
