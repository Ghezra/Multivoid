// coop/creatures/erie_hunt_sync.h -- the Erie zone's rise and the angry flesh's hunt are the host's, for every player.
//
// The Erie zone (erieZone_C, placed in the map) eats a buried garbage bag when GetPlayerPawn(0) stands within 10 m, plays
// its plush's rise and births the dirt hole and the Erie plush. Its tick runs on the host alone (coop/world/spawn_authority)
// and is served the nearest player (coop/creatures/hunt_target), so a client by the zone wakes it; the rise, a montage on
// the zone's own component, is sent to every client (kCueZoneRise when it starts, kCueZoneDone when the host's plush is
// born) and played there on its copy of the zone, with the zone's sound for a player near it.
//
// The angry flesh (npc_angryErieFlesh_C) grows a flesh trail toward GetPlayerPawn(0) and kills the player its trail's tip
// touches: a 40 cm sphere, then a punch on lib.getMainPlayer, a black screen, a pause and the menu. HOST: it is served the
// nearest living player (hunt_target); its kill sphere keeps only that player's body (coop/player/puppet_identity asks
// KillTarget), its punch on a client's body is delivered to that client (coop/creatures/creature_hit), and the flesh then
// ends on the host before its black screen, pause and menu run there. A switch of target restarts its walk and is sent
// (kCueAngerTarget). CLIENT: a copy's kill sphere keeps no body, so only the host's flesh kills; a copy's trail grows toward
// the player the host's hunts. Game thread.

#pragma once

#include <cstdint>

namespace coop::net {
class Session;
struct EventCuePayload;
}  // namespace coop::net

namespace coop::erie_hunt_sync {

inline constexpr uint32_t kCueZoneRise = 163;     // the zone's place: its rise starts
inline constexpr uint32_t kCueZoneDone = 164;     // the zone's place: its plush is born, the rise ends
inline constexpr uint32_t kCueAngerTarget = 165;  // x: the slot the host's angry flesh hunts

inline constexpr const wchar_t* kAngerClass = L"npc_angryErieFlesh_C";
inline constexpr const wchar_t* kZoneClass = L"erieZone_C";

void Install(coop::net::Session* session);
void Tick();
void OnDisconnect();

// Whether this module runs ([dev] erie_hunt_off: not, as before).
bool Active();

// The body the angry flesh `flesh` may kill on this machine: on the host the player it is served (the host's own player
// for slot 0); on a client none. Game thread.
void* KillTarget(void* flesh);

// HOST: hunt_target switched `flesh` to `slot`. Game thread.
void OnAngerServed(void* flesh, uint8_t slot);

// HOST: a montage started on `owner`'s component (coop/creatures/npc_montage_relay); true when it is a zone's rise, sent
// here. Game thread.
bool OnZoneMontage(void* owner);

// A deferred spawn whose source is `src` (coop/creatures/npc_world_enum). HOST: a zone's plush ends its rise. Game thread.
void NoteSpawn(void* src, void* spawned, bool host);

// CLIENT: a cue of this module, played; false for any other. Game thread.
bool OnCue(const coop::net::EventCuePayload& p);

// [dev] counters for the drill.
uint32_t DevRisesSent();
uint32_t DevRisesPlayed();
uint32_t DevAngerKills();
uint32_t DevTargetAnswers();

}  // namespace coop::erie_hunt_sync
