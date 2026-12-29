// coop/dev/guest_skin_drill.h -- [dev] the three-game drill of a guest's own skin file, given to the others by the host (row
// guest_skin_drill). Slot 1 wears and changes, slot 2 joins late and looks, the host judges its own copies and the answers.
// Every verdict reads the mesh on a copy or a row that stands; the waits end on events, and a bound only says INVALID.
// The steps:
//   host-sees  the file slot 1 wears from its start is on the host's copy of it.
//   late       slot 2, joined after that, sees it too; slot 1 is told no row of its own file.
//   change     slot 1 wears a second and a third file: both see them, and the first one's row was taken back.
//   shared     slot 2 wears slot 1's file and slot 1 takes it off: it is still held, slot 1 sees it, slot 2 has no row.
//   rule       content.guest_skins off: nothing is held and the backups show; on again: the file is back.
//   adult      an adult file is not offered; offered by a broken guest it is refused by the host.
//   leave      slot 2 is removed: nothing is held, and slot 1 has no row left.
// On every peer the first reading of the body's skeleton is spoiled, so each step also needs the second one.
// The red (row guest_skin_drill_red) breaks one rule of the host's. The files are made of the formula model, so no folder
// of files is needed. Verdict 'rig: VERDICT guest-skin PASS|FAIL|INVALID'.

#pragma once

#include <windows.h>

namespace coop::dev::guest_skin_drill {

// Before the player's skin is read at boot: the settings remembered, a guest's files and pick put there, the red set.
void StageAtBoot();

DWORD WINAPI Thread(LPVOID);

}  // namespace coop::dev::guest_skin_drill
