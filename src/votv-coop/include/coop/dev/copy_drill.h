// coop/dev/copy_drill.h -- a group of prop classes laid and moved by the host, each copy checked on a client
// (copy_drill=a|b|c). Dev layer: drives the game through ue_wrap and the drill chat; it changes no shipped path.
//
// HOST: once slot 1's puppet stands, lays one of each class of the group in a grid before it, lets them land, then
// moves each 1 m aside and names them by element id. CLIENT: after the move, reads each copy: its class and its pose.
// The host says `rig: VERDICT copy-<group>`: PASS when every class the host laid has a copy of that class on the
// client where the host's stands, and at least half of them moved. Red: copy_drill_red=1 on the host (none moved).
// Lines tagged [COPY-DRILL]. Game thread.

#pragma once

namespace coop::net {
class Session;
}

namespace coop::dev::copy_drill {

void Tick(coop::net::Session* s);
void OnDisconnect();

}  // namespace coop::dev::copy_drill
