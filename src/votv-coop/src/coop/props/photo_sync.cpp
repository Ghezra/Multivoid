// coop/props/photo_sync.cpp -- see coop/props/photo_sync.h.
//
// 0.9.0n. prop_digcam_C: playerHandUse_LMB (and actionOptionIndex action 4, its own arrow's view) calls the gamemode's
// `photo(location, rotation, flash)`, which calls makePhoto and two frames on appends the capture (a JPEG, quality 85)
// to saveSlot.photos (measured: the gallery's length at makePhoto's entry is the capture's index); makePhoto: with
// `canPrint`, a 0.2 s delay, checkPaper (a paper taken from the pocket, true)
// and then photos_phys[last] = photos[last], a prop_photo_C spawned at the player with index and originalIndex = last,
// its loadImage, and putObjectInventory2; without a paper the hint "No paper found!". prop_photo_C: loadImage reads
// photos_phys[index] into its material; loadData reads `index` from the record's ints and calls loadImage. The judge is
// the project's own (a per-sender IntentQueue), as coop/props/prop_switch_sync; the grant before the asker's paper is
// taken is the two-phase shape of a client's item that must survive a refusal. The pictures ride the object-content
// lane (coop/object_content) as its photo kind: a client's capture to the host, walked as the game's JPEG before the
// host files it, and the host's filed picture to every other peer and to a joiner, keyed by its index in the save.

#include "coop/props/photo_sync.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"  // the drill's reds
#include "coop/net/bulk/bulk_types.h"
#include "coop/net/intent_queue.h"
#include "coop/net/net_clock.h"
#include "coop/net/protocol.h"
#include "coop/net/refusal_tally.h"
#include "coop/net/session.h"
#include "coop/object_content/content.h"
#include "coop/object_content/content_adapter.h"
#include "coop/object_content/formats/jpeg.h"
#include "coop/player/hand_item.h"
#include "coop/player/players_registry.h"
#include "coop/player/roster_ledger.h"  // PerSlotState
#include "coop/props/hand_verb_deny.h"
#include "ue_wrap/actors/photo_store.h"
#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/class_resolve.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/core/types.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/facts/function_row.h"
#include "ue_wrap/world/world_instances.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <map>
#include <set>
#include <tuple>
#include <vector>

namespace coop::photo_sync {
namespace {

namespace N  = coop::net;
namespace R  = ue_wrap::reflection;
namespace E  = ue_wrap::engine;
namespace sg = ue_wrap::script_gate;
namespace OC = coop::object_content;
namespace CR = ue_wrap::class_resolve;
namespace PS = ue_wrap::photo_store;
namespace HI = coop::hand_item;

UE_FACT_FN(kRowMake, "photo_sync", L"prop_digcam_C", L"makePhoto", Declared);
UE_FACT_FN(kRowPaper, "photo_sync", L"prop_digcam_C", L"checkPaper", Declared);
UE_FACT_FN(kRowLoad, "photo_sync", L"prop_photo_C", L"loadImage", Declared);
constexpr int kTagMake = 0x50484F01, kTagPaper = 0x50484F02, kTagLoad = 0x50484F03;  // 'PHO'

constexpr const wchar_t* kCamClass = L"prop_digcam_C", *kPrintCamClass = L"prop_digcam_print_C";  // the store's two
constexpr const wchar_t* kPhotoClass = L"prop_photo_C";
constexpr uint8_t kNoGrant = 0xFF;
constexpr uint32_t kMaxTotal = 1600000;      // a picture past 1.6 MB is no camera's
static_assert(kMaxTotal <= OC::kCeilingBytes, "a photo's bound must be under the lane's ceiling");
// The lane's photo kind: Ghezra/Multivoid's, below the top (upstream's run up from 1; upstream's selftest takes 7 as a kind
// nobody registers). Its keys: a client's upload names its slot and its ask (the top bit set); the host's filed picture
// names its index in the save.
constexpr OC::Kind kKind = 6;
constexpr OC::Key kUploadBit = 1ull << 63;
constexpr int32_t kMaxIndex = 1 << 20;       // a picture index past this is no save's
constexpr uint64_t kQuietMs = 600;           // HOST: its own makePhoto's 0.2 s and its capture's frames, and margin
constexpr uint64_t kGrantMs = 30000;         // HOST: a granted capture not here by then is no longer filed
constexpr uint64_t kCaptureMs = 2000;        // CLIENT: a granted print's capture not in the gallery by then is lost
// A print is a click and a 0.2 s delay: one a second, two at once, from an honest sender; past it an ask waits.
constexpr N::IntentBudget kBudget{2.0f, 1.0f};
constexpr size_t kMaxPending = 4;
constexpr size_t kMaxAsked = 4;              // CLIENT: asks not yet answered
constexpr int kCap = 256;

N::Session* g_session = nullptr;
bool g_watched = false;
bool g_settled = false;
void* g_applying = nullptr;  // CLIENT: the camera whose makePhoto runs as the game's own
void* g_noPaper = nullptr;   // CLIENT: the camera whose next checkPaper answers no paper (the hint's run)
uint32_t g_askSeq = 0;
void* g_found[kCap];
dev::Counts g_counts;

// The drill's reds (developer knobs, off): the client's makePhoto runs as the game's, unasked; the two-phase grant is off
// (the client takes its paper before it asks, and the host files a capture it never granted); the host sends a joiner no
// picture.
bool AskOff() {
    static const bool s = coop::config::ResolveFlag(coop::config_registry::rows::photo_ask_off);
    return s;
}
bool GrantOff() {
    static const bool s = coop::config::ResolveFlag(coop::config_registry::rows::photo_grant_off);
    return s;
}
bool JoinOff() {
    static const bool s = coop::config::ResolveFlag(coop::config_registry::rows::photo_join_off);
    return s;
}

// CLIENT: an ask not answered yet: its camera, the capture it prints, and whether the red took the paper already.
struct Asked {
    ue_wrap::CachedObjRef cam;
    int32_t capture = -1;
    bool paperTaken = false;
};
std::map<uint32_t, Asked> g_asked;

// CLIENT: a granted print whose capture the gallery does not hold yet (the grant came back inside the capture's two
// frames). Its paper is taken only once the capture is there: a click inside the game's 0.5 s photo reload makes none.
struct Due {
    uint32_t seq = 0;
    Asked ask;
    uint64_t until = 0;
};
std::vector<Due> g_due;

// The lane's objects of the photo kind: an upload (a client's capture, on the client until the host files it, and on the
// host while it lands) or a filed picture (on the host its index in the save, on a client where the host's copy lands).
// The lane hands an apply and a capture the object alone, so each entry names its own key. Game thread.
struct Entry {
    OC::Key key = 0;
    std::vector<uint8_t> bytes;   // a client's upload: its capture
};
std::map<OC::Key, Entry> g_entries;
OC::Key UploadKey(uint8_t slot, uint32_t seq) { return kUploadBit | (static_cast<OC::Key>(slot) << 32) | seq; }
bool IsUpload(OC::Key k) { return (k & kUploadBit) != 0; }
uint8_t UploadSlot(OC::Key k) { return static_cast<uint8_t>((k >> 32) & 0xFF); }
uint32_t UploadSeq(OC::Key k) { return static_cast<uint32_t>(k); }

std::set<int32_t> g_published;  // HOST: the indices whose picture went to every client this session

// HOST: its own capture appends to the gallery at once and its makePhoto prints the gallery's last entry 0.2 s on, so a
// client's print filed between the two would be printed as the host's. A client's print waits out that span.
struct Held {
    int slot = 0;
    uint32_t seq = 0;
    std::vector<uint8_t> pic;
};
std::vector<Held> g_held;
uint64_t g_quietUntil = 0;

bool IsHost() { return g_session && g_session->running() && g_session->role() == N::Role::Host; }
bool IsClient() { return g_session && g_session->running() && g_session->role() == N::Role::Client; }

bool IsA(void* obj, const wchar_t* cls) { return obj && R::IsLive(obj) && R::NameEquals(R::NameOf(R::ClassOf(obj)), cls); }
bool IsCam(void* obj) { return IsA(obj, kCamClass) || IsA(obj, kPrintCamClass); }

R::InstanceOffset s_index(L"index"), s_original(L"originalIndex");
int32_t* IntAt(void* obj, R::InstanceOffset& o) {
    const int32_t off = obj ? o.Of(obj) : -1;
    return off >= 0 ? reinterpret_cast<int32_t*>(static_cast<char*>(obj) + off) : nullptr;
}

bool CanPrint(void* cam) {
    int32_t off = -1;
    uint8_t mask = 0;
    if (!cam || !R::FindBoolProperty(R::ClassOf(cam), L"canPrint", off, mask) || off < 0) return false;
    return (*(static_cast<uint8_t*>(cam) + off) & mask) != 0;
}

bool CallNoArgs(void* obj, const wchar_t* fn) {
    void* const f = obj ? R::FindDispatchFunctionCached(R::ClassOf(obj), fn) : nullptr;
    return f && R::CallFunction(obj, f, nullptr);
}

// The camera's own checkPaper: true takes a paper from the pocket.
bool TakePaper(void* cam) {
    ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(cam), L"checkPaper"));
    return f.valid() && ue_wrap::Call(cam, f) && f.Get<bool>(L"return");
}

// The game's own makePhoto run for its "No paper found!" hint: its checkPaper answers no paper (OnPaperPre).
void NoPaperHint(void* cam) {
    ++g_counts.noPaper;
    g_noPaper = cam;
    g_applying = cam;
    CallNoArgs(cam, L"makePhoto");
    g_applying = nullptr;
}


// HOST: the picture of `index` to every ready client but `except`, by the object-content lane (its capture reads the save).
int QueueToClients(int32_t index, int except) {
    int queued = 0;
    for (int slot = 1; slot < static_cast<int>(N::kMaxPeers); ++slot)
        if (slot != except && g_session->IsSlotReady(slot)) {
            OC::QueueBoardTo(slot, kKind, static_cast<OC::Key>(index));
            ++queued;
        }
    return queued;
}

// Every photo copy here of `index` shows its picture again. The walk runs once per picture received, never on a timer.
int Reload(int32_t index) {
    const int n = ue_wrap::world_instances::Find(kPhotoClass, g_found, kCap);
    int reloaded = 0;
    for (int i = 0; i < n; ++i) {
        const int32_t* const idx = IntAt(g_found[i], s_index);
        if (IsA(g_found[i], kPhotoClass) && idx && *idx == index && CallNoArgs(g_found[i], L"loadImage")) ++reloaded;
    }
    return reloaded;
}

// HOST: the picture of `index` to every client, once a session.
void Publish(int32_t index, uint8_t grant) {
    std::vector<uint8_t> pic;
    if (!IsHost() || !g_session->connected() || index < 0 || index >= kMaxIndex || !PS::Read(true, index, pic)) return;
    if (grant == kNoGrant && !g_published.insert(index).second) return;
    g_published.insert(index);
    // A client's print goes to every other client: the printer holds its own capture, filed at the index the host answers.
    const bool ok = QueueToClients(index, grant == kNoGrant ? -1 : grant) >= 0;
    if (ok) {
        ++g_counts.published;
        g_counts.lastPublished = index;
    }
    UE_LOGI("photo_sync: HOST photo %d's picture (%zu bytes) queued to every client%s (ok=%d)", index, pic.size(),
            grant == kNoGrant ? "" : ", a client's print", ok ? 1 : 0);
}

// ---- the gate ----------------------------------------------------------------------------------------------------------

// CLIENT: the print is the host's to grant. Its capture will be the gallery's next entry: `photo` appends it two frames on.
sg::Verdict OnMakePre(const sg::Call& c) {
    if (IsHost()) g_quietUntil = N::NowMs() + kQuietMs;  // its own print takes the gallery's last entry: hold a client's
    if (!IsClient() || !c.object || c.object == g_applying || !CanPrint(c.object)) return sg::Verdict::Run;
    if (AskOff()) {
        ++g_counts.ranLocal;
        UE_LOGI("photo_sync: CLIENT photo_ask_off -- the print runs on this machine alone");
        return sg::Verdict::Run;
    }
    Asked a;
    a.capture = PS::Count(false);
    if (GrantOff()) {  // the red: the paper is taken before the host has said anything
        if (!TakePaper(c.object)) {
            NoPaperHint(c.object);
            return sg::Verdict::Cancel;
        }
        a.paperTaken = true;
    }
    N::PhotoAskPayload p{};
    p.seq = ++g_askSeq;
    if (p.seq == 0) p.seq = g_askSeq = 1;
    const bool ok = g_session->SendReliable(N::ReliableKind::PhotoAsk, &p, sizeof(p));
    if (ok) {
        ++g_counts.asked;
        if (g_asked.size() >= kMaxAsked) g_asked.erase(g_asked.begin());  // the oldest is long past its answer
        a.cam.Set(c.object);
        g_asked[p.seq] = a;
    }
    UE_LOGI("photo_sync: CLIENT printed capture %d -- ask %u to the host (ok=%d)", a.capture, p.seq, ok ? 1 : 0);
    return sg::Verdict::Cancel;
}

// CLIENT: the game's makePhoto run for its hint finds no paper.
sg::Verdict OnPaperPre(const sg::Call& c) {
    if (!IsClient() || !c.object || c.object != g_noPaper || !c.function || !c.locals) return sg::Verdict::Run;
    g_noPaper = nullptr;
    static R::ParamOffset s_ret(L"return");
    const int32_t off = s_ret.Of(c.function);
    if (off >= 0) c.locals[off] = 0;
    return sg::Verdict::Cancel;
}

// HOST: every picture its copies show goes to the clients.
void OnLoadPost(const sg::Call& c) {
    if (!IsHost() || !c.object || !g_session->connected()) return;
    if (const int32_t* const idx = IntAt(c.object, s_index)) Publish(*idx, kNoGrant);
}

// ---- the client's picture ------------------------------------------------------------------------------------------

// CLIENT: the host's picture is this machine's for its index; the printer pockets its photo.
void TakeImage(uint8_t grant, int32_t index, const std::vector<uint8_t>& pic) {
    if (!PS::WritePhys(index, pic)) {
        UE_LOGW("photo_sync: CLIENT photo %d's picture (%zu bytes) was not written here", index, pic.size());
        return;
    }
    const int reloaded = Reload(index);
    UE_LOGI("photo_sync: CLIENT photo %d's picture (%zu bytes) is the host's here; %d copies show it", index, pic.size(),
            reloaded);
    if (grant != coop::players::Registry::Get().LocalPeerId()) return;
    void* const me = coop::players::Registry::Get().Local();
    const CR::Resolved rc = CR::ResolveClass(kPhotoClass, CR::AnyFamily(), CR::Load::Immediate);
    ue_wrap::FVector at{};
    if (!me || !rc.cls || !E::TryGetActorLocation(me, at)) return;
    void* const a = E::BeginDeferredSpawn(rc.cls, at, {});
    if (int32_t* const i = IntAt(a, s_index)) *i = index;
    if (int32_t* const o = IntAt(a, s_original)) *o = index;
    void* const photo = a && E::FinishDeferredSpawn(a, at, {}) ? a : nullptr;
    if (photo) CallNoArgs(photo, L"loadImage");
    void* const fn = photo ? R::FindDispatchFunctionCached(R::ClassOf(me), L"putObjectInventory2") : nullptr;
    ue_wrap::ParamFrame f(fn);
    const bool stored = fn && f.valid() && f.Set<void*>(L"inputPin", photo) && f.Set<bool>(L"noNotify", false) &&
                        ue_wrap::Call(me, f);
    if (stored) {
        ++g_counts.pocketed;
        g_counts.lastPocketIndex = index;
    }
    UE_LOGI("photo_sync: CLIENT this player's print is photo %d, pocketed (spawned %d stored %d)", index, photo ? 1 : 0,
            stored ? 1 : 0);
}

// ---- the host's judge ---------------------------------------------------------------------------------------------

// The numbers are dev::Counts::lastWhy's.
enum class Why : uint8_t { Dead = 0, QueueFull = 1, NotHeld = 2 };

const char* WhyName(Why w) {
    switch (w) {
    case Why::Dead:      return "the sender is dead";
    case Why::QueueFull: return "the sender's queue is full";
    case Why::NotHeld:   return "the sender's hand holds no printer camera";
    }
    return "?";
}

// One sender: its queued asks with their bucket, the filing it holds (one at a time) and its refusal latch.
struct Slot {
    N::IntentQueue<N::PhotoAskPayload> queue;
    uint32_t grantSeq = 0;      // the ask whose capture is to be filed; 0 for none
    uint64_t grantUntil = 0;
};
coop::roster_ledger::PerSlotState<Slot> g_slots;
N::RefusalTally g_refusals{"photo_sync"};

void Answer(uint8_t slot, uint32_t seq, uint8_t result, int32_t index = -1) {
    N::PhotoGrantPayload p{};
    p.seq = seq;
    p.result = result;
    p.index = index;
    g_session->SendReliableToSlot(slot, N::ReliableKind::PhotoGrant, &p, sizeof(p));
}

// A refusal: counted, summed per window by the tally, answered, and the refusal cue for a hand the asker thought
// held a printer camera. The asker's copy changed nothing (its makePhoto was cancelled, its paper not taken).
void RefuseAsk(uint8_t slot, uint32_t seq, Why why) {
    ++g_counts.refused;
    g_counts.lastWhy = static_cast<uint8_t>(why);
    g_refusals.Note(slot, WhyName(why), N::RefusalTally::Clock::now());
    Answer(slot, seq, N::kPhotoRefused);
    if (why == Why::NotHeld) coop::hand_verb_deny::Deny(*g_session, slot);
}

void Execute(uint8_t slot, const N::PhotoAskPayload& p) {
    if (coop::players::Registry::Get().LifeOf(slot) == coop::players::PuppetLife::Dead) return RefuseAsk(slot, p.seq, Why::Dead);
    if (!HI::HeldClassIsA(slot, kPrintCamClass)) return RefuseAsk(slot, p.seq, Why::NotHeld);
    Slot& sl = g_slots[slot];
    sl.grantSeq = p.seq;
    sl.grantUntil = N::NowMs() + kGrantMs;
    ++g_counts.granted;
    Answer(slot, p.seq, N::kPhotoGranted);
    UE_LOGI("photo_sync: HOST slot %u's print (ask %u) granted -- its capture is to follow", static_cast<unsigned>(slot), p.seq);
}

// HOST: a granted print's capture, filed in the host's save and sent to every client.
void TakePrint(int slot, uint32_t seq, const std::vector<uint8_t>& pic) {
    if (N::NowMs() < g_quietUntil) {
        if (g_held.size() < 8) g_held.push_back(Held{slot, seq, pic});
        UE_LOGI("photo_sync: HOST slot %d's print waits for the host's own print to take its picture", slot);
        return;
    }
    const int32_t index = PS::AppendGallery(pic);
    if (index < 0 || !PS::WritePhys(index, pic)) {
        UE_LOGW("photo_sync: HOST slot %d's print (%zu bytes) was not filed in the save", slot, pic.size());
        return;
    }
    ++g_counts.filed;
    g_counts.lastFiled = index;
    g_counts.lastFiledSlot = static_cast<uint8_t>(slot);
    UE_LOGI("photo_sync: HOST slot %d's print is photo %d (%zu bytes), filed in the save", slot, index, pic.size());
    if (slot > 0) Answer(static_cast<uint8_t>(slot), seq, N::kPhotoFiled, index);   // the printer prints its own capture there
    Publish(index, static_cast<uint8_t>(slot));
}

// HOST: a whole capture from `slot`: filed when it answers the slot's grant, dropped otherwise.
void OnCapture(int slot, uint32_t seq, const std::vector<uint8_t>& pic) {
    Slot& sl = g_slots[slot];
    const uint64_t now = N::NowMs();
    const bool granted = sl.grantSeq != 0 && sl.grantSeq == seq && now < sl.grantUntil;
    if (!granted && !GrantOff()) {
        ++g_counts.unasked;
        g_refusals.Note(static_cast<uint8_t>(slot), "a capture the host never granted", N::RefusalTally::Clock::now());
        return;
    }
    if (granted) sl.grantSeq = 0;
    TakePrint(slot, seq, pic);
}

// CLIENT: a granted print whose capture is in the gallery: the paper taken (the camera's own checkPaper; none, the game's
// hint), then the capture to the host (op 1, the ask's number).
void SendCapture(uint32_t seq, const Asked& a) {
    void* const cam = a.cam.Get();
    if (!a.paperTaken && (!IsCam(cam) || !TakePaper(cam))) {
        if (IsCam(cam)) NoPaperHint(cam);
        else ++g_counts.noPaper;
        UE_LOGI("photo_sync: CLIENT ask %u granted, but no paper is in the pocket -- nothing printed", seq);
        return;
    }
    const int32_t capture = a.capture;
    std::vector<uint8_t> pic;
    if (!PS::Read(false, capture, pic)) {
        UE_LOGW("photo_sync: CLIENT ask %u granted, but the capture (%d) is unread -- nothing printed", seq, capture);
        return;
    }
    if (pic.size() > kMaxTotal) {
        UE_LOGW("photo_sync: CLIENT ask %u's capture is %zu bytes, past a camera's -- nothing printed", seq, pic.size());
        return;
    }
    const uint8_t me = coop::players::Registry::Get().LocalPeerId();
    const OC::Key key = UploadKey(me, seq);
    g_entries[key] = Entry{key, pic};
    OC::ArmWrite(kKind, key, true);   // the lane reads the entry and streams it to the host
    const bool ok = true;
    if (ok) {
        ++g_counts.sent;
        g_counts.lastSentIndex = capture;
    }
    UE_LOGI("photo_sync: CLIENT ask %u granted: the paper taken, capture %d (%zu bytes) sent (ok=%d)", seq, capture,
            pic.size(), ok ? 1 : 0);
}

// CLIENT: the captures due, sent once the gallery holds them. Nothing announces the gamemode's latent append, so this is
// read each tick only while a granted print waits for it, at most kCaptureMs.
void RunDue() {
    const uint64_t now = N::NowMs();
    for (size_t i = 0; i < g_due.size();) {
        const Due d = g_due[i];
        if (PS::Count(false) > d.ask.capture) SendCapture(d.seq, d.ask);
        else if (now < d.until) {
            ++i;
            continue;
        } else UE_LOGW("photo_sync: CLIENT ask %u's capture (%d) never reached the gallery (a click inside the game's photo "
                       "reload) -- nothing printed, the paper kept", d.seq, d.ask.capture);
        g_due.erase(g_due.begin() + static_cast<std::ptrdiff_t>(i));
    }
}

void SettleWatches() {
    if (!g_watched || g_settled) return;
    sg::ResolvePendingNames();
    const struct { const ue_wrap::facts::Function* row; int tag; } rows[] = {
        {&kRowMake, kTagMake}, {&kRowPaper, kTagPaper}, {&kRowLoad, kTagLoad}};
    for (const auto& r : rows)
        if (!sg::NameWatchSettled(*r.row, r.tag)) return;
    g_settled = true;
    int live = 0;
    for (const auto& r : rows) live += sg::NameWatchLive(*r.row, r.tag) ? 1 : 0;
    if (live == 3) UE_LOGI("photo_sync: the watches on the camera and the photo are live");
    else UE_LOGE("photo_sync: %d of 3 watches on the camera and the photo are live -- a print is its machine's alone", live);
}

// ---- the photo kind of the object-content lane ---------------------------------------------------------------------------

// Any thread: a photo's size is the camera's own and no peer publishes it, so the walk checks the JPEG's structure and its bound.
bool KindFacts(OC::Key key, OC::ObjectFacts& out) {
    out = OC::ObjectFacts{};
    out.boundBytes = kMaxTotal;
    return IsUpload(key) || key < static_cast<OC::Key>(kMaxIndex);
}

OC::FormatResult KindFormat(OC::Key, const uint8_t* bytes, size_t len, const OC::ObjectFacts& facts, const OC::Expected&,
                            OC::DecodedPtr&) {
    return OC::formats::WalkJpeg(bytes, len, facts);
}

// The entry a key names. An upload: on a client the capture it holds; on the host any well-formed key of a client slot, so its
// writer rule (MayWrite) judges it and a stream with no grant is refused there, counted. A filed picture: on the host an index its
// save holds; on a client any index, where the host's copy lands.
void* KindResolve(OC::Key key) {
    if (IsUpload(key)) {
        if (IsHost()) {
            const uint8_t slot = UploadSlot(key);
            if (slot < 1 || slot >= N::kMaxPeers) return nullptr;
            Entry& e = g_entries[key];
            e.key = key;
            return &e;
        }
        const auto it = g_entries.find(key);
        return it != g_entries.end() && !it->second.bytes.empty() ? &it->second : nullptr;
    }
    if (key >= static_cast<OC::Key>(kMaxIndex)) return nullptr;
    if (IsHost() && static_cast<int32_t>(key) >= PS::Count(true)) return nullptr;
    Entry& e = g_entries[key];
    e.key = key;
    return &e;
}

// HOST: a client writes only its own upload, and only one the host granted (photo_grant_off, the drill's red, files any).
bool KindMayWrite(OC::Key key, int slot) {
    if (!IsUpload(key) || UploadSlot(key) != slot || slot < 1 || slot >= static_cast<int>(N::kMaxPeers)) return false;
    const Slot& sl = g_slots[slot];
    const bool granted = sl.grantSeq != 0 && sl.grantSeq == UploadSeq(key) && N::NowMs() < sl.grantUntil;
    if (granted || GrantOff()) return true;
    ++g_counts.unasked;
    g_refusals.Note(static_cast<uint8_t>(slot), "a capture the host never granted", N::RefusalTally::Clock::now());
    g_entries.erase(key);
    return false;
}

// The host's filed picture as its save holds it, and a client's upload as its capture; a host never re-sends an upload (its filed
// picture goes out by its index), so an upload's fan-out finds nothing and ends.
bool KindCapture(void* obj, coop::net::bulk::Bytes& out) {
    const Entry* const e = static_cast<const Entry*>(obj);
    if (!e) return false;
    if (IsUpload(e->key)) {
        if (IsHost() || e->bytes.empty()) return false;
        out.assign(e->bytes.begin(), e->bytes.end());
        return true;
    }
    std::vector<uint8_t> pic;
    if (!IsHost() || !PS::Read(true, static_cast<int32_t>(e->key), pic) || pic.empty()) return false;
    out.assign(pic.begin(), pic.end());
    return true;
}

OC::ApplyOutcome KindApply(void* obj, const OC::Landing& in) {
    Entry* const e = static_cast<Entry*>(obj);
    if (!e || !in.bytes || in.len == 0) return OC::ApplyOutcome::Refused;
    const std::vector<uint8_t> pic(in.bytes, in.bytes + in.len);
    const OC::Key key = e->key;
    if (IsUpload(key)) {
        if (!IsHost()) return OC::ApplyOutcome::Refused;
        g_entries.erase(key);
        OnCapture(UploadSlot(key), UploadSeq(key), pic);
        return OC::ApplyOutcome::Applied;
    }
    if (IsHost()) return OC::ApplyOutcome::Refused;   // the host's save is the source of its pictures
    TakeImage(kNoGrant, static_cast<int32_t>(key), pic);
    return OC::ApplyOutcome::Applied;
}

// CLIENT: an upload's send ended. Its capture is kept until the host answers with the filing; a send that failed ends the print.
void KindSendEnd(OC::Key key, bool sent) {
    if (!IsUpload(key) || sent) return;
    g_entries.erase(key);
    UE_LOGW("photo_sync: CLIENT ask %u's capture did not reach the host -- nothing printed", UploadSeq(key));
}

void RegisterKind() {
    static bool s_done = false;
    if (s_done) return;
    s_done = true;
    OC::Adapter a;
    a.kind = kKind;
    a.name = "photo";
    a.directions = coop::net::bulk::kHostToClient | coop::net::bulk::kClientToHost;
    a.facts = &KindFacts;
    a.format = &KindFormat;
    a.resolve = &KindResolve;
    a.mayWrite = &KindMayWrite;
    a.capture = &KindCapture;
    a.apply = &KindApply;
    a.heavyApply = true;   // the apply writes the save and the photos' loadImage decodes the JPEG on the game thread
    a.hooks.onSendEnd = &KindSendEnd;
    if (!OC::Register(a)) UE_LOGE("photo_sync: the photo kind was not registered on the object-content lane -- no print crosses");
}

}  // namespace

void Install(N::Session* session) {
    g_session = session;
    RegisterKind();
    if (g_watched) return;
    g_watched = true;
    const bool m = sg::WatchName(kRowMake, kTagMake, &OnMakePre, nullptr);
    const bool p = sg::WatchName(kRowPaper, kTagPaper, &OnPaperPre, nullptr);
    const bool l = sg::WatchName(kRowLoad, kTagLoad, nullptr, &OnLoadPost);
    if (!m || !p || !l) UE_LOGE("photo_sync: a watch was refused (makePhoto=%d checkPaper=%d loadImage=%d)", m, p, l);
}

void Tick() {
    g_refusals.Flush(N::RefusalTally::Clock::now());
    SettleWatches();
    if (!g_due.empty()) RunDue();
    if (!IsHost()) return;
    for (uint8_t slot = 1; slot < N::kMaxPeers; ++slot)
        g_slots[slot].queue.Serve(kBudget, N::NowMs, [&](const N::PhotoAskPayload& p) {
            Execute(slot, p);
            return N::Served::Done;
        });
    // A print held for the host's own: the host's makePhoto is latent (its 0.2 s Delay), and nothing announces the end of
    // its print, so the hold is a bound past it, read only while a print waits.
    if (!g_held.empty() && N::NowMs() >= g_quietUntil) {
        std::vector<Held> held;
        held.swap(g_held);
        for (const Held& h : held) TakePrint(h.slot, h.seq, h.pic);
    }
}

void OnAsk(int senderSlot, const N::PhotoAskPayload& p) {
    if (!IsHost() || senderSlot <= 0 || senderSlot >= static_cast<int>(N::kMaxPeers)) return;
    N::PhotoAskPayload copy = p;
    if (!g_slots[senderSlot].queue.Push(std::move(copy), kMaxPending))
        RefuseAsk(static_cast<uint8_t>(senderSlot), p.seq, Why::QueueFull);
}

void OnGrant(const N::PhotoGrantPayload& p) {
    if (!IsClient()) return;
    ++g_counts.answered;
    if (p.result == N::kPhotoFiled) {
        // The host filed this player's capture at its index: the printer prints its own copy there and pockets it.
        const OC::Key key = UploadKey(coop::players::Registry::Get().LocalPeerId(), p.seq);
        const auto e = g_entries.find(key);
        if (e == g_entries.end() || e->second.bytes.empty()) {
            UE_LOGW("photo_sync: CLIENT ask %u filed as photo %d, but its capture is no longer here", p.seq, p.index);
            return;
        }
        const std::vector<uint8_t> pic = std::move(e->second.bytes);
        g_entries.erase(e);
        TakeImage(coop::players::Registry::Get().LocalPeerId(), p.index, pic);
        return;
    }
    const auto it = g_asked.find(p.seq);
    if (it == g_asked.end()) {
        UE_LOGW("photo_sync: CLIENT an answer to ask %u, which this machine holds no ask for -- ignored", p.seq);
        return;
    }
    const Asked a = it->second;
    g_asked.erase(it);
    if (p.result != N::kPhotoGranted) {
        ++g_counts.refusedHere;
        UE_LOGI("photo_sync: CLIENT ask %u refused by the host -- nothing printed%s", p.seq,
                a.paperTaken ? ", and the paper taken before the ask is gone (photo_grant_off)" : ", the paper kept");
        return;
    }
    if (PS::Count(false) > a.capture) {
        SendCapture(p.seq, a);
        return;
    }
    g_due.push_back(Due{p.seq, a, N::NowMs() + kCaptureMs});
}

void SendJoinSnapshotForSlot(int slot) {
    if (!IsHost() || slot <= 0) return;
    if (JoinOff()) {
        UE_LOGI("photo_sync: HOST photo_join_off -- no picture is sent to joining slot %d", slot);
        return;
    }
    // Only a printed index has a picture to send: a capture never printed has none, and the lane would ask its capture again.
    const int32_t n = PS::Count(true);
    std::vector<uint8_t> pic;
    int sent = 0;
    size_t bytes = 0;
    for (int32_t i = 0; i < n && i < kMaxIndex; ++i)
        if (PS::Read(true, i, pic) && !pic.empty()) {
            OC::QueueBoardTo(slot, kKind, static_cast<OC::Key>(i));
            ++sent;
            bytes += pic.size();
        }
    UE_LOGI("photo_sync: HOST queued %d printed pictures (%zu bytes) to joining slot %d", sent, bytes, slot);
}

void OnPeerGone(uint8_t slot) {
    for (auto it = g_entries.begin(); it != g_entries.end();)
        it = IsUpload(it->first) && UploadSlot(it->first) == slot ? g_entries.erase(it) : std::next(it);
    for (size_t i = 0; i < g_held.size();)
        if (g_held[i].slot == slot) g_held.erase(g_held.begin() + static_cast<std::ptrdiff_t>(i));
        else ++i;
}

void OnDisconnect() {
    g_entries.clear();
    g_asked.clear();
    g_due.clear();
    g_held.clear();
    g_quietUntil = 0;
    g_published.clear();
    g_applying = g_noPaper = nullptr;
    g_counts = dev::Counts{};
    g_refusals.Clear();
}

namespace dev {
Counts Read() { return g_counts; }

bool ForgeUpload(uint32_t seq, const std::vector<uint8_t>& jpeg) {
    if (!IsClient() || jpeg.empty()) return false;
    const OC::Key key = UploadKey(coop::players::Registry::Get().LocalPeerId(), seq);
    g_entries[key] = Entry{key, jpeg};
    OC::ArmWrite(kKind, key, true);
    return true;
}
}  // namespace dev

}  // namespace coop::photo_sync
