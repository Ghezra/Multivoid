// Compare the same section across the two worlds after the native spline update.
#include "disc_drills.h"
#include "coop/element/registry.h"
#include "coop/dev/solo_trip_drill.h"
#include "coop/dev/frame_gaps.h"
#include "coop/dev/director/director.h"
#include "coop/dev/director/routes.h"
#include "coop/dev/director/goal_stand.h"
#include "coop/world/cave_rock_sync.h"
#include "ue_wrap/actors/sleep.h"
#include "ue_wrap/world/world_instances.h"
#include "ue_wrap/engine/engine_mainplayer.h"
#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/player/cave_contents.h"
#include "coop/props/prop_act_critter.h"
#include "coop/element/class_load_wait.h"
#include "coop/element/bind_wait.h"
#include "coop/player/death_revive.h"
#include "coop/player/shelter_spot.h"
#include "ue_wrap/core/class_resolve.h"
#include "ue_wrap/engine/engine_pawn.h"
#include "ue_wrap/core/field_io.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/engine/engine_component.h"
#include <cstring>
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/save_capture.h"
#include "ue_wrap/actors/prop_events.h"
#include "level_visit_calls.h"
#include "coop/player/cave_layout.h"
#include "coop/player/cave_visit.h"
#include "coop/player/cave_stream.h"
#include "coop/player/level_visit.h"
#include "coop/session/rig_verdict.h"
#include "ue_wrap/core/trace.h"

#include <algorithm>
#include <cmath>
#include <vector>
#include <sstream>

namespace harness::autotest {
namespace {
namespace PS = peer_signal;
namespace V = coop::rig_verdict;
namespace L = coop::cave_layout;
namespace LV = coop::level_visit;
namespace T = ue_wrap::trace;
using ue_wrap::FVector;
using disc_drill::OnGameThread;

bool Sample(const L::Piece& p, float (&hits)[4]) {
    auto a = p.from.at, b = p.to.at;
    FVector mid{};
    if (!L::Centre(p.from.id, mid)) return false;
    UE_LOGI("level-visit: from %.1f %.1f %.1f middle %.1f %.1f %.1f end %.1f %.1f %.1f",
            a.X,a.Y,a.Z,mid.X,mid.Y,mid.Z,b.X,b.Y,b.Z);
    float dx = b.X-a.X, dy = b.Y-a.Y;
    float len = std::hypot(dx,dy);
    if (len < 1.f) return false;
    void* me = coop::players::Registry::Get().Local();
    T::Hit h{};
    if (!T::CapsuleDrop(me,mid,22.f,50.f,1500.f,nullptr,0,&h) || !h.blocked || h.startInside) {
        UE_LOGI("level-visit: centre hit=%d inside=%d actor=%ls", h.blocked,h.startInside,
                h.actor ? ue_wrap::reflection::ClassNameOf(h.actor).c_str() : L"none");
        return false;
    }
    hits[0] = h.distance;
    for (int i : {-1,1}) {
        FVector wall{mid.X+dy/len*1500.f*i, mid.Y-dx/len*1500.f*i, mid.Z};
        if (!T::LineHitChannel(me,mid,wall,0,nullptr,0,&h) || !h.blocked) return false;
        hits[i+2] = h.distance;
    }
    if (!T::CapsuleDrop(me,a,22.f,50.f,1500.f,nullptr,0,&h) || !h.blocked) return false;
    hits[2] = h.distance;
    return true;
}
}  // namespace

namespace {
namespace CC = coop::cave_contents;
namespace R = ue_wrap::reflection;

int Resource(void* actor, const wchar_t* field) {
    const int off = actor ? R::FindPropertyOffset(R::ClassOf(actor), field) : -1;
    return off >= 0 ? *reinterpret_cast<int*>(static_cast<uint8_t*>(actor) + off) : -1;
}

namespace C = coop::cave_stream;
namespace CV = coop::cave_visit;

namespace Gaps = coop::dev::frame_gaps;
uint64_t fromFrame = 0;

void MeasureEntry() {
    OnGameThread([] {
        fromFrame = Gaps::Serial();
        Gaps::Start();
    });
}

void ReportEntry(const char* phase) {
    OnGameThread([=] {
        Gaps::Stop();
        std::vector<float> gaps;
        if (Gaps::Read(fromFrame, Gaps::Serial(), gaps) && !gaps.empty())
            UE_LOGI("level-visit: %s present_gap_ms max=%.2f samples=%zu", phase,
                    *std::max_element(gaps.begin(), gaps.end()), gaps.size());
        else UE_LOGI("level-visit: %s present gaps unavailable", phase);
    });
}

bool OpenVisit() {
    bool asked = false;
    OnGameThread([&] { asked = level_visit_calls::LoadLevel(coop::players::Registry::Get().Local(), L"sl_caves", L""); });
    if (!asked) V::Say("level-visit", V::Outcome::Invalid, "loadLevel unavailable");
    return asked;
}

template<class Test> bool Until(const char* why, Test test, int seconds = 90) {
    return PS::WaitFor(why, seconds, [&] {
        bool done = false;
        OnGameThread([&] { done = test(); });
        return done;
    });
}

bool QuitAndCheck(uint32_t eid) {
    ue_wrap::CachedObjRef old;
    bool quit = false;
    OnGameThread([&] {
        old.Set(coop::element::LivePropActor(eid));
        quit = old.Alive() && LV::QuitHome();
    });
    if (!quit) {
        V::Say("level-visit", V::Outcome::Fail, "visitor could not leave");
        return false;
    }
    if (!Until("guest stream removed", [] { return !LV::Visiting() && C::State() == C::Phase::Empty; })) return false;
    bool clean = false;
    OnGameThread([&] { clean = !old.Alive() && !L::Count() && !CC::Props() && !CC::Meshes(); });
    if (clean) {
        OnGameThread([&] { clean = !coop::element::Registry::Get().Get(eid); });
        if (!clean) V::Say("level-visit", V::Outcome::Fail, "mirror still registered");
    } else V::Say("level-visit", V::Outcome::Fail, "old cave survived removal");
    return clean;
}

bool UseDoor() {
    namespace Trip = coop::dev::solo_trip_drill;
    std::shared_ptr<coop::director::BackgroundWalk> walk;
    OnGameThread([&] {
        void* door = Trip::CaveEntrance();
        FVector at{};
        if (door && ue_wrap::engine::TryGetActorLocation(door, at)) {
            UE_LOGI("level-visit: entrance %.1f %.1f %.1f", at.X, at.Y, at.Z);
            // The transition pivot is on the edge of the baked mesh. Approach a reachable
            // point beside it with a route back out, so the director can stage the walk.
            namespace D = coop::director;
            void* me = coop::players::Registry::Get().Local();
            FVector from{}, stand{};
            if (!ue_wrap::engine::TryGetActorLocation(me, from)) return;
            const char* why = "";
            for (float radius : {180.f, 240.f, 320.f, 650.f, 1200.f, 2000.f}) {
                auto points = D::ReachableStandpoints(me, at, radius, 12, 75.f, &at.Z);
                for (auto point : points) {
                    if (!D::GoalStand(me, from, point, &stand, &why)) continue;
                    UE_LOGI("level-visit: approach %.0f %.0f %.0f ring=%.0f", point.X, point.Y, point.Z, radius);
                    walk = D::StartBackgroundWalk(point, 75.f, 45, false, door);
                    return;
                }
            }
            UE_LOGI("level-visit: no staging route (%s)", why);
        }
    });
    if (!walk) {
        V::Say("level-visit", V::Outcome::Invalid, "no entrance to walk to");
        return false;
    }
    if (!PS::WaitFor("approach", 80, [&] { return walk->state.load() != 0; })) return false;
    if (walk->state.load() != 1) {
        V::Say("level-visit", V::Outcome::Invalid, "director could not reach door");
        return false;
    }
    PS::Mark("near");
    if (!PS::Await("rock_open")) return false;
    walk.reset();
    OnGameThread([&] {
        void* door = Trip::CaveEntrance();
        FVector at{};
        if (door && ue_wrap::engine::TryGetActorLocation(door, at))
            walk = coop::director::StartBackgroundWalk(at, 220.f, 40, false, door, false, true);
    });
    if (!walk) {
        V::Say("level-visit", V::Outcome::Invalid, "no approach to the opened door");
        return false;
    }
    if (!PS::WaitFor("at door", 45, [&] { return walk->state.load() != 0; })) return false;
    if (walk->state.load() != 1) {
        V::Say("level-visit", V::Outcome::Invalid, "director missed the entrance");
        return false;
    }
    PS::Mark("at_door");
    if (!PS::Await("closed")) return false;
    bool tried = false;
    OnGameThread([&] { tried = Trip::PressCaveEntrance(); });
    if (!tried) {
        V::Say("level-visit", V::Outcome::Invalid, "no action on the closed entrance");
        return false;
    }
    if (!Until("closed entrance decision", [] {
        return LV::CurrentLevel() || LV::LastEnd() == L"cave refused";
    }, 20)) return false;
    bool refused = false;
    OnGameThread([&] { refused = !LV::Visiting() && C::State() == C::Phase::Empty; });
    if (!refused) {
        V::Say("level-visit", V::Outcome::Fail, "closed entrance admitted");
        return false;
    }
    PS::Mark("blocked");
    if (!PS::Await("unlocked")) return false;
    bool pressed = false;
    OnGameThread([&] { pressed = Trip::PressCaveEntrance(); });
    if (!pressed) V::Say("level-visit", V::Outcome::Invalid, "no actionName");
    return pressed;
}

void ExitDrill(bool client) {
    const bool refusal = C::Drill("partial") || C::Drill("loadfail");
    const bool missing = C::Drill("hardening_sleep");
    const bool eaten = C::Drill("hardening_eaten");
    const bool rest = C::Drill("rest") || missing || eaten;
    const bool lethal = C::Drill("lethal");
    if (client) {
        FVector home{};
        uint32_t revives = 0;
        if (refusal) {
            if (!Until("admission decision", [] { return LV::CurrentLevel() || LV::LastEnd() == L"cave refused"; })) return;
            bool placed = false;
            OnGameThread([&] { placed = LV::CurrentLevel() != nullptr; });
            if (placed) return V::Say("level-visit", V::Outcome::Fail, "partial admission");
        } else {
            if (!PS::Await("exit_now", 130)) return;
            bool invoked = false;
            OnGameThread([&] {
                if (!LV::ReturnSpot(home.X, home.Y, home.Z)) return;
                revives = coop::death_revive::RevivesSucceeded();
                if (eaten) {
                    auto target = coop::shelter_spot::WakeSpot(coop::players::Registry::Get().Local());
                    home = {target.x, target.y, target.z};
                }
                invoked = level_visit_calls::End(rest ? "sleep" : lethal ? "death" : "leave",
                    coop::players::Registry::Get().Local(), C::Script());
            });
            if (!invoked) return V::Say("level-visit", V::Outcome::Invalid, "visit end did not run");
        }
        if (!Until("local return", [] { return !LV::Visiting() && C::State() == C::Phase::Empty; })) return;
        if (lethal && !Until("completed revive", [&] {
            return coop::death_revive::RevivesSucceeded() > revives;
        })) return;
        bool clean = false;
        OnGameThread([&] {
            auto why = LV::LastEnd();
            UE_LOGI("level-visit: exit cause %ls sleeping=%d", why.c_str(), ue_wrap::sleep::IsSleeping());
            auto& reg = coop::players::Registry::Get();
            void* me = reg.Local();
            FVector at{};
            const bool back = me && reg.SlotAlive(reg.LocalPeerId()) && ue_wrap::engine::GetController(me) &&
                ue_wrap::engine::TryGetActorLocation(me, at) && at.Z > LV::kVisitFloorZ &&
                std::hypot(at.X - home.X, at.Y - home.Y, at.Z - home.Z) <= 200.f;
            const auto expected = refusal || missing ? L"cave refused" : eaten ? L"eaten in the cave" :
                rest ? L"kicked out of the cave" : lethal ? L"a death in the dimension" : L"the map's own end";
            clean = !L::Count() && !CC::Props() && !CC::Meshes() && why == expected &&
                    !ue_wrap::sleep::IsSleeping() && (refusal || back);
            if (!refusal) UE_LOGI("level-visit: actual %.1f %.1f %.1f expected %.1f %.1f %.1f back=%d",
                    at.X, at.Y, at.Z, home.X, home.Y, home.Z, back);
        });
        if (!clean) return V::Say("level-visit", V::Outcome::Fail, "exit outcome");
        PS::Mark("out");
        return;
    }
    if (C::Drill("door")) {
        if (!PS::Await("near", 100)) return;
        bool opened = false;
        OnGameThread([&] { opened = coop::cave_rock_sync::SetDrillRock(false); });
        if (!opened) return V::Say("level-visit", V::Outcome::Invalid, "rock unavailable");
        PS::Mark("rock_open");
        if (!PS::Await("at_door", 55)) return;
        bool shut = false;
        OnGameThread([&] { shut = coop::cave_rock_sync::SetDrillRock(true); });
        if (!shut) return V::Say("level-visit", V::Outcome::Invalid, "cannot close rock");
        PS::Mark("closed");
        if (!PS::Await("blocked", 30)) return;
        OnGameThread([&] { opened = coop::cave_rock_sync::SetDrillRock(false); });
        if (!opened) return V::Say("level-visit", V::Outcome::Invalid, "cannot reopen rock");
        PS::Mark("unlocked");
    }
    if (!refusal) {
        if (!Until("moving visitor", [] { return CV::Inside(1) && L::Turns(1); })) return;
        if (eaten && !level_visit_calls::PrepareSleep("sl_caves", "eaten"))
            return V::Say("level-visit", V::Outcome::Invalid, "sleep boundary missing");
        PS::Mark("exit_now");
    }
    if (!PS::Await("out", 110) || !Until("host released", [] { return C::State() == C::Phase::Empty; })) return;
    bool clean = false;
    int timed = 0;
    OnGameThread([&] {
        clean = !CV::Inside(1) && !LV::Visiting() && !L::Count() && !CC::Size() && !C::Level();
        if (!rest) return;
        void* list[16]{};
        int count = ue_wrap::world_instances::Find(L"antibreather_C", list, 16);
        for (int i = 0; i < count; ++i) {
            float seconds = 0;
            if (ue_wrap::engine::TryGetActorLifeSpan(list[i], seconds) && seconds > 0 && seconds <= 60.f) ++timed;
        }
    });
    if (rest && timed != (missing || eaten ? 0 : 1)) return V::Say("level-visit", V::Outcome::Fail, "kick-out count");
    V::Say("level-visit", clean ? V::Outcome::Pass : V::Outcome::Fail, "exit and release");
}

// Judge at the local release edge. Once the host unloads, its PropDestroy
// also cancels a parked class and can conceal a missed local cancellation.
uint32_t watchedBirth = 0;
bool localRelease = false;
void CheckCancelled(C::Event event) {
    if (event != C::Event::Closing) return;
    C::Observe(nullptr);
    localRelease = !coop::element::class_load_wait::IsParked("PropSpawn", watchedBirth) &&
                   !coop::element::bind_wait::IsDeferred(watchedBirth) &&
                   !coop::element::Registry::Get().Get(watchedBirth);
    UE_LOGI("level-visit: local release eid=%u clean=%d", watchedBirth, localRelease);
    if (!localRelease) V::Say("level-visit", V::Outcome::Fail, "parked birth survived cancellation");
}

void DeferredDrill(bool client) {
    const bool cancel = C::Drill("hardening_cancel");
    if (!client) {
        if (!PS::Await("held_done", 120)) return;
        if (!Until("membership settled", [=] { return cancel ? C::State() == C::Phase::Empty : CV::Inside(1); })) return;
        bool admitted = false;
        OnGameThread([&] { admitted = CV::Inside(1); });
        V::Say("level-visit", admitted != cancel ? V::Outcome::Pass : V::Outcome::Fail, "deferred membership");
        return;
    }
    if (!Until("held class decision", [] {
        return CV::Local() == CV::Admission::Place || LV::CurrentLevel() || LV::LastEnd() == L"cave refused";
    })) return;
    uint32_t eid = 0;
    bool held = false;
    OnGameThread([&] {
        eid = CC::PendingBirth();
        held = eid && coop::element::class_load_wait::IsParked("PropSpawn", eid) && !LV::CurrentLevel();
        if (held && cancel) {
            watchedBirth = eid;
            C::Observe(CheckCancelled);
            held = LV::QuitHome();
            if (!held) C::Observe(nullptr);
        }
        if (!cancel) ue_wrap::class_resolve::SetDevHold(nullptr);
    });
    if (!held) return V::Say("level-visit", V::Outcome::Fail, "did not wait for deferred birth");
    if (cancel) {
        if (!Until("cancelled visit", [] {
            return !LV::Visiting() && (!localRelease || C::State() == C::Phase::Empty);
        })) return;
        OnGameThread([&] {
            held = localRelease;
            if (!held) return;
            if (coop::element::class_load_wait::IsParked("PropSpawn", eid) || coop::element::Registry::Get().Get(eid)) {
                held = false;
                return V::Say("level-visit", V::Outcome::Fail, "birth returned after cancellation");
            }
            ue_wrap::class_resolve::SetDevHold(nullptr);
        });
        if (!held) return;
    } else {
        if (!Until("deferred placement", [] { return LV::CurrentLevel() || LV::LastEnd() == L"cave refused"; })) return;
        OnGameThread([&] { held = C::Owns(coop::element::LivePropActor(eid)) && CC::CountClass(L"prop_minelight_C") == 5; });
        if (!held) return V::Say("level-visit", V::Outcome::Fail, "deferred birth did not bind");
    }
    PS::Mark("held_done");
}

void LateClient() {
    std::string data;
    if (!PS::AwaitText("late_ready", data, 140)) return;
    std::istringstream in(data);
    uint32_t eid = 0;
    int hits = 0;
    size_t pieces = 0, meshes = 0;
    if (!(in >> eid >> hits >> pieces >> meshes))
        return V::Say("level-visit", V::Outcome::Invalid, "missing late comparison");
    bool leaked = false;
    OnGameThread([&] { leaked = coop::element::LivePropActor(eid) || LV::Visiting() || C::Level(); });
    if (leaked) return V::Say("level-visit", V::Outcome::Fail, "vein in surface join");
    MeasureEntry();
    if (!OpenVisit() || !Until("late placement", [] { return CV::Local() == CV::Admission::In; })) return;
    bool equal = false;
    OnGameThread([&] {
        void* vein = coop::element::LivePropActor(eid);
        UE_LOGI("level-visit: later visitor pieces=%zu meshes=%zu coal=%d hits=%d drops=%zu lights=%zu",
                L::Count(), CC::Meshes(), Resource(vein, L"coals"), Resource(vein, L"hits"),
                CC::CountClass(L"prop_coal_s_C"), CC::CountClass(L"prop_minelight_C"));
        equal = CV::Together(1) && C::Owns(vein) && L::Count() >= pieces && CC::Meshes() >= meshes &&
                Resource(vein, L"coals") == 4 && Resource(vein, L"hits") == hits &&
                CC::CountClass(L"prop_coal_s_C") == 1 && CC::CountClass(L"prop_minelight_C") == 5;
    });
    if (!equal) return V::Say("level-visit", V::Outcome::Fail, "late state mismatch");
    ReportEntry("late");
    PS::Mark("late_equal");
    if (!PS::Await("late_leave") || !QuitAndCheck(eid)) return;
    PS::Mark("late_out");
}

void ReenterHost(uint32_t eid, int hits, ue_wrap::CachedObjRef vein) {
    UE_LOGI("level-visit: ready for late client");
    if (!Until("second guest", [] {
        auto& reg = coop::players::Registry::Get();
        auto* p = reg.Puppet(2);
        return p && p->HasPose() && reg.SlotAlive(2) && harness::session_runtime::Session().IsSlotWorldReady(2);
    }, 185)) return;
    std::ostringstream report;
    ue_wrap::CachedObjRef master;
    OnGameThread([&] {
        master.Set(C::Master());
        report << eid << ' ' << hits << ' ' << L::Count() << ' ' << CC::Meshes();
        UE_LOGI("level-visit: late reference %s", report.str().c_str());
    });
    PS::Mark("late_ready", report.str());
    if (!PS::Await("late_equal") || !Until("both guests served", [] { return L::Turns(2) && CV::Inside(1) && CV::Inside(2); })) return;
    PS::Mark("late_leave");
    if (!PS::Await("late_out") || !Until("one visitor", [] { return !CV::Inside(2); })) return;
    bool kept = false;
    OnGameThread([&] { kept = master.Is(C::Master()) && vein.Alive() && CV::Inside(1) && !LV::Visiting(); });
    if (!kept) return V::Say("level-visit", V::Outcome::Fail, "second exit ended the first visit");
    PS::Mark("last_leave");
    if (!PS::Await("first_out") || !Until("host removal and surface pose", [] {
        return C::State() == C::Phase::Empty && !LV::SlotBelow(1);
    })) return;
    bool clean = false;
    OnGameThread([&] { clean = !vein.Alive() && !L::Count() && !CC::Size() && !CC::Meshes() && !C::Level(); });
    if (!clean) return V::Say("level-visit", V::Outcome::Fail, "old cave survived removal");
    MeasureEntry();
    PS::Mark("again");
    if (!PS::Await("fresh") || !Until("fresh arrival acknowledged", [] { return CV::Inside(1); })) return;
    ReportEntry("warm");
    OnGameThread([&] { clean = CV::Inside(1) && C::Master() && !master.Is(C::Master()) &&
                                !vein.Alive() && L::Count() && L::At(0).split && L::At(0).from.id == 1; });
    V::Say("level-visit", clean ? V::Outcome::Pass : V::Outcome::Fail, "late replay, removal and fresh generator");
}

void* Component(void* actor, const wchar_t* name) {
    const int off = actor ? R::FindPropertyOffset(R::ClassOf(actor), name) : -1;
    void* obj = off >= 0 ? *reinterpret_cast<void**>(static_cast<uint8_t*>(actor) + off) : nullptr;
    return obj && R::IsLive(obj) ? obj : nullptr;
}

// Compare the material selected by the game's upd as well as every emitter.
std::string LitLamps() {
    std::wstring material;
    for (size_t i = 0; i < 5; ++i) {
        void* lamp = CC::dev::Lamp(i);
        int32_t off = -1;
        uint8_t mask = 0;
        if (!lamp || !R::FindBoolProperty(R::ClassOf(lamp), L"on", off, mask) || off < 0 ||
            !(static_cast<uint8_t*>(lamp)[off] & mask)) return {};
        for (auto name : {L"1", L"2", L"PointLight"}) {
            bool visible = false, hidden = true;
            void* c = Component(lamp, name);
            if (!c || !ue_wrap::engine::ReadComponentVisible(c, visible) || !visible ||
                !ue_wrap::engine::ReadComponentHiddenInGame(c, hidden) || hidden) return {};
        }
        void* mesh = Component(lamp, L"StaticMesh");
        if (!mesh) return {};
        ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(mesh), L"GetMaterial"));
        if (!f.valid() || !f.Set<int32_t>(L"ElementIndex", 0) || !ue_wrap::Call(mesh, f)) return {};
        void* surface = f.Get<void*>(L"ReturnValue");
        if (!surface || !R::IsLive(surface)) return {};
        const auto name = R::ToString(R::NameOf(surface));
        if (name.empty() || (i && name != material)) return {};
        material = name;
    }
    UE_LOGI("level-visit: five lamps on, 15 emitters visible, material=%ls", material.c_str());
    std::string key;
    for (const wchar_t ch : material) {
        if (ch > 127) return {};
        key.push_back(static_cast<char>(ch));
    }
    return key;
}

uint32_t missed = 0;
bool DisruptBirth(coop::net::PropSpawnPayload& birth) {
    const bool entry = C::Drill("hardening_replay");
    const char* cls = entry ? "prop_minelight_C" : "prop_coalVein_C";
    if (birth.className.len != std::strlen(cls) || std::memcmp(birth.className.data, cls, birth.className.len)) return true;
    CC::dev::SetBirthFilter(nullptr);
    missed = birth.elementId;
    UE_LOGI("level-visit: injecting %s for eid=%u", entry ? "bad entry location" : "missing live mirror", missed);
    if (entry) birth.locZ = 0;
    return entry;
}

void MineDrill(bool client, bool reenter) {
    size_t lights = 0;
    OnGameThread([&] { lights = CC::CountClass(L"prop_minelight_C"); });
    if (lights != 5) return V::Say("level-visit", V::Outcome::Fail, "placed lights lost");
    std::string material;
    OnGameThread([&] { material = LitLamps(); });
    if (material.empty()) return V::Say("level-visit", V::Outcome::Fail, "mine lamp is dark");
    if (client) {
        std::string host;
        if (!PS::AwaitText("mine_material", host, 60)) return;
        if (material != host) return V::Say("level-visit", V::Outcome::Fail, "mine lamp material differs");
        if (C::Drill("hardening_birth")) OnGameThread([] { CC::dev::SetBirthFilter(DisruptBirth); });
        PS::Mark("lights_checked");
    } else {
        PS::Mark("mine_material", material);
        if (!PS::Await("lights_checked", 60)) return;
    }
    uint32_t eid = coop::element::kInvalidId;
    if (!client) {
        // A real vein one hit from a drop, independent of the generator's random variant.
        ue_wrap::CachedObjRef vein;
        OnGameThread([&] {
            void* cls = ue_wrap::object_index::ClassByName(L"prop_coalVein_C");
            auto p = coop::cave_stream::Start();
            p.Y += 180.f;
            void* v = cls ? ue_wrap::engine::BeginDeferredSpawn(cls, p, {}) : nullptr;
            if (!v) return;
            coop::cave_stream::Adopt(v);
            if (!ue_wrap::engine::FinishDeferredSpawn(v, p, {}) ||
                !ue_wrap::field_io::WriteIntProperty(v, L"coals", 5) ||
                !ue_wrap::field_io::WriteIntProperty(v, L"hits", 1)) return;
            vein.Set(v);
            CC::Born(v);
        });
        if (!vein.Raw()) return V::Say("level-visit", V::Outcome::Invalid, "no coal fixture");
        if (!PS::WaitFor("registered vein", 45, [&] {
            OnGameThread([&] { eid = coop::element::Registry::Get().EidForActor(vein.Get()); });
            return eid != coop::element::kInvalidId;
        })) return;
        PS::Mark("vein", std::to_string(eid));
        if (!PS::Await("copy", 60)) return;
        int remaining = -1, hits = -1;
        OnGameThread([&] {
            auto* guest = coop::players::Registry::Get().Puppet(1);
            if (!guest || !coop::prop_act_critter::DrillMine(vein.Get(), guest->GetActor())) return;
            remaining = Resource(vein.Get(), L"coals");
            hits = Resource(vein.Get(), L"hits");
            UE_LOGI("level-visit: mined eid=%u coals=%d hits=%d meshes=%zu props=%zu", eid,remaining,hits,CC::Meshes(),CC::Props());
        });
        if (remaining != 4 || hits <= 0) return V::Say("level-visit", V::Outcome::Fail, "host mine");
        PS::Mark("mined", std::to_string(hits));
        if (!PS::Await("mine_equal", 60)) return;
        bool clean = false;
        OnGameThread([&] {
            namespace Save = ue_wrap::save_capture;
            void* v = vein.Get();
            bool ignored = true;
            void* save = Save::GatherLiveWorld();
            int rows = v && save ? Save::CountGathered(save, R::ClassOf(v)) : -1;
            clean = rows == 0 && ue_wrap::prop::ReadIgnoreSave(v, ignored) && !ignored;
            UE_LOGI("level-visit: surface gather coal veins=%d normal ignore=%d", rows, ignored);
        });
        if (!clean) return V::Say("level-visit", V::Outcome::Fail, "surface gather or pickup isolation");
        if (reenter) return ReenterHost(eid, hits, vein);
        return V::Say("level-visit", V::Outcome::Pass, "mined vein, count and hit progress");
    }
    std::string token;
    if (!PS::AwaitText("vein", token, 120)) return;
    eid = static_cast<uint32_t>(std::stoul(token));
    int hits = -1;
    auto read = [&](int count) {
        bool seen = false;
        OnGameThread([&] {
            void* v = coop::element::LivePropActor(eid);
            if (!v || !coop::cave_stream::Owns(v) || Resource(v, L"coals") != count) return;
            hits = Resource(v, L"hits");
            seen = true;
            UE_LOGI("level-visit: vein copy eid=%u coals=%d hits=%d meshes=%zu props=%zu",eid,count,hits,CC::Meshes(),CC::Props());
        });
        return seen;
    };
    if (!PS::WaitFor("vein copy", 60, [&] { return read(5); })) return;
    if (C::Drill("hardening_birth") || C::Drill("hardening_replay")) {
        bool restored = false;
        OnGameThread([&] {
            restored = missed && C::Owns(coop::element::LivePropActor(missed)) &&
                       CV::Local() == CV::Admission::In && LV::CurrentLevel() && !CC::Waiting();
        });
        if (!restored) return V::Say("level-visit", V::Outcome::Fail, "missing prop or interrupted visit");
    }
    if (hits != 1) return V::Say("level-visit", V::Outcome::Fail, "hit count at birth");
    PS::Mark("copy");
    if (!PS::AwaitText("mined",token,60) || !PS::WaitFor("mined state",60,[&] { return read(4); })) return;
    if (hits != std::stoi(token)) return V::Say("level-visit", V::Outcome::Fail, "hit count after mining");
    if (!Until("coal drop", [] { return CC::CountClass(L"prop_coal_s_C") > 0; })) return;
    PS::Mark("mine_equal");
    if (!reenter || !PS::Await("last_leave") || !QuitAndCheck(eid)) return;
    PS::Mark("first_out");
    if (!PS::Await("again")) return;
    MeasureEntry();
    if (!OpenVisit() ||
        !Until("second visit", [] { return CV::Local() == CV::Admission::In; })) return;
    ReportEntry("warm");
    PS::Mark("fresh");
}
}  // namespace

void PassageDrill(bool client, bool branches, bool mine) {
    mine = mine || C::Drill("hardening_birth") || C::Drill("hardening_replay");
    const bool reenter = coop::config::ResolveEnum(coop::config_registry::rows::level_visit_drill) == "reenter";
    const bool deferred = C::Drill("hardening_defer") || C::Drill("hardening_cancel");
    if (client) {
        if (!disc_drill::ClientJoined()) return;
        if (deferred) OnGameThread([] { ue_wrap::class_resolve::SetDevHold(L"prop_minelight_C"); });
        if (C::Drill("hardening_replay")) OnGameThread([] { CC::dev::SetBirthFilter(DisruptBirth); });
        int slot = -1;
        OnGameThread([&] { slot = coop::players::Registry::Get().LocalPeerId(); });
        if (reenter && slot == 2) return LateClient();
        if (!PS::Await("visitor_ready", 120)) return;
        if (reenter) MeasureEntry();
        if (!(C::Drill("door") ? UseDoor() : OpenVisit())) return;
    } else {
        if (!disc_drill::HostWorldUp() || !PS::WaitFor("first live guest pose", 150, [] {
            bool live = false;
            OnGameThread([&] {
                auto& reg = coop::players::Registry::Get();
                auto* body = reg.Puppet(1);
                live = body && body->HasPose() && reg.SlotAlive(1) &&
                       harness::session_runtime::Session().IsSlotWorldReady(1);
            });
            return live;
        })) return;
        if (reenter) MeasureEntry();
        PS::Mark("visitor_ready");
    }
    if (deferred) return DeferredDrill(client);
    if (C::Drill("hardening_sleep") || C::Drill("hardening_eaten") ||
        C::Drill("partial") || C::Drill("loadfail") || C::Drill("rest") || C::Drill("lethal") ||
        C::Drill("exit") || C::Drill("door")) return ExitDrill(client);
    bool valid = true;
    size_t index = 0;
    float hits[4]{};
    bool got = PS::WaitFor("first finished passage", 210, [&] {
        bool found = false;
        OnGameThread([&] {
            if (!L::Valid() || (client && (CV::Local() == CV::Admission::Refused || LV::LastEnd() == L"cave refused"))) {
                valid = false;
                return;
            }
            if (client && C::Drill("hardening_replay") && CV::Local() != CV::Admission::In) return;
            while (index < L::Count()) {
                auto& piece = L::At(index++);
                if (piece.split || piece.blocked) continue;
                found = true;
                valid = Sample(piece, hits) && (client ? (LV::CurrentLevel() && L::Overlaps() && L::Suppressed())
                                                       : !LV::Visiting());
                UE_LOGI("level-visit: section %zu floor=%.1f walls=%.1f %.1f seam=%.1f overlaps=%u suppressed=%u",
                    index,hits[0],hits[1],hits[3],hits[2],L::Overlaps(),L::Suppressed());
                break;
            }
        });
        return found || !valid;
    });
    if (!got) return;
    if (reenter) ReportEntry("cold");
    if (!valid) return V::Say("level-visit", V::Outcome::Fail, "passage collision or copy hooks");
    if (client) {
        std::ostringstream out;
        out << index;
        for (auto v : hits) out << ' ' << v;
        PS::Mark("passage",out.str());
        if (mine || reenter) MineDrill(true, reenter);
        return;
    }
    std::string report;
    if (!PS::AwaitText("passage",report,60)) return;
    std::istringstream in(report);
    size_t which = 0;
    if (!(in >> which) || which != index) return V::Say("level-visit", V::Outcome::Fail, "order");
    for (auto v : hits) {
        float other = 0;
        if (!(in >> other) || std::abs(v-other) > 2.f)
            return V::Say("level-visit", V::Outcome::Fail, "passage trace mismatch");
    }
    if (mine || reenter) return MineDrill(false, reenter);
    if (!branches) return V::Say("level-visit", V::Outcome::Pass, "floor, left and right walls and seam agree");
    bool entered = false;
    OnGameThread([&] {
        entered = level_visit_calls::LoadLevel(coop::players::Registry::Get().Local(), L"sl_caves", L"");
    });
    if (!entered) return V::Say("level-visit", V::Outcome::Invalid, "host entry unavailable");
    unsigned firstHost = 0, firstGuest = 0;
    if (!PS::WaitFor("two visitors served", 60, [&] {
        bool decided = false;
        OnGameThread([&] {
            if (!L::Valid()) { valid = false; return; }
            if (!coop::cave_visit::Together(1) || !L::Turns(0)) return;
            if (!firstHost) {
                firstHost = L::Turns(0);
                firstGuest = L::Turns(1);
            } else if (L::Turns(0) > firstHost) {
                valid = L::Turns(1) > firstGuest;
                decided = true;
            }
        });
        return !valid || decided;
    })) return;
    if (!valid) return V::Say("level-visit", V::Outcome::Fail, "a visitor missed a turn");
    void* master = nullptr;
    bool quit = false;
    OnGameThread([&] {
        master = coop::cave_stream::Master();
        quit = LV::QuitHome();
    });
    if (!quit) return V::Say("level-visit", V::Outcome::Fail, "host could not leave");
    if (!PS::WaitFor("host returned", 30, [&] {
        bool returned = false;
        OnGameThread([&] {
            returned = !LV::Visiting();
            if (returned) valid = coop::cave_visit::Inside(1) && master && coop::cave_stream::Master() == master;
        });
        return returned;
    })) return;
    V::Say("level-visit", valid ? V::Outcome::Pass : V::Outcome::Fail, "rotation and host return");
}
}  // namespace harness::autotest
