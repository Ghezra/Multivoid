#include "coop/player/level_visit.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/net/protocol.h"
#include "coop/player/cave_visit.h"
#include "coop/player/players_registry.h"
#include "coop/player/puppet_hide.h"

namespace coop::level_visit {
// What each slot's last applied pose says: its player stands below the visit floor, in a visited map. The pose
// listener only records (coop/player/puppet_events.h); Tick hands the record to puppet_hide, which owns the flag.
// Recorded on every pose, so a copy born below, a respawned copy and a lost packet all follow the next pose.
bool g_below[coop::players::kMaxPeers] = {};

void OnPose(uint8_t slot, const coop::net::PoseSnapshot& pose) {
    if (slot < coop::players::kMaxPeers) g_below[slot] = pose.z < kVisitFloorZ;
}

// [dev red] level_visit_hide_off: the record never hides a copy.
bool HideOff() {
    static const bool off = coop::config::ResolveFlag(coop::config_registry::rows::level_visit_hide_off);
    return off;
}

// The visit reason of every copy's hidden flag, from the record. The same answer again changes nothing there.
void ApplyVisitHide() {
    const bool off = HideOff();
    const bool inCave = cave_visit::Local() == cave_visit::Admission::In;
    for (uint8_t slot = 0; slot < players::kMaxPeers; ++slot) {
        const bool hidden = inCave ? !g_below[slot] || !cave_visit::Inside(slot) : g_below[slot];
        puppet_hide::Set(slot, puppet_hide::Reason::Visit, !off && hidden);
    }
}


void OnPeerLeft(uint8_t slot) {
    if (slot < coop::players::kMaxPeers) g_below[slot] = false;
}

bool SlotBelow(int slot) { return slot >= 0 && slot < static_cast<int>(coop::players::kMaxPeers) && g_below[slot]; }

void ClearVisitHide() {
    for (bool& b : g_below) b = false;
}
}  // namespace coop::level_visit
