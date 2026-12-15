// coop/dev/food_tick_drill.h -- the food tick gate on the food classes not yet run with it (flag food_tick_drill).
// Dev layer: drives the game through ue_wrap and the drill chat; it changes no shipped path.
//
// HOST: once slot 1's puppet stands, lays a cooking food, a fish and a coffee cup before it. CLIENT: counts, one copy
// after another, the ticks the gate refused on that copy and those that ran. The host says `rig: VERDICT food-tick`:
// PASS when each copy's tick was refused and none ran. Red: food_tick_gate_off=1 on the client. Lines tagged
// [FOOD-TICK]. Game thread.

#pragma once

namespace coop::net {
class Session;
}

namespace coop::dev::food_tick_drill {

void Tick(coop::net::Session* s);
void OnDisconnect();

}  // namespace coop::dev::food_tick_drill
