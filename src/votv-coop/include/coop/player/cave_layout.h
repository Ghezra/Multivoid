// Completed spline spans in the order the generator built them. No engine pointers cross the wire.
#pragma once
#include "ue_wrap/core/types.h"

namespace coop::cave_layout {

struct Point {
    ue_wrap::FVector at;
    ue_wrap::FRotator rotation;
    ue_wrap::FVector scale;
    float tangent;
    uint32_t id;
    uint8_t variant, noSeam, noDeadEnd, temporary;
};

struct Piece {
    Point from, to;
    uint32_t parent;
    uint8_t split, blocked;
    uint16_t reserved;
};
static_assert(sizeof(Piece) == 104);

bool Install();
void Reset();
bool Valid();
size_t Count();
const Piece& At(size_t i);
bool Apply(const Piece& piece);
bool Floor(uint8_t spot);
ue_wrap::FVector Arrival(uint8_t spot);
bool Centre(uint32_t id, ue_wrap::FVector& centre);
unsigned Turns(unsigned slot);
unsigned Overlaps();
unsigned Suppressed();

}  // namespace coop::cave_layout
