// coop/building/building_ask.h -- [fork] a client's building acts, asked of the host and done there.
//
// Upstream's lane (coop/building) cancels a client's own wall, nail and poster act with a hint (building_inert); this lane
// asks the host instead, and upstream's lane carries what the host makes to every peer. A wall builder's addWall and a
// poster's put are cancelled here and sent as their spawn (class, component transform, fields; a put also names its item,
// which the host ends). A poster's take runs here (the hand takes the item, this copy goes) and the host ends its poster;
// its picker runs here (custom_picture_sync). A nail tool runs here as the game has it (a pocket nail or the held nail
// spent, a projectile flown), and its new nail's own nailNail or attach is cancelled: the nail's class, transform and
// length go to the host, which makes the nail and runs the same call, so its own traces find the ends, and the nail ends
// here. A hit on a nail copy, a hit on a wall copy by this player or what it holds, and a wallfixer's fix of a copy not
// whole are sent, and the host runs its own's. The host judges in upstream's order: a living sender, its held tool, the
// verb's reach (IntentTarget), a per-slot queue and budget (IntentQueue), and counts each refusal by cause (RefusalTally).
// Off while upstream's building_state_drill runs, so its h8 judges upstream's lane. CLIENT and HOST, game thread.

#pragma once

namespace coop::net {
class Session;
struct BlobChunkPayload;
}  // namespace coop::net

namespace coop::building_ask {

void Install(coop::net::Session* session);

// HOST: the per-slot queues served; the assembler's sweep and the refusal tally's flush on both roles.
void Tick();

// HOST: a client's ask (ReliableKind::BuildingAsk, chunked).
void OnChunk(const coop::net::BlobChunkPayload& p, int senderSlot);

void OnPeerLeftSlot(int slot);
void OnDisconnect();

}  // namespace coop::building_ask
