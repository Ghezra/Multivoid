// coop/building/roll_bound.cpp -- see coop/building/roll_bound.h.

#include "coop/building/roll_bound.h"

#include "ue_wrap/core/hot_path_guard.h"

namespace coop::roll_bound {
namespace {

// The awaited actor is compared, never read: its owner holds it by slot and serial and checks it alive before using the id.
void*    g_awaited = nullptr;
uint32_t g_eid = 0;
bool     g_noted = false;

}  // namespace

void Await(void* actor) {
    UE_ASSERT_GAME_THREAD("roll_bound::Await");
    g_awaited = actor;
    g_noted = false;
}

void OnBound(uint32_t eid, void* actor) {
    if (!actor || actor != g_awaited) return;
    g_eid = eid;
    g_noted = true;
}

bool Noted(uint32_t& eid) {
    if (!g_noted) return false;
    eid = g_eid;
    return true;
}

}  // namespace coop::roll_bound
