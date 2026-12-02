// coop/world/easter_sync.h -- a client's Easter egg given to the ominous bunny, given on the host's.
//
// The Easter zone's animation mints the ominous bunny (ominousBunny_C) on the host, a world-actor mirror on a client
// whose own spawns are refused (coop/world/spawn_authority: its eggs, its thrown items, its explosion and the angry
// bunny its end mints). Its eggs (prop_easteregg_bunnyOwn_C) are the host's props. The bunny takes an egg only if it is
// one of its own eggs, so a client's give (playerUsedOn with an egg in the hand) is cancelled on its copy and asked of
// the host with both element ids (EasterEggGive), and the host runs it with the asker's body and the host's egg; the
// egg's end crosses as a prop's. CLIENT and HOST. Game thread.

#pragma once

#include <cstdint>

namespace coop::net {
class Session;
struct EasterEggGivePayload;
}  // namespace coop::net

namespace coop::easter_sync {

void Install(coop::net::Session* session);
void Tick();
void OnGive(const coop::net::EasterEggGivePayload& p, int senderSlot);   // HOST
void OnDisconnect();

}  // namespace coop::easter_sync
