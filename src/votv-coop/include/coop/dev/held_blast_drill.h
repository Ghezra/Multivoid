// coop/dev/held_blast_drill.h -- [dev] a blast or a trip that a client's own prop makes is the host's to make, or
// that client's alone.
//
// A client's blast of a shared prop or its own held item is asked of the host (coop/world/explosion_sync); a trip to a
// sub-level is refused in a session (coop/player/run_end_travel) and its black screen cleared. held_blast_drill=<arm>
// on BOTH peers runs one such use on the client, once the host has counted; the host says `rig: VERDICT held-blast`.
// Arms: soap and poop (the soap and poop grenade launcher's fire bodies in the client's hand: a 3 s grenade), glasses
// (the night glasses' right use in its hand), fork (the host's fork, its client copy meeting a powered socket): PASS
// when the host made one blast, the client applied it and no grenade stayed. biotoilet and shake (the host's prop; the
// client's copy runs the biotoilet's use or the shake's audio end, each a trip): PASS when the client's trip was
// refused, no black screen stayed and the host refused none. Reds: prop_blast_ask_off=1 with fork,
// sub_level_refuse_off=1 with biotoilet. A bound only says INVALID.

#pragma once

namespace coop::net { class Session; }

namespace coop::dev::held_blast_drill {

// Advances this peer's steps; a latched read when off. Game thread.
void Tick(coop::net::Session* s);

// The session ended: the drill starts over.
void OnDisconnect();

}  // namespace coop::dev::held_blast_drill
