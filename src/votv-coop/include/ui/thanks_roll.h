// ui/thanks_roll.h -- the thanks roll: the main menu's list of people the mod thanks, built as
// native UMG under the game's version lines. It is built and moved as the game's own supporter list
// (ui_patronList) is: two columns at a thin vertical line, each holding its text at least twice and rolling
// upwards at 3 lines a second, round once per copy, so the loop has no seam. The sections of the list
// go to the two columns in turn. The look is quiet: every line has the font, line height, size,
// colour and shadow read off the game's own credits text block. The names come from
// coop/thanks/thanks_list.h; nothing here knows who they are. A child of the menu, so it shows,
// hides and dies with it and costs nothing in a world.
//
// While the roll stands and is shown, a menu tick costs one desired-size read and one render
// translation per column that has a text.

#pragma once

#include <cstdint>
#include <optional>

namespace ui::thanks_roll {

// Builds the roll once per menu instance (again when the list is replaced), then animates it.
// `versionText` is the game's own version label, the anchor whose rows container the roll joins
// as its last row; null disables it for the tick. Called from the main menu's tick observer, main
// menu only. Game thread.
void OnMenuTick(void* menu, void* versionText);

// The row ui.hide_thanks, followed live, hides the roll: a standing one is collapsed once, none is built, and nothing rolls or
// is measured until the row is off again. IsHidden is that row as it was last told, RootVisibility the roll's own live
// ESlateVisibility (nullopt when none stands): what the menuline drill reads. Game thread.
bool IsHidden();
std::optional<uint8_t> RootVisibility();

// The mod's language changed (coop/language): the roll is built again, with its headings in it.
void OnLanguageChanged();

}  // namespace ui::thanks_roll
