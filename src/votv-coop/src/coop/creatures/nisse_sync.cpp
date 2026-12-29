// coop/creatures/nisse_sync.cpp -- see coop/creatures/nisse_sync.h.
//
// 0.9.0n. prop_xmastree_C::ReceiveTick marks `sleptThroughMidnight` while its player sleeps past midnight.
// prop_xmastree_C::woken (bedEvent_C's wake, cig_C) returns unless that mark is set, clears it, checks the gamemode's
// time, returns if a nisse_soul_C stands, then mints three tomtenisse_C beside the tree (one with `gift`, one `blu`)
// and runs fillBoots. Its tick runs spawnGifts (four prop_xmasgift_C about the tree) once, when the hour turns 0
// while its machine's player sleeps. tomtenisse_C's BeginPlay: with `gift`, a prop_xmasgift_C minted and attached to
// `presentattach`, the anim's `carry` set, material 1 invisible and 0 inst_tomtenisse1; with `blu`, material 1 invisible and
// 0 inst_tomtenisse2; with a `pickup` (the soul's thief), that prop attached and `carry` set. scatter (its sight's fright)
// and dropGift (its end) detach `giftobject` and clear `carry`; scatter keeps it while `keepgift`.

#include "coop/creatures/nisse_sync.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/element/registry.h"
#include "coop/net/protocol.h"
#include "coop/net/refusal_tally.h"
#include "coop/net/session.h"
#include "coop/player/roster_ledger.h"
#include "coop/player/sleep_sync.h"
#include "coop/world/anomaly_ask.h"

#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_component.h"
#include "ue_wrap/facts/function_row.h"
#include "ue_wrap/world/daynightcycle.h"
#include "ue_wrap/world/world_instances.h"

#include <windows.h>

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <vector>

namespace coop::nisse_sync {
namespace {

namespace N  = coop::net;
namespace R  = ue_wrap::reflection;
namespace sg = ue_wrap::script_gate;

UE_FACT_FN(kRowWoken, "nisse_sync", L"prop_xmastree_C", L"woken", Declared);
UE_FACT_FN(kRowGifts, "nisse_sync", L"prop_xmastree_C", L"spawnGifts", Declared);
UE_FACT_FN(kRowNisseBegin, "nisse_sync", L"tomtenisse_C", L"ReceiveBeginPlay", Declared);
UE_FACT_FN(kRowNisseScatter, "nisse_sync", L"tomtenisse_C", L"scatter", Declared);
UE_FACT_FN(kRowNisseDrop, "nisse_sync", L"tomtenisse_C", L"dropGift", Declared);

constexpr const wchar_t* kTreeClass = L"prop_xmastree_C";
constexpr int kTagWoken = 0x4E495357;   // 'NISW'
constexpr int kTagGifts = 0x4E495347;   // 'NISG'
constexpr int kTagBegin = 0x4E495342;   // 'NISB'
constexpr int kTagDrop = 0x4E495344;    // 'NISD'
constexpr float kMatchCm = 300.f;       // a cue's place names the Nisse standing within this of it

std::atomic<N::Session*> g_session{nullptr};
bool g_watched = false;
bool g_giftsWatched = false;
int32_t g_giftDay = -1;                 // HOST: the day number whose gifts were given
uint32_t g_giftsAsked = 0, g_giftsRun = 0, g_giftsRefused = 0;
N::RefusalTally g_refusals{"nisse"};

// HOST: each client's rest as the host's clock saw it. The tree wakes for a rest that crossed midnight: the day number
// (timeZ.Z, which the day roll at midnight increments) at the rest's start differs from the one at its end.
constexpr uint64_t kWakeAskMs = 30000;   // a wake ask belongs to a wake this recent
struct Rest {
    int32_t startDay = -1;   // -1: no rest seen this session
    int32_t endDay = -1;     // -1: still resting
    uint64_t endMs = 0;
    bool woke = false;       // this rest's wake ask was taken
};
coop::roster_ledger::PerSlotState<Rest> g_rest;

int32_t Today() {
    int32_t h = 0, m = 0, day = -1;
    return ue_wrap::daynightcycle::ReadTimeZ(h, m, day) ? day : -1;
}

void OnPeerRest(int slot, N::SleepPeerState state) {
    if (slot < 1 || slot >= static_cast<int>(N::kMaxPeers)) return;
    Rest& r = g_rest[slot];
    if (state != N::SleepPeerState::Awake) {
        if (r.startDay < 0 || r.endDay >= 0) r = Rest{Today(), -1, 0, false};   // a new rest (Resting <-> Dreaming is one)
    } else if (r.startDay >= 0 && r.endDay < 0) {
        r.endDay = Today();
        r.endMs = ::GetTickCount64();
    }
}

// Why a client's midnight wake is refused, or null: the host saw no rest of its that crossed midnight, ended now or
// still going, or this rest's wake was asked already.
const char* WakeRefusal(uint8_t slot) {
    const Rest& r = g_rest[slot];
    if (r.startDay < 0) return "no rest of the slot was seen";
    if (r.woke) return "this rest's wake was asked already";
    const bool resting = r.endDay < 0;   // the wake's rest report may come after the ask
    if (!resting && ::GetTickCount64() - r.endMs > kWakeAskMs) return "the slot's last wake is old";
    const int32_t end = resting ? Today() : r.endDay;
    if (end < 0) return "the host's clock does not read";
    if (end == r.startDay) return "the slot's rest did not cross midnight";
    return nullptr;
}
bool g_lookWatched = false;
// CLIENT: a look cue that came before its Nisse's copy (the host sends the look at its begin play, the lane its birth later);
// put on the copy whose begin play stands at its place, or dropped after kHeldMs.
struct Held {
    uint32_t cue;
    ue_wrap::FVector at;
    uint64_t ms;
};
std::vector<Held> g_held;
constexpr uint64_t kHeldMs = 10000;
constexpr size_t kHeldMax = 32;
uint32_t g_looksSent = 0, g_looksShown = 0, g_dropsSent = 0, g_dropsShown = 0;

namespace E = ue_wrap::engine;

N::Session* HostLive() {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    return s && s->running() && s->connected() && s->role() == N::Role::Host ? s : nullptr;
}

bool IsNisse(void* o) { return o && R::IsLive(o) && R::NameEquals(R::NameOf(R::ClassOf(o)), kNisseClass); }

bool Bool(void* o, const wchar_t* name) {
    int32_t off = -1;
    uint8_t mask = 0;
    return o && R::FindBoolProperty(R::ClassOf(o), name, off, mask) && off >= 0 && (static_cast<uint8_t*>(o)[off] & mask);
}

void* Obj(void* o, const wchar_t* name) {
    const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), name) : -1;
    void* const v = off >= 0 ? *reinterpret_cast<void**>(static_cast<uint8_t*>(o) + off) : nullptr;
    return v && R::IsLive(v) ? v : nullptr;
}

void SendAt(N::Session& s, uint32_t cue, void* nisse) {
    ue_wrap::FVector at{};
    if (!E::TryGetActorLocation(nisse, at)) return;
    N::EventCuePayload p{};
    p.cueId = cue;
    p.x = at.X;
    p.y = at.Y;
    p.z = at.Z;
    s.SendReliable(N::ReliableKind::EventCue, &p, sizeof(p));
}

uint64_t NowMs() {
    return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());
}

bool Apply(void* nisse, uint32_t cue);
bool ApplyThief(void* n, uint32_t eid);
struct ThiefHeld {
    uint32_t eid;
    float x, y;
    uint64_t ms;
};
std::vector<ThiefHeld> g_thief;


// CLIENT: a Nisse's copy began play; the looks held for its place are put on it.
void TakeHeld(void* nisse) {
    if (g_held.empty()) return;
    ue_wrap::FVector p{};
    if (!E::TryGetActorLocation(nisse, p)) return;
    const uint64_t now = NowMs();
    for (size_t i = 0; i < g_held.size();) {
        const Held& h = g_held[i];
        const float dx = p.X - h.at.X, dy = p.Y - h.at.Y, dz = p.Z - h.at.Z;
        const bool here = dx * dx + dy * dy + dz * dz <= kMatchCm * kMatchCm;
        if (here) UE_LOGI("nisse: the held cue %u put on the copy born here (ok=%d)", h.cue, Apply(nisse, h.cue) ? 1 : 0);
        if (here || now - h.ms > kHeldMs) g_held.erase(g_held.begin() + static_cast<std::ptrdiff_t>(i));
        else ++i;
    }
    for (size_t i = 0; i < g_thief.size();) {
        const ThiefHeld& h = g_thief[i];
        const bool here = (p.X - h.x) * (p.X - h.x) + (p.Y - h.y) * (p.Y - h.y) <= kMatchCm * kMatchCm;
        if (here) UE_LOGI("nisse: the held thief's prop put on the copy born here (ok=%d)", ApplyThief(nisse, h.eid) ? 1 : 0);
        if (here || now - h.ms > kHeldMs) g_thief.erase(g_thief.begin() + static_cast<std::ptrdiff_t>(i));
        else ++i;
    }
}

// HOST: a Nisse began play; its look, which its minter set before its birth, is sent. CLIENT: a copy began play.
void OnBeginPost(const sg::Call& c) {
    if (c.tag != kTagBegin || !IsNisse(c.object)) return;
    N::Session* const s = HostLive();
    if (!s) {
        N::Session* const cs = g_session.load(std::memory_order_acquire);
        if (cs && cs->running() && cs->role() == N::Role::Client) TakeHeld(c.object);
        return;
    }
    const bool gift = Bool(c.object, L"gift");
    const bool blu = Bool(c.object, L"blu");
    const bool carry = Obj(c.object, L"giftobject") != nullptr;
    if (!blu && !carry) return;
    if (blu) SendAt(*s, kCueBlue, c.object);
    if (carry) SendAt(*s, gift ? kCueGift : kCueCarry, c.object);
    ue_wrap::FVector at{};
    const coop::element::ElementId pe =
        carry && !gift ? coop::element::Registry::Get().EidForActor(Obj(c.object, L"giftobject")) : coop::element::kInvalidId;
    if (pe != coop::element::kInvalidId && pe < (1u << 24) && E::TryGetActorLocation(c.object, at)) {
        N::EventCuePayload p{};
        p.cueId = kCueThiefProp;
        p.x = static_cast<float>(pe);   // exact below 2^24
        p.y = at.X;
        p.z = at.Y;
        s->SendReliable(N::ReliableKind::EventCue, &p, sizeof(p));
    }
    ++g_looksSent;
    UE_LOGI("nisse: the host's Nisse began play (gift=%d blu=%d carries=%d) -- its look sent", gift ? 1 : 0, blu ? 1 : 0,
            carry ? 1 : 0);
}

// HOST: a Nisse drops what it carries: scatter (unless it keeps it) or dropGift.
sg::Verdict OnDropPre(const sg::Call& c) {
    N::Session* const s = HostLive();
    if (c.tag != kTagDrop || !s || !IsNisse(c.object) || !Obj(c.object, L"giftobject")) return sg::Verdict::Run;
    if (Bool(c.object, L"keepgift") && R::NameEquals(R::NameOf(c.function), L"scatter")) return sg::Verdict::Run;
    SendAt(*s, kCueDrop, c.object);
    ++g_dropsSent;
    UE_LOGI("nisse: the host's Nisse dropped what it carried -- sent (#%u)", g_dropsSent);
    return sg::Verdict::Run;
}

// CLIENT: the Nisse standing nearest `at`, within kMatchCm.
void* NisseAt(const ue_wrap::FVector& at) {
    void* best = nullptr;
    float bestD = kMatchCm * kMatchCm;
    for (void* n : ue_wrap::object_index::InstancesOf(kNisseClass)) {
        ue_wrap::FVector p{};
        if (!n || !R::IsLive(n) || R::NameStartsWith(R::NameOf(n), L"Default__") || !E::TryGetActorLocation(n, p)) continue;
        const float d = (p.X - at.X) * (p.X - at.X) + (p.Y - at.Y) * (p.Y - at.Y) + (p.Z - at.Z) * (p.Z - at.Z);
        if (d < bestD) {
            bestD = d;
            best = n;
        }
    }
    return best;
}

// The loaded material of `name`, cached by the caller.
void* MaterialNamed(const wchar_t* name) {
    for (const wchar_t* cls : {L"MaterialInstanceConstant", L"Material"})
        for (void* o : ue_wrap::object_index::InstancesOf(cls))
            if (o && R::IsLive(o) && R::NameEquals(R::NameOf(o), name)) return o;
    return nullptr;
}

bool SetMaterial(void* mesh, int32_t index, void* material) {
    ue_wrap::ParamFrame f(mesh && material ? R::FindDispatchFunctionCached(R::ClassOf(mesh), L"SetMaterial") : nullptr);
    return f.valid() && f.Set<int32_t>(L"ElementIndex", index) && f.Set<void*>(L"Material", material) && ue_wrap::Call(mesh, f);
}

void* Mesh(void* nisse) {
    static R::InstanceOffset s_mesh(L"Mesh");
    const int32_t off = nisse ? s_mesh.Of(nisse) : -1;
    void* const m = off >= 0 ? *reinterpret_cast<void**>(static_cast<uint8_t*>(nisse) + off) : nullptr;
    return m && R::IsLive(m) ? m : nullptr;
}

// The look of the Nisse's minter: material 1 invisible and 0 the instance named.
bool WearLook(void* nisse, const wchar_t* inst) {
    void* const mesh = Mesh(nisse);
    return SetMaterial(mesh, 1, MaterialNamed(L"invisible")) && SetMaterial(mesh, 0, MaterialNamed(inst));
}

bool SetCarry(void* nisse, bool carry) {
    void* const mesh = Mesh(nisse);
    ue_wrap::ParamFrame g(mesh ? R::FindDispatchFunctionCached(R::ClassOf(mesh), L"GetAnimInstance") : nullptr);
    void* const anim = g.valid() && ue_wrap::Call(mesh, g) ? g.Get<void*>(L"ReturnValue") : nullptr;
    int32_t off = -1;
    uint8_t mask = 0;
    if (!anim || !R::IsLive(anim) || !R::FindBoolProperty(R::ClassOf(anim), L"carry", off, mask) || off < 0) return false;
    uint8_t* const b = static_cast<uint8_t*>(anim) + off;
    *b = static_cast<uint8_t>(carry ? (*b | mask) : (*b & ~mask));
    return true;
}

void SetCollision(void* actor, bool on) {
    ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(actor), L"SetActorEnableCollision"));
    if (f.valid() && f.Set<bool>(L"bNewActorEnableCollision", on)) ue_wrap::Call(actor, f);
}

// CLIENT: the gift the host's gift Nisse carries is a prop here too, left where it was born: the copy of it standing
// nearest the Nisse's `presentattach`, within kMatchCm, is attached there as the Nisse's own begin play attaches it, and
// kept in the copy's `giftobject` for its drop.
// The vengeful soul's thief Nisse is born 25 cm above a prop of any class it took (its `pickup`), which its begin play
// attaches as a gift: its copy holds the copy of that prop standing nearest its body, within kMatchCm.
bool HoldThis(void* nisse, void* best);

bool HoldGift(void* nisse, bool anyProp = false) {
    void* const hand = Obj(nisse, L"presentattach");
    ue_wrap::FVector at{};
    if (!hand || !(anyProp ? E::TryGetActorLocation(nisse, at) : E::TryGetComponentLocation(hand, at))) return false;
    void* best = nullptr;
    float bestD = kMatchCm * kMatchCm;
    std::vector<void*> cands;
    if (anyProp) {
        std::vector<coop::element::Registry::ActorIdPair> props;
        coop::element::Registry::Get().SnapshotActorsByType(coop::element::ElementType::Prop, props);
        for (const auto& pr : props) cands.push_back(pr.actor);
    } else {
        cands = ue_wrap::object_index::InstancesOf(L"prop_xmasgift_C");
    }
    for (void* g : cands) {
        ue_wrap::FVector p{};
        if (!g || !R::IsLive(g) || R::NameStartsWith(R::NameOf(g), L"Default__") || !E::TryGetActorLocation(g, p)) continue;
        const float d = (p.X - at.X) * (p.X - at.X) + (p.Y - at.Y) * (p.Y - at.Y) + (p.Z - at.Z) * (p.Z - at.Z);
        if (d < bestD) {
            bestD = d;
            best = g;
        }
    }
    return best && HoldThis(nisse, best);
}

// CLIENT: `prop` is attached to the copy's `presentattach`, as its own begin play attaches its gift, and kept in its
// `giftobject` for its drop.
bool HoldThis(void* nisse, void* best) {
    void* const hand = Obj(nisse, L"presentattach");
    const int32_t off = R::FindPropertyOffset(R::ClassOf(nisse), L"giftobject");
    if (!hand || !best || off < 0) return false;
    SetCollision(best, false);
    ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(best), L"K2_AttachToComponent"));
    const bool ok = f.valid() && f.Set<void*>(L"Parent", hand) && f.Set<uint8_t>(L"LocationRule", 1) &&
                    f.Set<uint8_t>(L"RotationRule", 1) && f.Set<uint8_t>(L"ScaleRule", 1) &&
                    f.Set<bool>(L"bWeldSimulatedBodies", true) && ue_wrap::Call(best, f);
    if (ok) *reinterpret_cast<void**>(static_cast<uint8_t*>(nisse) + off) = best;
    return ok;
}

// CLIENT: the copy lets go of the gift it holds; the host's prop lane places it from then on.
void DropGift(void* nisse) {
    void* const gift = Obj(nisse, L"giftobject");
    if (!gift) return;
    ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(gift), L"K2_DetachFromActor"));
    if (f.valid() && f.Set<uint8_t>(L"LocationRule", 1) && f.Set<uint8_t>(L"RotationRule", 1) &&
        f.Set<uint8_t>(L"ScaleRule", 1))
        ue_wrap::Call(gift, f);
    SetCollision(gift, true);
    *reinterpret_cast<void**>(static_cast<uint8_t*>(nisse) + R::FindPropertyOffset(R::ClassOf(nisse), L"giftobject")) = nullptr;
}

// CLIENT: the host's thief carries the prop of element `eid`: its copy holds that prop's copy (in place of the nearest
// one HoldGift took). A cue before the copy's birth waits for it.
bool ApplyThief(void* n, uint32_t eid) {
    void* const prop = coop::element::LiveActorOfType(static_cast<coop::element::ElementId>(eid), coop::element::ElementType::Prop);
    if (!prop) return false;
    if (Obj(n, L"giftobject") == prop) return true;
    DropGift(n);
    return HoldThis(n, prop);
}

void* NisseAt2D(float x, float y) {
    void* best = nullptr;
    float bestD = kMatchCm * kMatchCm;
    for (void* o : ue_wrap::object_index::InstancesOf(kNisseClass)) {
        ue_wrap::FVector p{};
        if (!IsNisse(o) || !E::TryGetActorLocation(o, p)) continue;
        const float d = (p.X - x) * (p.X - x) + (p.Y - y) * (p.Y - y);
        if (d < bestD) {
            bestD = d;
            best = o;
        }
    }
    return best;
}

bool Apply(void* n, uint32_t cue) {
    bool ok = false;
    switch (cue) {
        case kCueBlue: ok = WearLook(n, L"inst_tomtenisse2"); break;
        case kCueGift: {
            const bool held = HoldGift(n);
            ok = WearLook(n, L"inst_tomtenisse1") && SetCarry(n, true);
            UE_LOGI("nisse: the gift Nisse's copy holds the host's gift here (ok=%d)", held ? 1 : 0);
            break;
        }
        case kCueCarry: {
            const bool held = HoldGift(n, true);
            ok = SetCarry(n, true);
            UE_LOGI("nisse: the thief Nisse's copy holds the copy of its prop here (ok=%d)", held ? 1 : 0);
            break;
        }
        default:
            DropGift(n);
            ok = SetCarry(n, false);
            break;
    }
    if (cue == kCueDrop) ++g_dropsShown;
    else ++g_looksShown;
    return ok;
}

bool IsClient() {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    return s && s->role() == N::Role::Client;
}

// The tree's night mark: its byte and mask, or false.
bool Mark(void* tree, uint8_t*& byte, uint8_t& mask) {
    int32_t off = -1;
    if (!tree || !R::FindBoolProperty(R::ClassOf(tree), L"sleptThroughMidnight", off, mask)) return false;
    byte = static_cast<uint8_t*>(tree) + off;
    return true;
}

// CLIENT: the tree's wake is the host's; a marked night is asked of it.
sg::Verdict OnWokenPre(const sg::Call& call) {
    if (call.tag != kTagWoken || !IsClient()) return sg::Verdict::Run;
    uint8_t* byte = nullptr;
    uint8_t mask = 0;
    if (Mark(call.object, byte, mask) && (*byte & mask)) {
        *byte = static_cast<uint8_t>(*byte & ~mask);
        const bool sent = coop::anomaly_ask::Send(N::kAnomalyAskNisseWoken, 0.f, 0.f, 0.f);
        UE_LOGI("nisse: this client's player woke through midnight with the tree up -- asked of the host (sent=%d)",
                sent ? 1 : 0);
    }
    return sg::Verdict::Cancel;
}

// [dev] gifts_furfur_off, the xmasgifts drill's red arm: a client's gifts are refused unasked and the host's run each time.
bool GiftsOff() {
    static const bool v = coop::config::ResolveFlag(::coop::config_registry::rows::gifts_furfur_off);
    return v;
}

// The tree's gifts. CLIENT: cancelled, and asked of the host. HOST: once a day number, by its own sleep or an ask.
sg::Verdict OnGiftsPre(const sg::Call& call) {
    if (call.tag != kTagGifts) return sg::Verdict::Run;
    N::Session* const s = g_session.load(std::memory_order_acquire);
    if (!s || !s->connected()) return sg::Verdict::Run;
    if (IsClient()) {
        if (GiftsOff()) return sg::Verdict::Cancel;
        ++g_giftsAsked;
        const bool sent = coop::anomaly_ask::Send(N::kAnomalyAskTreeGifts, 0.f, 0.f, 0.f);
        UE_LOGI("nisse: this client's player slept through midnight with the tree up -- its gifts asked of the host "
                "(sent=%d)", sent ? 1 : 0);
        return sg::Verdict::Cancel;
    }
    if (GiftsOff()) return sg::Verdict::Run;
    int32_t h = 0, m = 0, day = -1;
    if (!ue_wrap::daynightcycle::ReadSavedTime(h, m, day)) return sg::Verdict::Run;
    if (day == g_giftDay) {
        ++g_giftsRefused;
        UE_LOGI("nisse: the tree's gifts of day %d were given already -- refused", day);
        return sg::Verdict::Cancel;
    }
    g_giftDay = day;
    ++g_giftsRun;
    UE_LOGI("nisse: the tree's gifts of day %d run on the host", day);
    return sg::Verdict::Run;
}

}  // namespace

bool LookActive() {
    static const bool off = coop::config::ResolveFlag(::coop::config_registry::rows::nisse_look_off);
    return !off;
}

void Install(N::Session* session) {
    g_session.store(session, std::memory_order_release);
    coop::sleep_sync::SubscribePeerRest(&OnPeerRest);
    if (!g_watched && (g_watched = sg::WatchName(kRowWoken, kTagWoken, &OnWokenPre, nullptr)))
        UE_LOGI("nisse: the Christmas tree's wake is watched");
    if (!g_giftsWatched && (g_giftsWatched = sg::WatchName(kRowGifts, kTagGifts, &OnGiftsPre, nullptr)))
        UE_LOGI("nisse: the Christmas tree's gifts are watched");
    if (!g_lookWatched && LookActive()) {
        const bool b = sg::WatchName(kRowNisseBegin, kTagBegin, nullptr, &OnBeginPost);
        const bool sc = b && sg::WatchName(kRowNisseScatter, kTagDrop, &OnDropPre, nullptr);
        const bool d = sc && sg::WatchName(kRowNisseDrop, kTagDrop, &OnDropPre, nullptr);
        if ((g_lookWatched = d)) UE_LOGI("nisse: a Nisse's birth and drops are watched");
    }
    if (!g_watched || !g_giftsWatched || (LookActive() && !g_lookWatched))
        UE_LOGE("nisse: the gate took no watch on the tree's wake or gifts or a Nisse's birth and drops");
}

void Tick() { g_refusals.Flush(N::RefusalTally::Clock::now()); }

bool OnCue(const N::EventCuePayload& p) {
    if (p.cueId == kCueThiefProp) {
        if (!LookActive() || !std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z) || p.x < 1.f) return true;
        const uint32_t eid = static_cast<uint32_t>(p.x);
        if (void* const n = NisseAt2D(p.y, p.z)) {
            UE_LOGI("nisse: the thief's prop eid %u held by the copy here (ok=%d)", eid, ApplyThief(n, eid) ? 1 : 0);
        } else if (g_thief.size() < kHeldMax) {
            g_thief.push_back(ThiefHeld{eid, p.y, p.z, NowMs()});
        }
        return true;
    }
    if (p.cueId < kCueBlue || p.cueId > kCueDrop) return false;
    if (!LookActive() || !std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return true;
    void* const n = NisseAt(ue_wrap::FVector{p.x, p.y, p.z});
    if (!n) {
        if (p.cueId == kCueDrop || g_held.size() >= kHeldMax) {
            UE_LOGW("nisse: the host's Nisse cue %u at (%.0f, %.0f, %.0f) and no Nisse stands there here", p.cueId, p.x, p.y,
                    p.z);
            return true;
        }
        g_held.push_back(Held{p.cueId, ue_wrap::FVector{p.x, p.y, p.z}, NowMs()});
        UE_LOGI("nisse: the host's Nisse cue %u came before its copy -- held for the copy's birth", p.cueId);
        return true;
    }
    UE_LOGI("nisse: the host's Nisse cue %u put on the copy here (ok=%d)", p.cueId, Apply(n, p.cueId) ? 1 : 0);
    return true;
}

void OnWokenAsk(uint8_t slot) {
    if (slot < 1 || slot >= N::kMaxPeers) return;
    if (const char* why = WakeRefusal(slot)) {
        g_refusals.Note(slot, why, N::RefusalTally::Clock::now());
        return;
    }
    g_rest[slot].woke = true;
    void* tree[1];
    if (ue_wrap::world_instances::Find(kTreeClass, tree, 1) < 1 || !tree[0] || !R::IsLive(tree[0])) {
        UE_LOGW("nisse: slot %u woke through midnight -- refused: no Christmas tree stands here", slot);
        return;
    }
    uint8_t* byte = nullptr;
    uint8_t mask = 0;
    if (!Mark(tree[0], byte, mask)) return;
    *byte = static_cast<uint8_t>(*byte | mask);
    ue_wrap::ParamFrame pf(R::FindDispatchFunction(R::ClassOf(tree[0]), L"woken", nullptr));
    const bool ran = pf.valid() && ue_wrap::Call(tree[0], pf);
    UE_LOGI("nisse: slot %u woke through midnight -- the host's tree woke (ran=%d)", slot, ran ? 1 : 0);
}

void OnGiftsAsk(uint8_t slot) {
    if (slot < 1 || slot >= N::kMaxPeers) return;
    // The gifts come at midnight to a sleeper; the host's once-a-day check is in OnGiftsPre.
    if (coop::sleep_sync::PeerState(slot) == N::SleepPeerState::Awake) {
        ++g_giftsRefused;
        g_refusals.Note(slot, "gifts asked by a slot that is awake", N::RefusalTally::Clock::now());
        return;
    }
    void* tree[1];
    if (ue_wrap::world_instances::Find(kTreeClass, tree, 1) < 1 || !tree[0] || !R::IsLive(tree[0])) {
        UE_LOGW("nisse: slot %u slept through midnight -- its gifts refused: no Christmas tree stands here", slot);
        return;
    }
    ue_wrap::ParamFrame pf(R::FindDispatchFunction(R::ClassOf(tree[0]), L"spawnGifts", nullptr));
    const bool ran = pf.valid() && ue_wrap::Call(tree[0], pf);
    UE_LOGI("nisse: slot %u slept through midnight -- the host's tree was asked its gifts (ran=%d)", slot, ran ? 1 : 0);
}

uint32_t DevGiftsAsked() { return g_giftsAsked; }
uint32_t DevGiftsRun() { return g_giftsRun; }
uint32_t DevGiftsRefused() { return g_giftsRefused; }
uint32_t DevLooksSent() { return g_looksSent; }
uint32_t DevLooksShown() { return g_looksShown; }
uint32_t DevDropsSent() { return g_dropsSent; }
uint32_t DevDropsShown() { return g_dropsShown; }

void OnDisconnect() {
    g_session.store(nullptr, std::memory_order_release);
    g_held.clear();
    g_thief.clear();
    g_giftDay = -1;
    for (int i = 0; i < g_rest.size(); ++i) g_rest[i] = Rest{};
    g_refusals.Clear();
}

}  // namespace coop::nisse_sync
