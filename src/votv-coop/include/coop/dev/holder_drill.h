// coop/dev/holder_drill.h -- the own-player items: each use stays on its user (flag holder_drill).
// Dev layer: drives the game through ue_wrap and the drill chat; it changes no shipped path.
//
// One session runs every arm in turn. A hand arm puts the item in the client's hand and uses it (its right or left use,
// or only holds it); a world arm has the host lay the item before the client, which uses its copy (actionOptionIndex).
// Around each use the host reads its own player's place and view, and the shared props (those with an element id) by
// the client; the client counts its drain's ghost exits (prop_birth_key_probe=1 on the client) and stays in the world.
// The host says `rig: VERDICT holder`: PASS when no arm moved the host's player, changed a shared prop or left a ghost.
// Red: holder_drill_red=1, the host also uses the first world arm's copy itself, so its own view turns and it must FAIL.
// Lines tagged [HOLDER]. Game thread.

#pragma once

namespace coop::net {
class Session;
}

namespace coop::dev::holder_drill {

void Tick(coop::net::Session* s);
void OnDisconnect();

}  // namespace coop::dev::holder_drill
