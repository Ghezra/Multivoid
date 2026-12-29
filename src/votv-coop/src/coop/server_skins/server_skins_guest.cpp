// coop/server_skins/server_skins_guest.cpp -- the skin files of others that stand here (see coop/server_skins/server_skins.h):
// a guest's by the host's rows, with the file received for each, and a host's by the guests' files it holds; and what the
// body code is answered about them.
//
// The file is judged by the reader both sides share (coop/skin_file/skin_file), so nothing a host sent reaches the engine
// unchecked, and a file that says its body is an adult one is refused here whatever the row said.

#include "server_skins_detail.h"

#include "coop/content_fetch/content_fetch.h"
#include "coop/content_policy/policy.h"
#include "coop/dev/server_skin_red.h"  // [dev] what the drill breaks
#include "coop/player/skin_registry.h"
#include "coop/player/slot_count.h"  // kMaxPeers
#include "coop/skin_file/skin_file.h"
#include "coop/skin_file/skin_maker.h"
#include "coop/text/name_filter.h"
#include "coop/text/utf8_codec.h"
#include "ue_wrap/core/log.h"

#include <map>
#include <memory>
#include <mutex>
#include <utility>

namespace coop::server_skins::detail::guest {
namespace {

namespace CF  = coop::content_fetch;
namespace CP  = coop::content_policy;
namespace FS  = coop::file_skins;
namespace Red = coop::dev::server_skin_red;
namespace SF  = coop::skin_file;

// One row that stands.
struct Standing {
    Id id{};
    uint32_t bytes = 0;
    std::shared_ptr<const SF::Skin> skin;  // the file, once it landed
};

constexpr size_t kRowsMax = coop::players::kMaxPeers;  // each player wears one file at most
std::map<std::string, Standing> g_rows;  // by the name the server's form of the id makes
std::mutex g_titleMu;  // the titles are read on any thread
std::map<std::string, std::string> g_titles;  // by the same name
coop::net::RefusalTally g_tally{"server_skins"};  // what is only counted
std::string g_denied;       // [dev] why the last denied ask was denied
constexpr const char* kAdultRule = "the file says it is an adult one";
std::string g_refused;      // [dev] why the last refused file was refused
constexpr uint32_t kRowLines = 4;  // the line about a new row is said this often a connection, then counted
uint32_t g_rowLines = 0;

// A title from the wire as a name may be shown.
std::string Shown(const std::string& title) {
    std::wstring wide;
    if (!coop::text::FromUtf8Strict(title.data(), title.size(), &wide)) return {};
    return coop::text::ToUtf8(coop::text::ComposeNfc(coop::text::FilterNameChars(wide)));
}

Standing* Find(const Id& id) {
    const auto it = g_rows.find(coop::skins::HostSkinName(id));
    return it == g_rows.end() ? nullptr : &it->second;
}

Standing& Put(const Id& id, uint32_t bytes, const std::string& title) {
    const std::string name = coop::skins::HostSkinName(id);
    {
        std::lock_guard<std::mutex> lk(g_titleMu);
        g_titles[name] = Shown(title);
    }
    return g_rows[name] = Standing{id, bytes, nullptr};
}

// The row goes: nobody wants its file, and what was built of it is asked for no more.
void Drop(const Id& id) {
    CF::Forget(kKind, id);
    SF::maker::ForgetServer(coop::skins::FileSkinName(id));
    const std::string name = coop::skins::HostSkinName(id);
    g_rows.erase(name);
    std::lock_guard<std::mutex> lk(g_titleMu);
    g_titles.erase(name);
}

void Take(const Row& row) {
    Standing* const stands = Find(row.id);
    if (row.gone) {
        if (!stands) return;
        Drop(row.id);
        FS::ServerSkinChanged(FS::ServerChange::Gone);
        return;
    }
    if (stands) {  // the same row again, as after a join
        if (stands->skin) CF::Named(kKind, stands->id, stands->bytes);
        else if (!Red::Is(Red::Arm::UnnamedRow)) CF::Announced(kKind, stands->id, stands->bytes);
        return;
    }
    const auto now = coop::net::RefusalTally::Clock::now();
    if (g_rows.size() >= kRowsMax) {
        g_tally.Note(coop::net::RefusalTally::kNoSender, "a skin row past one for each player", now);
        return;
    }
    Put(row.id, row.bytes, row.title);
    // At once: the row comes before the host's word that its list is whole, and the window lists what was announced.
    if (!Red::Is(Red::Arm::UnnamedRow)) CF::Announced(kKind, row.id, row.bytes);
    if (g_rowLines < kRowLines) {
        ++g_rowLines;
        UE_LOGI("server_skins: the host gives out a skin file of %u bytes", row.bytes);
    } else {
        g_tally.Note(coop::net::RefusalTally::kNoSender, "the host gave out another skin file -- only counted now", now);
    }
    FS::ServerSkinChanged(FS::ServerChange::Row);
}

}  // namespace

void OnRow(const Row& row) { Take(row); }

void Stand(const Id& id, uint32_t bytes, const std::string& title, std::shared_ptr<const SF::Skin> skin) {
    Put(id, bytes, title).skin = std::move(skin);
    FS::ServerSkinChanged(FS::ServerChange::Landed);
}

void Leave(const Id& id) {
    if (!Find(id)) return;
    Drop(id);
    FS::ServerSkinChanged(FS::ServerChange::Gone);
}

void WorldReplaced() {
    while (!g_rows.empty()) Drop(Id(g_rows.begin()->second.id));
}

void Clear() {
    WorldReplaced();
    g_denied.clear();
    g_refused.clear();
    g_rowLines = 0;
}

std::string RowTitle(const std::string& name) {
    std::lock_guard<std::mutex> lk(g_titleMu);
    const auto it = g_titles.find(name);
    return it == g_titles.end() ? std::string() : it->second;
}

bool RowStands(std::span<const uint8_t> id) { return g_rows.count(coop::skins::HostSkinName(id)) != 0; }

FS::Answer Ask(const std::string& name) {
    const auto it = g_rows.find(name);
    if (it == g_rows.end()) return {FS::Wearable::No};
    if (!CP::ShowsOthers(CP::Kind::Skins) || CF::Refused(kKind, it->second.id)) return {FS::Wearable::No};
    if (!it->second.skin) return {FS::Wearable::Making};  // on its way
    return SF::maker::AskServer(it->second.skin);
}

CF::Checked Check(const Id&, const uint8_t* bytes, size_t len) {
    auto skin = std::make_shared<SF::Skin>();
    const SF::Refusal why = SF::Check(bytes, len, *skin);
    if (why != SF::Refusal::None) return {nullptr, SF::RefusalName(why)};
    // Refused here, an adult file is neither kept on this PC nor landed, whether it came or was kept.
    if (skin->adult && !Red::Is(Red::Arm::SkipMark)) return {nullptr, kAdultRule};
    return {std::move(skin), nullptr};
}

CF::Landed Land(const Id& id, void* product) {
    if (!product) return CF::Landed::Refuse;
    SF::Skin& skin = *static_cast<SF::Skin*>(product);
    Standing* const row = Find(id);
    if (!row || row->skin) return CF::Landed::Kept;  // no row waits for it: dropped
    row->skin = std::make_shared<const SF::Skin>(std::move(skin));
    FS::ServerSkinChanged(FS::ServerChange::Landed);
    return CF::Landed::Kept;
}

void Told(CF::Told what, const Id& id, const char* rule) {
    if (what == CF::Told::Denied) g_denied = rule ? rule : "";
    if (what != CF::Told::Refused) return;
    g_refused = rule ? rule : "";
    UE_LOGW("server_skins: a skin file of the host's is refused for this connection (%s)", rule);
    if (Find(id)) FS::ServerSkinChanged(FS::ServerChange::Failed);
}

bool Holds(const Id& id) {
    const Standing* const row = Find(id);
    return row && row->skin;
}

bool StandingRow(Id& id, bool& held) {
    if (g_rows.empty()) return false;
    id = g_rows.begin()->second.id;
    held = g_rows.begin()->second.skin != nullptr;
    return true;
}

bool RowOf(const Id& id, bool& held) {
    const Standing* const row = Find(id);
    held = row && row->skin;
    return row != nullptr;
}

coop::net::RefusalTally& Tally() { return g_tally; }
std::string DeniedRule() { return g_denied; }
std::string RefusedRule() { return g_refused; }
bool RefusedAsAdult() { return IsAdultRule(g_refused.c_str()); }
bool IsAdultRule(const char* rule) { return rule && std::string(rule) == kAdultRule; }

}  // namespace coop::server_skins::detail::guest
