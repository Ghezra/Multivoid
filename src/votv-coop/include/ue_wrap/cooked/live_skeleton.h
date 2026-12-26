// ue_wrap/cooked/live_skeleton.h -- the bones of a live skinned component read into the form the package writer
// (ue_wrap/cooked/skeletal_mesh_package.h) takes, through the engine's own bone functions.
//
// It reads the pose the component STANDS IN, not the mesh's reference pose: a caller that wants the reference pose gives
// a component with no anim class, which stands in it. A component in an animated pose reads that pose.
//
// The functions are looked up once and kept. Game thread only (the calls go through ProcessEvent).

#pragma once

#include "ue_wrap/cooked/skeletal_mesh_data.h"

namespace ue_wrap::live_skeleton {

// Every bone of `skinnedMeshComponent` (a USkinnedMeshComponent) in index order: its name, the index of its parent (which
// stands before it; -1 for the first bone only) and its rotation, place and scale in the parent bone's space. The first
// bone's are in the component's own space. False, `out` empty, when the component is null, a function or a call is
// missing, a bone's parent does not stand before it, a name repeats or is not ASCII, or a number is not finite.
bool ReadSkeleton(void* skinnedMeshComponent, skeletal_mesh_package::SkeletonData& out);

}  // namespace ue_wrap::live_skeleton
