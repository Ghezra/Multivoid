// coop/creatures/furfur_haunt.h -- each Furfur haunts one player, and only that player sees it.
//
// The Furfur (wendussy_C) runs on the host; its graph reads "the player" through player 0's camera (where it may
// stand, whether it is seen, where its totem goes). HOST: each one haunts a chosen player -- a wend skull's ten the
// player nearest the skull when it burned, the natural one a random player each time it hides -- and its camera reads
// answer that player's body (coop/creatures/served_player). A Furfur haunting a client is hidden on the host's own
// screen (its mesh, audio and radar point); its showing and its vanishing go to that client alone (FurfurState),
// whose copy shows and fades. CLIENT: no copy's own `move` or `appear` runs: a copy shows only when the host says so.
// What it leaves in the world (bones, totems) is the host's and crosses to all. Network logic only. Game thread.

#pragma once

#include <cstdint>

namespace coop::net {
class Session;
struct FurfurStatePayload;
}  // namespace coop::net

namespace coop::furfur_haunt {

void Install(coop::net::Session* session);

// HOST, per frame: choose and keep each Furfur's player.
void Tick();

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

// [dev] the drill's read: showings sent and vanishings sent (host); showings and fades run (client).
struct DevCounts {
    uint32_t showsSent = 0;
    uint32_t hidesSent = 0;
    uint32_t shown = 0;
    uint32_t faded = 0;
    uint32_t moves = 0;  // host: its `move` runs, each a try at a place
};
DevCounts DevRead();

void OnDisconnect();

}  // namespace coop::furfur_haunt
