// coop/world/build_sync.h -- buried loot is the host's, in the host's world alone. (Walls, nails and posters, and the laid
// pieces -- rugs, stickers, strings of lights, faucets, candles -- are the building lane's, coop/building.)
//
// A client neither digs a buried item up (coop/world/dig_sync: its dig is the host's, whose hole reveals it) nor detects one
// (coop/props/detector_sync: its detector's check is the host's), so none is sent to it. Each is a save actor its own record
// rebuilds (ue_wrap/actors/build_piece):
//   - HOST: it makes every buried item, its underground spawner run round itself and round each client's body
//     (coop/world/dig_sync); a client's piece or removal (BuildIntent) is refused.
//   - CLIENT: makes none: one this machine's game made goes at once, the save's own copies 20 s after this world is ready.
//   [dev] buried_send_on: as before, the host sends each piece's record, takes a client's new piece, and a client keeps copies.
// Game thread.

#pragma once

namespace coop::net {
class Session;
struct BlobChunkPayload;
}  // namespace coop::net

namespace coop::build_sync {

void Install(coop::net::Session* session);

// The poll and the inboxes, on either role.
void Tick();

// A client's receiver of the host's pieces.
void OnStateChunk(const coop::net::BlobChunkPayload& p, int senderSlot);

// The host's receiver of a client's piece or removal.
void OnIntentChunk(const coop::net::BlobChunkPayload& p, int senderSlot);

// Every piece again, for a joiner.
void QueueConnectBroadcastForSlot(int slot);

void OnPeerLeftSlot(int slot);

void OnDisconnect();

}  // namespace coop::build_sync
