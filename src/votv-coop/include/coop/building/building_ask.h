// coop/building/building_ask.h -- [fork] a client's building acts, asked of the host and done there.
//
// Upstream's lane (coop/building) cancels a client's own wall and nail act with a hint (building_inert); this lane asks the
// host instead, and upstream's lane carries what the host makes to every peer. A wall builder's addWall is cancelled here and
// sent as its spawn (class, component transform, fields). A rug's and a poster's acts are coop/building/roll_act's. A nail tool runs here as the game has it (a pocket nail or the held nail
// spent, a projectile flown), and its new nail's own nailNail or attach is cancelled: the nail's class, transform and
// length go to the host, which makes the nail and runs the same call, so its own traces find the ends, and the nail ends
// here. A guest's hit on a wall or a nail is upstream's (coop/building/hit_target_building), its wallfixer's fix a prop_act family
// (coop/building/building_fix_act). The host judges in upstream's order: a living sender, its held tool, the verb's reach
// (IntentTarget), a per-slot queue and budget (IntentQueue), counts each refusal by cause (RefusalTally) and tells the asker why.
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
