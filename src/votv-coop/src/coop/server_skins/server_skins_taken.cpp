// coop/server_skins/server_skins_taken.cpp -- the guests' own skin files on the host (see coop/server_skins/server_skins.h):
// what each guest offers, the file asked of it, held and given out to the others, while the rule content.guest_skins is on.
//
// A guest's row names one file, its last row counts, and rows are taken at the pace of a player's skin changes. The file is
// asked for through coop/content_fetch under a table of that guest's own and judged by the check every received skin goes
// through. While it is held the guest's skin record names it, so the others see it as they see the host's; when it goes the
// record is the guest's own skin again, and then the row is taken back. A file worn by two guests is held once.

#include "server_skins_detail.h"

#include "coop/content_fetch/content_fetch.h"
#include "coop/content_policy/host_offer.h"
#include "coop/dev/server_skin_red.h"
#include "coop/net/latest_wins.h"
#include "coop/net/net_clock.h"
#include "coop/net/session.h"
#include "coop/player/roster_ledger.h"
#include "coop/session/player_handshake.h"
#include "coop/skin_file/skin_file.h"
#include "ue_wrap/core/log.h"

#include <memory>
#include <unordered_map>
#include <utility>

namespace coop::server_skins::detail::taken {
namespace {

namespace CF = coop::content_fetch;
namespace CP = coop::content_policy;
namespace N  = coop::net;
namespace RL = coop::roster_ledger;
namespace Red = coop::dev::server_skin_red;
namespace SF = coop::skin_file;
using Bytes = N::bulk::Bytes;
using BytesPtr = N::bulk::BytesPtr;

// The pace of a player's skin changes (coop/session/player_handshake_prefs): four at once, then one every 10 s.
constexpr N::IntentBudget kRowBudget{4.0f, 0.1f};
// What the held files may take together. At the format's bound of 4 MiB sixteen fit; a converted model is well under 1 MiB.
constexpr uint64_t kHeldMax = 64ull << 20;

// What the guest of a slot offers.
struct Offer {
    Row  row;           // the file that counts; meaningless while not on
    bool on = false;
    bool held = false;  // and it is here
    Row  next;          // the newest row, paid at the pace
    N::LatestWins pace;
};

struct File {
    BytesPtr    raw;
    std::string title;
};

// What Check made of a guest's file: the skin, and the bytes to give out.
struct Got {
    std::shared_ptr<const SF::Skin> skin;
    BytesPtr raw;
};

RL::PerSlotState<Offer> g_offers;  // the ledger clears an occupant's as it leaves
std::unordered_map<Id, File, CF::IdHash> g_files;
uint64_t g_heldBytes = 0;
bool g_refusedAdult = false;  // [dev] a guest's file was refused for its adult mark

// The files no guest wears any more go, and their rows behind them.
void Sweep() {
    const bool had = !g_files.empty();
    bool any = false;
    for (auto it = g_files.begin(); it != g_files.end();) {
        if (WornBut(it->first, -1)) {
            ++it;
            continue;
        }
        const Id id = it->first;
        g_heldBytes -= it->second.raw->size();
        it = g_files.erase(it);
        guest::Leave(id);
        any = true;
    }
    rows::TakeBack();  // also where a file is worn by the one it was named to alone
    if (!any) return;
    CF::RoomCameForGuests(kKind);
    if (had && g_files.empty()) CP::host_offer::NotifyHostOfferChanged();
}

// The slot's record names what is held of it now.
void MoveRecord(int slot) {
    if (N::Session* const s = Hosting()) coop::player_handshake::GuestFileMoved(*s, slot);
}

// The file of the slot is here: its row to the others, then the record that names it.
void Hold(int slot) {
    g_offers[slot].held = true;
    rows::Name();
    MoveRecord(slot);
}

void LetGo(int slot) {
    Offer& o = g_offers[slot];
    if (!o.on) return;
    if (!o.held) CF::ForgetOf(slot, kKind, o.row.id);
    o.on = o.held = false;
    MoveRecord(slot);
}

// The newest row of the slot counts from now on.
void Apply(int slot) {
    Offer& o = g_offers[slot];
    const Row next = o.next;
    if (o.on && !next.gone && o.row.id == next.id) return;
    LetGo(slot);
    if (!next.gone) {
        o.row = next;
        o.on = true;
        if (g_files.count(next.id) != 0) Hold(slot);  // another guest wears the same bytes
        else CF::AnnouncedBy(slot, kKind, next.id, next.bytes);
    }
    Sweep();
}

// The occupant left, its offer cleared before this is told.
void OnReplaced(int, const RL::Row&, const RL::Row&) {
    if (!g_files.empty()) Sweep();
}

}  // namespace

void Install() { RL::SubscribeSlotReplaced(&OnReplaced); }

void OnRow(int slot, const Row& row) {
    if (!Hosting()) return;
    if (!GuestsShare()) {
        guest::Tally().Note(static_cast<uint8_t>(slot), "a skin row while guests' skins are not taken",
                            N::RefusalTally::Clock::now());
        return;
    }
    Offer& o = g_offers[slot];
    const bool owed = o.pace.Owed();
    const Id* const last = owed ? (o.next.gone ? nullptr : &o.next.id) : (o.on ? &o.row.id : nullptr);
    if (row.gone && (!last || !(*last == row.id))) return;  // of a file replaced since
    if (!row.gone && o.on && o.row.id == row.id) {          // the file that counts, named again
        o.pace.Withdraw();
        if (!o.held) CF::AnnouncedBy(slot, kKind, row.id, row.bytes);
        return;
    }
    if (row.gone && !o.on) {  // the owed one is taken back before it counted
        o.pace.Withdraw();
        return;
    }
    o.next = row;
    if (o.pace.Offer(kRowBudget, N::NowMs())) Apply(slot);
}

void Tick() {
    uint64_t now = 0;  // read once, and only when a row is owed
    for (int slot = 1; slot < N::kMaxPeers; ++slot) {
        Offer& o = g_offers[slot];
        if (!o.pace.Owed()) continue;
        if (now == 0) now = N::NowMs();
        if (o.pace.Due(kRowBudget, now)) Apply(slot);
    }
}

// Off: every guest is seen in its backup again. On: the guests, who have the rule too, name their files.
void OnRule() {
    if (GuestsShare() || !Hosting() || Red::Is(Red::Arm::SkipRule)) return;
    for (int slot = 1; slot < N::kMaxPeers; ++slot) {
        g_offers[slot].pace.Withdraw();
        LetGo(slot);
    }
    Sweep();
}

void Clear() {
    for (int slot = 0; slot < g_offers.size(); ++slot) g_offers[slot] = {};
    const bool had = !g_files.empty();
    g_files.clear();
    g_heldBytes = 0;
    if (had) CP::host_offer::NotifyHostOfferChanged();
}

void Each(const GivenFn& fn) {
    for (const auto& [id, file] : g_files) fn(id, static_cast<uint32_t>(file.raw->size()), file.title);
}

bool Any() { return !g_files.empty(); }

bool WornBut(const Id& id, int slot) {
    if (g_files.count(id) == 0) return false;
    for (int other = 1; other < N::kMaxPeers; ++other) {
        const Offer& o = g_offers[other];
        if (other != slot && o.held && o.row.id == id) return true;
    }
    return false;
}

std::string IdOf(int slot) {
    if (slot < 1 || slot >= N::kMaxPeers || !g_offers[slot].held || Red::Is(Red::Arm::SkipRecord)) return {};
    const Id& id = g_offers[slot].row.id;
    return std::string(reinterpret_cast<const char*>(id.data()), id.size());
}

uint32_t SizeOf(const Id& id) {
    const auto it = g_files.find(id);
    return it == g_files.end() ? 0 : static_cast<uint32_t>(it->second.raw->size());
}

BytesPtr BytesOf(const Id& id) {
    const auto it = g_files.find(id);
    return it == g_files.end() ? BytesPtr{} : it->second.raw;
}

CF::Checked Check(const Id& id, const uint8_t* bytes, size_t len) {
    CF::Checked checked = guest::Check(id, bytes, len);
    if (checked.refusal) return checked;
    auto got = std::make_shared<Got>();
    got->skin = std::static_pointer_cast<const SF::Skin>(std::shared_ptr<const void>(std::move(checked.product)));
    got->raw = std::make_shared<const Bytes>(bytes, bytes + len);
    return {std::move(got), nullptr};
}

CF::Landed Land(int slot, const Id& id, void* product) {
    if (!product) return CF::Landed::Refuse;
    const Got& got = *static_cast<const Got*>(product);
    const Offer& o = g_offers[slot];
    if (!o.on || o.held || o.row.id != id) return CF::Landed::Kept;  // nobody waits for it: dropped
    if (g_files.count(id) == 0) {
        if (g_heldBytes + got.raw->size() > kHeldMax) return CF::Landed::NoRoom;
        const bool first = g_files.empty();
        g_files[id] = File{got.raw, got.skin->title};
        g_heldBytes += got.raw->size();
        guest::Stand(id, static_cast<uint32_t>(got.raw->size()), got.skin->title, got.skin);
        if (first) CP::host_offer::NotifyHostOfferChanged();
    }
    UE_LOGI("server_skins: the skin file of slot %d, %zu bytes, is held and given out", slot, got.raw->size());
    Hold(slot);
    return CF::Landed::Kept;
}

void Told(int slot, CF::Told what, const Id&, const char* rule) {
    if (what != CF::Told::Refused) return;
    g_refusedAdult = g_refusedAdult || guest::IsAdultRule(rule);
    UE_LOGW("server_skins: the skin file of slot %d is refused (%s)", slot, rule);
}

bool HoldsOf(int slot) { return g_offers[slot].held; }
uint32_t HeldFiles() { return static_cast<uint32_t>(g_files.size()); }
bool RefusedAsAdult() { return g_refusedAdult; }

}  // namespace coop::server_skins::detail::taken
