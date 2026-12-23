// coop/dev/quit_drill.h -- the game closing itself in a session (quit_drill=1). Dev layer: drives the game through
// ue_wrap and the drill chat; it changes no shipped path.
//
// CLIENT: once its world is up and the host says go, runs lib_C::End with the game mode as its author, as a blueprint
// ending the run would, then KismetSystemLibrary::QuitGame; after each it says it still runs, with the quit guard's
// counts. Then it presses Okay in the pause menu's Exit dialog, which must close its game. HOST: says `rig: VERDICT quit`
// PASS when the client said both and left at the Exit alone; FAIL when it left before, or stayed after the Exit. Red: quit_refuse_off=1 on the client (its game closes). Lines tagged [QUIT]. Game thread.

#pragma once

namespace coop::net {
class Session;
}

namespace coop::dev::quit_drill {

void Tick(coop::net::Session* s);
void OnDisconnect();

}  // namespace coop::dev::quit_drill
