// coop/world/bed_fire.h -- a fire a client's cigarette starts in the bed is the host's.
//
// cig_C's first tick, while its player sleeps, wakes the player on a 4% roll and starts a fire_C on the gamemode's bed,
// its fuel 15 and its box the bed's bounds and a margin (cig_C's bytecode). The fire burns the shared world, so it is the
// host's: the host's own cigarette's fire crosses through the world-actor catch (coop/creatures/npc_world_enum, cig_C a
// source), and a client's is ended at its birth there and asked of the host here, with the place, fuel and box the
// client's cigarette gave it. The host checks the asker's body is near and starts the same fire, which crosses to every
// peer, the asker included. Network logic only; the engine through ue_wrap.

#pragma once

#include <cstdint>

namespace coop::net {
struct FireAskPayload;
}  // namespace coop::net

namespace coop::bed_fire {

// CLIENT: `fire` (a fire_C this client's cigarette just started) is asked of the host. True when the client ends its own
// (the ask sent); false keeps it, on the red arm (bed_fire_off) or when no session can carry the ask. Game thread.
bool AskFromClient(void* fire);

// HOST: a client's ask. Refused when a value is out of range, the asker's body is more than kReachCm from the fire, or the
// asker asked less than kEveryMs ago; else the host starts the fire and the world-actor lane carries it. Game thread.
void OnAsk(const coop::net::FireAskPayload& p, uint8_t senderSlot);

// [dev] the drill's read: asks sent (client), fires started from asks (host), asks refused (host).
struct DevCounts {
    uint32_t asked = 0;
    uint32_t started = 0;
    uint32_t refused = 0;
};
DevCounts DevRead();

}  // namespace coop::bed_fire
