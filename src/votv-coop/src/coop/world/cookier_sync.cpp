// coop/world/cookier_sync.cpp -- see coop/world/cookier_sync.h.
//
// 0.9.0n cookier_C: Run and runTrigger (unless its `rep` rules it out) set `walking`, pick the first point of `walkpath`,
// SetVisibility(true) on `staticmesh`, setEvent, enable its tick and AI-move to the point; each move's success advances
// `ind`, drops paper notes or gifts, and past the last point SetVisibility(false), clears the event and its tick. Its tick
// drops a cookie each few metres and steps.

#include "coop/world/cookier_sync.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/world/world_actor_sync.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_component.h"
#include "ue_wrap/facts/function_row.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace coop::cookier_sync {
namespace {

namespace N  = coop::net;
namespace R  = ue_wrap::reflection;
namespace E  = ue_wrap::engine;
namespace sg = ue_wrap::script_gate;

UE_FACT_FN(kRowRun, "cookier_sync", L"cookier_C", L"Run", Declared);
UE_FACT_FN(kRowRunTrigger, "cookier_sync", L"cookier_C", L"runTrigger", Declared);
UE_FACT_FN(kRowArrive, "cookier_sync", L"cookier_C", L"OnSuccess_F2065A824C5947295CDFD3A28F161E58", Declared);
UE_FACT_FN(kRowBegin, "cookier_sync", L"cookier_C", L"ReceiveBeginPlay", Declared);
UE_FACT_FN(kRowSetEvent, "cookier_sync", L"lib_C", L"setEvent", Declared);
constexpr int kTagWalk = 0x434B5257;    // 'CKRW'
constexpr int kTagBegin = 0x434B4250;   // 'CKBP'
constexpr int kTagEvent = 0x434B4556;   // 'CKEV'

constexpr float kMatchCm = 500.f;       // a cue's place names the copy standing within this of it
constexpr uint64_t kHeldMs = 10000;

std::atomic<N::Session*> g_session{nullptr};
bool g_watched = false;
bool g_shownHere = false;               // HOST: the last cue sent was a show
struct Held {
    uint32_t cue;
    ue_wrap::FVector at;
    uint64_t ms;
};
std::vector<Held> g_held;               // CLIENT
uint32_t g_sent = 0, g_shown = 0;

uint64_t NowMs() {
    return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());
}

N::Session* HostLive() {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    return s && s->running() && s->connected() && s->role() == N::Role::Host ? s : nullptr;
}

bool IsCookier(void* o) { return o && R::IsLive(o) && R::NameEquals(R::NameOf(R::ClassOf(o)), kCookierClass); }

void* Mesh(void* cookier) {
    const int32_t off = cookier ? R::FindPropertyOffset(R::ClassOf(cookier), L"staticmesh") : -1;
    void* const m = off >= 0 ? *reinterpret_cast<void**>(static_cast<uint8_t*>(cookier) + off) : nullptr;
    return m && R::IsLive(m) ? m : nullptr;
}

bool Shown(void* cookier) {
    bool v = false;
    void* const m = Mesh(cookier);
    return m && E::ReadComponentVisible(m, v) && v;
}

bool Payload(void* cookier, uint32_t cue, N::EventCuePayload& p) {
    ue_wrap::FVector at{};
    if (!E::TryGetActorLocation(cookier, at)) return false;
    p = N::EventCuePayload{};
    p.cueId = cue;
    p.x = at.X;
    p.y = at.Y;
    p.z = at.Z;
    return true;
}

// HOST: after the Cookier's run or a move's arrival, its show or hide (when it changed) goes to every client; a show
// enrols it on the world-actor lane first, so the copy it names stands on the client.
void OnWalkPost(const sg::Call& c) {
    N::Session* const s = HostLive();
    if (c.tag != kTagWalk || !s || !IsCookier(c.object)) return;
    const bool shown = Shown(c.object);
    if (shown == g_shownHere) return;
    g_shownHere = shown;
    const unsigned eid = shown ? coop::world_actor_sync::HostEnrollExSpawn(c.object) : 0u;
    N::EventCuePayload p;
    if (!Payload(c.object, shown ? kCueShow : kCueHide, p)) return;
    const bool sent = s->SendReliable(N::ReliableKind::EventCue, &p, sizeof(p));
    ++g_sent;
    UE_LOGI("cookier: the host's Cookier %s (eid %u) -- sent (ok=%d)", shown ? "shows and walks" : "ended its walk", eid,
            sent ? 1 : 0);
}

R::ParamOffset g_activeOff{L"isEventActive"}, g_contextOff{L"__WorldContext"};

// HOST: the walk's end clears the Cookier's event (lib.setEvent false, its world context the Cookier), a delay past its
// last arrival, with its mesh hidden: the hide goes to every client.
void OnSetEventPost(const sg::Call& c) {
    N::Session* const s = HostLive();
    if (c.tag != kTagEvent || !s || !c.locals || !g_shownHere) return;
    const int32_t co = g_contextOff.Of(c.function), ao = g_activeOff.Of(c.function);
    if (co < 0 || ao < 0 || c.locals[ao] != 0) return;
    void* ctx = nullptr;
    std::memcpy(&ctx, c.locals + co, sizeof(ctx));
    if (!IsCookier(ctx) || Shown(ctx)) return;
    g_shownHere = false;
    N::EventCuePayload p;
    if (!Payload(ctx, kCueHide, p)) return;
    ++g_sent;
    UE_LOGI("cookier: the host's Cookier ended its walk -- sent (ok=%d)",
            s->SendReliable(N::ReliableKind::EventCue, &p, sizeof(p)) ? 1 : 0);
}

// CLIENT: the Cookier's copy on the lane standing nearest `at`, within kMatchCm.
void* CopyAt(const ue_wrap::FVector& at) {
    void* best = nullptr;
    float bestD = kMatchCm * kMatchCm;
    for (void* o : R::FindObjectsByClass(kCookierClass)) {
        ue_wrap::FVector p{};
        if (!IsCookier(o) || !coop::world_actor_sync::IsMirroredActor(o) || !E::TryGetActorLocation(o, p)) continue;
        const float d = (p.X - at.X) * (p.X - at.X) + (p.Y - at.Y) * (p.Y - at.Y) + (p.Z - at.Z) * (p.Z - at.Z);
        if (d < bestD) {
            bestD = d;
            best = o;
        }
    }
    return best;
}

bool Put(void* copy, uint32_t cue) {
    void* const m = Mesh(copy);
    const bool ok = m && E::SetComponentVisible(m, cue == kCueShow, false);
    ++g_shown;
    UE_LOGI("cookier: the host's Cookier %s -- its copy here %s (ok=%d)", cue == kCueShow ? "walks" : "ended its walk",
            cue == kCueShow ? "shown" : "hidden", ok ? 1 : 0);
    return ok;
}

// CLIENT: a Cookier's copy began play; the cues held for its place are put on it.
void OnBeginPost(const sg::Call& c) {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    if (c.tag != kTagBegin || g_held.empty() || !s || s->role() != N::Role::Client || !IsCookier(c.object)) return;
    ue_wrap::FVector q{};
    if (!E::TryGetActorLocation(c.object, q)) return;
    const uint64_t now = NowMs();
    for (size_t i = 0; i < g_held.size();) {
        const Held& h = g_held[i];
        const float d = (q.X - h.at.X) * (q.X - h.at.X) + (q.Y - h.at.Y) * (q.Y - h.at.Y) + (q.Z - h.at.Z) * (q.Z - h.at.Z);
        const bool here = d <= kMatchCm * kMatchCm;
        if (here) Put(c.object, h.cue);
        if (here || now - h.ms > kHeldMs) g_held.erase(g_held.begin() + static_cast<std::ptrdiff_t>(i));
        else ++i;
    }
}

}  // namespace

bool Active() {
    static const bool off = coop::config::ResolveFlag(coop::config_registry::rows::cookier_lane_off);
    return !off;
}

void Install(N::Session* session) { g_session.store(session, std::memory_order_release); }

void Tick() {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    if (g_watched || !s || !s->running() || !Active()) return;
    const bool a = sg::WatchName(kRowRun, kTagWalk, nullptr, &OnWalkPost);
    const bool b = a && sg::WatchName(kRowRunTrigger, kTagWalk, nullptr, &OnWalkPost);
    const bool c = b && sg::WatchName(kRowArrive, kTagWalk, nullptr, &OnWalkPost);
    const bool d = c && sg::WatchName(kRowBegin, kTagBegin, nullptr, &OnBeginPost) &&
                   sg::WatchName(kRowSetEvent, kTagEvent, nullptr, &OnSetEventPost);
    if ((g_watched = d)) UE_LOGI("cookier: the Cookier's walk is watched");
}

bool OnCue(const N::EventCuePayload& p) {
    if (p.cueId != kCueShow && p.cueId != kCueHide) return false;
    if (!Active() || !std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return true;
    const ue_wrap::FVector at{p.x, p.y, p.z};
    if (void* const copy = CopyAt(at)) {
        Put(copy, p.cueId);
        return true;
    }
    if (g_held.size() < 8) g_held.push_back(Held{p.cueId, at, NowMs()});
    UE_LOGI("cookier: the host's Cookier cue %u came before its copy -- held for the copy's birth", p.cueId);
    return true;
}

void OnPeerWorldReady(int slot) {
    N::Session* const s = HostLive();
    if (!s || !Active() || slot < 1 || slot >= static_cast<int>(N::kMaxPeers)) return;
    for (void* o : R::FindObjectsByClass(kCookierClass)) {
        N::EventCuePayload p;
        if (!IsCookier(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !Shown(o) || !Payload(o, kCueShow, p)) continue;
        coop::world_actor_sync::HostEnrollExSpawn(o);
        UE_LOGI("cookier: HOST slot %d's world is ready -- the walking Cookier's show sent to it (ok=%d)", slot,
                s->SendReliableToSlot(slot, N::ReliableKind::EventCue, &p, sizeof(p)) ? 1 : 0);
    }
}

void OnDisconnect() {
    g_session.store(nullptr, std::memory_order_release);
    g_held.clear();
    g_shownHere = false;
}

uint32_t DevSent() { return g_sent; }
uint32_t DevShown() { return g_shown; }

}  // namespace coop::cookier_sync
