// coop/player/chair_aim.h -- a sofa's cushions, one by one: the player sits on the cushion it aims at, and the prop it sits
// on stays put.
//
// The game's use press seats a player on the nearest box of a sofa. Here its sit, before its body runs, is given the box the
// player looks at instead (mainPlayer_C::sit's `place` and `component`), and a press at a cushion another player holds is
// swallowed whole, so a seated player who presses it is not stood up first. While this player sits, its own copy of the prop
// is frozen, as the laptop's seat does (stabilizeSeat): the sitter's body would push it over where no other copy feels it.
// The seats themselves are coop/player/chair_seat's. Game thread.

#pragma once

namespace ue_wrap::script_gate {
struct Call;
}

namespace coop::chair_aim {

// This player's use press at `aimed`: true when that is a cushion another player holds, and the press is to be swallowed.
bool PressTaken(void* player, void* aimed);

// In the pre of this player's own sit: seats it on the box of the same prop it looks at.
void SeatAimed(const ue_wrap::script_gate::Call& sit);

// After this player's sit or unsit: the prop it sits on is frozen, unless it drives it (coop/props/ride_claim); one it left is
// as it was.
void HoldStill(void* player);

// The player drives `prop` now: held still here, it is let go.
void LetMove(void* prop);

void OnDisconnect();

}  // namespace coop::chair_aim
