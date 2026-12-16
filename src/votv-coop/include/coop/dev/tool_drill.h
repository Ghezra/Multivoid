// coop/dev/tool_drill.h -- a plant tool in a client's hand used on a plant the host planted (tool_drill=fertilizer|poog|
// growinator). Dev layer: drives the game through ue_wrap and the drill chat; it changes no shipped path.
//
// HOST: once slot 1's puppet stands, plants a bush before it, sets its fertilizer, growth and water to known values and
// names it by its save key. CLIENT: once its copy of that plant is there, takes the arm's tool into the hand and uses it on
// the copy (the growinator's `fired` with a hit on it), then reads its copy. The host says `rig: VERDICT tool-<arm>`: PASS
// when the host's plant took the tool's change and the client's copy holds the host's values. Red: plant_edit_send_off=1
// on the client (its change stays unsent). Lines tagged [TOOL]. Game thread.

#pragma once

namespace coop::net {
class Session;
}

namespace coop::dev::tool_drill {

void Tick(coop::net::Session* s);
void OnDisconnect();

}  // namespace coop::dev::tool_drill
