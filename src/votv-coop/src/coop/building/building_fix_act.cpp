// coop/building/building_fix_act.cpp -- see coop/building/building_fix_act.h.

#include "coop/building/building_fix_act.h"

#include "coop/building/building_state.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/player/hand_item.h"
#include "coop/props/prop_act_families.h"
#include "coop/props/prop_act_judge.h"
#include "../props/prop_act_kit.h"

#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/component_calls.h"

#include <cstdint>
#include <cstring>
#include <optional>

namespace coop::building_fix_act {
namespace {

namespace BI = coop::building_inert;
namespace BS = coop::building_state;
namespace EL = coop::element;
namespace K  = coop::prop_act_kit;
namespace N  = coop::net;
namespace PF = coop::prop_act_families;
namespace R  = ue_wrap::reflection;
using Tally = coop::prop_act_host::Tally;

constexpr uint8_t kOpFix = 1;
constexpr float kReachCm = 800.f;

bool ReadFloat(void* o, R::InstanceOffset& f, float& out) {
    const int32_t off = f.Of(o);
    if (off < 0) return false;
    std::memcpy(&out, static_cast<const uint8_t*>(o) + off, sizeof(out));
    return true;
}

// The tool ends its loop as the wall comes whole, so the one last held counts.
std::optional<Tally> Judge(N::Session&, uint8_t slot, const N::PropActRequestPayload& req, void*) {
    if (static_cast<uint8_t>(req.verb[0]) != kOpFix || !K::ZeroFrom(req.verb, 1)) return Tally::FitFamilyArg;
    if (!coop::hand_item::LastHeldClassIsA(slot, L"prop_wallfixer_C")) return Tally::FitFamilyHand;
    if (!coop::prop_act_judge::TakeBudget(req.family, slot)) return Tally::FitFamilyBudget;
    return std::nullopt;
}

bool ApplyHostRun(N::Session&, uint8_t slot, const N::PropActRequestPayload& req, void* wall) {
    if (!ue_wrap::component_calls::CallParamlessNamed(wall, L"fix")) return false;
    UE_LOGI("building_fix_act: HOST slot %u's fix of the wall eid %u ran", static_cast<unsigned>(slot),
            static_cast<unsigned>(req.eid));
    return true;
}

constexpr const wchar_t* kWalls[] = {BS::kHealthWallClasses[0], BS::kHealthWallClasses[1], BS::kHealthWallClasses[2], nullptr};
static_assert(sizeof(BS::kHealthWallClasses) / sizeof(BS::kHealthWallClasses[0]) == 3, "a health wall class is missing here");

const PF::Family kFamily = {
    .id = static_cast<uint8_t>(N::PropActFamily::BuildFix),
    .name = "build fix",
    .target = EL::ElementType::Building,
    .apply = PF::Apply::HostRun,
    .judge = &Judge,
    .budget = {4.0f, 4.0f},
    .applyHostRun = &ApplyHostRun,
    .reachUU = kReachCm,
    .targetClasses = kWalls,
};
const PF::Registrar kRegister(kFamily);

}  // namespace

BI::AskAnswer AskFix(const ue_wrap::script_gate::Call& c) {
    if (!c.object || !BS::IsHealthWallName(R::ToString(R::NameOf(R::ClassOf(c.object))))) return BI::AskAnswer::None;
    static R::InstanceOffset sHealth{L"health"}, sMax{L"maxHealth"};
    static R::ParamOffset sIsFine{L"isFine"};
    float health = 0.f, most = 0.f;
    if (!ReadFloat(c.object, sHealth, health) || !ReadFloat(c.object, sMax, most)) return BI::AskAnswer::None;
    const bool fine = health >= most;
    const int32_t off = sIsFine.Of(c.function);
    if (uint8_t* out = off >= 0 ? ue_wrap::script_gate::OutParamPtr(c, off) : nullptr) *out = fine ? 1 : 0;
    if (!fine) K::Ask(c.object, EL::ElementType::Building, N::PropActFamily::BuildFix, kOpFix);
    return BI::AskAnswer::Cancel;
}

}  // namespace coop::building_fix_act
