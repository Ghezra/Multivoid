// coop/dev/camera_lane_drill.h -- [dev] the camera lanes' drill (`[dev] camera_lane_drill=aim|tv|far|join` on every peer):
// a camera's aim and a TV's camera are the host's (coop/interactables/camera_aim_sync, camera_screen_sync). The arms and the
// reds are told in the row camera_lane_drill's text. The host says the verdict; a bound only says INVALID. Game thread.

#pragma once

namespace coop::net { class Session; }

namespace coop::dev::camera_lane_drill {

// Every pump tick on every peer: the arm's steps for this peer's part (a latched read when off).
void Tick(coop::net::Session* session);
// The session ended: the walk cancelled, the steps start over.
void OnDisconnect();

}  // namespace coop::dev::camera_lane_drill
