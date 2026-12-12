// coop/creatures/furfur_haunt.cpp -- see coop/creatures/furfur_haunt.h.

#include "coop/creatures/furfur_haunt.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/creatures/furfur_sight.h"
#include "coop/creatures/served_player.h"
#include "coop/element/registry.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"
#include "coop/world/world_actor_sync.h"

#include "ue_wrap/actors/furfur.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/facts/function_row.h"

#include <atomic>
#include <chrono>
#include <random>
#include <unordered_map>
#include <vector>

UE_FACT_FN(kRowAppearWendussy, "furfur_haunt", L"wendussy_C", L"appear", Declared);
UE_FACT_FN(kRowMoveWendussy, "furfur_haunt", L"wendussy_C", L"move", Declared);

namespace coop::furfur_haunt {
namespace {

namespace N = coop::net;
namespace F = ue_wrap::furfur;
namespace R = ue_wrap::reflection;
namespace SG = ue_wrap::script_gate;
namespace SP = coop::served_player;

constexpr int kTagAppear = 0x46480001;  // 'FH' 1
constexpr int kTagMove = 0x46480002;    // 'FH' 2
constexpr long long kTickMs = 250;
constexpr long long kScanMs = 2000;
constexpr long long kFadeAgainMs = 3000;  // CLIENT: a vanishing told after its own sighting faded it

std::atomic<N::Session*> g_session{nullptr};
DevCounts g_dev;

// HOST: each Furfur's player.
struct Haunt {
    uint8_t slot = 0;
    bool skull = false;
    bool wasShown = false;
    bool forced = false;
    int applied = -1;  // the slot the host's view was last set for
    bool toldUnserved = false;
};
std::unordered_map<void*, Haunt> g_haunts;
std::vector<void*> g_known;
long long g_nextTickMs = 0, g_nextScanMs = 0;

// CLIENT: the host's showing is running this copy's `appear`; when each copy last faded.
bool g_appearing = false;
std::unordered_map<void*, long long> g_fadedMs;

std::mt19937& Rng() {
    static std::mt19937 rng{std::random_device{}()};
    return rng;
}

bool Off() {
    static const bool off = coop::config::ResolveFlag(coop::config_registry::rows::furfur_haunt_off);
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

// A player's body here: the host's own, or a posed puppet. Null when absent.
void* BodyOf(uint8_t slot) {
    if (slot == 0) return coop::players::Registry::Get().Local();
    coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(slot);
    return rp && rp->valid() && rp->HasPose() ? rp->GetActor() : nullptr;
}

uint8_t NearestSlot(const ue_wrap::FVector& at) {
    uint8_t best = 0;
    float bd = 3.4e38f;
    for (uint8_t s = 0; s < N::kMaxPeers; ++s) {
        ue_wrap::FVector b{};
        void* const body = BodyOf(s);
        if (!body || !ue_wrap::engine::TryGetActorLocation(body, b)) continue;
        const float d = (b.X - at.X) * (b.X - at.X) + (b.Y - at.Y) * (b.Y - at.Y) + (b.Z - at.Z) * (b.Z - at.Z);
        if (d < bd) {
            bd = d;
            best = s;
        }
    }
    return best;
}

uint8_t RandomSlot() {
    uint8_t have[N::kMaxPeers];
    int n = 0;
    for (uint8_t s = 0; s < N::kMaxPeers; ++s)
        if (BodyOf(s)) have[n++] = s;
    if (n == 0) return 0;
    return have[std::uniform_int_distribution<int>(0, n - 1)(Rng())];
}

// HOST: the Furfur's camera reads answer its player, and the host's screen shows it only when it haunts the host.
void Apply(void* f, Haunt& h) {
    if (SP::ServedSlot(f) != h.slot) {
        if (h.slot == 0) SP::Unserve(f);
        else if (!SP::Serve(f, h.slot, SP::kPlayerCamera) && !h.toldUnserved) {  // asked again next tick
            h.toldUnserved = true;
            UE_LOGW("furfur_haunt: the Furfur %p's camera reads are not served yet -- it reads the host's", f);
        }
    }
    if (h.applied != h.slot && F::SetSeenHere(f, h.slot == 0)) h.applied = h.slot;
}

void Choose(void* f, Haunt& h, const char* why) {
    ue_wrap::FVector at{};
    ue_wrap::engine::TryGetActorLocation(f, at);
    const uint8_t was = h.slot;
    h.slot = h.skull ? NearestSlot(at) : RandomSlot();
    Apply(f, h);
    UE_LOGI("furfur_haunt: the %s Furfur %p haunts %s%u (%s; was %u)", h.skull ? "skull's" : "natural", f,
            h.slot ? "slot " : "the host ", h.slot, why, was);
}

void SendState(void* f, uint8_t slot, bool shown) {
    N::Session* const s = Live(N::Role::Host);
    if (!s || slot == 0) return;
    const unsigned int eid = coop::world_actor_sync::HostEnrollExSpawn(f);
    if (!eid) {
        UE_LOGW("furfur_haunt: the Furfur %p has no world-actor id -- slot %u is not told it %s", f, slot,
                shown ? "shows" : "vanishes");
        return;
    }
    N::FurfurStatePayload p{};
    p.eid = eid;
    p.shown = shown ? 1 : 0;
    ue_wrap::FVector at{};
    ue_wrap::FRotator rot{};
    ue_wrap::engine::TryGetActorLocation(f, at);
    ue_wrap::engine::TryGetActorRotation(f, rot);
    p.x = at.X;
    p.y = at.Y;
    p.z = at.Z;
    p.yaw = rot.Yaw;
    if (s->SendReliableToSlot(slot, N::ReliableKind::FurfurState, &p, sizeof(p))) ++(shown ? g_dev.showsSent : g_dev.hidesSent);
}

SG::Verdict OnMovePre(const SG::Call&) {
    // CLIENT: a copy never places itself; the host's showing places it.
    if (Live(N::Role::Client) && !Off()) return SG::Verdict::Cancel;
    if (Live(N::Role::Host)) ++g_dev.moves;
    return SG::Verdict::Run;
}

SG::Verdict OnAppearPre(const SG::Call&) {
    if (!Live(N::Role::Client) || Off()) return SG::Verdict::Run;
    return g_appearing ? SG::Verdict::Run : SG::Verdict::Cancel;
}

void OnAppearPost(const SG::Call& call) {
    if (!Live(N::Role::Host) || Off() || !F::IsFurfur(call.object)) return;
    auto it = g_haunts.find(call.object);
    if (it == g_haunts.end() || it->second.slot == 0) return;
    F::SetSeenHere(call.object, false);  // its appear woke its audio and radar point
    SendState(call.object, it->second.slot, true);
}

std::atomic<bool> g_watched{false};

}  // namespace

void Install(N::Session* session) {
    g_session.store(session, std::memory_order_release);
    if (g_watched.exchange(true, std::memory_order_acq_rel)) return;
    if (!SG::WatchName(kRowAppearWendussy, kTagAppear, &OnAppearPre, &OnAppearPost))
        UE_LOGE("furfur_haunt: the watch on wendussy_C::appear did not register -- a Furfur shows to every player");
    if (!SG::WatchName(kRowMoveWendussy, kTagMove, &OnMovePre, nullptr))
        UE_LOGE("furfur_haunt: the watch on wendussy_C::move did not register -- a client's copies haunt it alone");
}

void Tick() {
    if (!Live(N::Role::Host) || Off()) return;
    const long long now = NowMs();
    if (now < g_nextTickMs) return;
    g_nextTickMs = now + kTickMs;
    if (now >= g_nextScanMs) {
        g_nextScanMs = now + kScanMs;
        g_known.clear();
        void* const base = ue_wrap::object_index::IsSeeded() ? ue_wrap::object_index::ClassByName(L"wendussy_C") : nullptr;
        if (base)
            ue_wrap::object_index::ForEachInstanceOfKind(
                base, [](void*, void* o, int32_t) { g_known.push_back(o); }, nullptr);
    }
    for (void* f : g_known) {
        if (!f || !R::IsLive(f) || R::NameStartsWith(R::NameOf(f), L"Default__") || !F::IsFurfur(f)) continue;
        auto [it, fresh] = g_haunts.emplace(f, Haunt{});
        Haunt& h = it->second;
        if (fresh) {
            coop::world_actor_sync::HostEnrollExSpawn(f);  // the level's own Furfur too: the haunted client needs a copy
            h.skull = F::IsSkullBorn(f);
            Choose(f, h, "first met");
            h.wasShown = !F::IsHidden(f);
            continue;
        }
        const bool shown = !F::IsHidden(f);
        if (h.slot != 0 && !BodyOf(h.slot)) Choose(f, h, "its player is gone");
        else if (h.wasShown && !shown && !h.skull && !h.forced) Choose(f, h, "it hid");
        else Apply(f, h);
        h.wasShown = shown;
    }
    for (auto it = g_haunts.begin(); it != g_haunts.end();) {
        if (!R::IsLive(it->first) || !F::IsFurfur(it->first)) it = g_haunts.erase(it);
        else ++it;
    }
}

void OnHostDisappear(void* furfur) {
    if (!Live(N::Role::Host) || Off()) return;
    auto it = g_haunts.find(furfur);
    if (it != g_haunts.end() && it->second.slot != 0) SendState(furfur, it->second.slot, false);
}

void OnState(const N::FurfurStatePayload& p) {
    if (Off()) return;
    void* const f = coop::element::LiveActorOfType(p.eid, coop::element::ElementType::WorldActor);
    if (!f || !F::IsFurfur(f)) {
        UE_LOGW("furfur_haunt: the host's Furfur eid=%u has no copy here -- its %s is not seen", p.eid,
                p.shown ? "showing" : "vanishing");
        return;
    }
    const long long now = NowMs();
    if (p.shown) {
        g_appearing = true;
        const bool ran = F::AppearAt(f, ue_wrap::FVector{p.x, p.y, p.z}, p.yaw);
        g_appearing = false;
        if (ran) ++g_dev.shown;
        g_fadedMs.erase(f);
        UE_LOGI("furfur_haunt: the Furfur eid=%u that haunts this player shows at %.0f %.0f %.0f (ran %d)", p.eid, p.x,
                p.y, p.z, ran ? 1 : 0);
        return;
    }
    auto fd = g_fadedMs.find(f);
    if (F::IsHidden(f) || (fd != g_fadedMs.end() && now - fd->second < kFadeAgainMs)) return;
    ue_wrap::FVector at{};
    if (F::WasSeen(f) && ue_wrap::engine::TryGetActorLocation(f, at)) coop::furfur_sight::NoteSeen(at.X, at.Y, at.Z);
    if (F::Fade(f)) ++g_dev.faded;
    g_fadedMs[f] = now;
    UE_LOGI("furfur_haunt: the Furfur eid=%u that haunts this player vanishes", p.eid);
}

void NoteFaded(void* copy) { g_fadedMs[copy] = NowMs(); }

uint8_t HauntedSlot(void* furfur) {
    auto it = g_haunts.find(furfur);
    return it == g_haunts.end() ? 0 : it->second.slot;
}

void DevHaunt(void* furfur, uint8_t slot) {
    Haunt& h = g_haunts[furfur];
    h.slot = slot;
    h.forced = true;
    h.wasShown = !F::IsHidden(furfur);
    Apply(furfur, h);
    UE_LOGI("furfur_haunt: [dev] the Furfur %p haunts slot %u", furfur, slot);
}

DevCounts DevRead() { return g_dev; }

void OnDisconnect() {
    g_haunts.clear();
    g_known.clear();
    g_fadedMs.clear();
    g_appearing = false;
    g_nextTickMs = g_nextScanMs = 0;
}

}  // namespace coop::furfur_haunt
