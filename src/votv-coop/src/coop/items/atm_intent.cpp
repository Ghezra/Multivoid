// coop/items/atm_intent.cpp -- see coop/items/atm_intent.h.

#include "coop/items/atm_intent.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/element/intent_authority.h"   // IntentTarget: the asker's reach to the ATM
#include "coop/net/intent_bucket.h"
#include "coop/net/net_clock.h"
#include "coop/net/refusal_tally.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/player/hand_item.h"           // HeldItem: the host's record of the asker's hand
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"
#include "coop/requester_feedback/requester_feedback.h"   // Scope: the ATM's hints go to the asker
#include "coop/world/balance_sync.h"         // SendCurrentToSlot: a refused withdrawal undoes the asker's debit

#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/core/hot_path_guard.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/devices/atm.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/facts/function_row.h"
#include "ue_wrap/world/economy.h"

#include <atomic>
#include <cmath>
#include <cstring>
#include <cwctype>
#include <string>
#include <vector>

namespace coop::atm_intent {
namespace {

namespace N  = coop::net;
namespace R  = ue_wrap::reflection;
namespace E  = ue_wrap::engine;
namespace EL = coop::element;
namespace sg = ue_wrap::script_gate;
namespace A  = ue_wrap::atm;

// Any-class rows the reference table already keys: the ATM's classes have no rows of their own.
UE_FACT_FN(kRowHint, "atm_intent", nullptr, L"addHint", AnyClass);
UE_FACT_FN(kRowUsedOn, "atm_intent", nullptr, L"playerUsedOn", AnyClass);
UE_FACT_FN(kRowAddPoints, "atm_intent", L"lib_C", L"addPoints", Declared);
constexpr int kTagHint = 0x41544D31, kTagUsedOn = 0x41544D32, kTagDebit = 0x41544D33;   // 'ATM1'..'ATM3'

constexpr float kReachUU = 300.0f;
constexpr float kFindCm = 150.0f;            // the asker's ATM is the host's nearest one within this of where it said
constexpr size_t kMaxPending = 8;
constexpr uint64_t kPendingMaxAgeMs = 20000;

std::atomic<N::Session*> g_session{nullptr};
struct Watch {
    bool registered = false;
    bool settled = false;
};
Watch g_hint, g_usedOn, g_debit;
Counts g_counts;

struct PendingBill {
    uint32_t nonce;
    ue_wrap::CachedObjRef bill;
    uint64_t atMs;
};
std::vector<PendingBill> g_pending;
uint32_t g_nextNonce = 0;

N::Session* Client() {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    return s && s->running() && s->role() == N::Role::Client ? s : nullptr;
}

uint32_t NamesHash(const std::vector<A::Bill>& bills) {
    uint32_t h = 2166136261u;
    for (const A::Bill& b : bills) {
        for (const wchar_t ch : R::ToString(b.name)) {
            h ^= static_cast<uint8_t>(std::towlower(ch));
            h *= 16777619u;
        }
        h ^= 0xFFu;   // a separator, so "ab"+"c" is not "a"+"bc"
        h *= 16777619u;
    }
    return h;
}

bool InList(const std::vector<A::Bill>& bills, const std::wstring& name, size_t* index = nullptr) {
    for (size_t i = 0; i < bills.size(); ++i)
        if (_wcsicmp(R::ToString(bills[i].name).c_str(), name.c_str()) == 0) {
            if (index) *index = i;
            return true;
        }
    return false;
}

void Locate(void* atm, N::AtmAskPayload& p) {
    ue_wrap::FVector at{};
    E::TryGetActorLocation(atm, at);
    p.atX = at.X;
    p.atY = at.Y;
    p.atZ = at.Z;
}

bool Send(N::Session& s, const N::AtmAskPayload& p) { return s.SendReliableToSlot(0, N::ReliableKind::AtmAsk, &p, sizeof(p)); }

// CLIENT: the withdraw's first hint, its ATM the caller. The list it just took is read and zeroed here (so this copy
// spawns no bill) and asked of the host, and the hint is the host's to show. A zeroed list (this one, again) asks nothing.
sg::Verdict OnHintPre(const sg::Call& c) {
    N::Session* const s = Client();
    if (!s || !A::IsAtm(c.callerObject)) return sg::Verdict::Run;
    void* const atm = c.callerObject;
    std::vector<A::Bill> bills;
    // A withdraw's own hint finds its list just copied, packed; a later hint of the ATM's (its busy hint) can find a list
    // the run here is emptying, which is no withdrawal to ask.
    if (!A::ReadWithdrawList(atm, bills, N::kAtmMaxBills)) return sg::Verdict::Run;
    int32_t total = 0;
    for (const A::Bill& b : bills) total += b.count > 0 ? b.count : 0;
    if (total == 0 || bills.empty()) return sg::Verdict::Run;
    N::AtmAskPayload p{};
    Locate(atm, p);
    p.op = static_cast<uint8_t>(N::AtmOp::Withdraw);
    p.billCount = static_cast<uint8_t>(bills.size());
    p.namesHash = NamesHash(bills);
    for (size_t i = 0; i < bills.size(); ++i)
        p.counts[i] = static_cast<uint8_t>(bills[i].count < 0 ? 0 : bills[i].count > N::kAtmMaxCount ? N::kAtmMaxCount : bills[i].count);
    if (!A::WriteWithdrawCounts(atm, std::vector<int32_t>(bills.size(), 0), N::kAtmMaxBills))
        UE_LOGW("atm_intent: CLIENT the withdrawal list could not be zeroed -- this copy spawns its own bills too");
    const bool sent = Send(*s, p);
    ++g_counts.withdrawsAsked;
    UE_LOGI("atm_intent: CLIENT a withdrawal of %d bill(s) asked of the host (sent=%d)", total, sent ? 1 : 0);
    // The host's run of the withdraw sends its own "Withdrawing..." to this player: this copy's is not shown twice.
    return sent ? sg::Verdict::Cancel : sg::Verdict::Run;
}

// CLIENT: a bill of the screen's list used on an ATM is asked of the host and stays in hand until it answers.
sg::Verdict OnUsedOnPre(const sg::Call& c) {
    N::Session* const s = Client();
    if (!s || !c.locals || !A::IsAtm(c.object)) return sg::Verdict::Run;
    static R::ParamOffset sName{L"holdPropName"}, sObject{L"holdObject"};
    const int32_t on = sName.Of(c.function), oo = sObject.Of(c.function);
    if (on < 0 || oo < 0) return sg::Verdict::Run;
    const std::wstring name = R::ToString(*reinterpret_cast<const R::FName*>(c.locals + on));
    std::vector<A::Bill> bills;
    if (!A::ReadScreenBills(A::Screen(c.object), bills, N::kAtmMaxBills) || !InList(bills, name)) return sg::Verdict::Run;
    void* const bill = *reinterpret_cast<void* const*>(c.locals + oo);
    if (!bill || !R::IsLive(bill)) return sg::Verdict::Run;
    const uint64_t now = N::NowMs();
    for (size_t i = 0; i < g_pending.size();) {
        if (now - g_pending[i].atMs > kPendingMaxAgeMs || !g_pending[i].bill.Alive()) g_pending.erase(g_pending.begin() + static_cast<std::ptrdiff_t>(i));
        else ++i;
    }
    for (const PendingBill& p : g_pending)
        if (p.bill.Get() == bill) return sg::Verdict::Cancel;   // asked already
    if (g_pending.size() >= kMaxPending) return sg::Verdict::Cancel;
    if (++g_nextNonce == 0) ++g_nextNonce;
    N::AtmAskPayload p{};
    Locate(c.object, p);
    p.op = static_cast<uint8_t>(N::AtmOp::Deposit);
    p.nonce = g_nextNonce;
    if (!Send(*s, p)) return sg::Verdict::Cancel;
    g_pending.push_back(PendingBill{g_nextNonce, {}, now});
    g_pending.back().bill.Set(bill);
    ++g_counts.depositsAsked;
    UE_LOGI("atm_intent: CLIENT a bill '%ls' put in an ATM -- asked of the host (#%u)", name.c_str(), g_nextNonce);
    return sg::Verdict::Cancel;
}

// CLIENT: the screen's own debit of a withdrawal (lib_C::addPoints from ui_atm_C's button) is cancelled: the host takes the
// price when it runs the withdrawal and its balance row tells this client. An ATM still busy with this client's last
// withdrawal never starts the new one, and its debit would otherwise stay on this client's mirror, asked of no one.
sg::Verdict OnDebitPre(const sg::Call& c) {
    if (!Client() || !c.callerObject || !c.locals) return sg::Verdict::Run;
    if (R::ToString(R::NameOf(R::ClassOf(c.callerObject))) != L"ui_atm_C") return sg::Verdict::Run;
    static R::ParamOffset sAdd{L"Add"};
    const int32_t oa = sAdd.Of(c.function);
    int32_t add = 0;
    if (oa >= 0) std::memcpy(&add, c.locals + oa, sizeof(add));
    if (add >= 0) return sg::Verdict::Run;
    ++g_counts.debitsCancelled;
    UE_LOGI("atm_intent: CLIENT the ATM screen's own debit of %d is the host's to take -- cancelled here", -add);
    return sg::Verdict::Cancel;
}

void SettleWatch(Watch& w, const ue_wrap::facts::Function& row, int tag, sg::PreFn pre, const char* what) {
    if (w.settled) return;
    if (!w.registered) {
        w.registered = sg::WatchName(row, tag, pre, nullptr);
        if (!w.registered) {
            w.settled = true;
            UE_LOGE("atm_intent: the gate took no watch on %ls -- a client's %s runs on its own copy only", row.Name(), what);
            return;
        }
    }
    if (!sg::NameWatchSettled(row, tag)) return;
    w.settled = true;
    if (sg::NameWatchLive(row, tag)) UE_LOGI("atm_intent: the watch on %ls is live", row.Name());
    else UE_LOGE("atm_intent: the watch on %ls settled dead -- a client's %s runs on its own copy only", row.Name(), what);
}

// ---- the host ----

struct Near {
    ue_wrap::FVector at;
    void* best;
    float bestCm2;
};

void* FindAtm(const N::AtmAskPayload& p) {
    void* const cls = ue_wrap::object_index::ClassByName(L"atm_C");
    if (!cls || !std::isfinite(p.atX) || !std::isfinite(p.atY) || !std::isfinite(p.atZ)) return nullptr;
    Near n{{p.atX, p.atY, p.atZ}, nullptr, kFindCm * kFindCm};
    ue_wrap::object_index::ForEachInstanceOfKind(cls, [](void* ctx, void* obj, int32_t) {
        auto* const q = static_cast<Near*>(ctx);
        ue_wrap::FVector at{};
        if (!A::IsAtm(obj) || R::NameStartsWith(R::NameOf(obj), L"Default__") || !E::TryGetActorLocation(obj, at)) return;
        const float dx = at.X - q->at.X, dy = at.Y - q->at.Y, dz = at.Z - q->at.Z;
        const float d2 = dx * dx + dy * dy + dz * dz;
        if (d2 < q->bestCm2) {
            q->bestCm2 = d2;
            q->best = obj;
        }
    }, &n);
    return n.best;
}

// HOST: each sender's withdrawals and deposits, a bill at a time, at a hand's pace; refusals summed per window.
constexpr N::IntentBudget kBudget{10.0f, 5.0f};
N::IntentBucket g_bucket[N::kMaxPeers];
N::RefusalTally g_refusals{"atm_intent"};

void Answer(N::Session& s, uint8_t slot, uint32_t nonce, bool granted) {
    N::AtmAnswerPayload a{};
    a.nonce = nonce;
    a.granted = granted ? 1 : 0;
    s.SendReliableToSlot(slot, N::ReliableKind::AtmAnswer, &a, sizeof(a));
}

void Refuse(N::Session& s, uint8_t slot, const N::AtmAskPayload& p, const char* why) {
    ++g_counts.refused;
    g_refusals.Note(slot, why, N::RefusalTally::Clock::now());
    if (p.op == static_cast<uint8_t>(N::AtmOp::Deposit)) Answer(s, slot, p.nonce, false);
    else coop::balance_sync::SendCurrentToSlot(slot);   // the asker took the price off its own mirror already
}

void Deposit(N::Session& s, uint8_t slot, const N::AtmAskPayload& p, void* atm, void* body) {
    coop::hand_item::ApplyOwedNow(s, slot);
    const std::wstring held = coop::hand_item::HeldItem(slot);
    std::vector<A::Bill> bills;
    if (!A::ReadScreenBills(A::Screen(atm), bills, N::kAtmMaxBills)) return Refuse(s, slot, p, "the ATM's screen does not read");
    if (!InList(bills, held)) return Refuse(s, slot, p, "the hand holds no bill");
    int32_t before = 0, after = 0;
    if (!ue_wrap::economy::ReadPoints(&before)) return Refuse(s, slot, p, "the balance does not read");
    bool ran = false;
    {
        coop::requester_feedback::Scope scope(slot, 0);
        ran = A::DepositAs(atm, body, held);
    }
    if (!ran || !ue_wrap::economy::ReadPoints(&after) || after <= before)
        return Refuse(s, slot, p, ran ? "the ATM's own verb paid nothing" : "the ATM's verb did not run");
    ++g_counts.depositsPaid;
    g_counts.depositedPoints += after - before;
    UE_LOGI("atm_intent: HOST slot %u's bill '%ls' paid %+d", static_cast<unsigned>(slot), held.c_str(), after - before);
    Answer(s, slot, p.nonce, true);
}

void Withdraw(N::Session& s, uint8_t slot, const N::AtmAskPayload& p, void* atm) {
    void* const screen = A::Screen(atm);
    std::vector<A::Bill> bills;
    if (!A::ReadScreenBills(screen, bills, N::kAtmMaxBills)) return Refuse(s, slot, p, "the ATM's screen does not read");
    if (p.billCount != bills.size() || p.namesHash != NamesHash(bills)) return Refuse(s, slot, p, "the bill list is not the host's");
    std::vector<int32_t> counts(bills.size(), 0);
    int32_t total = 0, cost = 0;
    for (size_t i = 0; i < N::kAtmMaxBills; ++i) {
        if (i >= bills.size()) {
            if (p.counts[i] != 0) return Refuse(s, slot, p, "a count past the list");
            continue;
        }
        if (p.counts[i] > N::kAtmMaxCount) return Refuse(s, slot, p, "a count past the screen's cap");
        int32_t each = 0;
        if (!A::BillCost(screen, static_cast<int32_t>(i), each) || each < 0) return Refuse(s, slot, p, "a bill's price does not read");
        counts[i] = p.counts[i];
        total += counts[i];
        cost += each * counts[i];
    }
    if (total == 0) return Refuse(s, slot, p, "no bill counted");
    if (A::IsBusy(atm)) return Refuse(s, slot, p, "the ATM is busy");
    int32_t points = 0;
    if (!ue_wrap::economy::ReadPoints(&points)) return Refuse(s, slot, p, "the balance does not read");
    if (cost > points) return Refuse(s, slot, p, "the balance is short");
    std::vector<int32_t> own;
    for (const A::Bill& b : bills) own.push_back(b.count);
    if (!A::WriteScreenCounts(screen, counts, N::kAtmMaxBills)) return Refuse(s, slot, p, "the screen's list could not be written");
    if (!ue_wrap::economy::AddPoints(-cost)) {
        A::WriteScreenCounts(screen, own, N::kAtmMaxBills);
        return Refuse(s, slot, p, "the price could not be taken");
    }
    bool ran = false;
    {
        coop::requester_feedback::Scope scope(slot, 0);
        ran = A::WithdrawScreenList(atm, screen);
    }
    A::WriteScreenCounts(screen, own, N::kAtmMaxBills);   // the host's own screen keeps what it counted
    if (!ran) {
        ue_wrap::economy::AddPoints(cost);
        return Refuse(s, slot, p, "the ATM's withdraw did not run");
    }
    ++g_counts.withdrawsRun;
    g_counts.withdrawnPoints += cost;
    UE_LOGI("atm_intent: HOST ran slot %u's withdrawal of %d bill(s) for %d points", static_cast<unsigned>(slot), total, cost);
}

}  // namespace

void Install(N::Session* session) { g_session.store(session, std::memory_order_release); }

void Tick() {
    g_refusals.Flush(N::RefusalTally::Clock::now());
    static const bool s_off = coop::config::ResolveFlag(coop::config_registry::rows::atm_intent_off);
    if (s_off || !g_session.load(std::memory_order_acquire)) return;
    SettleWatch(g_hint, kRowHint, kTagHint, &OnHintPre, "ATM withdrawal");
    SettleWatch(g_usedOn, kRowUsedOn, kTagUsedOn, &OnUsedOnPre, "ATM deposit");
    SettleWatch(g_debit, kRowAddPoints, kTagDebit, &OnDebitPre, "ATM screen debit");
}

void OnAsk(N::Session& session, const N::AtmAskPayload& p, uint8_t senderSlot) {
    UE_ASSERT_GAME_THREAD("atm_intent::OnAsk");
    if (session.role() != N::Role::Host) return;
    if (p.op != static_cast<uint8_t>(N::AtmOp::Deposit) && p.op != static_cast<uint8_t>(N::AtmOp::Withdraw)) return;
    if (senderSlot == 0 || senderSlot >= N::kMaxPeers) return;
    if (!g_bucket[senderSlot].Take(kBudget, N::NowMs())) return Refuse(session, senderSlot, p, "past the slot's budget");
    void* const atm = FindAtm(p);
    if (!atm) return Refuse(session, senderSlot, p, "no ATM stands there");
    const auto tok = EL::IntentTarget::ForClientIntent(session, senderSlot, kReachUU);
    if (const auto sub = tok.Authorize(atm); !sub) return Refuse(session, senderSlot, p, EL::OutcomeName(sub.outcome));
    if (p.op == static_cast<uint8_t>(N::AtmOp::Withdraw)) return Withdraw(session, senderSlot, p, atm);
    coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(senderSlot);
    void* const body = rp ? rp->GetActor() : nullptr;
    if (!body) return Refuse(session, senderSlot, p, "the asker has no body here");
    Deposit(session, senderSlot, p, atm, body);
}

void OnAnswer(const N::AtmAnswerPayload& p) {
    for (auto it = g_pending.begin(); it != g_pending.end(); ++it) {
        if (it->nonce != p.nonce) continue;
        void* const bill = it->bill.Get();
        g_pending.erase(it);
        if (!p.granted) {
            ++g_counts.depositsRefused;
            UE_LOGI("atm_intent: CLIENT the host refused the bill -- it stays in hand");
            return;
        }
        if (bill) {
            E::DestroyActor(bill);
            ++g_counts.billsSpent;
        }
        UE_LOGI("atm_intent: CLIENT the host paid the bill -- spent here (found=%d)", bill ? 1 : 0);
        return;
    }
    UE_LOGW("atm_intent: CLIENT an ATM answer #%u matches no bill asked", p.nonce);
}

void OnDisconnect() {
    if (g_counts.withdrawsAsked || g_counts.depositsAsked || g_counts.withdrawsRun || g_counts.depositsPaid || g_counts.refused)
        UE_LOGI("atm_intent: session end -- withdrawals asked %u run %u (%d points), deposits asked %u paid %u, bills spent %u, refused %u",
                g_counts.withdrawsAsked, g_counts.withdrawsRun, g_counts.withdrawnPoints, g_counts.depositsAsked,
                g_counts.depositsPaid, g_counts.billsSpent, g_counts.refused);
    g_counts = Counts{};
    for (N::IntentBucket& b : g_bucket) b.Reset();
    g_refusals.Clear();
    g_pending.clear();
    g_nextNonce = 0;
}

Counts Read() { return g_counts; }

}  // namespace coop::atm_intent
