// coop/creatures/furfur_haunt.h -- each Furfur haunts one player, and only that player sees it.
//
// The Furfur (wendussy_C) runs on the host; its graph reads "the player" through player 0's camera (where it may
// stand, whether it is seen, where its totem goes). HOST: each one haunts a chosen player, and its camera reads answer
// that player's body (coop/creatures/served_player). A wend skull's ten haunt its burner: the client whose light the
// host ran on it, the player whose press started the microwave it burned in, or the player who last held or dragged
// it (who put it in the fire); the nearest player when none is known. The natural one haunts a random player, chosen
// again at its first try at a place after it hides, and at once when its player leaves. A Furfur haunting a client is
// hidden on the host's screen (its mesh, audio and radar point); its showing and vanishing go to that client alone (FurfurState), whose copy shows and fades. CLIENT: no
// copy's own `move` or `appear` runs. What it leaves (bones, totems) is the host's and crosses to all. Game thread.

#pragma once

#include <cstdint>

namespace coop::net {
class Session;
struct FurfurStatePayload;
}  // namespace coop::net

namespace coop::furfur_haunt {

void Install(coop::net::Session* session);

// Per frame: the births of the Furfurs and skulls. HOST: each new Furfur's player; who handles a standing skull.
void Tick();

// HOST: a player left: each Furfur haunting it is given another at once, shown or not.
void OnPeerGone(uint8_t slot);

// HOST: `furfur` runs its `disappear` (coop/creatures/furfur_sight's watch): the player it haunts is told.
void OnHostDisappear(void* furfur);

// CLIENT: the host's word on a Furfur that haunts this player.
void OnState(const coop::net::FurfurStatePayload& p);

// CLIENT: this player's own sighting faded `copy`; the host's word of its vanishing fades it no more.
void NoteFaded(void* copy);

// The slot `furfur` haunts (0 the host, also for none).
uint8_t HauntedSlot(void* furfur);

// [dev] HOST: `furfur` haunts `slot` from now on, as a skull's would.
void DevHaunt(void* furfur, uint8_t slot);

// [dev] HOST: the slot that last held or dragged `skull`, or 0xFF.
uint8_t DevHandler(void* skull);

// [dev] the drill's read: showings sent and vanishings sent (host); showings and fades run (client).
struct DevCounts {
    uint32_t showsSent = 0;
    uint32_t hidesSent = 0;
    uint32_t shown = 0;
    uint32_t faded = 0;
    uint32_t moves = 0;  // host: its `move` runs, each a try at a place
};
DevCounts DevRead();

// [dev] HOST: the players a Furfur may be given now, by slot bit.
uint64_t DevTargets();

void OnDisconnect();

}  // namespace coop::furfur_haunt
