// coop/dev/sibling_drill.cpp -- see coop/dev/sibling_drill.h.

#include "coop/dev/sibling_drill.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/dev/drill_chat.h"
#include "coop/element/element.h"
#include "coop/element/registry.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"
#include "coop/session/host_world_settle.h"
#include "coop/session/net_pump.h"
#include "coop/session/rig_verdict.h"
#include "coop/session/world_load_episode.h"

#include "ue_wrap/actors/food.h"
#include "ue_wrap/actors/item_spawn.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/engine/engine.h"

#include <windows.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace coop::dev::sibling_drill {
namespace {

namespace R  = ue_wrap::reflection;
namespace E  = ue_wrap::engine;
namespace DC = coop::dev::drill_chat;
namespace RV = coop::rig_verdict;
using ue_wrap::FVector;

constexpr const char* kHead       = "[SIBLING] ";
constexpr uint64_t    kBoundMs    = 90000;  // any step to its event; past it the run says INVALID
constexpr uint32_t    kSeenTicks  = 90;     // the copy to the act: it has begun play here
constexpr uint32_t    kSettleTicks = 240;   // the act to the read: the host's answer has crossed

// ---- the arms ------------------------------------------------------------------------------------
// Each reads its state as three numbers; the judge compares the host's (before and now) with the client's.
struct State {
    float v[3] = {};
};

bool ReadHsv(void* a, State& s) {
    const int32_t off = a ? R::FindPropertyOffset(R::ClassOf(a), L"hsv") : -1;
    if (off < 0) return false;
    std::memcpy(s.v, static_cast<char*>(a) + off, sizeof(s.v));
    return true;
}
bool PickRed(void* a) {
    ue_wrap::ParamFrame f(a ? R::FindDispatchFunctionCached(R::ClassOf(a), L"intComs_applyColor") : nullptr);
    const float red[4] = {1.f, 0.f, 0.f, 1.f};
    return f.valid() && f.SetRaw(L"color", red, sizeof(red)) && ue_wrap::Call(a, f);
}
bool Near(const State& a, const State& b) {
    for (int i = 0; i < 3; ++i)
        if (std::fabs(a.v[i] - b.v[i]) > 0.02f * (i == 0 ? 360.f : 1.f)) return false;
    return true;
}
// The pick is pure red: hue 0, full saturation and value.
bool JudgeColour(const State& before, const State& now, const State& client) {
    const State red{{0.f, 1.f, 1.f}};
    return !Near(before, red) && Near(now, red) && Near(client, now);
}

bool ReadPuffball(void* a, State& s) {
    s.v[0] = ue_wrap::food::PuffballTransformArmed(a) ? 1.f : 0.f;
    return true;
}
bool JudgePuffball(const State&, const State& now, const State& client) { return now.v[0] == 1.f && client.v[0] == 0.f; }

struct Arm {
    const char*    name;
    const wchar_t* cls;
    bool (*act)(void*);  // the client's act on its copy; null: none
    bool (*read)(void*, State&);
    bool (*judge)(const State& before, const State& now, const State& client);
    const char*    what;
};
const Arm kArms[] = {
    {"kerfur_col", L"prop_kerfurOmega_col_C", &PickRed, &ReadHsv, &JudgeColour,
     "the client's red pick on its copy: the host's hsv before, now, and the client's"},
    {"mushroom7", L"prop_food_mushroom7_C", nullptr, &ReadPuffball, &JudgePuffball,
     "the puffball timer set: the host's before, now, and the client's"},
};

const Arm* TheArm() {
    static const Arm* const a = [] () -> const Arm* {
        const std::string v = coop::config::ResolveString(::coop::config_registry::rows::sibling_drill);
        for (const Arm& x : kArms)
            if (v == x.name) return &x;
        return nullptr;
    }();
    return a;
}

// ---- the steps -----------------------------------------------------------------------------------
enum class Step : uint8_t { Arm, Bind, Prep, Settle, Await, Done };
Step     g_step = Step::Arm;
uint64_t g_stepMs = 0;
uint32_t g_ticks = 0;
void*    g_prop = nullptr;
State    g_before{};

void Next(Step s) {
    g_step = s;
    g_stepMs = ::GetTickCount64();
    g_ticks = 0;
}
bool Expired() { return ::GetTickCount64() - g_stepMs > kBoundMs; }
bool At(void* o, FVector& out) { return o && R::IsLive(o) && E::TryGetActorLocation(o, out); }
std::string Fmt(const State& s) {
    char b[64];
    std::snprintf(b, sizeof(b), "%.3f,%.3f,%.3f", s.v[0], s.v[1], s.v[2]);
    return b;
}

void HostEnds(const Arm* a, RV::Outcome o, const std::string& why) {
    UE_LOGI("%shost %s: %s", kHead, o == RV::Outcome::Pass ? "PASS" : o == RV::Outcome::Fail ? "FAIL" : "INVALID", why.c_str());
    RV::Say((std::string("sibling-") + a->name).c_str(), o, "%s", why.c_str());
    Next(Step::Done);
}
void ClientSays(const std::string& what) {
    UE_LOGI("%sclient: %s", kHead, what.c_str());
    DC::Say(std::string(kHead) + "c1 " + what);
}

void HostTick(coop::net::Session* s, const Arm* a) {
    if (g_step == Step::Arm) {
        if (!coop::host_world_settle::Settled() || !s->IsSlotWorldReady(1)) return;
        if (!DC::SeenHas(std::string(kHead) + "c1 ready")) return;
        if (g_stepMs == 0) g_stepMs = ::GetTickCount64();  // the bound runs from the client's ready
        coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(1);
        FVector at{};
        if (!rp || !rp->valid() || !rp->HasPose() || !At(rp->GetActor(), at)) {
            if (Expired()) HostEnds(a, RV::Outcome::Invalid, "the host's puppet of slot 1 never took a pose");
            return;
        }
        const FVector f = E::GetActorForwardVector(rp->GetActor());
        g_prop = ue_wrap::item_spawn::Spawn(a->cls, FVector{at.X + f.X * 150.f, at.Y + f.Y * 150.f, at.Z + 20.f});
        UE_LOGI("%shost: laid a %ls before slot 1 (%d)", kHead, a->cls, g_prop ? 1 : 0);
        if (!g_prop) { HostEnds(a, RV::Outcome::Invalid, "the prop did not spawn"); return; }
        Next(Step::Bind);
        return;
    }
    if (g_step == Step::Bind) {
        // Its element id comes with its announce, after its begin play.
        const auto eid = R::IsLive(g_prop) ? coop::element::Registry::Get().EidForActor(g_prop) : coop::element::kInvalidId;
        if (eid == coop::element::kInvalidId) {
            if (Expired()) HostEnds(a, RV::Outcome::Invalid, "the prop never took an element id");
            return;
        }
        // The state the client's act starts from, read before the client can know the prop.
        if (!a->read(g_prop, g_before)) { HostEnds(a, RV::Outcome::Invalid, "the host's prop has no state to read"); return; }
        UE_LOGI("%shost: its eid is %u", kHead, static_cast<uint32_t>(eid));
        DC::Say(std::string(kHead) + "host armed eid=" + std::to_string(static_cast<uint32_t>(eid)));
        Next(Step::Prep);
        return;
    }
    if (g_step == Step::Prep) {
        if (!DC::SeenHas(std::string(kHead) + "c1 seen")) {
            if (Expired()) HostEnds(a, RV::Outcome::Invalid, "the client never saw its copy");
            return;
        }
        Next(Step::Await);
        return;
    }
    if (g_step != Step::Await) return;
    std::string rest;
    if (DC::SeenRestOf(std::string(kHead) + "c1 exit ", &rest)) {
        State c{}, now{};
        const bool read = std::sscanf(rest.c_str(), "state=%f,%f,%f", &c.v[0], &c.v[1], &c.v[2]) == 3;
        if (!R::IsLive(g_prop) || !a->read(g_prop, now)) { HostEnds(a, RV::Outcome::Fail, "the host's prop is gone after the act"); return; }
        const std::string why = std::string(a->what) + ": " + Fmt(g_before) + " | " + Fmt(now) + " | " + (read ? Fmt(c) : rest);
        HostEnds(a, read && a->judge(g_before, now, c) ? RV::Outcome::Pass : RV::Outcome::Fail, why);
    } else if (DC::SeenRestOf(std::string(kHead) + "c1 done ", &rest)) {
        HostEnds(a, RV::Outcome::Invalid, "client: " + rest);
    } else if (Expired()) {
        HostEnds(a, RV::Outcome::Invalid, "the client never read its copy");
    }
}

void ClientTick(const Arm* a) {
    void* const me = coop::players::Registry::Get().Local();
    switch (g_step) {
    case Step::Arm:
        if (!coop::net_pump::HasAnnouncedWorldReady() || !me || coop::world_load_episode::InReconcileWindow()) return;
        ClientSays("ready");
        Next(Step::Prep);
        return;
    case Step::Prep: {
        std::string eid;
        if (!DC::SeenRestOf(std::string(kHead) + "host armed eid=", &eid)) {
            if (Expired()) { ClientSays("done invalid the host never armed"); Next(Step::Done); }
            return;
        }
        g_prop = coop::element::LiveActorOfType(static_cast<coop::element::ElementId>(std::strtoul(eid.c_str(), nullptr, 10)),
                                                coop::element::ElementType::Prop);
        if (!g_prop) {
            if (Expired()) { ClientSays("done invalid no copy of the host's prop came"); Next(Step::Done); }
            return;
        }
        if (++g_ticks < kSeenTicks) return;
        ClientSays("seen");
        const bool ran = !a->act || a->act(g_prop);
        UE_LOGI("%sclient: the act on its copy ran=%d", kHead, ran ? 1 : 0);
        if (!ran) { ClientSays("done invalid the act did not run"); Next(Step::Done); return; }
        Next(Step::Settle);
        return;
    }
    case Step::Settle: {
        if (++g_ticks < kSettleTicks) return;
        State s{};
        if (!R::IsLive(g_prop) || !a->read(g_prop, s)) { ClientSays("done invalid the copy is gone"); Next(Step::Done); return; }
        ClientSays("exit state=" + Fmt(s));
        Next(Step::Done);
        return;
    }
    default:
        return;
    }
}

}  // namespace

void Tick(coop::net::Session* s) {
    const Arm* const a = TheArm();
    if (!a || !s || !s->running() || !s->connected() || g_step == Step::Done) return;
    if (s->role() == coop::net::Role::Host) HostTick(s, a);
    else if (coop::players::Registry::Get().LocalPeerId() == 1) ClientTick(a);
}

void OnDisconnect() {
    if (g_step == Step::Done) return;
    g_step = Step::Arm;
    g_stepMs = 0;
    g_ticks = 0;
    g_prop = nullptr;
    g_before = State{};
}

}  // namespace coop::dev::sibling_drill
