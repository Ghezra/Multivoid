// coop/world/award_share.h -- an achievement's or advancement's points reach the shared balance once per save.
//
// Completing one pays its award through lib_C::addPoints on the machine that completes it (ue_wrap/world/awards.h). A
// client's pay landed on its own mirror only, and was gone at the host's next balance row. Now each award is paid ONCE
// per save, whoever completes it first: a watch on lib_C::addPoints finds the award's frame up the caller chain (the
// entry's index there names it). On the HOST an award already paid in this save is cancelled, a new one is recorded
// and runs. On a CLIENT the pay is cancelled and claimed (AwardClaim, the kind and the name); the host pays its OWN
// table's award for that name unless the save has paid it, or its own save completed that advancement. The record is
// coop_awards/<slot>.txt with the player's files, a line per award, so a rejoin or a reload pays nothing twice. A client's claim
// is believed as an honest client's (a modified one can claim each award once). Game thread.

#pragma once

#include <cstdint>

namespace coop::net {
class Session;
struct AwardClaimPayload;
}  // namespace coop::net

namespace coop::award_share {

void Install(coop::net::Session* session);

// Per frame: the watch settled, and the record loaded when the host's slot changes.
void Tick();

// HOST: a client's claim, paid when the sender's world is ready, within its budget (8 at once, one per 2 s), naming an
// award this game has and that this save has not paid. The host cannot see a client's progress, so once a save is the
// cap on what a false claim gains. Refusals are counted in the lane's RefusalTally.
void OnClaim(coop::net::Session& session, const coop::net::AwardClaimPayload& p, uint8_t senderSlot);

void OnDisconnect();

struct Counts {
    uint32_t paid = 0;        // HOST: awards paid into the balance (its own and clients')
    uint32_t duplicates = 0;  // HOST: an award already paid in this save, not paid again
    uint32_t claimed = 0;     // CLIENT: an award claimed of the host
};
Counts Read();

}  // namespace coop::award_share
