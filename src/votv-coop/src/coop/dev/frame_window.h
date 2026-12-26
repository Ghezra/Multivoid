// coop/dev/frame_window.h -- private to the drills that judge what a frame costs (ragdoll_body_drill_cost.cpp,
// skin_load_drill_steps.cpp): the stand a measure is taken from, the uncapped frame rate and the summary of one window of
// presented frames (coop/dev/frame_gaps). Game thread only.

#pragma once

#include "ue_wrap/core/types.h"

#include <cstddef>
#include <cstdint>

namespace coop::dev::frame_window {

// The presented frames to wait after the uncap or a change of the scene before a window starts, and the fewest a window needs.
inline constexpr uint64_t kWarmFrames = 60, kMinFrames = 30;

struct Stats {
    size_t n = 0;
    double mean = 0, median = 0, p95 = 0, inBand = 0;  // inBand: the share of frames 15 to 18.5 ms long, a 60 Hz frame
};

// The frames of [s0, s1) of frame_gaps summarised into `out`. False, `out` untouched, when fewer than kMinFrames were read (or
// none: the ring wrapped); `frames` is the number read.
bool Collect(uint64_t s0, uint64_t s1, Stats& out, size_t& frames);

// A mean of 16 ms or longer with most frames 60 Hz long is the cap's own, not a workload: the uncap did not take.
bool Capped(const Stats& s);

// The frame rate uncapped for one measure (t.MaxFPS 0, r.VSync 0) and the frame clock started.
struct Uncap {
    bool lifted = false;   // the console calls were tried: GiveBack undoes them
    bool read = false;     // both variables were read before them
    float fps = 0.f, vsync = 0.f;

    // Reads both variables, lifts both and starts the clock. False when the console did not take it.
    bool Lift();
    // Stops the clock and gives both variables back. True when nothing was lifted; false when they were not read before the
    // uncap (they stay as it left them) or a console call was refused.
    bool GiveBack();
};

// A stand on the landscape 15 to 20 m from `local`: the NavMesh point nearest the wanted place, then the game's own
// teleport, never a raw TeleportTo. `at` is where it goes. False when no stand was found or the teleport reported failure,
// which is said under the name `who`.
bool LandOnLandscape(void* local, ue_wrap::FVector* at, const char* who);

}  // namespace coop::dev::frame_window
