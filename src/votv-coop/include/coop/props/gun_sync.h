// coop/props/gun_sync.h -- a fun gun's shot is seen and heard by every player.
//
// A fun gun (prop_funGun_C and its data-only children) fires through fireBulletPrimary: line traces from the holder's
// view, each hit's damage, push, impact sound and particles and bullet hole, and the gun's fire sound and muzzle flash,
// all on the shooter's machine alone. A client's damage is the hit lane's (coop/player/hit_intent). The rest is here:
//   SHOOTER -- after each of its own hitscan shots, sends its eye, aim, pellets and spread (GunShot); a client's to
//              the host, which passes it on.
//   OTHERS  -- play the gun's fire sound and muzzle flash on their copy of the shooter's hand item, and trace each pellet
//              from the shooter's eye to leave the bullet hole and the material's impact sound and particles where it
//              lands.
//   A crossbow's bolt (crossbowBolt_C, a flying actor, not a prop) goes out as it begins (BoltShot), and every other
//   peer flies a copy of it, owned by its copy of the shooter's crossbow so its damage is refused; its push and its
//   sticking stand. The shooter's own bolt's damage is the hit lane's. Game thread.

#pragma once

#include <cstdint>

namespace coop::net {
struct GunShotAskPayload;
class Session;
struct GunShotPayload;
struct BoltShotPayload;
}  // namespace coop::net

namespace coop::gun_sync {

void Install(coop::net::Session* session);
void Tick();

void OnShot(int senderSlot, const coop::net::GunShotPayload& p);

// A thrown plunger (plungerProjectile_C) rides the bolt's message as it begins (BoltShot, kind 2): every other peer
// flies a copy, its swing and its tick refused (the tick's landing would stick a second plunger): the copy's body flies
// and ends where its flight turns. The stuck plunger the thrower's own landing leaves is the host's
// (coop/props/prop_drop_intent).
void OnBolt(int senderSlot, const coop::net::BoltShotPayload& p);

// Is `damager` a fun gun: the owner of a crossbow bolt's copy this lane flew, whose damage the hit lane refuses on
// every peer (a real shot's damager is its player). Game thread.
bool IsCopyDamager(void* damager);

// The drill's counters: this peer's own shots sent, others' shots shown here, and bullet holes left for them.
uint32_t Sent();
uint32_t Shown();
uint32_t Holes();
uint32_t Particles();
uint32_t Bolts();       // this peer's own bolts sent
uint32_t BoltCopies();  // others' bolts flown here
uint32_t Plungers();         // this peer's own thrown plungers sent
uint32_t PlungerCopies();    // others' thrown plungers flown here
uint32_t PlungersLanded();   // of those, ended here (landed or out of life)

void OnDisconnect();

// A kavotia or Igetis gun fires a shot actor (kavotiaShot_C, tentacleBallShot_C), a world actor the host mirrors; a
// client's own was its alone. CLIENT: the shot its own gun's fire made is removed and asked of the host (GunShotAsk). A
// doohickey's laser (doohickeyLazer_C) shoots in its own begin play, so its fire is refused before it is made and asked
// from the player's eyes; the host's laser is mirrored to every peer, the shooter included. A star spawner's ceiling stars
// (ceilingstars_C) go as a kavotia's shot does, and so does the erieDrag_C a held evil Erie hold's 100th hit leaves.
// HOST: a client's shot, fired within 6 m of the sender's body, five a second at most, mirrored to every peer. Game thread.
void OnGunShotAsk(int senderSlot, const coop::net::GunShotAskPayload& p);

}  // namespace coop::gun_sync
