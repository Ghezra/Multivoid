// ue_wrap/actors/sleep_event_actors.h -- engine access for the eventer's sleep events and the gamemode's dreamers (see
// coop/world/sleep_events for what they do). No network logic.

#pragma once

#include "ue_wrap/core/types.h"

namespace ue_wrap::sleep_event_actors {

// The first live bedEvent_C, or null; its place is where a wake takes the bed and the player. One object walk: at a
// wake edge only. Game thread.
void* FirstBedEvent();
// The first live event_arirTreehouseSleep_C, or null. Game thread.
void* FirstTreehouseSleep();

// Where the treehouse event sends its waker: the treehouse's spawnPillow4_5, 100 cm up (its wokeup's bytecode). False
// when no treehouse_C stands or the component does not read. Game thread.
bool TreehousePillowAt(FVector& out);

// The bed event's move of `bed`: to `at` and `rot`, then the bed's setPropProps(false, false, false, false) (bedEvent_C's
// woken). False when a step did not run. Game thread.
bool MoveBed(void* bed, const FVector& at, const FRotator& rot);

// The gamemode's `dreamers`: how many live ones it holds, and the first. Game thread.
int DreamerCount();
void* FirstDreamer();

}  // namespace ue_wrap::sleep_event_actors
