// coop/props/prop_act_soap.cpp -- a soap bar's uses, on the prop-verb lane.
//
// 0.9.0n. prop_food_soap_C::playerUsedOn with a held sponge that has no soap takes one of the bar's `soapamount`, sets the sponge's
// own soap to 100 and ends the bar at none. The sponge is a view actor of its holder's hand, so its soap is that player's alone; the
// count is the bar's. A client's use is asked of the host, replayed on the client's own copy at the grant (its sponge is there) and
// taken from the host's bar at the commit; the count is the bar's state. The bar's last use, which destroys it, is the lane's own
// soap row (coop/props/prop_act_ask), asked there. Game thread.

#include "prop_act_kit.h"  // co-located private header

#include "coop/element/element.h"
#include "coop/element/registry.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/player/hand_item.h"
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

#include <cstdint>
#include <cstring>
#include <optional>

namespace coop::prop_act_soap {
namespace {

namespace N  = coop::net;
namespace R  = ue_wrap::reflection;
namespace E  = ue_wrap::engine;
namespace EL = coop::element;
namespace sg = ue_wrap::script_gate;
namespace RQ = coop::prop_act_request;
namespace PF = coop::prop_act_families;
namespace K  = coop::prop_act_kit;
using coop::prop_act_host::Tally;

UE_FACT_FN(kRowUse, "prop_act_soap", L"prop_food_soap_C", L"playerUsedOn", Declared);
constexpr int kTag = 0x534F5001;   // 'SOP'
constexpr uint8_t kOpUse = 1;
constexpr int32_t kMaxAmount = 10000;
constexpr const wchar_t* kSponge = L"prop_sponge_C";
constexpr const wchar_t* kClasses[] = {L"prop_food_soap_C", nullptr};

int32_t g_before = 0;   // CLIENT: the count before a replay

void* Held(void* local) {
    E::MainPlayerGrabState g{};
    return local && E::ReadMainPlayerGrabState(local, g) ? g.holdingActor : nullptr;
}

// Whether this use would take one and leave the bar: a sponge with no soap, more than one left.
bool Takes(void* bar, void* held) {
    const int32_t* const left = K::IntAt(bar, L"soapamount");
    const float* const soap = K::IsKind(held, kSponge) ? K::FloatAt(held, L"soapamount") : nullptr;
    return left && soap && *left > 1 && *soap <= 0.f;
}

sg::Verdict PreUse(const sg::Call& c) {
    N::Session* const s = K::Linked();
    if (!s || !c.object) return sg::Verdict::Run;
    if (s->role() == N::Role::Host || RQ::internal::ReplayingTarget(c.object)) return sg::Verdict::Run;   // the lane's soap row guards the host's
    void* const local = coop::players::Registry::Get().Local();
    void* const held = Held(local);
    if (!Takes(c.object, held)) return sg::Verdict::Run;
    EL::ElementId eid = EL::kInvalidId;
    if (!PF::SharedTarget(c.object, EL::ElementType::Prop, eid)) return sg::Verdict::Run;
    coop::hand_item::AnnounceHeldNow(*s, local, held);   // the hold goes ahead of the ask
    K::Ask(c.object, EL::ElementType::Prop, N::PropActFamily::Soap, kOpUse);
    return sg::Verdict::Cancel;
}

void PostUse(const sg::Call& c) {
    if (K::IsHost() && c.object && R::IsLive(c.object)) coop::prop_act_state::Changed(c.object);
}

bool RunVerb(void* target, void* local, const PF::Verb&) {
    void* const held = Held(local);
    static R::InstanceOffset s_holdName(L"holding_name");
    const int32_t off = s_holdName.Of(local);
    const int32_t* const left = K::IntAt(target, L"soapamount");
    if (!Takes(target, held) || off < 0) return false;
    g_before = *left;
    R::FName holdName;
    std::memcpy(&holdName, static_cast<const char*>(local) + off, sizeof(holdName));
    ue_wrap::FVector at{};
    E::TryGetActorLocation(target, at);
    return ue_wrap::prop_use::CallPlayerUsedOn(target, local, nullptr, at, nullptr, held, holdName);
}

uint8_t CommitWord(void* target, const PF::Verb&) {
    const int32_t* const left = K::IntAt(target, L"soapamount");
    return left && *left < g_before ? 1 : 0;
}

std::optional<Tally> Judge(N::Session& session, uint8_t slot, const N::PropActRequestPayload& req, void* target) {
    if (req.verb[0] != kOpUse || !K::ZeroFrom(req.verb, 1)) return Tally::FitFamilyArg;
    const int32_t* const left = K::IntAt(target, L"soapamount");
    if (!left || *left <= 1) return Tally::FitFamilyRule;
    coop::hand_item::ApplyOwedNow(session, slot);
    if (!coop::hand_item::HeldClassIsA(slot, kSponge)) return Tally::FitFamilyHand;
    if (!coop::prop_act_judge::TakeBudget(static_cast<uint8_t>(N::PropActFamily::Soap), slot)) return Tally::FitFamilyBudget;
    return std::nullopt;
}

std::optional<Tally> Apply(uint8_t slot, void* target) {
    int32_t* const left = K::IntAt(target, L"soapamount");
    if (!left || *left <= 1) return Tally::FitFamilyRule;
    --*left;
    ue_wrap::component_calls::CallParamlessNamed(target, L"upd");
    coop::prop_act_state::Changed(target);
    UE_LOGI("prop_act_soap: HOST slot %u used soap bar eid %u: %d left", static_cast<unsigned>(slot),
            static_cast<unsigned>(EL::Registry::Get().EidForActor(target)), *left);
    return std::nullopt;
}

void Aborted(uint8_t slot, void* target) {
    if (target) coop::prop_act_state::SendStateTo(slot, target);
}

// ---- the state: the count ----

bool Read(void* bar, uint8_t* buf, uint8_t& len) {
    const int32_t* const left = K::IntAt(bar, L"soapamount");
    if (!left) return false;
    std::memcpy(buf, left, sizeof(*left));
    len = sizeof(*left);
    return true;
}

bool Write(void* bar, const uint8_t* buf, uint8_t, bool) {
    int32_t* const left = K::IntAt(bar, L"soapamount");
    if (!left) return false;
    int32_t want = 0;
    std::memcpy(&want, buf, sizeof(want));
    if (*left == want) return true;
    *left = want;
    ue_wrap::component_calls::CallParamlessNamed(bar, L"upd");
    UE_LOGI("prop_act_soap: CLIENT soap bar eid %u has the host's %d left",
            static_cast<unsigned>(EL::Registry::Get().EidForActor(bar)), want);
    return true;
}

bool Valid(const uint8_t* buf, uint8_t len) {
    int32_t n = -1;
    if (len != sizeof(n)) return false;
    std::memcpy(&n, buf, sizeof(n));
    return n >= 0 && n <= kMaxAmount;
}

const PF::WatchDef kWatches[] = {{kRowUse, kTag, &PreUse, "a sponge on a soap bar",
                                  "a client's use of a soap bar takes one from its own copy alone", &PostUse}};

const PF::Family kFamily = {
    .id = static_cast<uint8_t>(N::PropActFamily::Soap),
    .name = "soap",
    .target = EL::ElementType::Prop,
    .apply = PF::Apply::AtCommit,
    .watches = kWatches,
    .watchCount = 1,
    .runVerb = &RunVerb,
    .commitWord = &CommitWord,
    .judge = &Judge,
    .applyAtCommit = &Apply,
    .aborted = &Aborted,
    .budget = {4.0f, 4.0f},
    .reachUU = 400.0f,
    .stateKind = static_cast<uint8_t>(N::PropActFamily::Soap),
    .stateClasses = kClasses,
    .read = &Read,
    .write = &Write,
    .valid = &Valid,
};
const PF::Registrar kRegister(kFamily);

}  // namespace
}  // namespace coop::prop_act_soap
