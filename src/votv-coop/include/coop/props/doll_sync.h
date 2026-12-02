// coop/props/doll_sync.h -- the ragdolls (ragdoll_C's kinds: corpses, body bags, the bunny doll) are the host's, on every peer.
// Gameplay/network layer (principle 7).
//
// A ragdoll is not a prop: no prop lane named it, so each peer's lay and fell on its own machine, one a player dragged stood
// where it did there alone, and a creature's corpse (made on the host, where creatures die) was the host's alone. The
// player's own ragdoll (playerRagdoll_C) is its own lane's. The message carries the class, so a client makes one it lacks. A doll is known by its save key (a new one
// takes a synthetic key on the host, coop/props/prop_synth_key), so the copies every peer loads from the save are one doll.
// HOST: each doll's place goes to every client (DollPose) when it moves, ten times a second at most, and to a joiner; a
// doll's end goes too. CLIENT: a doll it lacks is made with the host's key; each copy keeps its own ragdoll physics (its
// limbs fall as they do) and is put at the host's place when it strays past 30 cm or comes to rest. A client dragging a
// doll drives it: its place goes to the host while it holds it, which puts its copy there and sends it on. Game thread.

#pragma once

#include <cstdint>

namespace coop::net {
class Session;
struct DollPosePayload;
}  // namespace coop::net

namespace coop::doll_sync {

// Cache the session. Idempotent.
void Install(coop::net::Session* session);

// Per pump tick: HOST its dolls' places; CLIENT its drag. Game thread.
void Tick(coop::net::Session& session);

// A doll's place from `senderSlot`: HOST a client's drag, CLIENT the host's.
void OnPose(const coop::net::DollPosePayload& p, int senderSlot);

// HOST: every doll, to a joiner at its world-ready.
void SendJoin(int slot);

// The session ended: everything is forgotten.
void OnDisconnect();

}  // namespace coop::doll_sync
