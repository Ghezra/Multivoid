// coop/creatures/murderfur_sync.h -- the murderfur's dig is the host's, seen and dug by every player.
//
// A buried killer Kerfur (murderKerfuroDig_C, an actor_save the Kerfus possessor mints on the host) rises one step each
// 600 s timer and each dig of a player's hand or rake (digOut); at its seventh step its tick mints the murderfur
// (murderKerfur_C, a prop) and a dirt hole, and it ends. A client's copy rose on its own timer and dug its own murderfur,
// and a dig the possessor made during play stood on the host alone. HOST: a dig's birth, each step and its end are sent
// (kCueBorn, kCueStep, kCueGone, at its place), each dig to a joiner too; a client's dig is done on the host's (OnDigAsk).
// CLIENT: its timer is refused (coop/world/spawn_authority); a born cue makes a copy where none stands, a step raises the
// copy (but the last, whose tick would mint a murderfur here), a gone ends it; its own digOut is cancelled and asked of the
// host. The murderfur itself crosses as a prop: served the nearest player (coop/creatures/hunt_target), its copy's brain
// refused, its hits delivered (coop/creatures/creature_hit). Game thread.

#pragma once

#include <cstdint>

namespace coop::net {
class Session;
struct EventCuePayload;
}  // namespace coop::net

namespace coop::murderfur_sync {

inline constexpr const wchar_t* kDigClass = L"murderKerfuroDig_C";
inline constexpr const wchar_t* kMurderfurClass = L"murderKerfur_C";
inline constexpr uint32_t kCueBorn = 177;  // a dig stands at the place
inline constexpr uint32_t kCueStep = 178;  // the dig at the place rose a step
inline constexpr uint32_t kCueGone = 179;  // the dig at the place ended (its murderfur is out)
inline constexpr uint32_t kCueCatchUp = 183;  // a joiner's copy that a born cue made rises a step
inline constexpr uint32_t kCueTilt = 196;     // behind a born cue: x, y, z the dig's pitch, yaw and roll

// [dev] entity_gaps_off (the gaps drill's red): nothing watched or sent, as before.
bool Active();

void Install(coop::net::Session* session);
void Tick();
bool OnCue(const coop::net::EventCuePayload& p);
// HOST: slot `slot` dug the dig at (x, y, z) (AnomalyAsk kAnomalyAskMurderfurDig).
void OnDigAsk(uint8_t slot, float x, float y, float z);
// HOST, a joiner's world-ready edge: each dig's birth and, for a copy the joiner makes from it, its steps (kCueCatchUp).
void OnPeerWorldReady(int slot);
void OnDisconnect();

// Instruments (the gaps probe): cues sent (host), cues put on a copy here (client), digs asked (client).
uint32_t DevSent();
uint32_t DevApplied();
uint32_t DevAsks();

}  // namespace coop::murderfur_sync
