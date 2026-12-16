// coop/creatures/zombie_sync.h -- a zombie's skin and its rise from the ground, the host's on every copy.
//
// A zombie (npc_zombie_C and its kinds) is on the NPC lane, but two things of its own were each machine's: its skin,
// rolled from its randomZombieSkin list by the construction script on every copy, and its rise, which its landing
// starts (hidden, the animation's `rise`, then riseTL lifting the mesh 3 m out of the ground) and which a mirror's
// refused graph never ran. The host names each zombie's skin (its place in that list), hidden flag, `rise` and mesh
// height at a change, and to a joiner (ZombieState); a client's copy takes them. HOST and CLIENT.

#pragma once

namespace coop::net {
class Session;
struct ZombieStatePayload;
}  // namespace coop::net

namespace coop::zombie_sync {

void Install(coop::net::Session* session);
void Tick();
void OnState(const coop::net::ZombieStatePayload& p);   // CLIENT
// HOST, a joiner's world-ready edge (fork_subsystems::ConnectReplayForSlot): every zombie's state, to that slot.
void OnPeerWorldReady(int slot);
void OnDisconnect();

}  // namespace coop::zombie_sync
