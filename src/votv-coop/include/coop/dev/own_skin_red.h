// coop/dev/own_skin_red.h -- [dev] the red arms of the own skin drill (row own_skin_red) and the skin it holds as being
// made (row own_skin_hold), as the product code reads them. Read once per process; with the rows unset an ask costs one
// test. Honoured only in a process the test rig started, which carries the run's epoch, so a player's ini line alone
// breaks nothing.

#pragma once

#include <cstdint>
#include <filesystem>

namespace coop::dev::own_skin_red {

enum class Arm : uint8_t {
    None,
    Name,    // a player's record names their own skin file
    Judge,   // the receive check takes a record naming one
    Pak,     // the built pak is not deleted
    Baker,   // the picture baker waits on a skin being made instead of taking another
};

bool Is(Arm arm);

// Whether the row own_skin_hold names this skin file: the maker then holds it as being made.
bool Holds(const std::filesystem::path& file);

}  // namespace coop::dev::own_skin_red
