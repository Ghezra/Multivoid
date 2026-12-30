// coop/dev/rdrone_light_drill.h -- [dev] the remote drone's light is one light for every player (VOTVCOOP_RDRONE_LIGHT_DRILL=1
// on both; one client).
//
// The HOST stands a remote drone by the client and names it. The CLIENT turns its light on as the laptop's button does
// (ALight); the host's drone must show it. The host then turns it off the same way, and the client's copy must show that.
// `rig: VERDICT rdrone_light PASS` from the host on both, FAIL when either did not cross, INVALID when the scene could not be
// made. Red: rdrone_light_red (client).

#pragma once

namespace coop::net { class Session; }

namespace coop::dev::rdrone_light_drill {

// Per frame. A latched read when the drill is off. Game thread.
void Tick(coop::net::Session* session);

// A session's end: the steps start afresh.
void OnDisconnect();

}  // namespace coop::dev::rdrone_light_drill
