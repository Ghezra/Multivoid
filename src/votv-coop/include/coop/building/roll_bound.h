// coop/building/roll_bound.h -- the element id a guest's dropped roll is bound to, noted where the mirror is bound and read
// by the lay under way (coop/building/roll_ask.cpp). A leaf of its own: the mirror registry calls it, and the lay calls the
// ask, which the registry's module circle holds. Game thread.

#pragma once

#include <cstdint>

namespace coop::roll_bound {

void Await(void* actor);                    // the actor whose element id is awaited; null: none
void OnBound(uint32_t eid, void* actor);    // every mirror bound (coop::remote_prop::RegisterPropMirror)
bool Noted(uint32_t& eid);                  // the awaited actor's id, once it has been bound

}  // namespace coop::roll_bound
