// coop/dev/laser_drill.cpp -- see coop/dev/laser_drill.h.

#include "coop/dev/laser_drill.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/dev/drill_chat.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/session/host_world_settle.h"
#include "coop/session/net_pump.h"
#include "coop/session/rig_verdict.h"
#include "coop/world/spawn_authority.h"

#include "ue_wrap/actors/item_spawn.h"
#include "ue_wrap/actors/prop.h"
#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/core/ufunction_hook.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_pawn.h"
#include "ue_wrap/facts/function_row.h"

#include <windows.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

namespace coop::dev::laser_drill {
namespace {

namespace E  = ue_wrap::engine;
namespace R  = ue_wrap::reflection;
namespace SG = ue_wrap::script_gate;
namespace DC = coop::dev::drill_chat;
namespace RV = coop::rig_verdict;

// Every class's addDamage: a laser emitter calls it through the objects interface on whatever its beam holds.
UE_FACT_FN(kRowAnyAddDamage, "laser_drill", nullptr, L"addDamage", AnyClass);
constexpr int kTagAnyAdd = 0x4C415330;  // 'LAS0'

constexpr const char* kVerdict = "laser";
constexpr const char* kHead    = "[LASER-DRILL] ";
constexpr const char* kRow     = "laserEmitter.damaging";

constexpr uint64_t kHostHits     = 3;        // HOST: its emitter's calls that prove the beam holds the box
constexpr float    kAheadCm      = 300.f;    // HOST: the laser this far before the host
constexpr float    kBoxAheadCm   = 120.f;    // HOST: the box this far along the emitter's beam
constexpr uint64_t kHeldMs       = 1000;     // CLIENT: its copy's beam held this long, four of the emitter's periods
constexpr uint64_t kStepBoundMs  = 30000;    // any step to its event; past it the run says INVALID

enum class Mode : uint8_t { Off, Run, Red, Trace };
Mode TheMode() {
    static const Mode m = [] {
        const std::string v = coop::config::ResolveEnum(::coop::config_registry::rows::laser_drill);
        return v == "run" ? Mode::Run : v == "red" ? Mode::Red : v == "trace" ? Mode::Trace : Mode::Off;
    }();
    return m;
}

enum class Step : uint8_t { Arm, Ready, Rest, Hits, Await, Done };
Step     g_step = Step::Arm;
uint64_t g_stepMs = 0;
bool     g_watched = false;
uint64_t g_ownHits = 0;      // this peer's addDamage calls made by a laser emitter
uint64_t g_hits0 = 0;        // at the step's start
uint64_t g_refused0 = 0;     // CLIENT: the row's refusals when it said ready
ue_wrap::CachedObjRef g_laser, g_box;

void Next(Step s) {
    g_step = s;
    g_stepMs = ::GetTickCount64();
}
bool Expired() { return ::GetTickCount64() - g_stepMs > kStepBoundMs; }

SG::Verdict OnAnyAddDamage(const SG::Call& c) {
    if (c.callerObject && R::ClassNameOf(c.callerObject) == L"laserEmitter_C") ++g_ownHits;
    return SG::Verdict::Run;
}

// The watch, once; live when the name resolved on the game thread.
bool WatchLive() {
    if (!g_watched) g_watched = SG::WatchName(kRowAnyAddDamage, kTagAnyAdd, &OnAnyAddDamage, nullptr);
    return g_watched && SG::NameWatchLive(kRowAnyAddDamage, kTagAnyAdd);
}

// A prop pinned before its init: frozen, so init() leaves it not simulating and it stays where and as it was spawned.
void Pin(void* /*ctx*/, void* actor) { ue_wrap::prop::WriteFrozen(actor, true); }

void Cleanup() {
    if (void* a = g_laser.Get()) E::DestroyActor(a);
    if (void* a = g_box.Get()) E::DestroyActor(a);
}

void HostEnds(RV::Outcome o, const std::string& why) {
    UE_LOGI("%shost %s: %s", kHead, o == RV::Outcome::Pass ? "PASS" : o == RV::Outcome::Fail ? "FAIL" : "INVALID",
            why.c_str());
    RV::Say(kVerdict, o, "%s", why.c_str());
    Cleanup();
    Next(Step::Done);
}

void ClientSays(const std::string& what) {
    UE_LOGI("%sclient: %s", kHead, what.c_str());
    DC::Say(std::string(kHead) + "c1 " + what);
}

// The emitter of `laser`: the live laserEmitter_C nearest it, within 150 cm (its child actor).
void* EmitterOf(void* laser) {
    ue_wrap::FVector at{};
    if (!laser || !E::TryGetActorLocation(laser, at)) return nullptr;
    void* best = nullptr;
    float bestD = 150.f * 150.f;
    for (void* o : R::FindObjectsByClass(L"laserEmitter_C")) {
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__")) continue;
        ue_wrap::FVector p{};
        if (!E::TryGetActorLocation(o, p)) continue;
        const float d = (p.X - at.X) * (p.X - at.X) + (p.Y - at.Y) * (p.Y - at.Y) + (p.Z - at.Z) * (p.Z - at.Z);
        if (d < bestD) { bestD = d; best = o; }
    }
    return best;
}

// [dev] the host's emitter as its own fields hold it: what its beam holds and the damage it deals, read when it dealt none.
void EmitterDiagOf(void* em, const char* what) {
    if (!em) { UE_LOGI("%shost: diag %s: no emitter", kHead, what); return; }
    void* cls = R::ClassOf(em);
    auto f32 = [&](const wchar_t* n) {
        const int32_t o = R::FindPropertyOffset(cls, n);
        return o >= 0 ? *reinterpret_cast<const float*>(static_cast<const uint8_t*>(em) + o) : -999.f;
    };
    std::wstring hits = L"?";
    const int32_t oh = R::FindPropertyOffset(cls, L"hitActors");
    if (oh >= 0) {
        const uint8_t* base = static_cast<const uint8_t*>(em) + oh;
        void* const* data = *reinterpret_cast<void* const* const*>(base);
        const int32_t num = *reinterpret_cast<const int32_t*>(base + sizeof(void*));
        hits = std::to_wstring(num) + L":";
        for (int32_t i = 0; data && i < num && i < 6; ++i)
            hits += L" " + (data[i] && R::IsLive(data[i]) ? R::ClassNameOf(data[i]) : std::wstring(L"null"));
    }
    UE_LOGI("%shost: diag %s: emitter %ls tick=%d damage=%.2f damageDelay=%.2f length=%.0f numOfHits=%.0f hitActors %ls; box %ls",
            kHead, what, R::ToString(R::NameOf(em)).c_str(), E::IsActorTickEnabled(em) ? 1 : 0, f32(L"damage"), f32(L"damageDelay"),
            f32(L"length"), f32(L"numOfHits"), hits.c_str(), g_box.Get() ? L"live" : L"gone");
}

void EmitterDiag() { EmitterDiagOf(EmitterOf(g_laser.Get()), "drill laser"); }

// HOST: the wire laser's own wirePass, as a circuit's pulse runs it each frame: its emitter fires (fireLaser) and two
// frames on finishes, and wire_sync marks the part on, so a client replays it on its copy.
void Power() {
    void* laser = g_laser.Get();
    if (!laser) return;
    ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(laser), L"wirePass"));
    if (f.valid()) ue_wrap::Call(laser, f);
}

// CLIENT: since when one of its own emitters' beams has held an actor (0 while none has).
uint64_t g_beamMs = 0;
bool AnyBeamHolds() {
    for (void* o : R::FindObjectsByClass(L"laserEmitter_C")) {
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__")) continue;
        const int32_t oh = R::FindPropertyOffset(R::ClassOf(o), L"hitActors");
        if (oh >= 0 && *reinterpret_cast<const int32_t*>(static_cast<const uint8_t*>(o) + oh + sizeof(void*)) > 0) return true;
    }
    return false;
}

void HostTick(coop::net::Session* s) {
    if (g_step == Step::Hits || g_step == Step::Await) Power();
    switch (g_step) {
    case Step::Arm:
        if (!WatchLive() || !coop::host_world_settle::Settled() || !s->IsSlotWorldReady(1)) return;
        if (!DC::SeenHas(std::string(kHead) + "c1 ready")) return;
        {
            void* me = coop::players::Registry::Get().Local();
            ue_wrap::FVector at{};
            ue_wrap::FRotator rot{};
            if (!me || !E::TryGetActorLocation(me, at) || !E::TryGetActorRotation(me, rot)) return;
            const float yaw = rot.Yaw * 3.14159265f / 180.f;
            const ue_wrap::FVector p{at.X + kAheadCm * std::cos(yaw), at.Y + kAheadCm * std::sin(yaw), at.Z};
            void* laser = ue_wrap::item_spawn::Spawn(L"prop_wireComponent_laser_C", p, &Pin, nullptr);
            if (!laser) { HostEnds(RV::Outcome::Invalid, "prop_wireComponent_laser_C did not spawn"); return; }
            g_laser.Set(laser);
            UE_LOGI("%shost: laser spawned at (%.0f,%.0f,%.0f)", kHead, p.X, p.Y, p.Z);
        }
        Next(Step::Rest);
        return;
    case Step::Rest: {
        // Pinned at chest height, level as spawned: no rest to wait for. Its emitter, a child actor, is read the tick after.
        void* laser = g_laser.Get();
        if (!laser) { HostEnds(RV::Outcome::Invalid, "the laser died"); return; }
        void* em = EmitterOf(laser);
        ue_wrap::FVector ep{};
        if (!em || !E::TryGetActorLocation(em, ep)) { HostEnds(RV::Outcome::Invalid, "the laser has no emitter"); return; }
        const ue_wrap::FVector f = E::GetActorForwardVector(em);
        const ue_wrap::FVector b{ep.X + f.X * kBoxAheadCm, ep.Y + f.Y * kBoxAheadCm, ep.Z + f.Z * kBoxAheadCm};
        void* box = ue_wrap::item_spawn::Spawn(L"prop_container_cardboardBox_8x8x8_C", b, &Pin, nullptr);
        if (!box) { HostEnds(RV::Outcome::Invalid, "the box did not spawn"); return; }
        g_box.Set(box);
        g_hits0 = g_ownHits;
        UE_LOGI("%shost: laser pinned, emitter (%.0f,%.0f,%.0f) facing (%.2f,%.2f,%.2f); box at (%.0f,%.0f,%.0f)", kHead,
                ep.X, ep.Y, ep.Z, f.X, f.Y, f.Z, b.X, b.Y, b.Z);
        Next(Step::Hits);
        return;
    }
    case Step::Hits:
        if (g_ownHits - g_hits0 >= kHostHits) {
            char line[96];
            std::snprintf(line, sizeof(line), "%shost hits %llu", kHead,
                          static_cast<unsigned long long>(g_ownHits - g_hits0));
            UE_LOGI("%s", line);
            DC::Say(line);
            Next(Step::Await);
        } else if (Expired()) {
            EmitterDiag();
            HostEnds(RV::Outcome::Invalid, "the host's emitter never damaged anything (the beam missed the box)");
        }
        return;
    case Step::Await: {
        std::string rest;
        if (DC::SeenRestOf(std::string(kHead) + "c1 done ", &rest)) {
            const RV::Outcome o = rest.rfind("ok", 0) == 0     ? RV::Outcome::Pass
                                  : rest.rfind("fail", 0) == 0 ? RV::Outcome::Fail
                                                               : RV::Outcome::Invalid;
            HostEnds(o, "client: " + rest);
        } else if (Expired()) {
            HostEnds(RV::Outcome::Invalid, "the client never reported");
        }
        return;
    }
    default:
        return;
    }
}

void ClientTick() {
    switch (g_step) {
    case Step::Arm:
        if (!WatchLive() || !coop::net_pump::HasAnnouncedWorldReady()) return;
        g_hits0 = g_ownHits;
        g_refused0 = coop::spawn_authority::RefusalCount(kRow);
        ClientSays("ready");
        Next(Step::Await);
        return;
    case Step::Await: {
        if (g_ownHits > g_hits0) {
            char why[128];
            std::snprintf(why, sizeof(why), "fail its own laser emitter made %llu addDamage call(s)",
                          static_cast<unsigned long long>(g_ownHits - g_hits0));
            ClientSays(std::string("done ") + why);
            Next(Step::Done);
            return;
        }
        const uint64_t now = ::GetTickCount64();
        if (!g_beamMs && AnyBeamHolds()) {
            g_beamMs = now;
            UE_LOGI("%sclient: its own laser copy's beam holds an actor", kHead);
        }
        // Its emitter's timer runs every damageDelay (0.25 s) on whatever the beam holds: four periods held with no call
        // of its own is the point after which nothing changes.
        if (DC::SeenHas(std::string(kHead) + "host hits") && g_beamMs && now - g_beamMs >= kHeldMs) {
            const uint64_t refused = coop::spawn_authority::RefusalCount(kRow) - g_refused0;
            char why[128];
            if (refused > 0)
                std::snprintf(why, sizeof(why), "ok its copy made no addDamage call; its emitter's timer refused %llu time(s)",
                              static_cast<unsigned long long>(refused));
            else
                std::snprintf(why, sizeof(why), "invalid its copy's emitter never ran its damage timer");
            ClientSays(std::string("done ") + why);
            Next(Step::Done);
        } else if (Expired()) {
            ClientSays(g_beamMs ? "done invalid the host never said its hits"
                                : "done invalid its laser copy's beam never held anything (the host's power never showed)");
            Next(Step::Done);
        }
        return;
    }
    default:
        return;
    }
}

}  // namespace

// [dev] laser_drill=trace, the HOST alone: what removes a prop by a super laser. Three set-ups 4 m apart: a super
// laser with a pinned box in its beam, a pinned box alone (the control), and a super laser with a loose box in its
// beam. Each box's liveness is logged every 2 s for 40 s, and a post-hook on K2_DestroyActor names who destroys one.
UE_FACT_FN(kRowTraceDestroy, "laser_drill", L"Actor", L"K2_DestroyActor", Declared);
ue_wrap::CachedObjRef g_trBox[5], g_trLaser[2];
void* g_trBoxRaw[5] = {};
uint64_t g_trReadyMs = 0;
int      g_trStep = 0;
uint64_t g_trT0 = 0, g_trNext = 0;
void OnTraceDestroy(void* actor, void* source, void* /*result*/) {
    for (int i = 0; i < 5; ++i)
        if (actor && actor == g_trBoxRaw[i]) {
            const ue_wrap::ufunction_hook::CallerFrame f = ue_wrap::ufunction_hook::CurrentCallerFrame();
            UE_LOGI("%shost: trace: box %d destroyed by %ls in %ls", kHead, i, source ? R::ClassNameOf(source).c_str() : L"native",
                    f.function ? R::ToString(R::NameOf(f.function)).c_str() : L"native");
        }
}
UE_FACT_FN(kRowTraceAddComp, "laser_drill", L"Actor", L"AddComponent", Declared);
int g_trAddLines = 0;
// Every AddComponent while the trace watches (the boxes' own spawn included), at most 40: the receiver, the caller.
void OnTraceAddComp(void* actor, void* source, void* result) {
    if (g_trStep < 1 || g_trStep > 2 || g_trAddLines >= 40) return;
    ++g_trAddLines;
    int box = -1;
    for (int i = 0; i < 5; ++i)
        if (actor && actor == g_trBoxRaw[i]) box = i;
    void* const comp = ue_wrap::ufunction_hook::CurrentResult() ? *static_cast<void**>(ue_wrap::ufunction_hook::CurrentResult()) : nullptr;
    const ue_wrap::ufunction_hook::CallerFrame f = ue_wrap::ufunction_hook::CurrentCallerFrame();
    UE_LOGI("%shost: trace: AddComponent %ls on %ls (box %d) by %ls in %ls", kHead, comp ? R::ClassNameOf(comp).c_str() : L"null",
            actor ? R::ClassNameOf(actor).c_str() : L"null", box, source ? R::ClassNameOf(source).c_str() : L"native",
            f.function ? R::ToString(R::NameOf(f.function)).c_str() : L"native");
}
void* BoxInBeam(void* laser, bool pin) {
    void* em = EmitterOf(laser);
    ue_wrap::FVector ep{};
    if (!em || !E::TryGetActorLocation(em, ep)) return nullptr;
    const ue_wrap::FVector f = E::GetActorForwardVector(em);
    return ue_wrap::item_spawn::Spawn(L"prop_container_cardboardBox_8x8x8_C",
                                      ue_wrap::FVector{ep.X + f.X * kBoxAheadCm, ep.Y + f.Y * kBoxAheadCm, ep.Z + f.Z * kBoxAheadCm},
                                      pin ? &Pin : nullptr, nullptr);
}
void TraceTick(coop::net::Session* s) {
    const uint64_t now = ::GetTickCount64();
    if (g_trStep == 0) {
        if (!coop::host_world_settle::Settled() || !s->IsSlotWorldReady(1)) return;
        // 20 s after the joiner's world is ready: the set-ups are born outside its join's replay.
        if (!g_trReadyMs) g_trReadyMs = now;
        if (now - g_trReadyMs < 20000) return;
        void* me = coop::players::Registry::Get().Local();
        ue_wrap::FVector at{};
        ue_wrap::FRotator rot{};
        if (!me || !E::TryGetActorLocation(me, at) || !E::TryGetActorRotation(me, rot)) return;
        const ue_wrap::facts::Resolved res = ue_wrap::facts::Resolve(kRowTraceDestroy);
        if (!res.Fn() || !ue_wrap::ufunction_hook::InstallPostHook(res, &OnTraceDestroy, true))
            UE_LOGW("%shost: trace: the destroy hook did not install", kHead);
        const ue_wrap::facts::Resolved ra = ue_wrap::facts::Resolve(kRowTraceAddComp);
        if (!ra.Fn() || !ue_wrap::ufunction_hook::InstallPostHook(ra, &OnTraceAddComp, true))
            UE_LOGW("%shost: trace: the add-component hook did not install", kHead);
        g_trStep = 1;  // the AddComponent log is open from before the first spawn
        const float yaw = rot.Yaw * 3.14159265f / 180.f, fx = std::cos(yaw), fy = std::sin(yaw);
        const ue_wrap::FVector a{at.X + kAheadCm * fx, at.Y + kAheadCm * fy, at.Z};
        g_trLaser[0].Set(ue_wrap::item_spawn::Spawn(L"prop_lasertest_superLaser_C", a, &Pin, nullptr));
        g_trBox[1].Set(ue_wrap::item_spawn::Spawn(L"prop_container_cardboardBox_8x8x8_C",
                                                  ue_wrap::FVector{a.X - 400.f * fy, a.Y + 400.f * fx, a.Z}, &Pin, nullptr));
        g_trBoxRaw[1] = g_trBox[1].Get();
        g_trBox[3].Set(ue_wrap::item_spawn::Spawn(L"prop_container_crate_C",
                                                  ue_wrap::FVector{a.X - 800.f * fy, a.Y + 800.f * fx, a.Z}, &Pin, nullptr));
        g_trBox[4].Set(ue_wrap::item_spawn::Spawn(L"prop_crowbar_C",
                                                  ue_wrap::FVector{a.X - 1200.f * fy, a.Y + 1200.f * fx, a.Z}, &Pin, nullptr));
        g_trBoxRaw[3] = g_trBox[3].Get();
        g_trBoxRaw[4] = g_trBox[4].Get();
        g_trLaser[1].Set(ue_wrap::item_spawn::Spawn(L"prop_lasertest_superLaser_C",
                                                    ue_wrap::FVector{a.X + 400.f * fy, a.Y - 400.f * fx, a.Z}, &Pin, nullptr));
        g_trStep = 1;
        return;
    }
    if (g_trStep == 1) {  // the emitters are child actors, read the tick after
        g_trBox[0].Set(BoxInBeam(g_trLaser[0].Get(), true));
        g_trBox[2].Set(BoxInBeam(g_trLaser[1].Get(), false));
        for (int i = 0; i < 3; ++i) g_trBoxRaw[i] = g_trBox[i].Get();
        UE_LOGI("%shost: trace: set up (boxes %d %d %d)", kHead, g_trBoxRaw[0] ? 1 : 0, g_trBoxRaw[1] ? 1 : 0, g_trBoxRaw[2] ? 1 : 0);
        g_trT0 = now;
        g_trStep = 2;
        return;
    }
    if (g_trStep == 2 && now >= g_trNext) {
        g_trNext = now + 2000;
        UE_LOGI("%shost: trace: t=%llus pinned-in-beam %s, control %s, loose-in-beam %s, crate %s, crowbar %s", kHead,
                static_cast<unsigned long long>((now - g_trT0) / 1000), g_trBox[0].Get() ? "live" : "gone",
                g_trBox[1].Get() ? "live" : "gone", g_trBox[2].Get() ? "live" : "gone", g_trBox[3].Get() ? "live" : "gone",
                g_trBox[4].Get() ? "live" : "gone");
        if (now - g_trT0 >= 40000) {
            UE_LOGI("%shost: trace DONE", kHead);
            g_trStep = 3;
        }
    }
}

void Tick(coop::net::Session* s) {
    if (TheMode() == Mode::Off || !s || !s->running() || !s->connected()) return;
    if (TheMode() == Mode::Trace) {
        if (s->role() == coop::net::Role::Host && g_trStep < 3) TraceTick(s);
        return;
    }
    if (g_step == Step::Done) return;
    if (s->role() == coop::net::Role::Host) HostTick(s);
    else ClientTick();
}

void OnDisconnect() {
    if (g_step != Step::Done && g_step != Step::Arm) Cleanup();
    g_step = Step::Arm;
    g_stepMs = 0;
    g_laser.Reset();
    g_beamMs = 0;
    g_box.Reset();
}

}  // namespace coop::dev::laser_drill
