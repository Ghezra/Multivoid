// A surface host keeps its original player throughout a hidden load, show and removal.
#include "disc_drills.h"
#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/player/cave_stream.h"
#include "coop/player/level_visit.h"
#include "coop/player/cave_visit.h"
#include "level_visit_calls.h"
#include "ue_wrap/engine/engine_mainplayer.h"
#include "ue_wrap/engine/engine.h"
#include "coop/session/rig_verdict.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/script_fingerprint.h"
#include "ue_wrap/engine/engine_pawn.h"
#include "ue_wrap/engine/screen_state.h"
#include "ue_wrap/engine/world_identity.h"
#include "ue_wrap/world/active_events.h"
#include "ue_wrap/world/world_singleton.h"

#include <fstream>
#include <iomanip>

namespace harness::autotest {
namespace {
namespace C = coop::cave_stream;
namespace R = ue_wrap::reflection;
namespace E = ue_wrap::engine;
namespace W = ue_wrap::world_identity;
namespace V = coop::rig_verdict;
namespace A = ue_wrap::active_events;
namespace LV = coop::level_visit;

std::atomic<bool> done{false};
void* player = nullptr;
void* controller = nullptr;
uint32_t generation = 0;

template<class T>
T Field(void* obj, const wchar_t* name) {
    const int32_t off = obj ? R::FindPropertyOffset(R::ClassOf(obj), name) : -1;
    return off >= 0 ? *reinterpret_cast<const T*>(static_cast<uint8_t*>(obj) + off) : T{};
}

template<class T>
T Query(void* pc, const wchar_t* name) {
    void* fn = R::FindDispatchFunctionCached(R::ClassOf(pc), name);
    ue_wrap::ParamFrame pf(fn);
    return fn && pf.valid() && ue_wrap::Call(pc, pf) ? pf.Get<T>(L"ReturnValue") : T{};
}

struct Surface {
    void* target;
    void* ui;
    int32_t count, track, senders;
    bool fall, move, look;
    bool operator==(const Surface&) const = default;
};
Surface before{};

bool Read(Surface& s) {
    void* gm = ue_wrap::world_singleton::Gamemode();
    A::Senders senders{};
    if (!controller || !gm || !A::ReadCount(s.count) || !A::ReadSenders(senders)) return false;
    s.senders = senders.num;
    s.track = Field<int32_t>(gm, L"disableEventTrack");
    s.ui = Field<void*>(gm, L"playerInterface");
    s.fall = Field<bool>(player, L"deactivateHeightRagdoll");
    s.target = Query<void*>(controller, L"GetViewTarget");
    s.move = Query<bool>(controller, L"IsMoveInputIgnored");
    s.look = Query<bool>(controller, L"IsLookInputIgnored");
    return s.target && s.ui;
}

void Say(V::Outcome result, const char* why) {
    if (done.exchange(true)) return;
    C::Observe(nullptr);
    V::Say("level-visit", result, "resident: %s", why);
}

bool SetEvent(bool active) {
    void* lib = R::FindClassDefaultObject(L"lib_C");
    void* fn = lib ? R::FindFunction(R::ClassOf(lib), L"setEvent") : nullptr;
    ue_wrap::ParamFrame pf(fn);
    return fn && pf.valid() && pf.Set<bool>(L"isEventActive", active) &&
           pf.Set<bool>(L"deactivateAmbientTrack", true) && pf.Set<void*>(L"__WorldContext", player) &&
           ue_wrap::Call(lib, pf);
}

void DumpCave();

bool injected = false;
bool detected = false;

void Fault(C::Event e) {
    if (e == C::Event::Shown) {
        if (C::Drill("hardening_entry")) {
            injected = E::InvokeAddPlayerDamage(player, 1000.f, true) &&
                       !coop::players::Registry::Get().SlotAlive(0);
            if (!injected) Say(V::Outcome::Invalid, "entry hit did not kill");
            return;
        }
        injected = E::DestroyActor(C::Master()) && !C::Master();
        if (!injected) return Say(V::Outcome::Invalid, "generator did not end");
        C::Tick();
        if (!detected) Say(V::Outcome::Fail, "lost generator still ready");
    } else if (e == C::Event::Failure) {
        detected = injected;
        if (!detected) Say(V::Outcome::Invalid, "stream failed before injection");
    } else if (e == C::Event::Removed && C::Drill("hardening_lost")) {
        Say(detected ? V::Outcome::Pass : V::Outcome::Fail, "removed after losing generator");
    }
}

void Transition(C::Event e) {
    if (e == C::Event::Closing) return;
    Surface now{};
    if (e == C::Event::Failure) return Say(V::Outcome::Fail, "stream failed");
    if (e == C::Event::Hidden) DumpCave();
    if (W::Generation() != generation || W::LocalController() != controller ||
        coop::players::Registry::Get().Local() != player || E::GetController(player) != controller)
        return Say(V::Outcome::Fail, "controller changed");
    if (!Read(now)) return Say(V::Outcome::Invalid, "surface unreadable");
    UE_LOGI("resident: transition=%d target=%p ui=%p events=%d track=%d senders=%d fall=%d move=%d look=%d",
            int(e), now.target, now.ui, now.count, now.track, now.senders, now.fall, now.move, now.look);
    float x, y, z;
    if (!(now == before) || LV::Visiting() || LV::CurrentLevel() || !LV::CurrentMap().empty() ||
        LV::ReturnSpot(x, y, z)) return Say(V::Outcome::Fail, "surface changed");
    if (e != C::Event::Shown && e != C::Event::Removed) return;
    auto screen = E::ReadScreenState();
    if (!screen.listed || screen.blackUnreadable) return Say(V::Outcome::Invalid, "screen unreadable");
    if (screen.blackOnScreen) return Say(V::Outcome::Fail, "black screen");
    if (e == C::Event::Removed) return Say(V::Outcome::Pass, "unchanged through removal");
    if (!SetEvent(true) || !Read(now)) return Say(V::Outcome::Invalid, "surface event unavailable");
    if (now.track != before.track + 1 || now.count != before.count + 1 || now.senders != before.senders + 1)
        return Say(V::Outcome::Fail, "surface event unbalanced");
    if (!SetEvent(false) || !Read(now) || !(now == before)) return Say(V::Outcome::Fail, "event release");
    C::Close();
}

// A streamed class can appear after the boot census has written its capture.
void DumpCave() {
    const auto dir = coop::config::ResolveString(coop::config_registry::rows::level_visit_dump_dir);
    if (dir.empty()) return;
    namespace FP = ue_wrap::script_fingerprint;
    std::ofstream out(dir + "/cave.txt");
    ue_wrap::object_index::ForEachClass([](void* ctx, void* cls, void*) {
        auto n = R::ToString(R::NameOf(cls));
        if (!n.starts_with(L"cave") && !n.starts_with(L"sl_caves") && n != L"stalagSpawner_C" &&
            n != L"subAreaTransition_C" && n != L"prop_lifeCrystal_C" &&
            n != L"KismetMathLibrary" && n != L"SceneComponent" && n != L"Pawn" &&
            n != L"PlayerController" && n != L"Controller" && n != L"Actor") return;
        for (const auto& o : R::ChildObjectsOf(cls)) {
            if (o.className != L"Function") continue;
            auto fp = FP::Of(o.object);
            if (!fp.ok) continue;
            *static_cast<std::ofstream*>(ctx) << "### " << FP::PathOf(o.object) << ' ' << std::hex
                << std::setfill('0') << std::setw(16) << fp.sigHash << ' ' << std::setw(16) << fp.bodyHash
                << '\n' << fp.text.substr(0, fp.text.find('\n')) << '\n' << FP::ListingOf(o.object) << '\n';
        }
    }, &out);
}
}  // namespace

void ResidentDrill() {
    if (!disc_drill::HostWorldUp()) return;
    disc_drill::OnGameThread([] {
        player = coop::players::Registry::Get().Local();
        generation = W::Generation();
        controller = W::LocalController();
        if (!player || !Read(before)) return Say(V::Outcome::Invalid, "baseline unavailable");
        if (C::Drill("hardening_entry") || C::Drill("hardening_lost")) {
            C::Observe(Fault);
            if (C::Drill("hardening_entry")) {
                if (!level_visit_calls::LoadLevel(player, L"sl_caves", L""))
                    Say(V::Outcome::Invalid, "entry unavailable");
            } else if (!C::Open(player)) Say(V::Outcome::Invalid, "open unavailable");
            return;
        }
        C::Observe(Transition);
        if (!C::Open(player) || !C::Open(player)) Say(V::Outcome::Fail, "request refused");
    });
    if (!peer_signal::WaitFor("resident removal", 230, [] {
        if (C::Drill("hardening_entry") && !done.load()) {
            disc_drill::OnGameThread([] {
                if (!injected) return;
                if (LV::CurrentLevel() || coop::cave_visit::Inside(0))
                    return Say(V::Outcome::Fail, "dead visitor admitted");
                if (!LV::Visiting() && C::State() == C::Phase::Empty)
                    Say(LV::LastEnd() == L"cave refused" ? V::Outcome::Pass : V::Outcome::Fail, "dead visitor admission");
            });
        }
        return done.load();
    })) disc_drill::OnGameThread([] { Say(V::Outcome::Invalid, "watchdog"); });
}
}  // namespace harness::autotest
