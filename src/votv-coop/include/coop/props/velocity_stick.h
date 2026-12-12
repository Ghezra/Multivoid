// coop/props/velocity_stick.h -- a thrown blade's stick (velocityStuck_C), the host's on every copy.
//
// The game's velocityStuck component (the knife, the screwdriver, the dart, the crowbar, the circular saw and the
// others that carry it) sticks its prop into what a hard enough hit struck: its Hit zeroes the body, plays stick_cue,
// sets the prop frozen, re-runs init, pushes it 10 cm in and attaches it to the struck component; `dd` (the struck
// actor destroyed) and the prop's awakeUnfreeze (a grab) undo it. It ran on each copy's own hit, so a copy stuck where
// another's did not, or stuck alone. The host owns the stick, as it owns a glowstick's (glowstick_stick_judge):
//   - a client's own Hit runs only on a copy this client authors (its throw, its hold); any other is cancelled;
//   - the host's Hit sticks the host's copy, except one a client's row drives (that client's stick is asked);
//   - a stick made on the host, its own or a client's it took, is sent to every client (VelocityStick) with the pose,
//     the struck prop's key (empty for the world) and stuck = 1; a receiver freezes its copy there, attaches it to the
//     struck prop's copy and plays stick_cue;
//   - a client's stick on its own copy is asked of the host (VelocityStickAsk); the host takes it when the asker
//     drives the prop and its copy is near, applies it and sends it on; a refused ask is answered with the host's state;
//   - the host's unstick (awakeUnfreeze on a stuck copy, or dd) is sent as stuck = 0; a receiver unfreezes its copy.
// Game thread.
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
