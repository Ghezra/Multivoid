// coop/world/screen_visit_sync.cpp -- see coop/world/screen_visit_sync.h.
//
// 0.9.0n analogDScreenTest_C (its actionOptionIndex save and its autoSave): tardis_C at (1650, 267, 6098), yaw 35, its
// `delay` 60 s; shitDuende_C at the transform of the actor keyed basebathroomtoilet1. tardis_C: begin play sets the event
// and, after `delay`, appear(true): collision off, an emitter, the spawn sound and its timeline; the spawn sound's end turns
// its sphere on; the sphere's first overlap, 10 s later, appear(false): the despawn sound, whose end destroys it.
// shitDuende_C: its tick traces from its `eyes` to camera 0 and, once clear, fades (timeline a) and ends.

#include "coop/world/screen_visit_sync.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/class_resolve.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/facts/function_row.h"
#include "ue_wrap/world/keyed_objects.h"

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace coop::screen_visit_sync {
namespace {

namespace N  = coop::net;
namespace R  = ue_wrap::reflection;
namespace E  = ue_wrap::engine;
namespace CR = ue_wrap::class_resolve;
namespace sg = ue_wrap::script_gate;

constexpr const wchar_t* kTardisClass = L"tardis_C";
constexpr const wchar_t* kDuendeClass = L"shitDuende_C";
UE_FACT_FN(kRowAppear, "screen_visit_sync", L"tardis_C", L"appear", Declared);
UE_FACT_FN(kRowDuendeBegin, "screen_visit_sync", L"shitDuende_C", L"ReceiveBeginPlay", Declared);
constexpr int kTagAppear = 0x53564150;   // 'SVAP'
constexpr int kTagDuende = 0x53564442;   // 'SVDB'

constexpr float kTardisYaw = 35.01f;
constexpr float kMatchCm = 500.f;

std::atomic<N::Session*> g_session{nullptr};
bool g_watched = false;
uint32_t g_sent = 0, g_applied = 0;

N::Session* Live(N::Role role) {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    return s && s->running() && s->connected() && s->role() == role ? s : nullptr;
}

bool Is(void* o, const wchar_t* cls) {
    return o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") && R::NameEquals(R::NameOf(R::ClassOf(o)), cls);
}

void Send(N::Session& s, uint32_t cue, void* actor, const char* what) {
    ue_wrap::FVector at{};
    if (!E::TryGetActorLocation(actor, at)) return;
    N::EventCuePayload p{};
    p.cueId = cue;
    p.x = at.X;
    p.y = at.Y;
    p.z = at.Z;
    const bool ok = s.SendReliable(N::ReliableKind::EventCue, &p, sizeof(p));
    ++g_sent;
    UE_LOGI("screen_visit: HOST %s at (%.0f, %.0f, %.0f) -- sent (ok=%d)", what, at.X, at.Y, at.Z, ok ? 1 : 0);
}

// HOST: the TARDIS appears or leaves.
void OnAppearPre(const sg::Call& c) {
    N::Session* const s = Live(N::Role::Host);
    if (c.tag != kTagAppear || !s || !c.locals || !Is(c.object, kTardisClass)) return;
    const int32_t off = R::FindParamOffset(c.function, L"condition");
    if (off < 0) return;
    const bool shows = c.locals[off] != 0;
    Send(*s, shows ? kCueTardisShow : kCueTardisLeave, c.object, shows ? "the TARDIS appears" : "the TARDIS leaves");
}

sg::Verdict OnAppearGate(const sg::Call& c) {
    OnAppearPre(c);
    return sg::Verdict::Run;
}

// HOST: a Duende sits on the toilet.
void OnDuendePost(const sg::Call& c) {
    N::Session* const s = Live(N::Role::Host);
    if (c.tag == kTagDuende && s && Is(c.object, kDuendeClass)) Send(*s, kCueDuende, c.object, "a Duende sits on the toilet");
}

void* Near(const wchar_t* cls, const ue_wrap::FVector& at) {
    for (void* o : R::FindObjectsByClass(cls)) {
        ue_wrap::FVector p{};
        if (!Is(o, cls) || !E::TryGetActorLocation(o, p)) continue;
        if ((p.X - at.X) * (p.X - at.X) + (p.Y - at.Y) * (p.Y - at.Y) + (p.Z - at.Z) * (p.Z - at.Z) <= kMatchCm * kMatchCm)
            return o;
    }
    return nullptr;
}

void* Make(const wchar_t* cls, const ue_wrap::FVector& at, const ue_wrap::FRotator& rot, float delay) {
    const CR::Resolved r = CR::ResolveClass(cls, CR::AnyFamily(), CR::Load::Immediate);
    if (r.state != CR::ClassState::Found || !r.cls) return nullptr;
    void* const a = E::BeginDeferredSpawn(r.cls, at, rot);
    if (!a) return nullptr;
    if (delay >= 0.f) {
        const int32_t off = R::FindPropertyOffset(R::ClassOf(a), L"delay");
        if (off >= 0) std::memcpy(static_cast<uint8_t*>(a) + off, &delay, sizeof(delay));
    }
    return E::FinishDeferredSpawn(a, at, rot) ? a : nullptr;
}

}  // namespace

bool Active() {
    static const bool off = coop::config::ResolveFlag(coop::config_registry::rows::entity_gaps_off);
    return !off;
}

void Install(N::Session* session) { g_session.store(session, std::memory_order_release); }

void Tick() {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    if (g_watched || !s || !s->running() || !Active()) return;
    g_watched = sg::WatchName(kRowAppear, kTagAppear, &OnAppearGate, nullptr) &&
                sg::WatchName(kRowDuendeBegin, kTagDuende, nullptr, &OnDuendePost);
    if (g_watched) UE_LOGI("screen_visit: the TARDIS's appear and the Duende's birth are watched");
}

bool OnCue(const N::EventCuePayload& p) {
    if (p.cueId != kCueTardisShow && p.cueId != kCueTardisLeave && p.cueId != kCueDuende) return false;
    if (!Active() || !std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return true;
    const ue_wrap::FVector at{p.x, p.y, p.z};
    ++g_applied;
    if (p.cueId == kCueTardisShow) {
        // Its delay 0: the copy appears now, as the host's did.
        const bool ok = Near(kTardisClass, at) || Make(kTardisClass, at, ue_wrap::FRotator{0.f, kTardisYaw, 0.f}, 0.f);
        UE_LOGI("screen_visit: CLIENT the host's TARDIS appears -- one here (ok=%d)", ok ? 1 : 0);
    } else if (p.cueId == kCueTardisLeave) {
        void* const t = Near(kTardisClass, at);
        ue_wrap::ParamFrame pf(t ? R::FindDispatchFunction(R::ClassOf(t), L"appear", nullptr) : nullptr);
        const bool ok = pf.valid() && pf.Set<bool>(L"condition", false) && ue_wrap::Call(t, pf);
        UE_LOGI("screen_visit: CLIENT the host's TARDIS leaves -- the one here leaves (ok=%d)", ok ? 1 : 0);
    } else {
        ue_wrap::FVector put = at;
        ue_wrap::FRotator rot{};
        void* const toilet = ue_wrap::keyed_objects::Resolve(L"basebathroomtoilet1");
        if (toilet) {
            E::TryGetActorLocation(toilet, put);
            E::TryGetActorRotation(toilet, rot);
        }
        const bool ok = Near(kDuendeClass, put) || Make(kDuendeClass, put, rot, -1.f);
        UE_LOGI("screen_visit: CLIENT the host's Duende sits on the toilet -- one here (toilet=%d ok=%d)", toilet ? 1 : 0,
                ok ? 1 : 0);
    }
    return true;
}

void OnPeerWorldReady(int slot) {
    N::Session* const s = Live(N::Role::Host);
    if (!s || !Active() || slot < 1 || slot >= static_cast<int>(N::kMaxPeers)) return;
    const struct { const wchar_t* cls; uint32_t cue; } kStanding[] = {{kTardisClass, kCueTardisShow}, {kDuendeClass, kCueDuende}};
    for (const auto& k : kStanding)
        for (void* o : R::FindObjectsByClass(k.cls)) {
            ue_wrap::FVector at{};
            if (!Is(o, k.cls) || !E::TryGetActorLocation(o, at)) continue;
            N::EventCuePayload p{};
            p.cueId = k.cue;
            p.x = at.X;
            p.y = at.Y;
            p.z = at.Z;
            UE_LOGI("screen_visit: HOST slot %d's world is ready -- the standing %ls sent to it (ok=%d)", slot, k.cls,
                    s->SendReliableToSlot(slot, N::ReliableKind::EventCue, &p, sizeof(p)) ? 1 : 0);
        }
}

void OnDisconnect() { g_session.store(nullptr, std::memory_order_release); }

uint32_t DevSent() { return g_sent; }
uint32_t DevApplied() { return g_applied; }

}  // namespace coop::screen_visit_sync
