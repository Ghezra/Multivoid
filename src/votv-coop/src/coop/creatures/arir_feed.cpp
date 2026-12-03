// coop/creatures/arir_feed.cpp -- see coop/creatures/arir_feed.h.

#include "coop/creatures/arir_feed.h"

#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/player/hand_item.h"
#include "coop/player/hand_spend.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"

#include "ue_wrap/actors/inventory.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_mainplayer.h"
#include "ue_wrap/facts/function_row.h"

#include <atomic>
#include <string>

namespace coop::arir_feed {
namespace {

namespace N  = coop::net;
namespace R  = ue_wrap::reflection;
namespace E  = ue_wrap::engine;
namespace sg = ue_wrap::script_gate;

UE_FACT_FN(kRowPickup, "arir_feed", L"npc_arirFollower_C", L"pickup", Declared);
UE_FACT_FN(kRowForceDrop, "arir_feed", L"mainPlayer_C", L"forceDrop", Declared);
constexpr int kPickupTag = 0x41524650;     // 'ARFP'
constexpr int kForceDropTag = 0x41524644;  // 'ARFD'
constexpr const wchar_t* kFollowerClass = L"npc_arirFollower_C";
constexpr const wchar_t* kFoodBase = L"prop_food_C";
constexpr float kFoodRiseCm = 50.f;   // the food is spawned this far above the puppet's centre, in its hands' reach

std::atomic<N::Session*> g_session{nullptr};
bool g_pickupWatched = false, g_dropWatched = false;
uint32_t g_refusedPickups = 0, g_refusedDrops = 0;

bool IsClient() {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    return s && s->connected() && s->role() == N::Role::Client;
}

// CLIENT: a follower copy's pickup takes what its own player's forceDrop left; the host's follower is the one that eats.
sg::Verdict OnPickupPre(const sg::Call& c) {
    if (c.tag != kPickupTag || !IsClient() || c.fromOurCode) return sg::Verdict::Run;
    if (++g_refusedPickups <= 3) UE_LOGI("arir_feed: this client's follower copy's pickup refused -- the host's eats");
    return sg::Verdict::Cancel;
}

// A puppet's forceDrop would drop this machine's own hand (its body reads the save slot's hold); a follower copy's
// forceDrop of this client's player would rob it on its own.
sg::Verdict OnForceDropPre(const sg::Call& c) {
    if (c.tag != kForceDropTag || !c.object) return sg::Verdict::Run;
    coop::players::Registry& reg = coop::players::Registry::Get();
    const bool puppet = reg.IsPuppet(c.object);
    const bool robbed = !puppet && IsClient() && reg.IsLocal(c.object) && IsFollower(c.callerObject);
    if (!puppet && !robbed) return sg::Verdict::Run;
    if (++g_refusedDrops <= 3)
        UE_LOGI("arir_feed: forceDrop refused on %s", puppet ? "a peer's puppet" : "this player, by a follower copy");
    return sg::Verdict::Cancel;
}

}  // namespace

void Install(N::Session* session) { g_session.store(session, std::memory_order_release); }

void Tick() {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    if (!s || !s->running() || (g_pickupWatched && g_dropWatched)) return;
    if (!g_pickupWatched && (g_pickupWatched = sg::WatchName(kRowPickup, kPickupTag, &OnPickupPre, nullptr)))
        UE_LOGI("arir_feed: the hunting Ariral's pickup is watched");
    if (!g_dropWatched && (g_dropWatched = sg::WatchName(kRowForceDrop, kForceDropTag, &OnForceDropPre, nullptr)))
        UE_LOGI("arir_feed: a player's forceDrop is watched");
}

void OnDisconnect() { g_session.store(nullptr, std::memory_order_release); }

bool IsFollower(void* actor) {
    if (!actor || !R::IsLive(actor)) return false;
    int hops = 0;
    for (void* cls = R::ClassOf(actor); cls && hops < 6; cls = R::SuperStructOf(cls), ++hops)
        if (R::ToString(R::NameOf(cls)) == kFollowerClass) return true;
    return false;
}

bool HostFeed(void* follower, uint8_t slot) {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    if (!s || !s->connected() || s->role() != N::Role::Host || !IsFollower(follower)) return false;
    if (!coop::hand_item::HeldClassIsA(slot, kFoodBase)) return false;
    const std::wstring held = coop::hand_item::HeldClass(slot);
    // One use a held food: the hand lane's hold of it pays for one feed.
    bool unread = false;
    if (!coop::hand_spend::SpendA(slot, kFoodBase, [](const std::wstring&, uint32_t& uses) { uses = 1; return true; }, unread)) {
        UE_LOGI("arir_feed: slot %u's %ls has no hold left to give -- the follower's punch goes on", slot, held.c_str());
        return false;
    }
    coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(slot);
    void* const body = rp ? rp->actor() : nullptr;
    ue_wrap::FVector at{};
    if (!body || !E::TryGetActorLocation(body, at)) return false;
    at.Z += kFoodRiseCm;
    void* cls = ue_wrap::object_index::ClassByName(held.c_str());
    if (!cls) cls = R::FindClass(held.c_str());
    void* const food = cls ? E::SpawnActor(cls, at) : nullptr;
    bool ran = false, took = false, anim = false;
    if (food) {
        ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(follower), L"pickup"));
        ran = f.valid() && f.Set<void*>(L"inputpin", food) && ue_wrap::Call(follower, f);
        took = ran && f.Get<bool>(L"newparam");
        if (took) {
            ue_wrap::ParamFrame a(R::FindDispatchFunctionCached(R::ClassOf(follower), L"pickupAnimm"));
            anim = a.valid() && ue_wrap::Call(follower, a);
        }
    }
    N::EventCuePayload p{};
    p.cueId = kCueArirAte;
    p.x = at.X;
    p.y = at.Y;
    p.z = at.Z;
    const bool sent = s->SendReliableToSlot(slot, N::ReliableKind::EventCue, &p, sizeof(p));
    UE_LOGI("arir_feed: the follower took slot %u's %ls (spawned=%d pickup=%d took=%d anim=%d), its hand emptied (sent=%d)",
            slot, held.c_str(), food ? 1 : 0, ran ? 1 : 0, took ? 1 : 0, anim ? 1 : 0, sent ? 1 : 0);
    return true;
}

bool OnCue(const N::EventCuePayload& p) {
    if (p.cueId != kCueArirAte) return false;
    if (!IsClient()) return true;
    void* const me = coop::players::Registry::Get().Local();
    const bool emptied = me && ue_wrap::inventory::WriteHeldItem(L"None", nullptr) && E::CallMainPlayerUpdateHold(me);
    UE_LOGI("arir_feed: the host's follower ate what this player held -- its hand emptied (ok=%d)", emptied ? 1 : 0);
    return true;
}

}  // namespace coop::arir_feed
