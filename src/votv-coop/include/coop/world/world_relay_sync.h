// coop/world/world_relay_sync.h -- world acts that ran on one machine alone, run by the host and shown on every peer.
//
// Each was its machine's own: a trigger the host's world fired (the blood skeleton the signal screen's save calls, the
// Rozital ship a refiner completion arms) never ran on a client, and one a client's level wiring fired (a stepper) never ran
// on the host; the sky UFOs, the green-fire puddle and the two 1-in-2^32 easter eggs rolled on every machine apart; the
// hill roller's rumble played on the host alone. Game thread.

#pragma once

// The lanes:
//   - The triggers (trigger_bloodSkeleton_C, stepper_C, roz_anim_C's runTrigger, the ship's sphere): HOST, its run is sent
//     (kCueBlood, kCueStepper, kCueRoz, kCueRozHit, at the actor); CLIENT, the copy nearest the place runs it, and a run of
//     its own is cancelled and asked of the host (AnomalyAsk ops 6 to 9), which runs its own and so sends it. A level
//     sound trigger (trigger_sound_C, kCueSound) is relayed the same, a client's own run only cancelled: the box that
//     fires it on the host sees the client's puppet.
//   - The hill roller: HOST, its box's run sends its place (kCueRumble); CLIENT, a copy made there plays the rumble (its
//     spawn refused, coop/world/spawn_authority) and ends with the sound.
//   - The sky UFOs: a client's own jump (timer1) is refused; HOST, each jump sends the UFO's place before and after
//     (kCueUfoFrom, kCueUfoTo); CLIENT, the UFO nearest the first is set at the second.
//   - The puddle (greenfireChecker_C's roll), the flickering figure (ticker_bp7Spawner_C) and the major error
//     (ticker_tick_C): a client's roll is refused; HOST, a born one is sent (kCuePuddle, kCueFigure, kCueError); CLIENT,
//     one is made here, each chasing, flickering for or ending this player's game as the host's does its own.
//   - The Halloween master's hourly garbage clump falls about player 0: HOST, one more about each other player.

#include <cstdint>

namespace coop::net {
class Session;
struct EventCuePayload;
}  // namespace coop::net

namespace coop::world_relay_sync {

inline constexpr uint32_t kCueBlood = 184;
inline constexpr uint32_t kCueStepper = 185;
inline constexpr uint32_t kCueRoz = 186;
inline constexpr uint32_t kCueRozHit = 187;
inline constexpr uint32_t kCueRumble = 188;
inline constexpr uint32_t kCueError = 189;
inline constexpr uint32_t kCueFigure = 190;
inline constexpr uint32_t kCuePuddle = 191;
inline constexpr uint32_t kCueUfoFrom = 192;
inline constexpr uint32_t kCueUfoTo = 193;
inline constexpr uint32_t kCueSound = 194;   // a level sound trigger (trigger_sound_C) ran on the host

// [dev] entity_gaps_off (the drill's red): nothing watched or sent, as before.
bool Active();

void Install(coop::net::Session* session);
void Tick();
bool OnCue(const coop::net::EventCuePayload& p);
// HOST: slot `slot` asked a relayed trigger's run (AnomalyAsk op 6 to 9) of the actor at (x, y, z).
void OnTriggerAsk(uint8_t slot, uint8_t op, float x, float y, float z);
// HOST, a joiner's world-ready edge: each sky UFO that jumped, by every place it jumped from and where it is.
void OnPeerWorldReady(int slot);
void OnDisconnect();

// Instruments (the open probe): cues sent (host), applied here (client), runs asked (client).
uint32_t DevSent();
uint32_t DevApplied();
uint32_t DevAsks();
uint32_t DevClumpsShared();   // HOST: Halloween clumps made about the other players

}  // namespace coop::world_relay_sync
