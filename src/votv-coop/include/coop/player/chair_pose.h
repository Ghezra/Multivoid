// coop/player/chair_pose.h -- the seat pose of a puppet whose source sits on a chair no seat owner holds here (a chair with
// no element id, a copy not bound yet). coop/player/puppet_seat poses the others. Game thread.

#pragma once

#include "ue_wrap/core/types.h"

namespace coop::chair_pose {

// On a chair the source sits at the seat, its capsule there, so the stream's pose is the seat's and the AnimBP's seat pose
// (the ATV's, which a kerfur rides in) shows it, applied on the seated bit's edges; a seat owner sets the pose itself.
// True while the puppet sits on a chair by its own bit.
bool Apply(void* actor, bool seatOwned, bool seatedBit);

// The puppet's AnimBP no longer holds the seat pose (its actor is destroyed, or a ragdoll's restore stood it up).
void Forget(void* actor);

// Where such a body is drawn: the seat pose draws it 145 cm above its actor and its hips 80 cm behind, as the ATV's seat
// does (ue_wrap/devices/atv_passenger_seat), so the actor goes that far below and ahead of `at`.
ue_wrap::FVector BodyAt(ue_wrap::FVector at, float yawDeg);

}  // namespace coop::chair_pose
