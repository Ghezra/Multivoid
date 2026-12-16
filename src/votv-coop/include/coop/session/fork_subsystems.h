// coop/session/fork_subsystems.h -- Ghezra/Multivoid's sync lanes in the wiring registry (coop/session/subsystems):
// each lifecycle moment's fork calls, called from the place in upstream's chain where they ran, so the order holds.
// Game thread.

#pragma once

namespace coop::net { class Session; }

namespace coop::fork_subsystems {

// The fork's lanes watched from the load window on (subsystems::InstallLoadWatchers).
void InstallLoadWatchers(coop::net::Session& session);
// The fork's lanes' observers, at the end of subsystems::Install.
void Install(coop::net::Session& session);
// The fork's lanes' per-slot state, in subsystems::DisconnectSlot.
void DisconnectSlot(coop::net::Session& session, int slot);
// HOST: a joiner's world is ready (subsystems::ConnectReplayForSlot): each fork lane's state, to that slot.
void ConnectReplayForSlot(int slot);
// The fork's lanes' ticks, at the end of subsystems::TickGameplay.
void Tick(coop::net::Session& session);

}  // namespace coop::fork_subsystems
