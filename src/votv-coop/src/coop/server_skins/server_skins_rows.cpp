// coop/server_skins/server_skins_rows.cpp -- which peer was told of which skin file (see server_skins_detail.h). The host
// tells its guests of its own file and of each guest's it holds, a guest tells the host of its own. A file's rows follow
// what is given out: Name sends the missing ones, TakeBack the ends, and a peer never hears of a file it alone wears.

#include "server_skins_detail.h"

#include "coop/dev/server_skin_red.h"
#include "coop/net/session.h"
#include "coop/player/roster_ledger.h"
#include "ue_wrap/core/log.h"

#include <algorithm>
#include <vector>

namespace coop::server_skins::detail::rows {
namespace {

namespace N = coop::net;

coop::roster_ledger::PerSlotState<std::vector<Id>> g_told;  // by the peer told; a guest's one peer is the host, slot 0
bool g_unsent = false;

// Whether another player than the peer of `slot` wears a file given out under this id.
bool Stands(const Id& id, int slot) { return host::Offered(id) || taken::WornBut(id, slot); }

int NameTo(N::Session& s, int slot) {
    std::vector<Id>& told = g_told[slot];
    int sent = 0;
    const GivenFn tell = [&](const Id& id, uint32_t bytes, const std::string& title) {
        if (!Stands(id, slot) || std::find(told.begin(), told.end(), id) != told.end()) return;
        const N::SkinRowPayload p = RowPayload(id, bytes, title);
        if (!s.SendReliableToSlot(slot, N::ReliableKind::SkinRow, &p, sizeof(p))) {
            g_unsent = true;
            return;
        }
        told.push_back(id);
        ++sent;
    };
    host::Each(tell);
    taken::Each(tell);
    return sent;
}

// The peers a row can go to now: a joiner gets its rows with its join.
template <typename Fn>
void EachPeer(Fn&& fn) {
    if (N::Session* const s = Joined()) return fn(*s, 0);
    N::Session* const s = Hosting();
    if (!s) return;
    for (int slot = 1; slot < N::kMaxPeers; ++slot)
        if (s->IsSlotWorldReady(slot)) fn(*s, slot);
}

}  // namespace

void Name() {
    g_unsent = false;
    if (Hosting() && coop::dev::server_skin_red::Is(coop::dev::server_skin_red::Arm::SkipRows)) return;
    EachPeer([](N::Session& s, int slot) { NameTo(s, slot); });
}

void TakeBack() {
    if (coop::dev::server_skin_red::Is(coop::dev::server_skin_red::Arm::SkipTakeBack)) return;
    EachPeer([](N::Session& s, int slot) {
        std::erase_if(g_told[slot], [&](const Id& id) {
            if (Stands(id, slot)) return false;
            const N::SkinRowPayload p = GonePayload(id);
            s.SendReliableToSlot(slot, N::ReliableKind::SkinRow, &p, sizeof(p));
            return true;
        });
    });
}

void SendJoin(int slot) {
    N::Session* const s = Hosting();
    if (!s) return;
    g_told[slot].clear();
    if (const int sent = NameTo(*s, slot)) UE_LOGI("server_skins: %d row(s) sent to joiner slot %d", sent, slot);
}

bool Unsent() { return g_unsent; }

void Clear() {
    for (int slot = 0; slot < g_told.size(); ++slot) g_told[slot].clear();
    g_unsent = false;
}

}  // namespace coop::server_skins::detail::rows
