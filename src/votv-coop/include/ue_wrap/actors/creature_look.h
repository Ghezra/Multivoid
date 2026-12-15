// ue_wrap/actors/creature_look.h -- the presentation a creature's BeginPlay sets up, for a client's mirror whose BeginPlay is
// refused (coop/world/spawn_authority: those BeginPlays also start the creature's own decisions). Each Apply reproduces the
// look and the sound only: never a move, a target or a spawn. Engine-wrapper layer (principle 7): reflected calls, no
// gameplay, network or coop state. Game thread. Implementation: src/ue_wrap/actors/creature_look.cpp.

#pragma once

namespace ue_wrap::creature_look {

// grayTest_C: the character mesh attached to the `SpringArm` (every rule KeepRelative, bodies welded, as the graph
// attaches it) and the Gray's own `sound` event run once. That event activates the `Audio` hum and arms its own 5-10 s
// timer to run again, so the hum keeps its cadence on this machine, as each machine's Gray hums for its own listener.
// Its wander, its team gather and its camera loop are not reproduced. True when every step ran; false, said once per
// step, when one did not.
bool ApplyGray(void* gray);

// tentacleBall_C: the mesh attached to the `SpringArm` as above, `anim` set to the mesh's animation instance when it is
// the ball's AnimBP (the stare timeline writes through it), and the ball's own `goTalk` run once, which arms its 15-30 s
// chatter timer on this machine. Its `loop` ambience starts on its own (the component auto-activates); its move, its
// buddies and its speed are not reproduced. True when every step ran; false, said once per step, when one did not.
bool ApplyTentacleBall(void* ball);

// [dev], for the drills: is the mesh attached to the SpringArm, and is the audio component in the property `audio`
// playing now?
bool MeshOnArm(void* character);
bool AudioPlaying(void* actor, const wchar_t* audio);

}  // namespace ue_wrap::creature_look
