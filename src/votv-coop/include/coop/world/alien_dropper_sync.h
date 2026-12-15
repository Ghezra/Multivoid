// coop/world/alien_dropper_sync.h -- the Halloween alien dropper's hints, power and heal on every machine.
//
// The dropper (ufoAlienDropper_C) is the host's and a world-actor mirror on a client, whose BeginPlay is refused there
// (coop/world/spawn_authority) and whose descent coop/world/halloween_sync plays. That BeginPlay's chain also told its
// player three hints (at its arrival, 31 s on and 61 s on) and, with the third, put the Halloween power effect on player
// 0 and armed its `healer`, a 0.1 s timer adding 5 health to that player's save slot below 100. All of it reached the
// host's player alone.
// HOST: a lib_C::addHint whose world context is a dropper sends EventCue kCueDropperHint, x = which of its three hints.
// CLIENT: the same hint on this machine; with the third, its dropper copy's eff_halloweenPower attached to this
// machine's player and that copy's own `healer` armed as the graph arms it, so this machine's player is healed by it.
// Game thread.

#pragma once

#include <cstdint>

namespace coop::net {
class Session;
struct EventCuePayload;
}  // namespace coop::net

namespace coop::alien_dropper_sync {

inline constexpr uint32_t kCueDropperHint = 157;  // x = the hint, 1 to 3

void Install(coop::net::Session* session);
void Tick();
bool OnCue(const coop::net::EventCuePayload& p);
void OnDisconnect();

// [dev], for the drill: the hints this machine took from the host, and whether its heal was armed.
uint32_t HintsTaken();
bool HealArmed();

}  // namespace coop::alien_dropper_sync
