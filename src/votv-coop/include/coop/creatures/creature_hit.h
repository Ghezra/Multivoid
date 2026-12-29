// coop/creatures/creature_hit.h -- what a creature is, for the code that judges a hit on a player.
//
// The one place that knows it: an actor is a creature when the element registry names it an Npc element, or a prop of a
// parked family (the murder kerfur) -- the real creature on the host, its mirror on a client. coop/player/player_damage
// asks it for the caller of a hit and delivers only a hit whose creature's family is parked
// (coop/creatures/npc_mirror_brain.h): that family's mirror makes no hit of its own, so the host's hit is the only one. A
// family whose mirror still hits keeps today's pair of hits and is never delivered. Game thread.

#pragma once

namespace coop::creature_hit {

// Is `actor` a creature (npc_mirror_brain::CarriesFamily of its element). False for null and for an actor with no
// element.
bool IsCreature(void* actor);

// Is `actor` a creature of a parked family (npc_mirror_brain::IsParkedClass of its class), a walking mannequin, which
// crosses as a prop with its copy's damage timer off, a Rozital's shot, whose shooters fire none on a client, or a
// Firetank or its flame, whose copy burns nobody, the Grays' controller, whose knock-down runs on the host alone, or the
// Thunder Wisp's zap, which its parked mirror never makes, or the Killer Birch, whose mirror never ticks, or a laser (the
// angry bunny's or a dodecahedron's), whose copy never shoots on a client, or the murderfur, a prop whose copy's tick,
// attack and damage events are refused on a client?
bool IsDelivered(void* actor);

// Is `actor` a laser, the angry bunny's (doohickeyLazer_red_C) or a dodecahedron's (doohickeyLazer_C)?
bool IsLaser(void* actor);

// Is `actor` a goose plush's Rufus (rufus_C), whose grab's damage the host delivers to the player it holds (unless the
// rufus_hunt_off flag is set)?
bool IsRufus(void* actor);

}  // namespace coop::creature_hit
