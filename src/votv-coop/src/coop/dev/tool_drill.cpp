// coop/dev/tool_drill.cpp -- see coop/dev/tool_drill.h.

#include "coop/dev/tool_drill.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/dev/drill_chat.h"
#include "coop/dev/drill_hand.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"
#include "coop/session/host_world_settle.h"
#include "coop/session/net_pump.h"
#include "coop/session/rig_verdict.h"
#include "coop/session/world_load_episode.h"

#include "ue_wrap/actors/growing_plant.h"
#include "ue_wrap/core/asset_load.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_mainplayer.h"
#include "ue_wrap/engine/hit_result.h"

#include <windows.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace coop::dev::tool_drill {
namespace {

namespace R  = ue_wrap::reflection;
namespace E  = ue_wrap::engine;
namespace GP = ue_wrap::growing_plant;
namespace DC = coop::dev::drill_chat;
namespace RV = coop::rig_verdict;
using ue_wrap::FVector;

constexpr const char* kHead       = "[TOOL] ";
constexpr uint64_t    kBoundMs    = 90000;  // any step to its event; past it the run says INVALID
constexpr uint32_t    kSeenTicks  = 90;     // the copy to the hand, and the hand to the act: each has crossed
constexpr uint32_t    kSettleTicks = 300;   // the act to the read: the host's answer has crossed
constexpr const wchar_t* kBushPath = L"/Game/objects/growingPlant_bush.growingPlant_bush_C";

// The plant's state as the judge reads it: its fertilizer, growth and water.
struct State {
    float fert = 0.f, grow = 0.f, water = 0.f;
};
bool Read(void* plant, State& s) {
    GP::Values v;
    if (!plant || !R::IsLive(plant) || !GP::Read(plant, v)) return false;
    s = State{v.fertilizer, v.grow, v.water};
    return true;
}
bool Close(float a, float b, float tol) { return std::fabs(a - b) <= tol; }

// fertilizer sets 600 (prop_fertilizer_C's left use on a plant with none); poog grows it whole; the growinator's shot grows it
// whole and sets its water to 100.
bool JudgeFert(const State& b, const State& n, const State& c) {
    return b.fert < 1.f && n.fert > 500.f && Close(c.fert, n.fert, 0.05f * n.fert + 1.f);
}
bool JudgeGrow(const State& b, const State& n, const State& c) {
    return b.grow < 0.5f && n.grow > 0.99f && Close(c.grow, n.grow, 0.02f);
}
// The shot sets the water to 100 from 300; the host's then evaporates while the drill settles (about 1 a second).
bool JudgeGrowWater(const State& b, const State& n, const State& c) {
    return JudgeGrow(b, n, c) && n.water > 80.f && n.water < 105.f && Close(c.water, n.water, 10.f);
}

struct Arm {
    const char*    name;
    const wchar_t* needle;  // the list_props row the hand takes holds this
    const wchar_t* cls;
    bool           shot;    // its `fired` with a hit on the plant (what its trace would hand it); else its use, the hit the player's
    bool (*judge)(const State& before, const State& now, const State& client);
    const char*    what;
};
const Arm kArms[] = {
    {"fertilizer", L"fertilizer", L"prop_fertilizer_C", false, &JudgeFert,
     "a fertilizer's left use on the plant: the host's fertilizer,grow,water before, now, and the client's"},
    {"poog", L"poo", L"prop_poog_C", false, &JudgeGrow,
     "a poog's left use on the plant: the host's fertilizer,grow,water before, now, and the client's"},
    {"growinator", L"growinator", L"prop_growinator_C", true, &JudgeGrowWater,
     "a growinator's shot at the plant: the host's fertilizer,grow,water before, now, and the client's"},
};

const Arm* TheArm() {
    static const Arm* const a = [] () -> const Arm* {
        const std::string v = coop::config::ResolveEnum(::coop::config_registry::rows::tool_drill);
        for (const Arm& x : kArms)
            if (v == x.name) return &x;
        return nullptr;
    }();
    return a;
}

// ---- the steps -----------------------------------------------------------------------------------
enum class Step : uint8_t { Arm, Bind, Find, Hold, Settle, Await, Done };
Step         g_step = Step::Arm;
uint64_t     g_stepMs = 0;
uint32_t     g_ticks = 0;
void*        g_plant = nullptr;
std::wstring g_key;
State        g_before{};

void Next(Step s) {
    g_step = s;
    g_stepMs = ::GetTickCount64();
    g_ticks = 0;
}
bool Expired() { return ::GetTickCount64() - g_stepMs > kBoundMs; }
std::string Fmt(const State& s) {
    char b[64];
    std::snprintf(b, sizeof(b), "%.3f,%.3f,%.3f", s.fert, s.grow, s.water);
    return b;
}
void* ByKey(const std::wstring& key) {
    std::vector<void*> v;
    GP::List(v);
    for (void* a : v)
        if (GP::Key(a) == key) return a;
    return nullptr;
}

void HostEnds(const Arm* a, RV::Outcome o, const std::string& why) {
    UE_LOGI("%shost %s: %s", kHead, o == RV::Outcome::Pass ? "PASS" : o == RV::Outcome::Fail ? "FAIL" : "INVALID", why.c_str());
    RV::Say((std::string("tool-") + a->name).c_str(), o, "%s", why.c_str());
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
        if (!rp || !rp->valid() || !rp->HasPose() || !E::TryGetActorLocation(rp->GetActor(), at)) {
            if (Expired()) HostEnds(a, RV::Outcome::Invalid, "the host's puppet of slot 1 never took a pose");
            return;
        }
        const FVector f = E::GetActorForwardVector(rp->GetActor());
        void* const cls = ue_wrap::asset_load::LoadObjectByPath(kBushPath);
        void* const cdo = R::FindClassDefaultObject(L"growingPlant_bush_C");
        g_plant = cls && cdo ? GP::Spawn(cls, L"", GP::Row(cdo), L"", true, FVector{at.X + f.X * 150.f, at.Y + f.Y * 150.f, at.Z - 80.f}, {})
                             : nullptr;
        g_key = g_plant ? GP::Key(g_plant) : L"";
        UE_LOGI("%shost: planted a bush before slot 1 (key %ls)", kHead, g_key.c_str());
        if (g_key.empty()) { HostEnds(a, RV::Outcome::Invalid, "the bush did not plant"); return; }
        Next(Step::Bind);
        return;
    }
    if (g_step == Step::Bind) {
        // Its values once its birth has drained, then the start the client's act is judged from.
        if (++g_ticks < kSeenTicks) return;
        GP::Values v;
        if (!R::IsLive(g_plant) || !GP::Read(g_plant, v)) { HostEnds(a, RV::Outcome::Invalid, "the host's bush is gone"); return; }
        v.fertilizer = 0.f;
        v.grow = 0.2f;
        v.water = 300.f;
        v.fruitGrow = 0.f;
        GP::Apply(g_plant, GP::Row(g_plant), v);
        if (!Read(g_plant, g_before)) { HostEnds(a, RV::Outcome::Invalid, "the host's bush has no state to read"); return; }
        std::string key(g_key.begin(), g_key.end());
        DC::Say(std::string(kHead) + "host armed key=" + key);
        Next(Step::Await);
        return;
    }
    if (g_step != Step::Await) return;
    std::string rest;
    if (DC::SeenRestOf(std::string(kHead) + "c1 exit ", &rest)) {
        State c{}, now{};
        const bool read = std::sscanf(rest.c_str(), "state=%f,%f,%f", &c.fert, &c.grow, &c.water) == 3;
        if (!Read(g_plant, now)) { HostEnds(a, RV::Outcome::Fail, "the host's bush is gone after the act"); return; }
        const std::string why = std::string(a->what) + ": " + Fmt(g_before) + " | " + Fmt(now) + " | " + (read ? Fmt(c) : rest);
        HostEnds(a, read && a->judge(g_before, now, c) ? RV::Outcome::Pass : RV::Outcome::Fail, why);
    } else if (DC::SeenRestOf(std::string(kHead) + "c1 done ", &rest)) {
        HostEnds(a, RV::Outcome::Invalid, "client: " + rest);
    } else if (Expired()) {
        HostEnds(a, RV::Outcome::Invalid, "the client never read its copy");
    }
}

// The held tool on the plant: its left use with the player's hit on it, or a shot's `fired` with the hit its own trace
// would have made (the growinator has no shot row: its press runs here and its trace aims by the player's arm).
bool Use(void* me, void* plant, bool shot) {
    E::MainPlayerGrabState g{};
    if (!E::ReadMainPlayerGrabState(me, g) || !g.holdingActor) return false;
    FVector at{};
    E::TryGetActorLocation(plant, at);
    if (shot) {
        ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(g.holdingActor), L"fired"));
        return f.valid() && ue_wrap::hit_result::Write(f, L"hit", plant, E::RootComponentOf(plant), at) && ue_wrap::Call(g.holdingActor, f);
    }
    if (!ue_wrap::hit_result::WriteField(me, L"hitResult", plant, E::RootComponentOf(plant), at)) return false;
    ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(g.holdingActor), L"playerHandUse_LMB"));
    return f.valid() && f.Set<void*>(L"player", me) && ue_wrap::Call(g.holdingActor, f);
}

void ClientTick(const Arm* a) {
    void* const me = coop::players::Registry::Get().Local();
    switch (g_step) {
    case Step::Arm:
        if (!coop::net_pump::HasAnnouncedWorldReady() || !me || coop::world_load_episode::InReconcileWindow()) return;
        ClientSays("ready");
        Next(Step::Find);
        return;
    case Step::Find: {
        std::string key;
        if (!DC::SeenRestOf(std::string(kHead) + "host armed key=", &key)) {
            if (Expired()) { ClientSays("done invalid the host never armed"); Next(Step::Done); }
            return;
        }
        g_key.assign(key.begin(), key.end());
        g_plant = ByKey(g_key);
        if (!g_plant) {
            if (Expired()) { ClientSays("done invalid no copy of the host's bush came"); Next(Step::Done); }
            return;
        }
        if (++g_ticks < kSeenTicks) return;
        if (!coop::dev::drill_hand::TakeRowMatching(a->needle, a->cls)) {
            ClientSays("done invalid the hand never held the arm's tool");
            Next(Step::Done);
            return;
        }
        Next(Step::Hold);
        return;
    }
    case Step::Hold: {
        // As long again: the host's mirror of this hand is there before the use is asked.
        if (++g_ticks < kSeenTicks) return;
        const bool ran = R::IsLive(g_plant) && Use(me, g_plant, a->shot);
        UE_LOGI("%sclient: the tool's use ran=%d", kHead, ran ? 1 : 0);
        if (!ran) { ClientSays("done invalid the use did not run"); Next(Step::Done); return; }
        Next(Step::Settle);
        return;
    }
    case Step::Settle: {
        if (++g_ticks < kSettleTicks) return;
        State s{};
        g_plant = ByKey(g_key);
        if (!Read(g_plant, s)) { ClientSays("done invalid the copy is gone"); Next(Step::Done); return; }
        ClientSays("exit state=" + Fmt(s));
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
    g_plant = nullptr;
    g_key.clear();
    g_before = State{};
}

}  // namespace coop::dev::tool_drill
