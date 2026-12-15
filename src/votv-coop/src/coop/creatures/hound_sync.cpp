// coop/creatures/hound_sync.cpp -- see coop/creatures/hound_sync.h.
//
// 0.9.0n fossilhound_C addDamage: a dead hound (`deth`) returns; else the damage is added to `accdmg` and, after a
// Delay(0), taken from `health` (at or below 0 the hound dies, drops its crystals and is destroyed), `accdmg` cleared
// and PlaySoundAtLocation(impact_rock_Cue, the hound's place, volume 1, pitch 1.5, att_default) played.

#include "coop/creatures/hound_sync.h"

#include "coop/config/config.h"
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
#include <cstdint>

namespace coop::hound_sync {
namespace {

namespace N  = coop::net;
namespace R  = ue_wrap::reflection;
namespace E  = ue_wrap::engine;
namespace sg = ue_wrap::script_gate;

UE_FACT_FN(kRowAddDamage, "hound_sync", L"fossilhound_C", L"addDamage", Declared);
constexpr int kTagAddDamage = 0x48444D47;   // 'HDMG'

std::atomic<N::Session*> g_session{nullptr};
bool g_watched = false;
bool g_liveSaid = false;
uint32_t g_sent = 0, g_played = 0;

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

void Install(N::Session* session) { g_session.store(session, std::memory_order_release); }

void Tick() {
    if (Off()) return;
    if (!g_watched) {
        g_watched = sg::WatchName(kRowAddDamage, kTagAddDamage, &OnAddDamagePre, nullptr);
        if (!g_watched) return;
    }
    if (!g_liveSaid) {
        sg::ResolvePendingNames();
        if (sg::NameWatchLive(kRowAddDamage, kTagAddDamage)) {
            g_liveSaid = true;
            UE_LOGI("hound_sync: fossilhound_C's addDamage is watched (a hound's hit sound crosses)");
        }
    }
}

bool OnCue(const N::EventCuePayload& p) {
    if (p.cueId != kCueHoundHit) return false;
    if (Off()) return true;
    void* const me = coop::players::Registry::Get().Local();
    const bool played = me && ue_wrap::fossilhound::PlayHitSound(me, ue_wrap::FVector{p.x, p.y, p.z});
    if (++g_played <= 5 || (g_played % 100) == 0 || !played)
        UE_LOGI("hound_sync: the host's hound hit sound played here (ok=%d, #%u)", played ? 1 : 0, g_played);
    return true;
}

void OnDisconnect() { g_session.store(nullptr, std::memory_order_release); }

}  // namespace coop::hound_sync
