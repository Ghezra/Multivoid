// coop/creatures/hound_sync.h -- a fossilhound's hit sound on every machine.
//
// A fossilhound is the host's and an NPC mirror on a client, whose graph is parked (coop/creatures/npc_mirror_brain);
// a client's hit on its copy is the host's to judge (coop/player/hit_intent). The hound's addDamage ends, after its
// health is taken, in PlaySoundAtLocation(impact_rock_Cue) at the hound: on the host alone.
// HOST: each addDamage a live hound takes sends EventCue kCueHoundHit at its place. CLIENT: the same sound there.
// Its bite's scream rides the montage start (coop/creatures/npc_montage_relay). Game thread.

#pragma once

#include <cstdint>

namespace coop::net {
class Session;
struct EventCuePayload;
}  // namespace coop::net

namespace coop::hound_sync {

inline constexpr uint32_t kCueHoundHit = 158;  // the hound's place

void Install(coop::net::Session* session);
void Tick();
bool OnCue(const coop::net::EventCuePayload& p);
void OnDisconnect();

}  // namespace coop::hound_sync
