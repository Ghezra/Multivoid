// coop/creatures/kerfur_hold_sync.cpp -- see coop/creatures/kerfur_hold_sync.h.
//
// 0.9.0n kerfurOmega_C: holdObject_kerf(player, actor) is take_object's body. With nothing held and an actor (the
// player's holding_actor) it takes the actor's getData, spawns its class attached to grabPivot, loads the record, sets
// holdObject and holdObjectData, destroys the player's actor and runs grabAnimation(true); with something held it spawns
// that at the player, loads it, puts it into the player's inventory (putObjectInventory2) or equips it (addEquip), ends
// the held one, clears holdObject and holdObjectData (whose class, the struct's first field, loadHoldItem reads on a
// load) and runs grabAnimation(false). startKill sets `kill`, shows kerfurExe, turns the face angry and sets the event.

#include "coop/creatures/kerfur_hold_sync.h"

#include "coop/player/hand_carry.h"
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
#include "coop/props/prop_element_tracker.h"
#include "coop/requester_feedback/refusal_line.h"
#include "l10n/l10n.h"

#include "ue_wrap/actors/save_record.h"
#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/class_resolve.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/facts/function_row.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_attach.h"
#include "ue_wrap/engine/engine_mainplayer.h"
#include "ue_wrap/engine/engine_pawn.h"

#include <windows.h>

#include <chrono>
#include <cstring>
#include <unordered_map>
#include <vector>

namespace coop::kerfur_hold_sync {
namespace {

namespace CR = ue_wrap::class_resolve;
namespace E  = ue_wrap::engine;
namespace EL = coop::element;
namespace N  = coop::net;
namespace R  = ue_wrap::reflection;
namespace SR = ue_wrap::save_record;
namespace W  = coop::save_record_wire;

constexpr uint8_t kOpGive = 1, kOpTake = 2;
constexpr uint8_t kAnsRefused = 0, kAnsTaken = 1, kAnsReturned = 2;
constexpr float kReachCm = 800.f;
namespace sg = ue_wrap::script_gate;

// The Omega's own writers of what this lane names: holdObject_kerf (a take or a give), dropObject and Dest clear its
// holdObject, startKill sets `kill`, sitOnCar and getOffCar its animation's isOnATV. After each, that Omega's state.
UE_FACT_FN(kRowHold, "kerfur_hold_sync", L"kerfurOmega_C", L"holdObject_kerf", Declared);
UE_FACT_FN(kRowDrop, "kerfur_hold_sync", L"kerfurOmega_C", L"dropObject", Declared);
UE_FACT_FN(kRowDest, "kerfur_hold_sync", L"kerfurOmega_C", L"Dest", Declared);
UE_FACT_FN(kRowKill, "kerfur_hold_sync", L"kerfurOmega_C", L"startKill", Declared);
UE_FACT_FN(kRowSit, "kerfur_hold_sync", L"kerfurOmega_C", L"sitOnCar", Declared);
UE_FACT_FN(kRowGetOff, "kerfur_hold_sync", L"kerfurOmega_C", L"getOffCar", Declared);
constexpr int kTag = 0x4B484C44;   // 'KHLD'
bool g_watched = false;

N::Session* g_session = nullptr;
coop::blob_chunks::Assembler g_asmAsk, g_asmAnswer;
uint32_t g_seq = 0;
uint32_t g_asked = 0, g_done = 0, g_refused = 0, g_applied = 0;
// HOST: each sender's take and give asks at a hand's pace; refusals summed per window.
constexpr N::IntentBudget kBudget{4.0f, 2.0f};
N::IntentBucket g_bucket[N::kMaxPeers];
N::RefusalTally g_refusals{"kerfur_hold"};

bool IsHost() { return g_session && g_session->running() && g_session->role() == N::Role::Host; }
bool IsClient() { return g_session && g_session->connected() && g_session->role() == N::Role::Client; }

template <class T>
bool ReadField(void* obj, const wchar_t* name, T& out) {
    const int32_t off = obj ? R::FindPropertyOffset(R::ClassOf(obj), name) : -1;
    if (off < 0) return false;
    std::memcpy(&out, static_cast<const uint8_t*>(obj) + off, sizeof(out));
    return true;
}
template <class T>
bool WriteField(void* obj, const wchar_t* name, const T& v) {
    const int32_t off = obj ? R::FindPropertyOffset(R::ClassOf(obj), name) : -1;
    if (off < 0) return false;
    std::memcpy(static_cast<uint8_t*>(obj) + off, &v, sizeof(v));
    return true;
}
bool ReadFlag(void* obj, const wchar_t* name) {
    int32_t off = -1;
    uint8_t mask = 0;
    return obj && R::FindBoolProperty(R::ClassOf(obj), name, off, mask) && off >= 0 &&
           (static_cast<const uint8_t*>(obj)[off] & mask) != 0;
}
void* LiveField(void* obj, const wchar_t* name) {
    void* v = nullptr;
    return ReadField(obj, name, v) && v && R::IsLive(v) ? v : nullptr;
}
bool CallNoArgs(void* obj, const wchar_t* fn) {
    void* const f = obj ? R::FindDispatchFunctionCached(R::ClassOf(obj), fn) : nullptr;
    ue_wrap::ParamFrame pf(f);
    return f && pf.valid() && ue_wrap::Call(obj, pf);
}
uint32_t EidOf(void* actor) {
    const EL::ElementId e = actor ? EL::Registry::Get().EidForActor(actor) : EL::kInvalidId;
    return e == EL::kInvalidId ? 0u : static_cast<uint32_t>(e);
}

// Every live Omega and its skins, from the object index.
std::vector<void*>& Omegas(std::vector<void*>& out) {
    out.clear();
    void* const base = ue_wrap::object_index::IsSeeded() ? ue_wrap::object_index::ClassByName(L"kerfurOmega_C") : nullptr;
    if (base)
        ue_wrap::object_index::ForEachInstanceOfKind(
            base, [](void* ctx, void* o, int32_t) { static_cast<std::vector<void*>*>(ctx)->push_back(o); }, &out);
    return out;
}

bool Capture(void* actor, SR::SaveRecord& rec) {
    void* const fn = actor ? R::FindDispatchFunctionCached(R::ClassOf(actor), L"getData") : nullptr;
    return fn && SR::CaptureRecordVia(actor, fn, rec);
}

// ---- HOST: the state ----

struct Told {
    uint32_t held = 0;
    uint8_t kill = 0, onAtv = 0;
};

// The Omega's animation's isOnATV, which sitOnCar and getOffCar set (the ATV calls them on the host's alone).
bool ReadOnAtv(void* omega) {
    void* const anim = LiveField(omega, L"anim");
    return anim && ReadFlag(anim, L"isOnATV");
}
void WriteOnAtv(void* omega, bool on) {
    void* const anim = LiveField(omega, L"anim");
    int32_t off = -1;
    uint8_t mask = 0;
    if (!anim || !R::FindBoolProperty(R::ClassOf(anim), L"isOnATV", off, mask) || off < 0) return;
    uint8_t& b = static_cast<uint8_t*>(anim)[off];
    b = on ? static_cast<uint8_t>(b | mask) : static_cast<uint8_t>(b & ~mask);
}
std::unordered_map<uint32_t, Told> g_told;

N::KerfurHoldStatePayload StateOf(void* omega, uint32_t eid) {
    N::KerfurHoldStatePayload p{};
    p.eid = eid;
    p.held = EidOf(LiveField(omega, L"holdObject"));
    p.kill = ReadFlag(omega, L"kill") ? 1 : 0;
    p.onAtv = ReadOnAtv(omega) ? 1 : 0;
    return p;
}

// HOST: the Omegas whose item was born inside their take and has no eid yet. The mint tells this lane (OnExpressed, which
// may only note it), and their state goes at the next tick.
struct Unnamed {
    ue_wrap::CachedObjRef omega, item;
};
std::vector<Unnamed> g_unnamed;
constexpr size_t kMaxUnnamed = 64;
bool g_named = false;

void OnExpressed(void* actor, EL::ElementId) {
    for (const Unnamed& u : g_unnamed)
        if (u.item.Raw() == actor) g_named = true;
}

// HOST: one Omega's state, sent when it changed.
void TellState(void* o) {
    const uint32_t eid = EidOf(o);
    if (!eid) return;
    const N::KerfurHoldStatePayload p = StateOf(o, eid);
    Told& t = g_told[eid];
    if (t.held == p.held && t.kill == p.kill && t.onAtv == p.onAtv) return;
    if (g_session->connected() && g_session->SendReliable(N::ReliableKind::KerfurHoldState, &p, sizeof(p))) {
        UE_LOGI("kerfur_hold: HOST Omega eid %u holds %u, murder mode %u, on an ATV %u -- named to every client", eid,
                p.held, p.kill, p.onAtv);
        t.held = p.held;
        t.kill = p.kill;
        t.onAtv = p.onAtv;
    }
}

// HOST: one of an Omega's writers ran.
void OnWriterPost(const sg::Call& c) {
    if (c.tag != kTag || !IsHost() || !c.object) return;
    void* const item = LiveField(c.object, L"holdObject");
    if (item && !EidOf(item)) {
        std::erase_if(g_unnamed, [&](const Unnamed& u) { return u.omega.Is(c.object) || !u.item.Alive(); });
        if (g_unnamed.size() < kMaxUnnamed) {
            Unnamed& u = g_unnamed.emplace_back();
            u.omega.Set(c.object);
            u.item.Set(item);
        }
    }
    TellState(c.object);
}

void TellNamed() {
    g_named = false;
    std::erase_if(g_unnamed, [](const Unnamed& u) {
        void* const omega = u.omega.Get();
        void* const item = u.item.Get();
        if (!omega || !item) return true;
        if (!EidOf(item)) return false;
        TellState(omega);
        return true;
    });
}

// ---- CLIENT: the state ----

struct Wanted {
    uint32_t held = 0;
    uint8_t kill = 0, onAtv = 0;
    bool done = false;
};
std::unordered_map<uint32_t, Wanted> g_wanted;

void ClientApply() {
    for (auto& e : g_wanted) {
        Wanted& w = e.second;
        if (w.done) continue;
        void* const omega = EL::LiveActorOfType(static_cast<EL::ElementId>(e.first), EL::ElementType::Npc);
        if (!omega) continue;
        bool done = true;
        if (w.held) {
            void* const prop = EL::LiveActorOfType(static_cast<EL::ElementId>(w.held), EL::ElementType::Prop);
            void* const pivot = LiveField(omega, L"grabPivot");
            void* parent = nullptr;
            if (!prop || !pivot) done = false;   // its prop's birth or the copy's component not here yet
            else if (!(E::GetAttachParentActor(prop, parent) && parent == omega)) {
                E::SetActorSimulatePhysics(prop, false);
                E::SetActorRootCollisionEnabled(prop, 0);
                if (E::AttachActorToComponentSocket(prop, pivot, nullptr)) {
                    WriteField(omega, L"holdObject", prop);
                    UE_LOGI("kerfur_hold: CLIENT Omega eid %u holds its prop eid %u here", e.first, w.held);
                } else {
                    done = false;
                }
            }
        }
        if ((w.onAtv != 0) != ReadOnAtv(omega)) WriteOnAtv(omega, w.onAtv != 0);   // its seat pose, as the host's
        if (w.kill && !ReadFlag(omega, L"kill")) {
            CallNoArgs(omega, L"startKill");
            UE_LOGI("kerfur_hold: CLIENT Omega eid %u is in murder mode here, as the host's", e.first);
        }
        w.done = done;
        if (done) ++g_applied;
    }
}

// ---- the asks ----

struct Pending {
    ue_wrap::CachedObjRef item;   // a give: the hand's item, destroyed when the host took it
};
Pending g_pending;

std::vector<uint8_t> AskBlob(uint8_t op, uint32_t eid, const SR::SaveRecord* rec) {
    std::vector<uint8_t> b;
    W::AppU8(b, op);
    W::AppU32(b, eid);
    if (rec) W::SerSave(b, *rec);
    return b;
}

void Answer(int slot, uint8_t result, const SR::SaveRecord* rec) {
    if (result == kAnsRefused) coop::refusal_line::Tell(*g_session, static_cast<uint8_t>(slot), l10n::T("That can't be done right now."));
    std::vector<uint8_t> b;
    W::AppU8(b, result);
    if (rec) W::SerSave(b, *rec);
    coop::blob_chunks::SendBlobToSlot(g_session, slot, N::ReliableKind::KerfurHoldAnswer, ++g_seq, b);
}

void* Puppet(int slot) {
    coop::RemotePlayer* rp = coop::players::Registry::Get().Puppet(static_cast<uint8_t>(slot));
    void* body = rp && rp->valid() ? rp->GetActor() : nullptr;
    return body && R::IsLive(body) ? body : nullptr;
}

void HostGive(int slot, void* omega, const SR::SaveRecord& rec) {
    coop::hand_carry::HandScope hand(static_cast<uint8_t>(slot), rec);
    E::MainPlayerGrabState gs{};
    void* const puppet = Puppet(slot);
    if (!hand.ok() || !E::ReadMainPlayerGrabState(puppet, gs) || !gs.holdingActor) {
        ++g_refused;
        Answer(slot, kAnsRefused, nullptr);
        return;
    }
    void* const fn = R::FindDispatchFunctionCached(R::ClassOf(omega), L"holdObject_kerf");
    ue_wrap::ParamFrame f(fn);
    const bool ran = fn && f.valid() && f.Set<void*>(L"player", puppet) && f.Set<void*>(L"actor", gs.holdingActor) &&
                     ue_wrap::Call(omega, f);
    const bool taken = ran && hand.Consumed() && LiveField(omega, L"holdObject");
    hand.Close();
    ++(taken ? g_done : g_refused);
    UE_LOGI("kerfur_hold: HOST slot %d gave its %ls to the Omega (ran=%d taken=%d)", slot, rec.className.c_str(), ran ? 1 : 0,
            taken ? 1 : 0);
    Answer(slot, taken ? kAnsTaken : kAnsRefused, nullptr);
}

void HostTake(int slot, void* omega) {
    void* const held = LiveField(omega, L"holdObject");
    SR::SaveRecord rec;
    if (!held || !Capture(held, rec)) {
        ++g_refused;
        Answer(slot, kAnsRefused, nullptr);
        return;
    }
    E::DestroyActor(held);
    WriteField<void*>(omega, L"holdObject", nullptr);
    // The record's class, its first field: a load spawns nothing for a hand that is empty again.
    const int32_t off = R::FindPropertyOffset(R::ClassOf(omega), L"holdObjectData");
    if (off >= 0) std::memset(static_cast<uint8_t*>(omega) + off, 0, sizeof(void*));
    void* const grab = R::FindDispatchFunctionCached(R::ClassOf(omega), L"grabAnimation");
    ue_wrap::ParamFrame g(grab);
    if (grab && g.valid()) ue_wrap::Call(omega, g);   // its bool left false: the arms let go
    ++g_done;
    UE_LOGI("kerfur_hold: HOST slot %d took back the Omega's %ls", slot, rec.className.c_str());
    Answer(slot, kAnsReturned, &rec);
}

// CLIENT: the host's take back, made here and put into this player's inventory as the game's own take back does.
void ClientReturned(const SR::SaveRecord& rec) {
    void* const me = coop::players::Registry::Get().Local();
    ue_wrap::FVector at{};
    const CR::Resolved r = CR::ResolveClass(rec.className.c_str(), CR::AnyFamily(), CR::Load::Immediate);
    if (!me || r.state != CR::ClassState::Found || !E::TryGetActorLocation(me, at)) return;
    void* const item = E::BeginDeferredSpawn(r.cls, at, ue_wrap::FRotator{});
    if (!item || !E::FinishDeferredSpawn(item, at, ue_wrap::FRotator{})) return;
    SR::ApplyRecord(item, rec, SR::ClassLoad::Immediate);
    void* const fn = R::FindDispatchFunctionCached(R::ClassOf(me), L"putObjectInventory2");
    ue_wrap::ParamFrame f(fn);
    const bool put = fn && f.valid() && f.Set<void*>(L"inputPin", item) && ue_wrap::Call(me, f) && f.Get<bool>(L"return");
    UE_LOGI("kerfur_hold: CLIENT the Omega's %ls came back to this player (%s)", rec.className.c_str(),
            put ? "in its inventory" : "at its feet");
}

}  // namespace

void Install(N::Session* session) {
    g_session = session;
    if (g_watched) return;
    g_watched = sg::WatchName(kRowHold, kTag, nullptr, &OnWriterPost) && sg::WatchName(kRowDrop, kTag, nullptr, &OnWriterPost) &&
                sg::WatchName(kRowDest, kTag, nullptr, &OnWriterPost) && sg::WatchName(kRowKill, kTag, nullptr, &OnWriterPost) &&
                sg::WatchName(kRowSit, kTag, nullptr, &OnWriterPost) && sg::WatchName(kRowGetOff, kTag, nullptr, &OnWriterPost);
    if (!coop::prop_element_tracker::SubscribeHostPropExpressed(&OnExpressed))
        UE_LOGE("kerfur_hold: the prop births' table is full -- what an Omega takes is not shown on the clients");
    if (!g_watched) UE_LOGE("kerfur_hold: the gate took no watch on an Omega's hold, drop, kill or ATV seat");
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
    if (IsClient()) ClientApply();
    if (g_named) TellNamed();
}

bool OnClientTakeObject(void* omega) {
    if (!IsClient() || !omega) return false;
    const uint32_t eid = EidOf(omega);
    if (!eid) return false;
    void* const me = coop::players::Registry::Get().Local();
    E::MainPlayerGrabState gs{};
    const bool holds = LiveField(omega, L"holdObject") != nullptr;
    void* const item = E::ReadMainPlayerGrabState(me, gs) ? gs.holdingActor : nullptr;
    SR::SaveRecord rec;
    std::vector<uint8_t> blob;
    if (holds) {
        blob = AskBlob(kOpTake, eid, nullptr);
    } else if (item && Capture(item, rec)) {
        blob = AskBlob(kOpGive, eid, &rec);
        g_pending.item.Set(item);
    } else {
        return true;   // nothing to give and nothing held: the game's own take does nothing either
    }
    if (coop::blob_chunks::SendBlob(g_session, N::ReliableKind::KerfurHoldAsk, ++g_seq, blob)) {
        ++g_asked;
        UE_LOGI("kerfur_hold: CLIENT asked the host to %s the Omega eid %u", holds ? "take back from" : "give to", eid);
    }
    return true;
}

void OnState(const N::KerfurHoldStatePayload& p) {
    if (!IsClient() || !p.eid || p.kill > 1 || p.onAtv > 1) return;
    Wanted& w = g_wanted[p.eid];
    w.held = p.held;
    w.kill = p.kill;
    w.onAtv = p.onAtv;
    w.done = false;
}

void OnAskChunk(const N::BlobChunkPayload& p, int senderSlot) {
    if (!IsHost() || senderSlot <= 0 || senderSlot >= static_cast<int>(N::kMaxPeers)) return;
    std::vector<uint8_t> b;
    if (!g_asmAsk.OnChunk(p, static_cast<uint8_t>(senderSlot), b)) return;
    size_t o = 0;
    uint8_t op = 0;
    uint32_t eid = 0;
    SR::SaveRecord rec;
    const bool ok = W::RdU8(b, o, op) && W::RdU32(b, o, eid) && (op == kOpTake || (op == kOpGive && W::DeSave(b, o, rec))) &&
                    o == b.size();
    const auto tnow = N::RefusalTally::Clock::now();
    if (ok && !g_bucket[senderSlot].Take(kBudget, N::NowMs())) {
        ++g_refused;
        g_refusals.Note(static_cast<uint8_t>(senderSlot), "past the slot's budget", tnow);
        Answer(senderSlot, kAnsRefused, nullptr);
        return;
    }
    void* const omega = ok ? EL::LiveActorOfType(static_cast<EL::ElementId>(eid), EL::ElementType::Npc) : nullptr;
    const auto reach = EL::IntentTarget::ForClientIntent(*g_session, static_cast<uint8_t>(senderSlot), kReachCm);
    if (!omega || !ue_wrap::object_index::ClassByName(L"kerfurOmega_C") || !reach.Authorize(omega) ||
        ReadFlag(omega, L"kill")) {
        ++g_refused;
        g_refusals.Note(static_cast<uint8_t>(senderSlot),
                        !ok ? "malformed" : !omega ? "no such Omega" : "out of reach or in murder mode", tnow);
        if (ok) Answer(senderSlot, kAnsRefused, nullptr);
        return;
    }
    const bool holds = LiveField(omega, L"holdObject") != nullptr;
    if (op == kOpTake && holds) HostTake(senderSlot, omega);
    else if (op == kOpGive && !holds) HostGive(senderSlot, omega, rec);
    else Answer(senderSlot, kAnsRefused, nullptr);
}

void OnAnswerChunk(const N::BlobChunkPayload& p) {
    if (!IsClient()) return;
    std::vector<uint8_t> b;
    if (!g_asmAnswer.OnChunk(p, 0, b)) return;
    size_t o = 0;
    uint8_t result = 0;
    SR::SaveRecord rec;
    if (!W::RdU8(b, o, result)) return;
    if (result == kAnsTaken) {
        void* const item = g_pending.item.Get();
        if (item) E::DestroyActor(item);
        UE_LOGI("kerfur_hold: CLIENT the Omega took this player's item (%s)", item ? "ended here" : "not in the hand now");
    } else if (result == kAnsReturned && W::DeSave(b, o, rec) && o == b.size()) {
        ClientReturned(rec);
    } else if (result == kAnsRefused) {
        UE_LOGI("kerfur_hold: CLIENT the host refused this player's take_object");
    }
    g_pending.item.Set(nullptr);
}

void OnPeerWorldReady(int slot) {
    if (!IsHost() || slot < 1 || slot >= static_cast<int>(N::kMaxPeers)) return;
    std::vector<void*> omegas;
    size_t sent = 0;
    for (void* o : Omegas(omegas)) {
        const uint32_t eid = EidOf(o);
        if (!eid) continue;
        const N::KerfurHoldStatePayload p = StateOf(o, eid);
        if ((p.held || p.kill || p.onAtv) && g_session->SendReliableToSlot(slot, N::ReliableKind::KerfurHoldState, &p, sizeof(p)))
            ++sent;
    }
    if (sent) UE_LOGI("kerfur_hold: HOST slot %d's world is ready -- %zu Omega state(s) sent to it", slot, sent);
}

void OnPeerLeftSlot(int slot) {
    if (slot > 0 && slot < static_cast<int>(N::kMaxPeers)) {
        g_asmAsk.ClearSlot(static_cast<uint8_t>(slot));
    }
}

void OnDisconnect() {
    if (g_asked || g_done || g_refused || g_applied)
        UE_LOGI("kerfur_hold: session end -- asked %u, done %u, refused %u, states applied %u", g_asked, g_done, g_refused,
                g_applied);
    g_asked = g_done = g_refused = g_applied = 0;
    for (N::IntentBucket& b : g_bucket) b.Reset();
    g_refusals.Clear();
    g_told.clear();
    g_unnamed.clear();
    g_named = false;
    g_wanted.clear();
    g_asmAsk.Clear();
    g_asmAnswer.Clear();
    g_pending.item.Set(nullptr);
    g_session = nullptr;
}

}  // namespace coop::kerfur_hold_sync
