// coop/props/vacuum_pull.h -- a guest's vacuum pulls copies that are held at rest.
//
// prop_vacuum_C's tick (it ticks only while it runs) writes a velocity to every prop in its sphere about the camera, by how near
// it lies to the aim; prop_vacuum2_C's suck pushes every one in its sphere. A client's resting copies are held by their axis lock
// or parked (coop/props/prop_rest_park), and neither a velocity nor a force moves those, so a guest's vacuum took nothing that
// lay still. Ahead of each of the two bodies the copies it reaches are given their physics; the pull is then the game's, its
// claim body_push's, and what is left lying is held again at the host's rest. CLIENT, game thread.

#pragma once

namespace coop::vacuum_pull {

void Install();   // the two watches, once

}  // namespace coop::vacuum_pull
