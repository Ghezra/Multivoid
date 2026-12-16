// ue_wrap/actors/funguy.h -- engine access for the Mushroom Duende (npc_funguy_C): the part of its BeginPlay a client's mirror
// needs, the mirror's own Blueprint graph being refused (coop/creatures/npc_mirror_brain), and the two looks the host's Duende
// sends it (coop/creatures/funguy_sync). Engine-wrapper layer (principle 7): reflected calls, no gameplay, network or coop
// state. Game thread. Implementation: src/ue_wrap/actors/funguy.cpp.

#pragma once

namespace ue_wrap::funguy {

// BeginPlay's presentation, reproduced: the character mesh attached to the `springarm` component (every rule KeepRelative,
// bodies welded, as the graph attaches it). Its timers (the wake roll, the despawn), its radii and its random yaw are not:
// they are the host's Duende's. True when it ran; false, said once, when it did not.
bool ApplyBeginPlayPresentation(void* funguy);

// The wake's look: the anim blueprint's `inground` cleared, as `awake` clears it, so the Duende stands out of the ground.
bool SetAwake(void* funguy);

// The voice: `voicemode` set to `mode` (0 idle, 1 alert, 2 panic) and the Duende's own `setVoice` run, which picks the
// sound for the mode and plays it on its voice component.
bool PlayVoice(void* funguy, int mode);

// The Duende's `voicemode`, or -1.
int VoiceMode(void* funguy);

}  // namespace ue_wrap::funguy
