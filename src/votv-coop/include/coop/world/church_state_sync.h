// coop/world/church_state_sync.h -- the angry church's anger and harvests, the host's on every copy.
//
// Only the host's church rolls herbs, angers and spends its quartz (coop/world/spawn_authority refuses the rest on a
// client), so a client's church kept the anger and harvests it loaded, and its eyes with them. Here each run of the
// host's updEyes sends its `angry` and `harvests` (ChurchState) when they changed, and a joiner is sent them once its
// world is ready; a client writes them into its church and runs its own updEyes. Game thread.
#pragma once

#include <cstdint>

namespace coop::net { class Session; }

namespace coop::church_state_sync {

void Install(coop::net::Session* session);

// HOST, a joiner's world-ready edge (fork_subsystems::ConnectReplayForSlot): the church's state, to that slot.
void OnPeerWorldReady(int slot);

// CLIENT: the host's church.
void OnState(bool angry, int32_t harvests);

void OnDisconnect();

}  // namespace coop::church_state_sync
