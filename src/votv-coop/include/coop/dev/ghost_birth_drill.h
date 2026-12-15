// coop/dev/ghost_birth_drill.h -- [dev] a prop a client's own world logic spawns reaches the host, or stays a ghost.
//
// A client's ambient prop birth that is no drop, no player's spawn and no listed fresh birth leaves the drop intent's drain
// as `not-a-place-nor-whitelisted-birth`: it is neither sent nor removed, a ghost on that client beside whatever the host
// makes (coop/props/prop_drop_intent). ghost_birth_drill=<arm> on BOTH peers (with prop_birth_key_probe=1 on the client)
// fires one such trigger on the client the way the game does, once the host has counted, and reads the drain's verdict.
// The host says `rig: VERDICT ghost-birth`: PASS when the birth reached the host (accepted, or one more of the class
// there) and no ghost stayed, FAIL when one did. A bound only says INVALID.

// The arms:
//   cig -- a lit joint's (cig_boof_C) `dropped` spawns prop_boof_C, kept as a prop only when the inventory refuses it;
//   poo -- effect_poo_C's audio end spawns prop_poo_Child_C at the player (poo_red leaves the drain's admission out);
//   tpchamber -- trigger_tpChamberSpawn_C.runTrigger spawns the chamber: refused on the client while the host's own runs,
//          and the client must hold the host's copy (tpchamber_red leaves the refusal out);
//   rune, waterrune -- the host's rock (prop_rock_C, named rock) falls into airRuneBox_C or waterRuneTrigger_C, whose
//          overlap swaps it for a rune: PASS when the host made one and the client holds that one, no rune of its own.

#pragma once

namespace coop::net { class Session; }

namespace coop::dev::ghost_birth_drill {

// Advances this peer's steps; a latched read when off. Game thread.
void Tick(coop::net::Session* s);

// The session ended: the drill starts over.
void OnDisconnect();

}  // namespace coop::dev::ghost_birth_drill
