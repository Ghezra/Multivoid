// coop/world/prank_sync.h -- the eventer's jumping alien, the host's on every peer.
//
// The alienJump prank's alien (alienJump_C) waits hidden by the base until a player enters its box, shows and hums, and
// soon throws props at player 0's camera and ends. The eventer mints it on the host (a catch output now, mirrored on the
// world-actor lane); a client refuses its copy's begin play, box and throw (coop/world/spawn_authority), so only the
// host's throws. The host sends its show (EventCue 145, its place; again to every client at a joiner's world-ready), and
// a client's copy shows and hums there; its end crosses as the world actor's. HOST and CLIENT. Game thread.

#pragma once

#include <cstdint>

namespace coop::net {
class Session;
struct EventCuePayload;
}  // namespace coop::net

namespace coop::prank_sync {

inline constexpr uint32_t kCueAlienShow = 145;   // the jumping alien at x, y, z shows

void Install(coop::net::Session* session);
void Tick();
bool OnCue(const coop::net::EventCuePayload& p);   // CLIENT; true when the cue was this lane's
void OnDisconnect();

}  // namespace coop::prank_sync
