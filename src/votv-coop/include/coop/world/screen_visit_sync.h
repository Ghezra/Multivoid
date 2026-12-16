// coop/world/screen_visit_sync.h -- the signal screen's two visitors reach every player.
//
// Saving one signal or another on the signal screen (its save press, its autoSave) mints a visitor: the TARDIS (tardis_C)
// at a fixed spot outside, which appears with its sound, opens its sphere and leaves 10 s after anything enters it; and a
// Mushroom Duende on the base toilet (shitDuende_C), which fades once the looking machine's camera sees its eyes. The save
// runs on the host (a client's press is the host's, coop/interactables/desk_verb_intent), so the visitors stood on the host
// alone. HOST: the TARDIS's appear and its leave are sent (kCueTardisShow, kCueTardisLeave, at its place), and the
// Duende's birth (kCueDuende), and to a joiner those that stand. CLIENT: a show makes a TARDIS here that appears at once,
// a leave runs its leave (its own sphere is refused, coop/world/spawn_authority); a Duende cue makes one on this machine's
// toilet, which fades when this player sees it, as the host's fades when the host does: a scare each player meets on their
// own. Game thread.

#pragma once

#include <cstdint>

namespace coop::net {
class Session;
struct EventCuePayload;
}  // namespace coop::net

namespace coop::screen_visit_sync {

inline constexpr uint32_t kCueTardisShow = 180;   // the TARDIS appears at the place
inline constexpr uint32_t kCueTardisLeave = 181;  // the TARDIS at the place leaves
inline constexpr uint32_t kCueDuende = 182;       // a Duende sits on the base toilet

// [dev] entity_gaps_off (the gaps drill's red): nothing watched or sent, as before.
bool Active();

void Install(coop::net::Session* session);
void Tick();
bool OnCue(const coop::net::EventCuePayload& p);
// HOST, a joiner's world-ready edge: a standing TARDIS's show and a standing Duende, to that slot.
void OnPeerWorldReady(int slot);
void OnDisconnect();

// Instruments (the gaps probe): cues sent (host), visitors made or sent away here (client).
uint32_t DevSent();
uint32_t DevApplied();

}  // namespace coop::screen_visit_sync
