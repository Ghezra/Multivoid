// coop/player/file_skin_source.h -- what the body code, the screens and the shutdown ask about a player's own skin
// files. coop/skin_file answers, and registers itself here (coop/skin_file/skin_source), so that nothing of this module
// includes it. Before that, and on a build without it, there are none.

#pragma once

#include <string>

namespace coop::file_skins {

struct Source {
    std::string (*title)(const std::string& name) = nullptr;  // any thread
    void (*refresh)() = nullptr;                              // game thread
    void (*stop)() = nullptr;                                 // game thread
};

// Once, at boot; every function is given.
void Install(const Source& source);

// The title of the skin file `name`, UTF-8; empty when it is not known. Any thread.
std::string TitleOf(const std::string& name);

// Reads the skin folder again: the profile is shown, or a skin list is opened. Game thread.
void Refresh();

// The process is ending: the work behind the answers is told to end, and nothing is joined. Game thread.
void Stop();

}  // namespace coop::file_skins
