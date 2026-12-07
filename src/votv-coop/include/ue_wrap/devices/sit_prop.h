// ue_wrap/devices/sit_prop.h -- the seats a prop already carries, and which one a place is.
//
// The game seats a player on the sit box it used, and a sofa carries one box per cushion (prop_sitCouchL_C: three,
// 100 cm apart, the middle one on the prop's own centre). So a prop's seats are its own boxes -- this module answers
// which boxes a prop has, in the order along it, and which one a place belongs to. A prop's boxes are found once and
// kept while the prop and they live.
//
// Engine-wrapper layer: each call marshals the game's own fields, with no coop state. Game thread.
#pragma once

#include "ue_wrap/core/types.h"

namespace ue_wrap::sit_prop {

inline constexpr int kMaxSeats = 8;   // a long bench at most

// The sit boxes attached to `prop`, at most kMaxSeats. 0 for a prop the game gave none (a door, a crate, a table).
int BoxCount(void* prop);

// The `index`-th of them, ordered along the prop: left to right as a sitter facing out of the first box sees them.
// Null past the count.
void* BoxAt(void* prop, int index);

// The index of the box nearest `where`: which cushion a sitter took. 0 when the prop has fewer than two boxes.
int BoxIndexAt(void* prop, const FVector& where);

// Whether `actor` is a sit box at all: the actor a use press aims at on a seat.
bool IsSitBox(void* actor);

// The prop a sit box is attached to, or null.
void* PropOfBox(void* box);

// Drop every prop's kept boxes (a session's end, a level change).
void Forget();

}  // namespace ue_wrap::sit_prop
