// coop/creatures/hunt_target.h -- the host's hunting creatures go for the nearest player, not only the host's.
//
// Krampus (npc_krampus_C), the cave Antibreather and its spawner, the Erie zone and the angry flesh, the angry Easter bunny (superHolyShitAngryBunny_C), a wasp swarm (waspSwarm_C) and the
// wasp nest that mints it (prop_waspnest_C) run on the host alone, a client holding mirrors, and their graphs read
// "the player" as player 0: GetPlayerPawn(0) or GetPlayerCharacter(0), the host. So each chased, shot and stung the
// host's player alone (a nest minted swarms only near the host), and a client could stand beside one unharmed. HOST: each one's read of the player answers the nearest
// (coop/creatures/served_player's ServePicked, enrolled at its birth), re-picked as it reads, at most once a second, switching only to a player 3 m nearer than the one
// it has, so its chase and its hits go to that player's puppet; a hit on a puppet reaches its player by the player
// damage lane. The Furfur haunts one chosen player instead (coop/creatures/furfur_haunt). Game thread.

#pragma once

namespace coop::net {
class Session;
}  // namespace coop::net

namespace coop::hunt_target {

void Install(coop::net::Session* session);
void Tick();   // HOST
void OnDisconnect();

}  // namespace coop::hunt_target
