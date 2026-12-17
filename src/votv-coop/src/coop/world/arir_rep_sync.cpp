// coop/world/arir_rep_sync.cpp -- see coop/world/arir_rep_sync.h.

#include "coop/world/arir_rep_sync.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/element/intent_authority.h"
#include "coop/net/intent_bucket.h"
#include "coop/net/protocol.h"
#include "coop/net/refusal_tally.h"
#include "coop/net/session.h"
#include "coop/player/sleep_sync.h"
#include "coop/player/slot_count.h"
#include "coop/world/spawn_authority.h"

#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/facts/function_row.h"
#include "ue_wrap/world/economy.h"
#include "ue_wrap/world/world_instances.h"
#include "ue_wrap/world/world_singleton.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>

namespace coop::arir_rep_sync {
namespace {

namespace N  = coop::net;
namespace R  = ue_wrap::reflection;
namespace sg = ue_wrap::script_gate;

UE_FACT_FN(kRowAddRep, "arir_rep_sync", L"lib_C", L"addAriralRep", Declared);
constexpr int kTag = 0x41525250;   // 'ARRP'

std::atomic<N::Session*> g_session{nullptr};
bool g_registered = false;
bool g_haveSent = false;
float g_sent = 0.f;       // HOST: the value the clients were last sent

uint64_t Now() { return ::GetTickCount64(); }

namespace C = coop::net::arir_rep_cause;
bool g_shipPhotoGranted = false;          // HOST: the visit ship's photo has paid, the host's own or a client's
int g_applyingIntent = 0;
// HOST: each client's asks, at most a burst of four, then one a second; each refusal counted by its cause.
constexpr N::IntentBudget kBudget{4.0f, 1.0f};
N::IntentBucket g_bucket[coop::players::kMaxPeers];
N::RefusalTally g_refusals{"arir_rep"};
// HOST: a client's rest, as its rest reports show it (sleep_sync). A wake's change is taken once a rest, while the host
// still sees the slot rest (the report trails the ask at its pace) or within kWakeAskMs of its wake.
constexpr uint64_t kWakeAskMs = 30000;
uint64_t g_wokeAt[coop::players::kMaxPeers] = {};
bool g_resting[coop::players::kMaxPeers] = {};
bool g_wakeTaken[coop::players::kMaxPeers] = {};
// The verbs' own reaches (patterns #7): a swing is the hand's, a photo the camera's.
constexpr float kSwingReachCm = 400.f;
constexpr float kPhotoReachCm = 20000.f;

// addAriralRep's two parameters, from lib_C's class once it has loaded.
int32_t g_offRep = -1, g_offCtx = -1;
bool ResolveParams() {
    if (g_offRep >= 0 && g_offCtx >= 0) return true;
    void* const cls = ue_wrap::object_index::ClassByName(L"lib_C");
    void* const fn = cls ? R::FindFunction(cls, L"addAriralRep") : nullptr;
    g_offRep = fn ? R::FindParamOffset(fn, L"rep") : -1;
    g_offCtx = fn ? R::FindParamOffset(fn, L"__WorldContext") : -1;
    return g_offRep >= 0 && g_offCtx >= 0;
}

bool ReadCall(const sg::Call& call, float& rep, void*& ctx) {
    if (!call.locals || !ResolveParams()) return false;
    std::memcpy(&rep, call.locals + g_offRep, sizeof(rep));
    std::memcpy(&ctx, call.locals + g_offCtx, sizeof(ctx));
    return ctx && R::IsLive(ctx);
}

// What a caller is, by its class and its amount: a change this machine's own player made, or none (-1). The rest of
// the callers are the world's, which the host runs for itself.
int CauseOf(void* ctx, float rep) {
    const std::wstring cls = R::ClassNameOf(ctx);
    if (cls == L"mainGamemode_C" && std::fabs(std::fabs(rep) - 5.f) < 0.01f) return C::kWake;
    if (cls.find(L"arirFollower") != std::wstring::npos && std::fabs(rep + 2.f) < 0.01f) return C::kSwing;
    if (cls == L"arirShipAppear_C" && std::fabs(rep - 15.f) < 0.01f) return C::kShipPhoto;
    return -1;
}

// lib_C's addAriralRep, the host's own, for a change a client's player made.
bool AddRep(float v) {
    void* const lib = R::FindClassDefaultObject(L"lib_C");
    void* const cls = ue_wrap::object_index::ClassByName(L"lib_C");
    void* const ctx = ue_wrap::world_singleton::Gamemode();
    ue_wrap::ParamFrame f(cls ? R::FindFunction(cls, L"addAriralRep") : nullptr);
    ++g_applyingIntent;
    const bool ran = lib && ctx && f.valid() && f.Set<float>(L"rep", v) && f.Set<void*>(L"__WorldContext", ctx) &&
                     ue_wrap::Call(lib, f);
    --g_applyingIntent;
    return ran;
}

// [dev] week2_red=rep_open, the week two drill's red arm: every peer keeps its own reputation, as before.
bool RedOpen() {
    static const bool s_red = coop::config::ResolveEnum(coop::config_registry::rows::week2_red) == "rep_open";
    return s_red;
}

float* RepField() {
    void* const ss = ue_wrap::economy::SaveSlotPtr();
    const int32_t off = ss ? R::FindPropertyOffset(R::ClassOf(ss), L"arirReputation") : -1;
    return off < 0 ? nullptr : reinterpret_cast<float*>(static_cast<uint8_t*>(ss) + off);
}

void SendValue(N::Session& s, float v, int slot) {
    N::EventCuePayload p{};
    p.cueId = kCueArirRep;
    p.x = v;
    const bool ok = slot < 0 ? s.SendReliable(N::ReliableKind::EventCue, &p, sizeof(p))
                             : s.SendReliableToSlot(slot, N::ReliableKind::EventCue, &p, sizeof(p));
    if (!ok || slot >= 0) return;
    g_sent = v;
    g_haveSent = true;
    UE_LOGI("arir_rep: the Arirals' reputation %.2f sent", v);
}

// HOST: the wake's change as the game's mainGamemode_C::wakeup makes it, from the host's own reputation: the gamemode's
// ariralRepHandler.calcRep (a pure read of arirReputation) at 0 takes 5, at 4 gives 5, at any other tier nothing.
float WakeAmount() {
    void* const gm = ue_wrap::world_singleton::Gamemode();
    static R::InstanceOffset s_handler{L"ariralRepHandler"};
    const int32_t off = gm ? s_handler.Of(gm) : -1;
    void* handler = nullptr;
    if (off >= 0) std::memcpy(&handler, static_cast<uint8_t*>(gm) + off, sizeof(handler));
    if (!handler || !R::IsLive(handler)) return 0.f;
    ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(handler), L"calcRep"));
    if (!f.valid() || !ue_wrap::Call(handler, f)) return 0.f;
    const int32_t tier = f.Get<int32_t>(L"ReturnValue");
    return tier == 0 ? -5.f : tier == 4 ? 5.f : 0.f;
}

// HOST: whether a live instance of `cls` stands within `reach` of the slot's body (IntentTarget's pads included).
bool NearSlot(N::Session& s, int slot, const wchar_t* cls, float reach) {
    void* found[16];
    const int32_t n = ue_wrap::world_instances::Find(cls, found, 16);
    const auto target = coop::element::IntentTarget::ForClientIntent(s, static_cast<uint8_t>(slot), reach);
    for (int32_t i = 0; i < n; ++i)
        if (found[i] && R::IsLive(found[i]) && target.Authorize(found[i])) return true;
    return false;
}

void OnPeerRest(int slot, N::SleepPeerState state) {
    if (slot < 1 || slot >= static_cast<int>(coop::players::kMaxPeers)) return;
    if (state != N::SleepPeerState::Awake) {
        if (!g_resting[slot]) g_wakeTaken[slot] = false;   // a new rest
        g_resting[slot] = true;
    } else if (g_resting[slot]) {
        g_resting[slot] = false;
        g_wokeAt[slot] = Now();
    }
}

// HOST: the value, sent when it moved. lib_C::addAriralRep is the reputation's only writer in play (a load writes it
// from the save, and a joiner gets it at its ready edge, SendJoin), so its POST is where it is sent.
void HostRead() {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    if (!s || !s->connected() || s->role() != N::Role::Host || RedOpen()) return;
    const float* rep = RepField();
    if (!rep || !std::isfinite(*rep)) return;
    if (g_haveSent && *rep == g_sent) return;
    SendValue(*s, *rep, -1);
}

sg::Verdict OnAddPre(const sg::Call& call) {
    if (call.tag != kTag || RedOpen()) return sg::Verdict::Run;
    if (!coop::spawn_authority::IsActiveClientSession()) return sg::Verdict::Run;
    // A change this client's own player made is asked of the host, which makes it as its own.
    float rep = 0.f;
    void* ctx = nullptr;
    const int cause = ReadCall(call, rep, ctx) ? CauseOf(ctx, rep) : -1;
    N::Session* const s = g_session.load(std::memory_order_acquire);
    if (cause >= 0 && s && s->connected()) {
        N::ArirRepIntentPayload p{};
        p.rep = rep;
        p.cause = static_cast<uint8_t>(cause);
        const bool sent = s->SendReliable(N::ReliableKind::ArirRepIntent, &p, sizeof(p));
        UE_LOGI("arir_rep: this player's change %+.0f (cause %d) asked of the host (sent=%d)", rep, cause, sent ? 1 : 0);
    }
    return sg::Verdict::Cancel;
}

void OnAddPost(const sg::Call& call) {
    if (call.tag != kTag) return;
    // The host's own photo of the visit ship has paid: a client's after it pays nothing, as the game's do-once.
    float rep = 0.f;
    void* ctx = nullptr;
    if (!g_applyingIntent && ReadCall(call, rep, ctx) && CauseOf(ctx, rep) == C::kShipPhoto) g_shipPhotoGranted = true;
    HostRead();
}

}  // namespace

void Install(N::Session* session) {
    g_session.store(session, std::memory_order_release);
    if (g_registered) return;
    coop::sleep_sync::SubscribePeerRest(&OnPeerRest);
    if ((g_registered = sg::WatchName(kRowAddRep, kTag, &OnAddPre, &OnAddPost)))
        UE_LOGI("arir_rep: the Arirals' reputation writer is watched");
    else
        UE_LOGE("arir_rep: the gate took no watch on lib_C::addAriralRep -- each peer keeps its own reputation");
}

void SendJoin(int slot) {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    const float* rep = RepField();
    if (!s || s->role() != N::Role::Host || !rep || !std::isfinite(*rep) || RedOpen()) return;
    SendValue(*s, *rep, slot);
}

// The client names what its player did; the host reads the rest itself (patterns #8): a wake it saw, of the amount its
// own reputation gives; a follower in the swing's reach; the visit ship in the photo's, paid once.
void OnIntent(N::Session& session, int slot, const N::ArirRepIntentPayload& p) {
    if (session.role() != N::Role::Host || slot <= 0 || slot >= coop::players::kMaxPeers || RedOpen()) return;
    const auto now = N::RefusalTally::Clock::now();
    g_refusals.Flush(now);
    const uint8_t sl = static_cast<uint8_t>(slot);
    const char* refused = nullptr;
    float amount = p.rep;
    if (!session.IsSlotWorldReady(slot)) refused = "not world-ready";
    else if (!g_bucket[slot].Take(kBudget, Now())) refused = "past the slot's budget";
    else if (p.cause == C::kWake) {
        amount = WakeAmount();
        const bool woke = g_resting[slot] || (g_wokeAt[slot] && Now() - g_wokeAt[slot] <= kWakeAskMs);
        if (!woke) refused = "a wake the host did not see";
        else if (g_wakeTaken[slot]) refused = "this rest's wake has paid";
        else if (amount == 0.f) refused = "a wake at a tier that moves nothing";
        else g_wakeTaken[slot] = true;
    } else if (p.cause == C::kSwing) {
        amount = -2.f;
        if (!NearSlot(session, slot, L"npc_arirFollower_C", kSwingReachCm)) refused = "a swing with no follower in reach";
    } else if (p.cause == C::kShipPhoto) {
        amount = 15.f;
        if (g_shipPhotoGranted) refused = "the ship's photo has paid";
        else if (!NearSlot(session, slot, L"arirShipAppear_C", kPhotoReachCm)) refused = "a photo with no visit ship in range";
    } else {
        refused = "an unknown cause";
    }
    if (refused) {
        g_refusals.Note(sl, refused, now);
        return;
    }
    if (p.cause == C::kShipPhoto) g_shipPhotoGranted = true;
    UE_LOGI("arir_rep: slot %d's change %+.0f (cause %u) made on the host (ran=%d)", slot, amount, p.cause,
            AddRep(amount) ? 1 : 0);
}

bool OnCue(const N::EventCuePayload& p) {
    if (p.cueId != kCueArirRep) return false;
    N::Session* const s = g_session.load(std::memory_order_acquire);
    if (!s || s->role() != N::Role::Client || !std::isfinite(p.x) || p.x < -1000.f || p.x > 1000.f) return true;
    float* rep = RepField();
    if (!rep) {
        UE_LOGW("arir_rep: the host's reputation %.2f came before this world's save slot -- not applied", p.x);
        return true;
    }
    *rep = p.x;
    UE_LOGI("arir_rep: the host's reputation %.2f applied", p.x);
    return true;
}

void OnDisconnect() {
    g_shipPhotoGranted = false;
    for (N::IntentBucket& b : g_bucket) b.Reset();
    for (int i = 0; i < coop::players::kMaxPeers; ++i) g_wokeAt[i] = 0, g_resting[i] = g_wakeTaken[i] = false;
    g_refusals.Clear();
    g_haveSent = false;
    g_sent = 0.f;
    g_session.store(nullptr, std::memory_order_release);
}

}  // namespace coop::arir_rep_sync
