// coop/world/boar_war_sync.h -- the fossil boar war's rumble on every machine.
//
// The boar war (event_fossilBoarWar_C) is the host's midnight roll (coop/world/day_edge), and its hounds and boars cross
// through the catch (coop/creatures/npc_world_enum). Its own feedback did not: past its one-second delay the event's graph
// spawns them, then plays two 2D sounds (piramid_step_far-01, chamberAppear) and a world camera shake (piramidPingShake_C,
// 100 m inner and outer, at the event). Those ran on the host alone. Now the host's resumed graph entry sends EventCue
// kCueBoarWar with the event's place, and each client plays the same two sounds and the same shake there, so a client
// within 100 m shakes as the host does. Game thread.

#pragma once

#include <cstdint>

namespace coop::net {
class Session;
struct EventCuePayload;
}  // namespace coop::net

namespace coop::boar_war_sync {

inline constexpr uint32_t kCueBoarWar = 156;  // the boar war's rumble, at the event's place

void Install(coop::net::Session* session);
void Tick();
bool OnCue(const coop::net::EventCuePayload& p);
void OnDisconnect();

}  // namespace coop::boar_war_sync
