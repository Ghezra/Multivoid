// coop/creatures/nest_feed.h -- feeding Wolfgang's egg pile, the host's for every player.
//
// wolfgangEggs_C (the cave spawner's cencipede mints it beside a nest, coop/creatures/npc_world_enum) takes the food
// a player holds: its playerUsedOn reads the player's holding_actor, takes food * uses * 10 from its nest's `a`
// (eggyWolfgang_C), destroys the food and plays `eat`; a second later, with `a` under zero, it spawns prop_wgegg and
// throws it. A client's copy has no nest to count on, so a client's feed is cancelled and asked of the host
// (NestFeedAsk): the host runs the pile's own playerUsedOn with the asker's puppet holding a copy of the asker's food
// (coop/player/hand_carry, built from the host's mirror of that hand), and answers whether the copy was eaten
// (NestFeedAnswer); the client then destroys its own food as the game would. The egg is the host's birth. Game thread.
#pragma once

#include <cstdint>

namespace coop::net { class Session; }

namespace coop::nest_feed {

void Install(coop::net::Session* session);

// HOST: slot's feed of the pile with element id `eid`.
void OnAsk(uint32_t eid, uint8_t slot);

// CLIENT: the host's answer.
void OnAnswer(uint32_t eid, bool eaten);

void OnDisconnect();

}  // namespace coop::nest_feed
