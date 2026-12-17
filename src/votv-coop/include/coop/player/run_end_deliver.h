// coop/player/run_end_deliver.h -- a run-ending the host's copy of a world thing ran for a client goes to that client.
//
// Some world things end a run on the host's copy alone, whoever set them off: the unwise Ariral's varg feed is judged by
// the host (coop/props/prop_act_critter), and its End and QuitGame there would revive the HOST, while the client who threw
// the varg saw nothing. HOST: the varg's thrower is noted at the hit (the slot driving it, else the client whose throw it
// carries); when the run-ending that follows belongs to a client, run_end_travel's RefuseQuit asks Divert, the host's End
// and QuitGame are refused with no revive, its sting is kept off the host's speakers, and the client is told
// (RunEndDeliver). CLIENT: it plays the ending's own sting and runs lib_C::End, which its own run_end_travel answers with
// the revive at the KPP gate. The Ariral's ending sprays vargs in a loop only a quit ends, and each varg's hit starts it
// again: in a session the host destroys the Ariral at its ending's first End (the vargs stay).
// Red: run_end_deliver_off (no divert: the host is revived).

#pragma once

#include <cstdint>

namespace coop::net { class Session; }

namespace coop::run_end_deliver {

void Install(coop::net::Session* session);
// HOST: the unwise Ariral `unwise` was hit by `other` (a fed varg sets the ending's owner).
void NoteUnwiseHit(void* unwise, void* other);
// HOST: whether the run-ending by `author` is a client's: then it is sent there once and the host's own is refused unrevived.
bool Divert(void* author);
// HOST: a run-ending by `author` was refused; the unwise Ariral's ends its varg loop: the Ariral is destroyed.
void Finish(void* author);
// CLIENT: the host's word, kind 1 the unwise Ariral's ending.
void OnDeliver(uint8_t kind);
void OnDisconnect();

struct Counts {
    uint32_t diverted = 0;   // HOST: run-endings refused here as a client's
    uint32_t sent = 0;       // HOST: deliveries sent
    uint32_t silenced = 0;   // HOST: the ending's sting kept off the host
    uint32_t delivered = 0;  // CLIENT: deliveries run here
    uint32_t finished = 0;   // HOST: unwise Ariral destroyed at its ending
};
Counts Read();

}  // namespace coop::run_end_deliver
