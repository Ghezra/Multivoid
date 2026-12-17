// coop/props/soap_sync.cpp -- see coop/props/soap_sync.h.
//
// 0.9.0n. prop_food_soap_C::playerUsedOn(holdObject): a held prop_sponge_C, the bar's soapamount above 0 and the
// sponge's at 0 or below -> soapamount - 1, the sponge's to 100, and at none K2_DestroyActor, else the bubbles and the
// sound. getData keeps soapamount as ints[1]; upd draws the bar for it.

#include "coop/props/soap_sync.h"

#include "coop/element/element.h"
#include "coop/element/intent_authority.h"
#include "coop/element/registry.h"
#include "coop/net/intent_bucket.h"
#include "coop/net/net_clock.h"
#include "coop/net/protocol.h"
#include "coop/net/refusal_tally.h"
#include "coop/net/session.h"
#include "coop/player/hand_item.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/facts/function_row.h"

#include <windows.h>

#include <cstdint>

namespace coop::soap_sync {
namespace {

namespace N  = coop::net;
namespace R  = ue_wrap::reflection;
namespace E  = ue_wrap::engine;
namespace sg = ue_wrap::script_gate;
namespace EL = coop::element;

UE_FACT_FN(kRowUse, "soap_sync", L"prop_food_soap_C", L"playerUsedOn", Declared);
constexpr int kTag = 0x534F5001;  // 'SOP'

constexpr const wchar_t* kSoapClass = L"prop_food_soap_C";
constexpr const wchar_t* kSpongeClass = L"prop_sponge_C";
constexpr float kReachCm = 600.f;
// HOST: a sender's uses at the bar's own pace (one a 250 ms stroke), a short run allowed.
constexpr N::IntentBudget kBudget{4.0f, 4.0f};
constexpr int32_t kMaxAmount = 10000;

N::Session* g_session = nullptr;
bool g_watched = false, g_settled = false;
void* g_using = nullptr;  // the bar whose use is running, and its count before it
int32_t g_before = 0;
N::IntentBucket g_bucket[N::kMaxPeers];
N::RefusalTally g_refusals{"soap_sync"};
uint32_t g_asked = 0, g_taken = 0, g_refused = 0, g_written = 0;

bool IsHost() { return g_session && g_session->running() && g_session->role() == N::Role::Host; }
bool IsClient() { return g_session && g_session->running() && g_session->role() == N::Role::Client; }

bool IsSoap(void* obj) { return obj && R::IsLive(obj) && R::NameEquals(R::NameOf(R::ClassOf(obj)), kSoapClass); }

R::InstanceOffset s_amount(L"soapamount");
int32_t* AmountOf(void* bar) {
    const int32_t off = IsSoap(bar) ? s_amount.Of(bar) : -1;
    return off >= 0 ? reinterpret_cast<int32_t*>(static_cast<char*>(bar) + off) : nullptr;
}

void Redraw(void* bar) {
    ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(bar), L"upd"));
    if (f.valid()) ue_wrap::Call(bar, f);
}

void SendCount(uint32_t eid, int32_t amount) {
    N::SoapCountPayload p{};
    p.eid = eid;
    p.amount = amount;
    g_session->SendReliable(N::ReliableKind::SoapCount, &p, sizeof(p));
}

sg::Verdict OnUsePre(const sg::Call& c) {
    const int32_t* const amount = AmountOf(c.object);
    g_using = amount ? c.object : nullptr;
    g_before = amount ? *amount : 0;
    return sg::Verdict::Run;
}

// After a use: one taken here, and the bar still here (its last use is the prop lane's ask, which destroys it).
void OnUsePost(const sg::Call& c) {
    void* const bar = g_using;
    g_using = nullptr;
    if (!bar || bar != c.object || !(IsHost() || IsClient()) || !g_session->connected()) return;
    const int32_t* const amount = AmountOf(bar);
    if (!amount || *amount >= g_before || *amount <= 0) return;
    const EL::ElementId eid = EL::Registry::Get().EidForActor(bar);
    if (eid == EL::kInvalidId) return;
    if (IsHost()) {
        SendCount(static_cast<uint32_t>(eid), *amount);
        return;
    }
    N::SoapCountPayload p{};
    p.eid = static_cast<uint32_t>(eid);
    p.amount = *amount;
    if (g_session->SendReliable(N::ReliableKind::SoapUseAsk, &p, sizeof(p)) && ++g_asked <= 4)
        UE_LOGI("soap_sync: CLIENT used soap bar eid %u (%d left here) -- asked of the host", p.eid, p.amount);
}

}  // namespace

void Install(N::Session* session) {
    g_session = session;
    if (g_watched) return;
    g_watched = true;
    if (!sg::WatchName(kRowUse, kTag, &OnUsePre, &OnUsePost))
        UE_LOGE("soap_sync: the watch on the soap bar's playerUsedOn was refused");
}

void Tick() {
    g_refusals.Flush(N::RefusalTally::Clock::now());
    if (!g_watched || g_settled) return;
    sg::ResolvePendingNames();
    if (!sg::NameWatchSettled(kRowUse, kTag)) return;
    g_settled = true;
    if (sg::NameWatchLive(kRowUse, kTag)) UE_LOGI("soap_sync: the watch on the soap bar's use is live");
    else UE_LOGE("soap_sync: the soap bar watch is not live -- a client's use takes from its own copy alone");
}

void OnAsk(int senderSlot, const N::SoapCountPayload& p) {
    if (!IsHost() || senderSlot <= 0 || senderSlot >= static_cast<int>(N::kMaxPeers)) return;
    void* const bar = EL::LiveActorOfType(static_cast<EL::ElementId>(p.eid), EL::ElementType::Prop);
    int32_t* const amount = AmountOf(bar);
    const uint8_t slot = static_cast<uint8_t>(senderSlot);
    const char* why = nullptr;
    if (!amount) why = "no such soap bar";
    else if (coop::players::Registry::Get().LifeOf(slot) == coop::players::PuppetLife::Dead) why = "the sender is dead";
    else if (!EL::IntentTarget::ForClientIntent(*g_session, slot, kReachCm).Authorize(bar)) why = "out of the sender's reach";
    else if (!coop::hand_item::HeldClassIsA(slot, kSpongeClass)) why = "the sender's hand holds no sponge";
    else if (*amount <= 1) why = "the bar is spent";
    else if (!g_bucket[slot].Take(kBudget, N::NowMs())) why = "past the slot's budget";
    if (why) {
        ++g_refused;
        g_refusals.Note(slot, why, N::RefusalTally::Clock::now());
        if (amount) SendCount(p.eid, *amount);  // the asker's copy back to the host's count
        return;
    }
    *amount -= 1;
    Redraw(bar);
    SendCount(p.eid, *amount);
    if (++g_taken <= 4) UE_LOGI("soap_sync: HOST slot %d used soap bar eid %u: %d left", senderSlot, p.eid, *amount);
}

void OnCount(const N::SoapCountPayload& p) {
    if (!IsClient() || p.amount < 0 || p.amount > kMaxAmount) return;
    void* const bar = EL::LiveActorOfType(static_cast<EL::ElementId>(p.eid), EL::ElementType::Prop);
    int32_t* const amount = AmountOf(bar);
    if (!amount) return;
    if (*amount != p.amount) {
        *amount = p.amount;
        Redraw(bar);
    }
    if (++g_written <= 4) UE_LOGI("soap_sync: CLIENT soap bar eid %u has the host's %d left", p.eid, p.amount);
}

void OnDisconnect() {
    if (g_asked || g_taken || g_refused || g_written)
        UE_LOGI("soap_sync: session end -- asked %u, host uses %u, refused %u, counts written %u", g_asked, g_taken,
                g_refused, g_written);
    g_asked = g_taken = g_refused = g_written = 0;
    g_using = nullptr;
    for (N::IntentBucket& b : g_bucket) b.Reset();
    g_refusals.Clear();
}

}  // namespace coop::soap_sync
