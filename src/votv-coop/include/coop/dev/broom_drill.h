// coop/dev/broom_drill.h -- [dev] a client's broom stroke moves the host's world, and so every copy of it.
//
// A client refuses its own stroke at the swing montage's notify and sends the host what it read of its holder; the host
// runs the stroke on its mirror of that client's broom (coop/items/broom_stroke), and what it pushes coasts on the
// driven-prop channel (coop/items/broom_push). broom_drill=1 on BOTH peers: the host drops a rock before slot 1's puppet;
// the client takes a broom into its hand, turns its camera (the director's aim fan) until its arm's segment runs through
// its copy of the rock, and swings once with the game's own right use. The host says `rig: VERDICT broom`: PASS when the
// host's rock moved and the client's copy rests within 50 cm of the host's, FAIL otherwise. A bound only says INVALID.
// Red: broom_stroke_refuse_off=1 on the client (its stroke runs on its own copy and is never sent).

#pragma once

namespace coop::net { class Session; }

namespace coop::dev::broom_drill {

// Advances this peer's steps; a latched read when off. Game thread.
void Tick(coop::net::Session* s);

// The session ended: the drill starts over.
void OnDisconnect();

}  // namespace coop::dev::broom_drill
