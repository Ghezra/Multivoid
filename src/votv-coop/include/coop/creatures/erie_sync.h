// coop/creatures/erie_sync.h -- a client's acts on the living Erie, done by the host's.
//
// The living Erie (eriePlushLive_C and its evil and good forms) is the host's: a client's copy is a world-actor mirror
// whose own spawning bodies are refused (coop/world/spawn_authority), and what the host's spawns crosses through the
// catch (coop/creatures/npc_world_enum). A client player's own act on its copy goes to the host (EriePlushAsk) and its
// copy runs nothing: a feed (playerUsedOn: the hand's food travels as a record, built in the puppet's hand for the
// Erie's own feed, and the answer ends the client's food), a hit (addDamage: the host's bonked) and a cut (slice).

// The pick-up drags the Erie off as an erieDrag_C in the player's hand, and its landing, once thrown or dropped, makes
// the Erie again where it lands. A client's pick-up is asked of the host (kTake), which ends its Erie, keeps its `rep`
// for the asker and answers with the drag's form; the client makes that drag here (a world-actor class, let through
// once) and holds it as the game holds one. Its tick runs (coop/world/spawn_authority lets a client's own drag through),
// and at its end, its landing, the Erie the drag made here is ended and the landing's place asked of the host (kLand),
// which makes its Erie there with the kept `rep`; that one crosses. While carried, the host holds a drag of the same form
// to the carrier's puppet, its tick, collision and physics off, which every client mirrors (the carrier hides its own
// mirror), and ends it at the landing. A carrier that leaves gives its Erie back where it took it. CLIENT and HOST.

#pragma once

#include <cstdint>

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
// CLIENT: a world-actor mirror was made here (coop/world/world_actor_mirror): a drag beside a player is the host's
// showing of a carried Erie, made inert, and hidden on its carrier.
void OnMirrorMaterialized(void* actor);
void OnDisconnect();

// [dev] erie_carry_off (the p5 drill's red): a client's pick-up is cancelled, as before.
bool CarryActive();

// Instruments (the p5 probe): takes and landings run (host), drags held and landings asked (client).
uint32_t DevTakes();
uint32_t DevLands();
uint32_t DevHeld();
uint32_t DevLandAsks();

}  // namespace coop::erie_sync
