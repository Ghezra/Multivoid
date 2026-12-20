// coop/net/player_limit.cpp -- see coop/net/player_limit.h.

#include "coop/net/player_limit.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/player/slot_count.h"
#include "ue_wrap/core/log.h"

#include <atomic>
#include <cstdlib>
#include <string>

namespace coop::net::player_limit {
namespace {

// 0 until the first read: Max() answers the row's default then.
std::atomic<int> g_max{0};

// The row's value as a seat count, or 0 for one outside 1..kMaxPeers. The registry's int reader already
// refuses a value outside the row's range, so 0 is not reached by a value a person typed; it guards a
// range edited without the ceiling.
int SeatsOf(long n) {
    if (n < 1 || n > coop::players::kMaxPeers) return 0;
    return static_cast<int>(n);
}

int RowDefault() {
    const int n = SeatsOf(::coop::config_registry::rows::net_max_players.row->defI);
    return n > 0 ? n : 1;
}

void Apply() {
    const int n = SeatsOf(coop::config::ResolveInt(::coop::config_registry::rows::net_max_players));
    const int seats = n > 0 ? n : RowDefault();
    const int was = g_max.exchange(seats, std::memory_order_acq_rel);
    if (was != seats)
        UE_LOGI("player_limit: this server seats %d player(s) (net.max_players)", seats);
}

}  // namespace

void Init() {
    coop::config::Subscribe(::coop::config_registry::rows::net_max_players, &Apply);
    Apply();
}

int Max() {
    const int n = g_max.load(std::memory_order_acquire);
    return n > 0 ? n : RowDefault();
}

}  // namespace coop::net::player_limit
