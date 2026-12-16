// coop/world/flesh_rain_sync.h -- the flesh rain is the host's roll, and it rains on every player.
//
// The day cycle rolls the rain on each machine's own hour pulse (ue_wrap/world/flesh_rain): a client rolled its own
// and saw a rain the others did not, and its clumps were its own. Now a client refuses every rain its own game begins,
// and the host's rain is a state the host sends. HOST: a rain's begin play sends EventCue kCueFleshRain, and for each
// client whose world is ready and who stands beyond 150 m (the rain's reach) of the host and of every client already
// rained on, the host begins a rain whose camera reads answer that client's puppet (coop/creatures/served_player); a
// client within that reach shares the rain over it, never a second one. Its clumps fall about the players under it, born on the host, and reach every peer on the
// clump lane (coop/props/clump_birth). The host hears each of those rains' intro with its own. CLIENT: the cue begins a
// rain with no clumps (its counter emptied), which plays the intro there: the event on, the sounds and the shake. A
// player who joins during a rain gets the intro at its world-ready edge, and a rain of its own unless it stands under
// one already falling. Game thread.

#pragma once

#include <cstdint>

namespace coop::net {
class Session;
struct EventCuePayload;
}  // namespace coop::net

namespace coop::flesh_rain_sync {

inline constexpr uint32_t kCueFleshRain = 159;  // no place: the rain's intro plays at the receiver's own camera

void Install(coop::net::Session* session);
void Tick();
bool OnCue(const coop::net::EventCuePayload& p);
// HOST, a joiner's world-ready edge: the intro, and a rain served it when it stands under none.
void OnPeerWorldReady(int slot);
void OnDisconnect();

// [dev] the rains the host began for clients, the cues a client played, and the client's own rains it refused.
uint32_t DevServed();
uint32_t DevPlayed();
uint32_t DevRefused();

}  // namespace coop::flesh_rain_sync
