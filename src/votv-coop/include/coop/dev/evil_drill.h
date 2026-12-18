// coop/dev/evil_drill.h -- the Evil's ending is every player's, and its evil is erased after (evil_drill=1, set on BOTH
// peers). Dev layer: drives the game through ue_wrap and the drill chat; it changes no shipped path.
//
// HOST: once the client is ready, spawns a drive two metres ahead with the "evil" signal on it and spawns theEvil_C
// with two seconds left, then waits for coop/world/evil_ending_sync to begin the ending and, once every player has
// finished it, to erase. CLIENT: says ready, and after the host's erase says how often it played and finished the
// ending and what evil it still holds. The host says `rig: VERDICT evil` PASS when the client played and finished it
// and neither peer holds an evil row or an Evil. With evil_three=1 slot 2 is waited for and judged too. Red:
// evil_erase_off=1. Lines tagged [EVIL].

#pragma once

namespace coop::net {
class Session;
}

namespace coop::dev::evil_drill {

void Tick(coop::net::Session* s);
void OnDisconnect();

}  // namespace coop::dev::evil_drill
