// ue_wrap/actors/rufus.h -- engine access for a goose plush's Rufus (rufus_C): the part of its BeginPlay a client's mirror
// needs, the mirror's own Blueprint graph being refused (coop/creatures/npc_mirror_brain). Engine-wrapper layer (principle 7):
// reflected calls, no gameplay, network or coop state. Game thread. Implementation: src/ue_wrap/actors/rufus.cpp.

#pragma once

namespace ue_wrap::rufus {

// BeginPlay's presentation, reproduced: the character mesh attached to the `springArm` component (every rule KeepRelative,
// bodies welded, as the graph attaches it) and its `audio` loop activated. Its walk, its grab poll, its screen overlay and its
// setEvent are not: the walk and the grab are the host's Rufus's, and the overlay is the host's view of it. True when both
// ran; false, said once, when a step did not.
bool ApplyBeginPlayPresentation(void* rufus);

}  // namespace ue_wrap::rufus
