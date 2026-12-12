// ue_wrap/actors/furfur.h -- the Furfur (wendussy_C): the demon that stalks from afar and fades once it is spotted.
//
// Its sight test (`sens`) traces from it to player 0's camera each frame and, once it is spotted, runs `disappear`: a
// totem, two bones (prop_c rows g_bone_0 and g_bone_2) and a wendigoDreamer_C when it was on screen, then its `vis`
// timeline runs back, and at its end the body hides (or ends, when `onetime`) and moves on. Game thread.

#pragma once

#include "ue_wrap/core/types.h"

namespace ue_wrap::furfur {

// The class, once loaded. False until then.
bool EnsureResolved();

bool IsFurfur(void* obj);

// AActor::WasRecentlyRendered(0.1), the test its `disappear` makes for the dreamer. False when it could not be read.
bool WasSeen(void* actor);

// Its bHidden: true while it is away between sightings. False when it could not be read.
bool IsHidden(void* actor);

// Its `vis` timeline run back from its end, as `disappear` ends: the fade, then the hide and the move at its finish.
bool Fade(void* actor);

// Its own `disappear`, run on it.
bool Vanish(void* actor);

// The two bones its `disappear` drops, at `at` (half a metre up, a random turn each, each ending in 30 minutes), as
// the game drops them. The count spawned.
int DropBones(const FVector& at);

// The totem its `spawnTotem` plants (prop_wtotem_1_C, row wtotem_0..2): on the ground 2 to 20 m from `at`, behind the
// view at `eye` facing `fwd`, tilted and sunk a little. Up to six tries; true when one stands. `worldCtx`: a live actor.
bool DropTotem(void* worldCtx, const FVector& at, const FVector& eye, const FVector& fwd);

// The live, shown Furfur nearest `at` within `maxCm`, or null.
void* NearestShown(const FVector& at, float maxCm);

}  // namespace ue_wrap::furfur
