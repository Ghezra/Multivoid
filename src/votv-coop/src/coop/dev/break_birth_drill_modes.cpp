// coop/dev/break_birth_drill_modes.cpp -- the break-birth drill's stump, vent, comet and vacuum modes. See
// coop/dev/break_birth_drill.h.

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/dev/drill_chat.h"
#include "coop/dev/drill_hand.h"
#include "coop/player/hand_item.h"
#include "coop/element/element.h"
#include "coop/element/registry.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/props/prop_drop_intent.h"
#include "coop/session/host_world_settle.h"
#include "coop/session/net_pump.h"
#include "coop/session/rig_verdict.h"
#include "ue_wrap/actors/item_spawn.h"
#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_pawn.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/facts/function_row.h"
#include "coop/player/remote_player.h"
#include <windows.h>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "break_birth_drill_detail.h"  // co-located private header: the shared steps, helpers and state

namespace coop::dev::break_birth_drill::detail {

namespace E  = ue_wrap::engine;
namespace R  = ue_wrap::reflection;
namespace EL = coop::element;
namespace DC = coop::dev::drill_chat;
namespace DI = coop::prop_drop_intent;
namespace RV = coop::rig_verdict;

// stump: the host spawns a stump 1.5 m before the client's puppet; the client swings a crowbar at it until it goes. The
// stump's own addDamage punches lib.getMainPlayer(): each peer counts the punches its own player takes (a watch on
// mainPlayer_C.punch). PASS when the swinger took the punch, the host none, and the host's stump is gone.
UE_FACT_FN(kRowPunch, "break_birth_drill", L"mainPlayer_C", L"punch", Declared);
constexpr int kTagPunch = 0x42425031;  // 'BBP1'
int  g_punches = 0;
bool g_punchWatched = false;
ue_wrap::script_gate::Verdict OnPunchPre(const ue_wrap::script_gate::Call& c) {
    if (c.object && c.object == coop::players::Registry::Get().Local()) ++g_punches;
    return ue_wrap::script_gate::Verdict::Run;
}
void WatchPunch() {
    if (!g_punchWatched) g_punchWatched = ue_wrap::script_gate::WatchName(kRowPunch, kTagPunch, &OnPunchPre, nullptr);
}
void* NearestStump(const ue_wrap::FVector& at) {
    const std::vector<void*> v = Near(L"prop_stump_C", at);
    return v.empty() ? nullptr : v[0];
}

void HostStumpTick(coop::net::Session* s) {
    WatchPunch();
    switch (g_step) {
    case Step::Arm: {
        if (!coop::host_world_settle::Settled() || !s->IsSlotWorldReady(1)) return;
        if (!DC::SeenHas(std::string(kHead) + "c1 ready")) return;
        coop::RemotePlayer* rp = coop::players::Registry::Get().Puppet(1);
        void* const body = rp && rp->valid() && rp->HasPose() ? rp->GetActor() : nullptr;
        ue_wrap::FVector at{};
        ue_wrap::FRotator rot{};
        if (!body || !E::TryGetActorLocation(body, at) || !E::TryGetActorRotation(body, rot)) return;
        const float yaw = rot.Yaw * 3.14159265f / 180.f;
        g_spot = ue_wrap::FVector{at.X + 150.f * std::cos(yaw), at.Y + 150.f * std::sin(yaw), at.Z - 60.f};
        void* st = ue_wrap::item_spawn::Spawn(L"prop_stump_C", g_spot);
        if (!st) { HostEnds(RV::Outcome::Invalid, "the stump did not spawn"); return; }
        g_barrel.Set(st);
        g_punches = 0;
        char line[128];
        std::snprintf(line, sizeof(line), "%shost stump %.0f %.0f %.0f", kHead, g_spot.X, g_spot.Y, g_spot.Z);
        UE_LOGI("%s", line);
        DC::Say(line);
        Next(Step::Await);
        return;
    }
    case Step::Await: {
        std::string rest;
        if (DC::SeenRestOf(std::string(kHead) + "c1 stump ", &rest)) {
            int punched = -1, swings = -1;
            std::sscanf(rest.c_str(), "punched=%d swings=%d", &punched, &swings);
            const bool gone = !g_barrel.Get();
            char why[200];
            std::snprintf(why, sizeof(why), "slot 1 swung %d time(s), took %d punch(es); the host took %d; the host's stump %s",
                          swings, punched, g_punches, gone ? "is gone" : "stands");
            HostEnds(punched >= 1 && g_punches == 0 && gone ? RV::Outcome::Pass : RV::Outcome::Fail, why);
        } else if (DC::SeenRestOf(std::string(kHead) + "c1 done ", &rest)) {
            HostEnds(RV::Outcome::Invalid, "client: " + rest);
        } else if (Expired()) {
            HostEnds(RV::Outcome::Invalid, "the client never swung at the stump");
        }
        return;
    }
    default:
        return;
    }
}

void ClientStumpTick() {
    WatchPunch();
    void* const me = coop::players::Registry::Get().Local();
    switch (g_step) {
    case Step::Arm:
        if (!coop::net_pump::HasAnnouncedWorldReady() || !me) return;
        coop::dev::drill_hand::TakeIntoHandNow(L"crowbar", L"prop_crowbar_C");
        ClientSays("ready");
        Next(Step::Copy);
        return;
    case Step::Copy: {
        std::string rest;
        if (!DC::SeenRestOf(std::string(kHead) + "host stump ", &rest)) {
            if (Expired()) { ClientSays("done invalid the host never spawned the stump"); Next(Step::Done); }
            return;
        }
        std::sscanf(rest.c_str(), "%f %f %f", &g_spot.X, &g_spot.Y, &g_spot.Z);
        if (!NearestStump(g_spot)) {
            if (Expired()) { ClientSays("done invalid no copy of the stump came"); Next(Step::Done); }
            return;
        }
        g_punches = 0;
        Next(Step::Aim);
        return;
    }
    case Step::Aim: {
        void* const st = NearestStump(g_spot);
        void* const pc = me ? E::GetController(me) : nullptr;
        ue_wrap::FVector eye{}, d{};
        if (!st || !pc || !E::TryGetActorLocation(st, d) || !E::TryGetActorLocation(me, eye)) {
            ClientSays("done invalid the stump or the view was lost");
            Next(Step::Done);
            return;
        }
        eye.Z += 60.f;
        const float dx = d.X - eye.X, dy = d.Y - eye.Y, dz = d.Z + 20.f - eye.Z;
        E::SetControlRotation(pc, ue_wrap::FRotator{std::atan2(dz, std::sqrt(dx * dx + dy * dy)) * 57.29578f,
                                                    std::atan2(dy, dx) * 57.29578f, 0.f});
        if (::GetTickCount64() - g_stepMs < 2000) return;
        g_swings = 0;
        g_swingMs = 0;
        Next(Step::Swing);
        return;
    }
    case Step::Swing: {
        const uint64_t now = ::GetTickCount64();
        if (now < g_swingMs) return;
        if (g_swings >= 10 || !NearestStump(g_spot)) {
            char line[96];
            std::snprintf(line, sizeof(line), "stump punched=%d swings=%d", g_punches, g_swings);
            ClientSays(line);
            Next(Step::Done);
            return;
        }
        ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(me), L"attack"));
        const bool ran = f.valid() && ue_wrap::Call(me, f);
        ++g_swings;
        g_swingMs = now + 1500;
        UE_LOGI("%sclient: stump swing %d (ran=%d, hit=%d)", kHead, g_swings, ran ? 1 : 0, ran && f.Get<bool>(L"hit") ? 1 : 0);
        return;
    }
    default:
        return;
    }
}

// vent: the host runs the nearest vent's runTrigger (a level trigger's call: static off, init, a kick and a spin), waits
// for it to rest and says where; the client reads its copy, found where the vent stood: PASS when it rests within 30 cm.
ue_wrap::FVector g_ventFrom{}, g_ventLast{};
int g_ventStill = 0;
void* NearestVent(const ue_wrap::FVector& at, float maxCm) {
    void* best = nullptr;
    float bd = maxCm;
    for (void* o : R::FindObjectsByClass(L"prop_vent_C")) {
        ue_wrap::FVector p{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, p)) continue;
        const float d = Dist(p, at);
        if (d < bd) { bd = d; best = o; }
    }
    return best;
}

void HostVentTick(coop::net::Session* s) {
    switch (g_step) {
    case Step::Arm: {
        if (!coop::host_world_settle::Settled() || !s->IsSlotWorldReady(1)) return;
        if (!DC::SeenHas(std::string(kHead) + "c1 ready")) return;
        ue_wrap::FVector me{};
        E::TryGetActorLocation(coop::players::Registry::Get().Local(), me);
        void* v = NearestVent(me, 1e7f);
        if (!v || !E::TryGetActorLocation(v, g_ventFrom)) { HostEnds(RV::Outcome::Invalid, "no vent in this world"); return; }
        g_barrel.Set(v);
        ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(v), L"runTrigger"));
        const bool ran = f.valid() && ue_wrap::Call(v, f);
        UE_LOGI("%shost: vent %ls at (%.0f,%.0f,%.0f) triggered (ran=%d, element=%u)", kHead, R::ToString(R::NameOf(v)).c_str(),
                g_ventFrom.X, g_ventFrom.Y, g_ventFrom.Z, ran ? 1 : 0, static_cast<unsigned>(EL::Registry::Get().EidForActor(v)));
        if (!ran) { HostEnds(RV::Outcome::Invalid, "the vent's runTrigger did not run"); return; }
        g_ventStill = 0;
        g_ventLast = g_ventFrom;
        Next(Step::Rest);
        return;
    }
    case Step::Rest: {
        const uint64_t now = ::GetTickCount64();
        if (now < g_nextMs) return;
        g_nextMs = now + kCheckMs;
        ue_wrap::FVector at{};
        if (!E::TryGetActorLocation(g_barrel.Get(), at)) { HostEnds(RV::Outcome::Invalid, "the vent died"); return; }
        g_ventStill = Dist(at, g_ventLast) < kRestCm ? g_ventStill + 1 : 0;
        g_ventLast = at;
        // Eight still checks (2 s) after it left its spot: the fall is over.
        if (g_ventStill < 8 || Dist(at, g_ventFrom) < 5.f) {
            if (Expired()) HostEnds(RV::Outcome::Invalid, "the vent never fell and rested");
            return;
        }
        char line[160];
        std::snprintf(line, sizeof(line), "%shost vent %.0f %.0f %.0f rest %.0f %.0f %.0f", kHead, g_ventFrom.X, g_ventFrom.Y,
                      g_ventFrom.Z, at.X, at.Y, at.Z);
        UE_LOGI("%s", line);
        DC::Say(line);
        Next(Step::Await);
        return;
    }
    case Step::Await: {
        std::string rest;
        if (DC::SeenRestOf(std::string(kHead) + "c1 vent ", &rest)) {
            float off = -1.f;
            std::sscanf(rest.c_str(), "off=%f", &off);
            HostEnds(off >= 0.f && off <= 30.f ? RV::Outcome::Pass : RV::Outcome::Fail, "client: vent " + rest);
        } else if (DC::SeenRestOf(std::string(kHead) + "c1 done ", &rest)) {
            HostEnds(RV::Outcome::Invalid, "client: " + rest);
        } else if (Expired()) {
            HostEnds(RV::Outcome::Invalid, "the client never read its vent");
        }
        return;
    }
    default:
        return;
    }
}

void ClientVentTick() {
    switch (g_step) {
    case Step::Arm:
        if (!coop::net_pump::HasAnnouncedWorldReady()) return;
        ClientSays("ready");
        Next(Step::Copy);
        return;
    case Step::Copy: {
        std::string rest;
        if (!DC::SeenRestOf(std::string(kHead) + "host vent ", &rest)) {
            if (Expired()) { ClientSays("done invalid the host never said its vent"); Next(Step::Done); }
            return;
        }
        ue_wrap::FVector from{}, to{};
        std::sscanf(rest.c_str(), "%f %f %f rest %f %f %f", &from.X, &from.Y, &from.Z, &to.X, &to.Y, &to.Z);
        // Its copy: the vent nearest where the host's stood or now rests.
        void* v = NearestVent(to, 400.f);
        if (!v) v = NearestVent(from, 50.f);
        ue_wrap::FVector at{};
        if (!v || !E::TryGetActorLocation(v, at)) { ClientSays("done invalid no copy of the vent here"); Next(Step::Done); return; }
        // The host's rest pose reaches a resting copy over the drive stream: read once its copy has left the spot, or at the
        // bound.
        if (Dist(at, from) < 5.f && !Expired()) return;
        char line[128];
        std::snprintf(line, sizeof(line), "vent off=%.1f at %.0f %.0f %.0f (static spot %s)", Dist(at, to), at.X, at.Y, at.Z,
                      Dist(at, from) < 5.f ? "kept" : "left");
        ClientSays(line);
        Next(Step::Done);
        return;
    }
    default:
        return;
    }
}

// comet: the client, its join pose seeded on open ground facing away from the base (the rig's SEED), fires the comet
// rifle once (its playerHandUse_LMB). Each peer counts the explosions begun here (a watch on explosion_C's begin play)
// and the comets alive. HOST: once the comet it holds is gone, a blast is PASS and none FAIL; the client then says how
// many blasts it was shown.
UE_FACT_FN(kRowBlast, "break_birth_drill", L"explosion_C", L"ReceiveBeginPlay", Declared);
constexpr int kTagBlast = 0x42424231;  // 'BBB1'
int  g_blasts = 0;
bool g_blastWatched = false;
bool g_cometSeen = false;
void OnBlastPost(const ue_wrap::script_gate::Call& /*c*/) { ++g_blasts; }
void WatchBlast() {
    if (!g_blastWatched) g_blastWatched = ue_wrap::script_gate::WatchName(kRowBlast, kTagBlast, nullptr, &OnBlastPost);
}
int LiveComets() {
    int n = 0;
    for (void* o : R::FindObjectsByClass(L"prop_comet_C"))
        n += o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__");
    return n;
}

void HostCometTick(coop::net::Session* s) {
    WatchBlast();
    switch (g_step) {
    case Step::Arm:
        if (!coop::host_world_settle::Settled() || !s->IsSlotWorldReady(1)) return;
        if (!DC::SeenHas(std::string(kHead) + "c1 fired")) return;
        g_blasts = 0;
        g_cometSeen = false;
        Next(Step::Await);
        return;
    case Step::Await: {
        const int comets = LiveComets();
        if (comets > 0) { g_cometSeen = true; return; }
        if (!g_cometSeen) {
            if (Expired()) HostEnds(RV::Outcome::Invalid, "no comet came to the host");
            return;
        }
        char line[128];
        std::snprintf(line, sizeof(line), "%shost comet gone blasts=%d", kHead, g_blasts);
        UE_LOGI("%s", line);
        DC::Say(line);
        Next(Step::DoorSeen);
        return;
    }
    case Step::DoorSeen: {
        std::string rest;
        if (DC::SeenRestOf(std::string(kHead) + "c1 comet ", &rest)) {
            int shown = -1;
            std::sscanf(rest.c_str(), "blasts=%d", &shown);
            char why[160];
            std::snprintf(why, sizeof(why), "the host's comet ended with %d blast(s); slot 1 was shown %d", g_blasts, shown);
            HostEnds(g_blasts >= 1 && shown >= 1 ? RV::Outcome::Pass : RV::Outcome::Fail, why);
        } else if (Expired()) {
            HostEnds(RV::Outcome::Invalid, "the client never said its blasts");
        }
        return;
    }
    default:
        return;
    }
}

void ClientCometTick() {
    WatchBlast();
    void* const me = coop::players::Registry::Get().Local();
    switch (g_step) {
    case Step::Arm:
        if (!coop::net_pump::HasAnnouncedWorldReady() || !me) return;
    {
        // The comet rifle's hand-write row is `rifle`; other spellings follow in case it moves, each given a
        // second for the hand to make its actor (the write itself takes any name).
        static const wchar_t* const kRows[] = {L"rifle", L"rifleComet", L"riflecomet", L"rifle_comet", L"cometRifle", L"cometrifle",
                                               L"comet_rifle", L"comet"};
        static int s_try = -1;
        static uint64_t s_triedMs = 0;
        const uint64_t now = ::GetTickCount64();
        void* const gun = coop::hand_item::LocalHandActor();
        if (gun && R::ClassNameOf(gun) == L"prop_rifleComet_C") {
            UE_LOGI("%sclient: the comet rifle is in the hand (row %ls)", kHead, kRows[s_try]);
            Next(Step::Aim);
            return;
        }
        if (s_try >= 0 && now - s_triedMs < 1000) return;
        if (++s_try >= static_cast<int>(sizeof(kRows) / sizeof(kRows[0]))) {
            ClientSays("done invalid no row put the comet rifle in the hand");
            Next(Step::Done);
            return;
        }
        s_triedMs = now;
        UE_LOGI("%sclient: trying the comet rifle as row %ls (write=%d)", kHead, kRows[s_try],
                coop::dev::drill_hand::TakeIntoHandNow(kRows[s_try], L"prop_rifleComet_C") ? 1 : 0);
        return;
    }
    case Step::Aim: {
        if (void* const pc = E::GetController(me)) {
            ue_wrap::FRotator r = E::GetControlRotation(pc);
            r.Pitch = -8.f;
            E::SetControlRotation(pc, r);
        }
        if (::GetTickCount64() - g_stepMs < 3000) return;
        void* const gun = coop::hand_item::LocalHandActor();
        ue_wrap::ParamFrame f(gun ? R::FindDispatchFunctionCached(R::ClassOf(gun), L"playerHandUse_LMB") : nullptr);
        const bool ran = f.valid() && (f.Set<void*>(L"player", me), true) && ue_wrap::Call(gun, f);
        UE_LOGI("%sclient: the comet rifle fired (gun=%d, ran=%d)", kHead, gun ? 1 : 0, ran ? 1 : 0);
        if (!ran) { ClientSays("done invalid the comet rifle did not fire"); Next(Step::Done); return; }
        g_blasts = 0;
        ClientSays("fired");
        Next(Step::Copy);
        return;
    }
    case Step::Copy: {
        std::string rest;
        if (!DC::SeenRestOf(std::string(kHead) + "host comet gone ", &rest)) {
            if (Expired()) { ClientSays("done invalid the host never said its comet ended"); Next(Step::Done); }
            return;
        }
        // The host's blast went out before its line: shown here once it begins, or none by the bound.
        if (g_blasts == 0 && !Expired()) return;
        char line[64];
        std::snprintf(line, sizeof(line), "comet blasts=%d", g_blasts);
        ClientSays(line);
        Next(Step::Done);
        return;
    }
    default:
        return;
    }
}

// vacuum: the host spawns a screwdriver 1.5 m before slot 1's puppet; the client takes the vacuum (prop_vacuum_C) and
// holds its RMB (playerHandUse_RMB, the tick on) aimed at it for up to 10 s, then lets go. Its pull makes slot 1 the
// screwdriver's syncer (the host parks its copy), and at the camera its putObjectInventory2 asks the host (prop_act's
// pocket). PASS when the host's screwdriver is gone, FAIL when it came within the 25 of the camera and stands, INVALID
// when the pull never brought it that near. Red: prop_act_parked_off=1 on the host.
ue_wrap::FVector g_vacFrom{};
float g_vacMin = -1.f;
int   g_vacPuts = 0;
UE_FACT_FN(kRowVacPut, "break_birth_drill", L"mainPlayer_C", L"putObjectInventory2", Declared);
constexpr int kTagVacPut = 0x42425631;  // 'BBV1'
bool g_vacPutWatched = false;
ue_wrap::script_gate::Verdict OnVacPutPre(const ue_wrap::script_gate::Call& c) {
    if (c.object && c.object == coop::players::Registry::Get().Local()) ++g_vacPuts;
    return ue_wrap::script_gate::Verdict::Run;
}
void HostVacuumTick(coop::net::Session* s) {
    switch (g_step) {
    case Step::Arm: {
        if (!coop::host_world_settle::Settled() || !s->IsSlotWorldReady(1)) return;
        if (!DC::SeenHas(std::string(kHead) + "c1 ready")) return;
        coop::RemotePlayer* rp = coop::players::Registry::Get().Puppet(1);
        void* const body = rp && rp->valid() && rp->HasPose() ? rp->GetActor() : nullptr;
        ue_wrap::FVector at{};
        ue_wrap::FRotator rot{};
        if (!body || !E::TryGetActorLocation(body, at) || !E::TryGetActorRotation(body, rot)) return;
        const float yaw = rot.Yaw * 3.14159265f / 180.f;
        g_vacFrom = ue_wrap::FVector{at.X + 150.f * std::cos(yaw), at.Y + 150.f * std::sin(yaw), at.Z - 40.f};
        void* sd = ue_wrap::item_spawn::Spawn(L"prop_screwdriver_C", g_vacFrom);
        if (!sd) { HostEnds(RV::Outcome::Invalid, "the screwdriver did not spawn"); return; }
        g_barrel.Set(sd);
        char line[128];
        std::snprintf(line, sizeof(line), "%shost prop %.0f %.0f %.0f", kHead, g_vacFrom.X, g_vacFrom.Y, g_vacFrom.Z);
        UE_LOGI("%shost: the screwdriver is eid %u", kHead, static_cast<unsigned>(EL::Registry::Get().EidForActor(sd)));
        DC::Say(line);
        Next(Step::Await);
        return;
    }
    case Step::Await: {
        std::string rest;
        if (DC::SeenRestOf(std::string(kHead) + "c1 vacuum ", &rest)) {
            ue_wrap::FVector at{};
            void* sd = g_barrel.Get();
            const bool live = sd && E::TryGetActorLocation(sd, at);
            float nearest = -1.f;
            const size_t k = rest.find("nearest the eye ");
            if (k != std::string::npos) std::sscanf(rest.c_str() + k, "nearest the eye %f", &nearest);
            char why[256];
            std::snprintf(why, sizeof(why), "client: %s | host: the screwdriver %s", rest.c_str(), live ? "stands" : "is gone");
            // Its suck-in point is the camera, within 25: a copy that never came that near was never asked for.
            HostEnds(!live ? RV::Outcome::Pass : nearest >= 0.f && nearest <= 25.f ? RV::Outcome::Fail : RV::Outcome::Invalid, why);
        } else if (DC::SeenRestOf(std::string(kHead) + "c1 done ", &rest)) {
            HostEnds(RV::Outcome::Invalid, "client: " + rest);
        } else if (Expired()) {
            HostEnds(RV::Outcome::Invalid, "the client never vacuumed");
        }
        return;
    }
    default:
        return;
    }
}

void ClientVacuumTick() {
    void* const me = coop::players::Registry::Get().Local();
    if (!g_vacPutWatched) g_vacPutWatched = ue_wrap::script_gate::WatchName(kRowVacPut, kTagVacPut, &OnVacPutPre, nullptr);
    switch (g_step) {
    case Step::Arm: {
        if (!coop::net_pump::HasAnnouncedWorldReady() || !me) return;
        static const wchar_t* const kRows[] = {L"vacuum", L"vacuumcleaner", L"vacuum_cleaner", L"vacuum1"};
        static int s_try = -1;
        static uint64_t s_triedMs = 0;
        const uint64_t now = ::GetTickCount64();
        void* const v = coop::hand_item::LocalHandActor();
        if (v && R::ClassNameOf(v) == L"prop_vacuum_C") {
            UE_LOGI("%sclient: the vacuum is in the hand (row %ls)", kHead, kRows[s_try]);
            ClientSays("ready");
            Next(Step::Copy);
            return;
        }
        if (s_try >= 0 && now - s_triedMs < 1000) return;
        if (++s_try >= static_cast<int>(sizeof(kRows) / sizeof(kRows[0]))) { ClientSays("done invalid no row put the vacuum in the hand"); Next(Step::Done); return; }
        s_triedMs = now;
        coop::dev::drill_hand::TakeIntoHandNow(kRows[s_try], L"prop_vacuum_C");
        return;
    }
    case Step::Copy: {
        std::string rest;
        if (!DC::SeenRestOf(std::string(kHead) + "host prop ", &rest)) {
            if (Expired()) { ClientSays("done invalid the host never spawned the prop"); Next(Step::Done); }
            return;
        }
        std::sscanf(rest.c_str(), "%f %f %f", &g_spot.X, &g_spot.Y, &g_spot.Z);
        const std::vector<void*> c = Near(L"prop_screwdriver_C", g_spot);
        if (c.empty()) {
            if (Expired()) { ClientSays("done invalid no copy of the screwdriver came"); Next(Step::Done); }
            return;
        }
        g_barrel.Set(c[0]);
        Next(Step::Aim);
        return;
    }
    case Step::Aim: {
        void* const pc = E::GetController(me);
        void* const sd = g_barrel.Get();
        ue_wrap::FVector eye{}, d{};
        if (pc && sd && E::TryGetActorLocation(sd, d) && E::TryGetActorLocation(me, eye)) {
            eye.Z += 60.f;
            const float dx = d.X - eye.X, dy = d.Y - eye.Y, dz = d.Z - eye.Z;
            E::SetControlRotation(pc, ue_wrap::FRotator{std::atan2(dz, std::sqrt(dx * dx + dy * dy)) * 57.29578f,
                                                        std::atan2(dy, dx) * 57.29578f, 0.f});
        }
        if (::GetTickCount64() - g_stepMs < 1500) return;
        void* const v = coop::hand_item::LocalHandActor();
        ue_wrap::ParamFrame f(v ? R::FindDispatchFunctionCached(R::ClassOf(v), L"playerHandUse_RMB") : nullptr);
        const bool ran = f.valid() && (f.Set<void*>(L"player", me), true) && ue_wrap::Call(v, f);
        UE_LOGI("%sclient: vacuum on (ran=%d)", kHead, ran ? 1 : 0);
        Next(Step::Swing);
        return;
    }
    case Step::Swing: {
        // The nearest the copy came to the eye while the vacuum ran (its suck-in point is the camera).
        if (void* const sd = g_barrel.Get()) {
            ue_wrap::FVector at{}, eye{};
            if (E::TryGetActorLocation(sd, at) && E::TryGetActorLocation(me, eye)) {
                eye.Z += 60.f;
                const float d = Dist(at, eye);
                if (g_vacMin < 0.f || d < g_vacMin) g_vacMin = d;
            }
        }
        if (::GetTickCount64() - g_stepMs < 10000 && g_barrel.Get()) return;   // its copy gone: the take came back
        void* const v = coop::hand_item::LocalHandActor();
        ue_wrap::ParamFrame f(v ? R::FindDispatchFunctionCached(R::ClassOf(v), L"playerHandRelease_RMB") : nullptr);
        if (f.valid()) { f.Set<void*>(L"player", me); ue_wrap::Call(v, f); }
        void* const sd = g_barrel.Get();
        ue_wrap::FVector at{};
        const bool live = sd && E::TryGetActorLocation(sd, at);
        char line[160];
        std::snprintf(line, sizeof(line), "vacuum its copy %s, moved %.0f cm, nearest the eye %.0f cm, inventory takes %d",
                      live ? "stands" : "is gone", live ? Dist(at, g_spot) : -1.f, g_vacMin, g_vacPuts);
        ClientSays(line);
        Next(Step::Done);
        return;
    }
    default:
        return;
    }
}

}  // namespace coop::dev::break_birth_drill::detail
