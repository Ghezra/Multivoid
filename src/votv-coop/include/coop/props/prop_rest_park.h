// coop/props/prop_rest_park.h -- a client's copy of a resting prop stays where the host's rests, with no physics of its own.
//
// A copy that simulates moves by itself: its player walks into it, a thin copy sinks through what it lies on, a stack gives way
// here and not on the host. The host's rest correction (prop_rest_sync) then asks after the fact and gives up after three tries a
// minute (issue #87: items fell through a bench on the client only). With client_park_rest on, a CLIENT holds the copy at the
// host's pose instead: at a host stream's End (prop_drive_stream), at a rest row (prop_rest_sync), at a new mirror's birth and at
// another player's let-go. It is held by its axis lock, asleep (coop/props/copy_lock), and answers the game as a free one does:
// this player's hand takes it as it takes any prop. A lock another lane takes off (a hit, a correction) ends the hold, and the
// host's rest is asked for once the copy is still. The host's stream moves it, and every push of it is the host's puppet's.
// A copy no lock holds (attached, ridden, skinned, an end of a nail) is parked with its simulation off. A prop answers the look
// only while it simulates (coast_grab), so a parked one this player looks at, or begins to grab, is given its physics asleep at
// the host's pose; a hand that takes it owns it, and one looked away from is held again at that pose. A guard re-parks any
// parked copy that the game's own script set simulating again, counted by class. Game thread.

#pragma once

#include "ue_wrap/core/types.h"

namespace coop::net {
class Session;
}

namespace coop::prop_rest_park {

// CLIENT with client_park_rest on, in a running session.
bool On();
// The switch alone, either role. On the HOST it means its clients park, so a puppet's touch is a push the host streams
// (body_push's settle watch), not a claim its client will send.
bool FlagSet();

// CLIENT: `actor` rests where the host's does; it is parked here at its current pose, which the caller has just written. A copy
// this player's hand holds, or that this client syncs, is left alone, and a part of the base computer
// takes its lock instead (coop/props/copy_lock). Idempotent: a parked copy takes the new pose.
void ParkAtRest(void* actor);

// Whether `actor` is held at rest here (and not given to this player's look), and whether its lock is what holds it.
bool IsParked(void* actor);
bool IsLocked(void* actor);

// CLIENT: this player looks at, or begins to grab, `actor`: a parked copy gets its physics, asleep at the host's pose. True when
// it was parked here.
bool YieldToLook(void* actor);

// CLIENT: this player's hand begins to take `actor`. The parked copies touching it (but what it stands on), and those
// resting on or in each of them up to 8 deep, are no longer parked here and get their physics, so none pins the taken prop
// or is struck by it; the host's stream or rest pass parks each again where the host's copy comes to rest.
void FreeStackOn(void* actor);
// The same, by touch, ticked: while this player's hand grabs a prop, or the prop it last held still moves after the let-go,
// every parked copy that prop comes within a few cm of gets its physics (and what rests on or in that copy), so a carried or
// dropped prop knocks into copies as it would into the host's; and so does this player's own body as it walks, but for what
// it stands on, so its push is the game's and body_push's claim streams it. Called from Tick.

// CLIENT: a vacuum's pull reaches these now (coop/props/vacuum_pull): every parked copy within `radius` of `at`, and with `aim`
// only those ahead of it within `aimCm` of its line, is given its physics, and what rests on or in each.
void FreePulled(const ue_wrap::FVector& at, float radius, const ue_wrap::FVector* aim, float aimCm);

// CLIENT: this client begins to author `actor` (a ride, a beam, a push it claims): a copy parked here gets its physics back
// and is parked no longer. A copy that takes no lock, as one a player sits on, is parked with its physics off, and a claim
// that freed the lock alone left the rider on a sled that did not move.
void GiveUpToAuthor(void* actor);

// A drive or a hand now moves `actor`: it is no longer parked at rest here.
void Forget(void* actor);

// Per tick: the role, the yielded copies (taken by the hand, or parked again once looked away from), and the guard's sweep.
void Tick(coop::net::Session& session);

// Session teardown: every parked copy is given back its physics, as its flags leave it.
void OnDisconnect();

// What a drill reads.
struct Stats {
    unsigned parked = 0;    // copies held at rest now
    unsigned locked = 0;    // of those, by their lock
    unsigned yields = 0;    // given to this player's look or grab
    unsigned reparks = 0;   // a guard's re-park of a copy something set simulating
};
Stats StatsNow();

}  // namespace coop::prop_rest_park
