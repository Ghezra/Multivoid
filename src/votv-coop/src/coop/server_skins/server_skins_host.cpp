// coop/server_skins/server_skins_host.cpp -- this player's own file given out (see coop/server_skins/server_skins.h): by the
// host to its guests, and by a guest to the host, which gives it to the others. One file at a time, and its bytes.
//
// The pick is judged when it changes, when a walk of the skin folder ends and when the giving starts, and at no other time:
// a host's as it starts to host, a guest's once the host's list is whole, while the rule content.guest_skins is on.
// While the folder is being walked the last judged file of the same pick stands; a pick not judged yet keeps the host's
// word that its list is whole waiting. The file is read and hashed again on the skin worker before it is given out, so
// only the bytes the row names leave this PC.

#include "server_skins_detail.h"

#include "coop/content_policy/host_offer.h"
#include "coop/dev/server_skin_red.h"  // [dev] what the drill breaks or holds
#include "coop/net/session.h"
#include "coop/net/sha256.h"
#include "coop/notice/hint_feed.h"
#include "coop/player/local_body.h"
#include "coop/player/skin_registry.h"
#include "coop/skin_file/skin_library.h"
#include "coop/skin_file/skin_worker.h"
#include "l10n/l10n.h"
#include "ue_wrap/core/game_thread.h"
#include "ue_wrap/core/log.h"

#include <cstring>
#include <filesystem>
#include <memory>
#include <utility>

namespace coop::server_skins::detail::host {
namespace {

namespace CF  = coop::content_fetch;
namespace CP  = coop::content_policy;
namespace fs  = std::filesystem;
namespace LB  = coop::local_body;
namespace LIB = coop::skin_file::library;
namespace N   = coop::net;
namespace Red = coop::dev::server_skin_red;
namespace SK  = coop::skins;
namespace W   = coop::skin_file::worker;
using Bytes = N::bulk::Bytes;
using BytesPtr = N::bulk::BytesPtr;

// The file given out.
struct Offer {
    bool on = false;
    Id id{};
    uint32_t bytes = 0;
    std::string title;  // as the file says it
    fs::path path;
};

// The file read for a guest's ask, held until its stream takes it.
struct Read {
    Id id{};
    bool out = false;  // the read is not back
    BytesPtr bytes;
};

Offer g_offer;
std::string g_pick;          // the pick judged, or waiting to be
bool g_judged = false;       // that pick has been judged once
bool g_adult = false;        // and it is an adult file
bool g_hosting = false;      // the giving was seen to start
bool g_listEnded = false;    // guest: the host's list is whole in this world
bool g_heldByDrill = false;  // [dev] a judgement waits for the drill
bool g_goneOwed = false;     // the row of a file taken off at a pick goes after the record
uint32_t g_generation = 1;   // a read of an earlier offer is dropped
Read g_read;
bool g_saidShared = false, g_saidAdult = false;  // once a session
uint32_t g_sharedLines = 0, g_adultLines = 0;

bool GivingNow() { return Hosting() || (Joined() && g_listEnded && GuestsShare()); }

// The offer becomes `next`. A new file: its row, then the record that names it. A file taken off: the record, then the
// row taken back. `inPick`: the body's owner is composing the record of a pick and announces it itself.
void Set(Offer next, bool inPick) {
    if (next.on == g_offer.on && (!next.on || next.id == g_offer.id)) {
        if (next.on) g_offer.path = std::move(next.path);  // the same bytes under another file name
        return;
    }
    const bool had = g_offer.on;
    g_offer = std::move(next);
    ++g_generation;
    g_read = {};
    if (g_offer.on) {
        UE_LOGI("server_skins: a skin file of %u bytes is given out", g_offer.bytes);
        rows::Name();
    } else {
        UE_LOGI("server_skins: no skin file is given out");
    }
    if (inPick) {
        g_goneOwed = had;
    } else {
        LB::RemakeRecord();
        if (had) rows::TakeBack();
    }
    if (had != g_offer.on && Hosting()) CP::host_offer::NotifyHostOfferChanged();
}

// What the pick `pick` makes the offer: its file when the library holds it as ready and not adult, else nothing.
void Judge(const std::string& pick, bool inPick) {
    if (pick != g_pick) {
        g_pick = pick;
        g_judged = false;
        g_adult = false;
    }
    if (Red::Is(Red::Arm::HoldWalk)) {
        g_heldByDrill = true;
        return;
    }
    Offer next;
    if (SK::IsFileSkin(pick)) {
        const bool walking = LIB::Walking();  // read first: a walk that ends before the find has published its files
        LIB::Entry found;
        fs::path path;
        const bool has = LIB::Find(pick, found, &path);
        if (has && found.state == LIB::State::Ready) {
            g_adult = found.adult;
            if (!found.adult || Red::Is(Red::Arm::ListAdult))
                next = Offer{true, found.id, found.bytes, std::move(found.title), std::move(path)};
        } else if (walking && !W::Stopping() && !(has && found.state == LIB::State::Refused)) {
            // Not judged yet. What was judged of this same pick stands until the walk ends.
            if (!g_offer.on || SK::FileSkinName(g_offer.id) != pick) Set({}, inPick);
            return;
        }
    }
    g_judged = true;
    Set(std::move(next), inPick);
}

// The giving starts: the pick is judged anew, its folder read again.
void Start() {
    const std::string pick = LB::LocalSkinName();
    if (SK::IsFileSkin(pick)) LIB::Refresh(pick);
    Judge(pick, false);
}

// A guest gives nothing out until the host's list is whole again, or the rule comes on.
void Stop() {
    g_offer = {};
    ++g_generation;
    g_read = {};
    g_pick.clear();
    g_judged = g_adult = g_goneOwed = false;
    rows::Clear();
}

// Once a session each, when somebody is there: that others can download the file, or that an adult one stays here.
void TellOnce(N::Session& s) {
    const bool shared = g_offer.on && !g_saidShared, adult = g_adult && !g_saidAdult;
    if ((!shared && !adult) || (Hosting() && !s.AnyWorldReadyPeer())) return;
    if (shared) {
        g_saidShared = true;
        ++g_sharedLines;
        coop::hint_feed::Say(Hosting() ? l10n::T("Guests can download the skin file you wear, to see you in it.")
                                       : l10n::T("The host and its guests can download the skin file you wear, to see you in it."),
                             coop::hint_feed::Kind::Notice);
    }
    if (adult) {
        g_saidAdult = true;
        ++g_adultLines;
        coop::hint_feed::Say(l10n::T("Others see your backup skin: adult skins are not shared yet."),
                             coop::hint_feed::Kind::Notice);
    }
}

void OnRead(const Id& id, uint32_t generation, BytesPtr bytes) {
    if (generation != g_generation || !g_read.out || g_read.id != id) return;
    if (bytes) {
        g_read.out = false;
        g_read.bytes = std::move(bytes);
        return;
    }
    UE_LOGW("server_skins: the file given out cannot be read as it was -- it is taken back and the folder read again");
    LIB::Distrust(SK::FileSkinName(id));
    g_read = {};
    Set({}, false);
    LIB::Refresh(g_pick);
}

// [dev] The drill's red arm: any ready file of the folder is given out, not the worn one alone.
bool InLibrary(const Id& id, uint32_t& bytes, fs::path& path) {
    if (!Red::Is(Red::Arm::ServeLibrary)) return false;
    LIB::Entry e;
    if (!LIB::Find(SK::FileSkinName(id), e, &path) || e.state != LIB::State::Ready || e.id != id) return false;
    bytes = e.bytes;
    return true;
}

}  // namespace

bool Offered(const Id& id) { return g_offer.on && g_offer.id == id && GivingNow(); }

void Tick(coop::net::Session& session) {
    const bool giving = GivingNow();
    if (giving != g_hosting) {
        g_hosting = giving;
        if (giving) Start();
        else if (Joined()) Stop();
    }
    if (!giving) return;
    if (g_heldByDrill && !Red::Is(Red::Arm::HoldWalk)) {
        g_heldByDrill = false;
        Judge(LB::LocalSkinName(), false);
    }
    if (rows::Unsent()) rows::Name();
    TellOnce(session);
}

void OnListEnd() { g_listEnded = true; }

void OnWorldReplaced() {
    g_listEnded = false;
    g_hosting = false;
    Stop();
}

void OnLastPeerLeft() { g_read = {}; }

void Clear() {
    const bool had = g_offer.on;
    g_offer = {};
    ++g_generation;
    g_read = {};
    g_pick.clear();
    g_judged = g_adult = g_hosting = g_listEnded = g_heldByDrill = g_goneOwed = false;
    g_saidShared = g_saidAdult = false;
    if (had) CP::host_offer::NotifyHostOfferChanged();
}

void OnPicked(const std::string& name) {
    if (g_hosting) Judge(name, true);
}

void OnAnnounced() {
    if (!g_goneOwed) return;
    g_goneOwed = false;
    rows::TakeBack();
}

void OnWalkEnd() {
    if (g_hosting) Judge(LB::LocalSkinName(), false);
}

std::string SharedId(const std::string& name) {
    if (!Hosting() || !g_offer.on || SK::FileSkinName(g_offer.id) != name) return {};
    return std::string(reinterpret_cast<const char*>(g_offer.id.data()), g_offer.id.size());
}

bool OnlyMine(const std::string& name) {
    if (!Hosting() && !(Joined() && GuestsShare())) return true;
    if (Joined() && g_offer.on) return false;  // the host takes it for the others
    return !LIB::Walking() && g_judged && name == g_pick && !g_adult;
}

void Each(const GivenFn& fn) {
    if (g_offer.on && GivingNow()) fn(g_offer.id, g_offer.bytes, g_offer.title);
}

uint32_t SizeOf(const Id& id) {
    if (Offered(id)) return g_offer.bytes;
    uint32_t bytes = 0;
    fs::path path;
    return InLibrary(id, bytes, path) ? bytes : 0;
}

CF::Ready ReadyOf(const Id& id) {
    uint32_t size = 0;
    fs::path path;
    if (Offered(id)) path = g_offer.path;
    else if (!InLibrary(id, size, path)) return CF::Ready::Gone;
    if (Red::Is(Red::Arm::HoldServe)) return CF::Ready::Reading;
    if (g_read.id == id) {
        if (g_read.bytes) return CF::Ready::Yes;
        if (g_read.out) return CF::Ready::Reading;
    }
    g_read = Read{id, true, nullptr};
    W::Post(W::Queue::Make, [id, path, generation = g_generation] {
        struct Back {  // told however the job ends
            Id id;
            uint32_t generation;
            BytesPtr bytes;
            ~Back() {
                ue_wrap::game_thread::Post([id = id, generation = generation, bytes = bytes] {
                    OnRead(id, generation, bytes);
                });
            }
        } back{id, generation, nullptr};
        auto data = std::make_shared<Bytes>();
        Id now{};
        if (LIB::ReadBytes(path, *data) == LIB::Read::Ok && N::Sha256(data->data(), data->size(), now.data()) && now == id)
            back.bytes = std::move(data);
    });
    return CF::Ready::Reading;
}

BytesPtr BytesOf(const Id& id) {
    if (g_read.id != id || !g_read.bytes) return {};
    BytesPtr bytes = std::move(g_read.bytes);
    g_read = {};
    return bytes;
}

bool HasOffer() { return Hosting() && g_offer.on; }

bool AllAnnounced() {
    if (!Hosting()) return true;
    if (!g_hosting) return false;  // the pick has not been looked at yet
    if (!g_judged && !W::Stopping() && !Red::Is(Red::Arm::IgnoreWalk)) return false;
    return !rows::Unsent();
}

bool Entry(Id& id) {
    if (g_offer.on) id = g_offer.id;
    return g_offer.on;
}

uint32_t SaidShared() { return g_sharedLines; }
uint32_t SaidAdult() { return g_adultLines; }

}  // namespace coop::server_skins::detail::host
