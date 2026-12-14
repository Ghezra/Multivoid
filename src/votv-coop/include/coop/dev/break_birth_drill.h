// coop/dev/break_birth_drill.h -- [dev] what a client's break of a shared prop makes is the host's (coop/props/verb_birth).
// break_birth_drill=barrel on BOTH peers: once the client says it is ready, the host spawns a rad barrel 3 m before it and
// says so. The client runs its copy's `broken`, as its last hit does, and once the shards it made there rest it says how
// many it made and how many drop intents it sent (prop_drop_intent's counter; the line rides the lane behind them). The
// host has by then counted the shard births it accepted from slot 1 (SubscribeBirthAccepted): PASS when it accepted as
// many as the client made, at least one, FAIL when it accepted fewer. The host alone says `rig: VERDICT break-birth`; a
// bound only says INVALID. The red: verb_birth_off=1 on the client leaves the lane's watches out, so its shards stay its own.
// Every mode also lists the bunkhouse doors each peer holds (where, and whether a shared prop), for the door arm's staging.

#pragma once

namespace coop::net { class Session; }

namespace coop::dev::break_birth_drill {

// Advances this peer's steps; a latched read when off. Game thread.
void Tick(coop::net::Session* s);

// The session ended: the drill starts over.
void OnDisconnect();

}  // namespace coop::dev::break_birth_drill
