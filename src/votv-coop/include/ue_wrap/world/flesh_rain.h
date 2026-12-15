// ue_wrap/world/flesh_rain.h -- the flesh rain event (event_fleshRain_C). The day cycle's hour pulse spawns one at the
// origin with p 0.0001, no field written; its begin play sets the event on, and after 5 s plays two 2D sounds and a world
// camera shake at GetPlayerCameraManager(0), then after 5 s more walks its counter `i` down, one step per 0.2 s, each step
// a garbage clump (chip type 5, a 120 s life) 100 m above a random point within 150 m of that camera. Below 0 it sets the
// event off and destroys itself. Engine access only. Game thread.
#pragma once

namespace ue_wrap::flesh_rain {

// The split spawn at the origin, as the day cycle makes it: Begin returns the actor before its begin play, or null;
// Finish runs its begin play. With `clumps` false, `i` is written 0 first, so the rain plays its intro (the event on,
// the sounds and the shake) and ends without a clump; when `i` cannot be written the rain is destroyed unbegun. False
// when the spawn failed or the rain was destroyed.
void* Begin();
bool Finish(void* rain, bool clumps);

}  // namespace ue_wrap::flesh_rain
