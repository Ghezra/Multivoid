// coop/dev/fix1220_drill.h -- the 2026-12-20 bug arms (Ghezra/Multivoid issues 94, 97, 100 and 101), run in the order
// fix1220_drill names them. Each arm says its own verdict, `rig: VERDICT fix1220_<arm>`, on the host:
//   nick       the client renames itself in the session; the host's row for it must carry the new name when the
//              client's word that it asked lands (red: nick_live_off=1 on the client).
//   water      a bucket nobody holds plays a 2D sound on the host; the call must play at the bucket's place (red:
//              water_sound_off=1 on the host).
//   ping_desk  the host stands at the signal desk and taps Alt with its view on the desk; no ping may go (red:
//              ping_console_off=1 on the host).
//   sat_near   the host orders slot 1 to stand at a SAT console; its puppet's step must leave the host's terminal
//              named as it was (red: sat_near_off=1 on the host).
//   sat_note   the host's terminal at the ROOT console runs a line no command names; its echo must land on that
//              console's own lines (red: sat_note_off=1 on the host).
// Lines tagged [FIX1220]. Nothing here ships enabled.
#pragma once

namespace coop::net { class Session; }

namespace coop::dev::fix1220_drill {

void Tick(coop::net::Session* s);
void OnDisconnect();

}  // namespace coop::dev::fix1220_drill
