// coop/player/chair_seat.h -- a player sitting on a chair is seated on that chair on every peer, and the host owns who
// sits where.
//
// The game's sit (mainPlayer_C::sit, from a sitBox_C's use) attaches the sitter to the chair at the box's `sitting`
// location; its unsit stands it up again. Each peer reads its own player's `sittingOn` for those edges. HOST: it files
// its own sit and judges a client's (ChairSeatIntent): within reach, the chair free and held by no other player. It sends
// every seat to every peer (ChairSeatState), and tells a sitter to get up (op 2) when it refused the sit or another player
// takes the chair in hand. EVERY PEER: another player's body sits on its own copy of the chair through the seat owner
// (coop/player/puppet_seat), under the key `chair:<eid>`, in the AnimBP's seat pose, and moves with the chair. Game thread.

#pragma once

#include "ue_wrap/core/types.h"

#include <cstdint>

namespace coop::net {
class Session;
struct ChairSeatPayload;
}  // namespace coop::net

namespace coop::chair_seat {

// A use press aimed at one of a prop's own sit boxes on a prop that carries more than one: the player sits on the box
// he aimed at (the game would seat him on the nearest), and a cushion another player holds refuses before anything moves
// -- no stand-up, no clip. False when the game's own sit should keep the press. Game thread.
bool OnAimSit(void* player, void* aimed);

// Whether a slot other than `exceptSlot` holds that seat. The host's own table on the host, the last state on a client.
bool SeatTaken(uint32_t eid, int seat, int exceptSlot);

// The element id a seat is filed under for that prop, 0xFFFFFFFF when it has none.
uint32_t EidOfProp(void* prop);

void Install(coop::net::Session* session);

// The local player's sit and stand edges; the host's chair-held test. Once per pump tick.
void Tick();

// HOST: a client's sit or stand. `slot` is the sender's.
void OnIntent(int slot, const coop::net::ChairSeatPayload& p);

// CLIENT: the host's seat change or its word to get up.
void OnState(const coop::net::ChairSeatPayload& p);

// HOST: every seat, to a joiner at its ready edge.
void SendJoin(int slot);

// HOST: the slot's player left; its seat goes with it.
void OnPeerLeft(int slot);

void OnDisconnect();

// A puppet's chair pose (coop/player/remote_player): on a chair the source sits at the seat, its capsule there and
// attached to the chair, so the stream's pose is the seat's and the AnimBP's seat pose (the ATV's, which a kerfur rides
// in) shows it, applied on the seated bit's edges; a seat owner (an ATV's or a chair's own) sets the pose itself.
// The pose each puppet holds is latched here by its actor. True while it sits on a chair. Game thread.
bool PuppetPose(void* actor, bool seatOwned, bool seatedBit);
// The puppet's AnimBP no longer holds the seat pose (its actor is destroyed, or a ragdoll's restore stood it up). Game thread.
void ForgetPose(void* actor);
// Where a chair-seated puppet's body is drawn: the seat pose draws it 145 cm above its actor and its hips 80 cm behind,
// as the ATV's seat does (ue_wrap/devices/atv_passenger_seat), so the actor goes that far below and ahead of `at`.
ue_wrap::FVector SeatedBodyAt(ue_wrap::FVector at, float yawDeg);

}  // namespace coop::chair_seat
