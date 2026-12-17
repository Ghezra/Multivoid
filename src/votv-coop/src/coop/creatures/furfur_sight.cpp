// coop/creatures/furfur_sight.cpp -- see coop/creatures/furfur_sight.h.

#include "coop/creatures/furfur_sight.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/creatures/furfur_haunt.h"
#include "coop/element/intent_authority.h"
#include "coop/net/intent_bucket.h"
#include "coop/net/net_clock.h"
#include "coop/net/protocol.h"
#include "coop/net/refusal_tally.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"

#include "ue_wrap/actors/furfur.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/facts/function_row.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <unordered_map>

UE_FACT_FN(kRowDisappearWendussy, "furfur_sight", L"wendussy_C", L"disappear", Declared);

namespace coop::furfur_sight {
namespace {

namespace N = coop::net;
namespace F = ue_wrap::furfur;
namespace SG = ue_wrap::script_gate;

constexpr int kTag = 0x46460000;           // 'FF'
constexpr float kFindCm = 1000.f;           // the sighting's place to the host's Furfur: the pose stream's lag and some
constexpr float kReachCm = 30000.f;         // the sender's body to the Furfur: it stalks from afar
constexpr float kDreamCm = 5000.f;          // processDream's sphere for a wendigoDreamer about the camera

std::atomic<N::Session*> g_session{nullptr};
DevCounts g_dev;
// HOST: a sender's sightings, ten a second with a burst of ten: a skull's ten fade in bunches.
constexpr N::IntentBudget kBudget{10.0f, 10.0f};
N::IntentBucket g_bucket[N::kMaxPeers];
N::RefusalTally g_refusals{"furfur_sight"};

// HOST: each Furfur that ran its `disappear`, and whether it has hidden since.
std::unordered_map<void*, bool> g_vanishing;
long long g_nextTickMs = 0;

// CLIENT: where this player saw the Furfur on screen, for its next dream.
bool g_dreamPending = false;
bool g_holdOwn = false;   // [dev]
bool g_inSeen = false;
ue_wrap::FVector g_dreamAt{};

bool Off() {
    static const bool off = coop::config::ResolveFlag(coop::config_registry::rows::furfur_sight_off);
    return off;
}

long long NowMs() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

N::Session* Live(N::Role role) {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    return s && s->running() && s->role() == role ? s : nullptr;
}

float Dist2(const ue_wrap::FVector& a, const ue_wrap::FVector& b) {
    return (a.X - b.X) * (a.X - b.X) + (a.Y - b.Y) * (a.Y - b.Y) + (a.Z - b.Z) * (a.Z - b.Z);
}

// CLIENT: the copy's own sighting. The body stays refused; the copy fades here and the host is told.
SG::Verdict ClientDisappear(void* copy) {
    if (Off()) return SG::Verdict::Cancel;
    ue_wrap::FVector at{};
    if (!F::IsFurfur(copy) || !ue_wrap::engine::TryGetActorLocation(copy, at)) return SG::Verdict::Cancel;
    const bool seen = F::WasSeen(copy);
    if (seen) {
        g_dreamPending = true;
        g_dreamAt = at;
    }
    const bool faded = F::Fade(copy);
    if (faded) coop::furfur_haunt::NoteFaded(copy);
    bool sent = false;
    N::Session* const s = Live(N::Role::Client);
    if (s) {
        N::FurfurSeenPayload p{at.X, at.Y, at.Z, 0};
        sent = s->SendReliable(N::ReliableKind::FurfurSeen, &p, sizeof(p));
        if (sent) ++g_dev.sent;
    }
    UE_LOGI("furfur_sight: this player saw the Furfur at %.0f %.0f %.0f (on screen %d): faded %d, host told %d", at.X,
            at.Y, at.Z, seen ? 1 : 0, faded ? 1 : 0, sent ? 1 : 0);
    return SG::Verdict::Cancel;
}

SG::Verdict OnDisappearPre(const SG::Call& call) {
    if (Live(N::Role::Client)) return ClientDisappear(call.object);
    if (!Live(N::Role::Host) || Off()) return SG::Verdict::Run;
    if (g_holdOwn && !g_inSeen) return SG::Verdict::Cancel;
    // HOST: one `disappear` a showing. Its own sight loop may still call one while it fades after a client's.
    auto [it, fresh] = g_vanishing.emplace(call.object, false);
    if (!fresh) {
        UE_LOGI("furfur_sight: a second disappear of the Furfur %p in one showing refused", call.object);
        return SG::Verdict::Cancel;
    }
    coop::furfur_haunt::OnHostDisappear(call.object);
    return SG::Verdict::Run;
}

std::atomic<bool> g_watched{false};

}  // namespace

void Install(N::Session* session) {
    g_session.store(session, std::memory_order_release);
    if (g_watched.exchange(true, std::memory_order_acq_rel)) return;
    if (!SG::WatchName(kRowDisappearWendussy, kTag, &OnDisappearPre, nullptr))
        UE_LOGE("furfur_sight: the watch on wendussy_C::disappear did not register -- a client's copy runs its bones");
}

void Tick() {
    g_refusals.Flush(N::RefusalTally::Clock::now());
    if (!Live(N::Role::Host) || g_vanishing.empty()) return;
    const long long now = NowMs();
    if (now < g_nextTickMs) return;
    g_nextTickMs = now + 500;
    for (auto it = g_vanishing.begin(); it != g_vanishing.end();) {
        void* const f = it->first;
        if (!ue_wrap::reflection::IsLive(f) || !F::IsFurfur(f)) {
            it = g_vanishing.erase(it);
            continue;
        }
        const bool hidden = F::IsHidden(f);
        if (hidden) it->second = true;
        if (it->second && !hidden) {
            it = g_vanishing.erase(it);  // shown again: its next sighting is its own
            continue;
        }
        ++it;
    }
}

void OnSeen(const N::FurfurSeenPayload& p, uint8_t senderSlot) {
    auto refuse = [&](const char* why) {
        ++g_dev.refused;
        g_refusals.Note(senderSlot, why, N::RefusalTally::Clock::now());
    };
    if (Off()) return refuse("furfur_sight_off");
    if (senderSlot < 1 || senderSlot >= N::kMaxPeers) return refuse("not a client slot");
    if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return refuse("a place out of range");
    const ue_wrap::FVector at{p.x, p.y, p.z};
    coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(senderSlot);
    void* const body = rp && rp->valid() ? rp->GetActor() : nullptr;
    ue_wrap::FVector b{};
    if (!body || !ue_wrap::engine::TryGetActorLocation(body, b)) return refuse("the sender has no body here");
    if (coop::players::Registry::Get().LifeOf(senderSlot) == coop::players::PuppetLife::Dead) return refuse("the sender is dead");
    N::Session* const sess = g_session.load(std::memory_order_acquire);
    if (!sess || !coop::element::IntentTarget::ForClientIntent(*sess, senderSlot, kReachCm).AuthorizeSegment(at, at))
        return refuse("the sender's body is too far from it");
    if (!g_bucket[senderSlot].Take(kBudget, N::NowMs())) return refuse("seen again too soon");
    // The host's own copy there vanishes as its own sighting would; a level's Furfur each machine holds apart (or one
    // away here) leaves the sighting's bones alone, dropped here so they cross.
    // A Furfur there that is already vanishing (its own sight test met the sender's view first) left its bones.
    for (const auto& [v, hid] : g_vanishing) {
        ue_wrap::FVector q{};
        if (ue_wrap::reflection::IsLive(v) && ue_wrap::engine::TryGetActorLocation(v, q) && Dist2(q, at) <= kFindCm * kFindCm) {
            UE_LOGI("furfur_sight: slot %u saw the Furfur %p that is already vanishing", senderSlot, v);
            return;
        }
    }
    void* const f = F::NearestShown(at, kFindCm);
    if (f) {
        g_inSeen = true;
        const bool ran = F::Vanish(f);
        g_inSeen = false;
        if (ran) ++g_dev.vanished;
        UE_LOGI("furfur_sight: slot %u saw the Furfur %p at %.0f %.0f %.0f -- its disappear ran %d", senderSlot, f, p.x,
                p.y, p.z, ran ? 1 : 0);
        return;
    }
    const int bones = F::DropBones(at);
    ++g_dev.boned;
    // Its totem too, out of the sender's view: its body's facing stands in for its camera's.
    const bool totem = F::DropTotem(body, at, ue_wrap::FVector{b.X, b.Y, b.Z + 60.f},
                                    ue_wrap::engine::GetActorForwardVector(body));
    if (totem) ++g_dev.totems;
    UE_LOGI("furfur_sight: slot %u saw its own Furfur at %.0f %.0f %.0f -- %d bones dropped there, a totem %d",
            senderSlot, p.x, p.y, p.z, bones, totem ? 1 : 0);
}

void* TakeDream() {
    if (!g_dreamPending || Off() || !Live(N::Role::Client)) return nullptr;
    void* const me = coop::players::Registry::Get().Local();
    ue_wrap::FVector at{};
    if (!me || !ue_wrap::engine::TryGetActorLocation(me, at) || Dist2(at, g_dreamAt) > kDreamCm * kDreamCm) {
        UE_LOGI("furfur_sight: this player is past 50 m of where it saw the Furfur -- the game picks the dream");
        return nullptr;
    }
    void* const dream = ue_wrap::reflection::FindClass(L"dream_wend_C");
    g_dreamPending = false;
    UE_LOGI("furfur_sight: this player saw the Furfur -- its nightmare is the Furfur's dream (%d)", dream ? 1 : 0);
    return dream;
}

void NoteSeen(float x, float y, float z) {
    g_dreamPending = true;
    g_dreamAt = ue_wrap::FVector{x, y, z};
}

DevCounts DevRead() { return g_dev; }

void DevHoldOwnSight(bool held) { g_holdOwn = held; }

void OnDisconnect() {
    g_vanishing.clear();
    for (N::IntentBucket& b : g_bucket) b.Reset();
    g_refusals.Clear();
    g_dreamPending = false;
    g_nextTickMs = 0;
}

}  // namespace coop::furfur_sight
