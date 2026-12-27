// coop/creatures/furfur_sight.h -- a client's sighting of the Furfur makes it vanish, as the host's does.
//
// The Furfur (wendussy_C) runs on the host; the client it haunts holds a copy the host shows (coop/creatures/
// furfur_haunt), whose own sight test (`sens`) reads the client's camera and, once it is spotted there, runs
// `disappear`. That body drops the shared world's bones, totem and dreamer, so a client may not run it. CLIENT: the
// body is refused; the copy fades as the game fades it (its `vis` run back, then hidden), this player's next nightmare
// is the Furfur's dream when it was on screen (the game's own wendigoDreamer reads only the local camera), and the
// host is told where it stood (FurfurSeen). HOST, the sender's body in reach: its own shown Furfur at that place runs
// its `disappear`, whose bones and totem cross; with none there, the two bones and a totem drop there. One
// `disappear` per showing: a second, while it fades or is away, is refused. Network logic only. Game thread.

#pragma once

#include <cstdint>

namespace coop::net {
class Session;
struct FurfurSeenPayload;
}  // namespace coop::net

namespace coop::furfur_sight {

void Install(coop::net::Session* session);

// Per frame: the refusals' tally, no more.
void Tick();

// HOST: the Furfur's `appear` ran (coop/creatures/furfur_haunt watches it): a new showing, ready for its own `disappear`.
void OnHostAppear(void* furfur);

// HOST: a client saw the Furfur at the payload's place.
void OnSeen(const coop::net::FurfurSeenPayload& p, uint8_t senderSlot);

// CLIENT, at its nightmare's begin (coop/player/nightmare_roll): dream_wend_C when this player saw the Furfur and is
// still within 50 m of where it stood, as the game's wendigoDreamer test reads; null otherwise.
void* TakeDream();

// CLIENT: this player saw the Furfur at that place (coop/creatures/furfur_haunt, the host's word of its vanishing).
void NoteSeen(float x, float y, float z);

// [dev] the drill's read: sightings sent (client); vanishes run, bones and totems dropped and refused (host).
struct DevCounts {
    uint32_t sent = 0;
    uint32_t vanished = 0;
    uint32_t boned = 0;
    uint32_t totems = 0;
    uint32_t refused = 0;
};
DevCounts DevRead();

// [dev] HOST: while held, the host's Furfur ignores its own sight test; only a client's sighting vanishes it.
void DevHoldOwnSight(bool held);

void OnDisconnect();

}  // namespace coop::furfur_sight
