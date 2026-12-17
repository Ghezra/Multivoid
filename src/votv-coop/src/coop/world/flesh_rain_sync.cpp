// coop/world/flesh_rain_sync.cpp -- see coop/world/flesh_rain_sync.h.

#include "coop/world/flesh_rain_sync.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/creatures/served_player.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/puppet_drive.h"
#include "coop/player/remote_player.h"
#include "coop/player/slot_count.h"
#include "coop/world/sound_relay.h"
#include "coop/world/spawn_authority.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_pawn.h"
#include "ue_wrap/facts/function_row.h"
#include "ue_wrap/world/flesh_rain.h"

#include <atomic>
#include <cstdint>

namespace coop::flesh_rain_sync {
namespace {

namespace N  = coop::net;
namespace SP = coop::served_player;
namespace sg = ue_wrap::script_gate;
namespace E  = ue_wrap::engine;

UE_FACT_FN(kRowBeginPlay, "flesh_rain_sync", L"event_fleshRain_C", L"ReceiveBeginPlay", Declared);
constexpr int kTagBeginPlay = 0x464C5348;   // 'FLSH'

std::atomic<N::Session*> g_session{nullptr};
bool g_watched = false;
bool g_liveSaid = false;
// The rain this module is beginning, between its Begin and the begin play its Finish runs: that one runs as it is.
void* g_ours = nullptr;
uint32_t g_served = 0, g_played = 0, g_refused = 0;

bool Off() {
    // [dev] flesh_rain_off, the entity probe fleshrain mode's red arm.
    static const bool s = coop::config::ResolveFlag(coop::config_registry::rows::flesh_rain_off);
    return s;
}

// A rain drops its clumps within 150 m of the camera it reads: a player that near a rained-on player is under that rain.
constexpr float kRainReach = 15000.f;

bool Near(const ue_wrap::FVector& a, const ue_wrap::FVector& b) {
    return (a.X - b.X) * (a.X - b.X) + (a.Y - b.Y) * (a.Y - b.Y) < kRainReach * kRainReach;
}

// HOST: a rain for each client whose world is ready and who stands beyond the reach of every rain begun so far (the
// host's own first), its camera reads answering that client's puppet; a client within reach shares that rain.
void ServeClients(N::Session& s) {
    if (!SP::SeamsReady(SP::kPlayerCamera)) {
        UE_LOGW("flesh_rain_sync: the camera seam is not ready; the host's rain falls about the host alone");
        return;
    }
    ue_wrap::FVector covered[coop::players::kMaxPeers]{};
    int nCovered = 0;
    if (void* const me = coop::players::Registry::Get().Local(); me && E::TryGetActorLocation(me, covered[0])) nCovered = 1;
    for (int slot = 1; slot < coop::players::kMaxPeers; ++slot) {
        void* const pup = coop::puppet_drive::Puppet(slot).GetActor();
        ue_wrap::FVector at{};
        if (!s.IsSlotWorldReady(slot) || !pup || !E::TryGetActorLocation(pup, at)) continue;
        bool shared = false;
        for (int i = 0; i < nCovered && !shared; ++i) shared = Near(at, covered[i]);
        if (shared) {
            UE_LOGI("flesh_rain_sync: slot %d stands under a rain already begun; none more", slot);
            continue;
        }
        void* const rain = ue_wrap::flesh_rain::Begin();
        g_ours = rain;
        const bool begun = rain && ue_wrap::flesh_rain::Finish(rain, /*clumps=*/true);
        g_ours = nullptr;
        const bool served = begun && SP::Serve(rain, static_cast<uint8_t>(slot), SP::kPlayerCamera);
        if (begun && !served) ue_wrap::engine::DestroyActor(rain);  // unserved, it would rain about the host again
        if (served) coop::sound_relay::Mute2DFrom(rain);  // its intro's 2D sounds are that client's, not the host's
        if (served) covered[nCovered++] = at;
        ++g_served;
        UE_LOGI("flesh_rain_sync: the host's rain for slot %d began (ok=%d, #%u)", slot, served ? 1 : 0, g_served);
    }
}

sg::Verdict OnBeginPlayPre(const sg::Call& c) {
    if (!c.object || c.object == g_ours) return sg::Verdict::Run;
    if (coop::spawn_authority::IsActiveClientSession()) {
        // A rain this client's own game began: the roll is the host's.
        ue_wrap::engine::DestroyActor(c.object);
        UE_LOGI("flesh_rain_sync: this client's own flesh rain refused (#%u)", ++g_refused);
        return sg::Verdict::Cancel;
    }
    N::Session* const s = g_session.load(std::memory_order_acquire);
    if (!s || !s->connected() || s->role() != N::Role::Host) return sg::Verdict::Run;
    N::EventCuePayload p{};
    p.cueId = kCueFleshRain;
    const bool sent = s->SendReliable(N::ReliableKind::EventCue, &p, sizeof(p));
    UE_LOGI("flesh_rain_sync: the host's flesh rain began; sent (ok=%d)", sent ? 1 : 0);
    ServeClients(*s);
    return sg::Verdict::Run;
}

}  // namespace

void Install(N::Session* session) {
    g_session.store(session, std::memory_order_release);
    if (!g_watched && !Off() && !(g_watched = sg::WatchName(kRowBeginPlay, kTagBeginPlay, &OnBeginPlayPre, nullptr)))
        UE_LOGE("flesh_rain: the gate took no watch on the rain's begin play");
}

void Tick() {
    if (Off()) return;
    if (!g_watched) return;
    if (!g_liveSaid) {
        sg::ResolvePendingNames();
        if (sg::NameWatchLive(kRowBeginPlay, kTagBeginPlay)) {
            g_liveSaid = true;
            UE_LOGI("flesh_rain_sync: event_fleshRain_C's begin play is watched (the host's roll rains on every player)");
        }
    }
}

bool OnCue(const N::EventCuePayload& p) {
    if (p.cueId != kCueFleshRain) return false;
    if (Off()) return true;
    void* const rain = ue_wrap::flesh_rain::Begin();
    g_ours = rain;
    const bool played = rain && ue_wrap::flesh_rain::Finish(rain, /*clumps=*/false);
    g_ours = nullptr;
    UE_LOGI("flesh_rain_sync: the host's flesh rain plays here (ok=%d, #%u)", played ? 1 : 0, ++g_played);
    return true;
}

// HOST: a joiner whose world is ready during a rain: the intro plays there, and a rain is begun for it unless it stands
// within the reach of a player a live rain falls about (the host for an unserved rain, else the served client).
void OnPeerWorldReady(int slot) {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    static const bool gapsOff = coop::config::ResolveFlag(coop::config_registry::rows::entity_gaps_off);  // [dev] red
    if (Off() || gapsOff || !s || !s->connected() || s->role() != N::Role::Host || slot < 1 ||
        slot >= coop::players::kMaxPeers)
        return;
    ue_wrap::FVector covered[coop::players::kMaxPeers]{};
    int nCovered = 0, rains = 0;
    for (void* r : ue_wrap::reflection::FindObjectsByClass(L"event_fleshRain_C")) {
        if (!r || !ue_wrap::reflection::IsLive(r) || ue_wrap::reflection::NameStartsWith(ue_wrap::reflection::NameOf(r), L"Default__"))
            continue;
        ++rains;
        const uint8_t served = SP::ServedSlot(r);
        void* const body = served == 0 ? coop::players::Registry::Get().Local()
                                       : coop::puppet_drive::Puppet(served).GetActor();
        if (body && nCovered < coop::players::kMaxPeers && E::TryGetActorLocation(body, covered[nCovered])) ++nCovered;
    }
    if (rains == 0) return;
    N::EventCuePayload p{};
    p.cueId = kCueFleshRain;
    const bool sent = s->SendReliableToSlot(slot, N::ReliableKind::EventCue, &p, sizeof(p));
    void* const pup = coop::puppet_drive::Puppet(slot).GetActor();
    ue_wrap::FVector at{};
    bool shared = !pup || !E::TryGetActorLocation(pup, at);
    for (int i = 0; i < nCovered && !shared; ++i) shared = Near(at, covered[i]);
    bool served = false;
    if (!shared && SP::SeamsReady(SP::kPlayerCamera)) {
        void* const rain = ue_wrap::flesh_rain::Begin();
        g_ours = rain;
        const bool begun = rain && ue_wrap::flesh_rain::Finish(rain, /*clumps=*/true);
        g_ours = nullptr;
        served = begun && SP::Serve(rain, static_cast<uint8_t>(slot), SP::kPlayerCamera);
        if (begun && !served) ue_wrap::engine::DestroyActor(rain);
        if (served) coop::sound_relay::Mute2DFrom(rain);
        if (served) ++g_served;
    }
    UE_LOGI("flesh_rain_sync: slot %d's world is ready during %d rain(s) -- the intro sent (ok=%d), %s", slot, rains,
            sent ? 1 : 0, shared ? "it stands under one" : served ? "a rain begun for it" : "no rain could be begun for it");
}

void OnDisconnect() { g_session.store(nullptr, std::memory_order_release); }

uint32_t DevServed() { return g_served; }
uint32_t DevPlayed() { return g_played; }
uint32_t DevRefused() { return g_refused; }

}  // namespace coop::flesh_rain_sync
