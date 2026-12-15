// coop/dev/broom_drill.cpp -- see coop/dev/broom_drill.h.

#include "coop/dev/broom_drill.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/dev/director/aim_fan.h"
#include "coop/dev/drill_chat.h"
#include "coop/dev/drill_hand.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"
#include "coop/session/host_world_settle.h"
#include "coop/session/net_pump.h"
#include "coop/session/rig_verdict.h"
#include "coop/session/world_load_episode.h"

#include "ue_wrap/actors/item_spawn.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_mainplayer.h"

#include <windows.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

namespace coop::dev::broom_drill {
namespace {

namespace R  = ue_wrap::reflection;
namespace E  = ue_wrap::engine;
namespace DC = coop::dev::drill_chat;
namespace RV = coop::rig_verdict;
using ue_wrap::FVector;

constexpr const char*    kVerdict = "broom";
constexpr const char*    kHead    = "[BROOM-DRILL] ";
constexpr const wchar_t* kRock    = L"prop_rock_C";
constexpr const wchar_t* kBroom   = L"prop_broom_C";
constexpr uint64_t       kBoundMs = 90000;   // any step to its event; past it the run says INVALID
constexpr uint32_t       kRestTicks = 90;    // a dropped rock to its read: it has landed
constexpr uint32_t       kCoastTicks = 300;  // a moved rock to its read: the push has coasted out
constexpr float          kAheadCm = 130.f;   // the rock lands this far before the puppet
constexpr float          kMovedCm = 20.f;    // a rock this far from its rest was pushed
constexpr float          kSameCm  = 50.f;    // the client's copy this near the host's rests where it does
constexpr float          kAimCm   = 35.f;    // the arm's segment passes this near the rock's centre

enum class Step : uint8_t { Arm, Prep, Aim, Swing, Coast, Await, Done };
Step     g_step = Step::Arm;
uint64_t g_stepMs = 0;
uint32_t g_ticks = 0;
void*    g_rock = nullptr;
FVector  g_rest{};
bool     g_saidMoved = false;
coop::director::AimFan g_aim;

void Next(Step s) {
    g_step = s;
    g_stepMs = ::GetTickCount64();
    g_ticks = 0;
}
bool Expired() { return ::GetTickCount64() - g_stepMs > kBoundMs; }

float Dist(const FVector& a, const FVector& b) {
    const float x = a.X - b.X, y = a.Y - b.Y, z = a.Z - b.Z;
    return std::sqrt(x * x + y * y + z * z);
}

bool At(void* o, FVector& out) { return o && R::IsLive(o) && E::TryGetActorLocation(o, out); }

void HostEnds(RV::Outcome o, const std::string& why) {
    UE_LOGI("%shost %s: %s", kHead, o == RV::Outcome::Pass ? "PASS" : o == RV::Outcome::Fail ? "FAIL" : "INVALID", why.c_str());
    RV::Say(kVerdict, o, "%s", why.c_str());
    Next(Step::Done);
}

void ClientSays(const std::string& what) {
    UE_LOGI("%sclient: %s", kHead, what.c_str());
    DC::Say(std::string(kHead) + "c1 " + what);
}
void ClientQuits(const std::string& why) {
    ClientSays("done invalid " + why);
    coop::dev::drill_hand::TakeIntoHandNow(L"None", nullptr);
    Next(Step::Done);
}

void HostTick(coop::net::Session* s) {
    switch (g_step) {
    case Step::Arm: {
        if (!coop::host_world_settle::Settled() || !s->IsSlotWorldReady(1)) return;
        if (!DC::SeenHas(std::string(kHead) + "c1 ready")) return;
        if (g_stepMs == 0) g_stepMs = ::GetTickCount64();  // the bound runs from the client's ready
        // The client's puppet placed by its first pose: the rock lands before it.
        coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(1);
        FVector at{};
        if (!rp || !rp->valid() || !rp->HasPose() || !At(rp->GetActor(), at)) {
            if (Expired()) HostEnds(RV::Outcome::Invalid, "the host's puppet of slot 1 never took a pose");
            return;
        }
        const FVector fwd = E::GetActorForwardVector(rp->GetActor());
        at.X += fwd.X * kAheadCm;
        at.Y += fwd.Y * kAheadCm;
        g_rock = ue_wrap::item_spawn::Spawn(kRock, at);
        UE_LOGI("%shost: a rock dropped before slot 1 at (%.0f,%.0f,%.0f) (%d)", kHead, at.X, at.Y, at.Z, g_rock ? 1 : 0);
        if (!g_rock) { HostEnds(RV::Outcome::Invalid, "the rock did not spawn"); return; }
        DC::Say(std::string(kHead) + "host armed");
        Next(Step::Prep);
        return;
    }
    case Step::Prep:
        if (!DC::SeenHas(std::string(kHead) + "c1 rock seen")) {
            if (Expired()) HostEnds(RV::Outcome::Invalid, "the client never held a copy of the rock");
            return;
        }
        if (!At(g_rock, g_rest)) { HostEnds(RV::Outcome::Invalid, "the host's rock is gone"); return; }
        Next(Step::Await);
        return;
    case Step::Await: {
        FVector now{};
        if (!At(g_rock, now)) { HostEnds(RV::Outcome::Fail, "the host's rock is gone after the stroke"); return; }
        if (!g_saidMoved && Dist(now, g_rest) >= kMovedCm) {
            g_saidMoved = true;
            DC::Say(std::string(kHead) + "host moved");
        }
        std::string rest;
        if (DC::SeenRestOf(std::string(kHead) + "c1 exit ", &rest)) {
            float cx = 0.f, cy = 0.f, cz = 0.f;
            const bool read = std::sscanf(rest.c_str(), "at=%f,%f,%f", &cx, &cy, &cz) == 3;
            const float moved = Dist(now, g_rest), apart = read ? Dist(now, FVector{cx, cy, cz}) : -1.f;
            char why[240];
            std::snprintf(why, sizeof(why), "the host's rock moved %.0f cm; the client's copy rests %.0f cm from it (%s)", moved,
                          apart, rest.c_str());
            HostEnds(read && moved >= kMovedCm && apart <= kSameCm ? RV::Outcome::Pass : RV::Outcome::Fail, why);
        } else if (DC::SeenRestOf(std::string(kHead) + "c1 done ", &rest)) {
            HostEnds(RV::Outcome::Invalid, "client: " + rest);
        } else if (Expired()) {
            HostEnds(RV::Outcome::Invalid, "the client never said where its rock rests");
        }
        return;
    }
    default:
        return;
    }
}

// The arm's segment runs through the rock: its nearest point to the rock's centre is past the start and within kAimCm.
bool ArmThrough(void* me, const FVector& p) {
    FVector a{}, b{};
    if (!E::ReadMainPlayerArm(me, a, b)) return false;
    const FVector d{b.X - a.X, b.Y - a.Y, b.Z - a.Z};
    const float len2 = d.X * d.X + d.Y * d.Y + d.Z * d.Z;
    if (len2 < 1.f) return false;
    const float t = ((p.X - a.X) * d.X + (p.Y - a.Y) * d.Y + (p.Z - a.Z) * d.Z) / len2;
    if (t < 0.2f || t > 1.f) return false;
    return Dist(p, FVector{a.X + d.X * t, a.Y + d.Y * t, a.Z + d.Z * t}) <= kAimCm;
}

void ClientTick() {
    void* const me = coop::players::Registry::Get().Local();
    switch (g_step) {
    case Step::Arm:
        if (!coop::net_pump::HasAnnouncedWorldReady() || !me || coop::world_load_episode::InReconcileWindow()) return;
        ClientSays("ready");
        Next(Step::Prep);
        return;
    case Step::Prep: {
        if (!g_rock) {
            if (!DC::SeenHas(std::string(kHead) + "host armed")) {
                if (Expired()) ClientQuits("the host never armed");
                return;
            }
            FVector at{};
            At(me, at);
            float best = 600.f;
            for (void* o : R::FindObjectsByClass(kRock)) {
                FVector p{};
                if (!At(o, p) || R::NameStartsWith(R::NameOf(o), L"Default__") || Dist(p, at) > best) continue;
                best = Dist(p, at);
                g_rock = o;
            }
            if (!g_rock) {
                if (Expired()) ClientQuits("no copy of the rock came");
                return;
            }
        }
        if (++g_ticks < kRestTicks) return;
        coop::dev::drill_hand::TakeIntoHandNow(L"broom", kBroom);
        if (!At(g_rock, g_rest)) { ClientQuits("the rock's copy is gone"); return; }
        ClientSays("rock seen");
        g_aim = coop::director::AimFan{};
        Next(Step::Aim);
        return;
    }
    case Step::Aim:
        switch (g_aim.Tick(me, g_rest, ArmThrough(me, g_rest))) {
        case coop::director::AimFan::State::Working: return;
        case coop::director::AimFan::State::Failed: ClientQuits("no pose of the fan ran the arm through the rock"); return;
        case coop::director::AimFan::State::Aimed: Next(Step::Swing); return;
        }
        return;
    case Step::Swing: {
        E::MainPlayerGrabState gs{};
        void* const broom = E::ReadMainPlayerGrabState(me, gs) && gs.holdingActor && R::IsLive(gs.holdingActor) &&
                                    R::NameEquals(R::NameOf(R::ClassOf(gs.holdingActor)), kBroom)
                                ? gs.holdingActor
                                : nullptr;
        if (!broom) { ClientQuits("the hand holds no broom"); return; }
        ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(broom), L"playerHandUse_RMB"));
        const bool ran = f.valid() && f.Set<void*>(L"player", me) && ue_wrap::Call(broom, f);
        UE_LOGI("%sclient: the broom's right use ran=%d", kHead, ran ? 1 : 0);
        if (!ran) { ClientQuits("the broom's right use did not run"); return; }
        Next(Step::Coast);
        return;
    }
    case Step::Coast: {
        FVector now{};
        if (!At(g_rock, now)) { ClientQuits("the rock's copy left"); return; }
        // The push seen here, or the host's said: from then a fixed coast, then the read.
        if (g_ticks == 0 && Dist(now, g_rest) < kMovedCm && !DC::SeenHas(std::string(kHead) + "host moved")) {
            if (Expired()) ClientQuits("the rock never moved, here or on the host");
            return;
        }
        if (++g_ticks < kCoastTicks) return;
        char line[120];
        std::snprintf(line, sizeof(line), "at=%.1f,%.1f,%.1f moved=%.0f", now.X, now.Y, now.Z, Dist(now, g_rest));
        ClientSays(std::string("exit ") + line);
        coop::dev::drill_hand::TakeIntoHandNow(L"None", nullptr);
        Next(Step::Done);
        return;
    }
    default:
        return;
    }
}

}  // namespace

void Tick(coop::net::Session* s) {
    static const bool on = coop::config::ResolveFlag(::coop::config_registry::rows::broom_drill);
    if (!on || !s || !s->running() || !s->connected() || g_step == Step::Done) return;
    if (s->role() == coop::net::Role::Host) HostTick(s);
    else ClientTick();
}

void OnDisconnect() {
    g_step = Step::Arm;
    g_stepMs = 0;
    g_ticks = 0;
    g_rock = nullptr;
    g_saidMoved = false;
}

}  // namespace coop::dev::broom_drill
