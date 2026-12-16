// coop/dev/sibling_drill.cpp -- see coop/dev/sibling_drill.h.

#include "coop/dev/sibling_drill.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/dev/drill_chat.h"
#include "coop/dev/drill_hand.h"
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
#include "ue_wrap/actors/sleep.h"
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
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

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
    if (!a) return false;
    s.v[0] = ue_wrap::food::PuffballTransformArmed(a) ? 1.f : 0.f;
    return true;
}
bool JudgePuffball(const State&, const State& now, const State& client) { return now.v[0] == 1.f && client.v[0] == 0.f; }

bool Call0(void* a, const wchar_t* fn) {
    ue_wrap::ParamFrame f(a ? R::FindDispatchFunctionCached(R::ClassOf(a), fn) : nullptr);
    return f.valid() && ue_wrap::Call(a, f);
}
bool CallPlayer(void* a, const wchar_t* fn) {
    void* const me = coop::players::Registry::Get().Local();
    ue_wrap::ParamFrame f(a && me ? R::FindDispatchFunctionCached(R::ClassOf(a), fn) : nullptr);
    return f.valid() && f.Set<void*>(L"player", me) && ue_wrap::Call(a, f);
}
bool ReadInt(void* a, const wchar_t* field, State& s) {
    const int32_t off = a ? R::FindPropertyOffset(R::ClassOf(a), field) : -1;
    if (off < 0) return false;
    s.v[0] = static_cast<float>(*reinterpret_cast<const int32_t*>(static_cast<char*>(a) + off));
    return true;
}
bool Same(const State& a, const State& b) { return a.v[0] == b.v[0] && a.v[1] == b.v[1] && a.v[2] == b.v[2]; }

// coal_s: the small coal in the hand, its left use on the grill's copy (the hit names the grill), adds one coal.
// The held item's use (fn) with the player's hit on the target's copy.
bool UseHeldOn(void* target, const wchar_t* fn) {
    void* const me = coop::players::Registry::Get().Local();
    E::MainPlayerGrabState g{};
    if (!me || !E::ReadMainPlayerGrabState(me, g) || !g.holdingActor) return false;
    FVector at{};
    E::TryGetActorLocation(target, at);
    return ue_wrap::hit_result::WriteField(me, L"hitResult", target, E::RootComponentOf(target), at) &&
           CallPlayer(g.holdingActor, fn);
}
bool CoalOnGrill(void* grill) { return UseHeldOn(grill, L"playerHandUse_LMB"); }
bool ReadCoals(void* a, State& s) { return ReadInt(a, L"coals", s); }
bool JudgeOneMore(const State& before, const State& now, const State& client) {
    return now.v[0] == before.v[0] + 1.f && Same(client, now);
}

// floppy: the host's box is given two discs (its addFloppy, as a disc put in it), then the client's take (getFloppy,
// its action 7) pops one.
void Fill(void* box) {
    FVector at{};
    E::TryGetActorLocation(box, at);
    void* const disc = ue_wrap::item_spawn::Spawn(L"prop_floppyDisc_C", FVector{at.X, at.Y, at.Z + 60.f});
    ue_wrap::ParamFrame f(disc ? R::FindDispatchFunctionCached(R::ClassOf(box), L"addFloppy") : nullptr);
    int added = 0;
    for (int i = 0; i < 2 && f.valid(); ++i)
        added += f.Set<int32_t>(L"type", 0) && f.Set<void*>(L"object", disc) && ue_wrap::Call(box, f) ? 1 : 0;
    if (disc) E::DestroyActor(disc);
    UE_LOGI("[SIBLING] host: the floppy box given %d disc(s)", added);
}
bool TakeFloppy(void* box) { return CallPlayer(box, L"getFloppy"); }
bool ReadFloppies(void* a, State& s) {
    const int32_t off = a ? R::FindPropertyOffset(R::ClassOf(a), L"floppyTypes") : -1;
    if (off < 0) return false;
    s.v[0] = static_cast<float>(*reinterpret_cast<const int32_t*>(static_cast<char*>(a) + off + 8));  // the TArray's count
    return true;
}
bool JudgeOneLess(const State& before, const State& now, const State& client) {
    return before.v[0] > 0.f && now.v[0] == before.v[0] - 1.f && Same(client, now);
}

// tripod: the spotlight tripod's head (its child actor `lighhead`), switched by its toggleLight.
// `lighhead` holds the head itself (prop_act_switch reads it so); a child actor component's ChildActor is read if not.
void* HeadOf(void* tripod) {
    const int32_t off = tripod ? R::FindPropertyOffset(R::ClassOf(tripod), L"lighhead") : -1;
    void* const v = off >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(tripod) + off) : nullptr;
    if (!v || !R::IsLive(v)) return nullptr;
    const int32_t co = R::FindPropertyOffset(R::ClassOf(v), L"ChildActor");
    void* const head = co >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(v) + co) : v;
    return head && R::IsLive(head) ? head : nullptr;
}
bool ToggleHead(void* tripod) {
    void* const head = HeadOf(tripod);
    if (head) UE_LOGI("[SIBLING] the tripod's head is a %ls", R::ToString(R::NameOf(R::ClassOf(head))).c_str());
    return head && Call0(head, L"toggleLight");
}
bool ReadHeadOn(void* tripod, State& s) {
    void* const head = HeadOf(tripod);
    int32_t off = -1;
    uint8_t mask = 0;
    if (!head || !R::FindBoolProperty(R::ClassOf(head), L"active", off, mask) || off < 0) return false;
    s.v[0] = (static_cast<uint8_t*>(head)[off] & mask) ? 1.f : 0.f;
    return true;
}
bool JudgeFlipped(const State& before, const State& now, const State& client) {
    return !Same(before, now) && Same(client, now);
}

// canopener: an opener in the hand, its left use with the hit on the canned food's copy: the can opened.
bool OpenCan(void* can) { return UseHeldOn(can, L"playerHandUse_LMB"); }
bool ReadOpened(void* a, State& s) {
    int32_t off = -1;
    uint8_t mask = 0;
    if (!a || !R::FindBoolProperty(R::ClassOf(a), L"opened", off, mask) || off < 0) return false;
    s.v[0] = (static_cast<uint8_t*>(a)[off] & mask) ? 1.f : 0.f;
    return true;
}

// timeclock: a clock in the hand, its right use (asked of the host, which presses its mirror of this clock). The
// state is the world's speed (v0), the laid clock unread: the host's changed and the client's is the host's
// (coop/world/world_speed_sync).
bool PressClock(void*) {
    void* const me = coop::players::Registry::Get().Local();
    E::MainPlayerGrabState g{};
    return me && E::ReadMainPlayerGrabState(me, g) && g.holdingActor && CallPlayer(g.holdingActor, L"playerHandUse_RMB");
}
bool ReadWorldSpeed(void*, State& s) {
    s.v[0] = ue_wrap::sleep::GetGlobalTimeDilation();
    return s.v[0] > 0.f;
}
bool JudgeSpeed(const State& before, const State& now, const State& client) {
    return std::fabs(now.v[0] - before.v[0]) > 0.05f && std::fabs(client.v[0] - now.v[0]) < 0.01f;
}

// pin: a pin in the hand, its right use with the hit on the rock's copy: a pinned nail (nail_pin_C) at the hit.
bool PinRock(void* rock) { return UseHeldOn(rock, L"playerHandUse_RMB"); }
// The live actors of `cls` within `cm` of `at`.
// With `row`, only props whose name field (their list_props row) is it.
bool RowIs(void* o, const wchar_t* row) {
    static const int32_t off = [] { void* c = R::FindClass(L"prop_C"); return c ? R::FindPropertyOffset(c, L"name") : -1; }();
    if (!row) return true;
    if (off < 0) return false;
    R::FName n{};
    std::memcpy(&n, static_cast<const uint8_t*>(o) + off, sizeof(n));
    return _wcsicmp(R::ToString(n).c_str(), row) == 0;
}
int CountNear(const wchar_t* cls, const FVector& at, float cm, const wchar_t* row = nullptr) {
    int n = 0;
    for (void* o : R::FindObjectsByClass(cls)) {
        FVector p{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !RowIs(o, row) ||
            !E::TryGetActorLocation(o, p))
            continue;
        if ((p.X - at.X) * (p.X - at.X) + (p.Y - at.Y) * (p.Y - at.Y) + (p.Z - at.Z) * (p.Z - at.Z) <= cm * cm) ++n;
    }
    return n;
}
// The pinned nails within 1 m of the prop.
bool ReadPins(void* a, State& s) {
    FVector at{};
    if (!E::TryGetActorLocation(a, at)) return false;
    s.v[0] = static_cast<float>(CountNear(L"nail_pin_C", at, 100.f));
    return true;
}

// sharknife: the shark knife's left use with the hit on the carrot's copy slices it: the carrot ends on the host and here.
bool SliceCarrot(void* carrot) { return UseHeldOn(carrot, L"playerHandUse_LMB"); }
bool ReadLive(void* a, State& s) {
    s.v[0] = a ? 1.f : 0.f;
    return true;
}

// dirtyjar: the jar's wash (enteredTheWater, its replaceProp to a clean jar), run on both copies as a water entry runs on
// each: the dirty jar ends and one clean jar stands where it was, on the host and here. The state is the dirty jar alive
// (v0) and the clean jars (a prop_C, row cleanJar) within 1.5 m of where it stood (v1); the spot is kept from its last read alive.
bool Wash(void* jar) { return Call0(jar, L"enteredTheWater"); }
void HostWash(void* jar) { UE_LOGI("[SIBLING] host: the jar's wash ran=%d", Wash(jar) ? 1 : 0); }
bool ReadJar(void* a, State& s) {
    static FVector spot{};
    static bool    have = false;
    if (a && E::TryGetActorLocation(a, spot)) have = true;
    if (!have) return false;
    s.v[0] = a ? 1.f : 0.f;
    s.v[1] = static_cast<float>(CountNear(L"prop_C", spot, 150.f, L"cleanJar"));
    return true;
}
bool JudgeWashed(const State& before, const State& now, const State& client) {
    return before.v[0] == 1.f && before.v[1] == 0.f && now.v[0] == 0.f && now.v[1] == 1.f && Same(client, now);
}

// husk: the host runs a step on its upright banana husk as slot 1's puppet, as the puppet's footsteps would: no machine but
// the stepper's runs it, so the husk stays (v0-v2 its place) on the host and the client.
void HostPuppetStep(void* husk) {
    coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(1);
    void* const body = rp && rp->valid() ? rp->GetActor() : nullptr;
    FVector at{};
    E::TryGetActorLocation(husk, at);
    ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(husk), L"steppedOn"));
    const bool ran = body && f.valid() && f.Set<void*>(L"player", body) &&
                     ue_wrap::hit_result::Write(f, L"hit", husk, E::RootComponentOf(husk), at) && ue_wrap::Call(husk, f);
    UE_LOGI("[SIBLING] host: slot 1's puppet stepped on the husk ran=%d", ran ? 1 : 0);
}
bool ReadPlace(void* a, State& s) {
    FVector at{};
    if (!a || !E::TryGetActorLocation(a, at)) return false;
    s = State{{at.X, at.Y, at.Z}};
    return true;
}
// Sideways only: the husk may still be settling from its birth when the "before" is read; a step's kick is along the floor.
float Apart(const State& a, const State& b) {
    return std::sqrt((a.v[0] - b.v[0]) * (a.v[0] - b.v[0]) + (a.v[1] - b.v[1]) * (a.v[1] - b.v[1]));
}
bool JudgeStill(const State& before, const State& now, const State& client) { return Apart(before, now) < 3.f && Apart(now, client) < 30.f; }

// jarorigin: the dirty jar's wash by its other water entry (enterWaterOrigin), on both copies, judged as dirtyjar.
bool WashOrigin(void* jar) { return Call0(jar, L"enterWaterOrigin"); }
void HostWashOrigin(void* jar) { UE_LOGI("[SIBLING] host: the jar's origin wash ran=%d", WashOrigin(jar) ? 1 : 0); }

// coffee: the client's eat of its copy of the host's coffee leaves one empty cup (a prop_C, row cup) by it, the host's, on
// both. v0 the coffee alive, v1 the cups within 1.5 m of where it stood.
bool Drink(void* coffee) { return Call0(coffee, L"eaten"); }
bool ReadCups(void* a, State& s) {
    static FVector spot{};
    static bool    have = false;
    if (a && E::TryGetActorLocation(a, spot)) have = true;
    if (!have) return false;
    s.v[0] = a ? 1.f : 0.f;
    s.v[1] = static_cast<float>(CountNear(L"prop_C", spot, 150.f, L"cup"));
    return true;
}
bool JudgeCup(const State& before, const State& now, const State& client) {
    return before.v[1] == 0.f && now.v[1] == 1.f && client.v[1] == 1.f;
}

struct Arm {
    const char*    name;
    const wchar_t* cls;
    bool (*act)(void*);  // the client's act on its copy; null: none
    bool (*read)(void*, State&);
    bool (*judge)(const State& before, const State& now, const State& client);
    const char*    what;
    void (*prep)(void*) = nullptr;     // HOST: what its prop is given before its start state is read
    const wchar_t* needle = nullptr;   // CLIENT: a list_props row holding this, of class handCls, into the hand first
    const wchar_t* handCls = nullptr;
    void (*hostAct)(void*) = nullptr;  // HOST: its act on its own prop once the client has seen its copy
};
// The arms and their reds: kerfur_col, a client's colour pick on a custom-colour Omega reaches the host (red
// kerfur_color_ask_off); mushroom7, the puffball timer is the host's alone (puffball_clear_off); coal_s, a small coal's
// use on a grill adds one on the host (prop_act_port_ask_off); floppy, a client's take from a filled box is one less on
// the host (floppybox_ops_off); tripod, a client's switch of a tripod's head flips the host's (prop_switch_host_refuse);
// pin, a client's pin in a rock is one pinned nail on the host and the client (pin_ask_off); canopener, a client's
// opened can is opened on the host (can_publish_off); timeclock, a client's press changes the host's world speed
// (world_speed_apply_off; prop_act_port_ask_off: the press is the client's alone); sharknife, a client's slice ends the
// host's carrot (prop_act_port_ask_off); dirtyjar, a wash on both copies leaves one clean jar on each (prop_act_port_gate_off
// on the client: its own wash runs and it holds two).
const Arm kArms[] = {
    {"kerfur_col", L"prop_kerfurOmega_col_C", &PickRed, &ReadHsv, &JudgeColour,
     "the client's red pick on its copy: the host's hsv before, now, and the client's"},
    {"mushroom7", L"prop_food_mushroom7_C", nullptr, &ReadPuffball, &JudgePuffball,
     "the puffball timer set: the host's before, now, and the client's"},
    {"coal_s", L"prop_bbq_C", &CoalOnGrill, &ReadCoals, &JudgeOneMore,
     "a small coal's left use on the grill: the host's coals before, now, and the client's", nullptr, L"coal", L"prop_coal_s_C"},
    {"floppy", L"prop_floppyBox_C", &TakeFloppy, &ReadFloppies, &JudgeOneLess,
     "a floppy taken from the box: the host's discs before, now, and the client's", &Fill},
    {"pin", L"prop_rock_C", &PinRock, &ReadPins, &JudgeOneMore,
     "a pin's right use on the rock: the host's pinned nails by it before, now, and the client's", nullptr, L"pin", L"prop_pin_C"},
    {"tripod", L"prop_spotlight_C", &ToggleHead, &ReadHeadOn, &JudgeFlipped,
     "the tripod head's switch: the host's before, now, and the client's"},
    {"canopener", L"prop_cannedFood_C", &OpenCan, &ReadOpened, &JudgeFlipped,
     "an opener's left use on the can: the host's opened before, now, and the client's", nullptr, L"opener", L"prop_canopener_C"},
    {"timeclock", L"prop_timeclock_C", &PressClock, &ReadWorldSpeed, &JudgeSpeed,
     "a clock's right use: the host's world speed before, now, and the client's", nullptr, L"clock", L"prop_timeclock_C"},
    {"sharknife", L"prop_carrot_C", &SliceCarrot, &ReadLive, &JudgeFlipped,
     "a shark knife's left use on the carrot: the host's carrot alive before, now, and the client's", nullptr, L"shark",
     L"prop_shArKnife_C"},
    {"dirtyjar", L"prop_dirtyjar_C", &Wash, &ReadJar, &JudgeWashed,
     "the jar's wash on both copies: the host's dirty jar alive and clean jars by it before, now, and the client's", nullptr,
     nullptr, nullptr, &HostWash},
    {"husk", L"prop_bananaHusk_C", nullptr, &ReadPlace, &JudgeStill,
     "slot 1's puppet's step on the host's husk: the host's husk place before, now, and the client's", nullptr, nullptr, nullptr,
     &HostPuppetStep},
    {"jarorigin", L"prop_dirtyjar_C", &WashOrigin, &ReadJar, &JudgeWashed,
     "the jar's origin wash on both copies: the host's dirty jar alive and clean jars by it before, now, and the client's",
     nullptr, nullptr, nullptr, &HostWashOrigin},
    {"coffee", L"prop_food_coffeeCup_C", &Drink, &ReadCups, &JudgeCup,
     "the client's drink of its coffee: the host's coffee alive and cups by it before, now, and the client's"},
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
bool     g_held = false;  // CLIENT: the arm's item is in the hand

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
        if (a->prep) a->prep(g_prop);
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
        if (a->hostAct && R::IsLive(g_prop)) a->hostAct(g_prop);
        Next(Step::Await);
        return;
    }
    if (g_step != Step::Await) return;
    std::string rest;
    if (DC::SeenRestOf(std::string(kHead) + "c1 exit ", &rest)) {
        State c{}, now{};
        const bool read = std::sscanf(rest.c_str(), "state=%f,%f,%f", &c.v[0], &c.v[1], &c.v[2]) == 3;
        // A prop the act ended reads as null.
        if (!a->read(R::IsLive(g_prop) ? g_prop : nullptr, now)) { HostEnds(a, RV::Outcome::Fail, "the host's prop is gone after the act"); return; }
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
        // A held item first, then as long again: the host's mirror of this hand is there before the act is asked.
        if (a->needle && !g_held) {
            if (!coop::dev::drill_hand::TakeRowMatching(a->needle, a->handCls)) { ClientSays("done invalid the hand never held the arm's item"); Next(Step::Done); return; }
            g_held = true;
            g_ticks = 0;
            return;
        }
        ClientSays("seen");
        State pre{};
        a->read(g_prop, pre);  // a read of the live copy first: an arm whose act ends it keeps its spot
        const bool ran = !a->act || a->act(g_prop);
        UE_LOGI("%sclient: the act on its copy ran=%d", kHead, ran ? 1 : 0);
        if (!ran) { ClientSays("done invalid the act did not run"); Next(Step::Done); return; }
        Next(Step::Settle);
        return;
    }
    case Step::Settle: {
        if (++g_ticks < kSettleTicks) return;
        State s{};
        if (!a->read(R::IsLive(g_prop) ? g_prop : nullptr, s)) { ClientSays("done invalid the copy is gone"); Next(Step::Done); return; }
        ClientSays("exit state=" + Fmt(s));
        if (a->needle) coop::dev::drill_hand::TakeIntoHandNow(L"None", nullptr);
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
    g_held = false;
}

}  // namespace coop::dev::sibling_drill
