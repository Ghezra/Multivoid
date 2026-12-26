// coop/dev/skin_load_drill.h -- WHAT DOES A CUSTOM SKIN COST? Row `skin_load_drill` (off | cost | look), with `skin_load_dir` the
// folder of `.mvskin` files and `skin_load_red` its red. The host alone in a world, no client: every skin file of the folder is
// checked and built on one worker thread and then written, mounted, loaded and textured on the game thread, each step timed.
// cost: fifteen standing bodies in the view, the same bodies wearing no skin of the mod (Dr. Kel), the shipped scientists, one
// custom skin and fifteen different ones, each window's frame time judged by the gap between presents, uncapped; then memory
// as the custom skins are let go, and a second mount of one of them. look: a scientist and a custom skin side by side at 2, 10
// and 30 m, the viewer held in the air over the landscape, two window shots each. It ends on `rig: VERDICT skin-load`: PASS
// means everything was measured (the numbers are the result), FAIL that a legal skin did not check, build, mount, load or wear, INVALID that it could not measure.
// Run: `mp.py menudrill --host-world --verdict-tag skin-load`. DEV-ONLY, default off.

#pragma once

namespace coop::net { class Session; }

namespace coop::dev::skin_load_drill {

// Before the thread that drives the pump exists (harness): asks for presented frames when the row is on.
void OnBoot();

// On the session's gameplay tick. A latched read when the row is off. Game thread.
void Tick(coop::net::Session& session);

// At the session's end: everything the drill made is taken away (the bodies, the frame rate, the pins, the mounts, the worker)
// and the drill starts over.
void OnDisconnect();

}  // namespace coop::dev::skin_load_drill
