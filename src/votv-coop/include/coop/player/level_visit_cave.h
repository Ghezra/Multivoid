// coop/player/level_visit_cave.h -- a player's own cave visit (sl_caves, loaded in place by coop/player/level_visit).
//
// Sleeping in the caves runs sl_caves_C::sleeped in the game: it destroys the player's pawn and, from the camera's
// depth against the map's `lvl`, either has the player eaten (the run ends at the menu) or kicked out (the world loads
// again with an antibreather behind the player). In a session the body is refused on this machine's own visit and
// its outcome is left for the visit: eaten wakes the player at the KPP gate (the bed in a Bad Sun), kicked out puts it
// back at the cave's entrance with the antibreather behind it for a minute.

#pragma once

#include <cstdint>

namespace coop::net { class Session; }

namespace coop::level_visit_cave {

enum class Sleep : uint8_t { None, Kicked, Eaten };

// The watch on sl_caves_C::sleeped. Idempotent; false until it registered (call again).
bool Install();

// A refused sleep's outcome, once (game thread), or None.
Sleep TakeSleep();

// The antibreather the kick-out leaves behind the player `me` for sixty seconds, as the game's next world load spawns
// it. A synced NPC, so the host spawns it: a client asks (CaveBreatherAsk). Game thread.
void BreatherBehind(void* me, coop::net::Session* session);

// HOST: a client's kick-out (CaveBreatherAsk) -- its antibreather spawned at `at` (world cm), one per player a minute.
void OnBreatherAsk(uint8_t slot, const float at[3], float yaw);

}  // namespace coop::level_visit_cave
