// coop/building/building_ask.h -- [fork] a client's building acts, asked of the host and done there.
//
// Upstream's building lane (coop/building) makes every wall, nail and poster the host's and cancels a client's own act
// with a hint (building_inert). This lane takes the acts the hint answered and asks the host to do them; the host judges
// the sender's reach and does each as the game's own body does, and upstream's lane carries the piece to every peer.
//   wall builder   the release's addWall is cancelled here and its spawn sent: the class, the `rot` component's world
//                  transform, shape, material and the cheat flag; the host spawns it as addWall does (a cheat builder's
//                  then buildWall).
//   poster put     the held poster's put is cancelled and sent: its poster class, the decal's world transform, type,
//                  filename, custom and the item's element id; the host spawns the poster and ends its copy of the item.
//   poster take    the take runs here (the item it spawns into this hand is a prop the prop lanes carry, and this copy of
//                  the poster goes); the host is asked to end its poster.
//   poster picker  the picker runs here; its pick is coop/props/custom_picture_sync's.
//   nail           the hand nail's press or the nailgun's or hammer's tryGetNail runs here; the nail this player's world
//                  then makes is read (its record names its ends' keys), sent, and ended here without its drop; the host
//                  makes it from the record and ties it (processKeys), as the save's load does.
//   nail hit       a client's addDamage on a nail copy (the hit that pulls it out) is sent; the host runs its own's.
//   wall hit       a client's addDamage on a wall copy by this player, or by what this player holds, is sent; the host
//                  runs its wall's Damage.
//   wall fix       a wallfixer's fix on a copy that is not whole is sent (and `isFine` left false, so the tool spends
//                  what it spends); the host runs its wall's fix.
// Off while upstream's building_state_drill runs, so its h8 judges upstream's lane. CLIENT and HOST, game thread.

#pragma once

namespace coop::net {
class Session;
struct BlobChunkPayload;
}  // namespace coop::net

namespace coop::building_ask {

void Install(coop::net::Session* session);

// The nail read after an allowed nail act, the wall-hit watch, the assembler's sweep.
void Tick();

// HOST: a client's ask (ReliableKind::BuildingAsk, chunked).
void OnChunk(const coop::net::BlobChunkPayload& p, int senderSlot);

void OnPeerLeftSlot(int slot);
void OnDisconnect();

}  // namespace coop::building_ask
