// coop/server_skins/server_skins.cpp -- see coop/server_skins/server_skins.h: the registration and the lifecycle.

#include "coop/server_skins/server_skins.h"

#include "server_skins_detail.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/content_fetch/content_fetch.h"
#include "coop/content_policy/content_lanes.h"
#include "coop/content_policy/host_list.h"
#include "coop/content_policy/host_offer.h"
#include "coop/content_policy/policy.h"
#include "coop/net/refusal_tally.h"
#include "coop/net/session.h"
#include "coop/player/file_skin_source.h"
#include "coop/player/local_body.h"
#include "coop/skin_file/skin_library.h"
#include "coop/skin_file/skin_maker.h"
#include "coop/skin_file/skin_shape.h"
#include "ue_wrap/engine/world_identity.h"

#include <climits>

namespace coop::server_skins {
namespace {

namespace CF = coop::content_fetch;
namespace CP = coop::content_policy;
namespace FS = coop::file_skins;

coop::net::Session* g_session = nullptr;  // of the last tick, null before one
bool g_worldListening = false;            // game thread: taken on the first ticks, not at boot
bool g_guestsShare = false;               // the rule, read at its changes

// A guest's rows go with its world, and what it told the host: a join sends both again. What a host gives out stands.
void OnWorldReplaced() noexcept {
    if (detail::Hosting()) return;
    detail::guest::WorldReplaced();
    detail::host::OnWorldReplaced();
}

// A server rule may have moved. A guest's own file follows it at the next tick.
void OnServerRows() {
    const bool on = coop::config::ResolveFlag(coop::config_registry::rows::content_guest_skins);
    if (on == g_guestsShare) return;
    g_guestsShare = on;
    detail::taken::OnRule();
}

void OnPolicyChange(CP::Kind kind) {
    if (kind != CP::Kind::Skins) return;
    if (!CP::MayShow(kind)) coop::skin_file::maker::ForgetServerAll();  // a build queued and not started is let go
    FS::ServerSkinChanged(FS::ServerChange::Row);                     // whether it may be shown moved
}

// ---- the kind's lane (coop/content_policy/content_lanes) ----

// Each tick: the giving's start or end, a row still to send or to take, and the tally.
void LaneTick(coop::net::Session& session) {
    if (!g_worldListening) g_worldListening = ue_wrap::world_identity::AddWorldChangeListener(&OnWorldReplaced);
    g_session = &session;
    detail::host::Tick(session);
    detail::taken::Tick();
    detail::guest::Tally().Flush(coop::net::RefusalTally::Clock::now());
}

// The session ended, on either side: the offers, the rows and the skins received go.
void LaneSessionEnd() {
    detail::host::Clear();
    detail::taken::Clear();
    detail::rows::Clear();
    detail::guest::Clear();
    detail::guest::Tally().Clear();
    coop::local_body::RemakeRecord();  // the file is given out no more
}

// SkinRow as it arrived, judged here before any use.
void LaneRow(coop::net::ReliableKind, int senderSlot, bool isClient, const void* payload, size_t len) {
    Row row;
    if (!AcceptRow(isClient, senderSlot, payload, len, row)) {
        detail::guest::Tally().Note(static_cast<uint8_t>(senderSlot >= 0 && senderSlot <= UINT8_MAX ? senderSlot : 0),
                     "a skin row the wrong way, of the wrong length or out of bounds",
                     coop::net::RefusalTally::Clock::now());
        return;
    }
    if (isClient) detail::guest::OnRow(row);
    else detail::taken::OnRow(senderSlot, row);
}

// ---- what is given out: this player's own file, and on the host the guests' ----

uint32_t SizeOf(const Id& id) {
    const uint32_t own = detail::host::SizeOf(id);
    return own != 0 ? own : detail::taken::SizeOf(id);
}

CF::Ready ReadyOf(const Id& id) {
    return detail::taken::SizeOf(id) != 0 ? CF::Ready::Yes : detail::host::ReadyOf(id);
}

coop::net::bulk::BytesPtr BytesOf(const Id& id) {
    coop::net::bulk::BytesPtr held = detail::taken::BytesOf(id);
    return held ? held : detail::host::BytesOf(id);
}

bool HasOffer() { return detail::host::HasOffer() || detail::taken::Any(); }

// The pick is judged again when the folder has been walked.
void OnSkinNews(coop::skin_file::library::News news) {
    if (news == coop::skin_file::library::News::WalkEnd) detail::host::OnWalkEnd();
}

}  // namespace

namespace detail {

coop::net::Session* Hosting() {
    return g_session && g_session->running() && g_session->role() == coop::net::Role::Host ? g_session : nullptr;
}

coop::net::Session* Joined() {
    return g_session && g_session->role() == coop::net::Role::Client && g_session->connected() ? g_session : nullptr;
}

bool GuestsShare() { return g_guestsShare; }

}  // namespace detail

void Install() {
    CF::KindRow row;
    row.number = detail::kKind;
    row.largest = static_cast<uint32_t>(coop::skin_file::kMaxBytes);
    row.check = &detail::guest::Check;
    row.land = &detail::guest::Land;
    row.told = &detail::guest::Told;
    row.sizeOf = &SizeOf;
    row.bytesOf = &BytesOf;
    row.holds = &detail::guest::Holds;
    row.readyOf = &ReadyOf;
    row.guest = {&detail::taken::Check, &detail::taken::Land, &detail::taken::Told};
    CF::Register(row);
    CP::host_offer::RegisterHostOffer(CP::Kind::Skins, &HasOffer);
    CP::host_list::Register(CP::Kind::Skins, &detail::host::AllAnnounced);
    CP::OnChange(&OnPolicyChange);
    CP::content_lanes::Lane lane;
    lane.tick = &LaneTick;
    lane.sendJoin = &detail::rows::SendJoin;              // the rows that stand
    lane.onListEnd = &detail::host::OnListEnd;            // a guest's own file may be named now
    lane.onSessionEnd = &LaneSessionEnd;
    lane.onLastPeerLeft = &detail::host::OnLastPeerLeft;  // what the host offers stays
    lane.rowKind = coop::net::ReliableKind::SkinRow;
    lane.onRow = &LaneRow;
    CP::content_lanes::Register(CP::Kind::Skins, lane);
    FS::InstallServer({&detail::host::SharedId, &detail::host::OnlyMine, &detail::guest::RowTitle,
                       &detail::guest::RowStands, &detail::guest::Ask, &detail::taken::IdOf});
    coop::local_body::SetPickListener({&detail::host::OnPicked, &detail::host::OnAnnounced});
    coop::skin_file::library::Subscribe(&OnSkinNews);
    detail::taken::Install();
    coop::config::SubscribeServerRows(&OnServerRows);
    OnServerRows();
}

namespace dev {
bool HostEntry(coop::content_fetch::Id& id) { return detail::host::Entry(id); }
bool GuestRow(coop::content_fetch::Id& id, bool& held) { return detail::guest::StandingRow(id, held); }
bool RowOf(const coop::content_fetch::Id& id, bool& held) { return detail::guest::RowOf(id, held); }
std::string DeniedRule() { return detail::guest::DeniedRule(); }
std::string RefusedRule() { return detail::guest::RefusedRule(); }
bool RefusedAsAdult() { return detail::guest::RefusedAsAdult(); }
bool HoldsOf(int slot) { return detail::taken::HoldsOf(slot); }
uint32_t HeldFiles() { return detail::taken::HeldFiles(); }
bool GuestRefusedAsAdult() { return detail::taken::RefusedAsAdult(); }
uint32_t SaidShared() { return detail::host::SaidShared(); }
uint32_t SaidAdult() { return detail::host::SaidAdult(); }
}  // namespace dev

}  // namespace coop::server_skins
