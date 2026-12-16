// coop/creatures/hound_sync.cpp -- see coop/creatures/hound_sync.h.
//
// 0.9.0n fossilhound_C addDamage: a dead hound (`deth`) returns; else the damage is added to `accdmg` and, after a
// Delay(0), taken from `health` (at or below 0 the hound dies, drops its crystals and is destroyed), `accdmg` cleared
// and PlaySoundAtLocation(impact_rock_Cue, the hound's place, volume 1, pitch 1.5, att_default) played. Its BeginPlay
// sets falling and SetActorHiddenInGame(true); OnLanded, unless `digout`, mints a susDirtHole_C at the hit, shows the
// hound and sets `digout`.

#include "coop/creatures/hound_sync.h"

#include "coop/config/config.h"

#include <algorithm>
#include "coop/config/config_registry.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "ue_wrap/actors/fossilhound.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/facts/function_row.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <vector>

namespace coop::hound_sync {
namespace {

namespace N  = coop::net;
namespace R  = ue_wrap::reflection;
namespace E  = ue_wrap::engine;
namespace sg = ue_wrap::script_gate;

UE_FACT_FN(kRowAddDamage, "hound_sync", L"fossilhound_C", L"addDamage", Declared);
constexpr int kTagAddDamage = 0x48444D47;   // 'HDMG'
UE_FACT_FN(kRowLanded, "hound_sync", L"fossilhound_C", L"OnLanded", Declared);
constexpr int kTagLanded = 0x48444C44;      // 'HDLD'
constexpr float kMatchCm = 500.f;           // a cue's place names the hound standing within this of it
constexpr uint64_t kHeldMs = 10000;

std::atomic<N::Session*> g_session{nullptr};
bool g_watched = false;
bool g_liveSaid = false;
uint32_t g_sent = 0, g_played = 0;
bool g_landWatched = false;
struct Told {
    void* hound;
    int32_t idx;
};
std::vector<Told> g_told;                   // HOST: hounds whose dig-out was sent
std::vector<void*> g_hidden;                // CLIENT: mirrors hidden until their dig-out
struct Held {
    ue_wrap::FVector at;
    uint64_t ms;
};
std::vector<Held> g_held;                   // CLIENT: dig-outs that came before their mirror
uint32_t g_outsSent = 0, g_outsShown = 0, g_hiddenCount = 0;

uint64_t NowMs() {
    return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());
}

bool IsHound(void* o) { return o && R::IsLive(o) && R::NameEquals(R::NameOf(R::ClassOf(o)), L"fossilhound_C"); }

int DigOut(void* hound) {
    int32_t off = -1;
    uint8_t mask = 0;
    if (!R::FindBoolProperty(R::ClassOf(hound), L"digout", off, mask) || off < 0) return -1;
    return (static_cast<const uint8_t*>(hound)[off] & mask) ? 1 : 0;
}

bool OutPayload(void* hound, N::EventCuePayload& p) {
    ue_wrap::FVector at{};
    if (!E::TryGetActorLocation(hound, at)) return false;
    p = N::EventCuePayload{};
    p.cueId = kCueHoundOut;
    p.x = at.X;
    p.y = at.Y;
    p.z = at.Z;
    return true;
}

// HOST: a hound's landing; its first, the dig-out, goes to every client.
void OnLandedPost(const sg::Call& c) {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    if (c.tag != kTagLanded || !s || !s->connected() || s->role() != N::Role::Host || !IsHound(c.object) ||
        DigOut(c.object) != 1)
        return;
    for (const Told& t : g_told)
        if (t.hound == c.object && R::IsLiveByIndex(t.hound, t.idx)) return;
    g_told.erase(std::remove_if(g_told.begin(), g_told.end(), [](const Told& t) { return !R::IsLiveByIndex(t.hound, t.idx); }),
                 g_told.end());
    g_told.push_back(Told{c.object, R::InternalIndexOf(c.object)});
    N::EventCuePayload p;
    if (!OutPayload(c.object, p)) return;
    const bool sent = s->SendReliable(N::ReliableKind::EventCue, &p, sizeof(p));
    ++g_outsSent;
    UE_LOGI("hound_sync: the host's hound dug out at (%.0f, %.0f, %.0f) -- sent (ok=%d, #%u)", p.x, p.y, p.z, sent ? 1 : 0,
            g_outsSent);
}

bool Show(void* hound) {
    for (size_t i = 0; i < g_hidden.size(); ++i)
        if (g_hidden[i] == hound) {
            g_hidden.erase(g_hidden.begin() + static_cast<std::ptrdiff_t>(i));
            break;
        }
    return E::SetActorHiddenInGame(hound, false);
}

}  // namespace

bool DigActive() {
    static const bool off = coop::config::ResolveFlag(coop::config_registry::rows::hound_dig_off);
    return !off;
}

namespace {

bool Off() {
    // [dev] hound_feedback_off, the creature hit drill's fossilhound red arm.
    static const bool s = coop::config::ResolveFlag(coop::config_registry::rows::hound_feedback_off);
    return s;
}

int DeadFlag(void* hound) {
    int32_t off = -1;
    uint8_t mask = 0;
    if (!R::FindBoolProperty(R::ClassOf(hound), L"deth", off, mask) || off < 0) return -1;
    return (static_cast<const uint8_t*>(hound)[off] & mask) ? 1 : 0;
}

// HOST: a live hound's hit; its place goes to every client.
sg::Verdict OnAddDamagePre(const sg::Call& c) {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    if (!s || !s->connected() || s->role() != N::Role::Host || !c.object || DeadFlag(c.object) == 1)
        return sg::Verdict::Run;
    ue_wrap::FVector at{};
    if (!E::TryGetActorLocation(c.object, at)) return sg::Verdict::Run;
    N::EventCuePayload p{};
    p.cueId = kCueHoundHit;
    p.x = at.X;
    p.y = at.Y;
    p.z = at.Z;
    const bool sent = s->SendReliable(N::ReliableKind::EventCue, &p, sizeof(p));
    if (++g_sent <= 5 || (g_sent % 100) == 0)
        UE_LOGI("hound_sync: the host's hound hit at (%.0f, %.0f, %.0f) sent (ok=%d, #%u)", at.X, at.Y, at.Z, sent ? 1 : 0,
                g_sent);
    return sg::Verdict::Run;
}

}  // namespace

void Install(N::Session* session) {
    g_session.store(session, std::memory_order_release);
    if (!g_landWatched && DigActive() && (g_landWatched = sg::WatchName(kRowLanded, kTagLanded, nullptr, &OnLandedPost)))
        UE_LOGI("hound_sync: fossilhound_C's landing is watched (a hound's dig-out crosses)");
    if (!g_watched && !Off() && !(g_watched = sg::WatchName(kRowAddDamage, kTagAddDamage, &OnAddDamagePre, nullptr)))
        UE_LOGE("hound_sync: the gate took no watch on a hound's addDamage");
}

void Tick() {
    if (Off() || !g_watched) return;
    if (!g_liveSaid) {
        sg::ResolvePendingNames();
        if (sg::NameWatchLive(kRowAddDamage, kTagAddDamage)) {
            g_liveSaid = true;
            UE_LOGI("hound_sync: fossilhound_C's addDamage is watched (a hound's hit sound crosses)");
        }
    }
}

bool OnCue(const N::EventCuePayload& p) {
    if (p.cueId == kCueHoundOut) {
        if (!DigActive()) return true;
        const ue_wrap::FVector at{p.x, p.y, p.z};
        void* best = nullptr;
        float bestD = kMatchCm * kMatchCm;
        for (void* h : g_hidden) {
            ue_wrap::FVector q{};
            if (!h || !R::IsLive(h) || !E::TryGetActorLocation(h, q)) continue;
            const float d = (q.X - at.X) * (q.X - at.X) + (q.Y - at.Y) * (q.Y - at.Y) + (q.Z - at.Z) * (q.Z - at.Z);
            if (d < bestD) {
                bestD = d;
                best = h;
            }
        }
        if (!best) {
            g_held.push_back(Held{at, NowMs()});
            UE_LOGI("hound_sync: the host's hound dug out at (%.0f, %.0f, %.0f) before its copy here -- held", p.x, p.y, p.z);
            return true;
        }
        ++g_outsShown;
        UE_LOGI("hound_sync: the host's hound dug out -- its copy here shown (ok=%d)", Show(best) ? 1 : 0);
        return true;
    }
    if (p.cueId != kCueHoundHit) return false;
    if (Off()) return true;
    void* const me = coop::players::Registry::Get().Local();
    const bool played = me && ue_wrap::fossilhound::PlayHitSound(me, ue_wrap::FVector{p.x, p.y, p.z});
    if (++g_played <= 5 || (g_played % 100) == 0 || !played)
        UE_LOGI("hound_sync: the host's hound hit sound played here (ok=%d, #%u)", played ? 1 : 0, g_played);
    return true;
}

void OnMirrorBorn(void* hound) {
    if (!DigActive() || !IsHound(hound)) return;
    ue_wrap::FVector q{};
    if (!E::TryGetActorLocation(hound, q)) return;
    const uint64_t now = NowMs();
    for (size_t i = 0; i < g_held.size();) {
        const Held& h = g_held[i];
        const float d = (q.X - h.at.X) * (q.X - h.at.X) + (q.Y - h.at.Y) * (q.Y - h.at.Y) + (q.Z - h.at.Z) * (q.Z - h.at.Z);
        if (d <= kMatchCm * kMatchCm) {
            g_held.erase(g_held.begin() + static_cast<std::ptrdiff_t>(i));
            ++g_outsShown;
            UE_LOGI("hound_sync: a hound's copy was born out of the ground already -- shown");
            return;
        }
        if (now - h.ms > kHeldMs) g_held.erase(g_held.begin() + static_cast<std::ptrdiff_t>(i));
        else ++i;
    }
    if (E::SetActorHiddenInGame(hound, true)) {
        g_hidden.push_back(hound);
        ++g_hiddenCount;
    }
}

void OnPeerWorldReady(int slot) {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    if (!DigActive() || !s || s->role() != N::Role::Host || slot < 1 || slot >= static_cast<int>(N::kMaxPeers)) return;
    size_t sent = 0;
    for (void* h : R::FindObjectsByClass(L"fossilhound_C")) {
        N::EventCuePayload p;
        if (!IsHound(h) || R::NameStartsWith(R::NameOf(h), L"Default__") || DigOut(h) != 1 || !OutPayload(h, p)) continue;
        if (s->SendReliableToSlot(slot, N::ReliableKind::EventCue, &p, sizeof(p))) ++sent;
    }
    if (sent) UE_LOGI("hound_sync: HOST slot %d's world is ready -- %zu hound dig-out(s) sent to it", slot, sent);
}

uint32_t DevOutsSent() { return g_outsSent; }
uint32_t DevOutsShown() { return g_outsShown; }
uint32_t DevHidden() { return g_hiddenCount; }

void OnDisconnect() {
    g_session.store(nullptr, std::memory_order_release);
    g_told.clear();
    g_hidden.clear();
    g_held.clear();
}

}  // namespace coop::hound_sync
