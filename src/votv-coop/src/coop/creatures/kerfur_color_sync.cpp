// coop/creatures/kerfur_color_sync.cpp -- a custom-colour kerfur's colour, host-owned. See the header.

#include "coop/creatures/kerfur_color_sync.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/element/intent_authority.h"
#include "coop/element/registry.h"
#include "coop/net/intent_bucket.h"
#include "coop/net/net_clock.h"
#include "coop/net/refusal_tally.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/core/types.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/facts/function_row.h"

#include <windows.h>

#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <unordered_map>
#include <vector>

namespace coop::kerfur_color_sync {
namespace {

namespace R  = ue_wrap::reflection;
namespace E  = ue_wrap::engine;
namespace N  = coop::net;
namespace OI = ue_wrap::object_index;
namespace sg = ue_wrap::script_gate;
using ue_wrap::FVector;

std::atomic<N::Session*> g_session{nullptr};

// The picker's apply, on the two props that offer it (the Omega takes its colour from its prop at turn-on).
UE_FACT_FN(kRowApplyOmega, "kerfur_color_sync", L"prop_kerfurOmega_col_C", L"intComs_applyColor", Declared);
UE_FACT_FN(kRowApplyKerfus, "kerfur_color_sync", L"p_kerfus_col_C", L"intComs_applyColor", Declared);
// The colourable glowstick (its light and glow) and the wind machine (the world's wind, set from the picked colour's red and
// green): their apply is the whole effect, so each copy runs it with the host's picked colour.
UE_FACT_FN(kRowApplyGlow, "kerfur_color_sync", L"prop_glowstick_col_C", L"intComs_applyColor", Declared);
UE_FACT_FN(kRowApplyWinder, "kerfur_color_sync", L"prop_winder_C", L"intComs_applyColor", Declared);
constexpr int kTag = 0x4B4C0001;  // 'KL' 1

constexpr uint64_t kParkMs = 120000;  // a colour for an actor not bound here yet (a joiner's snapshot is paced)
constexpr uint64_t kAskGapMs = 50;    // a client's picks on one actor, coalesced: the picker may apply as it drags
constexpr float kReachCm = 800.f;     // the picker stays open while its player steps about

// Each coloured class and the function of its own that paints `hsv` onto its mesh (its bool parameter left false). A
// `reapply` class has no such state: the payload's three floats are the picked colour (R, G, B), and each copy runs the
// class's own apply with it.
struct Painted {
    const wchar_t* cls;
    const wchar_t* paint;
    void* resolved;
    bool reapply;
};
Painted g_classes[] = {
    {L"prop_kerfurOmega_col_C", L"setColor", nullptr, false},
    {L"kerfurOmega_col_C", L"SetStyle", nullptr, false},
    {L"p_kerfus_col_C", L"upd", nullptr, false},
    {L"prop_glowstick_col_C", nullptr, nullptr, true},
    {L"prop_winder_C", nullptr, nullptr, true},
};
// HOST: a reapply class's last picked colour, by actor. CLIENT: set while this copy runs the host's colour, so its own
// watch lets the apply run.
std::unordered_map<void*, std::array<float, 3>> g_picked;
bool g_applying = false;

uint64_t Now() { return ::GetTickCount64(); }

// Once a second until all three are found; a class, once loaded, lives for the process.
void ResolveClasses() {
    static bool all = false;
    static uint64_t next = 0;
    if (all || Now() < next) return;
    next = Now() + 1000;
    all = true;
    for (Painted& p : g_classes) {
        if (!p.resolved) p.resolved = OI::ClassByName(p.cls);
        all = all && p.resolved;
    }
}

const Painted* PaintedOf(void* actor) {
    void* const cls = actor ? R::ClassOf(actor) : nullptr;
    if (!cls) return nullptr;
    for (const Painted& p : g_classes)
        if (p.resolved && cls == p.resolved) return &p;
    return nullptr;
}

uint32_t EidOf(void* actor) {
    const coop::element::ElementId e = coop::element::Registry::Get().EidForActor(actor);
    return (e == coop::element::kInvalidId) ? 0u : static_cast<uint32_t>(e);
}

void* ActorOf(uint32_t eid) {
    coop::element::Element* el = coop::element::Registry::Get().Get(static_cast<coop::element::ElementId>(eid));
    void* actor = el ? el->GetActor() : nullptr;
    if (!actor || !R::IsLiveByIndex(actor, el->GetInternalIdx())) return nullptr;
    return actor;
}

bool ReadHsv(void* actor, float out[3]) {
    const int32_t off = R::FindPropertyOffset(R::ClassOf(actor), L"hsv");
    if (off < 0) return false;
    std::memcpy(out, static_cast<const char*>(actor) + off, sizeof(float) * 3);
    return true;
}

bool IsHost() {
    N::Session* s = g_session.load(std::memory_order_acquire);
    return s && s->running() && s->role() == N::Role::Host;
}
bool IsClient() {
    N::Session* s = g_session.load(std::memory_order_acquire);
    return s && s->running() && s->role() == N::Role::Client;
}

bool MakePayload(void* actor, N::KerfurColorPayload& p) {
    const Painted* const k = PaintedOf(actor);
    if (!k) return false;
    p = N::KerfurColorPayload{};
    p.eid = EidOf(actor);
    if (k->reapply) {
        const auto it = g_picked.find(actor);
        if (it == g_picked.end()) return false;
        std::memcpy(p.hsv, it->second.data(), sizeof(p.hsv));
        return p.eid != 0;
    }
    return p.eid && ReadHsv(actor, p.hsv);
}

// ---- the client --------------------------------------------------------------------------------

// A client's pick waiting to be sent, by element id; it is dropped a second after its last send.
struct Ask {
    N::KerfurColorIntentPayload p;
    uint64_t lastSent = 0;
    bool due = false;
};
constexpr uint64_t kAskForgetMs = 1000;
std::unordered_map<uint32_t, Ask> g_asks;
struct Parked {
    N::KerfurColorPayload p;
    uint64_t until;
};
std::unordered_map<uint32_t, Parked> g_parked;
uint64_t g_applied = 0, g_asked = 0;

bool Apply(const N::KerfurColorPayload& p) {
    void* const actor = ActorOf(p.eid);
    const Painted* const k = PaintedOf(actor);
    if (k && k->reapply) {
        void* const fn = R::FindDispatchFunctionCached(R::ClassOf(actor), L"intComs_applyColor");
        ue_wrap::ParamFrame f(fn);
        const float color[4] = {p.hsv[0], p.hsv[1], p.hsv[2], 1.f};
        g_applying = true;
        const bool ran = fn && f.valid() && f.SetRaw(L"color", color, sizeof(color)) && ue_wrap::Call(actor, f);
        g_applying = false;
        ++g_applied;
        UE_LOGI("kerfur_color_sync: eid=%u (%ls) takes the host's picked colour (%.2f,%.2f,%.2f), ran=%d", p.eid, k->cls,
                p.hsv[0], p.hsv[1], p.hsv[2], ran ? 1 : 0);
        return true;
    }
    const int32_t off = k ? R::FindPropertyOffset(R::ClassOf(actor), L"hsv") : -1;
    if (off < 0) return false;
    std::memcpy(static_cast<char*>(actor) + off, p.hsv, sizeof(p.hsv));
    void* const fn = R::FindDispatchFunctionCached(R::ClassOf(actor), k->paint);
    ue_wrap::ParamFrame f(fn);
    const bool painted = fn && f.valid() && ue_wrap::Call(actor, f);
    ++g_applied;
    UE_LOGI("kerfur_color_sync: eid=%u (%ls) takes the host's colour hsv=(%.1f,%.2f,%.2f), painted=%d", p.eid, k->cls,
            p.hsv[0], p.hsv[1], p.hsv[2], painted ? 1 : 0);
    return true;
}

// A client's pick: refused on its copy, and asked of the host. A prop the host does not know is the client's alone.
sg::Verdict OnApplyPre(const sg::Call& c) {
    // HOST: a reapply class's picked colour is its state.
    if (IsHost() && c.object && c.locals && PaintedOf(c.object) && PaintedOf(c.object)->reapply) {
        const int32_t off = R::FindParamOffset(c.function, L"color");
        if (off >= 0) std::memcpy(g_picked[c.object].data(), c.locals + off, sizeof(float) * 3);
    }
    if (g_applying || !IsClient() || !c.object || !PaintedOf(c.object)) return sg::Verdict::Run;
    // Dev red of the sibling drill, never set: the pick runs on this copy alone, as before the ask existed.
    static const bool askOff = coop::config::ResolveFlag(::coop::config_registry::rows::kerfur_color_ask_off);
    if (askOff) return sg::Verdict::Run;
    const uint32_t eid = EidOf(c.object);
    const int32_t off = c.locals ? R::FindParamOffset(c.function, L"color") : -1;
    if (!eid || off < 0) return sg::Verdict::Run;
    Ask& a = g_asks[eid];
    a.p.eid = eid;
    std::memcpy(a.p.color, c.locals + off, sizeof(a.p.color));
    a.due = true;
    return sg::Verdict::Cancel;
}

void ClientTick(N::Session& s) {
    const uint64_t now = Now();
    for (auto it = g_asks.begin(); it != g_asks.end();) {
        Ask& a = it->second;
        if (!a.due) {
            if (now - a.lastSent >= kAskForgetMs) it = g_asks.erase(it);
            else ++it;
            continue;
        }
        if (now - a.lastSent >= kAskGapMs && s.SendReliable(N::ReliableKind::KerfurColorIntent, &a.p, sizeof(a.p))) {
            a.due = false;
            a.lastSent = now;
            ++g_asked;
            UE_LOGI("kerfur_color_sync: this client picked (%.2f,%.2f,%.2f) for eid=%u -- asked of the host",
                    a.p.color[0], a.p.color[1], a.p.color[2], it->first);
        }
        ++it;
    }
    for (auto it = g_parked.begin(); it != g_parked.end();) {
        if (now >= it->second.until || Apply(it->second.p)) it = g_parked.erase(it);
        else ++it;
    }
}

// ---- the host ----------------------------------------------------------------------------------

uint64_t g_announced = 0, g_intentsRun = 0, g_intentsRefused = 0;

void SendTo(int slot, const N::KerfurColorPayload& p) {
    N::Session* s = g_session.load(std::memory_order_acquire);
    if (!s || !s->connected()) return;
    if (slot < 0) s->SendReliable(N::ReliableKind::KerfurColorState, &p, sizeof(p));
    else s->SendReliableToSlot(slot, N::ReliableKind::KerfurColorState, &p, sizeof(p));
}

void OnApplyPost(const sg::Call& c) {
    if (IsHost() && c.object) HostAnnounce(c.object);
}

// HOST: each sender's picks at the picker's own pace (its 50 ms merge, so 20 a second); refusals summed per window.
constexpr N::IntentBudget kBudget{20.0f, 20.0f};
N::IntentBucket g_bucket[N::kMaxPeers];
N::RefusalTally g_refusals{"kerfur_color_sync"};

// A refused pick: the host's colour, to the sender alone, so a copy that drifted is put back.
void Refuse(int slot, const char* why, void* actor, uint32_t /*eid*/) {
    ++g_intentsRefused;
    g_refusals.Note(static_cast<uint8_t>(slot), why, N::RefusalTally::Clock::now());
    N::KerfurColorPayload p{};
    if (actor && MakePayload(actor, p)) SendTo(slot, p);
}

bool g_watchesRegistered = false, g_watchesSettled = false;

void SettleWatches() {
    if (g_watchesSettled) return;
    if (!g_watchesRegistered) {
        g_watchesRegistered = true;
        const bool a = sg::WatchName(kRowApplyOmega, kTag, &OnApplyPre, &OnApplyPost);
        const bool b = sg::WatchName(kRowApplyKerfus, kTag, &OnApplyPre, &OnApplyPost);
        const bool g = sg::WatchName(kRowApplyGlow, kTag, &OnApplyPre, &OnApplyPost);
        const bool w = sg::WatchName(kRowApplyWinder, kTag, &OnApplyPre, &OnApplyPost);
        if (!a || !b || !g || !w) {
            g_watchesSettled = true;
            UE_LOGE("kerfur_color_sync: the gate took no watch on the picker's apply -- a colour stays on its own copy");
            return;
        }
    }
    sg::ResolvePendingNames();
    if (!sg::NameWatchSettled(kRowApplyOmega, kTag) || !sg::NameWatchSettled(kRowApplyKerfus, kTag) ||
        !sg::NameWatchSettled(kRowApplyGlow, kTag) || !sg::NameWatchSettled(kRowApplyWinder, kTag))
        return;
    g_watchesSettled = true;
    UE_LOGI("kerfur_color_sync: the picker's apply watches settled (Omega live=%d, Kerfus live=%d)",
            sg::NameWatchLive(kRowApplyOmega, kTag) ? 1 : 0, sg::NameWatchLive(kRowApplyKerfus, kTag) ? 1 : 0);
}

}  // namespace

void Install(coop::net::Session* session) { g_session.store(session, std::memory_order_release); }

void Tick() {
    g_refusals.Flush(N::RefusalTally::Clock::now());
    N::Session* s = g_session.load(std::memory_order_acquire);
    if (!s || !s->running()) return;
    ResolveClasses();
    SettleWatches();
    if (s->role() == N::Role::Client) ClientTick(*s);
}

void HostAnnounce(void* actor) {
    if (!IsHost() || !actor || !R::IsLive(actor)) return;
    N::KerfurColorPayload p{};
    if (!MakePayload(actor, p)) return;
    SendTo(-1, p);
    ++g_announced;
    UE_LOGI("kerfur_color_sync: host's eid=%u is hsv=(%.1f,%.2f,%.2f), sent to every peer", p.eid, p.hsv[0], p.hsv[1],
            p.hsv[2]);
}

void OnState(const coop::net::KerfurColorPayload& p) {
    if (!IsClient() || Apply(p)) return;
    g_parked[p.eid] = Parked{p, Now() + kParkMs};
}

void OnIntent(int senderSlot, const coop::net::KerfurColorIntentPayload& p) {
    if (!IsHost()) return;
    void* const actor = ActorOf(p.eid);
    const Painted* const k = PaintedOf(actor);
    if (senderSlot <= 0 || senderSlot >= static_cast<int>(N::kMaxPeers)) return;
    if (!g_bucket[senderSlot].Take(kBudget, N::NowMs())) return Refuse(senderSlot, "past the slot's budget", actor, p.eid);
    if (!actor || !k) return Refuse(senderSlot, "the host holds no such coloured prop", actor, p.eid);
    void* const fn = R::FindDispatchFunctionCached(R::ClassOf(actor), L"intComs_applyColor");
    if (!fn) return Refuse(senderSlot, "its class takes no picked colour", actor, p.eid);
    N::Session* const s = g_session.load(std::memory_order_acquire);
    if (!s || !coop::element::IntentTarget::ForClientIntent(*s, static_cast<uint8_t>(senderSlot), kReachCm).Authorize(actor))
        return Refuse(senderSlot, "out of the sender's reach", actor, p.eid);
    ue_wrap::ParamFrame f(fn);
    const bool ran = f.valid() && f.SetRaw(L"color", p.color, sizeof(p.color)) && ue_wrap::Call(actor, f);
    if (!ran) return Refuse(senderSlot, "the host's apply did not run", actor, p.eid);
    ++g_intentsRun;
    UE_LOGI("kerfur_color_sync: slot %d's pick (%.2f,%.2f,%.2f) applied on the host's eid=%u", senderSlot, p.color[0],
            p.color[1], p.color[2], p.eid);
}

void SendJoin(int slot) {
    if (!IsHost()) return;
    ResolveClasses();
    int sent = 0;
    for (const Painted& k : g_classes) {
        if (!k.resolved) continue;
        std::vector<void*> all;
        OI::ForEachInstance(k.resolved, [](void* ctx, void* obj, int32_t) {
            if (obj && R::IsLive(obj) && !R::NameStartsWith(R::NameOf(obj), L"Default__"))
                static_cast<std::vector<void*>*>(ctx)->push_back(obj);
        }, &all);
        for (void* a : all) {
            N::KerfurColorPayload p{};
            if (MakePayload(a, p)) {
                SendTo(slot, p);
                ++sent;
            }
        }
    }
    if (sent) UE_LOGI("kerfur_color_sync: %d coloured kerfur(s) sent to joiner slot %d", sent, slot);
}

void OnDisconnect() {
    g_asks.clear();
    g_parked.clear();
    g_picked.clear();
    UE_LOGI("kerfur_color_sync: session end (announced %llu, picks run %llu refused %llu; applied %llu, asked %llu)",
            static_cast<unsigned long long>(g_announced), static_cast<unsigned long long>(g_intentsRun),
            static_cast<unsigned long long>(g_intentsRefused), static_cast<unsigned long long>(g_applied),
            static_cast<unsigned long long>(g_asked));
    g_announced = g_intentsRun = g_intentsRefused = g_applied = g_asked = 0;
    for (N::IntentBucket& b : g_bucket) b.Reset();
    g_refusals.Clear();
}

}  // namespace coop::kerfur_color_sync
