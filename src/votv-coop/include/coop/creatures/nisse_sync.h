// coop/creatures/nisse_sync.h -- the Nisse are the host's.
//
// The Christmas tree (prop_xmastree_C) mints three Nisse (tomtenisse_C) beside itself in its `woken`, when its player
// slept through midnight; bedEvent_C runs it on each machine for that machine's own player, so each player's Nisse
// were their own and the host's reached no one. HOST: the tree and the vengeful soul (nisse_soul_C) are catch sources,
// and the Nisse cross as world-actor mirrors. CLIENT: its tree's `woken` is cancelled and, when its own player slept
// through midnight, asked of the host (AnomalyAsk op 2, coop/world/anomaly_ask); the host marks its tree's night and
// runs its `woken`, whose own date and soul checks still decide. A client's swing at a Nisse is a hit intent
// (coop/creatures/hit_target_creature). The tree's midnight gifts (its tick's `spawnGifts`, while its player sleeps)
// are the host's too, once a night: a client's is cancelled and asked of the host (AnomalyAsk op 4), and the host
// runs its tree's for its own sleep or the first ask of that day number, refusing any other. Game thread.

#pragma once

#include <cstdint>

namespace coop::net {
class Session;
struct EventCuePayload;
}  // namespace coop::net

namespace coop::nisse_sync {

// A Nisse's own acts are the host's: its despawn (every 10 s, once GetPlayerCameraManager(0) is 10 m off or the night is
// over) is served the nearest player (coop/creatures/hunt_target), and a client's copy runs none of its timers (its
// despawn, its door opening, its sight and its walk are refused there, coop/world/spawn_authority). Its look, set at its
// birth by the minting tree or soul, is sent when the host's begins play (kCueBlue, kCueGift, kCueCarry, at its place) and
// put on the copy standing there; its drop of what it carries (scatter, dropGift) is sent as kCueDrop.

inline constexpr const wchar_t* kNisseClass = L"tomtenisse_C";
inline constexpr uint32_t kCueBlue = 170;   // the Nisse's place: it wears the blue look
inline constexpr uint32_t kCueGift = 171;   // the Nisse's place: it wears the gift look and carries
inline constexpr uint32_t kCueCarry = 172;  // the Nisse's place: it carries (the soul's thief)
inline constexpr uint32_t kCueDrop = 173;   // the Nisse's place: it dropped what it carried
inline constexpr uint32_t kCueThiefProp = 195;  // x: the eid of the prop the thief carries; y, z: the thief's x, y

// [dev] nisse_look_off (the nisse drill's red): the Nisse's despawn reads the host, a copy runs its timers, nothing is sent.
bool LookActive();

// CLIENT: a Nisse look or drop cue; false for any other cue.
bool OnCue(const coop::net::EventCuePayload& p);

// Instruments (the entity probe's nisse mode): looks and drops sent (host), put on a copy here (client).
uint32_t DevLooksSent();
uint32_t DevLooksShown();
uint32_t DevDropsSent();
uint32_t DevDropsShown();

void Install(coop::net::Session* session);

// The watch, retried until registered. Game thread, once a tick.
void Tick();

// HOST: a client's player woke with its tree's night marked (AnomalyAsk op 2).
void OnWokenAsk(uint8_t senderSlot);

// HOST: a client's player slept through midnight with its tree up (AnomalyAsk op 4).
void OnGiftsAsk(uint8_t senderSlot);

// Instruments (the entity probe's xmasgifts mode): gifts asked of the host, runs the host let through, runs refused.
uint32_t DevGiftsAsked();
uint32_t DevGiftsRun();
uint32_t DevGiftsRefused();

void OnDisconnect();

}  // namespace coop::nisse_sync
