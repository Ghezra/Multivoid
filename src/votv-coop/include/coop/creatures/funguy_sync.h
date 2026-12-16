// coop/creatures/funguy_sync.h -- the Mushroom Duende is the host's.
//
// The gamemode's tickerFunguy mints a Duende (npc_funguy_C) in the ground at a random map point; its timers roll its wake
// (`awake`: out of the ground, the jump montage, its landing digs a dirt hole and mints mushroom spawners), its pawn sense
// starts its run, its knockout radius punches a player it touches, and its despawn timer ends it. Each copy ran all of it
// for its own machine, so every player saw a Duende of their own wake, dig and leave. HOST: its Duende runs as in single
// player and crosses on the NPC lane; its hole crosses on the bury lane, its mushrooms as props, its punch on a client's
// body is delivered to that client (coop/creatures/creature_hit). CLIENT: the mirror's graph is refused whole
// (coop/creatures/npc_mirror_brain) and its BeginPlay's mesh attach reproduced (ue_wrap/actors/funguy). The host's wake
// (kCueAwake) and each voice it plays (kCueVoice + its mode) are sent at the Duende's place and shown on the copy standing
// there; its jump montage crosses on coop/creatures/npc_montage_relay. Game thread.

#pragma once

#include <cstdint>

namespace coop::net {
class Session;
struct EventCuePayload;
}  // namespace coop::net

namespace coop::funguy_sync {

inline constexpr const wchar_t* kFunguyClass = L"npc_funguy_C";
inline constexpr uint32_t kCueAwake = 166;  // the Duende's place: it woke
inline constexpr uint32_t kCueVoice = 167;  // 167, 168, 169: the Duende's place, its voice mode 0, 1 or 2 played

// [dev] funguy_park_off (the nisse drill's red): the Duende is no parked family and nothing is sent, as before.
bool Active();

void Install(coop::net::Session* session);

// The host's watches on the Duende's wake and voice, retried until registered. Game thread, once a tick.
void Tick();

// CLIENT: a kCueAwake or kCueVoice cue; false for any other cue.
bool OnCue(const coop::net::EventCuePayload& p);

void OnDisconnect();

// Instruments (the entity probe's nisse mode): wakes and voices sent (host), shown here (client).
uint32_t DevWakesSent();
uint32_t DevVoicesSent();
uint32_t DevWakesShown();
uint32_t DevVoicesShown();
uint32_t DevPunches();   // host: the Duende's knockouts of a client's body

}  // namespace coop::funguy_sync
