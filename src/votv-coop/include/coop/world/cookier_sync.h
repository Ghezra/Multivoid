// coop/world/cookier_sync.h -- the Cookier's walk is the host's, seen by every player.
//
// The Cookier (cookier_C) stands placed in the map, hidden. The eventer's `cookier` row runs its runTrigger (or its Run):
// it shows its mesh, walks its `walkpath` point by point (an AI move per point), drops cookies as it goes and gifts at its
// stops, and at its last point hides again. The eventer runs on the host alone, so a client's Cookier stayed hidden while
// the host's cookies, which cross as props, fell from nowhere. HOST: a Cookier that shows is enrolled on the world-actor
// lane (its pose streams to every client), and its show and its hide are sent (kCueShow, kCueHide, at its place), to a
// joiner too. CLIENT: its copy on the lane is shown and hidden by them; a cue that comes before the copy is born is held for
// its birth. The client's own placed Cookier never runs (a client's eventer is dormant). Game thread.

#pragma once

#include <cstdint>

namespace coop::net {
class Session;
struct EventCuePayload;
}  // namespace coop::net

namespace coop::cookier_sync {

inline constexpr const wchar_t* kCookierClass = L"cookier_C";
inline constexpr uint32_t kCueShow = 175;  // the Cookier's place: it shows and walks
inline constexpr uint32_t kCueHide = 176;  // the Cookier's place: its walk ended, it hides

// [dev] cookier_lane_off (the p5 drill's red): nothing enrolled or sent, as before.
bool Active();

void Install(coop::net::Session* session);
void Tick();
bool OnCue(const coop::net::EventCuePayload& p);
// HOST, a joiner's world-ready edge: a walking Cookier's show, to that slot.
void OnPeerWorldReady(int slot);
void OnDisconnect();

// Instruments (the p5 probe): shows and hides sent (host), put on a copy here (client).
uint32_t DevSent();
uint32_t DevShown();

}  // namespace coop::cookier_sync
