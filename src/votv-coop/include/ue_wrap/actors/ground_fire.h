// ue_wrap/actors/ground_fire.h -- engine access for the ground fire (fire_C): the two values its spawner writes between
// BeginDeferredActorSpawnFromClass and FinishSpawningActor, `fuel` and `boxExtent`, which its BeginPlay hands to the
// flammable component it adds (fire_C's bytecode). No network logic: coop::bed_fire carries a client's fire to the host.

#pragma once

#include "ue_wrap/core/types.h"

namespace ue_wrap::ground_fire {

// True iff `obj` is a fire_C.
bool IsGroundFire(void* obj);

// `fire`'s location, `fuel` and `boxExtent`. False when it is not a live fire_C or a field did not resolve. Game thread.
bool Read(void* fire, FVector& location, float& fuel, FVector& extent);

// A fire_C at `location` with `fuel` and `extent` written before its BeginPlay, as cig_C's spawn writes them. The new
// fire, or null. Game thread.
void* Spawn(const FVector& location, float fuel, const FVector& extent);

}  // namespace ue_wrap::ground_fire
