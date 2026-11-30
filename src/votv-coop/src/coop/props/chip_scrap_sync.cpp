// coop/props/chip_scrap_sync.cpp -- see coop/props/chip_scrap_sync.h.
//
// 0.9.0n. actorChipPile_C::turnIntoScrap picks a scrap row by its `chipType` (a food, a prop by name, or a ball),
// mints it at the pile, K2_DestroyActor's the pile and plays shovelDig_Cue in 2D. mainPlayer_C's shovel notify `dig`
// calls it on the actorChipPile_C its trace hit; prop_rake_C calls it too.
//
// The rake's own `clean` notify (its swing montage's) does something first: a sphere of 10 at its trace's hit takes the
// nearest grime_fallenLeaves_C, spawns a prop_garbageClump_leaves_C 10 above it, plays leavesRustle there and destroys
// the leaf; only with no leaf there does it scoop a pile (prop_rake dump, the onNotifyBegin entry). On a client the grime
// lane holds the leaf's destroy and the clump is a prop no other player gets, so the leaf stood on every machine and a clump
// lay on the raker's alone. CLIENT: the notify's body runs, the grime judge says which leaf's destroy it held, the clump the
// body made is taken away here and the sweep is asked of the host (ChipScrapAsk with kChipScrapLeavesId and the leaf's
// place). HOST: it judges the sender (a rake in its hand, its body within reach) and runs the sweep on its own leaf: the
// clump crosses as a prop and the leaf's end as the grime lane's.

#include "coop/props/chip_scrap_sync.h"

#include "coop/element/element.h"
#include "coop/element/registry.h"
#include "coop/interactables/grime_judge.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/player/hand_item.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"

#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/core/types.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_pawn.h"
#include "ue_wrap/facts/function_row.h"
#include "ue_wrap/world/world_instances.h"

#include <windows.h>

#include <atomic>
#include <vector>
#include <cmath>
#include <cstdint>

namespace coop::chip_scrap_sync {
namespace {

namespace N  = coop::net;
namespace R  = ue_wrap::reflection;
namespace sg = ue_wrap::script_gate;
namespace E  = ue_wrap::engine;
namespace EL = coop::element;

UE_FACT_FN(kRowTurnIntoScrap, "chip_scrap_sync", L"actorChipPile_C", L"turnIntoScrap", Declared);
// The rake's swing notify: its name is the montage proxy's bound event, as the prop_rake dump gives it.
UE_FACT_FN(kRowRakeNotify, "chip_scrap_sync", L"prop_rake_C", L"OnNotifyBegin_0F7346AF4815D1B767E7E1B865F06C02", Declared);

constexpr const wchar_t* kPileClass = L"actorChipPile_C";
constexpr int kTag = 0x43485053;          // 'CHPS'
constexpr float kReachCm = 600.f;         // the sender's body to the pile (a shovel's trace is 2 m; a body lags)
constexpr float kPlaceCm = 150.f;         // the asked place to a pile with no element
constexpr uint64_t kGapMs = 250;          // four asks a second per sender
constexpr int kCap = 512;
constexpr int kRakeTag = 0x524B4C46;      // 'RKLF'
constexpr const wchar_t* kLeafClass = L"grime_fallenLeaves_C";
constexpr const wchar_t* kClumpClass = L"prop_garbageClump_leaves_C";
constexpr const wchar_t* kRakeClass = L"prop_rake_C";
constexpr float kClumpRiseCm = 30.f;      // the clump is spawned this far above the leaf: the game's 10 is above its trace's
                                          // hit, and a clump 10 above the floor-level decal can drop through the floor
constexpr float kLeafPlaceCm = 50.f;      // the asked place to the host's leaf: a decal's place is the same on every peer

std::atomic<N::Session*> g_session{nullptr};
bool g_watched = false;
bool g_rakeWatched = false;
std::vector<void*> g_clumpsBefore;   // CLIENT: the clumps standing as a sweep began
uint64_t g_lastAt[N::kMaxPeers] = {};
void* g_piles[kCap];

bool IsClient() {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    return s && s->role() == N::Role::Client;
}

// A trash pile: actorChipPile_C or a class under it (the leaves a rake's sweep piles, erie's, wet concrete's).
constexpr const wchar_t* kPileClasses[] = {L"actorChipPile_C", L"actorChipPile_leaves_C", L"actorChipPile_erie_C",
                                           L"actorChipPile_wetConcrete_C"};
bool IsPile(void* obj) {
    if (!obj || !R::IsLive(obj)) return false;
    int hops = 0;
    for (void* cls = R::ClassOf(obj); cls && hops < 6; cls = R::SuperStructOf(cls), ++hops)
        if (R::NameEquals(R::NameOf(cls), kPileClass)) return true;
    return false;
}

float Dist2(const ue_wrap::FVector& a, const ue_wrap::FVector& b) {
    const float dx = a.X - b.X, dy = a.Y - b.Y, dz = a.Z - b.Z;
    return dx * dx + dy * dy + dz * dz;
}

// CLIENT: the scoop is the host's to run.
sg::Verdict OnScrapPre(const sg::Call& call) {
    if (call.tag != kTag || !IsClient() || !call.object) return sg::Verdict::Run;
    N::Session* const s = g_session.load(std::memory_order_acquire);
    N::ChipScrapAskPayload p{};
    p.elementId = static_cast<uint32_t>(EL::Registry::Get().EidForActor(call.object));
    ue_wrap::FVector at{};
    E::TryGetActorLocation(call.object, at);
    p.x = at.X;
    p.y = at.Y;
    p.z = at.Z;
    const bool sent = s && s->connected() && s->SendReliableToSlot(0, N::ReliableKind::ChipScrapAsk, &p, sizeof(p));
    UE_LOGI("chip_scrap: this client scooped the trash pile eid=%u at (%.0f,%.0f,%.0f) -- asked of the host (sent=%d)",
            p.elementId, at.X, at.Y, at.Z, sent ? 1 : 0);
    return sg::Verdict::Cancel;
}

// CLIENT: the rake's sweep. The PRE opens the grime judge's window and notes the clumps already standing; the POST asks the
// host for the sweep of a leaf the body raked and takes away the clump the body spawned here.
sg::Verdict OnRakePre(const sg::Call& call) {
    if (call.tag != kRakeTag || !IsClient() || !call.object) return sg::Verdict::Run;
    // The object walk, not the instance index: a clump the sweep's body spawns is not indexed yet at its post.
    g_clumpsBefore = R::FindObjectsByClass(kClumpClass);
    coop::grime_judge::OpenRake();
    return sg::Verdict::Run;
}

void OnRakePost(const sg::Call& call) {
    if (call.tag != kRakeTag || !IsClient()) return;
    void* const leaf = coop::grime_judge::CloseRake();
    if (!leaf || !R::IsLive(leaf) || !R::NameEquals(R::NameOf(R::ClassOf(leaf)), kLeafClass)) return;
    ue_wrap::FVector at{};
    E::TryGetActorLocation(leaf, at);
    int taken = 0;
    for (void* c : R::FindObjectsByClass(kClumpClass)) {
        if (!c || !R::IsLive(c) || R::NameStartsWith(R::NameOf(c), L"Default__")) continue;
        bool old = false;
        for (void* b : g_clumpsBefore) old = old || b == c;
        if (!old && E::DestroyActor(c)) ++taken;
    }
    g_clumpsBefore.clear();
    N::Session* const s = g_session.load(std::memory_order_acquire);
    N::ChipScrapAskPayload p{};
    p.elementId = N::kChipScrapLeavesId;
    p.x = at.X;
    p.y = at.Y;
    p.z = at.Z;
    const bool sent = s && s->connected() && s->SendReliableToSlot(0, N::ReliableKind::ChipScrapAsk, &p, sizeof(p));
    UE_LOGI("chip_scrap: this client raked the fallen leaves at (%.0f,%.0f,%.0f) -- its own clump taken away (%d), asked of "
            "the host (sent=%d)", at.X, at.Y, at.Z, taken, sent ? 1 : 0);
}

// HOST: a client's sweep of fallen leaves, run as the rake runs it on the leaf at the asked place.
void OnLeavesAsk(uint8_t slot, const N::ChipScrapAskPayload& p) {
    const ue_wrap::FVector at{p.x, p.y, p.z};
    void* leaf = nullptr;
    float bestD = kLeafPlaceCm * kLeafPlaceCm;
    for (void* o : R::FindObjectsByClass(kLeafClass)) {
        ue_wrap::FVector q{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
        const float d = Dist2(q, at);
        if (d < bestD) {
            bestD = d;
            leaf = o;
        }
    }
    if (!leaf) {
        UE_LOGW("chip_scrap: slot %u's sweep at (%.0f,%.0f,%.0f) refused: no fallen leaves here", slot, at.X, at.Y, at.Z);
        return;
    }
    if (!coop::hand_item::HeldClassIsA(slot, kRakeClass)) {
        UE_LOGW("chip_scrap: slot %u's sweep refused: no rake in its hand", slot);
        return;
    }
    coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(slot);
    void* const body = rp ? rp->actor() : nullptr;
    ue_wrap::FVector bodyAt{}, leafAt{};
    if (!body || !E::TryGetActorLocation(body, bodyAt) || !E::TryGetActorLocation(leaf, leafAt) ||
        Dist2(bodyAt, leafAt) > kReachCm * kReachCm) {
        UE_LOGW("chip_scrap: slot %u's sweep refused: its body is not within %.0f m of the leaves", slot, kReachCm / 100.f);
        return;
    }
    void* const cls = R::FindClass(kClumpClass);
    void* const clump = cls ? E::SpawnActor(cls, ue_wrap::FVector{leafAt.X, leafAt.Y, leafAt.Z + kClumpRiseCm}) : nullptr;
    const bool gone = E::DestroyActor(leaf);
    UE_LOGI("chip_scrap: slot %u raked the fallen leaves at (%.0f,%.0f,%.0f) -- the host's clump %s, the leaves %s", slot,
            leafAt.X, leafAt.Y, leafAt.Z, clump ? "made" : "NOT made", gone ? "ended" : "NOT ended");
}

// HOST: the pile the ask names: its element when it is a live pile, else the pile nearest the place.
void* Resolve(const N::ChipScrapAskPayload& p) {
    if (p.elementId != 0) {
        void* const a = EL::LiveActorOfType(static_cast<EL::ElementId>(p.elementId), EL::ElementType::Prop);
        if (IsPile(a)) return a;
    }
    const ue_wrap::FVector at{p.x, p.y, p.z};
    void* best = nullptr;
    float bestD = kPlaceCm * kPlaceCm;
    for (const wchar_t* cls : kPileClasses) {   // Find takes the exact class alone
        const int n = ue_wrap::world_instances::Find(cls, g_piles, kCap);
        for (int k = 0; k < n; ++k) {
            ue_wrap::FVector q{};
            if (!IsPile(g_piles[k]) || !E::TryGetActorLocation(g_piles[k], q)) continue;
            const float d = Dist2(q, at);
            if (d < bestD) {
                bestD = d;
                best = g_piles[k];
            }
        }
    }
    return best;
}

}  // namespace

void Install(N::Session* session) { g_session.store(session, std::memory_order_release); }

void Tick() {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    if (!s || !s->running()) return;
    if (!g_watched && (g_watched = sg::WatchName(kRowTurnIntoScrap, kTag, &OnScrapPre, nullptr)))
        UE_LOGI("chip_scrap: a trash pile's scoop (turnIntoScrap) is watched");
    if (!g_rakeWatched && (g_rakeWatched = sg::WatchName(kRowRakeNotify, kRakeTag, &OnRakePre, &OnRakePost)))
        UE_LOGI("chip_scrap: a rake's sweep of fallen leaves (its clean notify) is watched");
}

void OnAsk(uint8_t slot, const N::ChipScrapAskPayload& p) {
    if (slot < 1 || slot >= N::kMaxPeers) return;
    if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) {
        UE_LOGW("chip_scrap: slot %u's scoop refused: a place that is not a number", slot);
        return;
    }
    const uint64_t now = ::GetTickCount64();
    if (now - g_lastAt[slot] < kGapMs) {
        UE_LOGW("chip_scrap: slot %u's scoop refused: within %llu ms of its last", slot,
                static_cast<unsigned long long>(kGapMs));
        return;
    }
    g_lastAt[slot] = now;
    if (p.elementId == N::kChipScrapLeavesId) {
        OnLeavesAsk(slot, p);
        return;
    }
    void* const pile = Resolve(p);
    if (!pile) {
        UE_LOGW("chip_scrap: slot %u's scoop of eid=%u refused: no trash pile here", slot, p.elementId);
        return;
    }
    coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(slot);
    void* const body = rp ? rp->actor() : nullptr;
    ue_wrap::FVector bodyAt{}, pileAt{};
    if (!body || !E::TryGetActorLocation(body, bodyAt) || !E::TryGetActorLocation(pile, pileAt) ||
        Dist2(bodyAt, pileAt) > kReachCm * kReachCm) {
        UE_LOGW("chip_scrap: slot %u's scoop of eid=%u refused: its body is not within %.0f m of the pile", slot,
                p.elementId, kReachCm / 100.f);
        return;
    }
    ue_wrap::ParamFrame pf(R::FindDispatchFunction(R::ClassOf(pile), L"turnIntoScrap", nullptr));
    const bool ran = pf.valid() && ue_wrap::Call(pile, pf);
    UE_LOGI("chip_scrap: slot %u scooped the trash pile eid=%u -- the host's turnIntoScrap ran=%d", slot, p.elementId,
            ran ? 1 : 0);
}

void OnDisconnect() {
    for (uint64_t& t : g_lastAt) t = 0;
    g_session.store(nullptr, std::memory_order_release);
}

}  // namespace coop::chip_scrap_sync
