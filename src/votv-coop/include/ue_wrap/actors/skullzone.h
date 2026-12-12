// ue_wrap/actors/skullzone.h -- the skull ritual's zone (skullzone_C): finding it and running its two edges.
//
// skullzone_C counts the simulating prop_sskull in its sphere every 10 s from BeginPlay (gatherSkulls); at 7 its
// Activate sets the event, marks it `active` and makes the skulls heavy, damped and past interaction; its tick then
// spirals them and, once its `al` fills, bhole shows the hell portal, plays its 2D sound, starts the void timeline and
// a second later progresses the hellportal achievement. coop/world/skullzone_sync makes those the host's. Game thread.
#pragma once

namespace ue_wrap::skullzone {

// The level's zone, or null.
void* Find();

// Whether `zone` is active (its `active` field).
bool IsActive(void* zone);

// The zone's own Activate and bhole. False when the function does not dispatch.
bool CallActivate(void* zone);
bool CallBhole(void* zone);

}  // namespace ue_wrap::skullzone
