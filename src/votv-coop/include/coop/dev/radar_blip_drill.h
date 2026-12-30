// coop/dev/radar_blip_drill.h -- [dev] the lantern prank's radar blips are the host's, and end for whoever comes near
// (`[dev] radar_blip_drill` on every peer; VOTVCOOP_RADAR_BLIP_DRILL).
//
// The HOST, over 100 m away, fires the prank (arirBuster) and names one blip (fakeRadarWalker_C) by its element. SLOT 1 holds
// its copy, sees it take the host's next hop, holds no blip of its own, then stands by it: the host's must end within its own
// 5 s check, and the copy with it. `rig: VERDICT radar_blip PASS` from the host on all of it, FAIL where one did not hold,
// INVALID when the scene could not be made. Reds (host): week3_red=blip_local, week3_red=blip_host_near.

#pragma once

namespace coop::net { class Session; }

namespace coop::dev::radar_blip_drill {

// Per frame. A latched read when the drill is off. Game thread.
void Tick(coop::net::Session* session);

// A session's end: the steps start afresh.
void OnDisconnect();

}  // namespace coop::dev::radar_blip_drill
