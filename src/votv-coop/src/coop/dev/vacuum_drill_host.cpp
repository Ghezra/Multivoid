// coop/dev/vacuum_drill_host.cpp -- see coop/dev/vacuum_drill.h. The host's script and its verdict, and a host alone.
//
// The host reads the judge's answers to a slot off its counters, and calls a thing parked when slot 1's row stands on it and
// its copy does not simulate: the state the judge's physics term refused. That is read in the tick before an answer and in
// the tick of it. A FAIL is said at once; a bound only says INVALID, naming what did not come.

#include "vacuum_drill_detail.h"

#include "coop/element/registry.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"
#include "coop/props/prop_act_host.h"
#include "coop/props/prop_drive_host.h"
#include "coop/session/host_world_settle.h"
#include "coop/session/net_pump.h"
#include "coop/session/rig_verdict.h"

#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/engine/engine_attach.h"

#include <string>

namespace coop::dev::vacuum_drill::detail {
namespace {

namespace EL  = coop::element;
namespace PAH = coop::prop_act_host;
namespace RV  = coop::rig_verdict;
using Reason = coop::net::PropActReason;

constexpr const char* kVerdict = "vacuum";
constexpr const char* kReasonNames[] = {"granted", "gone", "wrong-family", "held", "reach", "queue-full", "dead"};
constexpr int kReasons = coop::net::kPropActReasons;
static_assert(sizeof(kReasonNames) / sizeof(kReasonNames[0]) == kReasons, "a name for every reason");

enum class Step : uint8_t { Joins, Born, Second, SecondAnswer, Take, TakeAnswer, Gone, Counts, Born2, Leave, Departed,
                            HeirAnswer, HeirCounts, Done };
constexpr const char* kStepNames[] = {
    "the guests to join", "the thing's element id", "the thing parked and guest 2 staged", "the answer to guest 2",
    "the thing parked again", "the answer to guest 1", "the thing to end on the host", "the guests' counts",
    "the second thing's element id", "the second thing parked", "guest 1 to leave", "the answer to guest 2's own take",
    "guest 2's count", "done"};

// The judge's answers to a slot as they stood before an ask of it.
struct Marks {
    uint32_t total = 0;
    uint32_t by[kReasons] = {};
    uint32_t physics = 0;
};
enum class Told { Granted, Physics, Other };

struct HostState {
    Step step = Step::Joins;
    uint64_t since = 0;
    ue_wrap::CachedObjRef spawned;   // the thing, until it has an element id
    uint32_t eid = EL::kInvalidId;
    std::string passed;
    Marks marks;
    bool parkedBefore = false;
    bool left = false;               // slot 1 departed: what its row and the copy read as it did
    int rowAtLeave = 0;
    bool simAtLeave = false;
};
HostState g_h;

void Go(Step s) {
    g_h.step = s;
    g_h.since = NowMs();
    UE_LOGI("%shost: waiting for %s", kHead, kStepNames[static_cast<int>(s)]);
}

void HostEnds(RV::Outcome o, const std::string& why) {
    UE_LOGI("%shost: %s", kHead, why.c_str());
    RV::Say(kVerdict, o, "%s", why.c_str());
    g_h.step = Step::Done;
}

void Passed(const char* step) {
    UE_LOGI("%shost: step %s passed", kHead, step);
    g_h.passed += (g_h.passed.empty() ? "" : " ") + std::string(step);
}

bool Overdue(uint64_t boundMs, const std::string& what) {
    if (NowMs() - g_h.since <= boundMs) return false;
    HostEnds(RV::Outcome::Invalid, what);
    return true;
}

Marks MarkAnswers(int slot) {
    Marks m;
    m.total = PAH::AnsweredTotal(slot);
    for (int i = 0; i < kReasons; ++i) m.by[i] = PAH::AnsweredFor(slot, static_cast<Reason>(i));
    m.physics = PAH::TallyOf(PAH::Tally::FitPhysics);
    return m;
}

Told TellOf(int slot, const Marks& m) {
    if (PAH::AnsweredFor(slot, Reason::Granted) > m.by[static_cast<int>(Reason::Granted)]) return Told::Granted;
    const bool wrong = PAH::AnsweredFor(slot, Reason::WrongFamily) > m.by[static_cast<int>(Reason::WrongFamily)];
    return wrong && PAH::TallyOf(PAH::Tally::FitPhysics) > m.physics ? Told::Physics : Told::Other;
}

// The reasons a slot was answered with since `m`, for the line of an INVALID.
std::string ReasonsSince(int slot, const Marks& m) {
    std::string out;
    for (int i = 0; i < kReasons; ++i) {
        if (PAH::AnsweredFor(slot, static_cast<Reason>(i)) <= m.by[i]) continue;
        out += out.empty() ? "" : "+";
        out += kReasonNames[i];
    }
    return out + " (physics tally " + std::to_string(PAH::TallyOf(PAH::Tally::FitPhysics) - m.physics) + " up)";
}

bool Parked(uint32_t eid) {
    void* const a = Thing(eid);
    return a && coop::prop_drive_host::ClientSyncerOf(eid) == 1 && !ue_wrap::engine::IsActorRootSimulatingPhysics(a);
}

// The thing was parked in the tick before an answer and in the tick of it, where a grant may have ended it already. Else
// the answer is not of a parked thing, and that is said.
bool ParkedAround(bool parked) {
    if (g_h.parkedBefore && (parked || !Thing(g_h.eid))) return true;
    HostEnds(RV::Outcome::Invalid, "the thing was not parked around the answer (before " +
                                       std::to_string(g_h.parkedBefore) + ", at it " + std::to_string(parked) + ")");
    return false;
}

void* PuppetBody(uint8_t slot) {
    coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(slot);
    return rp && rp->valid() && rp->HasPose() ? rp->GetActor() : nullptr;
}

// A screwdriver before guest 1, its element id still to come.
bool SpawnThing(void* body) {
    g_h.eid = EL::kInvalidId;
    void* const thing = SpawnBefore(body);
    g_h.spawned.Set(thing);
    return thing != nullptr;
}
bool BindThing() {
    void* const a = g_h.spawned.Get();
    if (a) g_h.eid = EL::Registry::Get().EidForActor(a);
    return g_h.eid != EL::kInvalidId;
}

// Guest 1's departure, told after the per-slot fan-out has run: what its row and the copy read then.
void OnDeparted(int slot, const std::string&) {
    if (slot != 1 || g_h.step != Step::Departed) return;
    g_h.left = true;
    g_h.rowAtLeave = coop::prop_drive_host::ClientSyncerOf(g_h.eid);
    void* const a = Thing(g_h.eid);
    g_h.simAtLeave = a && ue_wrap::engine::IsActorRootSimulatingPhysics(a);
}

// What of the two guests' readiness has not come, or null when all of it has.
const char* NotReady(coop::net::Session& s) {
    if (!coop::host_world_settle::Settled()) return "the host's world never settled";
    if (!s.IsSlotWorldReady(1)) return "guest 1 never got world-ready";
    if (!s.IsSlotWorldReady(2)) return "guest 2 never got world-ready";
    if (!Heard("c1 ready")) return "guest 1 never said its vacuum is in its hand";
    if (!Heard("c2 ready")) return "guest 2 never said it is in the world";
    if (!PuppetBody(1)) return "guest 1's body never had a pose on the host";
    return nullptr;
}

enum class AloneStep : uint8_t { World, Hand, Aim, Press, Pull, Done };
struct AloneState {
    AloneStep step = AloneStep::World;
    uint64_t since = 0;
    ue_wrap::CachedObjRef thing;
    int base = 0;
    float nearest = -1.f;
    bool asked = false;
};
AloneState g_a;

void AloneEnds(RV::Outcome o, const std::string& why) {
    UE_LOGI("%shost alone: %s", kHead, why.c_str());
    RV::Say(kVerdict, o, "%s", why.c_str());
    g_a.step = AloneStep::Done;
}

bool AloneOverdue(uint64_t boundMs, const std::string& what) {
    if (NowMs() - g_a.since <= boundMs) return false;
    AloneEnds(RV::Outcome::Invalid, what);
    return true;
}

void AloneGo(AloneStep s) {
    g_a.step = s;
    g_a.since = NowMs();
}

}  // namespace

void HostTick(coop::net::Session& s) {
    if (g_h.step == Step::Done) return;
    if (!g_h.since) {
        g_h.since = NowMs();
        coop::net_pump::SubscribeSlotDeparted(&OnDeparted);
    }
    std::string rest;
    if (HeardRest("c1 void=", &rest)) return HostEnds(RV::Outcome::Invalid, "guest 1: " + rest);
    if (HeardRest("c2 void=", &rest)) return HostEnds(RV::Outcome::Invalid, "guest 2: " + rest);
    switch (g_h.step) {
    case Step::Joins: {
        if (const char* const missing = NotReady(s)) {
            Overdue(kJoinBoundMs, missing);
            return;
        }
        if (!SpawnThing(PuppetBody(1)))
            return HostEnds(RV::Outcome::Invalid, "the screwdriver did not spawn before guest 1");
        return Go(Step::Born);
    }
    case Step::Born:
        if (!BindThing()) {
            Overdue(kBoundMs, "the screwdriver never took an element id");
            return;
        }
        Say("host thing=" + std::to_string(g_h.eid));
        return Go(Step::Second);
    case Step::Second:
        if (!Heard("c2 staged") || !Parked(g_h.eid)) {
            Overdue(kBoundMs, Heard("c2 staged") ? "the thing never parked under guest 1's vacuum"
                                                 : "guest 2 never stood beside guest 1");
            return;
        }
        g_h.marks = MarkAnswers(2);
        g_h.parkedBefore = true;
        Say("host ask");
        return Go(Step::SecondAnswer);
    case Step::SecondAnswer: {
        const bool parked = Parked(g_h.eid);
        if (PAH::AnsweredTotal(2) == g_h.marks.total) {
            g_h.parkedBefore = parked;
            Overdue(kBoundMs, "the host never answered guest 2's ask");
            return;
        }
        if (!ParkedAround(parked)) return;
        const Told told = TellOf(2, g_h.marks);
        if (told == Told::Granted) return HostEnds(RV::Outcome::Fail, "a second guest took what the first one pulls");
        if (told != Told::Physics || PAH::TallyOf(PAH::Tally::FitPhysics) != g_h.marks.physics + 1)
            return HostEnds(RV::Outcome::Invalid, "guest 2 was answered " + ReasonsSince(2, g_h.marks) +
                                                      ", not refused once for the physics term");
        Passed("second");
        return Go(Step::Take);
    }
    case Step::Take:
        if (!Parked(g_h.eid)) {
            Overdue(kBoundMs, "the thing never parked again after guest 2's ask");
            return;
        }
        g_h.marks = MarkAnswers(1);
        g_h.parkedBefore = true;
        Say("host take");
        return Go(Step::TakeAnswer);
    case Step::TakeAnswer: {
        const bool parked = Parked(g_h.eid);
        if (PAH::AnsweredTotal(1) == g_h.marks.total) {
            g_h.parkedBefore = parked;
            Overdue(kBoundMs, "the host never answered guest 1's ask");
            return;
        }
        if (!ParkedAround(parked)) return;
        const Told told = TellOf(1, g_h.marks);
        if (told == Told::Physics)
            return HostEnds(RV::Outcome::Fail, "the puller's own take was refused for the physics term");
        if (told != Told::Granted)
            return HostEnds(RV::Outcome::Invalid, "guest 1 was answered " + ReasonsSince(1, g_h.marks));
        return Go(Step::Gone);
    }
    case Step::Gone:
        if (Thing(g_h.eid)) {
            Overdue(kBoundMs, "the thing guest 1 was granted never ended on the host");
            return;
        }
        Say("host check");
        return Go(Step::Counts);
    case Step::Counts: {
        if (!HeardRest("c1 took=", &rest)) {
            Overdue(kBoundMs, "guest 1's copy never went: it said no count");
            return;
        }
        if (!Heard("c2 gone")) {
            Overdue(kBoundMs, "guest 2's copy never went");
            return;
        }
        if (rest != "1") return HostEnds(RV::Outcome::Fail, "guest 1's inventory gained " + rest + " screwdriver records");
        Passed("take");
        void* const body = PuppetBody(1);
        if (!body || !SpawnThing(body))
            return HostEnds(RV::Outcome::Invalid, "the second screwdriver did not spawn before guest 1");
        return Go(Step::Born2);
    }
    case Step::Born2:
        if (!BindThing()) {
            Overdue(kBoundMs, "the second screwdriver never took an element id");
            return;
        }
        Say("host thing2=" + std::to_string(g_h.eid));
        return Go(Step::Leave);
    case Step::Leave:
        if (!Parked(g_h.eid)) {
            Overdue(kBoundMs, "the second thing never parked under guest 1's vacuum");
            return;
        }
        Say("host leave");
        return Go(Step::Departed);
    case Step::Departed:
        if (!g_h.left) {
            Overdue(kBoundMs, "guest 1 never left");
            return;
        }
        if (g_h.rowAtLeave != 0 || !g_h.simAtLeave) {
            const std::string read = "row of slot " + std::to_string(g_h.rowAtLeave) + ", its copy simulating " +
                                     std::to_string(g_h.simAtLeave);
            return HostEnds(RV::Outcome::Fail, "a leaver's thing stays parked (" + read + ")");
        }
        UE_LOGI("%shost: guest 1 left, its row ended and the thing simulates again", kHead);
        g_h.marks = MarkAnswers(2);
        Say("host pull=" + std::to_string(g_h.eid));
        return Go(Step::HeirAnswer);
    case Step::HeirAnswer: {
        if (PAH::AnsweredTotal(2) == g_h.marks.total) {
            Overdue(kBoundMs, "the host never answered guest 2's take of the thing the leaver left");
            return;
        }
        const Told told = TellOf(2, g_h.marks);
        if (told == Told::Physics)
            return HostEnds(RV::Outcome::Fail, "guest 2's take of the leaver's thing was refused for the physics term");
        if (told != Told::Granted) {
            const std::string said = "guest 2 was answered " + ReasonsSince(2, g_h.marks);
            return HostEnds(RV::Outcome::Invalid, said + " for the leaver's thing");
        }
        return Go(Step::HeirCounts);
    }
    case Step::HeirCounts:
        if (Thing(g_h.eid)) {
            Overdue(kBoundMs, "the thing guest 2 was granted never ended on the host");
            return;
        }
        if (!HeardRest("c2 took=", &rest)) {
            Overdue(kBoundMs, "guest 2's copy never went: it said no count");
            return;
        }
        if (rest != "1") return HostEnds(RV::Outcome::Fail, "guest 2's inventory gained " + rest + " screwdriver records");
        Passed("leave");
        return HostEnds(RV::Outcome::Pass, "steps passed: " + g_h.passed);
    default:
        return;
    }
}

// A host with no guest vacuums a thing in with its own vacuum: it goes from the world and into the inventory once.
void AloneTick() {
    if (g_a.step == AloneStep::Done) return;
    if (!g_a.since) g_a.since = NowMs();
    void* const me = coop::players::Registry::Get().Local();
    switch (g_a.step) {
    case AloneStep::World:
        if (!coop::host_world_settle::Settled()) {
            AloneOverdue(kJoinBoundMs, "the host's world never settled");
            return;
        }
        return AloneGo(AloneStep::Hand);
    case AloneStep::Hand: {
        if (!me) {
            AloneOverdue(kBoundMs, "the host had no player of its own");
            return;
        }
        if (!g_a.asked) g_a.asked = TakeVacuum();
        if (!VacuumInHand()) {
            AloneOverdue(kBoundMs, "the vacuum never came to the host's hand");
            return;
        }
        g_a.base = Records();
        if (g_a.base < 0) return AloneEnds(RV::Outcome::Invalid, "the host's inventory could not be read");
        void* const thing = SpawnBefore(me);
        if (!thing) return AloneEnds(RV::Outcome::Invalid, "the screwdriver did not spawn before the host");
        g_a.thing.Set(thing);
        UE_LOGI("%shost alone: the screwdriver stands, %d records before", kHead, g_a.base);
        return AloneGo(AloneStep::Aim);
    }
    case AloneStep::Aim: {
        void* const thing = g_a.thing.Get();
        if (!me || !thing) return AloneEnds(RV::Outcome::Invalid, "the thing went before the vacuum ran");
        AimAt(me, thing);
        return AloneGo(AloneStep::Press);
    }
    case AloneStep::Press:
        if (!me || !Use(me, L"playerHandUse_RMB")) return AloneEnds(RV::Outcome::Invalid, "the vacuum's use did not run");
        UE_LOGI("%shost alone: the vacuum runs", kHead);
        return AloneGo(AloneStep::Pull);
    case AloneStep::Pull: {
        if (void* const thing = g_a.thing.Get()) {
            const float d = me ? AimAt(me, thing) : -1.f;
            if (d >= 0.f && (g_a.nearest < 0.f || d < g_a.nearest)) g_a.nearest = d;
            AloneOverdue(kBoundMs, "the thing never went into the host's inventory, nearest " +
                                       std::to_string(static_cast<int>(g_a.nearest)) + " cm to the eye");
            return;
        }
        if (me) Use(me, L"playerHandRelease_RMB");
        const int records = Records();
        EmptyHand();
        if (records < 0) return AloneEnds(RV::Outcome::Invalid, "the host's inventory could not be read after the take");
        const int gained = records - g_a.base;
        if (gained == 1)
            return AloneEnds(RV::Outcome::Pass, "the thing is gone from the world and one screwdriver record more");
        return AloneEnds(RV::Outcome::Fail, "the thing is gone and the inventory gained " + std::to_string(gained) +
                                                " screwdriver records");
    }
    default:
        return;
    }
}

void HostReset() {
    g_h = HostState{};
    g_a = AloneState{};
}

}  // namespace coop::dev::vacuum_drill::detail
