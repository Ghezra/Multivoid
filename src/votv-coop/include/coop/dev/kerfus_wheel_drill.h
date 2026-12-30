// coop/dev/kerfus_wheel_drill.h -- [dev] the drill of the plain kerfur dragged by its wheel (coop/creatures/kerfus_wheel)
// and of a client's on/off (coop/creatures/kerfus_state): the row kerfus_wheel_drill=two|three on every peer. The host leads
// and says `rig: VERDICT kerfus_wheel`. Players walk, aim and press the use key; each wait ends on a state, not on a time.
//   host      off, the host takes it by the wheel and walks 4 m: every copy came along, its wheel in place.
//   join      (three) slot 2 joins while the host still holds it: its copy is there, and follows the rest of the drag.
//   load      a record saying "on" is loaded onto the guest's copy: it reads off again in the same call.
//   flip      the guest's copy, turned on by a bare write, goes off again.
//   guest     the guest takes its copy by the wheel and walks 4 m: the host's and slot 2's came along.
//   drive     on, it follows the host 12 m: read every frame, no copy's wheel leaves its slot by more than 5 cm.
//   guest_on  the guest drags it while it is on, which the host drives.
// Reds (kerfus_wheel_red): hold fails at guest_on (no hand of a guest takes the wheel), seat at drive, load at load, flip at flip.

#pragma once

#include <windows.h>

namespace coop::dev::kerfus_wheel_drill {

DWORD WINAPI Thread(LPVOID);

}  // namespace coop::dev::kerfus_wheel_drill
