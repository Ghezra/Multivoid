// coop/creatures/erie_carry_sync.h -- a client carries the living Erie off.
//
// The living Erie is the host's (coop/creatures/erie_sync). The use-menu's pick-up drags it off as an erieDrag_C in the
// player's hand, and the drag's landing, once thrown or dropped, makes the Erie again where it lands. A client's pick-up
// (coop/props/prop_act_erie hands it here) is asked of the host, which ends its Erie, keeps its `rep` for the asker and
// answers with the drag's form; the client makes that drag here (under a mirror scope, so the birth rule lets it through)
// and holds it as the game holds one. At its end, its landing, the place is asked of the host, which makes its Erie there
// with the kept `rep`; that one crosses. While carried, the host holds a drag of the same form to the carrier's puppet,
// its tick, collision and physics off, which every client mirrors (the carrier hides its own mirror), and ends it at the
// landing. A carrier that leaves gives its Erie back where it took it. Game thread.

#pragma once

#include <cstdint>

namespace coop::net {
class Session;
struct BlobChunkPayload;
}  // namespace coop::net

namespace coop::erie_carry_sync {

void Install(coop::net::Session* session);
void Tick();

// CLIENT: `player` picked the Erie named `eid` up on its copy: asked of the host. False when carrying is off, `player` is
// not this client's own or nothing was sent: the caller then refuses the pick-up.
bool AskTake(void* player, uint32_t eid);

// CLIENT: whether `actor` is the drag this player carries.
bool IsCarried(const void* actor);

void OnAskChunk(const coop::net::BlobChunkPayload& p, int senderSlot);   // HOST
void OnAnswerChunk(const coop::net::BlobChunkPayload& p);               // CLIENT
void OnPeerLeftSlot(int slot);
// CLIENT: a world-actor mirror was made here (coop/world/world_actor_mirror): a drag beside a player is the host's
// showing of a carried Erie, made inert, and hidden on its carrier.
void OnMirrorMaterialized(void* actor);
void OnDisconnect();

// [dev] erie_carry_off (the p5 drill's red): a client's pick-up is refused, as in upstream's lane.
bool CarryActive();

// Instruments (the p5 probe): takes and landings run (host), drags held and landings asked (client).
uint32_t DevTakes();
uint32_t DevLands();
uint32_t DevHeld();
uint32_t DevLandAsks();

}  // namespace coop::erie_carry_sync
