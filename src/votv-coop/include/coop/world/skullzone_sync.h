// coop/world/skullzone_sync.h -- the skull ritual, the host's on every copy.
//
// skullzone_C (ue_wrap/actors/skullzone) decided its ritual on each copy from that copy's own skulls: its gatherSkulls
// counts the SIMULATING prop_sskull in its sphere, so a client whose copies are parked never activated, and one whose
// copies simulate activated on its own. Here the host's zone is the ritual: on a client the zone's tick, Activate and
// bhole are cancelled unless this lane runs them; the host's Activate and bhole are sent (SkullzoneState, state 1 or 2)
// and a client runs its zone's own Activate (its copies of the skulls heavy, past interaction) and bhole (the portal,
// its sound, the void timeline and the achievement, this player's). A joiner is sent the host's state once its world
// is ready. The host's skulls' spiral crosses as their poses. Game thread.
#pragma once

#include <cstdint>

namespace coop::net { class Session; }

namespace coop::skullzone_sync {

// The watches on skullzone_C. Idempotent; caches the session.
void Install(coop::net::Session* session);

// HOST, a joiner's world-ready edge (fork_subsystems::ConnectReplayForSlot): the host's state, to that slot. Game thread.
void OnPeerWorldReady(int slot);

// CLIENT: the host's state (1 active, 2 the portal open).
void OnState(uint8_t state);

void OnDisconnect();

}  // namespace coop::skullzone_sync
