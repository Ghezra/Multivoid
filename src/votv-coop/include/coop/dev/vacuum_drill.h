// coop/dev/vacuum_drill.h -- [dev] a guest's vacuum takes what it pulls in (coop/props/prop_act_host's fit).
// vacuum_drill=run is one launch of a host and two guests (slot 1 vacuums, slot 2 asks for the same thing while it is
// pulled, then slot 1 leaves mid-pull and slot 2 takes what is left); vacuum_drill=alone is a host with no guest. The host
// says `rig: VERDICT vacuum PASS|FAIL|INVALID`, an answer of the judge or the death of a thing deciding it, and a bound
// only INVALID. Red arms (the host): prop_act_parked_off, prop_act_any_row. Lines tagged [VACUUM-DRILL]. Dev layer.
#pragma once

namespace coop::net { class Session; }

namespace coop::dev::vacuum_drill {

// Advances this peer's steps; a latched read when off. Game thread.
void Tick(coop::net::Session* s);

// The session ended: the drill starts over.
void OnDisconnect();

}  // namespace coop::dev::vacuum_drill
