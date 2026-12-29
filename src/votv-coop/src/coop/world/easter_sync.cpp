// coop/world/easter_sync.cpp -- see coop/world/easter_sync.h.
//
// 0.9.0n ominousBunny_C.playerUsedOn(player, hit, lookAtComponent, holdObject, holdPropName): with an egg of its own
// (prop_easteregg_bunnyOwn_C in its egg list) it ends the egg and answers; the last egg finishes its talk, whose end
// blows it up harmlessly (explosion_C at no damage) and ends it, with the Easter achievement.

#include "coop/world/easter_sync.h"

#include "coop/element/intent_authority.h"
#include "coop/element/registry.h"
#include "coop/net/intent_bucket.h"
#include "coop/net/net_clock.h"
#include "coop/net/protocol.h"
#include "coop/net/refusal_tally.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"
#include "coop/player/roster_ledger.h"
#include "coop/requester_feedback/refusal_line.h"
#include "l10n/l10n.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/facts/function_row.h"

#include <windows.h>

#include <cstring>

namespace coop::easter_sync {
namespace {

namespace E  = ue_wrap::engine;
namespace EL = coop::element;
namespace N  = coop::net;
namespace R  = ue_wrap::reflection;
namespace SG = ue_wrap::script_gate;

UE_FACT_FN(kRowGive, "easter_sync", L"ominousBunny_C", L"playerUsedOn", Declared);
constexpr int kTagGive = 0x45535431;   // 'EST1'
constexpr float kReachCm = 800.f;
constexpr N::IntentBudget kBudget{2.0f, 2.0f};   // gives at a hand's pace, a short run allowed

N::Session* g_session = nullptr;
bool g_watched = false;
bool g_bypass = false;
coop::roster_ledger::PerSlotState<N::IntentBucket> g_bucket;
N::RefusalTally g_refusals{"easter_sync"};  // no tick of its own: flushed at each give

bool IsHost() { return g_session && g_session->running() && g_session->role() == N::Role::Host; }
bool IsClient() { return g_session && g_session->connected() && g_session->role() == N::Role::Client; }

uint32_t EidOf(void* actor) {
    const EL::ElementId e = actor ? EL::Registry::Get().EidForActor(actor) : EL::kInvalidId;
    return e == EL::kInvalidId ? 0u : static_cast<uint32_t>(e);
}

R::ParamOffset g_holdOff{L"holdObject"};

SG::Verdict OnPre(const SG::Call& c) {
    if (!IsClient() || !c.object || g_bypass) return SG::Verdict::Run;
    void* egg = nullptr;
    const int32_t off = g_holdOff.Of(c.function);
    if (off >= 0 && c.locals) std::memcpy(&egg, c.locals + off, sizeof(egg));
    if (!egg || !R::IsLive(egg) || !R::NameStartsWith(R::NameOf(R::ClassOf(egg)), L"prop_easteregg")) return SG::Verdict::Run;
    N::EasterEggGivePayload p{};
    p.bunny = EidOf(c.object);
    p.egg = EidOf(egg);
    if (!p.bunny || !p.egg) return SG::Verdict::Run;   // a bunny or an egg no host element names: its own
    const bool sent = g_session->SendReliableToSlot(0, N::ReliableKind::EasterEggGive, &p, sizeof(p));
    UE_LOGI("easter_sync: CLIENT its egg eid %u for the bunny eid %u asked of the host (sent=%d)", p.egg, p.bunny, sent ? 1 : 0);
    return SG::Verdict::Cancel;
}

}  // namespace

void Install(N::Session* session) {
    g_session = session;
    if (!g_watched && (g_watched = SG::WatchName(kRowGive, kTagGive, &OnPre, nullptr)))
        UE_LOGI("easter_sync: the watch on the ominous bunny's egg give is taken");
    else if (!g_watched) UE_LOGE("easter_sync: the gate took no watch on the ominous bunny's egg give");
}


void OnGive(const N::EasterEggGivePayload& p, int senderSlot) {
    if (!IsHost() || senderSlot <= 0 || senderSlot >= static_cast<int>(N::kMaxPeers)) return;
    const auto tnow = N::RefusalTally::Clock::now();
    g_refusals.Flush(tnow);
    const uint8_t slot = static_cast<uint8_t>(senderSlot);
    void* const bunny = EL::LiveActorOfType(static_cast<EL::ElementId>(p.bunny), EL::ElementType::WorldActor);
    void* const egg = EL::LiveActorOfType(static_cast<EL::ElementId>(p.egg), EL::ElementType::Prop);
    coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(static_cast<uint8_t>(senderSlot));
    void* const body = rp && rp->valid() ? rp->GetActor() : nullptr;
    const auto reach = EL::IntentTarget::ForClientIntent(*g_session, slot, kReachCm);
    const char* why = nullptr;
    const char* line = l10n::T("That can't be done right now.");   // told to the asker; a dead one is told nothing
    if (!bunny || !R::NameEquals(R::NameOf(R::ClassOf(bunny)), L"ominousBunny_C")) why = "no such bunny";
    else if (!egg || !R::NameStartsWith(R::NameOf(R::ClassOf(egg)), L"prop_easteregg")) why = "no such egg";
    else if (coop::players::Registry::Get().LifeOf(slot) == coop::players::PuppetLife::Dead) why = "the sender is dead", line = nullptr;
    else if (!reach.Authorize(bunny) || !reach.Authorize(egg)) why = "out of the sender's reach", line = l10n::T("That item is too far away.");
    else if (!g_bucket[slot].Take(kBudget, N::NowMs())) why = "past the slot's budget";
    if (why) {
        g_refusals.Note(slot, why, tnow);
        return coop::refusal_line::Tell(*g_session, slot, line);
    }
    void* const f = R::FindDispatchFunctionCached(R::ClassOf(bunny), L"playerUsedOn");
    ue_wrap::ParamFrame pf(f);
    bool ran = false;
    if (f && pf.valid()) {
        pf.Set<void*>(L"player", body);
        pf.Set<void*>(L"holdObject", egg);
        g_bypass = true;
        ran = ue_wrap::Call(bunny, pf);
        g_bypass = false;
    }
    UE_LOGI("easter_sync: HOST slot %d gave its egg eid %u to the bunny eid %u (ran=%d)", senderSlot, p.egg, p.bunny, ran ? 1 : 0);
}

void OnDisconnect() {
    for (int i = 0; i < g_bucket.size(); ++i) g_bucket[i].Reset();
    g_refusals.Clear();
    g_session = nullptr;
}

}  // namespace coop::easter_sync
