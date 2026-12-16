// coop/world/sleep_events.h -- the eventer's sleep events reach whichever player they find first.
//
// The eventer runs on the host, so its three sleep events answered the host's player only: bedEvent (bedEvent_C) moves
// the slept-in bed to the event and the player beside it on the next wake; treehouseSleep (event_arirTreehouseSleep_C)
// sends the player to the treehouse pillow on the next wake; dreambase (dreamer_dreambase_C) waits in the gamemode's
// `dreamers` so the next nightmare is its dream. HOST: the first player to wake takes a wake event; a client's wake (the
// sleep lane's rest edge) moves its nearest bed, orders it to the event's place (teleport_client) and ends the event.
// The dreamer's presence crosses (DreamerState): a client's nightmare (nightmare_roll) dreams it and claims it
// (DreamerClaim), and the host ends its dreamer. Network logic only; the engine through ue_wrap.

#pragma once

#include <cstdint>

namespace coop::net {
class Session;
}  // namespace coop::net

namespace coop::sleep_events {

void Install(coop::net::Session* session);

// HOST, per frame: once a second, the dreamer's presence read from the gamemode and sent on a change, and to each
// slot that has become world-ready since. Game thread.
void Tick();

// CLIENT: the host's dreamer state. Game thread.
void OnDreamerState(bool waiting);

// HOST: a client's nightmare took the dream: the host's first dreamer ends. Taken only from a slot the host holds
// asleep (sleep_sync's rest edge), once a rest; a refusal is counted in the lane's RefusalTally. Game thread.
void OnDreamerClaim(uint8_t senderSlot);

// CLIENT, at its nightmare's begin (coop/player/nightmare_roll): the dream class a waiting dreamer holds, claimed of the
// host, or null when none waits (the game then picks the dream). Game thread.
void* TakeWaitingDream();

// [dev] the sleep drill's read: wake events this host ran for a client, dreams claimed (client) and claims taken (host).
struct DevCounts {
    uint32_t wakeEventsRun = 0;
    uint32_t dreamsTaken = 0;
    uint32_t claimsTaken = 0;
};
DevCounts DevRead();

// HOST, a joiner's world-ready edge (fork_subsystems::ConnectReplayForSlot): the waiting dreamer, to that slot.
void QueueConnectBroadcastForSlot(int slot);
void OnDisconnect();

}  // namespace coop::sleep_events
