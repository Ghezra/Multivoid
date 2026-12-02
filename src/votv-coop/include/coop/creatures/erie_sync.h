// coop/creatures/erie_sync.h -- a client's acts on the living Erie, done by the host's.
//
// The living Erie (eriePlushLive_C and its evil and good forms) is the host's: a client's copy is a world-actor mirror
// whose own spawning bodies are refused (coop/world/spawn_authority), and what the host's spawns crosses through the
// catch (coop/creatures/npc_world_enum). A client player's own act on its copy goes to the host (EriePlushAsk) and its
// copy runs nothing: a feed (playerUsedOn: the hand's food travels as a record, built in the puppet's hand for the
// Erie's own feed, and the answer ends the client's food), a hit (addDamage: the host's bonked) and a cut (slice). The
// pick-up drags the Erie off as an erieDrag_C, a world actor no client hand carries for the others: a client's is
// cancelled. CLIENT and HOST.

#pragma once

namespace coop::net {
class Session;
struct BlobChunkPayload;
}  // namespace coop::net

namespace coop::erie_sync {

void Install(coop::net::Session* session);
void Tick();
void OnAskChunk(const coop::net::BlobChunkPayload& p, int senderSlot);   // HOST
void OnAnswerChunk(const coop::net::BlobChunkPayload& p);               // CLIENT
void OnPeerLeftSlot(int slot);
void OnDisconnect();

}  // namespace coop::erie_sync
