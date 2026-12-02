// coop/creatures/erie_sync.cpp -- see coop/creatures/erie_sync.h.
//
// 0.9.0n eriePlushLive_C: actionOptionIndex (the pick-up) spawns its `erieDrag` class with its `rep`, puts it into the
// player's hand (pickupObjectDirect) and ends itself. playerUsedOn with a food in the hand (and not already eating)
// ends the food, plays its eat montage and runs addRep. addDamage runs bonked. slice(clean) mints an erieChop_C.

#include "coop/creatures/erie_sync.h"

#include "coop/creatures/kerfur_disc_carry.h"
#include "coop/element/registry.h"
#include "coop/items/save_record_wire.h"
#include "coop/net/blob_chunks.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"

#include "ue_wrap/actors/save_record.h"
#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_mainplayer.h"
#include "ue_wrap/engine/engine_pawn.h"
#include "ue_wrap/facts/function_row.h"

#include <chrono>
#include <functional>
#include <cstring>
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

enum Op : uint8_t { kFeed = 1, kBonk = 2, kSlice = 3 };
enum Ans : uint8_t { kRefused = 0, kFed = 1 };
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
        // The pick-up drags the Erie away as an erieDrag_C, a world actor a client's hand cannot carry for the others:
        // a client's is cancelled, and the Erie stays where it is.
        if (off >= 0 && c.locals && c.locals[off] == kPickUp && ParamObj(c, g_playerOff) == me && ++g_pickUps <= 3)
            UE_LOGI("erie_sync: CLIENT this player's pick-up of the Erie eid %u is not run -- the host's drag is not carried", eid);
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

bool Near(void* a, void* b) {
    ue_wrap::FVector p{}, q{};
    if (!a || !b || !E::TryGetActorLocation(a, p) || !E::TryGetActorLocation(b, q)) return false;
    const float dx = p.X - q.X, dy = p.Y - q.Y, dz = p.Z - q.Z;
    return dx * dx + dy * dy + dz * dz <= kReachCm * kReachCm;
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

}  // namespace

void Install(N::Session* session) { g_session = session; }

void Tick() {
    if (!g_session || !g_session->running()) return;
    if (!g_watched) {
        g_watched = SG::WatchName(kRowAction, kTagAction, &OnPre, nullptr) &&
                    SG::WatchName(kRowUsedOn, kTagUsedOn, &OnPre, nullptr) &&
                    SG::WatchName(kRowDamage, kTagDamage, &OnPre, nullptr) && SG::WatchName(kRowSlice, kTagSlice, &OnPre, nullptr);
        if (g_watched) UE_LOGI("erie_sync: the watches on the Erie's pick-up, feed, hit and cut are taken");
    }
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
    const bool ok = W::RdU8(b, o, op) && W::RdU32(b, o, eid) && W::RdF32(b, o, value) && op >= kFeed && op <= kSlice &&
                    (op != kFeed || W::DeSave(b, o, rec)) && o == b.size();
    void* const erie = ok ? EL::LiveActorOfType(static_cast<EL::ElementId>(eid), EL::ElementType::WorldActor) : nullptr;
    void* const puppet = Puppet(senderSlot);
    if (!erie || !Near(erie, puppet)) {
        ++g_refused;
        UE_LOGW("erie_sync: HOST slot %d's ask refused (%s)", senderSlot, !ok ? "malformed" : !erie ? "no such Erie" : "out of reach");
        if (ok && op == kFeed) Answer(senderSlot, kRefused, 0.f);
        return;
    }
    bool done = false;
    if (op == kBonk) {
        done = Run(erie, L"bonked");
    } else if (op == kSlice) {
        done = Run(erie, L"slice", [&](ue_wrap::ParamFrame& f) { f.Set<bool>(L"clean", value != 0.f); });
    } else {
        coop::kerfur_disc_carry::HandScope hand(static_cast<uint8_t>(senderSlot), rec);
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
    if (!W::RdU8(b, o, ans) || !W::RdF32(b, o, value) || o != b.size()) return;
    if (ans == kFed) {
        if (void* const food = g_food.Get()) E::DestroyActor(food);
        UE_LOGI("erie_sync: CLIENT the host's Erie ate this player's food");
    } else {
        UE_LOGI("erie_sync: CLIENT the host refused this player's act on the Erie");
    }
    g_food.Set(nullptr);
}

void OnPeerLeftSlot(int slot) {
    if (slot > 0 && slot < static_cast<int>(N::kMaxPeers)) g_asmAsk.ClearSlot(static_cast<uint8_t>(slot));
}

void OnDisconnect() {
    if (g_asked || g_done || g_refused)
        UE_LOGI("erie_sync: session end -- asked %u, done %u, refused %u", g_asked, g_done, g_refused);
    g_asked = g_done = g_refused = 0;
    g_asmAsk.Clear();
    g_asmAnswer.Clear();
    g_food.Set(nullptr);
    g_pickUps = 0;
    g_session = nullptr;
}

}  // namespace coop::erie_sync
