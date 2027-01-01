// harness/autotest/level_visit_calls.h -- TEST-ONLY: the game's own calls the level-visit drill makes (a co-located
// private header of autotest_level_visit.cpp). Each runs on the game thread.

#pragma once

namespace harness::autotest {
void ResidentDrill();
void PassageDrill(bool client, bool branches, bool mine);
}  // namespace harness::autotest

#include <string>

namespace harness::autotest::level_visit_calls {

// lib_C::loadLevel(map, option, clearSubArea=true) with `author` as its world context, as a world object's trip calls it.
bool LoadLevel(void* author, const std::wstring& map, const std::wstring& option);

bool PrepareSleep(const std::string& map, const std::string& end);

// The visit's end the drill asks for: end -- lib_C::End from the map's level script `script`; quit -- QuitGame with it;
// death -- the game's own lethal hit on `me`; menu -- the pause menu's quit (lib_C::loadLevel("menu") authored by the
// game mode's own ui_menu_C); wait -- nothing (the map's own end, or a dimension's clock); sleep -- the cave's
// bedless sleep. For eaten the host raises the level script's depth line before the player sleeps.
bool End(const std::string& end, void* me, void* script);

}  // namespace harness::autotest::level_visit_calls
