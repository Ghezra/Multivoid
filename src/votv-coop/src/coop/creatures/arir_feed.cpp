// coop/creatures/arir_feed.cpp -- see coop/creatures/arir_feed.h.

#include "coop/creatures/arir_feed.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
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
#include <vector>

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
constexpr float kLendCm = 300.f;   // a follower this near a puppet with food in hand gets the hand lent
constexpr const wchar_t* kFollowerClass = L"npc_arirFollower_C";
constexpr const wchar_t* kFoodBase = L"prop_food_C";
constexpr float kFoodRiseCm = 50.f;   // the food is spawned this far above the puppet's centre, in its hands' reach

std::atomic<N::Session*> g_session{nullptr};
bool g_pickupWatched = false, g_dropWatched = false;
uint32_t g_refusedPickups = 0, g_refusedDrops = 0, g_takes = 0;

bool IsClient() {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    return s && s->connected() && s->role() == N::Role::Client;
}

bool IsHost() {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    return s && s->connected() && s->role() == N::Role::Host;
}

void* ObjAt(void* obj, const wchar_t* name, int32_t& off) {
    off = obj ? R::FindPropertyOffset(R::ClassOf(obj), name) : -1;
    return off >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(obj) + off) : nullptr;
}

// The slot whose puppet is `body`, or 0.
uint8_t SlotOfPuppet(void* body) {
    for (uint8_t slot = 1; slot < N::kMaxPeers; ++slot) {
        coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(slot);
        if (rp && rp->actor() == body) return slot;
    }
    return 0;
}

// HOST: the held food of slot `slot`, spent and spawned at its puppet (in its hands' reach); the owner is told to empty its
// hand. Null when the hand holds no food or its hold is spent.
void* SpendFood(uint8_t slot, std::wstring& held, ue_wrap::FVector& at) {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    if (!s || !coop::hand_item::HeldClassIsA(slot, kFoodBase)) return nullptr;
    held = coop::hand_item::HeldClass(slot);
    bool unread = false;
    if (!coop::hand_spend::SpendA(slot, kFoodBase, [](const std::wstring&, uint32_t& uses) { uses = 1; return true; }, unread)) {
        UE_LOGI("arir_feed: slot %u's %ls has no hold left to give", slot, held.c_str());
        return nullptr;
    }
    coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(slot);
    void* const body = rp ? rp->actor() : nullptr;
    if (!body || !E::TryGetActorLocation(body, at)) return nullptr;
    at.Z += kFoodRiseCm;
    void* cls = ue_wrap::object_index::ClassByName(held.c_str());
    if (!cls) cls = R::FindClass(held.c_str());
    void* const food = cls ? E::SpawnActor(cls, at) : nullptr;
    N::EventCuePayload p{};
    p.cueId = kCueArirAte;
    p.x = at.X;
    p.y = at.Y;
    p.z = at.Z;
    s->SendReliableToSlot(slot, N::ReliableKind::EventCue, &p, sizeof(p));
    return food;
}

// HOST: a client puppet whose owner holds a food, standing within kLendCm of a follower, holds that hand's display mirror
// in its holding_actor, so the follower's own mug test (IsValid(holding_actor)) takes its take branch, forceDrop then
// pickup, as in single player: its punch branch slaps and runs the follower off to a far point where it ends itself. The
// hold is put back once the food is gone or no follower is near. Tick-driven: one read of each puppet and follower a frame.
struct Lent {
    void* body = nullptr;
    int32_t off = -1;
    void* mirror = nullptr;
};
Lent g_lent[N::kMaxPeers];

// [dev] the feedstay probe's red (config_registry_rows_dev.inc): no hand is lent, so the follower punches a puppet that holds
// a food and the punch becomes the feed, the slap and its run included.
bool TakeOff() {
    static const bool s = coop::config::ResolveFlag(coop::config_registry::rows::arir_take_off);
    return s;
}

void PutBack(Lent& l) {
    if (l.body && R::IsLive(l.body) && l.off >= 0) {
        void*& h = *reinterpret_cast<void**>(static_cast<char*>(l.body) + l.off);
        if (h == l.mirror) h = nullptr;
    }
    l = Lent{};
}

void LendHands() {
    static std::vector<ue_wrap::FVector> s_followers;
    s_followers.clear();
    void* const base = ue_wrap::object_index::IsSeeded() ? ue_wrap::object_index::ClassByName(kFollowerClass) : nullptr;
    if (base)
        ue_wrap::object_index::ForEachInstanceOfKind(base, [](void* ctx, void* o, int32_t) {
            ue_wrap::FVector at{};
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") && E::TryGetActorLocation(o, at))
                static_cast<std::vector<ue_wrap::FVector>*>(ctx)->push_back(at);
        }, &s_followers);
    for (uint8_t slot = 1; slot < N::kMaxPeers; ++slot) {
        Lent& l = g_lent[slot];
        coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(slot);
        void* const body = rp && rp->valid() ? rp->actor() : nullptr;
        void* const mirror = coop::hand_item::MirrorActorForSlot(slot);
        bool want = !s_followers.empty() && body && mirror && R::IsLive(mirror) && coop::hand_item::HeldClassIsA(slot, kFoodBase);
        ue_wrap::FVector at{};
        if (want && E::TryGetActorLocation(body, at)) {
            want = false;
            for (const ue_wrap::FVector& f : s_followers) {
                const float dx = f.X - at.X, dy = f.Y - at.Y, dz = f.Z - at.Z;
                if (dx * dx + dy * dy + dz * dz <= kLendCm * kLendCm) want = true;
            }
        } else {
            want = false;
        }
        if (l.body && (!want || l.body != body || l.mirror != mirror)) PutBack(l);
        if (!want || l.body) continue;
        int32_t off = -1;
        if (ObjAt(body, L"holding_actor", off) || off < 0) continue;   // it holds something already: leave it
        *reinterpret_cast<void**>(static_cast<char*>(body) + off) = mirror;
        l = Lent{body, off, mirror};
    }
}

// CLIENT: a follower copy's pickup takes what its own player's forceDrop left; the host's follower is the one that eats.
sg::Verdict OnPickupPre(const sg::Call& c) {
    if (c.tag != kPickupTag || !IsClient() || c.fromOurCode) return sg::Verdict::Run;
    if (++g_refusedPickups <= 3) UE_LOGI("arir_feed: this client's follower copy's pickup refused -- the host's eats");
    return sg::Verdict::Cancel;
}

// A puppet's forceDrop would drop this machine's own hand (its body reads the save slot's hold); a follower copy's
// forceDrop of this client's player would rob it on its own. HOST: a follower's forceDrop of a puppet whose hand is lent
// (LendHands) is its take: the owner's food goes into the puppet's droppedItem, which the follower's next call hands to
// its own pickup.
sg::Verdict OnForceDropPre(const sg::Call& c) {
    if (c.tag != kForceDropTag || !c.object) return sg::Verdict::Run;
    coop::players::Registry& reg = coop::players::Registry::Get();
    const bool puppet = reg.IsPuppet(c.object);
    if (puppet && IsHost() && IsFollower(c.callerObject)) {
        const uint8_t slot = SlotOfPuppet(c.object);
        std::wstring held;
        ue_wrap::FVector at{};
        void* const food = slot ? SpendFood(slot, held, at) : nullptr;
        int32_t off = -1;
        ObjAt(c.object, L"droppedItem", off);
        if (food && off >= 0) {
            *reinterpret_cast<void**>(static_cast<char*>(c.object) + off) = food;
            ++g_takes;
            UE_LOGI("arir_feed: the follower takes slot %u's %ls from its hand, as in single player -- its hand emptied", slot,
                    held.c_str());
        }
        return sg::Verdict::Cancel;
    }
    const bool robbed = !puppet && IsClient() && reg.IsLocal(c.object) && IsFollower(c.callerObject);
    if (!puppet && !robbed) return sg::Verdict::Run;
    if (++g_refusedDrops <= 3)
        UE_LOGI("arir_feed: forceDrop refused on %s", puppet ? "a peer's puppet" : "this player, by a follower copy");
    return sg::Verdict::Cancel;
}

}  // namespace

void Install(N::Session* session) {
    g_session.store(session, std::memory_order_release);
    if (!g_pickupWatched && (g_pickupWatched = sg::WatchName(kRowPickup, kPickupTag, &OnPickupPre, nullptr)))
        UE_LOGI("arir_feed: the hunting Ariral's pickup is watched");
    if (!g_dropWatched && (g_dropWatched = sg::WatchName(kRowForceDrop, kForceDropTag, &OnForceDropPre, nullptr)))
        UE_LOGI("arir_feed: a player's forceDrop is watched");
    if (!g_pickupWatched || !g_dropWatched) UE_LOGE("arir_feed: the gate took no watch on the pickup or the forceDrop");
}

void Tick() {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    if (s && s->running() && s->connected() && s->role() == N::Role::Host && !TakeOff()) LendHands();
}

void OnDisconnect() {
    if (g_takes) UE_LOGI("arir_feed: session end -- %u take(s) from a client's hand", g_takes);
    g_takes = 0;
    for (Lent& l : g_lent) PutBack(l);
    g_session.store(nullptr, std::memory_order_release);
}

bool IsFollower(void* actor) {
    if (!actor || !R::IsLive(actor)) return false;
    int hops = 0;
    for (void* cls = R::ClassOf(actor); cls && hops < 6; cls = R::SuperStructOf(cls), ++hops)
        if (R::ToString(R::NameOf(cls)) == kFollowerClass) return true;
    return false;
}

bool HostFeed(void* follower, uint8_t slot) {
    if (!IsHost() || !IsFollower(follower)) return false;
    std::wstring held;
    ue_wrap::FVector at{};
    void* const food = SpendFood(slot, held, at);
    if (!food) return false;
    ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(follower), L"pickup"));
    const bool ran = f.valid() && f.Set<void*>(L"inputpin", food) && ue_wrap::Call(follower, f);
    const bool took = ran && f.Get<bool>(L"newparam");
    bool anim = false;
    if (took) {
        ue_wrap::ParamFrame a(R::FindDispatchFunctionCached(R::ClassOf(follower), L"pickupAnimm"));
        anim = a.valid() && ue_wrap::Call(follower, a);
    }
    UE_LOGI("arir_feed: the follower's punch on slot %u became its feed of %ls (pickup=%d took=%d anim=%d), its hand emptied",
            slot, held.c_str(), ran ? 1 : 0, took ? 1 : 0, anim ? 1 : 0);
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
