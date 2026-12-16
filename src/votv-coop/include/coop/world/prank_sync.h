// coop/world/prank_sync.h -- the hidden flag of a few event actors, and the wandering church's place, the host's.
//
// The eventer's jumping alien (alienJump_C) waits hidden until a player enters its box, shows and hums, and soon throws
// props at player 0's camera and ends; the Easter bunny (ominousBunny_C) is hidden by an eaten egg's spawner as the
// angry bunny comes. Both are world-actor mirrors on a client, whose own box, throw and spawns are refused
// (coop/world/spawn_authority), so the flag is the host's: it sends each change where the game makes it (the alien's
// box, debug begin play and throw; the bunny spawner's graph) as EventCue 145 a show, 146 a hide, at the actor's place,
// and every flag that is not its birth's to a joiner at its world-ready, and a client's copy there shows or hides, the alien
// humming as it shows. Their ends cross as world actors'. The wandering church (church_C, in the level) goes to a random
// place while no one sees it, and the wandering graffiti (rorGraf_C) likewise; a client's own roll is refused, and the
// host sends each one's place and turn at a move and to a joiner (147 and 148 the church's, 149 and 150 the graffiti's),
// which a client's copy takes. The falling sky (triggerFallingSky_C) is each player's own: a puppet's touch of a
// machine's trigger is refused there. HOST and CLIENT. Game thread.

#pragma once

#include <cstdint>

namespace coop::net {
class Session;
struct EventCuePayload;
}  // namespace coop::net

namespace coop::prank_sync {

inline constexpr uint32_t kCueShow = 145;   // the event actor at x, y, z shows
inline constexpr uint32_t kCueHide = 146;   // it hides
inline constexpr uint32_t kCuePlace = 147;  // the wandering church is at x, y, z (its turn follows)
inline constexpr uint32_t kCueTurn = 148;   // its turn: x pitch, y yaw, z roll
inline constexpr uint32_t kCueGrafPlace = 149;  // the wandering graffiti is at x, y, z (its turn follows)
inline constexpr uint32_t kCueGrafTurn = 150;   // its turn

void Install(coop::net::Session* session);
void Tick();
bool OnCue(const coop::net::EventCuePayload& p);   // CLIENT; true when the cue was this lane's
// HOST, a joiner's world-ready edge (fork_subsystems::ConnectReplayForSlot): every flag and place told again.
void OnPeerWorldReady(int slot);
void OnDisconnect();

}  // namespace coop::prank_sync
