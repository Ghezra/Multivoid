// coop/world/evil_ending_sync.h -- the Evil's ending (theEvil_C) is every player's, and its evil is erased once all of
// them have lived it.
//
// The decode of the "evil" signal spawns theEvil_C on the host alone (coop/interactables/comp_sync). When its time runs
// out it asks checkForEvil whether any drive, drive box or saved signal still holds "evil"; if one does (or its `force`
// is set) it ends the run: the ending's achievement, the meta save, its evil screen, white noise and the CONVERTED game
// over, and the Actor stays. In a session no ending closes the run: each player is revived at the KPP gate
// (coop/player/death_revive), and the evil it left would stay on every drive. HOST: checkForEvil's yes begins the ending:
// every client whose world is up is told to play it (EvilEnding, op Play) and the host waits for each of them and for
// itself to be revived (EvilEndDone). CLIENT: its own theEvil_C never judges (its tick is refused); told to play, it
// runs its copy's own ending (or a copy it makes), is revived, and says done. Once every player has finished, every
// peer erases the evil (op Erase): the "evil" rows of its drives, drive boxes, racks and saved signals are blanked, as
// the game's drive eraser blanks a drive, and the host's theEvil_C is destroyed, so a later evil signal can begin it
// again. A player who leaves mid-ending is no longer waited for. Red: evil_erase_off (nothing is erased).

#pragma once

#include <cstdint>

namespace coop::net { class Session; }

namespace coop::evil_ending_sync {

void Install(coop::net::Session* session);
// The host's word, on a client: op Play or Erase.
void OnEnding(uint8_t op);
// A client's word, on the host: slot `slot` has finished the ending.
void OnDone(int slot);
// This peer's player was revived (coop/player/death_revive); during the ending, that is its end.
void OnRevived();
void OnPeerLeftSlot(int slot);
void OnDisconnect();

struct Counts {
    uint32_t begun = 0;      // HOST: endings begun
    uint32_t played = 0;     // CLIENT: the host's ending played here
    uint32_t finished = 0;   // EITHER: this peer's player finished an ending (revived)
    uint32_t doneHeard = 0;  // HOST: clients' EvilEndDone heard
    uint32_t erasures = 0;   // EITHER: erasures run here
    uint32_t rowsErased = 0; // EITHER: "evil" rows blanked here
    uint32_t evilsGone = 0;  // EITHER: theEvil_C actors destroyed here
};
Counts Read();
// The "evil" rows this peer's drives, drive boxes, racks and saved signals hold now. Game thread.
int CountEvilRows();

}  // namespace coop::evil_ending_sync
