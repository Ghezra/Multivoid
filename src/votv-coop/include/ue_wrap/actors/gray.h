// ue_wrap/actors/gray.h -- engine access for the Grays (grayTest_C): the part of its BeginPlay a client's mirror needs,
// that BeginPlay being refused on a client (coop/world/spawn_authority). Engine-wrapper layer (principle 7): reflected
// calls, no gameplay, network or coop state. Game thread. Implementation: src/ue_wrap/actors/gray.cpp.

#pragma once

namespace ue_wrap::gray {

// BeginPlay's presentation, reproduced: the character mesh attached to the `SpringArm` (every rule KeepRelative, bodies
// welded, as the graph attaches it) and the Gray's own `sound` event run once. That event activates the `Audio` hum and
// arms its own 5-10 s timer to run again, so the hum keeps its cadence on this machine, as each machine's Gray hums for
// its own listener. Its wander, its team gather and its camera loop are not: they are the host's Gray's. True when
// both ran; false, said once, when a step did not.
bool ApplyBeginPlayPresentation(void* gray);

// [dev], for the drill: is the mesh attached to the SpringArm, and is the Audio playing now?
bool MeshOnArm(void* gray);
bool HumPlaying(void* gray);

}  // namespace ue_wrap::gray
