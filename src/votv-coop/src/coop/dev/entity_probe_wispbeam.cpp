// coop/dev/entity_probe_wispbeam.cpp -- part of entity_probe (see coop/dev/entity_probe.h): the wispbeam arm. TEST-ONLY.

#include "entity_probe_detail.h"   // co-located private header
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_component.h"

#include <cmath>
#include <cstdint>
#include <string>

namespace coop::dev::entity_probe::detail {

namespace E = ue_wrap::engine;
namespace R = ue_wrap::reflection;

// The wispbeam arm (a player's report: a guest sees a beam stuck on a killer wisp that holds nobody). HOST, once slot 1 is
// ready: a harmless killer wisp 15 m off. Every peer asks the wisp's three beam effects where their ends are and compares
// each with the limb it belongs to. A verdict on each peer after 300 looks; red wisp_red=no_beams, which must FAIL on a guest.
bool WispBeamMode() { return ArmIs("wispbeam"); }

namespace {

constexpr const wchar_t* kWisp = L"killerwisp_C";
constexpr const wchar_t* kBeam[3] = {L"beam1_R", L"beam2_L", L"beam3_B"};
constexpr const wchar_t* kEnd[3] = {L"beamEnd_1_R", L"beamEnd_2_L", L"beamEnd_3_D"};
constexpr int kLooks = 300;
constexpr float kNearCm = 60.f;   // a limb's way in the frame between the write and the look

void* Part(void* wisp, const wchar_t* name) {
    void** const p = ProbeRef(wisp, name);
    return p && *p && R::IsLive(*p) ? *p : nullptr;
}

// -1 when the effect has no end set.
float OffLimb(void* wisp, int i, ue_wrap::FVector& limb) {
    void* const beam = Part(wisp, kBeam[i]);
    void* const end = Part(wisp, kEnd[i]);
    if (!beam || !end || !E::TryGetComponentLocation(end, limb)) return -2.f;
    ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(beam), L"GetBeamEndPoint"));
    if (!f.valid() || !f.Set<int32_t>(L"EmitterIndex", 0) || !ue_wrap::Call(beam, f)) return -2.f;
    if (!f.Get<bool>(L"ReturnValue")) return -1.f;
    const ue_wrap::FVector at = f.Get<ue_wrap::FVector>(L"OutEndPoint");
    return std::sqrt((at.X - limb.X) * (at.X - limb.X) + (at.Y - limb.Y) * (at.Y - limb.Y) + (at.Z - limb.Z) * (at.Z - limb.Z));
}

}  // namespace

void WispBeamStep(coop::net::Session& session, bool host, uint64_t t) {
    static void* s_wisp = nullptr;
    static uint64_t s_bornAt = 0, s_saidAt = 0;
    static int s_looks = 0, s_at = 0, s_off = 0, s_unset = 0, s_unread = 0;
    auto& reg = coop::players::Registry::Get();
    void* const me = reg.Local();
    if (!me || t < 5000u) return;
    if (host && !s_bornAt && session.IsSlotWorldReady(1)) {
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_bornAt = t;
        s_wisp = SpawnStamped(kWisp, {at.X + 1500.f, at.Y, at.Z + 60.f});
        static R::BoolOffset harmless{L"harmless"};
        int32_t off = -1;
        uint8_t mask = 0;
        const bool wrote = s_wisp && harmless.Of(s_wisp, off, mask);
        if (wrote) static_cast<uint8_t*>(s_wisp)[off] |= mask;
        UE_LOGI("[WISPBEAM] host: a killer wisp (%d), harmless (%d)", s_wisp ? 1 : 0, wrote ? 1 : 0);
    }
    if (host && s_bornAt && t > s_bornAt + 45000u) return ArmDone();
    if (!s_wisp || !R::IsLive(s_wisp)) {
        s_wisp = nullptr;
        if (host || t < s_saidAt + 500u) return;
        s_saidAt = t;
        for (void* o : R::FindObjectsByClass(kWisp))
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) s_wisp = o;
        return;
    }
    if (s_looks >= kLooks) return;
    if (host && t < s_bornAt + 2000u) return;
    const std::string who = host ? "host" : "slot " + std::to_string(reg.LocalPeerId());
    ue_wrap::FVector at{}, limb{};
    E::TryGetActorLocation(s_wisp, at);
    float off[3] = {};
    for (int i = 0; i < 3; ++i) {
        off[i] = OffLimb(s_wisp, i, limb);
        ++(off[i] < -1.5f ? s_unread : off[i] < 0.f ? s_unset : off[i] <= kNearCm ? s_at : s_off);
    }
    if (++s_looks % 60 == 0)
        UE_LOGI("[WISPBEAM] %s: wisp at (%.0f,%.0f,%.0f), its beams' ends from their limbs %.0f, %.0f, %.0f cm (-1 none set)",
                who.c_str(), at.X, at.Y, at.Z, off[0], off[1], off[2]);
    if (s_looks < kLooks) return;
    const char* const verdict = s_unread ? "INVALID" : s_at >= kLooks * 3 * 95 / 100 ? "PASS" : "FAIL";
    UE_LOGI("rig: VERDICT wispbeam %s -- %s: %d ends at their limb, %d away from it, %d never set, %d unread", verdict, who.c_str(),
            s_at, s_off, s_unset, s_unread);
}

}  // namespace coop::dev::entity_probe::detail
