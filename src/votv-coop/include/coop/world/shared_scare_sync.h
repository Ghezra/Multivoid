// coop/world/shared_scare_sync.h -- scares and flickers that ran for each player alone, made one for all.
//
// 0.9.0n. Each of these read player 0 or rolled on every machine, so each player met their own:
//   - the toilet Duende (shitDuende_C) fades once its machine's camera sees it. Every machine keeps its copy on the
//     toilet (coop/world/screen_visit_sync), and now the first player to see one fades all: the host's fade is sent
//     (kCueDuendeFade) and a client's sight asked of the host (AnomalyAsk op 10).
//   - the green-fire puddle (puddle_C) is the host's alone, mirrored on every peer by the NPC lane. It chases the player
//     nearest its birth (its player-0 reads served, coop/creatures/served_player); when it reaches a client, that client
//     is sent kCuePuddleSink and a puddle of its own rises at its feet to sink it, as the game's does, and the host's
//     ends. A mirror never moves or despawns on its own.
// Game thread.

#pragma once

// More of them:
//   - the low-power flicker (ticker_flickerer_C) and the lamp blinker (lampBlinker_C) roll on the host alone: each
//     flick of the light roots (kCueFlicker) and each lamp whose blink took, a ceiling lamp or a lamp post
//     (kCueLampBlink), is sent.
//   - the alien noisers (noiser_C, the alienSounds event) are the host's, mirrored by the NPC lane; the three walk about
//     one player, picked at random as the first is born, and go when that player sees one. Each noise is sent
//     (kCueNoiserSound) and a mirror makes none of its own.

#include <cstdint>

namespace coop::net {
class Session;
struct EventCuePayload;
}  // namespace coop::net

namespace coop::shared_scare_sync {

inline constexpr uint32_t kCueDuendeFade = 197;   // the Duende at the place fades: a player saw it
inline constexpr uint32_t kCueFlicker = 198;      // the low-power flicker: every light root flicks
inline constexpr uint32_t kCueLampBlink = 199;    // the lamp at the place blinks
inline constexpr uint32_t kCueNoiserSound = 200;  // the noiser at the place makes its noise
inline constexpr uint32_t kCuePuddleSink = 201;   // the host's puddle caught this player at the place

// [dev] shared_scares_off (the drill's red): each player meets their own, as before.
bool Active();

void Install(coop::net::Session* session);
bool OnCue(const coop::net::EventCuePayload& p);
// HOST: a born puddle chases the player nearest `at` (world_relay_sync's birth watch calls it).
void OnHostPuddle(void* puddle, float x, float y, float z);
// HOST: slot `slot` saw the Duende at the place (AnomalyAsk op 10).
void OnDuendeAsk(uint8_t slot, float x, float y, float z);
void OnDisconnect();

// Instruments (the shared probe): cues sent (host), applied here (client).
uint32_t DevSent();
uint32_t DevApplied();
// The players a noiser's player may be, by slot bit: what the shared probe checks against who lives.
uint64_t DevTargets();

}  // namespace coop::shared_scare_sync
