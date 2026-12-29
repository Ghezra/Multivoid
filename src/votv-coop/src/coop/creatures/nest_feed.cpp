// coop/creatures/nest_feed.cpp -- see coop/creatures/nest_feed.h.

#include "coop/creatures/nest_feed.h"

#include "coop/config/config.h"
#include "coop/element/element.h"
#include "coop/element/intent_authority.h"
#include "coop/element/registry.h"
#include "coop/net/intent_bucket.h"
#include "coop/net/net_clock.h"
#include "coop/net/protocol.h"
#include "coop/net/refusal_tally.h"
#include "ue_wrap/engine/engine.h"
#include "coop/net/session.h"
#include "coop/player/hand_carry.h"
#include "coop/player/hand_item.h"
#include "coop/player/hand_spend.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"
#include "coop/player/roster_ledger.h"
#include "coop/requester_feedback/refusal_line.h"
#include "l10n/l10n.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/facts/function_row.h"

#include <optional>
#include <string>

namespace coop::nest_feed {
namespace {

namespace N  = coop::net;
namespace EL = coop::element;
namespace R  = ue_wrap::reflection;
namespace SG = ue_wrap::script_gate;
namespace HC = coop::hand_carry;

UE_FACT_FN(kRowUsedOn, "nest_feed", L"wolfgangEggs_C", L"playerUsedOn", Declared);
constexpr int kTag = 0x4E465431;   // 'NFT1'

N::Session* g_session = nullptr;
bool g_installed = false;
bool g_running = false;                 // HOST: our own call of the pile's verb
std::optional<HC::Pledge> g_pledge;     // CLIENT: the food this client asked with
// HOST: a sender's feeds within reach of the pile, at a hand's pace; refusals summed (flushed at each ask: no tick).
constexpr float kReachCm = 800.f;
constexpr N::IntentBudget kBudget{3.0f, 1.0f};
coop::roster_ledger::PerSlotState<N::IntentBucket> g_bucket;
N::RefusalTally g_refusals{"nest_feed"};
uint32_t g_pledgeEid = 0;

void Answer(uint8_t slot, uint32_t eid, bool eaten) {
    N::NestFeedPayload p{};
    p.eid = eid;
    p.eaten = eaten ? 1 : 0;
    g_session->SendReliableToSlot(slot, N::ReliableKind::NestFeedAnswer, &p, sizeof(p));
}

SG::Verdict OnUsedOnPre(const SG::Call& c) {
    if (!g_session || g_running) return SG::Verdict::Run;
    if (g_session->role() == N::Role::Host) return SG::Verdict::Run;
    const EL::ElementId e = EL::Registry::Get().EidForActor(c.object);
    void* const held = HC::LocalHeld();
    if (e == EL::kInvalidId || !held) return SG::Verdict::Cancel;   // no shared pile, or nothing to feed: nothing here
    std::optional<HC::Capture> cap = HC::CaptureHeld(held);
    if (!cap) return SG::Verdict::Cancel;
    coop::hand_item::AnnounceHeldNow(*g_session, coop::players::Registry::Get().Local(), held);   // the hold first
    g_pledge = cap->pledge;
    g_pledgeEid = static_cast<uint32_t>(e);
    N::NestFeedPayload p{};
    p.eid = static_cast<uint32_t>(e);
    g_session->SendReliable(N::ReliableKind::NestFeedAsk, &p, sizeof(p));
    UE_LOGI("[NEST] client: fed the egg pile (eid %u), asked of the host", p.eid);
    return SG::Verdict::Cancel;
}

}  // namespace

void Install(N::Session* session) {
    g_session = session;
    if (g_installed) return;
    // [dev] VOTVCOOP_NESTFEED_OFF=1, the red arm: a client's feed runs on its own copy as before.
    if (coop::config::ReadEnv("VOTVCOOP_NESTFEED_OFF") == "1") {
        g_installed = true;
        UE_LOGI("[NEST] off (VOTVCOOP_NESTFEED_OFF): a client's feed runs on its own copy");
        return;
    }
    g_installed = SG::WatchName(kRowUsedOn, kTag, &OnUsedOnPre, nullptr);
    if (!g_installed) UE_LOGW("nest_feed: the watch did not register; a client's feed of Wolfgang's eggs does nothing");
}

void OnAsk(uint32_t eid, uint8_t slot) {
    if (!g_session || g_session->role() != N::Role::Host) return;
    void* const pile = EL::LiveActorOfType(static_cast<EL::ElementId>(eid), EL::ElementType::WorldActor);
    coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(slot);
    void* const mirror = coop::hand_item::MirrorActorForSlot(slot);
    const std::wstring cls = coop::hand_item::HeldClass(slot);
    const auto tnow = N::RefusalTally::Clock::now();
    g_refusals.Flush(tnow);
    const char* why = nullptr;
    bool far = false;
    if (slot < 1 || slot >= N::kMaxPeers) return;
    if (!pile || R::ClassNameOf(pile) != L"wolfgangEggs_C") why = "no such egg pile";
    else if (!rp || !rp->valid() || coop::players::Registry::Get().LifeOf(slot) == coop::players::PuppetLife::Dead)
        why = "the sender has no living body";
    else if (!mirror || cls.empty()) why = "the sender's hand holds nothing";
    else if (const auto sub = EL::IntentTarget::ForClientIntent(*g_session, slot, kReachCm).Authorize(pile); !sub) {
        why = "out of the sender's reach";
        far = true;
        UE_LOGI("[NEST] host: slot %u's feed measured %.0f cm to the pile, %.0f allowed (%s)", static_cast<unsigned>(slot),
                sub.distUU, sub.reachUU, EL::OutcomeName(sub.outcome));
    }
    else if (!g_bucket[slot].Take(kBudget, N::NowMs())) why = "past the slot's budget";
    if (why) {
        g_refusals.Note(slot, why, tnow);
        coop::refusal_line::Tell(*g_session, slot, far ? l10n::T("That item is too far away.") : l10n::T("That can't be done right now."));
        Answer(slot, eid, false);
        return;
    }
    std::optional<HC::Capture> cap = HC::CaptureHeld(mirror);
    bool eaten = false;
    if (cap) {
        HC::HandScope hand(slot, cap->record);
        if (hand.ok()) {
            ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(pile), L"playerUsedOn"));
            g_running = true;
            if (f.valid() && f.Set<void*>(L"player", rp->GetActor())) ue_wrap::Call(pile, f);
            g_running = false;
            eaten = hand.Consumed();
        }
    }
    if (eaten) coop::hand_spend::Spend(slot, cls.c_str(), 1);
    Answer(slot, eid, eaten);
    UE_LOGI("[NEST] host: slot %u fed the egg pile (eid %u): %s", static_cast<unsigned>(slot), eid,
            eaten ? "the food was eaten" : "nothing taken");
}

void OnAnswer(uint32_t eid, bool eaten) {
    if (!g_pledge || eid != g_pledgeEid) return;
    if (eaten) HC::OnConsumed(*g_pledge);
    g_pledge.reset();
    UE_LOGI("[NEST] client: the host %s the food", eaten ? "ate" : "did not take");
}

void OnDisconnect() {
    for (int i = 0; i < g_bucket.size(); ++i) g_bucket[i].Reset();
    g_refusals.Clear();
    g_pledge.reset();
    g_pledgeEid = 0;
    g_running = false;
}

}  // namespace coop::nest_feed
