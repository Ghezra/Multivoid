// coop/dev/rdrone_light_drill.cpp -- see coop/dev/rdrone_light_drill.h.

#include "coop/dev/rdrone_light_drill.h"

#include "coffee_drill_detail.h"  // co-located private header: SpawnProp

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/dev/drill_marker.h"
#include "coop/element/registry.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"
#include "coop/player/roster.h"
#include "coop/props/prop_snapshot.h"
#include "coop/save/join_window_baseline.h"
#include "coop/session/rig_verdict.h"

#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/engine/engine.h"

#include <windows.h>

#include <cstdint>

namespace coop::dev::rdrone_light_drill {
namespace {

namespace DM = coop::dev::drill_marker;
namespace E  = ue_wrap::engine;
namespace EL = coop::element;
namespace R  = ue_wrap::reflection;
namespace RV = coop::rig_verdict;

constexpr uint64_t kBoundMs = 40000;   // a step that ends on no event is INVALID after this
constexpr uint64_t kServedMs = 3000;   // the client's press waits its turn on the host no longer than this
// The client's words. The host's are the drone's element id, then kAskOff.
constexpr uint32_t kPressed = 1, kSeenOff = 2, kStillOn = 3, kNoPress = 4, kAskOff = 0;

enum class St { Start, Named, Press, Back, Done };
St g_st = St::Start;
uint64_t g_at = 0;
uint32_t g_markBase = 0, g_eid = 0;
bool g_enabled = false;
ue_wrap::CachedObjRef g_drone;   // HOST: the drone it stood

uint64_t Now() { return ::GetTickCount64(); }
void Go(St s) { g_st = s; g_at = Now(); }
void Verdict(RV::Outcome o, const char* why) {
    RV::Say("rdrone_light", o, "%s", why);
    Go(St::Done);
}
void Late(const char* why) { if (Now() - g_at > kBoundMs) Verdict(RV::Outcome::Invalid, why); }

bool On() {
    static const bool on = coop::config::ResolveFlag(::coop::config_registry::rows::rdrone_light_drill);
    return on;
}
uint32_t Markers() { return DM::Count(DM::Tag::kDroneLight) - g_markBase; }
uint32_t Token() { return DM::Last(DM::Tag::kDroneLight); }

bool Lit(void* drone) {
    static R::BoolOffset s_light(L"lightActive");
    int32_t off = -1;
    uint8_t mask = 0;
    return drone && s_light.Of(drone, off, mask) && (static_cast<const uint8_t*>(drone)[off] & mask) != 0;
}
bool Turn(void* drone, bool on) {   // the laptop's button's call
    ue_wrap::ParamFrame f(drone ? R::FindDispatchFunctionCached(R::ClassOf(drone), L"ALight") : nullptr);
    return f.valid() && f.Set<bool>(L"lightActive", on) && ue_wrap::Call(drone, f);
}

void HostTick(coop::net::Session& s) {
    void* const d = g_drone.Get();
    switch (g_st) {
    case St::Start: {
        if (!s.IsSlotWorldReady(1) || !coop::prop_snapshot::IsBracketClosed(1) || coop::join_window_baseline::IsLateWindowOpen(1)) return;
        coop::RemotePlayer* const guest = coop::players::Registry::Get().Puppet(1);
        void* const body = guest ? guest->GetActor() : nullptr;
        ue_wrap::FVector at{};
        if (!body || !E::TryGetActorLocation(body, at)) return;
        const ue_wrap::FVector f = E::GetActorForwardVector(body);
        g_drone.Set(coop::dev::coffee_drill::detail::SpawnProp(L"prop_rdrone_C", {at.X + f.X * 200.f, at.Y + f.Y * 200.f, at.Z}, nullptr));
        if (!g_drone.Get()) return Verdict(RV::Outcome::Invalid, "the drone did not spawn");
        Go(St::Named);
        return;
    }
    case St::Named: {
        const EL::ElementId e = d ? EL::Registry::Get().EidForActor(d) : EL::kInvalidId;
        if (e == EL::kInvalidId) return Late("the drone took no element id");
        DM::SendToSlot(s, 1, DM::Tag::kDroneLight, static_cast<uint32_t>(e));
        Go(St::Press);
        return;
    }
    case St::Press: {
        static uint64_t s_pressedAt = 0;
        if (Markers() < 1) { s_pressedAt = 0; return Late("the client did not turn the light on"); }
        if (Token() != kPressed) return Verdict(RV::Outcome::Invalid, "the client's light button did not run");
        if (!s_pressedAt) s_pressedAt = Now();
        if (!Lit(d)) {
            if (Now() - s_pressedAt > kServedMs) Verdict(RV::Outcome::Fail, "the client's light stayed on the client's copy alone");
            return;
        }
        const bool ran = Turn(d, false);   // the state goes from the watch on it, ahead of this word
        UE_LOGI("[DRONE-LIGHT] the host's drone lit; the host turns it off (ran=%d)", ran ? 1 : 0);
        DM::SendToSlot(s, 1, DM::Tag::kDroneLight, kAskOff);
        Go(St::Back);
        return;
    }
    case St::Back:
        if (Markers() < 2) return Late("the client did not answer");
        return Token() == kSeenOff ? Verdict(RV::Outcome::Pass, "the drone's light crossed from the client and from the host")
                                   : Verdict(RV::Outcome::Fail, "the host's light did not reach the client's copy");
    default:
        return;
    }
}

void ClientTick(coop::net::Session& s) {
    void* const d = g_eid ? EL::LivePropActor(static_cast<EL::ElementId>(g_eid)) : nullptr;
    switch (g_st) {
    case St::Start:
        if (Markers() < 1) return;
        g_eid = Token();
        Go(St::Named);
        return;
    case St::Named: {
        if (!d) return;
        const bool ran = Turn(d, true);
        UE_LOGI("[DRONE-LIGHT] the client turned drone eid %u's light on (ran=%d, its copy lit=%d)", g_eid, ran ? 1 : 0, Lit(d) ? 1 : 0);
        DM::Send(s, DM::Tag::kDroneLight, ran && Lit(d) ? kPressed : kNoPress);
        Go(St::Back);
        return;
    }
    case St::Back:
        if (Markers() < 2) return;
        UE_LOGI("[DRONE-LIGHT] the client's copy after the host's: lit=%d", Lit(d) ? 1 : 0);
        DM::Send(s, DM::Tag::kDroneLight, d && !Lit(d) ? kSeenOff : kStillOn);
        Go(St::Done);
        return;
    default:
        return;
    }
}

}  // namespace

void Tick(coop::net::Session* session) {
    if (!session || !On()) return;
    if (!g_enabled) {
        g_enabled = true;
        DM::Enable();
        g_markBase = DM::Count(DM::Tag::kDroneLight);
        g_at = Now();
    }
    if (coop::roster::LocalIsHost()) HostTick(*session);
    else if (coop::players::Registry::Get().LocalPeerId() == 1) ClientTick(*session);
}

void OnDisconnect() {
    if (!On()) return;
    g_enabled = false;
    g_st = St::Start;
    g_eid = 0;
    g_drone.Reset();
}

}  // namespace coop::dev::rdrone_light_drill
