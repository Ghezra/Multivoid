// coop/world/argy_spawner.h -- the argy ritual's spawner (NewBlueprint11_C), the host's, for every player.
//
// The spawner's tick checks its corner objects, the day, that it is not recently rendered and the distance to player 0
// (GetPlayerCharacter), then spawns prop_argy facing that player, destroys the gathered objects and itself, and plays
// teleport_cue in 2D. It ran on every peer for that peer's own player: a client spawned its own argy and destroyed
// its copies of the host's objects. Its tick is the host's (coop/world/spawn_authority refuses a client's), and here
// the host's reads of player 0 answer the player nearest each spawner (coop/creatures/served_player), so a client at
// the ritual sets it off as the host would. The birth and the destroys cross on the prop lanes. Game thread.
#pragma once

namespace coop::net { class Session; }

namespace coop::argy_spawner {

void Install(coop::net::Session* session);

// HOST: once a second, each spawner served the player nearest it.
void Tick();

void OnDisconnect();

}  // namespace coop::argy_spawner
