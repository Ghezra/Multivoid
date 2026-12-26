// coop/dev/dead_body_drill.h -- [dev] a player who dies lies on every other screen and stands again once it wakes.
// Row dead_body_drill = off|green|red, the same value on every peer; dead_body_viewers says how many other players the
// run has.
//   SLOT 1, who dies: once its revive can answer a death (world settled, the arm ready, the spawn protection over) it
//           says READY; at the host's DIE it takes the game's own lethal hit, once; revived, and by its own flags neither
//           fallen nor dead, it says STANDING.
//   THE HOST says DIE when slot 1 is ready and the viewers are in the world past their join, passes STANDING on, and says
//           the one verdict once every viewer has answered.
//   A VIEWER (the host and each other client) reads slot 1's body as it is shown here. While slot 1 is dead the fall
//           must be displayed with the head under the height the body's middle stood at, before slot 1 is alive again;
//           after STANDING, 60 ticks from the first pose that reads slot 1 alive, the fall must be over and the head at
//           least 30 cm over the middle.
// "rig: VERDICT dead-body PASS|FAIL|INVALID"; any viewer's FAIL is said at once. Every verdict is decided by an event; a
// bound of 90 s on a wait only says INVALID. Red: dead_body_drill=red (the dying peer's ragdoll bit leaves a death out),
// so the body stands and the run must FAIL at the revive.

#pragma once

namespace coop::net { class Session; }

namespace coop::dev::dead_body_drill {

// Game thread, once per pump tick; a single latched read when off.
void Tick(coop::net::Session* session);

// Back to the first step.
void OnDisconnect();

// [dev red] True when the ragdoll bit of a dead player's pose is to be left out. False unless dead_body_drill=red.
bool BitLeavesOutTheDead(bool dead);

}  // namespace coop::dev::dead_body_drill
