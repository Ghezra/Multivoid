// coop/world/halloween_sync.h -- the Halloween mode's pumpkins and the alien dropper's descent, the host's.
//
// The Halloween master (halloweenMaster_C) mints a pumpkin (halloweenPumpkin_C, an actor with item verbs) at every
// pumpkin place when the game begins, on every peer, and the zombie horde drops more where it ran (on the host). A
// pumpkin's take counts it on the master (addPumpkin: the thirteenth starts the horde) and ends it, and each peer took
// and counted its own. The host's pumpkins are the set: it names their places and its master's count at a change and
// to a joiner (HalloweenPumpkins). A change is the engine's word, not a poll: a pumpkin's birth (coop/world/ambient_births),
// its end (coop/element/death_seam) and a take the host runs; a client ends its pumpkins the host lacks, makes the ones it lacks, and writes the
// count. A client's take is cancelled where it runs and asked of the host (AnomalyAsk op 3, at the pumpkin's place),
// which runs it with the asker's body.
//
// The alien dropper (ufoAlienDropper_C) is a world-actor mirror whose begin play a client refuses (its hints, mortar,
// wisps, ship and heal timers spawn); its mesh's descent is its timeline's, so a client plays it once (forceDeploy) at
// the copy's birth. A pumpkin born on a client after the set came is matched against the set at its birth.
// HOST and CLIENT.

#pragma once

#include <cstdint>

namespace coop::net {
class Session;
struct BlobChunkPayload;
}  // namespace coop::net

namespace coop::halloween_sync {

void Install(coop::net::Session* session);
void Tick();
void OnPumpkinsChunk(const coop::net::BlobChunkPayload& p);           // CLIENT
void OnTakeAsk(uint8_t senderSlot, float x, float y, float z);       // HOST, from coop/world/anomaly_ask
// HOST, a joiner's world-ready edge (fork_subsystems::ConnectReplayForSlot): the pumpkins and the count, to that slot.
void OnPeerWorldReady(int slot);
void OnDisconnect();

}  // namespace coop::halloween_sync
