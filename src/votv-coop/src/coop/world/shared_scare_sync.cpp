// coop/world/shared_scare_sync.cpp -- see coop/world/shared_scare_sync.h.
//
// 0.9.0n. shitDuende_C: its tick traces from its `eyes` to camera 0 and, once clear, sets `afdsfdgdgd` and runs `diss`
// (timeline a, then its end). puddle_C: `move` reads `getTarget` (a mainPlayer_C in its `detect`, then pawn 0) and
// walks to it; at each arrival `OnSuccess_DB80...` sinks getMainPlayer when the target is within a metre; `Despawn`
// ends it past 100 m of camera 0. ticker_flickerer_C: its tick (every 30 to 60 s) rolls the generators' charge and runs
// every trigger_lightRoot_C's `flick`. lampBlinker_C: in its window its tick runs `blink(0.5)` on up to three random
// lamps; lampPost_C.blink toggles `isOn` by that weight and back 0.2 to 0.4 s later. noiser_C: its begin play walks it
// 25 to 35 m about pawn 0 and arms `Timer` (a noise every 5 to 10 s), `seen` (camera 0's sight: gone in 3 s) and its
// end after 60 to 120 s (`Despawn`).

#include "coop/world/shared_scare_sync.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/creatures/npc_sync.h"
#include "coop/props/prop_echo_suppress.h"
#include "coop/creatures/served_player.h"
#include "coop/element/element.h"
#include "coop/element/registry.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"
#include "coop/world/anomaly_ask.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/class_resolve.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/facts/function_row.h"
#include "ue_wrap/world/world_instances.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace coop::shared_scare_sync {
namespace {

namespace N  = coop::net;
namespace EL = coop::element;
namespace R  = ue_wrap::reflection;
namespace E  = ue_wrap::engine;
namespace CR = ue_wrap::class_resolve;
namespace sg = ue_wrap::script_gate;
namespace SP = coop::served_player;

UE_FACT_FN(kRowDiss, "shared_scare_sync", L"shitDuende_C", L"diss", Declared);
UE_FACT_FN(kRowFlick, "shared_scare_sync", L"trigger_lightRoot_C", L"flick", Declared);
UE_FACT_FN(kRowFlickTick, "shared_scare_sync", L"ticker_flickerer_C", L"ReceiveTick", Declared);
UE_FACT_FN(kRowBlink, "shared_scare_sync", L"lampPost_C", L"blink", Declared);
UE_FACT_FN(kRowBlinkCeiling, "shared_scare_sync", L"ceilingLamp_C", L"blink", Declared);
UE_FACT_FN(kRowBlinkTick, "shared_scare_sync", L"lampBlinker_C", L"ReceiveTick", Declared);
UE_FACT_FN(kRowNoiserBegin, "shared_scare_sync", L"noiser_C", L"ReceiveBeginPlay", Declared);
UE_FACT_FN(kRowNoiserTimer, "shared_scare_sync", L"noiser_C", L"Timer", Declared);
UE_FACT_FN(kRowNoiserSeen, "shared_scare_sync", L"noiser_C", L"seen", Declared);
UE_FACT_FN(kRowNoiserDespawn, "shared_scare_sync", L"noiser_C", L"Despawn", Declared);
UE_FACT_FN(kRowNoiserFail, "shared_scare_sync", L"noiser_C", L"OnFail_B0DA3AC64CD2F548A9ECFFB9B8CF0D20", Declared);
UE_FACT_FN(kRowPuddleArrive, "shared_scare_sync", L"puddle_C", L"OnSuccess_DB80B4B54D91A2F3EB02A8911A22715E", Declared);
UE_FACT_FN(kRowPuddleMove, "shared_scare_sync", L"puddle_C", L"move", Declared);
UE_FACT_FN(kRowPuddleDespawn, "shared_scare_sync", L"puddle_C", L"Despawn", Declared);

enum Tag : int {
    kTagBase = 0x53534330,   // 'SSC0'
    kTDiss = kTagBase, kTFlick, kTFlickTick, kTBlink, kTBlinkTick, kTNoiserBegin, kTNoiserTimer, kTNoiserSeen,
    kTNoiserDespawn, kTNoiserFail, kTPuddleArrive, kTPuddleMove, kTPuddleDespawn, kTBlinkCeiling,
};

constexpr float kDuendeMatchCm = 500.f;
constexpr float kLampMatchCm = 100.f;
constexpr float kNoiserMatchCm = 400.f;
constexpr float kCatchCm = 150.f;          // a puddle this near its target has reached it
constexpr uint64_t kFlickGapMs = 1000;     // one flicker's flicks of every root are one cue
constexpr uint64_t kNoiserPickMs = 10000;  // the noisers born within this of the first walk about the same player

std::atomic<N::Session*> g_session{nullptr};
bool g_watched = false;
bool g_applying = false;   // CLIENT: our own run of a sent act, which the watches let through
uint32_t g_sent = 0, g_applied = 0;
uint64_t g_lastFlickMs = 0;
void* g_blinkLamp = nullptr;
int g_blinkWas = -1;
uint64_t g_noiserPickAt = 0;
uint8_t g_noiserSlot = 0;

N::Session* Live(N::Role role) {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    return s && s->running() && s->connected() && s->role() == role ? s : nullptr;
}

bool IsClass(void* o, const wchar_t* cls) { return o && R::IsLive(o) && R::NameEquals(R::NameOf(R::ClassOf(o)), cls); }

bool IsMirror(void* o) {
    const EL::ElementId eid = EL::Registry::Get().EidForActor(o);
    const EL::Element* const el = eid != EL::kInvalidId ? EL::Registry::Get().Get(eid) : nullptr;
    return el && el->IsMirror();
}

float Dist2(const ue_wrap::FVector& a, const ue_wrap::FVector& b) {
    return (a.X - b.X) * (a.X - b.X) + (a.Y - b.Y) * (a.Y - b.Y) + (a.Z - b.Z) * (a.Z - b.Z);
}

void* Nearest(const wchar_t* cls, const ue_wrap::FVector& at, float within) {
    void* found[256];
    const int32_t n = ue_wrap::world_instances::Find(cls, found, 256);
    void* best = nullptr;
    float bestD = within * within;
    for (int32_t i = 0; i < n; ++i) {
        ue_wrap::FVector p{};
        if (!found[i] || !E::TryGetActorLocation(found[i], p)) continue;
        const float d = Dist2(p, at);
        if (d <= bestD) {
            bestD = d;
            best = found[i];
        }
    }
    return best;
}

bool ReadBool(void* o, const wchar_t* name, bool& v) {
    int32_t off = -1;
    uint8_t mask = 0;
    if (!o || !R::FindBoolProperty(R::ClassOf(o), name, off, mask) || off < 0) return false;
    v = (static_cast<uint8_t*>(o)[off] & mask) != 0;
    return true;
}

void WriteBool(void* o, const wchar_t* name, bool v) {
    int32_t off = -1;
    uint8_t mask = 0;
    if (!o || !R::FindBoolProperty(R::ClassOf(o), name, off, mask) || off < 0) return;
    uint8_t& b = static_cast<uint8_t*>(o)[off];
    b = static_cast<uint8_t>(v ? (b | mask) : (b & ~mask));
}

void* ReadObj(void* o, const wchar_t* name) {
    const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), name) : -1;
    void* v = nullptr;
    if (off >= 0) std::memcpy(&v, static_cast<uint8_t*>(o) + off, sizeof(v));
    return v;
}

bool RunPlain(void* o, const wchar_t* fn) {
    ue_wrap::ParamFrame f(o ? R::FindDispatchFunctionCached(R::ClassOf(o), fn) : nullptr);
    return f.valid() && ue_wrap::Call(o, f);
}

void Send(N::Session& s, uint32_t cue, const ue_wrap::FVector& at, int slot = -1) {
    N::EventCuePayload p{};
    p.cueId = cue;
    p.x = at.X;
    p.y = at.Y;
    p.z = at.Z;
    const bool ok = slot < 0 ? s.SendReliable(N::ReliableKind::EventCue, &p, sizeof(p))
                             : s.SendReliableToSlot(static_cast<uint8_t>(slot), N::ReliableKind::EventCue, &p, sizeof(p));
    if (ok) ++g_sent;
}

void SendAt(uint32_t cue, void* actor, int slot = -1) {
    N::Session* const s = Live(N::Role::Host);
    ue_wrap::FVector at{};
    if (s && E::TryGetActorLocation(actor, at)) Send(*s, cue, at, slot);
}

// The slot whose puppet `actor` is, or -1.
int SlotOfPuppet(void* actor) {
    auto& reg = coop::players::Registry::Get();
    for (uint8_t s = 1; s < N::kMaxPeers; ++s) {
        coop::RemotePlayer* const rp = reg.Puppet(s);
        if (rp && rp->valid() && rp->GetActor() == actor) return s;
    }
    return -1;
}

// ---- the Duende: the first sight fades every copy ----

sg::Verdict PreDiss(const sg::Call& c) {
    if (g_applying) return sg::Verdict::Run;
    ue_wrap::FVector at{};
    if (!E::TryGetActorLocation(c.object, at)) return sg::Verdict::Run;
    if (Live(N::Role::Client)) {
        const bool asked = coop::anomaly_ask::Send(N::kAnomalyAskDuendeSeen, at.X, at.Y, at.Z);
        UE_LOGI("shared_scare: CLIENT this player saw the Duende -- it fades here, asked of the host (ok=%d)", asked ? 1 : 0);
    } else if (N::Session* const s = Live(N::Role::Host)) {
        Send(*s, kCueDuendeFade, at);
        UE_LOGI("shared_scare: HOST the Duende fades -- every copy told");
    }
    return sg::Verdict::Run;
}

bool FadeDuende(void* d) {
    bool gone = false;
    if (!d || (ReadBool(d, L"afdsfdgdgd", gone) && gone)) return false;
    WriteBool(d, L"afdsfdgdgd", true);
    g_applying = true;
    const bool ran = RunPlain(d, L"diss");
    g_applying = false;
    return ran;
}

// ---- the low-power flicker and the lamp blinker: the host's rolls ----

sg::Verdict PreClientTick(const sg::Call&) { return Live(N::Role::Client) ? sg::Verdict::Cancel : sg::Verdict::Run; }

sg::Verdict PreFlick(const sg::Call& c) {
    if (!Live(N::Role::Host) || !IsClass(c.callerObject, L"ticker_flickerer_C")) return sg::Verdict::Run;
    const uint64_t now = ::GetTickCount64();
    if (now - g_lastFlickMs >= kFlickGapMs) {
        g_lastFlickMs = now;
        SendAt(kCueFlicker, c.object);
        UE_LOGI("shared_scare: HOST the low-power flicker -- every peer's lights flick");
    }
    return sg::Verdict::Run;
}

// What a blink's own roll changes: a ceiling lamp starts `isBlinking`, a lamp post flips `isOn`. -1 when neither reads.
int BlinkState(void* lamp) {
    bool v = false;
    if (ReadBool(lamp, L"isBlinking", v)) return v ? 1 : 0;
    return ReadBool(lamp, L"isOn", v) ? (v ? 1 : 0) : -1;
}

sg::Verdict PreBlink(const sg::Call& c) {
    g_blinkLamp = nullptr;
    if (g_applying || !Live(N::Role::Host) || !IsClass(c.callerObject, L"lampBlinker_C")) return sg::Verdict::Run;
    g_blinkWas = BlinkState(c.object);
    if (g_blinkWas >= 0) g_blinkLamp = c.object;
    return sg::Verdict::Run;
}

void PostBlink(const sg::Call& c) {
    if (c.object != g_blinkLamp || BlinkState(c.object) == g_blinkWas) return;
    g_blinkLamp = nullptr;
    SendAt(kCueLampBlink, c.object);   // the lamp's roll took: its blink is every peer's
}

// ---- the noisers: the host's three about one player ----

// The living players here.
std::vector<uint8_t> NoiserPlayers() {
    std::vector<uint8_t> slots;
    auto& reg = coop::players::Registry::Get();
    if (reg.SlotAlive(0)) slots.push_back(0);
    for (uint8_t s = 1; s < N::kMaxPeers; ++s)
        if (coop::RemotePlayer* const rp = reg.Puppet(s); rp && rp->valid() && rp->GetActor() && reg.SlotAlive(s)) slots.push_back(s);
    return slots;
}

sg::Verdict PreNoiserBegin(const sg::Call& c) {
    if (!Live(N::Role::Host)) return sg::Verdict::Run;
    const uint64_t now = ::GetTickCount64();
    if (g_noiserPickAt == 0 || now - g_noiserPickAt > kNoiserPickMs) {
        std::vector<uint8_t> slots = NoiserPlayers();
        if (slots.empty()) slots.push_back(0);   // nobody alive: the host
        g_noiserSlot = slots[static_cast<size_t>(now / 7u) % slots.size()];
        g_noiserPickAt = now;
    }
    const bool served = g_noiserSlot == 0 || SP::Serve(c.object, g_noiserSlot, SP::kPlayerPawn | SP::kPlayerCamera);
    UE_LOGI("shared_scare: HOST a noiser walks about slot %u (served=%d)", static_cast<unsigned>(g_noiserSlot), served ? 1 : 0);
    return sg::Verdict::Run;
}

sg::Verdict PreNoiserTimer(const sg::Call& c) {
    if (Live(N::Role::Client) && !g_applying && IsMirror(c.object)) return sg::Verdict::Cancel;
    return sg::Verdict::Run;
}

void PostNoiserTimer(const sg::Call& c) {
    if (Live(N::Role::Host)) SendAt(kCueNoiserSound, c.object);
}

// A mirror's own sight test, end and failed walk are the host's to run.
sg::Verdict PreMirrorOnly(const sg::Call& c) {
    return Live(N::Role::Client) && IsMirror(c.object) ? sg::Verdict::Cancel : sg::Verdict::Run;
}

// ---- the puddle: the host's, chasing the player nearest its birth ----

sg::Verdict PrePuddleArrive(const sg::Call& c) {
    if (!Live(N::Role::Host)) return sg::Verdict::Run;
    void* const target = ReadObj(c.object, L"target");
    const int slot = target ? SlotOfPuppet(target) : -1;
    ue_wrap::FVector a{}, b{};
    if (slot < 1 || !E::TryGetActorLocation(c.object, a) || !E::TryGetActorLocation(target, b) ||
        Dist2(a, b) > kCatchCm * kCatchCm)
        return sg::Verdict::Run;
    Send(*Live(N::Role::Host), kCuePuddleSink, b, slot);
    E::DestroyActor(c.object);
    UE_LOGI("shared_scare: HOST the puddle caught slot %d -- it sinks there, the host's ends", slot);
    return sg::Verdict::Cancel;
}

// The client's own puddle, born as a mirror: a client's game bears no creature of its own (coop/world/shared_births).
void* MakePuddle(const ue_wrap::FVector& at) {
    const CR::Resolved r = CR::ResolveClass(L"puddle_C", CR::AnyFamily(), CR::Load::Immediate);
    if (r.state != CR::ClassState::Found || !r.cls) return nullptr;
    const coop::prop_echo_suppress::ScopedMirrorSpawn scope;   // the birth rule lets a mirror through
    void* const a = E::BeginDeferredSpawn(r.cls, at, ue_wrap::FRotator{});
    return a && E::FinishDeferredSpawn(a, at, ue_wrap::FRotator{}) ? a : nullptr;
}

}  // namespace

bool Active() {
    static const bool off = coop::config::ResolveFlag(coop::config_registry::rows::shared_scares_off);
    return !off;
}

void Install(N::Session* session) {
    g_session.store(session, std::memory_order_release);
    if (g_watched || !Active()) return;
    g_watched = sg::WatchName(kRowDiss, kTDiss, &PreDiss, nullptr) &&
                sg::WatchName(kRowFlick, kTFlick, &PreFlick, nullptr) &&
                sg::WatchName(kRowFlickTick, kTFlickTick, &PreClientTick, nullptr) &&
                sg::WatchName(kRowBlink, kTBlink, &PreBlink, &PostBlink) &&
                sg::WatchName(kRowBlinkCeiling, kTBlinkCeiling, &PreBlink, &PostBlink) &&
                sg::WatchName(kRowBlinkTick, kTBlinkTick, &PreClientTick, nullptr) &&
                sg::WatchName(kRowNoiserBegin, kTNoiserBegin, &PreNoiserBegin, nullptr) &&
                sg::WatchName(kRowNoiserTimer, kTNoiserTimer, &PreNoiserTimer, &PostNoiserTimer) &&
                sg::WatchName(kRowNoiserSeen, kTNoiserSeen, &PreMirrorOnly, nullptr) &&
                sg::WatchName(kRowNoiserDespawn, kTNoiserDespawn, &PreMirrorOnly, nullptr) &&
                sg::WatchName(kRowNoiserFail, kTNoiserFail, &PreMirrorOnly, nullptr) &&
                sg::WatchName(kRowPuddleArrive, kTPuddleArrive, &PrePuddleArrive, nullptr) &&
                sg::WatchName(kRowPuddleMove, kTPuddleMove, &PreMirrorOnly, nullptr) &&
                sg::WatchName(kRowPuddleDespawn, kTPuddleDespawn, &PreMirrorOnly, nullptr);
    if (g_watched) UE_LOGI("shared_scare: the Duende, the puddle, the flicker, the lamps and the noisers are watched");
    else UE_LOGE("shared_scare: the gate took not every watch -- some scares stay each player's own");
}

bool OnCue(const N::EventCuePayload& p) {
    if (p.cueId < kCueDuendeFade || p.cueId > kCuePuddleSink) return false;
    if (!Active() || !Live(N::Role::Client) || !std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return true;
    const ue_wrap::FVector at{p.x, p.y, p.z};
    ++g_applied;
    bool ok = false;
    switch (p.cueId) {
        case kCueDuendeFade:
            ok = FadeDuende(Nearest(L"shitDuende_C", at, kDuendeMatchCm));
            UE_LOGI("shared_scare: CLIENT the Duende fades here (ok=%d)", ok ? 1 : 0);
            break;
        case kCueFlicker: {
            void* roots[256];
            const int32_t n = ue_wrap::world_instances::Find(L"trigger_lightRoot_C", roots, 256);
            int ran = 0;
            for (int32_t i = 0; i < n; ++i) ran += RunPlain(roots[i], L"flick") ? 1 : 0;
            UE_LOGI("shared_scare: CLIENT the host's low-power flicker -- %d light roots flick", ran);
            break;
        }
        case kCueLampBlink: {
            void* lamp = Nearest(L"ceilingLamp_C", at, kLampMatchCm);
            if (!lamp) lamp = Nearest(L"lampPost_C", at, kLampMatchCm);
            ue_wrap::ParamFrame f(lamp ? R::FindDispatchFunctionCached(R::ClassOf(lamp), L"blink") : nullptr);
            g_applying = true;
            ok = f.valid() && f.Set<float>(L"weight", 1.f) && ue_wrap::Call(lamp, f);
            g_applying = false;
            break;
        }
        case kCueNoiserSound: {
            void* const n = Nearest(L"noiser_C", at, kNoiserMatchCm);
            g_applying = true;
            ok = n && RunPlain(n, L"Timer");
            g_applying = false;
            break;
        }
        case kCuePuddleSink: {
            void* const me = coop::players::Registry::Get().Local();
            ue_wrap::FVector put = at;
            if (me) E::TryGetActorLocation(me, put);
            ok = MakePuddle(put) != nullptr;
            UE_LOGI("shared_scare: CLIENT the host's puddle caught this player -- one rises at its feet (ok=%d)", ok ? 1 : 0);
            break;
        }
        default: break;
    }
    return true;
}

void OnHostPuddle(void* puddle, float x, float y, float z) {
    if (!Active() || !Live(N::Role::Host) || !puddle) return;
    const bool served = SP::ServeNearest(puddle, ue_wrap::FVector{x, y, z},
                                         SP::kPlayerCharacter | SP::kPlayerPawn | SP::kPlayerCamera);
    UE_LOGI("shared_scare: HOST a green-fire puddle -- it chases the player nearest its birth (served=%d)", served ? 1 : 0);
}

void OnDuendeAsk(uint8_t slot, float x, float y, float z) {
    if (!Active() || !Live(N::Role::Host)) return;
    void* const d = Nearest(L"shitDuende_C", ue_wrap::FVector{x, y, z}, kDuendeMatchCm);
    bool gone = false;
    if (d && ReadBool(d, L"afdsfdgdgd", gone) && !gone) {
        WriteBool(d, L"afdsfdgdgd", true);
        RunPlain(d, L"diss");   // its watch tells every peer
    }
    UE_LOGI("shared_scare: HOST slot %u saw the Duende -- the host's fades (found=%d)", slot, d ? 1 : 0);
}

void OnDisconnect() {
    g_session.store(nullptr, std::memory_order_release);
    g_noiserPickAt = 0;
    g_blinkLamp = nullptr;
}

uint32_t DevSent() { return g_sent; }
uint32_t DevApplied() { return g_applied; }

uint64_t DevTargets() {
    uint64_t mask = 0;
    for (const uint8_t s : NoiserPlayers()) mask |= uint64_t{1} << s;
    return mask;
}

}  // namespace coop::shared_scare_sync
