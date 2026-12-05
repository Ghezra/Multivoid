// coop/world/build_sync.cpp -- see coop/world/build_sync.h.

#include "coop/world/build_sync.h"

#include "coop/config/dev_refuse.h"
#include "coop/items/save_record_wire.h"
#include "coop/net/blob_chunks.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"
#include "coop/props/prop_key_index.h"
#include "coop/session/join_progress.h"
#include "coop/session/net_pump.h"
#include "coop/session/poll_timer.h"

#include "ue_wrap/actors/build_piece.h"
#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_pawn.h"
#include "ue_wrap/engine/world_identity.h"
#include "ue_wrap/world/keyed_objects.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace coop::build_sync {
namespace {

namespace B = ue_wrap::build_piece;
namespace E = ue_wrap::engine;
namespace R = ue_wrap::reflection;
namespace W = coop::save_record_wire;
using Clock = std::chrono::steady_clock;
using SaveRecord = ue_wrap::save_record::SaveRecord;

constexpr uint8_t kOpState = 1;   // BuildState: the record. BuildIntent: a piece this client made, its record
constexpr uint8_t kOpGone = 2;    // the piece went (state) or this client took it away (intent)

constexpr size_t kMaxElements = 4096;      // every value of a record, all told
constexpr float kMakeReachCm = 3000.f;     // a client's new piece from its sender
constexpr float kTakeReachCm = 800.f;      // a removal's sender from the piece
constexpr size_t kMaxClientPieces = 512;   // pieces the host makes for clients, all told
constexpr auto kStateLife = std::chrono::seconds(10);   // a sticker state whose surface is not here yet waits this long
constexpr auto kEchoLife = std::chrono::seconds(10);    // a piece of this player's the host has not answered was refused
constexpr auto kSaveLife = std::chrono::seconds(20);    // a piece of the save the host never names is not the host's
constexpr auto kSweepEvery = std::chrono::seconds(1);
constexpr auto kAssemblyTtl = std::chrono::seconds(20);

std::atomic<coop::net::Session*> g_session{nullptr};
coop::session::PollTimer g_poll{std::chrono::milliseconds(500)};
coop::blob_chunks::Assembler g_asmState, g_asmIntent;
Clock::time_point g_lastSweep{};
uint32_t g_blobSeq = 0;
uint32_t g_world = 0;

// HOST: what each piece last told the clients.
struct Row {
    ue_wrap::CachedObjRef ref;
    uint64_t print = 0;
    bool pending = true;
};
std::unordered_map<std::wstring, Row> g_rows;
std::unordered_set<std::wstring> g_sharedSaid;   // HOST: the keys pieces share, said once each
struct Intent {
    int slot = 0;
    uint8_t op = 0;
    std::wstring key;
    SaveRecord rec;
};
std::vector<Intent> g_intents;
size_t g_clientMade = 0;

// CLIENT: the pieces this copy holds for the host, by key, with the record each was last made from.
struct Known {
    ue_wrap::CachedObjRef ref;
    SaveRecord rec;
    uint64_t print = 0;        // the print of the record last applied here, or of this player's own piece
    bool confirmed = false;    // the host's state has named it
    Clock::time_point since{};
    // This copy's remakes of a lost piece, and the earliest the next may run (Backoff): a piece the game takes away
    // again was made every poll for good. A piece that has held for kHeld starts over.
    uint8_t remakes = 0;
    Clock::time_point remakeAfter{};
};
std::unordered_map<std::wstring, Known> g_known;
constexpr uint8_t kFreeTries = 3;
constexpr auto kHeld = std::chrono::seconds(30);
// The wait before try `n` (from 1): none for the first kFreeTries, then 2 s doubling to a minute.
Clock::duration Backoff(uint8_t n) {
    if (n <= kFreeTries) return Clock::duration::zero();
    const int doublings = std::min<int>(n - kFreeTries - 1, 5);
    return std::min<Clock::duration>(std::chrono::seconds(2) * (1 << doublings), std::chrono::seconds(60));
}
struct Pending {
    uint8_t op = 0;
    SaveRecord rec;
    Clock::time_point at{};
};
std::unordered_map<std::wstring, Pending> g_inbox;
std::unordered_map<std::wstring, Clock::time_point> g_saveKeys;   // pieces the save made here, till the host names them
// Pieces this player took away, till the host's answer: a state of one the host sent before it took it (a joiner's replay
// goes to every client) would make it again here.
constexpr auto kTakenLife = std::chrono::seconds(5);
std::unordered_map<std::wstring, Clock::time_point> g_takenHere;
bool g_seeded = false;

uint32_t g_sent = 0, g_applied = 0, g_made = 0, g_refused = 0, g_taken = 0;

coop::net::Session* Live() {
    coop::net::Session* s = g_session.load(std::memory_order_acquire);
    return s && s->connected() ? s : nullptr;
}

bool ValidKey(const std::wstring& k) {
    if (k.empty() || k == L"None" || k.size() > 128) return false;
    for (wchar_t c : k)
        if (c < 32 || c > 126) return false;
    return true;
}

bool InWorld(float v) { return std::isfinite(v) && std::fabs(v) <= coop::net::kMaxCoord; }

template <class G>
size_t Count(const G& groups) {
    size_t n = 0;
    for (const auto& g : groups) n += g.size();
    return n;
}

// The pieces this lane carries: buried loot alone. The laid pieces (a rug, a sticker, a string of lights, a faucet, a
// candle) are coop/building's (building_laid), the host's lane for every laid piece.
bool Carried(B::Kind k) { return k == B::Kind::Buried; }

// A piece's record as the wire may carry it: a class this lane carries, its transform in the world, its values few and
// finite.
bool RecordSane(const SaveRecord& r) {
    const B::Kind kind = B::KindOfClass(r.className);
    if (!Carried(kind)) return false;
    for (size_t i = 0; i < r.xform.size(); ++i)
        if (!std::isfinite(r.xform[i]) || (i >= 4 && i <= 6 && !InWorld(r.xform[i]))) return false;
    const size_t n = Count(r.bools) + Count(r.floats) + Count(r.ints) + Count(r.strings) + r.signals.size() +
                     Count(r.classes) + Count(r.vectors) + Count(r.rotators) + Count(r.transforms) + Count(r.bytes) +
                     Count(r.names);
    if (n > kMaxElements) return false;
    for (const auto& g : r.floats)
        for (float v : g)
            if (!std::isfinite(v)) return false;
    for (const auto& g : r.vectors)
        for (const auto& v : g)
            if (!InWorld(v[0]) || !InWorld(v[1]) || !InWorld(v[2])) return false;
    return true;
}

// What a piece is, for "has it changed": its whole record but its transform, which a sticker on a moving prop changes
// every frame and the prop's own lane carries.
uint64_t Print(const SaveRecord& r) {
    SaveRecord c = r;
    c.xform = {};
    // A buried item's floats are its life (`time`, `s`), which runs down on the host every tick; a copy's does not run
    // (B::Park) and the host ends the item itself, so the life is not a change to send.
    if (B::KindOfClass(c.className) == B::Kind::Buried) c.floats.clear();
    // A candle's float is its burn left (`time`), which every lit copy's own tick burns down: only its being lit is a change
    // (a lighter's or a neighbour's flame), and the record then sent carries the burn.
    if (B::KindOfClass(c.className) == B::Kind::Candle)
        for (auto& g : c.floats)
            for (float& f : g) f = f > 0.f ? 1.f : 0.f;
    std::vector<uint8_t> b;
    W::SerSave(b, c);
    return coop::blob_chunks::Fnv64(b);
}

std::vector<uint8_t> Blob(uint8_t op, const std::wstring& key, const SaveRecord* rec) {
    std::vector<uint8_t> b;
    W::AppU8(b, op);
    W::AppWStr(b, key);
    if (rec) W::SerSave(b, *rec);
    return b;
}

bool Parse(const std::vector<uint8_t>& b, uint8_t& op, std::wstring& key, SaveRecord& rec) {
    size_t o = 0;
    if (!W::RdU8(b, o, op) || !W::RdWStr(b, o, key) || !ValidKey(key)) return false;
    if (op == kOpGone) return o == b.size();
    return op == kOpState && W::DeSave(b, o, rec) && o == b.size() && rec.key == key && RecordSane(rec);
}

std::unordered_map<std::wstring, void*> PiecesByKey() {
    std::vector<void*> pieces;
    B::List(pieces);
    std::unordered_map<std::wstring, void*> out;
    for (void* p : pieces) {
        const std::wstring key = B::KeyOf(p);
        // Only a piece this lane can send: one the host cannot name is never judged here as not the host's.
        if (ValidKey(key) && Carried(B::KindOf(p))) out.emplace(key, p);
    }
    return out;
}

void* PieceByKey(const std::wstring& key) {
    const auto all = PiecesByKey();
    const auto it = all.find(key);
    return it == all.end() ? nullptr : it->second;
}

// A key's actor in this world: a keyed prop, then whatever the game's own map holds.
void* ResolveKey(const std::wstring& key) {
    if (!ValidKey(key)) return nullptr;
    if (void* p = coop::prop_key_index::Find(key)) return p;
    void* a = ue_wrap::keyed_objects::Available() ? ue_wrap::keyed_objects::Resolve(key.c_str()) : nullptr;
    return a && R::IsLive(a) ? a : nullptr;
}

// A sticker's surface in this world. False when the surface its record names is not here (yet).
bool StickerEnds(const SaveRecord& r, void*& a, void*& b) {
    std::wstring ka, kb;
    a = b = nullptr;
    if (!B::NailKeys(r, ka, kb)) return true;
    a = ResolveKey(ka);
    b = ResolveKey(kb);
    return (!ValidKey(ka) || a) && (!ValidKey(kb) || b);
}

bool ApplyHere(void* piece, const SaveRecord& r, ue_wrap::save_record::ClassLoad load) {
    void* a = nullptr;
    void* b = nullptr;
    StickerEnds(r, a, b);
    return B::Apply(piece, r, a, b, load);
}

void* Body(int slot) {
    coop::RemotePlayer* rp = coop::players::Registry::Get().Puppet(static_cast<uint8_t>(slot));
    void* body = rp && rp->valid() ? rp->GetActor() : nullptr;
    return body && R::IsLive(body) ? body : nullptr;
}

bool Within(void* body, float x, float y, float z, float reach) {
    ue_wrap::FVector at{};
    if (!body || !E::TryGetActorLocation(body, at)) return false;
    const float dx = at.X - x, dy = at.Y - y, dz = at.Z - z;
    return dx * dx + dy * dy + dz * dz <= reach * reach;
}

const char* KindName(B::Kind k) {
    switch (k) {
    case B::Kind::Rug: return "rug";
    case B::Kind::Sticker: return "sticker";
    case B::Kind::Lights: return "string of lights";
    case B::Kind::Faucet: return "faucet";
    case B::Kind::Buried: return "buried item";
    case B::Kind::Candle: return "candle";
    default: return "piece";
    }
}

// ---- HOST ----------------------------------------------------------------------------------------------------------

void HostMake(coop::net::Session& s, const Intent& in) {
    if (!s.IsSlotWorldReady(in.slot)) return;
    const B::Kind kind = B::KindOfClass(in.rec.className);
    if (PieceByKey(in.key)) return;   // the host has it: a repeat, or a key that is not this client's to make
    if (!Within(Body(in.slot), in.rec.xform[4], in.rec.xform[5], in.rec.xform[6], kMakeReachCm)) {
        ++g_refused;
        UE_LOGW("build_sync: slot %d's %s '%ls' lies out of its reach -- refused", in.slot, KindName(kind), in.key.c_str());
        return;
    }
    if (g_clientMade >= kMaxClientPieces) {
        ++g_refused;
        UE_LOGW("build_sync: %zu pieces made for clients -- slot %d's refused", g_clientMade, in.slot);
        return;
    }
    void* piece = B::Spawn(in.rec);
    if (!piece) return;
    if (!ApplyHere(piece, in.rec, ue_wrap::save_record::ClassLoad::LookupOnly)) {
        E::DestroyActor(piece);
        UE_LOGW("build_sync: slot %d's %s '%ls' would not load", in.slot, KindName(kind), in.key.c_str());
        return;
    }
    ++g_clientMade;
    ++g_made;
    g_rows[in.key].pending = true;
    UE_LOGI("build_sync: slot %d made %s '%ls' on the host", in.slot, KindName(kind), in.key.c_str());
}

void HostTake(coop::net::Session& s, const Intent& in) {
    void* piece = PieceByKey(in.key);
    ue_wrap::FVector at{};
    if (!s.IsSlotWorldReady(in.slot) || !piece || !E::TryGetActorLocation(piece, at)) return;
    if (!Within(Body(in.slot), at.X, at.Y, at.Z, kTakeReachCm)) {
        ++g_refused;
        UE_LOGW("build_sync: slot %d took '%ls' out of reach -- refused", in.slot, in.key.c_str());
        return;
    }
    ++g_taken;
    UE_LOGI("build_sync: slot %d took %s '%ls' away", in.slot, KindName(B::KindOf(piece)), in.key.c_str());
    E::DestroyActor(piece);   // the game's own drop, which the prop lanes carry
}

// The piece's record to every client when it is new or changed since it was last sent; `key` is set to its key. True
// when the piece is keyed and its record is sane, sent or not.
bool SendPiece(coop::net::Session& s, void* p, std::wstring& key) {
    // A buried item's record does not change once it is sent (its life, the one thing that runs, is no change: Print), and
    // the game buries hundreds around the players: a capture of each, twice a second, cost the host's frame 15-20 ms.
    if (B::KindOf(p) == B::Kind::Buried) {
        key = B::KeyOf(p);
        const auto it = g_rows.find(key);
        if (ValidKey(key) && it != g_rows.end() && it->second.print && !it->second.pending && it->second.ref.Is(p)) return true;
    }
    SaveRecord rec;
    if (!B::Capture(p, rec)) return false;   // getData keys a piece that had no key yet
    key = B::KeyOf(p);
    if (!ValidKey(key) || rec.key != key || !RecordSane(rec)) return false;
    Row& row = g_rows[key];
    const uint64_t print = Print(rec);
    if (!row.pending && row.print == print && row.ref.Is(p)) return true;
    const std::vector<uint8_t> blob = Blob(kOpState, key, &rec);
    if (!coop::blob_chunks::SendBlob(&s, coop::net::ReliableKind::BuildState, ++g_blobSeq, blob)) return true;
    if (!row.print) UE_LOGI("build_sync: %s '%ls' is the host's", KindName(B::KindOf(p)), key.c_str());
    row.ref.Set(p);
    row.print = print;
    row.pending = false;
    ++g_sent;
    return true;
}

void HostPoll(coop::net::Session& s) {
    std::vector<Intent> intents;
    intents.swap(g_intents);
    for (const Intent& in : intents) {
        if (in.op == kOpState) HostMake(s, in);
        else HostTake(s, in);
    }
    // No client to send to yet: a joiner gets every piece at its ready edge.
    bool anyReady = false;
    for (int slot = 1; slot < static_cast<int>(coop::net::kMaxPeers) && !anyReady; ++slot)
        anyReady = s.IsSlotWorldReady(slot);
    if (!anyReady) return;
    std::vector<void*> pieces;
    B::List(pieces);
    std::unordered_set<std::wstring> seen;
    for (void* p : pieces) {
        std::wstring key = B::KeyOf(p);
        // Pieces that share a key (the underground spawner's buried items all take one) cannot be told apart by it,
        // here or on a client: the first of them is the key's piece, and the rest are not sent. Before, each poll sent
        // every one of them in turn, each taking the key's row from the last -- 190 records twice a second on a fresh
        // save, about 340 KB/s to the clients for nothing.
        if (ValidKey(key) && seen.count(key)) {
            if (g_sharedSaid.insert(key).second)
                UE_LOGW("build_sync: %s '%ls' shares its key with an earlier piece -- the first is the key's, the rest are "
                        "not sent (said once per key)", KindName(B::KindOf(p)), key.c_str());
            continue;
        }
        if (ValidKey(key)) seen.insert(key);
        if (SendPiece(s, p, key)) seen.insert(key);
    }
    for (auto it = g_rows.begin(); it != g_rows.end();) {
        if (seen.count(it->first)) {
            ++it;
            continue;
        }
        if (it->second.print) {
            const std::vector<uint8_t> blob = Blob(kOpGone, it->first, nullptr);
            if (!coop::blob_chunks::SendBlob(&s, coop::net::ReliableKind::BuildState, ++g_blobSeq, blob)) {
                ++it;
                continue;
            }
            UE_LOGI("build_sync: '%ls' went", it->first.c_str());
        }
        it = g_rows.erase(it);
    }
}

// ---- CLIENT --------------------------------------------------------------------------------------------------------

bool SendIntent(coop::net::Session& s, uint8_t op, const std::wstring& key, const SaveRecord* rec) {
    const std::vector<uint8_t> blob = Blob(op, key, rec);
    return coop::blob_chunks::SendBlob(&s, coop::net::ReliableKind::BuildIntent, ++g_blobSeq, blob);
}

// The host's piece on this copy. False to try again on a later poll.
bool Make(const std::wstring& key, const SaveRecord& rec, void* piece, bool lastTry, Clock::time_point now) {
    Known& k = g_known[key];
    const uint64_t print = Print(rec);
    if (piece && k.confirmed && k.print == print) return true;
    void* a = nullptr;
    void* b = nullptr;
    if (!StickerEnds(rec, a, b) && !lastTry) return false;
    const bool made = !piece;
    if (made) {
        piece = B::Spawn(rec);
        if (!piece) return false;
    }
    if (!B::Apply(piece, rec, a, b, ue_wrap::save_record::ClassLoad::Immediate)) {
        if (made) B::DestroyQuiet(piece);
        return false;
    }
    // The key its record gave it is the one it is found by: under another, the next poll would not find it and make
    // one more, a copy each poll (atv_runtime_mirror's ResolveSpawn checks the same).
    if (made && B::KeyOf(piece) != key) {
        UE_LOGW("build_sync: the host's '%ls' came up here as '%ls' -- not kept", key.c_str(), B::KeyOf(piece).c_str());
        B::DestroyQuiet(piece);
        return false;
    }
    B::Park(piece);
    k.ref.Set(piece);
    k.rec = rec;
    k.print = print;
    k.confirmed = true;
    k.since = now;
    g_saveKeys.erase(key);
    ++g_applied;
    if (made) UE_LOGI("build_sync: the host's %s '%ls' made here", KindName(B::KindOf(piece)), key.c_str());
    return true;
}

// A piece this copy held for the host that is no longer here: this player took it away, or it went with something else.
// True when it is dealt with.
bool Lost(coop::net::Session& s, const std::wstring& key, Known& k, Clock::time_point now) {
    const B::Kind kind = B::KindOfClass(k.rec.className);
    void* body = coop::players::Registry::Get().Local();
    const bool near = Within(body, k.rec.xform[4], k.rec.xform[5], k.rec.xform[6], kTakeReachCm);
    // A rug or a string of lights goes into the hand of the player who takes it up (its action 7); a sticker's action 7
    // peels it off; a faucet's takes it up as its kit; a candle's use takes it back into the hand.
    const bool takeable = kind == B::Kind::Rug || kind == B::Kind::Sticker || kind == B::Kind::Lights ||
                          kind == B::Kind::Faucet || kind == B::Kind::Candle;
    if (k.confirmed && takeable && near) {
        if (!SendIntent(s, kOpGone, key, nullptr)) return false;
        g_takenHere[key] = now + kTakenLife;
        UE_LOGI("build_sync: this player took %s '%ls' away -- the host takes it", KindName(kind), key.c_str());
        return true;
    }
    if (!k.confirmed) return true;   // this player's own, which the host never had
    const SaveRecord rec = k.rec;   // made again from its record, once its ends are here
    if (now < k.remakeAfter) return false;
    const uint8_t tries = k.remakes < 0xFF ? ++k.remakes : k.remakes;
    k.remakeAfter = now + Backoff(static_cast<uint8_t>(tries + 1));
    if (tries == kFreeTries + 1)
        UE_LOGW("build_sync: the host's %s '%ls' was made again %u times here and did not stay -- made less often",
                KindName(kind), key.c_str(), static_cast<unsigned>(kFreeTries));
    if (Make(key, rec, nullptr, false, now)) {
        UE_LOGI("build_sync: the host's %s '%ls' was lost here -- made again", KindName(kind), key.c_str());
        static unsigned s_refused = 0;   // [dev] the red arm: a remade piece the game takes away again
        if (coop::dev_refuse::Refuse("buildlose", s_refused))
            if (void* const piece = k.ref.Get()) B::DestroyQuiet(piece);
    }
    return false;
}

void ClientPoll(coop::net::Session& s, Clock::time_point now) {
    if (!coop::net_pump::HasAnnouncedWorldReady() ||
        coop::join_progress::CurrentPhase() != coop::join_progress::Phase::Idle)
        return;
    auto here = PiecesByKey();
    if (!g_seeded) {
        g_seeded = true;
        for (const auto& e : here) g_saveKeys.emplace(e.first, now);
    }
    for (const auto& e : here) {
        B::Park(e.second);
        if (g_known.count(e.first) || g_saveKeys.count(e.first)) continue;
        // A piece this player made: the host makes its own under this key, and its state answers.
        SaveRecord rec;
        if (!B::Capture(e.second, rec) || rec.key != e.first || !RecordSane(rec)) continue;
        if (!SendIntent(s, kOpState, e.first, &rec)) continue;
        Known& k = g_known[e.first];
        k.ref.Set(e.second);
        k.rec = rec;
        k.print = Print(rec);
        k.since = now;
        UE_LOGI("build_sync: this player made %s '%ls' -- the host makes it", KindName(B::KindOf(e.second)),
                e.first.c_str());
    }
    for (auto it = g_known.begin(); it != g_known.end();) {
        Known& k = it->second;
        bool present = here.count(it->first) > 0;
        // [dev] the red arm's first loss: one host rug here, taken away once (a rug, so the loss is a remake).
        static bool s_lostOne = false;
        if (present && !s_lostOne && k.confirmed && coop::dev_refuse::Armed("buildlose") &&
            B::KindOf(here[it->first]) == B::Kind::Rug) {
            s_lostOne = true;
            B::DestroyQuiet(here[it->first]);
            here.erase(it->first);
            present = false;
            UE_LOGI("[REFUSE] buildlose: the host's rug '%ls' taken away here", it->first.c_str());
        }
        if (!k.confirmed && now - k.since > kEchoLife) {
            if (present) B::DestroyQuiet(here[it->first]);
            ++g_refused;
            UE_LOGW("build_sync: the host never answered this player's '%ls' -- it goes", it->first.c_str());
            it = g_known.erase(it);
            continue;
        }
        if (present && k.remakes && now - k.since > kHeld) k.remakes = 0;
        if (present || g_inbox.count(it->first)) {
            ++it;
            continue;
        }
        it = Lost(s, it->first, k, now) ? g_known.erase(it) : std::next(it);
    }
    for (auto it = g_saveKeys.begin(); it != g_saveKeys.end();) {
        if (now - it->second < kSaveLife) {
            ++it;
            continue;
        }
        const auto p = here.find(it->first);
        if (p != here.end()) B::DestroyQuiet(p->second);
        UE_LOGI("build_sync: '%ls' of the save is not the host's -- it goes here", it->first.c_str());
        it = g_saveKeys.erase(it);
    }
    // The host's states last: a piece this player made since the last poll is sent first.
    for (auto it = g_inbox.begin(); it != g_inbox.end();) {
        const auto p = here.find(it->first);
        void* piece = p == here.end() ? nullptr : p->second;
        const auto taken = g_takenHere.find(it->first);
        if (taken != g_takenHere.end() && (it->second.op == kOpGone || now >= taken->second)) {
            g_takenHere.erase(taken);
        } else if (taken != g_takenHere.end() && !piece) {
            UE_LOGI("build_sync: the host's state of '%ls', which this player took away, came before its answer -- not "
                    "made again", it->first.c_str());
            it = g_inbox.erase(it);
            continue;
        }
        if (it->second.op == kOpGone) {
            if (piece) B::DestroyQuiet(piece);
            g_known.erase(it->first);
            g_saveKeys.erase(it->first);
            UE_LOGI("build_sync: the host's '%ls' went here", it->first.c_str());
            it = g_inbox.erase(it);
            continue;
        }
        const bool last = now - it->second.at > kStateLife;
        it = Make(it->first, it->second.rec, piece, last, now) || last ? g_inbox.erase(it) : std::next(it);
    }
}

void Reset() {
    g_rows.clear();
    g_sharedSaid.clear();
    g_intents.clear();
    g_known.clear();
    g_inbox.clear();
    g_saveKeys.clear();
    g_takenHere.clear();
    g_seeded = false;
    g_clientMade = 0;
}

}  // namespace

void Install(coop::net::Session* session) { g_session.store(session, std::memory_order_release); }

void Tick() {
    coop::net::Session* s = Live();
    if (!s) return;
    const Clock::time_point now = Clock::now();
    if (now - g_lastSweep >= kSweepEvery) {
        g_lastSweep = now;
        g_asmState.Sweep(now, kAssemblyTtl);
        g_asmIntent.Sweep(now, kAssemblyTtl);
    }
    if (!g_poll.Due(now)) return;
    const uint32_t world = ue_wrap::world_identity::Generation();
    if (world != g_world) {
        g_world = world;
        Reset();
    }
    if (s->role() == coop::net::Role::Host) HostPoll(*s);
    else if (s->role() == coop::net::Role::Client) ClientPoll(*s, now);
}

void OnStateChunk(const coop::net::BlobChunkPayload& p, int senderSlot) {
    coop::net::Session* s = Live();
    if (!s || s->role() != coop::net::Role::Client || senderSlot != 0) return;
    std::vector<uint8_t> blob;
    if (!g_asmState.OnChunk(p, 0, blob)) return;
    uint8_t op = 0;
    std::wstring key;
    SaveRecord rec;
    if (!Parse(blob, op, key, rec)) {
        UE_LOGW("build_sync: a malformed piece from the host -- dropped");
        return;
    }
    Pending& pd = g_inbox[key];
    pd.op = op;
    pd.rec = std::move(rec);
    pd.at = Clock::now();
}

void OnIntentChunk(const coop::net::BlobChunkPayload& p, int senderSlot) {
    coop::net::Session* s = Live();
    if (!s || s->role() != coop::net::Role::Host || senderSlot <= 0 || senderSlot >= static_cast<int>(coop::net::kMaxPeers))
        return;
    std::vector<uint8_t> blob;
    if (!g_asmIntent.OnChunk(p, static_cast<uint8_t>(senderSlot), blob)) return;
    Intent in;
    if (!Parse(blob, in.op, in.key, in.rec)) {
        UE_LOGW("build_sync: a malformed piece from slot %d -- dropped", senderSlot);
        return;
    }
    in.slot = senderSlot;
    if (g_intents.size() >= 64) return;
    g_intents.push_back(std::move(in));
}

void QueueConnectBroadcastForSlot(int /*slot*/) {
    for (auto& entry : g_rows) entry.second.pending = true;
}

void OnPeerLeftSlot(int slot) {
    if (slot <= 0 || slot >= static_cast<int>(coop::net::kMaxPeers)) return;
    g_asmIntent.ClearSlot(static_cast<uint8_t>(slot));
}

void OnDisconnect() {
    if (g_sent || g_applied || g_made || g_refused || g_taken)
        UE_LOGI("build_sync: session end -- states sent=%u made here=%u client pieces=%u taken=%u refused=%u", g_sent,
                g_applied, g_made, g_taken, g_refused);
    g_sent = g_applied = g_made = g_refused = g_taken = 0;
    Reset();
    g_asmState.Clear();
    g_asmIntent.Clear();
    g_session.store(nullptr);
}

}  // namespace coop::build_sync
