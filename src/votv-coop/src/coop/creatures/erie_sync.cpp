// coop/creatures/erie_sync.cpp -- see coop/creatures/erie_sync.h.
//
// 0.9.0n eriePlushLive_C: actionOptionIndex (the pick-up) spawns its `erieDrag` class with its `rep`, puts it into the
// player's hand (pickupObjectDirect) and ends itself. playerUsedOn with a food in the hand (and not already eating)
// ends the food, plays its eat montage and runs addRep. addDamage runs bonked. slice(clean) mints an erieChop_C.
// erieDrag_C's tick sphere-traces from its last place: a floor hit mints its `plushlive` class at the hit 35 cm up with
// `rep` and `splatanim` (getupbelly while `followvelocity`, else getupback) and ends the drag; a wall hit the same with
// `splatted`, then splat.

#include "coop/creatures/erie_sync.h"

#include "coop/player/hand_carry.h"
#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/element/death_seam.h"
#include "coop/props/prop_echo_suppress.h"
#include "coop/world/world_actor_sync.h"
#include "coop/element/intent_authority.h"
#include "coop/element/registry.h"
#include "coop/items/save_record_wire.h"
#include "coop/net/blob_chunks.h"
#include "coop/net/intent_bucket.h"
#include "coop/net/net_clock.h"
#include "coop/net/refusal_tally.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"

#include "ue_wrap/core/object_index.h"
#include "ue_wrap/actors/save_record.h"
#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_attach.h"
#include "ue_wrap/engine/engine_mainplayer.h"
#include "ue_wrap/engine/engine_physics.h"
#include "ue_wrap/engine/engine_pawn.h"
#include "ue_wrap/core/fname_utils.h"
#include "ue_wrap/facts/function_row.h"

#include <chrono>
#include <cmath>
#include <functional>
#include <cstring>
#include <string>
#include <vector>

namespace coop::erie_sync {
namespace {

namespace E  = ue_wrap::engine;
namespace EL = coop::element;
namespace N  = coop::net;
namespace R  = ue_wrap::reflection;
namespace SG = ue_wrap::script_gate;
namespace SR = ue_wrap::save_record;
namespace W  = coop::save_record_wire;

UE_FACT_FN(kRowAction, "erie_sync", L"eriePlushLive_C", L"actionOptionIndex", Declared);
UE_FACT_FN(kRowUsedOn, "erie_sync", L"eriePlushLive_C", L"playerUsedOn", Declared);
UE_FACT_FN(kRowDamage, "erie_sync", L"eriePlushLive_C", L"addDamage", Declared);
UE_FACT_FN(kRowSlice, "erie_sync", L"eriePlushLive_C", L"slice", Declared);
constexpr int kTagAction = 0x45524931, kTagUsedOn = 0x45524932, kTagDamage = 0x45524933, kTagSlice = 0x45524934;  // 'ERI1'..

enum Op : uint8_t { kFeed = 1, kBonk = 2, kSlice = 3, kTake = 4, kLand = 5 };
enum Ans : uint8_t { kRefused = 0, kFed = 1, kTaken = 2 };
constexpr float kLandReachCm = 8000.f;   // a landing the host takes lies within this of the carrier's body
// The drag forms an Erie names in its `eriedrag`, by index on the wire.
constexpr const wchar_t* kDragForms[] = {L"erieDrag_C", L"erieDrag_evil_C", L"erieDrag_good_C"};
UE_FACT_FN(kRowDragTick, "erie_sync", L"erieDrag_C", L"ReceiveTick", Declared);
constexpr int kTagDragTick = 0x45524935;   // 'ERI5'

constexpr float kReachCm = 800.f;
constexpr uint8_t kPickUp = 7;

N::Session* g_session = nullptr;
coop::blob_chunks::Assembler g_asmAsk, g_asmAnswer;
uint32_t g_seq = 0;
bool g_watched = false;
int g_bypass = 0;   // reserved for a run of the game's own body on this copy by this lane
int g_pickUps = 0;
ue_wrap::CachedObjRef g_food;
uint32_t g_asked = 0, g_done = 0, g_refused = 0;
// HOST: each sender's asks (a feed, a hit, a cut, a take, a landing) at a hand's pace; refusals summed per window.
constexpr N::IntentBudget kBudget{8.0f, 4.0f};
N::IntentBucket g_bucket[N::kMaxPeers];
N::RefusalTally g_refusals{"erie_sync"};
// CLIENT: the drag this player carries, its last place and how it flew.
ue_wrap::CachedObjRef g_drag;
void* g_dragRaw = nullptr;              // the same, by address and slot: at its end the ref reads null
int32_t g_dragIdx = -1;
ue_wrap::FVector g_dragAt{};
float g_dragYaw = 0.f;
bool g_dragFollow = false;
bool g_endWatched = false;
// HOST: what each carrier took: the Erie's `rep`, its class and where it was taken.
struct Carry {
    bool on = false;
    float rep = 0.f;
    std::wstring cls;
    ue_wrap::FVector at{};
    void* shown = nullptr;     // the drag shown in its puppet's hands, which every client mirrors
    int32_t shownIdx = -1;
};
uint64_t g_takeAskedMs = 0;   // CLIENT: when this player asked a pick-up: the host's shown drag born soon after is hidden
Carry g_carry[N::kMaxPeers];
uint32_t g_takes = 0, g_lands = 0, g_held = 0, g_landAsks = 0;

bool IsHost() { return g_session && g_session->running() && g_session->role() == N::Role::Host; }
bool IsClient() { return g_session && g_session->connected() && g_session->role() == N::Role::Client; }

uint32_t EidOf(void* actor) {
    const EL::ElementId e = actor ? EL::Registry::Get().EidForActor(actor) : EL::kInvalidId;
    return e == EL::kInvalidId ? 0u : static_cast<uint32_t>(e);
}

void* Me() { return coop::players::Registry::Get().Local(); }

bool SendAsk(uint8_t op, uint32_t eid, float value, const SR::SaveRecord* rec, const char* what) {
    std::vector<uint8_t> b;
    W::AppU8(b, op);
    W::AppU32(b, eid);
    W::AppF32(b, value);
    if (rec) W::SerSave(b, *rec);
    if (!coop::blob_chunks::SendBlob(g_session, N::ReliableKind::EriePlushAsk, ++g_seq, b)) return false;
    ++g_asked;
    UE_LOGI("erie_sync: CLIENT asked the host: %s (Erie eid %u)", what, eid);
    return true;
}

// ---- CLIENT: its player's acts on its copy ----

R::ParamOffset g_actionOff{L"action"}, g_playerOff{L"player"}, g_actorOff{L"actor"}, g_cleanOff{L"clean"};

void* ParamObj(const SG::Call& c, R::ParamOffset& o) {
    const int32_t off = o.Of(c.function);
    void* v = nullptr;
    if (off >= 0 && c.locals) std::memcpy(&v, c.locals + off, sizeof(v));
    return v;
}

SG::Verdict OnPre(const SG::Call& c) {
    if (!IsClient() || !c.object || g_bypass) return SG::Verdict::Run;
    const uint32_t eid = EidOf(c.object);
    if (!eid) return SG::Verdict::Run;   // a copy no host Erie names: its own
    void* const me = Me();
    switch (c.tag) {
    case kTagAction: {
        const int32_t off = g_actionOff.Of(c.function);
        // The pick-up: asked of the host, which ends its Erie and answers with the drag this player then carries.
        if (off >= 0 && c.locals && c.locals[off] == kPickUp && ParamObj(c, g_playerOff) == me) {
            if (CarryActive() && !g_dragRaw) {
                g_takeAskedMs = static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now().time_since_epoch()).count());
                SendAsk(kTake, eid, 0.f, nullptr, "a pick-up");
            }
            else if (++g_pickUps <= 3)
                UE_LOGI("erie_sync: CLIENT this player's pick-up of the Erie eid %u is not run", eid);
        }
        return SG::Verdict::Cancel;
    }
    case kTagUsedOn: {
        E::MainPlayerGrabState gs{};
        void* const food = ParamObj(c, g_playerOff) == me && E::ReadMainPlayerGrabState(me, gs) ? gs.holdingActor : nullptr;
        void* const getData = food ? R::FindDispatchFunctionCached(R::ClassOf(food), L"getData") : nullptr;
        SR::SaveRecord rec;
        if (getData && SR::CaptureRecordVia(food, getData, rec)) {
            g_food.Set(food);
            SendAsk(kFeed, eid, 0.f, &rec, "a feed");
        }
        return SG::Verdict::Cancel;
    }
    case kTagDamage:
        // This player's hit, or what it holds: the host bonks its Erie. Any other cause is the host's own.
        if (void* const by = ParamObj(c, g_actorOff); by && by == me) SendAsk(kBonk, eid, 0.f, nullptr, "a hit");
        return SG::Verdict::Cancel;
    case kTagSlice: {
        const int32_t off = g_cleanOff.Of(c.function);
        const bool clean = off >= 0 && c.locals && c.locals[off] != 0;
        SendAsk(kSlice, eid, clean ? 1.f : 0.f, nullptr, "a cut");
        return SG::Verdict::Cancel;
    }
    default:
        return SG::Verdict::Run;
    }
}

// ---- HOST ----

void* Puppet(int slot) {
    coop::RemotePlayer* rp = coop::players::Registry::Get().Puppet(static_cast<uint8_t>(slot));
    void* body = rp && rp->valid() ? rp->GetActor() : nullptr;
    return body && R::IsLive(body) ? body : nullptr;
}

void Answer(int slot, uint8_t ans, float value) {
    std::vector<uint8_t> b;
    W::AppU8(b, ans);
    W::AppF32(b, value);
    coop::blob_chunks::SendBlobToSlot(g_session, slot, N::ReliableKind::EriePlushAnswer, ++g_seq, b);
}

bool Run(void* obj, const wchar_t* fn, const std::function<void(ue_wrap::ParamFrame&)>& set = {}) {
    void* const f = obj ? R::FindDispatchFunctionCached(R::ClassOf(obj), fn) : nullptr;
    ue_wrap::ParamFrame pf(f);
    if (!f || !pf.valid()) return false;
    if (set) set(pf);
    return ue_wrap::Call(obj, pf);
}

float FloatOf(void* o, const wchar_t* name) {
    const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), name) : -1;
    return off >= 0 ? *reinterpret_cast<const float*>(static_cast<const uint8_t*>(o) + off) : 0.f;
}

bool SetFloat(void* o, const wchar_t* name, float v) {
    const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), name) : -1;
    if (off < 0) return false;
    *reinterpret_cast<float*>(static_cast<uint8_t*>(o) + off) = v;
    return true;
}

bool BoolOf(void* o, const wchar_t* name) {
    int32_t off = -1;
    uint8_t mask = 0;
    return o && R::FindBoolProperty(R::ClassOf(o), name, off, mask) && off >= 0 && (static_cast<const uint8_t*>(o)[off] & mask);
}

// The drag form an Erie names in its `eriedrag` (a class property), by index; 0 when it names none known.
uint8_t DragFormOf(void* erie) {
    const int32_t off = erie ? R::FindPropertyOffset(R::ClassOf(erie), L"eriedrag") : -1;
    void* const cls = off >= 0 ? *reinterpret_cast<void**>(static_cast<uint8_t*>(erie) + off) : nullptr;
    for (uint8_t i = 0; cls && i < 3; ++i)
        if (R::NameEquals(R::NameOf(cls), kDragForms[i])) return i;
    return 0;
}

void AnswerTaken(int slot, float rep, uint8_t form) {
    std::vector<uint8_t> b;
    W::AppU8(b, kTaken);
    W::AppF32(b, rep);
    W::AppU8(b, form);
    coop::blob_chunks::SendBlobToSlot(g_session, slot, N::ReliableKind::EriePlushAnswer, ++g_seq, b);
}

// HOST: the Erie a carrier's drag made, at `at` facing `yaw`: the class it was taken as, its kept `rep`, its get-up.
bool MakeErie(int slot, const ue_wrap::FVector& at, float yaw, bool follow) {
    Carry& c = g_carry[slot];
    void* const cls = R::FindClass(c.cls.c_str());
    void* const erie = cls ? E::BeginDeferredSpawn(cls, at, ue_wrap::FRotator{0.f, yaw, 0.f}) : nullptr;
    if (!erie) return false;
    SetFloat(erie, L"rep", c.rep);
    const int32_t an = R::FindPropertyOffset(R::ClassOf(erie), L"splatanim");
    if (an >= 0) {
        const R::FName n = ue_wrap::fname_utils::StringToFName(follow ? L"getupbelly" : L"getupback");
        std::memcpy(static_cast<uint8_t*>(erie) + an, &n, sizeof(n));
    }
    if (!E::FinishDeferredSpawn(erie, at, ue_wrap::FRotator{0.f, yaw, 0.f})) return false;
    coop::world_actor_sync::HostEnroll(erie);
    if (c.shown && R::IsLiveByIndex(c.shown, c.shownIdx)) E::DestroyActor(c.shown);
    c = Carry{};
    return true;
}

// HOST: the carrier's drag, shown: a drag of the taken form in front of its puppet, its tick, collision and physics off,
// held to the puppet; a world-actor class, so every client mirrors it, and the carrier hides its mirror.
void ShowCarried(int slot, uint8_t form, float rep) {
    static const bool off = coop::config::ResolveFlag(coop::config_registry::rows::entity_gaps_off);  // [dev] red
    if (off) return;
    void* const body = Puppet(slot);
    void* const cls = form < 3 ? R::FindClass(kDragForms[form]) : nullptr;
    ue_wrap::FVector at{};
    ue_wrap::FRotator rot{};
    if (!body || !cls || !E::TryGetActorLocation(body, at) || !E::TryGetActorRotation(body, rot)) return;
    const float yaw = rot.Yaw * 3.14159265f / 180.f;
    at = ue_wrap::FVector{at.X + 60.f * std::cos(yaw), at.Y + 60.f * std::sin(yaw), at.Z + 10.f};
    void* const drag = E::BeginDeferredSpawn(cls, at, ue_wrap::FRotator{0.f, rot.Yaw, 0.f});
    if (!drag) return;
    SetFloat(drag, L"rep", rep);
    if (!E::FinishDeferredSpawn(drag, at, ue_wrap::FRotator{0.f, rot.Yaw, 0.f})) return;
    E::SetActorTickEnabled(drag, false);
    E::SetActorEnableCollision(drag, false);
    const int32_t meshOff = R::FindPropertyOffset(R::ClassOf(drag), L"skeletalmesh");
    void* const mesh = meshOff >= 0 ? *reinterpret_cast<void**>(static_cast<uint8_t*>(drag) + meshOff) : nullptr;
    if (mesh && R::IsLive(mesh)) E::SetComponentSimulatePhysics(mesh, false);
    coop::world_actor_sync::HostEnroll(drag);
    const bool held = E::AttachActorToActorKeepWorld(drag, body, false);
    g_carry[slot].shown = drag;
    g_carry[slot].shownIdx = R::InternalIndexOf(drag);
    UE_LOGI("erie_sync: HOST slot %d's carried Erie shown in its hands for every client (held=%d)", slot, held ? 1 : 0);
}

}  // namespace

// CLIENT: a drag mirror was made here beside a player's body: the host's showing of a carried Erie. It touches nothing
// here (its sphere's hit is a drag's landing), and the carrier, whose own drag is in its hands, hides it.
void OnMirrorMaterialized(void* actor) {
    if (!actor || !IsClient() || !R::NameStartsWith(R::NameOf(R::ClassOf(actor)), L"erieDrag")) return;
    ue_wrap::FVector at{}, b{};
    void* const obj = actor;
    if (!E::TryGetActorLocation(obj, at)) return;
    auto near = [&](void* body) {
        return body && E::TryGetActorLocation(body, b) &&
               (b.X - at.X) * (b.X - at.X) + (b.Y - at.Y) * (b.Y - at.Y) + (b.Z - at.Z) * (b.Z - at.Z) < 300.f * 300.f;
    };
    bool byPlayer = near(Me());
    const bool mine = byPlayer;
    for (int s = 0; s < static_cast<int>(N::kMaxPeers) && !byPlayer; ++s) byPlayer = near(Puppet(s));
    if (!byPlayer) return;
    E::SetActorEnableCollision(obj, false);
    const uint64_t now = static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());
    const bool carrying = mine && (g_dragRaw || now - g_takeAskedMs < 5000);
    if (carrying) E::SetActorHiddenInGame(obj, true);
    UE_LOGI("erie_sync: CLIENT the host's showing of a carried Erie born here -- inert%s", carrying ? ", hidden (it is this player's)" : "");
}

namespace {

// CLIENT: this player's drag ticks; its place and flight are kept for its landing.
void OnDragTickPost(const SG::Call& c) {
    if (c.tag != kTagDragTick || !c.object || c.object != g_drag.Get()) return;
    E::TryGetActorLocation(c.object, g_dragAt);
    ue_wrap::FRotator r{};
    if (E::TryGetActorRotation(c.object, r)) g_dragYaw = r.Yaw;
    g_dragFollow = BoolOf(c.object, L"followvelocity");
}

// CLIENT: this player's drag ended: it landed and made an Erie here, which is the host's to make. That one is ended and
// the landing asked.
void OnDragEnd(const coop::element::death_seam::ActorEnd& end) {
    if (!g_dragRaw || end.actor != g_dragRaw || end.actorIndex != g_dragIdx || end.streamedOut || !IsClient()) return;
    g_drag.Set(nullptr);
    g_dragRaw = nullptr;
    g_dragIdx = -1;
    for (const wchar_t* cls : {L"eriePlushLive_C", L"eriePlushLive_evil_C", L"eriePlushLive_good_C"})
        for (void* o : ue_wrap::object_index::InstancesOf(cls)) {
            ue_wrap::FVector p{};
            if (!o || !R::IsLive(o) || coop::world_actor_sync::IsMirroredActor(o) || R::NameStartsWith(R::NameOf(o), L"Default__") ||
                !E::TryGetActorLocation(o, p))
                continue;
            const float dx = p.X - g_dragAt.X, dy = p.Y - g_dragAt.Y, dz = p.Z - g_dragAt.Z;
            if (dx * dx + dy * dy + dz * dz <= 500.f * 500.f) E::DestroyActor(o);
        }
    std::vector<uint8_t> b;
    W::AppU8(b, kLand);
    W::AppU32(b, 0);
    W::AppF32(b, 0.f);
    W::AppF32(b, g_dragAt.X);
    W::AppF32(b, g_dragAt.Y);
    W::AppF32(b, g_dragAt.Z);
    W::AppF32(b, g_dragYaw);
    W::AppU8(b, g_dragFollow ? 1 : 0);
    const bool sent = coop::blob_chunks::SendBlob(g_session, N::ReliableKind::EriePlushAsk, ++g_seq, b);
    ++g_landAsks;
    UE_LOGI("erie_sync: CLIENT this player's Erie landed at (%.0f, %.0f, %.0f) -- asked of the host (sent=%d)", g_dragAt.X,
            g_dragAt.Y, g_dragAt.Z, sent ? 1 : 0);
}

}  // namespace

void Install(N::Session* session) {
    g_session = session;
    if (!g_endWatched && CarryActive())
        g_endWatched = coop::element::death_seam::SubscribeClass(L"erieDrag_C", &OnDragEnd) &&
                       SG::WatchName(kRowDragTick, kTagDragTick, nullptr, &OnDragTickPost);
    if (!g_watched) {
        g_watched = SG::WatchName(kRowAction, kTagAction, &OnPre, nullptr) &&
                    SG::WatchName(kRowUsedOn, kTagUsedOn, &OnPre, nullptr) &&
                    SG::WatchName(kRowDamage, kTagDamage, &OnPre, nullptr) && SG::WatchName(kRowSlice, kTagSlice, &OnPre, nullptr);
        if (g_watched) UE_LOGI("erie_sync: the watches on the Erie's pick-up, feed, hit and cut are taken");
        else UE_LOGE("erie_sync: the gate took no watch on the Erie's pick-up, feed, hit or cut");
    }
}

void Tick() {
    g_refusals.Flush(N::RefusalTally::Clock::now());
    if (!g_session || !g_session->running()) return;
    static auto s_sweep = std::chrono::steady_clock::now();
    const auto now = std::chrono::steady_clock::now();
    if (now - s_sweep >= std::chrono::seconds(1)) {
        s_sweep = now;
        g_asmAsk.Sweep(now, std::chrono::seconds(20));
        g_asmAnswer.Sweep(now, std::chrono::seconds(20));
    }
}

void OnAskChunk(const N::BlobChunkPayload& p, int senderSlot) {
    if (!IsHost() || senderSlot <= 0 || senderSlot >= static_cast<int>(N::kMaxPeers)) return;
    std::vector<uint8_t> b;
    if (!g_asmAsk.OnChunk(p, static_cast<uint8_t>(senderSlot), b)) return;
    size_t o = 0;
    uint8_t op = 0;
    uint32_t eid = 0;
    float value = 0.f;
    SR::SaveRecord rec;
    float lx = 0.f, ly = 0.f, lz = 0.f, lyaw = 0.f;
    uint8_t lfollow = 0;
    const bool ok = W::RdU8(b, o, op) && W::RdU32(b, o, eid) && W::RdF32(b, o, value) && op >= kFeed && op <= kLand &&
                    (op != kFeed || W::DeSave(b, o, rec)) &&
                    (op != kLand || (W::RdF32(b, o, lx) && W::RdF32(b, o, ly) && W::RdF32(b, o, lz) && W::RdF32(b, o, lyaw) &&
                                     W::RdU8(b, o, lfollow) && std::isfinite(lx) && std::isfinite(ly) && std::isfinite(lz) &&
                                     std::isfinite(lyaw))) &&
                    o == b.size();
    const auto tnow = N::RefusalTally::Clock::now();
    if (ok && !g_bucket[senderSlot].Take(kBudget, N::NowMs())) {
        ++g_refused;
        g_refusals.Note(static_cast<uint8_t>(senderSlot), "past the slot's budget", tnow);
        if (op == kFeed || op == kTake) Answer(senderSlot, kRefused, 0.f);
        return;
    }
    if (ok && op == kLand) {
        void* const body = Puppet(senderSlot);
        ue_wrap::FVector pb{};
        const bool near = body && E::TryGetActorLocation(body, pb) &&
                          (pb.X - lx) * (pb.X - lx) + (pb.Y - ly) * (pb.Y - ly) + (pb.Z - lz) * (pb.Z - lz) <=
                              kLandReachCm * kLandReachCm;
        const bool carried = g_carry[senderSlot].on;
        const bool made = carried && near && MakeErie(senderSlot, ue_wrap::FVector{lx, ly, lz + 35.f}, lyaw, lfollow != 0);
        ++(made ? g_lands : g_refused);
        UE_LOGI("erie_sync: HOST slot %d's Erie landed at (%.0f, %.0f, %.0f) -- %s", senderSlot, lx, ly, lz,
                made ? "made here" : !carried ? "refused: it carries none" : !near ? "refused: far from its body" : "not made");
        return;
    }
    void* const erie = ok ? EL::LiveActorOfType(static_cast<EL::ElementId>(eid), EL::ElementType::WorldActor) : nullptr;
    void* const puppet = Puppet(senderSlot);
    const auto reach = EL::IntentTarget::ForClientIntent(*g_session, static_cast<uint8_t>(senderSlot), kReachCm);
    if (!erie || !puppet || !reach.Authorize(erie)) {
        ++g_refused;
        g_refusals.Note(static_cast<uint8_t>(senderSlot), !ok ? "malformed" : !erie ? "no such Erie" : "out of reach", tnow);
        if (ok && op == kFeed) Answer(senderSlot, kRefused, 0.f);
        return;
    }
    bool done = false;
    if (op == kTake) {
        if (!CarryActive() || g_carry[senderSlot].on) {
            ++g_refused;
            g_refusals.Note(static_cast<uint8_t>(senderSlot), "a take while carrying, or carrying off", tnow);
            Answer(senderSlot, kRefused, 0.f);
            return;
        }
        Carry& c = g_carry[senderSlot];
        c.on = true;
        c.rep = FloatOf(erie, L"rep");
        c.cls = R::ToString(R::NameOf(R::ClassOf(erie)));
        E::TryGetActorLocation(erie, c.at);
        const uint8_t form = DragFormOf(erie);
        done = E::DestroyActor(erie);
        AnswerTaken(senderSlot, c.rep, form);
        ShowCarried(senderSlot, form, c.rep);
        ++g_takes;
        UE_LOGI("erie_sync: HOST slot %d took the Erie eid %u (rep %.2f, form %u) -- its Erie ended here", senderSlot, eid,
                c.rep, static_cast<unsigned>(form));
        return;
    }
    if (op == kBonk) {
        done = Run(erie, L"bonked");
    } else if (op == kSlice) {
        done = Run(erie, L"slice", [&](ue_wrap::ParamFrame& f) { f.Set<bool>(L"clean", value != 0.f); });
    } else {
        coop::hand_carry::HandScope hand(static_cast<uint8_t>(senderSlot), rec);
        E::MainPlayerGrabState gs{};
        if (hand.ok() && E::ReadMainPlayerGrabState(puppet, gs) && gs.holdingActor)
            Run(erie, L"playerUsedOn", [&](ue_wrap::ParamFrame& f) {
                f.Set<void*>(L"player", puppet);
                f.Set<void*>(L"holdObject", gs.holdingActor);
            });
        done = hand.ok() && hand.Consumed();
        hand.Close();
        Answer(senderSlot, done ? kFed : kRefused, 0.f);
    }
    ++(done ? g_done : g_refused);
    UE_LOGI("erie_sync: HOST slot %d's %s on Erie eid %u (done=%d)", senderSlot,
            op == kFeed ? "feed" : op == kBonk ? "hit" : "cut", eid, done ? 1 : 0);
}

void OnAnswerChunk(const N::BlobChunkPayload& p) {
    if (!IsClient()) return;
    std::vector<uint8_t> b;
    if (!g_asmAnswer.OnChunk(p, 0, b)) return;
    size_t o = 0;
    uint8_t ans = 0;
    float value = 0.f;
    uint8_t form = 0;
    if (!W::RdU8(b, o, ans) || !W::RdF32(b, o, value) || (ans == kTaken && !W::RdU8(b, o, form)) || o != b.size()) return;
    if (ans == kTaken) {
        void* const me = Me();
        void* const cls = form < 3 ? R::FindClass(kDragForms[form]) : nullptr;
        ue_wrap::FVector at{};
        ue_wrap::FRotator rot{};
        void* drag = nullptr;
        if (me && cls && E::TryGetActorLocation(me, at) && E::TryGetActorRotation(me, rot)) {
            const coop::prop_echo_suppress::ScopedMirrorSpawn scope;   // made here on purpose: not refused as a birth
            drag = E::BeginDeferredSpawn(cls, at, rot);
            if (drag) {
                SetFloat(drag, L"rep", value);
                if (!E::FinishDeferredSpawn(drag, at, rot)) drag = nullptr;
            }
        }
        const bool held = drag && Run(me, L"pickupObjectDirect", [&](ue_wrap::ParamFrame& f) {
            f.Set<void*>(L"actor", drag);
            f.Set<void*>(L"component", nullptr);
        });
        if (held) {
            g_drag.Set(drag);
            g_dragRaw = drag;
            g_dragIdx = R::InternalIndexOf(drag);
            E::TryGetActorLocation(drag, g_dragAt);
            ++g_held;
        }
        UE_LOGI("erie_sync: CLIENT the host gave this player its Erie (rep %.2f) -- carried here (ok=%d)", value, held ? 1 : 0);
        return;
    }
    if (ans == kFed) {
        if (void* const food = g_food.Get()) E::DestroyActor(food);
        UE_LOGI("erie_sync: CLIENT the host's Erie ate this player's food");
    } else {
        UE_LOGI("erie_sync: CLIENT the host refused this player's act on the Erie");
    }
    g_food.Set(nullptr);
}

void OnPeerLeftSlot(int slot) {
    if (slot <= 0 || slot >= static_cast<int>(N::kMaxPeers)) return;
    g_asmAsk.ClearSlot(static_cast<uint8_t>(slot));
    if (IsHost() && g_carry[slot].on) {
        const ue_wrap::FVector at = g_carry[slot].at;
        UE_LOGI("erie_sync: HOST slot %d left carrying the Erie -- given back where it was taken (ok=%d)", slot,
                MakeErie(slot, at, 0.f, false) ? 1 : 0);
    }
}

bool CarryActive() {
    static const bool off = coop::config::ResolveFlag(coop::config_registry::rows::erie_carry_off);
    return !off;
}

uint32_t DevTakes() { return g_takes; }
uint32_t DevLands() { return g_lands; }
uint32_t DevHeld() { return g_held; }
uint32_t DevLandAsks() { return g_landAsks; }

void OnDisconnect() {
    if (g_asked || g_done || g_refused)
        UE_LOGI("erie_sync: session end -- asked %u, done %u, refused %u", g_asked, g_done, g_refused);
    g_asked = g_done = g_refused = 0;
    for (N::IntentBucket& b : g_bucket) b.Reset();
    g_refusals.Clear();
    g_asmAsk.Clear();
    g_asmAnswer.Clear();
    g_food.Set(nullptr);
    g_drag.Set(nullptr);
    g_dragRaw = nullptr;
    g_dragIdx = -1;
    for (Carry& c : g_carry) c = Carry{};
    g_pickUps = 0;
    g_session = nullptr;
}

}  // namespace coop::erie_sync
