// coop/world/world_speed_sync.h -- the time clock's world speed, the host's on every copy.
//
// A client's press of a time clock is asked of the host (coop/props/prop_act_self), whose clock's timeline sets the
// world's speed (SetGlobalTimeDilation) on the host alone. Here each step of the host's clock timeline (its
// a__UpdateFunc, and its a__FinishedFunc at the end) sends the speed (WorldSpeed) when it moved by 0.02 or ended, and
// a joiner is sent the clock's last speed once its world is ready; a client sets its world to it. Game thread.
#pragma once

namespace coop::net { class Session; }

namespace coop::world_speed_sync {

void Install(coop::net::Session* session);

// HOST, a joiner's world-ready edge (fork_subsystems::ConnectReplayForSlot): the clock's last speed, to that slot.
void OnPeerWorldReady(int slot);

// CLIENT: the host's world speed.
void OnState(float speed);

void OnDisconnect();

}  // namespace coop::world_speed_sync
