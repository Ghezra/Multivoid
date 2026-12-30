// coop/dev/kerfus_wheel_drill.cpp -- see coop/dev/kerfus_wheel_drill.h.

#include "coop/dev/kerfus_wheel_drill.h"

#include "drill_creature_stage.h"  // the players stood ready (src-local)
#include "drill_turns.h"           // the turns and the verdict (src-local)

#include "harness/autotest.h"  // IsClientRole
#include "harness/session_runtime.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/dev/director/aimed_grab.h"
#include "coop/dev/director/director.h"
#include "coop/session/net_pump.h"
#include "coop/element/registry.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"

#include "ue_wrap/actors/item_spawn.h"
#include "ue_wrap/actors/kerfus.h"
#include "ue_wrap/actors/save_record.h"
#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_component.h"
#include "ue_wrap/engine/engine_nav.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace coop::dev::kerfus_wheel_drill {
namespace {

namespace D  = coop::director;
namespace DS = coop::dev::drill_stage;
namespace E  = ue_wrap::engine;
namespace EL = coop::element;
namespace PS = harness::autotest::peer_signal;
namespace SR = ue_wrap::save_record;
namespace TU = coop::dev::drill_turns;
namespace UK = ue_wrap::kerfus;
using ue_wrap::FVector;

constexpr float kNearCm = 300.f;     // a walk to it first, then to a place its wheel is in sight from
constexpr float kHalfHeightCm = 90.f;  // the player's capsule over its floor
constexpr float kArmCm = 205.f;      // from the eye to the wheel: 240 cm was past the use key's reach, 204 was not
constexpr int   kTakes = 5;
constexpr float kWalkCm = 400.f;
constexpr float kCameCm = 200.f;     // a Kerfus dragged kWalkCm came at least this far
constexpr float kSameCm = 60.f;      // two games' bodies stand in one place, their streams' lag gone
constexpr float kDriveCm = 1200.f;   // the host's walk with the Kerfus following
constexpr float kDrivenCm = 500.f;   // a copy that moved this far was watched on the move
constexpr float kWheelCm = 5.f;      // a copy's wheel is on its slot
constexpr float kStillCmS = 5.f;
constexpr uint8_t kActionToggle = 8;
constexpr int kAgreeS = 15;          // the bound of a wait for two games to agree; past it they do not

void* Me() { return coop::players::Registry::Get().Local(); }
void* KerfusOf(uint32_t eid) { return EL::LiveActorOfType(static_cast<EL::ElementId>(eid), EL::ElementType::Prop); }
float Dist(const FVector& a, const FVector& b) { return std::hypot(a.X - b.X, a.Y - b.Y, a.Z - b.Z); }

struct Stand {
    FVector at{};
    float   gap = -1.f;   // the wheel from its slot
    bool    read = false;
};

Stand LookNow(void* k) {   // game thread
    Stand s;
    UK::Wheel w;
    FVector wheel{}, slot{};
    s.read = k && E::TryGetActorLocation(k, s.at) && UK::ReadWheel(k, w) && E::TryGetActorLocation(w.actor, wheel) &&
             E::TryGetComponentLocation(w.slot, slot);
    if (s.read) s.gap = Dist(wheel, slot);
    return s;
}
Stand Look(void* k) {
    Stand s;
    TU::OnGT([&] { s = LookNow(k); });
    return s;
}
std::string Said(const Stand& s) { return TU::Text("ok %.1f %.1f %.1f %.1f", s.at.X, s.at.Y, s.at.Z, s.gap); }

// Runs `step` on the game thread once a game tick until it says true, at most `seconds`.
template <class Step>
bool EachFrame(int seconds, Step step) {
    uint64_t last = 0;
    const uint64_t until = ::GetTickCount64() + static_cast<uint64_t>(seconds) * 1000u;
    while (::GetTickCount64() < until) {
        const uint64_t now = coop::net_pump::TickSerial();
        if (now == last) { ::Sleep(1); continue; }
        last = now;
        bool done = false;
        if (!TU::OnGT([&] { done = step(); })) return false;
        if (done) return true;
    }
    return false;
}

// This player walks to within `reach` of `to`; what the hand holds stays in it with `carry`. Empty, or why not.
std::string Walk(const FVector& to, float reach, bool carry, int seconds = 120) {
    std::shared_ptr<D::BackgroundWalk> walk;
    TU::OnGT([&] { walk = D::StartBackgroundWalk(to, reach, seconds, carry, nullptr, false, /*walkFromHere=*/carry); });
    if (!walk) return "the walk did not start";
    TU::Poll("the walk's end", seconds + 5, [&] { return walk->state.load() != 0; });
    if (walk->state.load() == 1) return "";
    D::CancelBackgroundWalk(*walk);
    return "the walk did not arrive";
}

// A place round `k`, on the floor a player walks, from which the wheel is in sight: under the body it is hidden from close by
// and from most sides. The nearest to this player of a ring of them; false when none is. Game thread.
bool StandInSight(void* k, FVector& out) {
    UK::Wheel w;
    FVector me{}, at{};
    if (!UK::ReadWheel(k, w) || !E::TryGetActorLocation(Me(), me) || !E::TryGetActorLocation(w.actor, at)) return false;
    const FVector cam = E::GetCameraLocation();
    float best = 1e9f;
    int seen = 0;
    for (const float r : {100.f, 115.f, 130.f}) {
        for (int i = 0; i < 24; ++i) {
            const float a = static_cast<float>(i) * 0.261799f;
            FVector floor{};
            if (!E::ProjectToNav(Me(), {at.X + r * std::cos(a), at.Y + r * std::sin(a), at.Z}, {30.f, 30.f, 200.f}, &floor)) continue;
            const FVector stand{floor.X, floor.Y, floor.Z + kHalfHeightCm};
            const FVector eye{stand.X, stand.Y, stand.Z + (cam.Z - me.Z)};
            if (Dist(eye, at) > kArmCm || !D::InSight(Me(), eye, w.actor)) continue;
            ++seen;
            if (const float d = Dist(stand, me); d < best) { best = d; out = stand; }
        }
    }
    UE_LOGI("kerfus_wheel: the wheel at (%.0f, %.0f, %.0f) is in sight from %d of 72 places round it", at.X, at.Y, at.Z, seen);
    return seen > 0;
}

// One try of Take. `missed`: the aim found no way to the wheel, or the key took the body in front of it, now let go.
std::string TakeOnce(void* k, bool& missed) {
    FVector at{};
    TU::OnGT([&] { E::TryGetActorLocation(k, at); });
    if (const std::string why = Walk(at, kNearCm, false); !why.empty()) return "INVALID " + why;
    bool seen = false;
    TU::OnGT([&] { seen = StandInSight(k, at); });
    if (!seen) return "INVALID no place round it has the wheel in sight";
    if (const std::string why = Walk(at, 25.f, false); !why.empty()) return "INVALID " + why;
    std::unique_ptr<D::AimedGrab> grab;
    TU::OnGT([&] {
        UK::Wheel w;
        if (!UK::ReadWheel(k, w)) return;
        grab = std::make_unique<D::AimedGrab>(Me(), w.actor);
        grab->ByUseKey();
        grab->BySight();
    });
    if (!grab) return "INVALID the wheel does not read";
    D::GrabState st = D::GrabState::Working;
    EachFrame(60, [&] { return (st = grab->Tick()) != D::GrabState::Working; });
    if (st == D::GrabState::Grabbed) return "";
    bool body = false;
    TU::OnGT([&] {
        body = E::IsMainPlayerGrabbing(Me(), k);
        if (body) D::CallOnPlayer(Me(), L"dropGrabObject");
    });
    missed = body || grab->NoAim();
    if (body) return "INVALID the key took the body, not the wheel";
    return std::string(st == D::GrabState::Failed && !grab->NoAim() ? "FAIL " : "INVALID ") + "taking the wheel: " +
           (st == D::GrabState::Failed ? grab->Why() : "the grab never ended");
}

// This player walks to `k` and takes it by its wheel with the use key; a miss is tried again from where it stands by then.
// Empty, or `INVALID|FAIL why`.
std::string Take(void* k) {
    std::string why;
    for (int n = 1; n <= kTakes; ++n) {
        bool missed = false;
        why = TakeOnce(k, missed);
        if (why.empty() || !missed) return why;
        UE_LOGI("kerfus_wheel: take %d of %d missed: %s", n, kTakes, why.c_str());
    }
    return why;
}

bool HoldsWheel(void* k) {   // game thread
    UK::Wheel w;
    return UK::ReadWheel(k, w) && E::IsMainPlayerGrabbing(Me(), w.actor);
}

// The walk with the wheel in the hand, `turn` degrees off where the player looks; blocked that way (another player, a slope), it
// tries the others, as a player does. It counts by how far the Kerfus came. Empty, or why it does not count.
std::string Drag(void* k, float turn) {
    std::string why = "no place to walk to";
    const Stand was = Look(k);
    for (const float more : {0.f, 90.f, -90.f, 180.f}) {
        FVector to{}, from{}, now{};
        bool placed = false, held = false;
        TU::OnGT([&] { placed = E::TryGetActorLocation(Me(), from) && DS::PlaceAhead(Me(), kWalkCm, to, turn + more); });
        if (!placed) continue;
        why = Walk(to, 80.f, true, 12);
        TU::OnGT([&] {
            held = HoldsWheel(k);
            E::TryGetActorLocation(Me(), now);
        });
        if (!held) return "the wheel left the hand on the way";
        const Stand s = Look(k);
        if (why.empty() || Dist(was.at, s.at) >= kCameCm + 50.f) return "";
        UE_LOGI("kerfus_wheel: a drag %.0f degrees off came %.0f cm of the way: this player at (%.0f, %.0f, %.0f), the Kerfus at "
                "(%.0f, %.0f, %.0f)", turn + more, Dist(from, now), now.X, now.Y, now.Z, s.at.X, s.at.Y, s.at.Z);
    }
    return why;
}

void LetGo() {
    TU::OnGT([] { D::CallOnPlayer(Me(), L"dropGrabObject"); });
}

// ---- a client: slot 1, and slot 2 ----

// A record of the copy itself, its `active` said on, loaded onto it by the game's own loadData.
std::string LoadOn(void* k) {
    bool ran = false, on = true, was = true;
    TU::OnGT([&] {
        SR::SaveRecord rec;
        if (!UK::ReadActive(k, was) || was || !SR::CaptureRecord(k, rec) || rec.bools.size() < 2 || rec.bools[1].empty()) return;
        rec.bools[1][0] = 1;
        ran = SR::ApplyRecord(k, rec, SR::ClassLoad::Immediate);
        ran = ran && UK::ReadActive(k, on);
    });
    if (was) return "INVALID the guest's copy is not off";
    if (!ran) return "INVALID the record was not loaded";
    return on ? "FAIL a loaded record left the guest's copy on" : "ok";
}

std::string Flip(void* k) {
    TU::OnGT([&] { UK::WriteActive(k, true); });
    const bool back = TU::Poll("the copy off again", 5, [&] {
        bool on = true;
        return UK::ReadActive(k, on) && !on;
    });
    return back ? "ok" : "FAIL the guest's copy stayed on while the host's is off";
}

// The copy followed on the move, read every frame: the wheel's widest gap.
std::string Watch(void* k) {
    FVector last{};
    float went = 0.f, widest = 0.f;
    int frames = 0;
    const bool moved = EachFrame(90, [&] {
        const Stand s = LookNow(k);
        if (!s.read) return false;
        if (frames++) went += Dist(s.at, last);
        last = s.at;
        widest = (std::max)(widest, s.gap);
        return went >= kDrivenCm;
    });
    if (!moved) return TU::Text("INVALID the copy moved %.0f cm over %d frames", went, frames);
    if (widest > kWheelCm)
        return TU::Text("FAIL slot %d's wheel was up to %.0f cm off its slot over %d frames of the drive",
                        coop::players::Registry::Get().LocalPeerId(), widest, frames);
    return TU::Text("ok %.1f cm at most over %d frames and %.0f cm", widest, frames, went);
}

std::string RunCommand(int, const std::string& command) {
    const size_t gap = command.find(' ');
    const std::string verb = command.substr(0, gap);
    if (gap == std::string::npos) {
        const std::string said = DS::GuestCommand(command);
        return said.empty() ? "INVALID an unknown command" : said;
    }
    const uint32_t eid = static_cast<uint32_t>(std::strtoul(command.c_str() + gap, nullptr, 10));
    ue_wrap::CachedObjRef copy;
    if (!TU::Poll("the Kerfus's copy", 30, [&] {
            if (void* const k = KerfusOf(eid)) copy.Set(k);
            return LookNow(copy.Get()).read;
        }))
        return "FAIL the Kerfus never came";
    void* const k = copy.Get();
    if (verb == "load") return LoadOn(k);
    if (verb == "flip") return Flip(k);
    if (verb == "watch") return Watch(k);
    if (verb == "take") {
        const std::string why = Take(k);
        return why.empty() ? "ok" : why;
    }
    if (verb == "drag") {
        const std::string why = Drag(k, 180.f);
        if (!why.empty()) return "INVALID " + why;
    }
    if (verb == "drop") LetGo();
    const Stand s = Look(k);
    return s.read ? Said(s) : "INVALID the copy did not read";
}

// ---- the host ----

bool g_three = false;   // slot 2 is in
int g_thirdSeq = 0;

// Slot 2 takes its commands as slot 1 does, on signals of its own stem.
bool AskThird(const std::string& command, int seconds, std::string& text) {
    const std::string n = std::to_string(++g_thirdSeq);
    PS::Mark(("kerfuswheel3_cmd" + n).c_str(), command);
    if (!TU::Poll("slot 2's answer", seconds, [&] { return PS::Peek(("kerfuswheel3_ack" + n).c_str(), text); }))
        return TU::Invalid("slot 2 never answered '%s'", command.c_str()), false;
    if (text.compare(0, 2, "ok") == 0) return true;
    if (text.compare(0, 4, "FAIL") == 0) TU::Fail("slot 2: %s", text.c_str());
    else TU::Invalid("slot 2: %s", text.c_str());
    return false;
}

bool ReadStand(const std::string& text, Stand& s) {
    s.read = std::sscanf(text.c_str(), "ok %f %f %f %f", &s.at.X, &s.at.Y, &s.at.Z, &s.gap) == 4 ||
             std::sscanf(text.c_str(), "%f %f %f %f", &s.at.X, &s.at.Y, &s.at.Z, &s.gap) == 4;
    if (!s.read) TU::Invalid("an answer does not read: %s", text.c_str());
    return s.read;
}

// The copy of every client and the host's Kerfus come to stand in one place, each client's wheel on its slot unless its own
// hand has it (`holder`). Asked again until they do; at the bound they do not.
bool Agree(void* k, uint32_t eid, int holder) {
    for (int slot = 1; slot <= (g_three ? 2 : 1); ++slot) {
        const uint64_t until = ::GetTickCount64() + kAgreeS * 1000u;
        for (;;) {
            std::string text;
            Stand copy;
            const std::string ask = TU::Text("see %u", eid);
            if (slot == 1 ? TU::Ask(ask, 60, text) != TU::Answer::Ok : !AskThird(ask, 60, text)) return false;
            if (!ReadStand(text, copy)) return false;
            const Stand mine = Look(k);
            if (!mine.read) return TU::Invalid("the host's Kerfus did not read"), false;
            const float apart = Dist(mine.at, copy.at);
            const bool placed = slot == holder || copy.gap <= kWheelCm * 2.f;
            if (apart <= kSameCm && placed) {
                UE_LOGI("kerfus_wheel: slot %d's copy is %.0f cm from the host's, its wheel %.1f cm off its slot", slot, apart, copy.gap);
                break;
            }
            if (::GetTickCount64() < until) continue;
            if (apart > kSameCm) return TU::Fail("slot %d's Kerfus is %.0f cm from the host's", slot, apart), false;
            return TU::Fail("slot %d's wheel is %.0f cm off its slot", slot, copy.gap), false;
        }
    }
    return true;
}

bool Still(void* k) {
    return TU::Poll("the Kerfus at rest", 40, [&] {
        const FVector v = E::GetActorVelocity(k);
        return std::hypot(v.X, v.Y, v.Z) < kStillCmS;
    }) || (TU::Invalid("the host's Kerfus never rested"), false);
}

bool Toggle(void* k, bool on) {
    bool now = !on;
    TU::OnGT([&] {
        UK::WriteEnergy(k, 90.f);
        if (UK::ReadActive(k, now) && now != on) UK::RunActionOptionIndex(k, Me(), kActionToggle);
        UK::ReadActive(k, now);
    });
    return now == on || (TU::Invalid("the Kerfus's on/off did not turn"), false);
}

// The host's own hand: false once a verdict is said.
bool HostTook(const std::string& why) {
    if (why.empty()) return true;
    TU::Invalid("the host: %s", why.c_str());
    return false;
}

bool GuestDrags(void* k, uint32_t eid) {
    std::string text;
    if (!TU::Asked(TU::Text("take %u", eid), 200)) return false;
    const Stand was = Look(k);
    Stand guest;
    if (TU::Ask(TU::Text("drag %u", eid), 200, text) != TU::Answer::Ok || !ReadStand(text, guest)) return false;
    if (Dist(was.at, guest.at) < kCameCm)
        return TU::Fail("the guest dragged it only %.0f cm", Dist(was.at, guest.at)), false;
    return Agree(k, eid, /*holder=*/1) && TU::Asked(TU::Text("drop %u", eid), 60) && Agree(k, eid, 0);
}

bool Drive(void* k, uint32_t eid) {
    if (!Toggle(k, true)) return false;
    const int one = TU::Send(TU::Text("watch %u", eid));
    const int three = g_three ? ++g_thirdSeq : 0;
    if (three) PS::Mark(("kerfuswheel3_cmd" + std::to_string(three)).c_str(), TU::Text("watch %u", eid));
    // Out and back, the Kerfus behind it. One that stands in the host's way ends a walk early: whether it drove is what each
    // client's watch says, not where the host got to.
    for (const float turn : {0.f, 180.f}) {
        FVector to{};
        bool placed = false;
        TU::OnGT([&] { placed = DS::PlaceAhead(Me(), kDriveCm, to, turn); });
        const std::string why = placed ? Walk(to, 100.f, false) : "no place to walk to";
        if (!why.empty()) UE_LOGI("kerfus_wheel: a leg of the drive ended early: %s", why.c_str());
    }
    std::string text;
    if (TU::Await(one, 120, text, [] { return false; }, [] {}) != TU::Answer::Ok) return false;
    UE_LOGI("kerfus_wheel: slot 1's drive: %s", text.c_str());
    if (!three) return true;
    if (!TU::Poll("slot 2's drive", 120, [&] { return PS::Peek(("kerfuswheel3_ack" + std::to_string(three)).c_str(), text); }))
        return TU::Invalid("slot 2 never told its drive"), false;
    UE_LOGI("kerfus_wheel: slot 2's drive: %s", text.c_str());
    if (text.compare(0, 4, "FAIL") == 0) return TU::Fail("%s", text.c_str()), false;
    return text.compare(0, 2, "ok") == 0 || (TU::Invalid("slot 2: %s", text.c_str()), false);
}

void Lead(bool three) {
    if (!PS::Begin(TU::Tag()) || !DS::HostUp() || !DS::GuestAlive() || !TU::Asked("guard", 30)) return;
    ue_wrap::CachedObjRef body;
    TU::OnGT([&] {
        DS::GuardSelf(true);
        FVector at{};
        if (DS::PlaceAhead(Me(), 300.f, at)) body.Set(ue_wrap::item_spawn::Spawn(L"p_kerfus_C", at));
    });
    uint32_t eid = 0;
    if (!TU::Poll("the Kerfus's element", 20, [&] {
            const EL::ElementId e = body.Get() ? EL::Registry::Get().EidForActor(body.Get()) : EL::kInvalidId;
            eid = e == EL::kInvalidId ? 0u : static_cast<uint32_t>(e);
            return eid != 0;
        }))
        return TU::Invalid("the host's Kerfus has no element");
    void* const k = body.Get();
    if (!Still(k)) return;

    TU::StepIs("host");
    if (!Toggle(k, false) || !HostTook(Take(k))) return;
    const Stand was = Look(k);
    if (!HostTook(Drag(k, 0.f))) return;
    const float came = Dist(was.at, Look(k).at);
    if (came < kCameCm) return TU::Invalid("the host dragged it %.0f cm", came);
    if (!Agree(k, eid, 0)) return;
    TU::StepPassed();

    if (three) {
        TU::StepIs("join");
        if (!TU::Poll("slot 2 in the world, the Kerfus still in the host's hand", 400, [] {
                return harness::session_runtime::Session().IsSlotWorldReady(2);
            }) || !PS::Await("kerfuswheel3_hello", 200))
            return TU::Invalid("slot 2 never joined");
        bool held = false;
        TU::OnGT([&] { held = HoldsWheel(k); });
        if (!held) return TU::Invalid("the host's hand let go before slot 2 joined");
        g_three = true;
        if (!Agree(k, eid, 0) || !HostTook(Drag(k, 180.f)) || !Agree(k, eid, 0)) return;
        TU::StepPassed();
    }
    LetGo();
    if (!Still(k) || !Agree(k, eid, 0)) return;

    TU::StepIs("load");
    if (!TU::Asked(TU::Text("load %u", eid), 60)) return;
    TU::StepPassed();
    TU::StepIs("flip");
    if (!TU::Asked(TU::Text("flip %u", eid), 60)) return;
    TU::StepPassed();
    TU::StepIs("guest");
    if (!GuestDrags(k, eid) || !Still(k)) return;
    TU::StepPassed();
    TU::StepIs("drive");
    if (!Drive(k, eid)) return;
    TU::StepPassed();
    TU::StepIs("guest_on");
    if (!GuestDrags(k, eid)) return;
    TU::StepPassed();
    TU::PassAll();
}

}  // namespace

DWORD WINAPI Thread(LPVOID) {
    const bool three = coop::config::ResolveEnum(coop::config_registry::rows::kerfus_wheel_drill) == "three";
    TU::Open("kerfus_wheel", "kerfuswheel");
    if (!harness::autotest::IsClientRole()) return Lead(three), 0;
    // Which client this is, once it stands in the world.
    int slot = 0;
    if (!TU::Poll("this client in the world", 900, [&] {
            slot = DS::GuestReady() ? static_cast<int>(coop::players::Registry::Get().LocalPeerId()) : 0;
            return slot > 0;
        }))
        return 0;
    if (slot == 2) TU::Open("kerfus_wheel", "kerfuswheel3");
    if (slot <= 2) TU::RunGuest(&DS::GuestReady, "", [] {}, &RunCommand);
    return 0;
}

}  // namespace coop::dev::kerfus_wheel_drill
