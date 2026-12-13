// coop/dev/rig_window.h -- [dev] the local rig's games open off screen.
//
// VOTVCOOP_RIG_OFFSCREEN=<x>,<y> (the local rig's launcher sets it): the game's own top-level window
// (class UnrealWindow) is created at, and kept at, that screen position, past every monitor's edge.
// The engine ignored -WinX/-WinY and re-centred the window, and a move made from outside waited
// while the game loaded (the window stood over the user's for ~5 s), so the window calls are
// rewritten in the game itself: CreateWindowExW, SetWindowPos and MoveWindow. It never takes the
// focus either: SetForegroundWindow and BringWindowToTop on it do nothing, and ShowWindow shows it
// without activating. Unset: no hook.

#pragma once

namespace coop::dev::rig_window {

// Install the hooks when the variable is set. Called from the boot's engine patches, before the
// game creates its window. Any thread, once.
void PatchIfAsked();

}  // namespace coop::dev::rig_window
