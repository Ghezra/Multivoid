// coop/creatures/hound_sync.h -- a fossilhound's hit sound on every machine.
//
// A fossilhound is the host's and an NPC mirror on a client, whose graph is parked (coop/creatures/npc_mirror_brain);
// a client's hit on its copy is the host's to judge (coop/player/hit_intent). The hound's addDamage ends, after its
// health is taken, in PlaySoundAtLocation(impact_rock_Cue) at the hound: on the host alone.
// HOST: each addDamage a live hound takes sends EventCue kCueHoundHit at its place. CLIENT: the same sound there.
// Its bite's scream rides the montage start (coop/creatures/npc_montage_relay).
//
// The hound's dig-out: its BeginPlay hides it and its first landing digs a susDirtHole (which crosses on the fixture lane),
// shows it and sets `digout`; a mirror never ran either, so a client saw it at once, before it dug out. CLIENT: a mirror
// born hidden (OnMirrorBorn) is shown at the host's dig-out, sent as kCueHoundOut at the hound's place and to a joiner
// for every hound already out; a cue that comes before its mirror is held for the mirror's birth. Game thread.

#pragma once

#include <cstdint>

namespace coop::net {
class Session;
struct EventCuePayload;
}  // namespace coop::net

namespace coop::hound_sync {

inline constexpr uint32_t kCueHoundHit = 158;  // the hound's place
inline constexpr uint32_t kCueHoundOut = 174;  // the hound's place: it dug out and shows

// [dev] hound_dig_off (the p5 drill's red): a mirror shows at once and no dig-out is sent, as before.
bool DigActive();

// CLIENT: a hound mirror was born (coop/creatures/npc_mirror_brain): hidden until the host's dig-out, unless held.
void OnMirrorBorn(void* hound);

// HOST, a joiner's world-ready edge (fork_subsystems::ConnectReplayForSlot): every hound out of the ground, to that slot.
void OnPeerWorldReady(int slot);

// Instruments (the p5 probe): dig-outs sent (host), shown and mirrors hidden (client).
uint32_t DevOutsSent();
uint32_t DevOutsShown();
uint32_t DevHidden();

void Install(coop::net::Session* session);
void Tick();
bool OnCue(const coop::net::EventCuePayload& p);
void OnDisconnect();

}  // namespace coop::hound_sync
