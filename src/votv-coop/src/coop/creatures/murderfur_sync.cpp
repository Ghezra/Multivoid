// coop/creatures/murderfur_sync.cpp -- see coop/creatures/murderfur_sync.h.
//
// 0.9.0n murderKerfuroDig_C: its begin play, after a 60 s delay, loops attemptDigout every 600 s, which calls digOut;
// mainPlayer_C's dig and prop_rake_C call digOut on the dig they hit. digOut adds one to `step`, plays its sound and
// enables its tick; the tick moves `pivot` to points[step + 1], and once there with step 7 or more mints murderKerfur_C
// and a static `dirthole` prop and destroys itself. kerfusPossessor_C mints a dig on the navmesh ring 200 m out, its
// rotation from the ground's normal (yaw 90 on flat ground).

#include "coop/creatures/murderfur_sync.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/element/death_seam.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"
#include "coop/world/anomaly_ask.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/class_resolve.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_pawn.h"
#include "ue_wrap/facts/function_row.h"

#include <atomic>
#include <cmath>
#include <cstdint>
#include <unordered_map>

namespace coop::murderfur_sync {
namespace {

namespace N  = coop::net;
namespace R  = ue_wrap::reflection;
namespace E  = ue_wrap::engine;
namespace CR = ue_wrap::class_resolve;
namespace sg = ue_wrap::script_gate;

UE_FACT_FN(kRowBegin, "murderfur_sync", L"murderKerfuroDig_C", L"ReceiveBeginPlay", Declared);
UE_FACT_FN(kRowDigOut, "murderfur_sync", L"murderKerfuroDig_C", L"digOut", Declared);
constexpr int kTagBegin = 0x4D464250;   // 'MFBP'
constexpr int kTagDig = 0x4D46444F;     // 'MFDO'

constexpr int kLastStep = 7;            // the step whose tick mints the murderfur
constexpr float kSameCm = 100.f;        // a born cue's dig already stands here
constexpr float kMatchCm = 300.f;       // a cue names the copy within this of its place
constexpr float kReachCm = 600.f;       // a client's dig: its body within this of the dig

std::atomic<N::Session*> g_session{nullptr};
bool g_watched = false, g_endWatched = false;
bool g_applying = false;                // CLIENT: our own digOut on a copy runs
struct Known {
    int32_t idx;
    ue_wrap::FVector at;
};
std::unordered_map<void*, Known> g_digs;   // HOST: each dig's place, for its end
std::unordered_map<void*, int32_t> g_made; // CLIENT: the copies a born cue made here, by their index
void* g_lastBorn = nullptr;                 // CLIENT: the copy the last born cue named, for the turn behind it
int32_t g_lastBornIdx = -1;
uint32_t g_sent = 0, g_applied = 0, g_asks = 0;

N::Session* Live(N::Role role) {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    return s && s->running() && s->connected() && s->role() == role ? s : nullptr;
}

float D2(const ue_wrap::FVector& a, const ue_wrap::FVector& b) {
    return (a.X - b.X) * (a.X - b.X) + (a.Y - b.Y) * (a.Y - b.Y) + (a.Z - b.Z) * (a.Z - b.Z);
}

bool IsDig(void* o) {
    return o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") &&
           R::NameEquals(R::NameOf(R::ClassOf(o)), kDigClass);
}

int Step(void* dig) {
    const int32_t off = dig ? R::FindPropertyOffset(R::ClassOf(dig), L"step") : -1;
    return off >= 0 ? *reinterpret_cast<int32_t*>(static_cast<uint8_t*>(dig) + off) : -1;
}

void* DigNear(const ue_wrap::FVector& at, float cm) {
    void* best = nullptr;
    float bestD = cm * cm;
    for (void* o : ue_wrap::object_index::InstancesOf(kDigClass)) {
        ue_wrap::FVector p{};
        if (!IsDig(o) || !E::TryGetActorLocation(o, p)) continue;
        const float d = D2(p, at);
        if (d < bestD) {
            bestD = d;
            best = o;
        }
    }
    return best;
}

bool RunDigOut(void* dig) {
    ue_wrap::ParamFrame pf(R::FindDispatchFunction(R::ClassOf(dig), L"digOut", nullptr));
    return pf.valid() && ue_wrap::Call(dig, pf);
}

void Send(N::Session& s, uint32_t cue, const ue_wrap::FVector& at) {
    N::EventCuePayload p{};
    p.cueId = cue;
    p.x = at.X;
    p.y = at.Y;
    p.z = at.Z;
    const bool ok = s.SendReliable(N::ReliableKind::EventCue, &p, sizeof(p));
    ++g_sent;
    UE_LOGI("murderfur: HOST the dig at (%.0f, %.0f, %.0f) %s -- sent (ok=%d)", at.X, at.Y, at.Z,
            cue == kCueBorn ? "stands" : cue == kCueStep ? "rose a step" : "ended", ok ? 1 : 0);
}

// HOST: a dig's turn (the possessor turns it to the ground's normal), sent behind its birth: the client sets it on the
// copy that birth named. `slot` -1: to every client.
void SendTilt(N::Session& s, void* dig, int slot) {
    ue_wrap::FRotator r{};
    if (!E::TryGetActorRotation(dig, r)) return;
    N::EventCuePayload p{};
    p.cueId = kCueTilt;
    p.x = r.Pitch;
    p.y = r.Yaw;
    p.z = r.Roll;
    if (slot < 0) s.SendReliable(N::ReliableKind::EventCue, &p, sizeof(p));
    else s.SendReliableToSlot(slot, N::ReliableKind::EventCue, &p, sizeof(p));
}

void Remember(void* dig) {
    ue_wrap::FVector at{};
    if (IsDig(dig) && E::TryGetActorLocation(dig, at)) g_digs[dig] = Known{R::InternalIndexOf(dig), at};
}

// HOST: a dig began play: its place is kept and, with a client here, sent.
void OnBeginPost(const sg::Call& c) {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    if (c.tag != kTagBegin || !s || !s->running() || s->role() != N::Role::Host || !IsDig(c.object)) return;
    Remember(c.object);
    const auto it = g_digs.find(c.object);
    if (N::Session* const h = Live(N::Role::Host); h && it != g_digs.end()) {
        Send(*h, kCueBorn, it->second.at);
        SendTilt(*h, c.object, -1);
    }
}

// CLIENT: a dig of this player's hand or rake is the host's; only our own replay of the host's step runs here.
sg::Verdict OnDigPre(const sg::Call& c) {
    if (c.tag != kTagDig || g_applying || !Live(N::Role::Client) || !IsDig(c.object)) return sg::Verdict::Run;
    ue_wrap::FVector at{};
    if (E::TryGetActorLocation(c.object, at)) {
        const bool sent = coop::anomaly_ask::Send(N::kAnomalyAskMurderfurDig, at.X, at.Y, at.Z);
        ++g_asks;
        UE_LOGI("murderfur: CLIENT this player dug the dig at (%.0f, %.0f, %.0f) -- asked of the host (sent=%d)", at.X, at.Y,
                at.Z, sent ? 1 : 0);
    }
    return sg::Verdict::Cancel;
}

// HOST: a dig rose a step: every client's copy rises.
void OnDigPost(const sg::Call& c) {
    N::Session* const s = Live(N::Role::Host);
    if (c.tag != kTagDig || !s || !IsDig(c.object)) return;
    Remember(c.object);
    const auto it = g_digs.find(c.object);
    if (it != g_digs.end()) Send(*s, kCueStep, it->second.at);
    UE_LOGI("murderfur: HOST the dig is at step %d", Step(c.object));
}

// HOST: a dig ended (its murderfur is out, or a console delete): every client's copy ends.
void OnDigEnd(const coop::element::death_seam::ActorEnd& end) {
    const auto it = g_digs.find(end.actor);
    if (it == g_digs.end() || it->second.idx != end.actorIndex) return;
    const ue_wrap::FVector at = it->second.at;
    g_digs.erase(it);
    N::Session* const s = Live(N::Role::Host);
    if (s && !end.streamedOut) Send(*s, kCueGone, at);
}

}  // namespace

bool Active() {
    static const bool off = coop::config::ResolveFlag(coop::config_registry::rows::entity_gaps_off);
    return !off;
}

void Install(N::Session* session) {
    g_session.store(session, std::memory_order_release);
    if (!g_watched && Active()) {
        g_watched = sg::WatchName(kRowBegin, kTagBegin, nullptr, &OnBeginPost) &&
                    sg::WatchName(kRowDigOut, kTagDig, &OnDigPre, &OnDigPost);
        if (g_watched) UE_LOGI("murderfur: the dig's birth and steps are watched");
        else UE_LOGE("murderfur: the gate took no watch on the dig's birth or steps");
    }
}

void Tick() {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    if (!s || !s->running() || !Active()) return;
    if (!g_endWatched && s->role() == N::Role::Host)
        g_endWatched = coop::element::death_seam::SubscribeClass(kDigClass, &OnDigEnd);
}

bool OnCue(const N::EventCuePayload& p) {
    if (p.cueId != kCueBorn && p.cueId != kCueStep && p.cueId != kCueGone && p.cueId != kCueCatchUp && p.cueId != kCueTilt)
        return false;
    if (!Active() || !std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return true;
    if (p.cueId == kCueTilt) {
        const bool ok = g_lastBorn && R::IsLiveByIndex(g_lastBorn, g_lastBornIdx) &&
                        E::SetActorRotation(g_lastBorn, ue_wrap::FRotator{p.x, p.y, p.z});
        UE_LOGI("murderfur: CLIENT the host's dig turned (%.0f, %.0f, %.0f) -- its copy here too (ok=%d)", p.x, p.y, p.z, ok ? 1 : 0);
        return true;
    }
    const ue_wrap::FVector at{p.x, p.y, p.z};
    if (p.cueId == kCueBorn) {
        if (void* const have = DigNear(at, kSameCm)) {   // the joiner's save, or the cue twice
            g_lastBorn = have;
            g_lastBornIdx = R::InternalIndexOf(have);
            return true;
        }
        const CR::Resolved r = CR::ResolveClass(kDigClass, CR::AnyFamily(), CR::Load::Immediate);
        void* const a = r.state == CR::ClassState::Found && r.cls ? E::BeginDeferredSpawn(r.cls, at, ue_wrap::FRotator{0.f, 90.f, 0.f})
                                                                  : nullptr;
        const bool ok = a && E::FinishDeferredSpawn(a, at, ue_wrap::FRotator{0.f, 90.f, 0.f});
        if (ok) {
            g_made[a] = R::InternalIndexOf(a);
            g_lastBorn = a;
            g_lastBornIdx = R::InternalIndexOf(a);
        }
        ++g_applied;
        UE_LOGI("murderfur: CLIENT the host's dig stands at (%.0f, %.0f, %.0f) -- a copy made here (ok=%d)", at.X, at.Y,
                at.Z, ok ? 1 : 0);
        return true;
    }
    void* const dig = DigNear(at, kMatchCm);
    if (!dig) {
        UE_LOGW("murderfur: CLIENT cue %u for a dig at (%.0f, %.0f, %.0f) -- no copy here", p.cueId, at.X, at.Y, at.Z);
        return true;
    }
    if (p.cueId == kCueCatchUp) {
        // A joiner's catch-up raises only a copy a born cue made: a save-loaded copy already stands at its saved step.
        const auto m = g_made.find(dig);
        if (m == g_made.end() || m->second != R::InternalIndexOf(dig)) return true;
    }
    ++g_applied;
    if (p.cueId == kCueGone) {
        E::DestroyActor(dig);
        UE_LOGI("murderfur: CLIENT the host's dig ended -- its copy here ended");
        return true;
    }
    const int step = Step(dig);
    if (step + 1 >= kLastStep) {
        UE_LOGI("murderfur: CLIENT the host's dig rose its last step -- the copy here waits for its end (step %d)", step);
        return true;
    }
    g_applying = true;
    const bool ran = RunDigOut(dig);
    g_applying = false;
    UE_LOGI("murderfur: CLIENT the host's dig rose a step -- the copy here to step %d (ran=%d)", Step(dig), ran ? 1 : 0);
    return true;
}

void OnDigAsk(uint8_t slot, float x, float y, float z) {
    if (!Active() || !Live(N::Role::Host)) return;
    const ue_wrap::FVector at{x, y, z};
    coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(slot);
    void* const body = rp ? rp->GetActor() : nullptr;
    ue_wrap::FVector bodyAt{};
    if (!body || !E::TryGetActorLocation(body, bodyAt) || D2(bodyAt, at) > kReachCm * kReachCm) {
        UE_LOGW("murderfur: slot %u's dig at (%.0f, %.0f, %.0f) refused: its body is not within %.0f m", slot, x, y, z,
                kReachCm / 100.f);
        return;
    }
    void* const dig = DigNear(at, kMatchCm);
    const bool ran = dig && RunDigOut(dig);
    UE_LOGI("murderfur: slot %u dug the dig at (%.0f, %.0f, %.0f) -- the host's digOut ran=%d", slot, x, y, z, ran ? 1 : 0);
}

void OnPeerWorldReady(int slot) {
    N::Session* const s = Live(N::Role::Host);
    if (!s || !Active() || slot < 1 || slot >= static_cast<int>(N::kMaxPeers)) return;
    for (void* o : ue_wrap::object_index::InstancesOf(kDigClass)) {
        ue_wrap::FVector at{};
        if (!IsDig(o) || !E::TryGetActorLocation(o, at)) continue;
        N::EventCuePayload p{};
        p.cueId = kCueBorn;
        p.x = at.X;
        p.y = at.Y;
        p.z = at.Z;
        bool ok = s->SendReliableToSlot(slot, N::ReliableKind::EventCue, &p, sizeof(p));
        SendTilt(*s, o, slot);
        const int steps = Step(o);
        p.cueId = kCueCatchUp;
        for (int i = 0; i < steps && i + 1 < kLastStep; ++i)
            ok = s->SendReliableToSlot(slot, N::ReliableKind::EventCue, &p, sizeof(p)) && ok;
        UE_LOGI("murderfur: HOST slot %d's world is ready -- the dig at (%.0f, %.0f, %.0f), step %d, sent to it (ok=%d)", slot,
                at.X, at.Y, at.Z, steps, ok ? 1 : 0);
    }
}

void OnDisconnect() {
    g_session.store(nullptr, std::memory_order_release);
    g_digs.clear();
    g_made.clear();
    g_lastBorn = nullptr;
    g_lastBornIdx = -1;
    g_applying = false;
}

uint32_t DevSent() { return g_sent; }
uint32_t DevApplied() { return g_applied; }
uint32_t DevAsks() { return g_asks; }

}  // namespace coop::murderfur_sync
