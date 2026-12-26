// coop/props/prop_act_charger.cpp -- the battery charger (prop_batteryCharger_C), on the prop-verb lane.
//
// 0.9.0n. The charger holds four rechargeable batteries as charges, b1..b4 (-1 empty), and its ReceiveTick raises each by a third a
// second, shared among the batteries in it (`plugged`), while it is `powered`. A press (actionOptionIndex, action 4, into putIn) on
// the slot looked at puts the held rechargeable battery there and destroys it, or takes the slot's battery into the presser's
// inventory. The host owns the slots: a client's press is asked, replayed on its own copy at the grant (its hand and its inventory
// are there) and written on the host's at the commit, so a refused put leaves the battery in its hand. The slots, the count and the
// power are the charger's state, told when one changes and at each whole point of a charge; a client's own tick is refused. Game
// thread.

#include "prop_act_kit.h"  // co-located private header

#include "coop/element/element.h"
#include "coop/element/registry.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/player/hand_item.h"
#include "coop/player/hand_spend.h"
#include "coop/player/players_registry.h"
#include "coop/props/prop_act_families.h"
#include "coop/props/prop_act_judge.h"
#include "coop/props/prop_act_request.h"
#include "coop/props/prop_act_state.h"

#include "ue_wrap/actors/prop_use.h"
#include "ue_wrap/core/component_calls.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_mainplayer.h"
#include "ue_wrap/facts/function_row.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>
#include <string>

namespace coop::prop_act_charger {
namespace {

namespace N  = coop::net;
namespace R  = ue_wrap::reflection;
namespace E  = ue_wrap::engine;
namespace EL = coop::element;
namespace sg = ue_wrap::script_gate;
namespace RQ = coop::prop_act_request;
namespace PF = coop::prop_act_families;
namespace K  = coop::prop_act_kit;
namespace CC = ue_wrap::component_calls;
using coop::prop_act_host::Tally;

UE_FACT_FN(kRowTick, "prop_act_charger", L"prop_batteryCharger_C", L"ReceiveTick", Declared);
UE_FACT_FN(kRowAction, "prop_act_charger", L"prop_batteryCharger_C", L"actionOptionIndex", Declared);
// The charger's redraw follows each cord in or out and a full battery; a press moves `plugged` after it, so the press tells too.
UE_FACT_FN(kRowUpd, "prop_act_charger", L"prop_batteryCharger_C", L"upd", Declared);
constexpr int kTag = 0x42434847;   // 'BCHG'

constexpr uint8_t kOpPut = 1, kOpTake = 2, kActUse = 4;
constexpr int kSlots = 4;
constexpr const wchar_t* kSlotName[kSlots] = {L"b1", L"b2", L"b3", L"b4"};
constexpr const wchar_t* kBattery = L"prop_batts_acc_C";   // the one battery a charger takes
constexpr const wchar_t* kClasses[] = {L"prop_batteryCharger_C", nullptr};
constexpr uint8_t kStateLen = kSlots * sizeof(float) + 2;   // the charges, `plugged`, `powered`

uint32_t EidOf(void* o) { return static_cast<uint32_t>(EL::Registry::Get().EidForActor(o)); }

void* Held(void* local) {
    E::MainPlayerGrabState g{};
    return local && E::ReadMainPlayerGrabState(local, g) ? g.holdingActor : nullptr;
}

// ---- the client's half ----

sg::Verdict PreTick(const sg::Call& c) { return c.object && K::IsClient() ? sg::Verdict::Cancel : sg::Verdict::Run; }

void PostTell(const sg::Call& c) {
    if (c.object && K::IsHost()) coop::prop_act_state::Changed(c.object);
}

sg::Verdict PreAction(const sg::Call& c) {
    N::Session* const s = K::Linked();
    if (!s || !c.object || K::ActionOf(c) != kActUse) return sg::Verdict::Run;
    if (s->role() == N::Role::Host) return RQ::internal::HostPre(c.object);
    if (RQ::internal::ReplayingTarget(c.object)) return sg::Verdict::Run;
    EL::ElementId eid = EL::kInvalidId;
    const int32_t* const look = K::IntAt(c.object, L"lookingAt");
    if (!look || *look < 0 || *look >= kSlots || !PF::SharedTarget(c.object, EL::ElementType::Prop, eid)) return sg::Verdict::Run;
    const float* const charge = K::FloatAt(c.object, kSlotName[*look]);
    if (!charge) return sg::Verdict::Run;
    uint8_t arg[1 + sizeof(float)] = {static_cast<uint8_t>(*look)};
    if (*charge >= 0.f) {
        K::Ask(c.object, EL::ElementType::Prop, N::PropActFamily::BatteryCharger, kOpTake, arg, 1);
        return sg::Verdict::Cancel;
    }
    void* const local = coop::players::Registry::Get().Local();
    void* const held = Held(local);
    const float* const energy = K::IsKind(held, kBattery) ? K::FloatAt(held, L"energy") : nullptr;
    if (!energy) return sg::Verdict::Run;   // the game's own hint: it needs a battery
    const float in = std::clamp(*energy, 0.f, 100.f);
    std::memcpy(arg + 1, &in, sizeof(in));
    coop::hand_item::AnnounceHeldNow(*s, local, held);   // the hold goes ahead of the ask
    K::Ask(c.object, EL::ElementType::Prop, N::PropActFamily::BatteryCharger, kOpPut, arg, sizeof(arg));
    return sg::Verdict::Cancel;
}

// The press as the player made it, on the slot it was asked for: the look may have moved since.
bool RunVerb(void* target, void* local, const PF::Verb& verb) {
    int32_t* const look = K::IntAt(target, L"lookingAt");
    if (!look) return false;
    const int32_t was = *look;
    *look = static_cast<uint8_t>(verb[1]);
    ue_wrap::FVector at{};
    E::TryGetActorLocation(target, at);
    const bool ran = ue_wrap::prop_use::CallActionOptionIndex(target, local, nullptr, at, kActUse, nullptr);
    *look = was;
    return ran;
}

uint8_t CommitWord(void* target, const PF::Verb& verb) {
    const float* const charge = K::FloatAt(target, kSlotName[static_cast<uint8_t>(verb[1]) % kSlots]);
    return charge && (*charge >= 0.f) == (verb[0] == kOpPut) ? 1 : 0;
}

// ---- the host's half ----

struct Judged {
    uint8_t op = 0;
    uint8_t at = 0;
    float charge = 0.f;
};
Judged g_judged[N::kMaxPeers];

std::optional<Tally> Judge(N::Session& session, uint8_t slot, const N::PropActRequestPayload& req, void* target) {
    if (slot >= N::kMaxPeers) return Tally::FitFamilyArg;
    g_judged[slot] = Judged{};
    Judged j{static_cast<uint8_t>(req.verb[0]), static_cast<uint8_t>(req.verb[1])};
    std::memcpy(&j.charge, req.verb + 2, sizeof(j.charge));
    if ((j.op != kOpPut && j.op != kOpTake) || j.at >= kSlots || !K::ZeroFrom(req.verb, j.op == kOpPut ? 6 : 2)) return Tally::FitFamilyArg;
    if (!std::isfinite(j.charge) || j.charge < 0.f || j.charge > 100.f) return Tally::FitFamilyArg;
    const float* const now = K::FloatAt(target, kSlotName[j.at]);
    if (!now || !K::IntAt(target, L"plugged")) return Tally::FitFamilyUnread;
    if ((*now >= 0.f) == (j.op == kOpPut)) return Tally::FitFamilyRule;   // a full slot, or an empty one
    if (j.op == kOpPut) {
        coop::hand_item::ApplyOwedNow(session, slot);
        if (!coop::hand_item::HeldClassIsA(slot, kBattery)) return Tally::FitFamilyHand;
    }
    if (!coop::prop_act_judge::TakeBudget(static_cast<uint8_t>(N::PropActFamily::BatteryCharger), slot)) return Tally::FitFamilyBudget;
    g_judged[slot] = j;
    return std::nullopt;
}

std::optional<Tally> Apply(uint8_t slot, void* target) {
    const Judged j = slot < N::kMaxPeers ? g_judged[slot] : Judged{};
    float* const now = K::FloatAt(target, kSlotName[j.at]);
    int32_t* const plugged = K::IntAt(target, L"plugged");
    if (!j.op || !now || !plugged) return Tally::FitFamilyArg;
    if (j.op == kOpPut) {
        const std::wstring cls = coop::hand_item::HeldClass(slot);
        if (!coop::hand_spend::Spend(slot, cls.c_str(), 1)) return Tally::FitFamilyHand;
        *now = j.charge;
        ++*plugged;
    } else {
        *now = -1.f;
        --*plugged;
    }
    CC::CallParamlessNamed(target, L"upd");   // its POST tells every peer
    coop::prop_act_state::Changed(target);
    UE_LOGI("prop_act_charger: HOST slot %u's %s of slot %u on charger eid %u (charge %.1f)", static_cast<unsigned>(slot),
            j.op == kOpPut ? "put" : "take", static_cast<unsigned>(j.at), EidOf(target), *now);
    return std::nullopt;
}

void Aborted(uint8_t slot, void* target) {
    if (target) coop::prop_act_state::SendStateTo(slot, target);
}
void OnRelease(uint8_t slot) {
    if (slot < N::kMaxPeers) g_judged[slot] = Judged{};
}
void OnDisconnect() {
    for (Judged& j : g_judged) j = Judged{};
}

// ---- the state ----

bool Read(void* o, uint8_t* buf, uint8_t& len) {
    const int32_t* const plugged = K::IntAt(o, L"plugged");
    if (!plugged) return false;
    for (int i = 0; i < kSlots; ++i) {
        const float* const f = K::FloatAt(o, kSlotName[i]);
        if (!f) return false;
        const float v = std::clamp(*f, -1.f, 100.f);
        std::memcpy(buf + i * sizeof(float), &v, sizeof(v));
    }
    buf[kStateLen - 2] = static_cast<uint8_t>(std::clamp(*plugged, 0, kSlots));
    buf[kStateLen - 1] = K::GetBool(o, L"powered") ? 1 : 0;
    len = kStateLen;
    return true;
}

bool Write(void* o, const uint8_t* buf, uint8_t, bool) {
    int32_t* const plugged = K::IntAt(o, L"plugged");
    if (!plugged) return false;
    for (int i = 0; i < kSlots; ++i)
        if (float* const f = K::FloatAt(o, kSlotName[i])) std::memcpy(f, buf + i * sizeof(float), sizeof(*f));
    *plugged = buf[kStateLen - 2];
    K::SetBool(o, L"powered", buf[kStateLen - 1] != 0);
    CC::CallParamlessNamed(o, L"upd");   // the slots' meshes and lamps
    return true;
}

bool Valid(const uint8_t* buf, uint8_t len) {
    if (len != kStateLen || buf[kStateLen - 2] > kSlots || buf[kStateLen - 1] > 1) return false;
    for (int i = 0; i < kSlots; ++i) {
        float v = 0.f;
        std::memcpy(&v, buf + i * sizeof(float), sizeof(v));
        if (!std::isfinite(v) || v < -1.f || v > 100.f) return false;
    }
    return true;
}

// Told at each whole point of a charge, a slot filled or emptied, and the count or the power moved.
uint64_t Signature(const uint8_t* buf, uint8_t) {
    uint64_t h = static_cast<uint64_t>(buf[kStateLen - 2]) << 1 | buf[kStateLen - 1];
    for (int i = 0; i < kSlots; ++i) {
        float v = 0.f;
        std::memcpy(&v, buf + i * sizeof(float), sizeof(v));
        h = h << 8 | static_cast<uint8_t>(v < 0.f ? 0 : 1 + static_cast<int>(v));
    }
    return h;
}

constexpr const char* kDead = "a client's battery charger charges and gives on its own copy alone";
const PF::WatchDef kWatches[] = {{kRowAction, kTag, &PreAction, "a battery charger's slot", kDead, &PostTell},
                                 {kRowTick, kTag, &PreTick, "a battery charger's charge", kDead, &PostTell},
                                 {kRowUpd, kTag, nullptr, "a battery charger's redraw", kDead, &PostTell}};

const PF::Family kFamily = {
    .id = static_cast<uint8_t>(N::PropActFamily::BatteryCharger),
    .name = "battery charger",
    .target = EL::ElementType::Prop,
    .apply = PF::Apply::AtCommit,
    .watches = kWatches,
    .watchCount = sizeof(kWatches) / sizeof(kWatches[0]),
    .runVerb = &RunVerb,
    .commitWord = &CommitWord,
    .judge = &Judge,
    .applyAtCommit = &Apply,
    .aborted = &Aborted,
    .onRelease = &OnRelease,
    .onPeerGone = &OnRelease,
    .onDisconnect = &OnDisconnect,
    .budget = {6.0f, 3.0f},
    .reachUU = 400.0f,
    .stateKind = static_cast<uint8_t>(N::PropActFamily::BatteryCharger),
    .stateClasses = kClasses,
    .read = &Read,
    .write = &Write,
    .valid = &Valid,
    .signature = &Signature,
};
const PF::Registrar kRegister(kFamily);

}  // namespace
}  // namespace coop::prop_act_charger
