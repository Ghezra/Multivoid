// coop/dev/entity_probe_29.cpp -- the entity probe's skull ritual arm (coop/world/skullzone_sync).

#include "entity_probe_detail.h"   // co-located private header
#include "coop/props/remote_prop.h"
#include "coop/player/remote_player.h"
#include "coop/player/puppet_drive.h"
#include "coop/dev/drill_chat.h"
#include "coop/config/config.h"
#include "coop/element/registry.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "ue_wrap/actors/church.h"
#include "ue_wrap/actors/item_spawn.h"
#include "ue_wrap/actors/prop.h"
#include "ue_wrap/actors/skullzone.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/engine/engine.h"

#include <cmath>
#include <cstdlib>

#include <windows.h>
#include <cstdint>
#include <string>

namespace coop::dev::entity_probe::detail {

namespace E = ue_wrap::engine;
namespace R = ue_wrap::reflection;

// VOTVCOOP_ENTITY_PROBE=skullzone: the skull ritual is the host's. HOST, 50 s on with slot 1 in: seven prop_sskull spawned
// on a 60 cm circle at the zone, which its gatherSkulls finds within 20 s. Every peer every 2 s logs its
// zone's active flag, for 120 s; the host's done line ends it. The red arm is VOTVCOOP_SKULLZONE_OFF=1.
namespace {
void* SphereOf(void* zone) {
    const int32_t off = zone ? R::FindPropertyOffset(R::ClassOf(zone), L"sphere") : -1;
    void* const s = off >= 0 ? *reinterpret_cast<void* const*>(static_cast<const char*>(zone) + off) : nullptr;
    return s && R::IsLive(s) ? s : nullptr;
}
}  // namespace

bool SkullzoneMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "skullzone";
    return v;
}

void SkullzoneStep(coop::net::Session& session, bool host, uint64_t t) {
    auto& reg = coop::players::Registry::Get();
    if (!reg.Local()) return;
    const int slot = host ? 0 : reg.LocalPeerId();
    const char* const who = host ? "host" : (slot == 1 ? "c1" : "c2");
    static uint64_t s_spawnedAt = 0;
    static uint64_t s_nextLog = 0;
    void* const zone = ue_wrap::skullzone::Find();
    if (host && !s_spawnedAt && t >= 50000u && session.IsSlotWorldReady(1)) {
        ue_wrap::FVector at{};
        void* const sphere = SphereOf(zone);
        if (!zone || !(sphere ? E::TryGetComponentLocation(sphere, at) : E::TryGetActorLocation(zone, at))) {
            UE_LOGI("[SKULLD] host: no skullzone in this world");
            s_spawnedAt = t;
            return;
        }
        // gatherSkulls wants exactly seven in its sphere: the rig save has one there already (measured: 8 never activated).
        int have = 0;
        for (void* o : R::FindObjectsByClass(L"prop_sskull_C")) {
            ue_wrap::FVector q{};
            if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
            const float dx = q.X - at.X, dy = q.Y - at.Y, dz = q.Z - at.Z;
            have += dx * dx + dy * dy + dz * dz <= 400.f * 400.f ? 1 : 0;
        }
        int n = 0;
        for (int i = 0; i < 7 - have; ++i) {
            const float a = 6.2831853f * static_cast<float>(i) / 7.f;
            const ue_wrap::FVector p{at.X + 30.f * std::cos(a), at.Y + 30.f * std::sin(a), at.Z + 10.f};
            n += ue_wrap::item_spawn::Spawn(L"prop_sskull_C", p) ? 1 : 0;
        }
        s_spawnedAt = t;
        UE_LOGI("[SKULLD] host: %d skulls spawned at the zone (%.0f,%.0f,%.0f), %d there already", n, at.X, at.Y, at.Z, have);
    }
    // The laser props' parts (their scripts do not show their child actors): each one's own subobjects by class, and
    // the laserEmitter_C actors the world holds before and after the spawn.
    static bool s_lasers = false;
    if (host && !s_lasers && t >= 52000u) {
        s_lasers = true;
        const auto emitters = [] {
            int n = 0;
            for (void* o : R::FindObjectsByClass(L"laserEmitter_C")) n += o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__");
            return n;
        };
        void* const me = reg.Local();
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        for (const wchar_t* cls : {L"prop_lasertest_C", L"prop_lasertest_superLaser_C", L"prop_lasertest_superLaser_safe_C"}) {
            const int before = emitters();
            void* const a = ue_wrap::item_spawn::Spawn(cls, ue_wrap::FVector{at.X + 300.f, at.Y, at.Z + 100.f});
            std::wstring parts;
            if (a)
                for (const R::ObjectRef& o : R::ChildObjectsOf(a)) parts += o.className + L":" + o.name + L" ";
            UE_LOGI("[SKULLD] laser %ls spawned=%d emitters %d->%d parts: %ls", cls, a ? 1 : 0, before, emitters(), parts.c_str());
        }
    }
    // The angry church (coop/world/church_state_sync): the host's set angry with 3 harvests at 56 s, as its herb roll
    // would; every peer reads its own at 70 s and 110 s .
    static bool s_church = false;
    if (host && !s_church && t >= 56000u) {
        s_church = true;
        void* const ch = ue_wrap::church::Find();
        UE_LOGI("[SKULLD] host: church %s", ch && ue_wrap::church::WriteAndShow(ch, true, 3) ? "set angry, 3 harvests" : "NOT set");
    }
    // The Wolfgang nest (wolfgangEggs_C): a shared prop element or not, read on every peer at 80 s .
    static bool s_nest = false;
    if (host && !s_nest && t >= 58000u) {
        s_nest = true;
        void* const me = reg.Local();
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        void* const n = ue_wrap::item_spawn::Spawn(L"wolfgangEggs_C", ue_wrap::FVector{at.X - 300.f, at.Y, at.Z + 50.f});
        UE_LOGI("[SKULLD] host: nest spawned=%d", n ? 1 : 0);
    }
    static bool s_nestSaid = false;
    if (!s_nestSaid && t >= 80000u) {
        s_nestSaid = true;
        int live = 0;
        std::wstring eids;
        for (void* o : R::FindObjectsByClass(L"wolfgangEggs_C")) {
            if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__")) continue;
            ++live;
            eids += std::to_wstring(coop::element::Registry::Get().EidForActor(o)) + L"/" +
                    ue_wrap::prop::GetInteractableKeyString(o) + L" ";
        }
        UE_LOGI("[SKULLD] %s nest live=%d eid/key: %ls", who, live, eids.c_str());
    }
    static int s_churchSaid = 0;
    if ((s_churchSaid == 0 && t >= 70000u) || (s_churchSaid == 1 && t >= 110000u)) {
        ++s_churchSaid;
        bool angry = false;
        int32_t harvests = -1;
        const bool read = ue_wrap::church::Read(ue_wrap::church::Find(), angry, harvests);
        UE_LOGI("[SKULLD] %s church read=%d angry=%d harvests=%d", who, read ? 1 : 0, angry ? 1 : 0, static_cast<int>(harvests));
    }
    if (t >= 60000u && t >= s_nextLog && t < 200000u) {
        s_nextLog = t + 2000u;
        ue_wrap::FVector c{};
        void* const sphere = SphereOf(zone);
        int nearN = 0, simN = 0;
        if (sphere && E::TryGetComponentLocation(sphere, c))
            for (void* o : R::FindObjectsByClass(L"prop_sskull_C")) {
                ue_wrap::FVector q{};
                if (!o || !R::IsLive(o) || !E::TryGetActorLocation(o, q)) continue;
                const float dx = q.X - c.X, dy = q.Y - c.Y, dz = q.Z - c.Z;
                if (dx * dx + dy * dy + dz * dz > 400.f * 400.f) continue;
                ++nearN;
                void* const mesh = ue_wrap::prop::GetStaticMesh(o);
                simN += mesh && E::IsComponentSimulatingPhysics(mesh) ? 1 : 0;
            }
        UE_LOGI("[SKULLD] %s active=%d zone=%d skulls near=%d sim=%d t=%llu", who,
                zone && ue_wrap::skullzone::IsActive(zone) ? 1 : 0, zone ? 1 : 0, nearN, simN, static_cast<unsigned long long>(t));
    }
    if (host && s_spawnedAt && t >= s_spawnedAt + 120000u) {
        static bool s_done = false;
        if (!s_done) {
            s_done = true;
            UE_LOGI("[ENTITY] done");
        }
    }
}

// VOTVCOOP_ENTITY_PROBE=nestfeed: a client's feed of Wolfgang's egg pile is the host's (coop/creatures/nest_feed). HOST,
// 50 s on with slot 1 in: a nest (eggyWolfgang_C) beside slot 1's puppet, the cave spawner's own cencipede (which mints
// the pile beside a standing nest) and a croissant beside slot 1, then `nestfeed pile <eid>` and `nestfeed food <eid>`.
// SLOT 1: the croissant into its hand, and 3 s later its copy of the pile's playerUsedOn. Every peer at 75 s logs
// the pile's copy, the nest's `a` (the host's), and whether slot 1 still holds food. The red arm is
// VOTVCOOP_NESTFEED_OFF=1.
namespace {
float NestA(void* pile) {
    const int32_t off = pile ? R::FindPropertyOffset(R::ClassOf(pile), L"eggermaster") : -1;
    void* const nest = off >= 0 ? *reinterpret_cast<void* const*>(static_cast<const char*>(pile) + off) : nullptr;
    const int32_t aoff = nest && R::IsLive(nest) ? R::FindPropertyOffset(R::ClassOf(nest), L"a") : -1;
    return aoff >= 0 ? *reinterpret_cast<const float*>(static_cast<const char*>(nest) + aoff) : -9999.f;
}
// The live `cls` nearest `to`: the pile the nest beside slot 1 laid, not the world's first (a far one the host refuses).
void* NearestLiveOf(const wchar_t* cls, void* to) {
    ue_wrap::FVector at{};
    if (!to || !E::TryGetActorLocation(to, at)) return nullptr;
    void* best = nullptr;
    float bestD = 0.f;
    for (void* o : R::FindObjectsByClass(cls)) {
        ue_wrap::FVector v{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, v)) continue;
        const float d = (v.X - at.X) * (v.X - at.X) + (v.Y - at.Y) * (v.Y - at.Y) + (v.Z - at.Z) * (v.Z - at.Z);
        if (!best || d < bestD) { best = o; bestD = d; }
    }
    return best;
}
void* FirstLiveOf(const wchar_t* cls) {
    for (void* o : R::FindObjectsByClass(cls))
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) return o;
    return nullptr;
}
}  // namespace

bool NestFeedMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "nestfeed";
    return v;
}

void NestFeedStep(coop::net::Session& session, bool host, uint64_t t) {
    namespace chat = coop::dev::drill_chat;
    auto& reg = coop::players::Registry::Get();
    void* const me = reg.Local();
    if (!me) return;
    const int slot = host ? 0 : reg.LocalPeerId();
    const char* const who = host ? "host" : (slot == 1 ? "c1" : "c2");
    static bool s_set = false;
    if (host && !s_set && t >= 50000u && session.IsSlotWorldReady(1)) {
        s_set = true;
        void* const p1 = coop::puppet_drive::Puppet(1).GetActor();
        ue_wrap::FVector a{};
        if (!p1 || !E::TryGetActorLocation(p1, a)) return;
        void* const nest = ue_wrap::item_spawn::Spawn(L"eggyWolfgang_C", ue_wrap::FVector{a.X + 250.f, a.Y, a.Z});
        void* const sp = FirstLiveOf(L"antibreatherSPawner_C");
        bool ran = false;
        if (sp) {
            ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(sp), L"cencipede"));
            ran = f.valid() && ue_wrap::Call(sp, f);
        }
        void* const food = ue_wrap::item_spawn::Spawn(L"prop_food_croissant_C", ue_wrap::FVector{a.X + 80.f, a.Y, a.Z + 30.f});
        UE_LOGI("[NESTD] host: nest %d, spawner %d cencipede %d, croissant %d", nest ? 1 : 0, sp ? 1 : 0, ran ? 1 : 0,
                food ? 1 : 0);
    }
    // The ids are minted a tick or two after the births: named 5 s on.
    static bool s_named = false;
    if (host && s_set && !s_named && t >= 55000u) {
        s_named = true;
        void* const pile = NearestLiveOf(L"wolfgangEggs_C", coop::puppet_drive::Puppet(1).GetActor());
        void* const food = FirstLiveOf(L"prop_food_croissant_C");
        const uint32_t pe = pile ? static_cast<uint32_t>(coop::element::Registry::Get().EidForActor(pile)) : 0;
        UE_LOGI("[NESTD] host: pile eid %u a=%.1f", pe, NestA(pile));
        // The nest lays its pile far off, where the game's clip check sends a player who stands there to the backrooms;
        // the host's pile is brought beside slot 1, since the host's reach check measures the host's copy.
        void* const p1 = coop::puppet_drive::Puppet(1).GetActor();
        ue_wrap::FVector a{};
        const bool brought = pile && p1 && E::TryGetActorLocation(p1, a) &&
                             E::TeleportTo(pile, ue_wrap::FVector{a.X - 200.f, a.Y, a.Z}, ue_wrap::FRotator{});  // the side away from the croissant
        UE_LOGI("[NESTD] host: the pile brought beside slot 1 (%d)", brought ? 1 : 0);
        chat::Say("nestfeed pile " + std::to_string(pe));
        chat::Say("nestfeed food " + std::to_string(food ? coop::element::Registry::Get().EidForActor(food) : 0));
    }
    if (slot == 1) {
        static uint64_t s_heldAt = 0;
        static bool s_fed = false;
        std::string rest;
        if (!s_heldAt && chat::SeenRestOf("nestfeed food ", &rest)) {
            void* const food = coop::remote_prop::ResolveLiveActorByEid(static_cast<uint32_t>(std::strtoul(rest.c_str(), nullptr, 10)));
            const bool ok = food && coop::dev::drive_drill_verbs::Hold(me, food);
            s_heldAt = ::GetTickCount64();
            UE_LOGI("[NESTD] c1: the croissant %s (%d)", food ? "asked into the hand" : "NOT found", ok ? 1 : 0);
        }
        void* const myPile = NearestLiveOf(L"wolfgangEggs_C", me);
        if (s_heldAt && !s_fed && ::GetTickCount64() >= s_heldAt + 3000 && myPile) {
            s_fed = true;
            void* const pile = myPile;
            bool called = false;
            if (pile) {
                ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(pile), L"playerUsedOn"));
                called = f.valid() && f.Set<void*>(L"player", me) && ue_wrap::Call(pile, f);
            }
            UE_LOGI("[NESTD] c1: fed its copy of the pile (pile %d, call %d)", pile ? 1 : 0, called ? 1 : 0);
        }
    }
    static bool s_said = false;
    if (!s_said && t >= 80000u) {
        s_said = true;
        void* const pile = FirstLiveOf(L"wolfgangEggs_C");
        void* held = nullptr;
        std::wstring name;
        const int32_t off = R::FindPropertyOffset(R::ClassOf(me), L"holding_actor");
        if (off >= 0) held = *reinterpret_cast<void* const*>(static_cast<const char*>(me) + off);
        if (held && R::IsLive(held)) name = R::ClassNameOf(held);
        UE_LOGI("[NESTD] %s pile=%d a=%.1f holds=%ls", who, pile ? 1 : 0, NestA(pile), name.empty() ? L"nothing" : name.c_str());
    }
    if (host && s_set && t >= 90000u) {
        static bool s_done = false;
        if (!s_done) {
            s_done = true;
            UE_LOGI("[ENTITY] done");
        }
    }
}

// VOTVCOOP_ENTITY_PROBE=snowroll: a rolling snowball's growth on every copy. Its own hit grows it (setActorScale3D on a
// fast enough roll on snow); a parked client copy meets no hit. HOST, 50 s on with slot 1 in: a prop_snowballRoll_C
// beside slot 1's puppet, grown to scale 2 three seconds later and its hit event run, as its own roll would. Every peer every 3 s from 55 s to 95 s logs the
// snowball's place and scale.
bool SnowRollMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "snowroll";
    return v;
}

void SnowRollStep(coop::net::Session& session, bool host, uint64_t t) {
    auto& reg = coop::players::Registry::Get();
    if (!reg.Local()) return;
    const int slot = host ? 0 : reg.LocalPeerId();
    const char* const who = host ? "host" : (slot == 1 ? "c1" : "c2");
    static void* s_ball = nullptr;
    static uint64_t s_at = 0;
    if (host && !s_at && t >= 50000u && session.IsSlotWorldReady(1)) {
        void* const p1 = coop::puppet_drive::Puppet(1).GetActor();
        ue_wrap::FVector a{};
        if (!p1 || !E::TryGetActorLocation(p1, a)) return;
        s_ball = ue_wrap::item_spawn::Spawn(L"prop_snowballRoll_C", ue_wrap::FVector{a.X + 200.f, a.Y, a.Z + 20.f});
        s_at = t;
        UE_LOGI("[SNOWD] host: snowball spawned=%d", s_ball ? 1 : 0);
    }
    static bool s_grown = false;
    if (host && s_ball && !s_grown && R::IsLive(s_ball) && t >= s_at + 3000u) {
        s_grown = true;
        // Its growth as its hit would set it, then that hit run (an empty one, which leaves the size alone).
        E::SetActorScale3D(s_ball, ue_wrap::FVector{2.f, 2.f, 2.f});
        void* const fn = R::FindFunction(R::ClassOf(s_ball),
            L"BndEvt__prop_snowballRoll_StaticMesh_K2Node_ComponentBoundEvent_0_ComponentHitSignature__DelegateSignature");
        ue_wrap::ParamFrame frame(fn);
        const bool ran = fn && R::CallFunction(s_ball, fn, frame.data());
        UE_LOGI("[SNOWD] host: snowball grown to 2, its hit run=%d", ran ? 1 : 0);
    }
    static uint64_t s_next = 40000;
    if (t >= s_next && t < 120000u) {
        s_next = t + 3000u;
        void* const ball = FirstLiveOf(L"prop_snowballRoll_C");
        ue_wrap::FVector at{};
        const ue_wrap::FVector sc = ball ? E::GetActorScale3D(ball) : ue_wrap::FVector{0.f, 0.f, 0.f};
        if (ball) E::TryGetActorLocation(ball, at);
        UE_LOGI("[SNOWD] %s ball=%d at %.0f %.0f %.0f scale %.3f t=%llu", who, ball ? 1 : 0, at.X, at.Y, at.Z, sc.X,
                static_cast<unsigned long long>(t));
    }
    if (host && s_at && t >= 110000u) {
        static bool s_done = false;
        if (!s_done) {
            s_done = true;
            UE_LOGI("[ENTITY] done");
        }
    }
}

}  // namespace coop::dev::entity_probe::detail
