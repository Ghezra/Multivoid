// coop/dev/blink_drill.h -- a blinking oil lamp's flicker is the host's roll (blink_drill=1, set on BOTH peers). Dev layer:
// drives the game through ue_wrap and the drill chat; it changes no shipped path.
//
// HOST: once the client is ready, spawns a prop_lamp_blinker_C two metres ahead, lit, and waits until its copy has gone
// dark five times (coop/props/prop_act_switch's counts), then says so. CLIENT: says ready, and two seconds after the
// host's word says how often its copy went dark by the host's state and by its own roll. The host says
// `rig: VERDICT blink` PASS when the client showed the host's flickers and rolled none of its own. Red: lamp_blink_own=1
// (the client's own `T` runs). Lines tagged [BLINK].

#pragma once

namespace coop::net {
class Session;
}

namespace coop::dev::blink_drill {

void Tick(coop::net::Session* s);
void OnDisconnect();

}  // namespace coop::dev::blink_drill
