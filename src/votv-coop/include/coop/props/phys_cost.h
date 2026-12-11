// coop/props/phys_cost.h -- the frame cost of the host physics model's per-frame passes on this machine, measured.
//
// Each pass (prop_rest_park's touch scan, guard and look handling, prop_drive_stream's projection) is timed with the
// performance counter around its call; every 10 s one line says, per pass, its mean and its worst microseconds per frame
// and how many frames ran it (`[PHYS-COST]`). A pass of 1 ms or more is also said at once as any [WALK-TIME] is. Game
// thread.

#pragma once

#include <cstdint>

namespace coop::phys_cost {

enum class Pass : uint8_t { Touch, Guard, Look, Project, kCount };

// The microsecond clock the passes are timed on.
uint64_t NowUs();

// One frame's run of `pass` took `us`.
void Add(Pass pass, uint64_t us);

// Once per frame, from the pump: the 10-second line when it is due.
void Tick();

// The timer around one call of a pass.
struct Scope {
    Pass pass;
    uint64_t t0;
    explicit Scope(Pass p) : pass(p), t0(NowUs()) {}
    ~Scope() { Add(pass, NowUs() - t0); }
};

}  // namespace coop::phys_cost
