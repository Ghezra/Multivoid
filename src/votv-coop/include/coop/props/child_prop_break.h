// coop/props/child_prop_break.h -- a level building's child prop the host breaks goes on every machine.
//
// A child-actor prop (a bunkhouse's door, a parent's ChildActorComponent spawning it on every machine) has no element and
// no shared key: prop_element_tracker refuses it, and the destroy seam sends nothing for it. Its break runs on the host
// (a client's damage on a prop it does not author is cancelled, coop/props/prop_damage_gate): `broken` or `broken_fire`
// makes what it leaves -- a bunkhouse door's loose door, a fresh birth every peer gets -- and its physicsImpact then
// destroys it. The host's copy went; every client's stood. Now the host's post watch on `broken` (and on its physicsImpact's
// fireDamage, which runs `broken_fire` and then destroys it), for a child-actor
// prop, sends ChildPropBreak with its class and its portable wire key (coop/element/portable_identity: the same on every
// machine), and a client destroys its copy of that class with that key. A client's own swing at one, which the prop hit
// target cannot claim (no element), is asked of the host here (ChildPropHitAsk) and judged as a hit intent. A joiner is sent every one broken this session at
// its world-ready, since its save load builds the door again. Game thread.

#pragma once

#include <cstdint>

namespace coop::net {
class Session;
struct ChildPropBreakPayload;
struct ChildPropHitAskPayload;
}  // namespace coop::net

namespace ue_wrap { struct FVector; }

namespace coop::child_prop_break {

// The two watches. Idempotent; caches the session.
void Install(coop::net::Session* session);

// CLIENT: this client's own swing landed on `prop`, a child prop it cannot claim by element (coop/props/hit_target_prop):
// asked of the host with the damage and the struck point. True when asked; the caller then cancels the local call.
bool AskHit(void* prop, float damage, const ue_wrap::FVector& hitLoc);

// HOST: a client's swing at a child prop: the sender's budget, then its eye and newest aim from its puppet as it arrives,
// then hit_judge's whole judge of a swing (the item, alive, reach, facing, sight, on target); a pass runs the prop's own
// addDamage with the judged damage, and its break then goes to every peer as above. Game thread.
void OnHitAsk(int senderSlot, const coop::net::ChildPropHitAskPayload& p);

// CLIENT: the host broke a child prop. Game thread.
void OnBreak(const coop::net::ChildPropBreakPayload& p);

// HOST: a client's world is ready: every child prop broken this session is sent to it.
void OnPeerWorldReady(uint8_t slot);

// Session end: the broken list belongs to one session.
void OnDisconnect();

}  // namespace coop::child_prop_break
