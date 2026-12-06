// coop/interactables/radar_mods_sync.h -- the radar panel's own four module slots are the host's (Ghezra/Multivoid issue 74).
//
// 0.9.0n panel_radar_C keeps its physical modules in its own `upgrades`, four bytes apart from the desk's twelve
// (coop/interactables/physmods_sync). A module dropped on a slot plugs in by the slot's overlap (setUpgSlot); the action-4 press
// on a looked-at slot pulls it out into the presser's hand; updModules applies the slots (the radar's point colours, radius,
// tracking). Each ran on the one machine, so a module one player plugged worked for that player alone until the others rejoined.
// The radar is one actor of the base, found by its class; it has no element id. The lane rides the desk lane's message
// (PhysModsState): op 4, the host's four slots (`bytes`), sent at each run of the host's updModules and to a joiner; op 5, a
// client's pull (`byte` the module its copy showed in the looked-at slot). A client's copy runs no setUpgSlot (a module it drops
// lands on the host's copy too, whose overlap plugs it) and asks its pull; the host empties the slot, drops the module before
// the radar (the asker's hand is not the host's to fill) and runs updModules. A client writes the host's slots and runs
// updModules. Game thread.

#pragma once

#include <cstdint>

namespace coop::net {
class Session;
struct PhysModsStatePayload;
}  // namespace coop::net

namespace coop::radar_mods_sync {

inline constexpr uint8_t kOpRadarState = 4;
inline constexpr uint8_t kOpRadarPull = 5;

void Install(coop::net::Session* session);
void Tick();   // the watches' resolve, until settled
// Op 4 or 5 from the wire, after the desk lane's exact-size receive.
void OnPayload(const coop::net::PhysModsStatePayload& p, uint8_t senderSlot);
// HOST: the radar's slots to one joiner.
void SendTo(int slot);
void OnDisconnect();

}  // namespace coop::radar_mods_sync
