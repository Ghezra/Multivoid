// coop/world/sleep_events.cpp -- see coop/world/sleep_events.h.

#include "coop/world/sleep_events.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/net/protocol.h"
#include "coop/net/refusal_tally.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"
#include "coop/player/sleep_sync.h"
#include "coop/session/teleport_client.h"

#include "ue_wrap/actors/sleep.h"
#include "ue_wrap/actors/sleep_event_actors.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_pawn.h"
#include "ue_wrap/facts/function_row.h"

#include <atomic>

// The gamemode's dreamers list is written by the dreamer alone: its begin play adds it, its destroy takes it out. No kind of
// dreamer has a body of its own for either, so the base's are every one's.
UE_FACT_FN(kRowDreamerBegin, "sleep_events", L"dreamer_C", L"ReceiveBeginPlay", Declared);
UE_FACT_FN(kRowDreamerDestroyed, "sleep_events", L"dreamer_C", L"ReceiveDestroyed", Declared);

namespace coop::sleep_events {
namespace {

namespace N = coop::net;
namespace SEA = ue_wrap::sleep_event_actors;
namespace SG = ue_wrap::script_gate;

constexpr int kTagDreamer = 0x534C4501;   // 'SLE' 1

std::atomic<N::Session*> g_session{nullptr};
DevCounts g_dev;

bool Off() {
    static const bool off = coop::config::ResolveFlag(coop::config_registry::rows::sleep_events_off);
    return off;
}

// ---- the wake events (HOST) ----
N::SleepPeerState g_last[N::kMaxPeers] = {};
bool g_claimedThisRest[N::kMaxPeers] = {};   // HOST: the slot's dream claim of its current rest was taken
N::RefusalTally g_refusals{"sleep_events"};

void* BodyOf(int slot) {
    coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(static_cast<uint8_t>(slot));
    return rp && rp->valid() ? rp->GetActor() : nullptr;
}

// bedEvent_C's woken for `slot`: the bed nearest its body moved to the event, the client sent 100 cm before the event's
// place and 80 up (the game's own offset, in the event's frame), and the event ended.
bool RunBedEvent(N::Session& s, int slot, void* ev) {
    ue_wrap::FVector at{}, body{};
    ue_wrap::FRotator rot{};
    void* const me = BodyOf(slot);
    if (!me || !ue_wrap::engine::TryGetActorLocation(ev, at) || !ue_wrap::engine::TryGetActorRotation(ev, rot) ||
        !ue_wrap::engine::TryGetActorLocation(me, body))
        return false;
    void* const bed = ue_wrap::sleep::NearestBed(body);
    const bool moved = bed && SEA::MoveBed(bed, at, rot);
    const ue_wrap::FVector to{at.X, at.Y - 100.f, at.Z + 80.f};
    const bool sent = coop::teleport_client::OrderToPose(s, slot, to, ue_wrap::FRotator{});
    ue_wrap::engine::DestroyActor(ev);
    UE_LOGI("sleep_events: slot %d woke first: the bed event ran for it (bed moved %d, sent to %.0f %.0f %.0f %d)", slot,
            moved ? 1 : 0, to.X, to.Y, to.Z, sent ? 1 : 0);
    return sent;
}

// event_arirTreehouseSleep_C's wokeup for `slot`: the client sent to the treehouse's pillow, and the event ended.
bool RunTreehouse(N::Session& s, int slot, void* ev) {
    ue_wrap::FVector to{};
    if (!SEA::TreehousePillowAt(to)) {
        UE_LOGW("sleep_events: slot %d woke first, but the treehouse's pillow does not read -- the event is kept", slot);
        return false;
    }
    const bool sent = coop::teleport_client::OrderToPose(s, slot, to, ue_wrap::FRotator{});
    ue_wrap::engine::DestroyActor(ev);
    UE_LOGI("sleep_events: slot %d woke first: the treehouse event ran for it (sent to %.0f %.0f %.0f %d)", slot, to.X, to.Y,
            to.Z, sent ? 1 : 0);
    return sent;
}

void OnPeerRest(int slot, N::SleepPeerState state) {
    if (slot < 0 || slot >= static_cast<int>(N::kMaxPeers)) return;
    const N::SleepPeerState was = g_last[slot];
    g_last[slot] = state;
    if (was == N::SleepPeerState::Awake && state != N::SleepPeerState::Awake) g_claimedThisRest[slot] = false;
    N::Session* const s = g_session.load(std::memory_order_acquire);
    // A client's wake from its rest; the host's own wake is the game's own handler, which every event binds.
    if (!s || s->role() != N::Role::Host || slot == 0 || Off()) return;
    if (was != N::SleepPeerState::Resting || state != N::SleepPeerState::Awake) return;
    if (void* const ev = SEA::FirstBedEvent()) {
        if (RunBedEvent(*s, slot, ev)) ++g_dev.wakeEventsRun;
    } else if (void* const tv = SEA::FirstTreehouseSleep()) {
        if (RunTreehouse(*s, slot, tv)) ++g_dev.wakeEventsRun;
    }
}

// ---- the dreamer (HOST sends, CLIENT holds) ----
bool g_waitingHere = false;                 // CLIENT: the host's dreamer waits
void* g_waitingDream = nullptr;             // CLIENT: its dream class, found by name when needed

void SendState(N::Session& s, bool waiting, int toSlot) {
    N::DreamerPayload p{static_cast<uint8_t>(waiting ? 1 : 0), {0, 0, 0}};
    if (toSlot < 0) s.SendReliable(N::ReliableKind::DreamerState, &p, sizeof(p));
    else s.SendReliableToSlot(toSlot, N::ReliableKind::DreamerState, &p, sizeof(p));
}

// HOST: the dreamers list just changed: the clients are told whether one waits (a joiner by its own snapshot).
void OnDreamersChanged(const SG::Call&) {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    if (!s || !s->connected() || s->role() != N::Role::Host || Off()) return;
    const bool waiting = SEA::DreamerCount() > 0;
    SendState(*s, waiting, -1);
    UE_LOGI("sleep_events: a dreamer %s in the host's gamemode -- the clients told", waiting ? "waits" : "no longer waits");
}

}  // namespace

void Install(N::Session* session) {
    g_session.store(session, std::memory_order_release);
    static bool s_subscribed = false;
    if (!s_subscribed) {
        s_subscribed = true;
        coop::sleep_sync::SubscribePeerRest(&OnPeerRest);
        const bool born = SG::WatchName(kRowDreamerBegin, kTagDreamer, nullptr, &OnDreamersChanged);
        if (!SG::WatchName(kRowDreamerDestroyed, kTagDreamer, nullptr, &OnDreamersChanged) || !born)
            UE_LOGE("sleep_events: a watch on the dreamer's begin play or destroy was refused -- a client dreams its own dream");
    }
}

void Tick() {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    if (!s || !s->connected() || s->role() != N::Role::Host || Off()) return;
    g_refusals.Flush(N::RefusalTally::Clock::now());
}

void QueueConnectBroadcastForSlot(int slot) {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    if (!s || !s->connected() || s->role() != N::Role::Host || Off() || slot < 1 || slot >= static_cast<int>(N::kMaxPeers)) return;
    if (SEA::DreamerCount() > 0) SendState(*s, true, slot);
}

void OnDreamerState(bool waiting) {
    g_waitingHere = waiting;
    UE_LOGI("sleep_events: the host's dreamer %s", waiting ? "waits: this player's next nightmare is its dream" : "is gone");
}

void OnDreamerClaim(uint8_t senderSlot) {
    if (senderSlot < 1 || senderSlot >= N::kMaxPeers) return;
    // A nightmare is dreamed asleep, once a rest: a claim from a slot the host holds awake, or a second one in one rest,
    // ends nothing.
    const char* why = nullptr;
    if (g_last[senderSlot] == N::SleepPeerState::Awake) why = "the slot is awake";
    else if (g_claimedThisRest[senderSlot]) why = "the slot claimed a dream this rest already";
    if (why) {
        g_refusals.Note(senderSlot, why, N::RefusalTally::Clock::now());
        return;
    }
    g_claimedThisRest[senderSlot] = true;
    void* const d = SEA::FirstDreamer();
    if (!d) {
        UE_LOGI("sleep_events: slot %u claimed the dream, but no dreamer waits here (taken already)", senderSlot);
        return;
    }
    ++g_dev.claimsTaken;
    UE_LOGI("sleep_events: slot %u's nightmare took the dream -- the host's dreamer ends (ended=%d)", senderSlot,
            ue_wrap::engine::DestroyActor(d) ? 1 : 0);
}

void* TakeWaitingDream() {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    if (!s || !s->connected() || s->role() != N::Role::Client || !g_waitingHere || Off()) return nullptr;
    // The one dreamer the eventer makes, dreamer_dreambase_C, holds dream_dreambase_C.
    if (!g_waitingDream || !ue_wrap::reflection::IsLive(g_waitingDream))
        g_waitingDream = ue_wrap::reflection::FindClass(L"dream_dreambase_C");
    if (!g_waitingDream) {
        UE_LOGW("sleep_events: a dreamer waits, but dream_dreambase_C is not loaded here -- the game picks the dream");
        return nullptr;
    }
    N::DreamerPayload p{0, {0, 0, 0}};
    s->SendReliable(N::ReliableKind::DreamerClaim, &p, sizeof(p));
    g_waitingHere = false;
    ++g_dev.dreamsTaken;
    UE_LOGI("sleep_events: this player's nightmare is the host's waiting dream -- claimed");
    return g_waitingDream;
}

DevCounts DevRead() { return g_dev; }

void OnDisconnect() {
    for (auto& st : g_last) st = N::SleepPeerState::Awake;
    for (bool& c : g_claimedThisRest) c = false;
    g_refusals.Clear();
    g_waitingHere = false;
}

}  // namespace coop::sleep_events
