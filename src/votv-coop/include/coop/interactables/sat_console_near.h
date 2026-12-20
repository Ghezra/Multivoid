// coop/interactables/sat_console_near.h -- a SAT console panel's nearness box answers this machine's own player alone.
//
// A panel's updName box (panel_SATconsole_C) runs con() when a mainPlayer_C steps in: the one terminal every panel shows is
// init'ed with that panel's dish or ROOT, so its corner names the console the player walked up to. A puppet is a
// mainPlayer_C too, so another player walking past any console renamed this machine's terminal (Ghezra/Multivoid issue
// 100: "the top right changes to root"). A puppet's steps in and out of the box are refused here; this player's own step
// in also makes the terminal show that console, its own lines or none, before the first use (the game sets its used
// panel only at a use).
#pragma once

#include <cstdint>

namespace coop::sat_console_near {

// Watches the box's two overlap events once. Game thread.
void Install();

// [dev] The overlaps refused for a puppet, and this player's own steps in that moved the shown console.
struct Counts {
    uint32_t puppetSeen = 0;
    uint32_t puppetRefused = 0;
    uint32_t localFollowed = 0;
};
Counts GetCounts();

}  // namespace coop::sat_console_near
