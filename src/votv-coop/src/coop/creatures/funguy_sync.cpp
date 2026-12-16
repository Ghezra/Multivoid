// coop/creatures/funguy_sync.cpp -- see coop/creatures/funguy_sync.h.
//
// 0.9.0n. npc_funguy_C's BeginPlay attaches its mesh to `springarm`, arms tryAwake (30 s, once: a 10 % roll for `awake`)
// and despawn (240 s, looped). `awake` sets `awoken`, clears the anim's `inground`, plays the "jump" montage, and its
// landing digs a dirthole_C and mints mushroom spawners. setVoice picks idle, alert or panic by `voicemode` and plays it on
// `funguyVoice`; the voice's finish runs it again after up to 5 s.

#include "coop/creatures/funguy_sync.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "ue_wrap/actors/funguy.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/facts/function_row.h"

#include <atomic>
#include <cmath>
#include <cstdint>

namespace coop::funguy_sync {
namespace {

namespace N  = coop::net;
namespace R  = ue_wrap::reflection;
namespace E  = ue_wrap::engine;
namespace sg = ue_wrap::script_gate;
namespace FG = ue_wrap::funguy;

UE_FACT_FN(kRowAwake, "funguy_sync", L"npc_funguy_C", L"awake", Declared);
UE_FACT_FN(kRowVoice, "funguy_sync", L"npc_funguy_C", L"setVoice", Declared);
UE_FACT_FN(kRowPunch, "funguy_sync", L"mainPlayer_C", L"punch", Declared);
constexpr int kTagAwake = 0x46554157;   // 'FUAW'
constexpr int kTagVoice = 0x4655564F;   // 'FUVO'
constexpr int kTagPunch = 0x46555055;   // 'FUPU'

constexpr float kMatchCm = 500.f;       // a cue's place names the Duende standing within this of it

std::atomic<N::Session*> g_session{nullptr};
bool g_awakeWatched = false;
bool g_voiceWatched = false;
bool g_punchWatched = false;
uint32_t g_wakesSent = 0, g_voicesSent = 0, g_wakesShown = 0, g_voicesShown = 0, g_punches = 0;

N::Session* HostLive() {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    return s && s->running() && s->connected() && s->role() == N::Role::Host ? s : nullptr;
}

bool IsFunguy(void* o) { return o && R::IsLive(o) && R::NameEquals(R::NameOf(R::ClassOf(o)), kFunguyClass); }

void Send(N::Session& s, uint32_t cue, void* funguy) {
    ue_wrap::FVector at{};
    if (!E::TryGetActorLocation(funguy, at)) return;
    N::EventCuePayload p{};
    p.cueId = cue;
    p.x = at.X;
    p.y = at.Y;
    p.z = at.Z;
    s.SendReliable(N::ReliableKind::EventCue, &p, sizeof(p));
}

// HOST: the Duende woke.
sg::Verdict OnAwakePre(const sg::Call& c) {
    N::Session* const s = HostLive();
    if (c.tag != kTagAwake || !s || !IsFunguy(c.object)) return sg::Verdict::Run;
    Send(*s, kCueAwake, c.object);
    ++g_wakesSent;
    UE_LOGI("funguy: the host's Duende woke -- sent (#%u)", g_wakesSent);
    return sg::Verdict::Run;
}

// HOST: the Duende plays a voice, its mode set by the caller.
sg::Verdict OnVoicePre(const sg::Call& c) {
    N::Session* const s = HostLive();
    if (c.tag != kTagVoice || !s || !IsFunguy(c.object)) return sg::Verdict::Run;
    const int mode = FG::VoiceMode(c.object);
    if (mode < 0 || mode > 2) return sg::Verdict::Run;
    Send(*s, kCueVoice + static_cast<uint32_t>(mode), c.object);
    ++g_voicesSent;
    return sg::Verdict::Run;
}

// HOST: the Duende's knockout punches a client's body (delivered to that client by coop/creatures/creature_hit): counted.
sg::Verdict OnPunchPre(const sg::Call& c) {
    if (c.tag == kTagPunch && HostLive() && IsFunguy(c.callerObject) && coop::players::Registry::Get().IsPuppet(c.object)) {
        ++g_punches;
        UE_LOGI("funguy: the host's Duende knocked a client's body (#%u)", g_punches);
    }
    return sg::Verdict::Run;
}

// CLIENT: the Duende standing nearest `at`, within kMatchCm.
void* FunguyAt(const ue_wrap::FVector& at) {
    void* best = nullptr;
    float bestD = kMatchCm * kMatchCm;
    for (void* f : R::FindObjectsByClass(kFunguyClass)) {
        ue_wrap::FVector p{};
        if (!f || !R::IsLive(f) || R::NameStartsWith(R::NameOf(f), L"Default__") || !E::TryGetActorLocation(f, p)) continue;
        const float d = (p.X - at.X) * (p.X - at.X) + (p.Y - at.Y) * (p.Y - at.Y) + (p.Z - at.Z) * (p.Z - at.Z);
        if (d < bestD) {
            bestD = d;
            best = f;
        }
    }
    return best;
}

}  // namespace

bool Active() {
    static const bool off = coop::config::ResolveFlag(coop::config_registry::rows::funguy_park_off);
    return !off;
}

void Install(N::Session* session) {
    g_session.store(session, std::memory_order_release);
    if (!Active()) return;
    if (!g_awakeWatched && (g_awakeWatched = sg::WatchName(kRowAwake, kTagAwake, &OnAwakePre, nullptr)))
        UE_LOGI("funguy: the Duende's wake is watched");
    if (!g_voiceWatched && (g_voiceWatched = sg::WatchName(kRowVoice, kTagVoice, &OnVoicePre, nullptr)))
        UE_LOGI("funguy: the Duende's voice is watched");
    if (!g_punchWatched && (g_punchWatched = sg::WatchName(kRowPunch, kTagPunch, &OnPunchPre, nullptr)))
        UE_LOGI("funguy: the Duende's knockout is watched");
    if (!g_awakeWatched || !g_voiceWatched || !g_punchWatched)
        UE_LOGE("funguy: the gate took no watch on the Duende's wake, voice or knockout");
}

void Tick() {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    if (!s || !s->running() || !Active()) return;
}

bool OnCue(const N::EventCuePayload& p) {
    if (p.cueId != kCueAwake && (p.cueId < kCueVoice || p.cueId > kCueVoice + 2u)) return false;
    if (!Active() || !std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return true;
    void* const f = FunguyAt(ue_wrap::FVector{p.x, p.y, p.z});
    if (!f) {
        UE_LOGW("funguy: the host's Duende %s at (%.0f, %.0f, %.0f) and none stands there here",
                p.cueId == kCueAwake ? "woke" : "spoke", p.x, p.y, p.z);
        return true;
    }
    if (p.cueId == kCueAwake) {
        const bool ok = FG::SetAwake(f);
        ++g_wakesShown;
        UE_LOGI("funguy: the host's Duende woke -- its copy here out of the ground (ok=%d)", ok ? 1 : 0);
        return true;
    }
    if (FG::PlayVoice(f, static_cast<int>(p.cueId - kCueVoice))) ++g_voicesShown;
    return true;
}

void OnDisconnect() { g_session.store(nullptr, std::memory_order_release); }

uint32_t DevWakesSent() { return g_wakesSent; }
uint32_t DevVoicesSent() { return g_voicesSent; }
uint32_t DevWakesShown() { return g_wakesShown; }
uint32_t DevVoicesShown() { return g_voicesShown; }
uint32_t DevPunches() { return g_punches; }

}  // namespace coop::funguy_sync
