// coop/creatures/kerfur_hold_sync.h -- an Omega's carried object and murder mode on every peer, and a client's take_object.
//
// HOST: after each of an Omega's own writers (holdObject_kerf, dropObject, Dest, startKill, sitOnCar, getOffCar), its
// held prop (holdObject, attached to its grabPivot) and murder mode (`kill`, set by startKill: the axe shown, the face
// angry, the game's event set) and its seat on an ATV (its animation's isOnATV, which the ATV sets on the host's alone)
// are read, and a change goes to every client
// (KerfurHoldState), the whole set to a joiner at its world-ready. CLIENT: the copy of the held prop is attached to the
// copy of the Omega's grabPivot, and a copy whose host is in murder mode runs its own startKill.
// A client's take_object (the radial's give or take back) is cancelled at the seat (kerfur_command_seat) and asked of
// the host (KerfurHoldAsk). Give: the hand's item record travels; the host builds it in the puppet's hand
// (hand_carry::HandScope) and runs the Omega's own holdObject_kerf for that puppet, and answers whether it took it
// (KerfurHoldAnswer); the client then destroys its item. Take back: the host captures the held prop's record, ends it and
// answers with the record; the client makes the item and puts it into its own inventory, as the game's take back does.
// Game thread.

#pragma once

#include <cstdint>

namespace coop::net {
class Session;
struct BlobChunkPayload;
struct KerfurHoldStatePayload;
}  // namespace coop::net

namespace coop::kerfur_hold_sync {

void Install(coop::net::Session* session);
void Tick();

// CLIENT, at the seat: a take_object on the copy `omega`. True when it was asked of the host (the seat cancels the
// local run), false to leave it alone (no session, the copy has no eid).
bool OnClientTakeObject(void* omega);

void OnState(const coop::net::KerfurHoldStatePayload& p);              // CLIENT
void OnAskChunk(const coop::net::BlobChunkPayload& p, int senderSlot);  // HOST
void OnAnswerChunk(const coop::net::BlobChunkPayload& p);              // CLIENT

// HOST, a joiner's world-ready edge (fork_subsystems::ConnectReplayForSlot): every Omega that holds, kills or rides.
void OnPeerWorldReady(int slot);
void OnPeerLeftSlot(int slot);
void OnDisconnect();

}  // namespace coop::kerfur_hold_sync
