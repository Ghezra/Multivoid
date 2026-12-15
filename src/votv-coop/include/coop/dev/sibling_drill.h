// coop/dev/sibling_drill.h -- one-class lanes drilled on the rig (sibling_drill=<arm>).
// Dev layer: drives the game through ue_wrap and the drill chat; it changes no shipped path.
//
// HOST: once slot 1's puppet stands, lays the arm's prop before it and names its element id. CLIENT: finds its copy by
// that id, does the arm's act on it, and after a settle reads the arm's state. The host says
// `rig: VERDICT sibling-<arm>`, judging the client's read against its own. Arms (each with its red, beside the arm
// table in the .cpp): kerfur_col, mushroom7, coal_s, floppy, tripod, pin. Lines tagged [SIBLING]. Game thread.

#pragma once

namespace coop::net {
class Session;
}

namespace coop::dev::sibling_drill {

void Tick(coop::net::Session* s);
void OnDisconnect();

}  // namespace coop::dev::sibling_drill
