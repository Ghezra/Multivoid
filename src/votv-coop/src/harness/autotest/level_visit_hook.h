// harness/autotest/level_visit_hook.h -- IMPLEMENTATION-PRIVATE (src tree, not include/): the level visit drill's hook,
// Ghezra/Multivoid's, beside upstream's autotest_level_visit. TEST-ONLY.

#pragma once

namespace harness::autotest {

// VOTVCOOP_LEVEL_VISIT_HOOK names a hook class (prop_hook_erie_C, a prop_hook_C subclass) the visitor spawns where it
// stands in the map: untitled_untitled's own hook check ends a visit with a hook in the map. Nothing when unset. `me` is
// the visitor's player, `who` its role's word for the line. On the game thread, through the drill's own post.
void LevelVisitSpawnHook(void* me, const char* who);

}  // namespace harness::autotest
