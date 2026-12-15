// coop/dev/open_container_drill.h -- every open container's glue, drilled on the rig (flag open_container_drill).
// Dev layer: drives the game through ue_wrap and the drill chat; it changes no shipped path.
//
// HOST: once slot 1's puppet stands, lays one of each open container class in a grid before it, drops a raw patty in
// each, waits for each patty to be glued (the container's own gather), then moves every container 1 m aside. CLIENT:
// after the move, reads each container's copy: its patty's copy attached to it and lying over it. The host says
// `rig: VERDICT open_container`: PASS when every container the host glued is glued on the client. Red:
// open_container_apply_off=1 on the client. Lines tagged [OC-DRILL]. Game thread.

#pragma once

namespace coop::net {
class Session;
}

namespace coop::dev::open_container_drill {

void Tick(coop::net::Session* s);
void OnDisconnect();

}  // namespace coop::dev::open_container_drill
