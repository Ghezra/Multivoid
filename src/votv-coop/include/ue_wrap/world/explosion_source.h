// ue_wrap/world/explosion_source.h -- the VOTV classes whose own Blueprint spawns an explosion_C when
// its fuse, flight or burn ends, named by kind. Engine facts only: which class each kind is.
#pragma once

#include <cstdint>

namespace ue_wrap::explosion_source {

// Eight classes that spawn an explosion_C of their own.
enum class Kind : uint8_t { None, Rocket, Sticky, Grenade, Pipebomb, Player, PoopGrenade, SoapGrenade, Fireball };

// prop_rocket_C, prop_stickybomb_C, prop_grenade_C, prop_pipebomb_C, mainPlayer_C, prop_grenade_poop_C,
// prop_grenade_soap_C, fireball_C (the fireball gun's); null for None.
const wchar_t* ClassName(Kind k);

// The kind whose class is `cls`: a class held by Resolve is compared by pointer, one not held yet by the class's own
// name. A child class takes its nearest listed parent's kind only for a thrown explosive (the sticky pipe bomb is a pipe
// bomb); a rocket's child is no source (prop_moabRocket_C derives from prop_rocket_C and is the radar lane's). None
// for any other class, and for null. Game thread.
Kind KindOfClass(void* cls);

// Each class by object_index::ClassByName once the index backlog is empty, re-resolved when the index's listing
// changes (a class unlisted since the last call is looked up again); never a walk. Cheap once all are held.
// Game thread.
void Resolve();

// Whether `actor` is a prop whose own `broken` or `broken_fire` spawns an explosion_C: the bomb barrel, the gas cans, the
// bomb bottle, the helium balloon, the exploding crystal and the explosive drive, or a class under one. The vending
// machine is not here, since its break spills its stock too. A walk of the class chain by name. Game thread.
bool BlastsWhenBroken(void* actor);

// Forget every held class, so the next Resolve looks them up again. Game thread.
void Reset();

}  // namespace ue_wrap::explosion_source
