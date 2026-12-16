// coop/dev/doll_drill.h -- a ragdoll's birth, move, drag and end on both peers (doll_drill=1). Dev layer: drives the game
// through ue_wrap and the drill chat; it changes no shipped path.
//
// HOST: once slot 1's puppet stands, makes a bunny doll before it and names it by its key once it has fallen; then moves it
// 3 m and steps on it (its steppedOn, the event the doll lane hears); then waits on the client's drag; then destroys it.
// CLIENT: reads its copy after each host step and says where it stands; at the drag step it grabs its copy (its own
// pickupObject with a hit on it), holds it, lets go (dropGrabObject) and says where it came to rest. The host says
// `rig: VERDICT doll`: PASS when the copy stood within 50 cm of the host's doll at every step, the drag moved the host's,
// and the copy went with the host's end. Red: doll_send_off=1 on both peers (no doll's place crosses). Lines tagged [DOLL].
// Game thread.

#pragma once

namespace coop::net {
class Session;
}

namespace coop::dev::doll_drill {

void Tick(coop::net::Session* s);
void OnDisconnect();

}  // namespace coop::dev::doll_drill
