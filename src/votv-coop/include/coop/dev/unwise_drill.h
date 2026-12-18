// coop/dev/unwise_drill.h -- the unwise Ariral's varg ending is its thrower's (unwise_drill=1, set on BOTH peers, with
// VOTVCOOP_UNWISE_FEEDER=1 on the host). Dev layer: drives the game through ue_wrap and the drill chat.
//
// HOST: once the client is ready, spawns an unwise Ariral and a varg ahead of itself and runs the Ariral's hit with the
// varg, the throw counted as slot 1's; five seconds after its ending it says what it diverted, silenced and revived.
// CLIENT: five seconds after that, says what it was delivered and revived. The host says `rig: VERDICT unwise` PASS when
// the host's ending was diverted, it was not revived and the Ariral is gone, and the client ran the ending once and was
// revived. Red:
// run_end_deliver_off=1. With unwise_throw=1 the client throws a real varg the host placed at its feet. Lines tagged
// [UNWISE].

#pragma once

namespace coop::net {
class Session;
}

namespace coop::dev::unwise_drill {

void Tick(coop::net::Session* s);
void OnDisconnect();

}  // namespace coop::dev::unwise_drill
