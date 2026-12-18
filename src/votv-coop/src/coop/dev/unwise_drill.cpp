// coop/dev/unwise_drill.cpp -- see coop/dev/unwise_drill.h.

#include "coop/dev/unwise_drill.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/dev/drill_chat.h"
#include "coop/props/prop_act_request.h"
#include "coop/net/session.h"
#include "coop/player/death_revive.h"
#include "coop/player/players_registry.h"
#include "coop/player/run_end_deliver.h"
#include "coop/session/host_world_settle.h"
#include "coop/session/net_pump.h"
#include "coop/session/rig_verdict.h"
#include "coop/session/world_load_episode.h"

#include "drive_drill_verbs.h"  // co-located private header: the hand's pickup and throw
#include "ue_wrap/actors/item_spawn.h"
#include "ue_wrap/actors/miner.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_pawn.h"

#include <windows.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

namespace coop::dev::unwise_drill {
namespace {

namespace R  = ue_wrap::reflection;
namespace DC = coop::dev::drill_chat;
namespace RV = coop::rig_verdict;
namespace RD = coop::run_end_deliver;

constexpr const char* kHead     = "[UNWISE] ";
constexpr uint64_t    kBoundMs  = 90000;  // any step to its event; past it the run says INVALID
constexpr uint32_t    kSettle   = 300;    // an ending's revive to the read
constexpr const wchar_t* kHit =
    L"BndEvt__StaticMesh_K2Node_ComponentBoundEvent_0_ComponentHitSignature__DelegateSignature";

bool Enabled() {
    static const bool on = coop::config::ResolveFlag(::coop::config_registry::rows::unwise_drill);
    return on;
}
bool ThrowArm() {
    static const bool on = coop::config::ResolveFlag(::coop::config_registry::rows::unwise_throw);
    return on;
}

enum class Step : uint8_t { Arm, Run, Throw, Await, Done };
Step     g_step = Step::Arm;
uint64_t g_stepMs = 0;
uint32_t g_ticks = 0;
RD::Counts g_base{};
uint32_t g_revBase = 0;

void Next(Step s) {
    g_step = s;
    g_stepMs = ::GetTickCount64();
    g_ticks = 0;
}
bool Expired() { return ::GetTickCount64() - g_stepMs > kBoundMs; }
void HostEnds(RV::Outcome o, const std::string& why) {
    UE_LOGI("%shost %s: %s", kHead, o == RV::Outcome::Pass ? "PASS" : o == RV::Outcome::Fail ? "FAIL" : "INVALID", why.c_str());
    RV::Say("unwise", o, "%s", why.c_str());
    Next(Step::Done);
}
void ClientSays(const std::string& what) {
    UE_LOGI("%sclient: %s", kHead, what.c_str());
    DC::Say(std::string(kHead) + "c1 " + what);
}

// The throw arm: an unwise Ariral two metres before the client (its pose, said with its ready) and a varg at its feet.
bool Place(const std::string& pose) {
    float x = 0, y = 0, z = 0, yaw = 0;
    if (std::sscanf(pose.c_str(), "%f %f %f %f", &x, &y, &z, &yaw) != 4) return false;
    const float fx = std::cos(yaw * 0.0174533f), fy = std::sin(yaw * 0.0174533f);
    void* const unwise = ue_wrap::item_spawn::Spawn(L"prop_unwiseArir_C", {x + fx * 200.f, y + fy * 200.f, z - 40.f});
    void* const varg = ue_wrap::item_spawn::Spawn(L"prop_varg_C", {x + fx * 60.f, y + fy * 60.f, z});
    return unwise && varg;
}

void* NearestOf(const wchar_t* cls, const ue_wrap::FVector& at, float within) {
    void* best = nullptr;
    float bestD = within * within;
    for (void* o : R::FindObjectsByClass(cls)) {
        ue_wrap::FVector p{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !ue_wrap::engine::TryGetActorLocation(o, p))
            continue;
        const float d = (p.X - at.X) * (p.X - at.X) + (p.Y - at.Y) * (p.Y - at.Y) + (p.Z - at.Z) * (p.Z - at.Z);
        if (d < bestD) { bestD = d; best = o; }
    }
    return best;
}

// An unwise Ariral and a varg three metres ahead, and the Ariral's hit run with the varg.
bool Feed() {
    void* const me = coop::players::Registry::Get().Local();
    ue_wrap::FVector at{};
    if (!me || !ue_wrap::engine::TryGetActorLocation(me, at)) return false;
    const ue_wrap::FVector fwd = ue_wrap::engine::GetActorForwardVector(me);
    const ue_wrap::FVector there{at.X + fwd.X * 300.f, at.Y + fwd.Y * 300.f, at.Z};
    void* const unwise = ue_wrap::item_spawn::Spawn(L"prop_unwiseArir_C", there);
    void* const varg = ue_wrap::item_spawn::Spawn(L"prop_varg_C", {there.X, there.Y, there.Z + 60.f});
    ue_wrap::ParamFrame f(unwise ? R::FindDispatchFunctionCached(R::ClassOf(unwise), kHit) : nullptr);
    return varg && f.valid() && f.Set<void*>(L"OtherActor", varg) && ue_wrap::Call(unwise, f);
}

void HostTick(coop::net::Session* s) {
    if (g_step == Step::Arm) {
        if (g_stepMs == 0) g_stepMs = ::GetTickCount64();
        if (!coop::host_world_settle::Settled() || !s->IsSlotWorldReady(1) || !DC::SeenHas(std::string(kHead) + "c1 ready")) {
            if (Expired()) HostEnds(RV::Outcome::Invalid, "the client never became ready");
            return;
        }
        g_base = RD::Read();
        g_revBase = coop::death_revive::RevivesSucceeded();
        if (ThrowArm()) {
            std::string pose;
            const bool placed = DC::SeenRestOf(std::string(kHead) + "c1 ready ", &pose) && Place(pose);
            UE_LOGI("%shost: the Ariral and a varg placed before the client (ok=%d)", kHead, placed ? 1 : 0);
            if (!placed) { HostEnds(RV::Outcome::Invalid, "the Ariral or the varg could not be placed"); return; }
            DC::Say(std::string(kHead) + "host placed");
            Next(Step::Run);
            return;
        }
        const bool fed = Feed();
        UE_LOGI("%shost: an unwise Ariral fed a varg (ran=%d)", kHead, fed ? 1 : 0);
        if (!fed) { HostEnds(RV::Outcome::Invalid, "the unwise Ariral's hit did not run"); return; }
        Next(Step::Run);
        return;
    }
    if (g_step == Step::Run) {
        // Its ending (the End and the QuitGame) comes a second after the feed: refused here either way. The throw arm
        // waits for the ending itself, which the client's throw sets off.
        const bool ended = coop::death_revive::RevivesSucceeded() != g_revBase || RD::Read().diverted != g_base.diverted ||
                           RD::Read().finished != g_base.finished;
        if (ThrowArm() && !ended) {
            if (Expired()) HostEnds(RV::Outcome::Invalid, "the client's throw never fed the Ariral");
            return;
        }
        if (!ended && !Expired()) {
            if (++g_ticks < kSettle * 2) return;
        } else if (++g_ticks < kSettle) {
            return;
        }
        const RD::Counts now = RD::Read();
        int left = 0;
        for (void* u : R::FindObjectsByClass(L"prop_unwiseArir_C"))
            if (u && R::IsLive(u) && !R::NameStartsWith(R::NameOf(u), L"Default__")) ++left;
        char b[128];
        std::snprintf(b, sizeof(b), "diverted=%u silenced=%u revived=%u unwise=%d", now.diverted - g_base.diverted,
                      now.silenced - g_base.silenced, coop::death_revive::RevivesSucceeded() - g_revBase, left);
        DC::Say(std::string(kHead) + "host done " + b);
        UE_LOGI("%shost: %s", kHead, b);
        Next(Step::Await);
        return;
    }
    if (g_step != Step::Await) return;
    std::string rest, host;
    if (DC::SeenRestOf(std::string(kHead) + "c1 exit ", &rest) && DC::SeenRestOf(std::string(kHead) + "host done ", &host)) {
        unsigned div = 0, sil = 0, hrev = 99, del = 0, crev = 0;
        int left = -1;
        const bool read =
            std::sscanf(host.c_str(), "diverted=%u silenced=%u revived=%u unwise=%d", &div, &sil, &hrev, &left) == 4 &&
            std::sscanf(rest.c_str(), "delivered=%u revived=%u", &del, &crev) == 2;
        const bool pass = read && div >= 1 && hrev == 0 && del == 1 && crev >= 1 && left == 0;
        HostEnds(pass ? RV::Outcome::Pass : RV::Outcome::Fail, "the ending on the host: " + host + "; on the client: " + rest);
    } else if (Expired()) {
        HostEnds(RV::Outcome::Invalid, "the client never read after the ending");
    }
}

void ClientTick() {
    switch (g_step) {
    case Step::Arm:
        if (!coop::net_pump::HasAnnouncedWorldReady() || !coop::players::Registry::Get().Local() ||
            coop::world_load_episode::InReconcileWindow())
            return;
        g_base = RD::Read();
        g_revBase = coop::death_revive::RevivesSucceeded();
        if (ThrowArm()) {
            void* const me = coop::players::Registry::Get().Local();
            ue_wrap::FVector at{};
            if (!ue_wrap::engine::TryGetActorLocation(me, at)) return;
            const ue_wrap::FRotator rot = ue_wrap::engine::GetControlRotation(ue_wrap::engine::GetController(me));
            char b[96];
            std::snprintf(b, sizeof(b), "ready %.0f %.0f %.0f %.1f", at.X, at.Y, at.Z, rot.Yaw);
            ClientSays(b);
            Next(Step::Throw);
            return;
        }
        ClientSays("ready");
        Next(Step::Await);
        return;
    case Step::Throw: {
        // The host's Ariral and varg, mirrored here; the varg in hand by the game's own pickup, then thrown at the Ariral.
        if (!DC::SeenHas(std::string(kHead) + "host placed")) return;
        if (++g_ticks < 120) return;
        void* const me = coop::players::Registry::Get().Local();
        ue_wrap::FVector at{};
        if (!ue_wrap::engine::TryGetActorLocation(me, at)) return;
        std::wstring held;
        void* hand = nullptr;
        ue_wrap::miner::ReadHold(me, held, hand);
        if (coop::prop_act_request::dev::PendingId() != 0) return;
        if (!hand) {
            if (g_ticks % 120 != 0) return;
            void* const varg = NearestOf(L"prop_varg_C", at, 400.f);
            UE_LOGI("%sclient: the varg %s, its pickup asked", kHead, varg ? "found" : "not found yet");
            if (varg) coop::dev::drive_drill_verbs::Hold(me, varg);
            return;
        }
        void* const unwise = NearestOf(L"prop_unwiseArir_C", at, 600.f);
        ue_wrap::FVector to{};
        if (!unwise || !ue_wrap::engine::TryGetActorLocation(unwise, to)) return;
        const ue_wrap::FVector eye = ue_wrap::engine::GetCameraLocation();
        const float dx = to.X - eye.X, dy = to.Y - eye.Y, dz = to.Z - eye.Z;
        ue_wrap::FRotator aim{};
        aim.Yaw = std::atan2(dy, dx) * 57.29578f;
        aim.Pitch = std::atan2(dz, std::sqrt(dx * dx + dy * dy)) * 57.29578f;
        ue_wrap::engine::SetControlRotation(ue_wrap::engine::GetController(me), aim);
        const bool thrown = coop::dev::drive_drill_verbs::Throw(me);
        UE_LOGI("%sclient: the varg thrown at the Ariral (pitch %.1f, ok=%d)", kHead, aim.Pitch, thrown ? 1 : 0);
        Next(Step::Await);
        return;
    }
    case Step::Await: {
        if (!DC::SeenHas(std::string(kHead) + "host done ")) return;
        if (++g_ticks < kSettle) return;
        char b[96];
        std::snprintf(b, sizeof(b), "delivered=%u revived=%u", RD::Read().delivered - g_base.delivered,
                      coop::death_revive::RevivesSucceeded() - g_revBase);
        ClientSays(std::string("exit ") + b);
        Next(Step::Done);
        return;
    }
    default:
        return;
    }
}

}  // namespace

void Tick(coop::net::Session* s) {
    if (!Enabled() || !s || !s->running() || !s->connected() || g_step == Step::Done) return;
    if (s->role() == coop::net::Role::Host) HostTick(s);
    else if (coop::players::Registry::Get().LocalPeerId() == 1) ClientTick();
}

void OnDisconnect() {
    if (g_step == Step::Done) return;
    g_step = Step::Arm;
    g_stepMs = 0;
    g_ticks = 0;
}

}  // namespace coop::dev::unwise_drill
