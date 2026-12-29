// coop/server_skins/server_skins_detail.h (the src tree, private) -- what the module's files share: server_skins (the
// registration and the lifecycle), server_skins_host (this player's own file given out, by the host to its guests and by a
// guest to the host), server_skins_taken (the guests' files the host holds), server_skins_rows (who was told of which file)
// and server_skins_guest (the files of others that stand here). Nothing outside coop/server_skins includes it.

#pragma once

#include "coop/content_fetch/fetch_types.h"
#include "coop/content_policy/content_kind.h"
#include "coop/net/refusal_tally.h"
#include "coop/player/file_skin_source.h"
#include "coop/server_skins/skin_row.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>

namespace coop::net {
class Session;
}  // namespace coop::net

namespace coop::skin_file {
struct Skin;
}  // namespace coop::skin_file

namespace coop::server_skins::detail {

inline constexpr uint8_t kKind = static_cast<uint8_t>(coop::content_policy::Kind::Skins);

// The session of the last tick while it runs as the host's, or as a guest's connection; null otherwise.
coop::net::Session* Hosting();
coop::net::Session* Joined();
// The host's rule content.guest_skins, as this process has it: whether guests' skin files are taken and given out.
bool GuestsShare();

// A file given out: its id, its size and its title.
using GivenFn = std::function<void(const Id& id, uint32_t bytes, const std::string& title)>;

namespace host {
void Tick(coop::net::Session& session);
void OnListEnd();        // guest: the host's list is whole, so this player's own file may be named to it
void OnWorldReplaced();  // guest: and not before the next one
void OnLastPeerLeft();
void Clear();
// coop/player/local_body's two calls about a pick, and the library's about a walk that ended.
void OnPicked(const std::string& name);
void OnAnnounced();
void OnWalkEnd();
// The seam's answers about this player's own file.
std::string SharedId(const std::string& name);
bool OnlyMine(const std::string& name);
void Each(const GivenFn& fn);
bool Offered(const Id& id);
// The content modules' answers.
uint32_t SizeOf(const Id& id);
coop::content_fetch::Ready ReadyOf(const Id& id);
coop::net::bulk::BytesPtr BytesOf(const Id& id);
bool HasOffer();
bool AllAnnounced();
// [dev]
bool Entry(Id& id);
uint32_t SaidShared();
uint32_t SaidAdult();
}  // namespace host

namespace taken {
void Install();
void OnRow(int slot, const Row& row);
void Tick();
void OnRule();
void Clear();
void Each(const GivenFn& fn);
bool Any();
// Whether the guest of another slot than `slot` wears the held file.
bool WornBut(const Id& id, int slot);
// The 32 bytes of the id of the slot's own file while the host holds it, else empty.
std::string IdOf(int slot);
uint32_t SizeOf(const Id& id);
coop::net::bulk::BytesPtr BytesOf(const Id& id);
coop::content_fetch::Checked Check(const Id& id, const uint8_t* bytes, size_t len);  // a worker or the store's thread
coop::content_fetch::Landed Land(int slot, const Id& id, void* product);
void Told(int slot, coop::content_fetch::Told what, const Id& id, const char* rule);
bool HoldsOf(int slot);
uint32_t HeldFiles();
bool RefusedAsAdult();
}  // namespace taken

// The rows sent. A peer is told of a file while another player than itself wears it, once.
namespace rows {
void Name();              // every file given out, to every peer not told yet: ahead of the record that names it
void TakeBack();          // every file given out no more, from whom it was named to: behind that record
void SendJoin(int slot);  // all of them again
bool Unsent();            // a row did not leave: Name is to be called again
void Clear();
}  // namespace rows

namespace guest {
void OnRow(const Row& row);
void WorldReplaced();
void Clear();
// A guest's file, held by the host: it stands here as a row of the server's would, with its file.
void Stand(const Id& id, uint32_t bytes, const std::string& title, std::shared_ptr<const coop::skin_file::Skin> skin);
void Leave(const Id& id);
// The seam's answers about the server's skins.
std::string RowTitle(const std::string& name);  // any thread
bool RowStands(std::span<const uint8_t> id);
coop::file_skins::Answer Ask(const std::string& name);
// The content modules' answers.
coop::content_fetch::Checked Check(const Id& id, const uint8_t* bytes, size_t len);  // a worker or the store's thread
coop::content_fetch::Landed Land(const Id& id, void* product);
void Told(coop::content_fetch::Told what, const Id& id, const char* rule);
bool Holds(const Id& id);
// [dev]
bool StandingRow(Id& id, bool& held);  // the first of them
bool RowOf(const Id& id, bool& held);
coop::net::RefusalTally& Tally();  // the module's tally of what is only counted; game thread
std::string DeniedRule();
std::string RefusedRule();
bool RefusedAsAdult();
bool IsAdultRule(const char* rule);
}  // namespace guest

}  // namespace coop::server_skins::detail
