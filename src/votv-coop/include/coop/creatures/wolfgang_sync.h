// coop/creatures/wolfgang_sync.h -- the birth of Wolfgang, its nest and its egg pile are the host's.
//
// The cave's spawner (antibreatherSPawner_C) mints Wolfgang (centipedeHead_C) or, beside a nest, an egg pile in its
// `cencipede` when a pumpkin lies at the cave, on its own ten-second loop on every machine. Wolfgang and its young are
// creatures (coop/creatures/npc_mirror_families): a copy bears its own body. HOST: the nest (eggyWolfgang_C) and the pile
// cross as world-actor mirrors, the save's enrolled here at their births (coop/world/ambient_births). CLIENT: its
// own Wolfgang is refused at its birth (coop/world/shared_births), its own nest and pile end at theirs. Game thread.

#pragma once

namespace coop::net {
class Session;
}  // namespace coop::net

namespace coop::wolfgang_sync {

void Install(coop::net::Session* session);

// The births the hub announced. Game thread, once a tick.
void Tick();

void OnDisconnect();

}  // namespace coop::wolfgang_sync
