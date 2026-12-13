// coop/props/velocity_stick.h -- a thrown blade's stick (velocityStuck_C), the host's on every copy.
//
// The velocityStuck component (the knife, the screwdriver, the dart, the crowbar and the rest that carry it) sticks its
// prop into what a hard hit struck: frozen, pushed 10 cm in, attached, stick_cue played; `dd` and awakeUnfreeze undo
// it. It ran on each copy's own hit. Now: a client's Hit runs only on a copy it authors and is asked of the host
// (VelocityStickAsk), which takes it when the asker drives the prop and its copy is near; the host's Hit sticks the
// host's copy unless a client's row drives it. A stick made on the host is sent to every client (VelocityStick, with
// the struck prop's key) and an unstick likewise; a receiver freezes, attaches and plays the cue, or unfreezes. A prop
// loaded stuck is no stick made here: only a component whose Hit ran commits one. Game thread.
#pragma once

#include <cstdint>

namespace coop::net {
class Session;
struct VelocityStickPayload;
}  // namespace coop::net

namespace coop::velocity_stick {

// The watches on velocityStuck_C (Hit, its ubergraph) and prop_C.awakeUnfreeze. Idempotent; caches the session.
void Install(coop::net::Session* session);

// HOST: a client's ask. CLIENT: the host's state. Game thread.
void OnStick(const coop::net::VelocityStickPayload& p, uint8_t senderSlot, bool ask);

// Session teardown.
void OnDisconnect();

}  // namespace coop::velocity_stick
