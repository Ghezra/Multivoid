// coop/world/madness_sync.h -- the madness combat event is the host's, and every player fights it.
//
// The console's madness.combat (a host command) spawns madnessCombatMaster_C: it gives five fun guns at player 0's
// feet, shows a kill count and plays a track, rolls grunts (prop_grunt_C) within 50 m of player 0 at a rising rate,
// and when the track ends shows the score, breaks every grunt and ends. HOST: the master's start is sent (EventCue
// kCueMadnessStart); each of its five guns is made again at every ready client's feet; each grunt roll is one grunt
// per zone, a zone being the players within 100 m of one another, the grunt made about one of its players and chasing
// that player (the master's pawn read and the grunt's camera reads served that player, coop/creatures/served_player);
// each kill sends the score and the track's end sends the end. CLIENT: the start spawns a copy of the master, which
// shows the count and plays the track but rolls nothing (its tick, grunt roll and kill bonus refused) and whose own
// guns end at their births; the score is counted up to the host's on its count, and the host's end runs the copy's
// end. A player whose world is ready during the event joins it: its copy's track starts where the host's is and its
// count at the host's, its zone rolls grunts, and it gets no guns. Game thread.

#pragma once

#include <cstdint>

namespace coop::net {
class Session;
struct EventCuePayload;
}  // namespace coop::net

namespace coop::madness_sync {

inline constexpr uint32_t kCueMadnessStart = 160;  // no place; y: the seconds the host's track has played
inline constexpr uint32_t kCueMadnessScore = 161;  // x: the host's kill count
inline constexpr uint32_t kCueMadnessEnd = 162;    // x: the host's final kill count

void Install(coop::net::Session* session);
void Tick();
bool OnCue(const coop::net::EventCuePayload& p);
void OnDisconnect();

// HOST: `slot`'s world is ready: during the event it is sent the start and the score (coop/session/fork_subsystems).
void OnPeerWorldReady(int slot);

// From coop/creatures/npc_world_enum's deferred-spawn catch: `spawned` was begun by `source`. HOST: a master's gun is
// noted, to be made again at every client's feet. CLIENT: a gun its copy of the master made is noted, to end.
void NoteSpawn(void* source, void* spawned, bool host);

// [dev] the last grunt roll's zones, grunts served a client, guns made for clients, scores applied here.
uint32_t DevZones();
uint32_t DevGruntsServed();
uint32_t DevGunCopies();
uint32_t DevScoresApplied();
// The players a new target may be, by slot bit: what the shared probe checks against who lives.
uint64_t DevTargets();

}  // namespace coop::madness_sync
