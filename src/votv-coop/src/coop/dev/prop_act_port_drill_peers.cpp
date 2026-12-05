// coop/dev/prop_act_port_drill_peers.cpp -- the clients' half of the ported families' drill: the asker is walked to each step's prop
// by the director and presses the game's own verb on its copy, then says the answer it took; the witness (and, for the join arm,
// the joiner) judges its copies against the host's words. See coop/dev/prop_act_port_drill.h.

#include "prop_act_port_drill_detail.h"

#include "coop/dev/director/director.h"
#include "coop/dev/drill_hand.h"
#include "coop/element/player.h"
#include "coop/element/registry.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/player/hand_item.h"
#include "coop/player/players_registry.h"
#include "coop/props/prop_act_port_dev.h"
#include "coop/props/prop_act_request.h"
#include "coop/props/prop_act_state.h"

#include "ue_wrap/actors/prop_use.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/class_resolve.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_attach.h"
#include "ue_wrap/engine/hit_result.h"

#include <cstring>
#include <memory>
#include <unordered_map>

namespace coop::dev::prop_act_port_drill::detail {

namespace RV  = coop::rig_verdict;
namespace R   = ue_wrap::reflection;
namespace E   = ue_wrap::engine;
namespace KD  = coop::prop_act_kit::dev;
namespace PAR = coop::prop_act_request;
namespace PAS = coop::prop_act_state;
using coop::net::PropActReason;

namespace {

constexpr uint32_t kBound = 0x7F;   // the witness's word that its copies are bound (the tell arm), as a step

uint32_t g_eids[kMaxSteps] = {};
uint8_t g_flags0[kMaxSteps] = {};
int32_t g_value0[kMaxSteps] = {};
size_t g_eidCount = 0, g_initCount = 0;
bool g_inInit = false, g_judge = false, g_boundSaid = false;
size_t g_step = 0;
int g_phase = 0;
uint64_t g_at = 0;
bool g_clocked = false;
KD::Seen g_seenBefore;
uint32_t g_refusedBefore = 0;
std::shared_ptr<coop::director::BackgroundWalk> g_walk;
void* g_cookinator = nullptr;
struct Wrote {
    bool seen = false;
    uint8_t flags = 0;
    int32_t value = 0;
};
std::unordered_map<uint32_t, Wrote> g_wrote;   // the join arm: the last snapshot write onto each copy, by element id
uint32_t g_expect[kMaxSteps] = {};
size_t g_expected = 0;

void Go(int phase) {
    g_phase = phase;
    g_at = Now();
}
bool Late(const char* why) {
    if (Now() - g_at <= kBoundMs) return false;
    Finish(RV::Outcome::Invalid, "%s", why);
    return true;
}

size_t StepCount() {
    size_t n = 0;
    Steps(n);
    return n;
}
void* Copy(size_t i) { return g_eids[i] ? coop::element::LivePropActor(static_cast<coop::element::ElementId>(g_eids[i])) : nullptr; }
bool Named() { return g_eidCount == StepCount() && g_initCount == StepCount(); }

uint32_t RefusedTotal() {
    uint32_t n = 0;
    for (uint8_t r = 1; r < coop::net::kPropActReasons; ++r) n += PAR::dev::RefusedCount(static_cast<PropActReason>(r));
    return n;
}

void OnWrite(void* prop, uint8_t /*kind*/, const uint8_t* bytes, uint8_t len, bool join) {
    if (!join) return;
    Wrote w{true, len >= 2 ? bytes[1] : (len ? bytes[0] : static_cast<uint8_t>(0)), 0};
    if (len == 6) std::memcpy(&w.value, bytes + 2, sizeof(w.value));
    g_wrote[EidOf(prop)] = w;
}

// ---- the asker's presses ----

bool Walk(void* to) {
    ue_wrap::FVector at{};
    if (!to || !E::TryGetActorLocation(to, at)) return false;
    g_walk = coop::director::StartBackgroundWalk(at, kWalkReachCm, kWalkDeadlineS);
    return g_walk != nullptr;
}
int WalkState() { return g_walk ? g_walk->state.load() : 2; }

bool Call0(void* o, const wchar_t* fn) {
    ue_wrap::ParamFrame f(o ? R::FindDispatchFunctionCached(R::ClassOf(o), fn) : nullptr);
    return f.valid() && ue_wrap::Call(o, f);
}

void* GamemodeCar() {
    void* const cls = ue_wrap::object_index::ClassByName(L"mainGamemode_C");
    void* gm = nullptr;
    if (cls)
        ue_wrap::object_index::ForEachInstanceOfKind(
            cls, [](void* ctx, void* o, int32_t) { if (!*static_cast<void**>(ctx) && R::IsLive(o)) *static_cast<void**>(ctx) = o; }, &gm);
    const int32_t off = gm ? R::FindPropertyOffset(R::ClassOf(gm), L"car") : -1;
    void* const car = off >= 0 ? *reinterpret_cast<void* const*>(static_cast<const char*>(gm) + off) : nullptr;
    return car && R::IsLive(car) ? car : nullptr;
}

// A tripod's turn: its x stepped by ten within its clamp, and its own setAngle, as an input step runs it.
bool Turn(void* tripod) {
    const int32_t off = R::FindPropertyOffset(R::ClassOf(tripod), L"angle_x");
    if (off < 0) return false;
    int32_t& x = *reinterpret_cast<int32_t*>(static_cast<char*>(tripod) + off);
    x = x + 10 <= 45 ? x + 10 : x - 10;
    return Call0(tripod, L"setAngle");
}

// A cookinator of the asker's own, fired with its hit on the prop, as its shot's trace ends there.
bool Fire(void* target, const wchar_t* gunCls) {
    void* const me = coop::players::Registry::Get().Local();
    ue_wrap::FVector at{}, t{};
    if (!me || !E::TryGetActorLocation(me, at) || !E::TryGetActorLocation(target, t)) return false;
    if (!g_cookinator || !R::IsLive(g_cookinator)) {
        const auto r = ue_wrap::class_resolve::ResolveClass(gunCls, ue_wrap::class_resolve::AnyFamily(), ue_wrap::class_resolve::Load::Immediate);
        const bool found = r.state == ue_wrap::class_resolve::ClassState::Found && r.cls;
        g_cookinator = found ? E::SpawnActor(r.cls, ue_wrap::FVector{at.X, at.Y, at.Z + 200.f}) : nullptr;
    }
    ue_wrap::ParamFrame f(g_cookinator ? R::FindDispatchFunctionCached(R::ClassOf(g_cookinator), L"fired") : nullptr);
    return f.valid() && ue_wrap::hit_result::Write(f, L"hit", target, E::RootComponentOf(target), t) && ue_wrap::Call(g_cookinator, f);
}

bool Press(size_t i, void* copy) {
    size_t n = 0;
    const Step& st = Steps(n)[i];
    void* const me = coop::players::Registry::Get().Local();
    ue_wrap::FVector at{};
    if (copy) E::TryGetActorLocation(copy, at);
    switch (st.press) {
    case Press::Action:
        if (copy && st.fn) SetBoolField(copy, st.fn, true);
        return me && copy && ue_wrap::prop_use::CallActionOptionIndex(copy, me, nullptr, at, st.action, nullptr);
    case Press::Call:    return copy && Call0(copy, st.fn);
    case Press::Turn:    return copy && Turn(copy);
    case Press::Fired:   return copy && Fire(copy, st.fn);
    case Press::CarKeys: return Call0(GamemodeCar(), L"alarm");
    case Press::HandEat: return Call0(coop::hand_item::LocalHandActor(), L"eaten");
    }
    return false;
}

// The forged arm: a Self leftover ask, the hand's banana, naming the witness's player instead of this one's.
bool AskForged() {
    void* const hand = coop::hand_item::LocalHandActor();
    if (!g_eids[0] || !hand) return false;   // the witness's player as the host knows it, its first word
    PAR::Pending p;
    p.eid = g_eids[0];
    p.row = PAR::kFamily;
    p.target.Set(hand);
    std::memset(p.verb, 0, sizeof(p.verb));
    p.verb[0] = 2;   // the leftover
    p.verb[1] = 1;   // a banana, from the hand
    const bool ok = PAR::Ask(p, coop::net::PropActFamily::Self);
    if (ok) KD::NoteAsked();
    return ok;
}

void AskerStep(coop::net::Session& s) {
    size_t n = 0;
    const Step* const steps = Steps(n);
    if (!Named()) {
        if (Now() - g_at > kNameBoundMs) Finish(RV::Outcome::Invalid, "the host never named the steps' props");
        return;
    }
    const Arm arm = CurrentArm();
    if (g_step >= n) return;
    const Step& st = steps[g_step];
    void* const copy = st.cls ? Copy(g_step) : nullptr;
    switch (g_phase) {
    case 0: {   // the copy bound and holding the host's state before the press
        if (st.cls && !copy) return void(Late("a step's copy never appeared"));
        uint8_t f = 0;
        int32_t v = 0;
        if (st.state && (!ReadState(copy, f, v) || f != g_flags0[g_step] || (v & 0xFFFF) != (g_value0[g_step] & 0xFFFF)))
            return void(Late("a step's copy never took the host's state before its press"));
        if (arm == Arm::Gate && (!ReadState(copy, f, v) || f != 1)) return void(Late("the varg's copy never turned to coal"));
        if (arm == Arm::Gate || !st.cls) return Go(2);
        if (!Walk(copy)) return Finish(RV::Outcome::Invalid, "the walk to step %zu did not start", g_step);
        return Go(1);
    }
    case 1:
        if (WalkState() == 2) return Finish(RV::Outcome::Invalid, "the walk to step %zu (%s) did not arrive", g_step, st.what);
        if (WalkState() == 1) Go(2);
        return;
    case 2:   // a hand's item, when the step needs one
        if (st.hold && !coop::dev::drill_hand::TakeIntoHandNow(st.hold, st.holdCls))
            return Finish(RV::Outcome::Invalid, "the hand did not take a %ls", st.hold);
        return Go(3);
    case 3: {
        if (st.hold && !coop::hand_item::LocalHandActor()) return void(Late("the hand never showed its item"));
        g_seenBefore = KD::Read();
        g_refusedBefore = RefusedTotal();
        if (arm == Arm::Gate) {
            if (!Press(g_step, copy)) return Finish(RV::Outcome::Invalid, "the varg's water entry could not be called on its copy");
            uint8_t f = 0;
            int32_t v = 0;
            ReadState(copy, f, v);
            SendWord(s, (f == 1 ? kHeld : kMoved) | static_cast<uint32_t>(g_step));
            return Go(9);
        }
        const bool pressed = arm == Arm::Forged ? AskForged() : Press(g_step, copy);
        if (!pressed && arm != Arm::Forged) return Finish(RV::Outcome::Invalid, "step %zu (%s) could not be pressed", g_step, st.what);
        Fact("step %zu (%s) pressed", g_step, st.what);
        if (KD::Read().asked == g_seenBefore.asked) {
            SendWord(s, kNotAsked | static_cast<uint32_t>(g_step));
            return Go(9);
        }
        return Go(4);
    }
    case 4: {   // the answer: a HostRun family's reply, or a client use's closed record (committed or refused)
        bool done = false, granted = false;
        if (st.commit) {
            done = PAR::dev::PendingId() == 0;
            granted = RefusedTotal() == g_refusedBefore;
        } else {
            const KD::Seen now = KD::Read();
            done = now.replies > g_seenBefore.replies;
            granted = now.granted > g_seenBefore.granted;
        }
        if (!done) return void(Late("a step's answer never came"));
        SendWord(s, (granted ? kGranted : kRefused) | static_cast<uint32_t>(g_step));
        Fact("step %zu (%s) answered %s", g_step, st.what, granted ? "granted" : "refused");
        ++g_step;
        return Go(0);
    }
    default: return;
    }
}

// ---- the witness's and the joiner's judgement ----

void WitnessData(uint32_t w) {
    const uint32_t i = StepOf(w);
    void* const copy = i < kMaxSteps ? Copy(i) : nullptr;
    uint8_t f = 0;
    int32_t v = 0;
    if (!copy || !ReadState(copy, f, v)) return Finish(RV::Outcome::Invalid, "the witness's copy of step %u does not read", i);
    Fact("step %u: the host's state flags %u value %d; this copy flags %u value %d", i, static_cast<unsigned>(FlagsOf(w)), ValueOf(w),
         static_cast<unsigned>(f), v & 0xFFFF);
    if (f != FlagsOf(w) || (v & 0xFFFF) != ValueOf(w))
        return Finish(RV::Outcome::Fail, "the witness's copy of step %u (flags %u, value %d) did not take the host's state (flags %u, value %d)",
                      i, static_cast<unsigned>(f), v & 0xFFFF, static_cast<unsigned>(FlagsOf(w)), ValueOf(w));
}

void JoinerJudge() {
    if (g_expected < StepCount()) return void(Late("the joiner never had the host's words"));
    for (size_t i = 0; i < g_expected; ++i) {
        const auto it = g_wrote.find(g_eids[i]);
        if (it == g_wrote.end() || !it->second.seen)
            return Finish(RV::Outcome::Fail, "the joiner's copy of step %zu took no snapshot of the host's state", i);
        if (it->second.flags != FlagsOf(g_expect[i]) || (it->second.value & 0xFFFF) != ValueOf(g_expect[i]))
            return Finish(RV::Outcome::Fail, "the joiner's step %zu snapshot (flags %u, value %d) is not the host's (flags %u, value %d)", i,
                          static_cast<unsigned>(it->second.flags), it->second.value & 0xFFFF, static_cast<unsigned>(FlagsOf(g_expect[i])),
                          ValueOf(g_expect[i]));
    }
    Finish(RV::Outcome::Pass, "the joiner's curio, critter, stock and gadget copies took the host's exact state in the snapshot");
}

void OnWord(coop::net::Session& s, Who who, uint32_t w) {
    const size_t n = StepCount();
    if (CurrentArm() == Arm::Join) {
        if (!g_judge) {
            if (w == kJudge) g_judge = true;
            else if (g_eidCount < n) g_eids[g_eidCount++] = w;
        } else if (IsData(w) && g_expected < n) {
            g_expect[g_expected++] = w;
            g_at = Now();   // the joiner's wait counts from the host's words
        }
        return;
    }
    if (g_eidCount < n) {
        g_eids[g_eidCount++] = w;
        return;
    }
    if (w == kInit) {
        g_inInit = true;
        return;
    }
    if (g_inInit && IsData(w) && g_initCount < n) {
        g_flags0[g_initCount] = FlagsOf(w);
        g_value0[g_initCount++] = ValueOf(w);
        if (g_initCount == n) {
            g_inInit = false;
            Go(0);   // the steps are named: each wait counts from here
            Fact("the host named %zu steps: eids %u %u %u %u", n, g_eids[0], n > 1 ? g_eids[1] : 0u, n > 2 ? g_eids[2] : 0u,
                 n > 3 ? g_eids[3] : 0u);
        }
        return;
    }
    if (IsData(w) && who == Who::Witness) {
        WitnessData(w);
        if (!Ended()) SendWord(s, kTook | StepOf(w));
    }
}

}  // namespace

void PeerTick(coop::net::Session& s, Who who) {
    if (!g_clocked) {   // a bound counts from the session's start, never from zero
        g_clocked = true;
        Go(0);
    }
    if (CurrentArm() == Arm::Join) PAS::dev::SetOnWrite(&OnWrite);
    uint32_t w = 0;
    while (NextWord(w)) {
        if (Ended()) return;
        OnWord(s, who, w);
    }
    if (Ended()) return;
    const Arm arm = CurrentArm();
    if (arm == Arm::Join) {
        if (who == Who::Witness && g_judge) JoinerJudge();
        return;
    }
    if (who == Who::Asker) {
        if (arm != Arm::Tell) AskerStep(s);
        return;
    }
    // The witness: in the tell arm, its copies bound is the host's cue to press.
    if (arm == Arm::Tell && Named() && !g_boundSaid && Copy(0)) {
        g_boundSaid = true;
        SendWord(s, kTook | kBound);
    }
}

void PeerArmReset() {
    PeerReset();
    for (size_t i = 0; i < kMaxSteps; ++i) {
        g_eids[i] = 0;
        g_flags0[i] = 0;
        g_value0[i] = 0;
        g_expect[i] = 0;
    }
}

void PeerReset() {
    g_clocked = false;
    if (g_walk) coop::director::CancelBackgroundWalk(*g_walk);
    g_walk.reset();
    g_eidCount = g_initCount = g_expected = 0;
    g_inInit = g_judge = g_boundSaid = false;
    g_step = 0;
    g_phase = 0;
    g_wrote.clear();
}

}  // namespace coop::dev::prop_act_port_drill::detail
