// coop/building/building_fix_act.h -- a guest's wallfixer mends the host's wall: a family of prop_act (coop/props/prop_act_families).
//
// customWall_C::fix (isFine out) adds to health up to the maximum. A guest's is cancelled by coop/building/building_inert, which
// hands the call here: `isFine` is answered from the copy's own health, so the tool spends concrete as the game has it, and a wall
// that is not whole is asked of the host, which judges the tool and the reach and runs its own wall's fix. Game thread.

#pragma once

#include "coop/building/building_inert.h"

namespace coop::building_fix_act {

// CLIENT: the cancelled fix `c`. None when it is no wall's: upstream's hint answers it then.
coop::building_inert::AskAnswer AskFix(const ue_wrap::script_gate::Call& c);

}  // namespace coop::building_fix_act
