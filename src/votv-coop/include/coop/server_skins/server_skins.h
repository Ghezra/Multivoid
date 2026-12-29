// coop/server_skins/server_skins.h -- the skin file each player wears, given to the others by the host.
//
// The host offers one file at a time: the one it wears now, when its own library holds it as ready and not adult. A
// SkinRow (coop/server_skins/skin_row) names it by id and title, a guest asks for it through coop/content_fetch as for
// any custom content, and the skin record (coop/net/skin_record) says which player wears it. A guest dresses the host's
// body from the file it received and from nothing in its own folder. What the body code and the screens ask goes through
// coop/player/file_skin_source, so nothing there includes this module. The shape is Source's sprays: a player's own file,
// named by its hash, that others download and keep (c_te_playerdecal.cpp:182).
//
// A guest's file goes the same way through the host, as a spray does through Source's server: once the host's list is
// whole the guest names its file to the host by a SkinRow, the host asks for it, checks it, holds it while a guest wears
// it and gives it out beside its own. The record of that guest names the file then; until then, and where the rule
// content.guest_skins is off, the others see the backup. No guest sends another anything.
//
// Game thread.

#pragma once

#include "coop/content_fetch/fetch_types.h"

#include <cstddef>
#include <cstdint>
#include <string>

namespace coop::server_skins {

// Once, at boot: the kind is registered with the content modules, its lane with coop/content_policy/content_lanes (the
// tick, a joiner's row, the SkinRow message, the ends), and the body code's seam and the local pick are set.
void Install();

// The row's pure cases, at boot. Runs once; true when every check passed.
bool RunSelftest();

// [dev] What a drill reads.
namespace dev {
bool HostEntry(coop::content_fetch::Id& id);             // host: the id of the file given out, false with none
bool GuestRow(coop::content_fetch::Id& id, bool& held);  // guest: the first row that stands, and whether its file landed
bool RowOf(const coop::content_fetch::Id& id, bool& held);  // either: whether this file stands here, and is held
std::string DeniedRule();                                // guest: why the last denied ask was denied
std::string RefusedRule();                               // guest: why the last refused file was refused
bool RefusedAsAdult();                                   // guest: that it was refused for its adult mark
bool HoldsOf(int slot);       // host: that it holds the file the guest of that slot offers
uint32_t HeldFiles();         // host: how many files of guests it holds
bool GuestRefusedAsAdult();   // host: that a guest's file was refused for its adult mark
uint32_t SaidShared();  // how often it was said that others can download the skin file worn
uint32_t SaidAdult();   // how often "adult skins are not shared yet" was said
}  // namespace dev

}  // namespace coop::server_skins
