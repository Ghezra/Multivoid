// coop/creatures/kerfus_wheel.h -- the plain kerfur's wheel, an actor of its own (prop_kerfurWheel_C) that every machine
// spawns for its own copy and no lane carries. What crosses is the Kerfus's body, so here the wheel follows the body.
//
// The wheel hangs on the body by a physics constraint, which does not bring it along when a stream sets the body into
// place with its physics off (Ghezra/Multivoid issue 20: 18 to 43 m behind). So on every machine, the host's too while a
// client drags the Kerfus: while the body does not simulate, the wheel's physics are off and it is attached to its slot;
// once the body simulates again -- rested, looked at, or taken here -- the wheel is freed and is the game's own.
//
// A hand can take the Kerfus by its wheel. That is a hold of the Kerfus: the body's pose and release cross
// (coop/player/local_streams), a look at the wheel wakes the body as a look at the body does (coop/props/coast_grab), and
// who asks what a hand holds asks InHand here. Game thread.

#pragma once

namespace coop::kerfus_wheel {

// One Kerfus's tick, on the host (kerfus_state) and on a client (kerfus_brain): the wheel attached or freed, as above.
void Tick(void* kerfus);

// `actor`, any prop, was just given its physics for this player's hand: a Kerfus's wheel is freed at once, not a tick later.
void WakeWith(void* actor);

// The Kerfus whose wheel `actor` is; any other actor, null too, is returned as given.
void* BodyOr(void* actor);

// Whether `player`'s hand holds `actor`, a Kerfus by its wheel included; and that hand's let-go of it.
bool InHand(void* player, void* actor);
bool LetGo(void* player, void* actor);

// The session's end: every attached wheel gets its physics back.
void OnDisconnect();

bool Red(const char* arm);  // [dev] kerfus_wheel_red

}  // namespace coop::kerfus_wheel
