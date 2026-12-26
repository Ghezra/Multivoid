// coop/props/vacuum_pull.cpp -- see coop/props/vacuum_pull.h.

#include "coop/props/vacuum_pull.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/props/prop_rest_park.h"

#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/core/types.h"
#include "ue_wrap/engine/engine_pawn.h"
#include "ue_wrap/facts/function_row.h"

#include <cmath>
#include <cstdint>
#include <cstring>

namespace coop::vacuum_pull {
namespace {

namespace E  = ue_wrap::engine;
namespace R  = ue_wrap::reflection;
namespace SG = ue_wrap::script_gate;

UE_FACT_FN(kRowTick, "vacuum_pull", L"prop_vacuum_C", L"ReceiveTick", Declared);
UE_FACT_FN(kRowSuck, "vacuum_pull", L"prop_vacuum2_C", L"suck", Declared);
constexpr int kTagTick = 0x56504C31;   // 'VPL1'
constexpr int kTagSuck = 0x56504C32;
constexpr float kAimCm = 200.f;        // the first vacuum's pull is nothing this far off its aim

// [dev] the vacuum drill's red: the copies stay held under a pull.
bool Off() {
    static const bool s = coop::config::ResolveFlag(coop::config_registry::rows::vacuum_pull_off);
    return s;
}

// The radius of the vacuum's sphere component `name`; 0 when it does not read.
float RadiusOf(void* vacuum, R::InstanceOffset& at) {
    const int32_t off = at.Of(vacuum);
    void* sphere = nullptr;
    if (off >= 0) std::memcpy(&sphere, static_cast<const uint8_t*>(vacuum) + off, sizeof(sphere));
    static R::InstanceOffset sRadius{L"SphereRadius"};
    const int32_t r = sphere && R::IsLive(sphere) ? sRadius.Of(sphere) : -1;
    float out = 0.f;
    if (r >= 0) std::memcpy(&out, static_cast<const uint8_t*>(sphere) + r, sizeof(out));
    return out;
}

SG::Verdict OnTickPre(const SG::Call& c) {
    if (!c.object || !coop::prop_rest_park::On() || Off()) return SG::Verdict::Run;
    static R::InstanceOffset sSphere{L"sphere"};
    const float radius = RadiusOf(c.object, sSphere);
    ue_wrap::FVector at{};
    ue_wrap::FRotator rot{};
    if (radius <= 0.f || !E::TryGetCameraActorPose(at, rot)) return SG::Verdict::Run;   // what the body itself reads
    const float yaw = rot.Yaw * 3.14159265f / 180.f, pitch = rot.Pitch * 3.14159265f / 180.f;
    const ue_wrap::FVector aim{std::cos(pitch) * std::cos(yaw), std::cos(pitch) * std::sin(yaw), std::sin(pitch)};
    coop::prop_rest_park::FreePulled(at, radius, &aim, kAimCm);
    return SG::Verdict::Run;
}

SG::Verdict OnSuckPre(const SG::Call& c) {
    if (!c.object || !c.locals || !coop::prop_rest_park::On() || Off()) return SG::Verdict::Run;
    static R::InstanceOffset sSphere{L"suckIn_Force"};
    static R::ParamOffset sAt{L"NewLocation"};
    const int32_t off = sAt.Of(c.function);
    const float radius = RadiusOf(c.object, sSphere);
    if (off < 0 || radius <= 0.f) return SG::Verdict::Run;
    ue_wrap::FVector at{};
    std::memcpy(&at, c.locals + off, sizeof(at));
    coop::prop_rest_park::FreePulled(at, radius, nullptr, 0.f);
    return SG::Verdict::Run;
}

}  // namespace

void Install() {
    static bool s_done = false;
    if (s_done) return;
    s_done = true;
    if (!SG::WatchName(kRowTick, kTagTick, &OnTickPre, nullptr) || !SG::WatchName(kRowSuck, kTagSuck, &OnSuckPre, nullptr))
        UE_LOGE("vacuum_pull: a vacuum's pull is not watched -- a guest's takes nothing that lies still");
}

}  // namespace coop::vacuum_pull
