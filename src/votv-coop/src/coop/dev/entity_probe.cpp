// coop/dev/entity_probe.cpp -- [dev] the wiki's extraterrestrials on every peer (VOTVCOOP_ENTITY_PROBE=1 on every
// peer). HOST: from 35 s, every 20 s the next class of the list is loaded and spawned 30 m before its player, and
// destroyed 12 s on (`[ENTITY] host: spawn`, `destroy`). Every peer, each 4 s (`[ENTITY]`): its live count of each
// class of the list that has one, so a class the host spawned and a client never counted, or kept, is seen.
// VOTVCOOP_ENTITY_PROBE=real: the game's own spawns instead -- 35 s the super fog as its event spawns it (its own
// spawnUfo mints the Thunder Wisp), 75 s the signal screen's spawn_trifo (the TriFO).

#include "coop/interactables/atv_spawn_ask.h"
#include "coop/dev/entity_probe.h"

#include "coop/config/config.h"
#include "coop/element/element.h"
#include "coop/element/registry.h"
#include "atv_seat.h"
#include "coop/dev/director/aim_fan.h"
#include "coop/dev/director/aimed_grab.h"
#include "coop/props/prop_drive_stream.h"
#include "coop/interactables/atv_sync.h"
#include "coop/interactables/interactable_sync.h"
#include "coop/dev/director/director.h"
#include "drive_drill_verbs.h"
#include "coop/dev/drill_hand.h"
#include "ue_wrap/actors/miner.h"
#include "ue_wrap/devices/power_control.h"
#include "coop/dev/event_trigger.h"
#include "coop/player/hand_item.h"
#include "coop/interactables/grime_judge.h"
#include "coop/config/config_registry.h"
#include "coop/player/skin_registry.h"
#include "coop/session/player_handshake.h"
#include "coop/props/bucket_pour.h"
#include "coop/props/bucket_sync.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"
#include "coop/props/photo_sync.h"
#include "coop/session/teleport_client.h"
#include "coop/world/world_actor_sync.h"
#include "harness/screenshot.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/class_resolve.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/types.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_attach.h"
#include "ue_wrap/engine/hit_result.h"
#include "coop/props/wire_sync.h"
#include "coop/props/joint_sync.h"
#include "coop/props/arir_gun_sync.h"
#include "ue_wrap/core/sdk_profile_names.h"
#include "ue_wrap/engine/engine_mainplayer.h"
#include "ue_wrap/engine/engine_physics.h"
#include "ue_wrap/engine/engine_component.h"
#include "ue_wrap/actors/bucket.h"
#include "ue_wrap/actors/vitals.h"
#include "ue_wrap/actors/paper_canvas.h"
#include "ue_wrap/actors/prop_use.h"
#include "ue_wrap/devices/serverbox.h"
#include "ue_wrap/actors/prop_fire.h"
#include "ue_wrap/engine/engine_physics.h"
#include "ue_wrap/actors/ground_hose.h"
#include "ue_wrap/core/asset_load.h"
#include "ue_wrap/devices/appliance.h"
#include "ue_wrap/devices/atv.h"
#include "ue_wrap/devices/cremator.h"
#include "ue_wrap/devices/laptop.h"
#include "ue_wrap/devices/security_camera.h"
#include "ue_wrap/core/fname_utils.h"
#include "ue_wrap/core/trace.h"
#include "ue_wrap/core/object_path.h"
#include "ue_wrap/core/ftext_utils.h"
#include "ue_wrap/core/field_io.h"
#include "ue_wrap/core/script_fingerprint.h"
#include "ue_wrap/actors/floppy_disc.h"
#include "ue_wrap/core/field_io.h"
#include "ue_wrap/devices/window_canvas.h"
#include "coop/interactables/window_stroke_sync.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/facts/function_row.h"
#include "coop/dev/spawn_npc.h"
#include "ue_wrap/actors/save_record.h"
#include "ue_wrap/actors/photo_store.h"
#include "ue_wrap/devices/grime.h"
#include "ue_wrap/actors/prop.h"
#include "ue_wrap/actors/swinger.h"
#include "ue_wrap/actors/spawner_stamp.h"
#include "ue_wrap/engine/data_table.h"
#include "ue_wrap/engine/engine_pawn.h"
#include "ue_wrap/world/world_instances.h"
#include "ue_wrap/world/whiteboard.h"
#include "coop/world/whiteboard_sync.h"
#include "coop/props/craft_sync.h"
#include "coop/props/detector_sync.h"
#include "coop/props/flame_sync.h"
#include "coop/props/gun_sync.h"
#include "coop/world/explosion_sync.h"
#include "coop/voice/repeater_voice.h"
#include "coop/dev/nail_act.h"
#include "coop/world/dig_sync.h"
#include "ue_wrap/world/economy.h"
#include "ue_wrap/world/world_singleton.h"
#include "coop/world/event_fire_sync.h"

#include <windows.h>

#include <cmath>
#include <cstdint>
#include <algorithm>
#include <cstdio>
#include <atomic>
#include <cstring>
#include <cwchar>
#include <functional>
#include <map>
#include <memory>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace coop::dev::entity_probe {
namespace {

namespace R = ue_wrap::reflection;
namespace E = ue_wrap::engine;
namespace CR = ue_wrap::class_resolve;

constexpr const wchar_t* kClasses[] = {
    L"npc_ariral_pigBeater_C", L"npc_ariral_shooter_C", L"arirSlapper_C",  L"npc_arirFollower_C", L"antibreather_C",
    L"antibreather_angry_C",   L"tentacleBall_C",       L"kavotia_C",      L"igetis_C",           L"fossilhound_C",
    L"grayTest_C",             L"grayboar_C",           L"grayboar_overcharged_C", L"firetank_C",  L"geomOcta_C",
    L"theEvil_C",              L"ufo_ballfo_C",         L"ufo_boofo_C",    L"ufo_joel_C",         L"ufo_pillfo_C",
    L"ufo_trifo_C",            L"jellyfish_C",          L"HoelUfo_C",      L"soltomiaCleaning_C", L"piramid2_C",
};
constexpr size_t kCount = sizeof(kClasses) / sizeof(kClasses[0]);

constexpr const wchar_t* kAnom[] = {
    L"badSun_C",       L"hexpillar_C",       L"prop_hexpillar_C", L"log_C",             L"npc_goreSlither_C",
    L"theBody_C",      L"prop_wMannequin_C", L"prop_mannequin_C", L"prop_impostor_C",   L"npc_funguy_C",
    L"prop_duende_C",  L"tomtenisse_C",      L"eyer_C",           L"puddle_C",
    L"figura_C",       L"gost_C",            L"skerfuroWalk_C",   L"teleBooth_C",
    L"walkingTree_C",  L"goat_C",            L"centipedeHead_C",  L"npc_zombie_C",      L"npc_zombie_deer_C",
};
constexpr const wchar_t* kParts[] = {L"comp_emf_C", L"comp_photographic_C", L"comp_paranormal_C"};

bool Armed() {
    static const bool v = !coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE").empty();
    return v;
}

// VOTVCOOP_ENTITY_PROBE=anom: the wiki's Anomalous list instead. Every peer, each 10 s from 30 s (`[ANOM]`): each
// class's count and points (10 m), and the classes owning an EMF, photographic or paranormal part; the host spawns
// and destroys the list's classes as above, but not the Killer Birch nor the Red Void Orb (a raw birch_C or
// npc_orborb_C ends the game, wanting its spawner's stamp). Every peer, at 45 s: the wanderers' own rolls (the log's
// and the sheet ghost's Teleport, the booth's Timer, William's lookPlace), the gamemode's tickerBody and tickerFunguy
// and the Mimic's gen, many times, as each machine's own timers would.
bool Anom() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "anom";
    return v;
}
const wchar_t* const* List() { return Anom() ? kAnom : kClasses; }
size_t ListCount() { return Anom() ? sizeof(kAnom) / sizeof(kAnom[0]) : sizeof(kClasses) / sizeof(kClasses[0]); }

// VOTVCOOP_ENTITY_PROBE=four: the basalt pillars, Wolfgang, the Nisse and the Killer Birch on the game's own paths.
// HOST 40 s: slot 1 beside the basalt stone; CLIENT slot 1, 55 s: its own digUp of it. HOST 70 s: the pillar's `a` at
// 0.95, so its own tick spreads it; 80 s: the cave spawner's cencipede; CLIENT slot 1, 90 s: its own. HOST 100 s: a
// Christmas tree and a Nisse beside it; CLIENT slot 1, 115 s: its tree's night marked and its woken. HOST 130 s: a
// birch, stamped as its spawner does, 25 m behind the host, angry and looked away from, and slot 1 moved into it.
// Every peer, each 10 s to 300 s (`[FOUR]`): each class's count and how many are mirrors.

// VOTVCOOP_ENTITY_PROBE=lamps: a store prop's own on switch. HOST 40 s: a desk lamp, a floor lamp, a beacon, a spotlight
// head, a hot plate (powered, so its heat runs while it is on) and a tripod spotlight (its head's switch), 1.2 m apart
// and 2.5 m before the host. CLIENT slot 1, 60 s: each one's switch on its copy (its right-click, else its radial action
// 4; the plate's is action 8). HOST 80 s: each one's switch on the host's, but the plate's level is stepped (action 5)
// and its switch left on, as a slot that joins after finds it. Every peer, each 5 s to 110 s (`[LAMPS]`): each one's
// switch, and the plate's `powered` and level.
bool Lamps() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "lamps";
    return v;
}

void* First(const wchar_t* cls);

constexpr const wchar_t* kLamps[] = {L"prop_deskLamp_C", L"prop_floorlamp_C", L"prop_beacon_C", L"prop_spotlightHead_C",
                                     L"prop_cookingPad_C", L"prop_spotlight_C"};

// The switched actor of a drill row: the tripod spotlight's is its head, a child actor (its `lighhead`).
void* Target(const wchar_t* c) {
    void* const a = First(c);
    if (!a || std::wcscmp(c, L"prop_spotlight_C") != 0) return a;
    static R::InstanceOffset s_head(L"lighhead");
    const int32_t off = s_head.Of(a);
    void* const h = off >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(a) + off) : nullptr;
    return h && R::IsLive(h) ? h : nullptr;
}

int BoolOf(void* a, const wchar_t* name) {
    int32_t off = -1;
    uint8_t mask = 0;
    if (!a || !R::FindBoolProperty(R::ClassOf(a), name, off, mask)) return -1;
    return (static_cast<const uint8_t*>(a)[off] & mask) ? 1 : 0;
}
int LevelOfPad() {
    void* const a = First(L"prop_cookingPad_C");
    static R::InstanceOffset s_power(L"power");
    const int32_t off = a ? s_power.Of(a) : -1;
    return off >= 0 ? *reinterpret_cast<const int32_t*>(static_cast<const char*>(a) + off) : -1;
}
int ActiveOf(void* a) {
    const int v = BoolOf(a, L"active");
    return v >= 0 ? v : BoolOf(a, L"isActive");
}

// The switch a player presses: the right-click where the prop has one, else its radial action 4.
bool Press(void* a, void* me, uint8_t action = 0) {
    void* f = action ? nullptr : R::FindDispatchFunction(R::ClassOf(a), L"playerHandUse_RMB", nullptr);
    if (!f) {
        ue_wrap::ParamFrame pf(R::FindDispatchFunction(R::ClassOf(a), L"actionOptionIndex", nullptr));
        if (!pf.valid()) return false;
        pf.Set<void*>(L"player", me);
        const uint8_t act = action ? action : 4;
        pf.Set(L"action", act);
        return ue_wrap::Call(a, pf);
    }
    ue_wrap::ParamFrame pf(f);
    if (!pf.valid()) return false;
    pf.Set<void*>(L"player", me);
    return ue_wrap::Call(a, pf);
}

void LampsStep(bool host, uint64_t t) {
    static int s_step = 0;
    void* const me = coop::players::Registry::Get().Local();
    ue_wrap::FVector at{};
    ue_wrap::FRotator rot{};
    if (me) {
        E::TryGetActorLocation(me, at);
        E::TryGetActorRotation(me, rot);
    }
    const float yaw = rot.Yaw * 0.0174532925f;
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        int k = 0;
        for (const wchar_t* c : kLamps) {
            const CR::Resolved rc = CR::ResolveClass(c, CR::AnyFamily(), CR::Load::Immediate);
            const float side = (static_cast<float>(k++) - 2.f) * 120.f;
            const ue_wrap::FVector to{at.X + 250.f * std::cos(yaw) - side * std::sin(yaw),
                                      at.Y + 250.f * std::sin(yaw) + side * std::cos(yaw), at.Z};
            void* const a = rc.cls ? E::SpawnActor(rc.cls, to) : nullptr;
            int32_t off = -1;
            uint8_t mask = 0;
            if (a && std::wcscmp(c, L"prop_cookingPad_C") == 0 && R::FindBoolProperty(R::ClassOf(a), L"powered", off, mask)) {
                static_cast<uint8_t*>(a)[off] |= mask;  // as a plugged cord leaves it
                void* const upd = R::FindDispatchFunction(R::ClassOf(a), L"upd", nullptr);
                if (upd) R::CallFunction(a, upd, nullptr);
            }
            UE_LOGI("[LAMPS] host: %ls spawned=%d", c, a ? 1 : 0);
        }
    }
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    if ((slot1 && s_step == 0 && t >= 60000u) || (host && s_step == 1 && t >= 80000u)) {
        s_step = host ? 2 : 1;
        for (const wchar_t* c : kLamps) {
            const bool pad = std::wcscmp(c, L"prop_cookingPad_C") == 0;  // its switch is action 8; the host steps its level (5)
            void* const a = Target(c);
            const int before = ActiveOf(a);
            const bool ran = a && Press(a, me, pad ? (host ? 5 : 8) : 0);
            UE_LOGI("[LAMPS] %s pressed %ls: ran=%d active %d -> %d", host ? "host" : "client", c, ran ? 1 : 0, before,
                    ActiveOf(a));
        }
    }
    static uint64_t s_next = 0;
    if (t < 30000u || t > 110000u || t < s_next) return;
    s_next = t + 5000u;
    std::wstring line;
    for (const wchar_t* c : kLamps) line += std::wstring(c) + L"=" + std::to_wstring(ActiveOf(Target(c))) + L" ";
    UE_LOGI("[LAMPS] %s t=%llu: (active, -1 none) %ls pad_powered=%d pad_level=%d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), line.c_str(), BoolOf(First(L"prop_cookingPad_C"), L"powered"), LevelOfPad());
    if (t >= 105000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=churn: the smoke detector and the butter churn. HOST 40 s: one of each 2.5 m before the host;
// 45 s: the churn given 2 of milk (a full carton's 100 takes some 170 cranks) and the detector's alarm on, as its check
// finds a fire. CLIENT slot 1, 60 s: its copy's silence (action 5); 62 s to 67 s: ten cranks (action 4); 70 s: its
// copy's own alarm on, which the host refuses. HOST 80 s: the alarm on again (`[CHURN] host: the alarm on again`), so
// a slot that joins after finds it on, and the churn's butter. CLIENT slot 1, 150 s: the take (action 7). Every peer,
// each 5 s to 200 s (`[CHURN]`): the alarm's `isActive`, the churn's `speed`, `milkPercent` and `hasButter`.
bool ChurnMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "churn";
    return v;
}

bool Alarm(void* a, bool on) {
    ue_wrap::ParamFrame pf(a ? R::FindDispatchFunction(R::ClassOf(a), L"alarm", nullptr) : nullptr);
    if (!pf.valid()) return false;
    pf.Set<bool>(L"activate", on);
    return ue_wrap::Call(a, pf);
}

float FloatOf(void* a, const wchar_t* name) {
    R::InstanceOffset o(name);
    const int32_t off = a ? o.Of(a) : -1;
    return off >= 0 ? *reinterpret_cast<const float*>(static_cast<const char*>(a) + off) : -1.f;
}

void ChurnStep(bool host, uint64_t t) {
    static int s_step = 0;
    static uint64_t s_nextCrank = 0;
    static int s_cranks = 0;
    void* const me = coop::players::Registry::Get().Local();
    void* const det = First(L"prop_smokeDetec_C");
    void* const churn = First(L"prop_butterchurn_C");
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        ue_wrap::FRotator rot{};
        if (me) {
            E::TryGetActorLocation(me, at);
            E::TryGetActorRotation(me, rot);
        }
        const float yaw = rot.Yaw * 0.0174532925f;
        int k = 0;
        for (const wchar_t* c : {L"prop_smokeDetec_C", L"prop_butterchurn_C"}) {
            const CR::Resolved rc = CR::ResolveClass(c, CR::AnyFamily(), CR::Load::Immediate);
            const float side = (static_cast<float>(k++) - 0.5f) * 150.f;
            const ue_wrap::FVector to{at.X + 250.f * std::cos(yaw) - side * std::sin(yaw),
                                      at.Y + 250.f * std::sin(yaw) + side * std::cos(yaw), at.Z};
            void* const a = rc.cls ? E::SpawnActor(rc.cls, to) : nullptr;
            UE_LOGI("[CHURN] host: %ls spawned=%d", c, a ? 1 : 0);
        }
    }
    if (host && s_step == 1 && t >= 45000u) {
        s_step = 2;
        R::InstanceOffset o(L"milkPercent");  // the spawn is listed by the next frame, not its own
        const int32_t off = churn ? o.Of(churn) : -1;
        if (off >= 0) *reinterpret_cast<float*>(static_cast<char*>(churn) + off) = 2.f;
        UE_LOGI("[CHURN] host: the alarm on (ran=%d)", Alarm(det, true) ? 1 : 0);
    }
    if (host && s_step == 2 && t >= 80000u) {
        s_step = 3;
        UE_LOGI("[CHURN] host: the alarm on again (ran=%d)", Alarm(det, true) ? 1 : 0);
    }
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    if (slot1 && s_step == 0 && t >= 60000u && det) {
        s_step = 1;
        UE_LOGI("[CHURN] client: silenced its alarm copy (ran=%d)", det && Press(det, me, 5) ? 1 : 0);
        s_nextCrank = t + 2000u;
    }
    if (slot1 && s_step == 1 && churn && t >= s_nextCrank) {
        s_nextCrank = t + 500u;
        const bool ran = Press(churn, me, 4);
        UE_LOGI("[CHURN] client: crank %d (ran=%d)", ++s_cranks, ran ? 1 : 0);
        if (s_cranks >= 10) s_step = 2;
    }
    if (slot1 && s_step == 2 && t >= 70000u) {
        s_step = 3;
        UE_LOGI("[CHURN] client: its alarm copy's own on (ran=%d)", Alarm(det, true) ? 1 : 0);
    }
    if (slot1 && s_step == 3 && t >= 150000u) {
        s_step = 4;
        UE_LOGI("[CHURN] client: took the butter (ran=%d)", churn && Press(churn, me, 7) ? 1 : 0);
    }
    static uint64_t s_next = 0;
    if (t < 30000u || t > 200000u || t < s_next) return;
    s_next = t + 5000u;
    int butter = -1;
    if (churn) butter = BoolOf(churn, L"hasButter");
    UE_LOGI("[CHURN] %s t=%llu: alarm=%d churn speed=%.2f milk=%.2f butter=%d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), det ? BoolOf(det, L"isActive") : -1, FloatOf(churn, L"speed"),
            FloatOf(churn, L"milkPercent"), butter);
    if (t >= 195000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=drone: the remote drone and the sled. HOST 40 s: one of each 2.5 m before the host, the drone's
// energy 100. CLIENT slot 1, 55 s: its copy's switch (action 8); 60 s to 66 s: `move` up, then 66 s to 72 s forward,
// a call each 100 ms as the laptop's sliders make them; 80 s: the switch again. CLIENT slot 1, 90 s: sits on the sled
// (its own playerSit, its player this one), 91 s to 95 s its forward held (moveForward) and, at 91 s,
// a shove of 6 m/s along x as a slope would give (on flat ground the push loses to friction), 96 s up (playerUnsit); HOST
// 110 s to 116 s, the same on its own, shoved back at 111 s. Every
// peer, each 2 s to 140 s (`[DRONE]`): the drone's place, `active` and `energy`, and the sled's place.
bool DroneMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "drone";
    return v;
}

bool CallWith(void* a, const wchar_t* fn, const wchar_t* p0, float v0, const wchar_t* p1 = nullptr, float v1 = 0.f,
              const wchar_t* p2 = nullptr, float v2 = 0.f) {
    ue_wrap::ParamFrame pf(a ? R::FindDispatchFunction(R::ClassOf(a), fn, nullptr) : nullptr);
    if (!pf.valid()) return false;
    pf.Set<float>(p0, v0);
    if (p1) pf.Set<float>(p1, v1);
    if (p2) pf.Set<float>(p2, v2);
    return ue_wrap::Call(a, pf);
}

bool CallPlayer(void* a, const wchar_t* fn, void* player) {
    ue_wrap::ParamFrame pf(a ? R::FindDispatchFunction(R::ClassOf(a), fn, nullptr) : nullptr);
    if (!pf.valid()) return false;
    pf.Set<void*>(L"player", player);
    return ue_wrap::Call(a, pf);
}

bool CallPressed(void* a, const wchar_t* fn, bool pressed) {
    ue_wrap::ParamFrame pf(a ? R::FindDispatchFunction(R::ClassOf(a), fn, nullptr) : nullptr);
    if (!pf.valid()) return false;
    pf.Set<bool>(L"pressed", pressed);
    return ue_wrap::Call(a, pf);
}

void DroneStep(bool host, uint64_t t) {
    static int s_step = 0;
    static uint64_t s_nextMove = 0;
    void* const me = coop::players::Registry::Get().Local();
    void* const drone = First(L"prop_rdrone_C");
    void* const sled = First(L"prop_sled_C");
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        ue_wrap::FRotator rot{};
        if (me) {
            E::TryGetActorLocation(me, at);
            E::TryGetActorRotation(me, rot);
        }
        const float yaw = rot.Yaw * 0.0174532925f;
        int k = 0;
        for (const wchar_t* c : {L"prop_rdrone_C", L"prop_sled_C"}) {
            const CR::Resolved rc = CR::ResolveClass(c, CR::AnyFamily(), CR::Load::Immediate);
            const float side = (static_cast<float>(k++) - 0.5f) * 200.f;
            const ue_wrap::FVector to{at.X + 250.f * std::cos(yaw) - side * std::sin(yaw),
                                      at.Y + 250.f * std::sin(yaw) + side * std::cos(yaw), at.Z};
            UE_LOGI("[DRONE] host: %ls spawned=%d", c, rc.cls && E::SpawnActor(rc.cls, to) ? 1 : 0);
        }
    }
    if (host && s_step == 1 && t >= 42000u && drone) {
        s_step = 2;
        const float e = FloatOf(drone, L"energy");
        R::InstanceOffset o(L"energy");  // the spawn is listed by the next frame, not its own
        const int32_t off = o.Of(drone);
        if (off >= 0) *reinterpret_cast<float*>(static_cast<char*>(drone) + off) = 100.f;
        UE_LOGI("[DRONE] host: the drone's energy %.1f -> 100", e);
    }
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    if (slot1 && s_step == 0 && t >= 55000u && drone) {
        s_step = 1;
        UE_LOGI("[DRONE] client: pressed the drone's switch (ran=%d)", Press(drone, me, 8) ? 1 : 0);
    }
    if (slot1 && s_step == 1 && t >= 60000u && t < 72000u && t >= s_nextMove) {
        s_nextMove = t + 100u;
        const bool upPhase = t < 66000u;
        CallWith(drone, L"move", L"forward", upPhase ? 0.f : 800.f, L"rot", 0.f, L"up", upPhase ? 800.f : 0.f);
    }
    if (slot1 && s_step == 1 && t >= 80000u) {
        s_step = 2;
        UE_LOGI("[DRONE] client: pressed the drone's switch again (ran=%d)", Press(drone, me, 8) ? 1 : 0);
    }
    if (slot1 && s_step == 2 && t >= 90000u && sled) {
        s_step = 3;
        UE_LOGI("[DRONE] client: sat on the sled (ran=%d)", CallPlayer(sled, L"playerSit", me) ? 1 : 0);
    }
    if (slot1 && s_step == 3 && t >= 91000u) {
        s_step = 4;
        UE_LOGI("[DRONE] client: the sled's forward held (ran=%d), shoved as a slope would (ok=%d)",
                CallPressed(sled, L"moveForward", true) ? 1 : 0,
                ue_wrap::engine::SetComponentLinearVelocity(ue_wrap::engine::RootComponentOf(sled), 600.f, 0.f, 0.f) ? 1 : 0);
    }
    if (slot1 && s_step == 4 && t >= 95000u) {
        s_step = 5;
        CallPressed(sled, L"moveForward", false);
    }
    if (host && s_step == 2 && t >= 110000u && sled) {
        s_step = 3;
        UE_LOGI("[DRONE] host: sat on the sled (ran=%d), forward held (ran=%d)", CallPlayer(sled, L"playerSit", me) ? 1 : 0,
                CallPressed(sled, L"moveForward", true) ? 1 : 0);
    }
    if (host && s_step == 3 && t >= 111000u && sled) {
        s_step = 4;
        UE_LOGI("[DRONE] host: shoved the sled (ok=%d)",
                ue_wrap::engine::SetComponentLinearVelocity(ue_wrap::engine::RootComponentOf(sled), -600.f, 0.f, 0.f) ? 1 : 0);
    }
    if (host && s_step == 4 && t >= 116000u) {
        s_step = 5;
        CallPressed(sled, L"moveForward", false);
        UE_LOGI("[DRONE] host: got off the sled (ran=%d)", CallPlayer(sled, L"playerUnsit", me) ? 1 : 0);
    }
    if (slot1 && s_step == 5 && t >= 96000u) {
        s_step = 6;
        UE_LOGI("[DRONE] client: got off the sled (ran=%d)", CallPlayer(sled, L"playerUnsit", me) ? 1 : 0);
    }
    static uint64_t s_next = 0;
    if (t < 30000u || t > 140000u || t < s_next) return;
    s_next = t + 2000u;
    ue_wrap::FVector d{}, sl{};
    if (drone) E::TryGetActorLocation(drone, d);
    if (sled) E::TryGetActorLocation(sled, sl);
    UE_LOGI("[DRONE] %s t=%llu: drone at (%.0f,%.0f,%.0f) active=%d energy=%.1f sim=%d; sled at (%.0f,%.0f,%.0f) sim=%d "
            "forward=%d", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), d.X, d.Y, d.Z,
            drone ? BoolOf(drone, L"active") : -1, FloatOf(drone, L"energy"),
            drone && ue_wrap::engine::IsActorRootSimulatingPhysics(drone) ? 1 : 0, sl.X, sl.Y, sl.Z,
            sled && ue_wrap::engine::IsActorRootSimulatingPhysics(sled) ? 1 : 0, sled ? BoolOf(sled, L"pressedForward") : -1);
    if (t >= 138000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=photo: the camera and the tape. HOST 40 s: a printer camera, a tape and an empty bottle 2.5 m before
// the host; 42 s: the bottle's health to half its full. CLIENT slot 1, 50 s: one paper pocketed; 55 s: the camera's
// click (its own player's view); 70 s: the click again, with no paper. HOST 60 s: a paper pocketed; 65 s: the click; 80 s:
// a photo of its print laid in the world. CLIENT slot 1, 90 s: the tape on the bottle; 95 s: again, at full. Every peer,
// each 5 s to 120 s (`[PHOTO]`): the gallery's and the printed pictures' lengths, the last two pictures' sizes and
// hashes, each photo copy's index with its picture's hash, the bottle's health and the tape's uses. HOST 100 s: photo 0
// (slot 1's print) laid 80 cm before it. Every peer in turn (3 s apart, by slot), once its copy of photo 0 stands, steps
// 1.2 m off its +x side, narrows its view onto it and captures its screen (coop-screenshots/, `photo-host`...).
bool PhotoMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "photo";
    return v;
}

uint32_t Fnv(const std::vector<uint8_t>& b) {
    uint32_t h = 2166136261u;
    for (uint8_t c : b) h = (h ^ c) * 16777619u;
    return h;
}

float* BottleHealth(void* a, float* full) {
    static R::InstanceOffset s_impact(L"physicsImpact");
    const int32_t off = a ? s_impact.Of(a) : -1;
    void* const comp = off >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(a) + off) : nullptr;
    if (!comp || !R::IsLive(comp)) return nullptr;
    const int32_t h = R::FindPropertyOffset(R::ClassOf(comp), L"health");
    const int32_t d = R::FindPropertyOffset(R::ClassOf(comp), L"damageData");
    void* const st = R::PropertyInnerStruct(R::ClassOf(comp), L"damageData");
    const int32_t f = st ? R::FindPropertyOffsetByPrefix(st, L"health_") : -1;
    if (h < 0 || d < 0 || f < 0) return nullptr;
    if (full) std::memcpy(full, static_cast<char*>(comp) + d + f, sizeof(float));
    return reinterpret_cast<float*>(static_cast<char*>(comp) + h);
}

bool Pocket(void* me, const wchar_t* cls) {
    const CR::Resolved rc = CR::ResolveClass(cls, CR::AnyFamily(), CR::Load::Immediate);
    ue_wrap::FVector at{};
    if (!me || !rc.cls || !E::TryGetActorLocation(me, at)) return false;
    void* const a = E::SpawnActor(rc.cls, at);
    ue_wrap::ParamFrame f(a ? R::FindDispatchFunction(R::ClassOf(me), L"putObjectInventory2", nullptr) : nullptr);
    return f.valid() && f.Set<void*>(L"inputPin", a) && f.Set<bool>(L"noNotify", false) && ue_wrap::Call(me, f);
}

void PhotoStep(bool host, uint64_t t) {
    namespace PS = ue_wrap::photo_store;
    static int s_step = 0;
    static int32_t s_hostPrint = -1;
    static int32_t s_clientPrint = 0;  // HOST: the index slot 1's print was filed at; a client finds it by its picture
    void* const me = coop::players::Registry::Get().Local();
    void* const cam = First(L"prop_digcam_print_C");
    void* const tape = First(L"prop_officetape_C");
    void* const bottle = First(L"prop_emptyBottle_C");
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        ue_wrap::FRotator rot{};
        if (me) {
            E::TryGetActorLocation(me, at);
            E::TryGetActorRotation(me, rot);
        }
        const float yaw = rot.Yaw * 0.0174532925f;
        int k = 0;
        for (const wchar_t* c : {L"prop_digcam_print_C", L"prop_officetape_C", L"prop_emptyBottle_C"}) {
            const CR::Resolved rc = CR::ResolveClass(c, CR::AnyFamily(), CR::Load::Immediate);
            const float side = (static_cast<float>(k++) - 1.f) * 120.f;
            const ue_wrap::FVector to{at.X + 250.f * std::cos(yaw) - side * std::sin(yaw),
                                      at.Y + 250.f * std::sin(yaw) + side * std::cos(yaw), at.Z};
            UE_LOGI("[PHOTO] host: %ls spawned=%d", c, rc.cls && E::SpawnActor(rc.cls, to) ? 1 : 0);
        }
    }
    if (host && s_step == 1 && t >= 42000u && bottle) {
        s_step = 2;
        float full = 0.f;
        float* const h = BottleHealth(bottle, &full);
        if (h) *h = full * 0.5f;
        UE_LOGI("[PHOTO] host: the bottle's health to %.1f of %.1f", h ? *h : -1.f, full);
    }
    if (host && s_step == 2 && t >= 60000u) {
        s_step = 3;
        UE_LOGI("[PHOTO] host: a paper pocketed (ok=%d)", Pocket(me, L"prop_notebook_paper_C") ? 1 : 0);
    }
    if (host && s_step == 3 && t >= 65000u && cam) {
        s_step = 4;
        UE_LOGI("[PHOTO] host: clicked the camera (ran=%d)", CallPlayer(cam, L"playerHandUse_LMB", me) ? 1 : 0);
    }
    if (host && s_step == 4 && t >= 70000u) {
        s_step = 5;
        s_hostPrint = PS::Count(false) - 1;
        UE_LOGI("[PHOTO] host: its print is photo %d", s_hostPrint);
    }
    if (host && s_step == 5 && t >= 80000u) {
        s_step = 6;
        const CR::Resolved rc = CR::ResolveClass(L"prop_photo_C", CR::AnyFamily(), CR::Load::Immediate);
        ue_wrap::FVector at{};
        if (me) E::TryGetActorLocation(me, at);
        at.Z += 50.f;
        void* const a = rc.cls ? E::BeginDeferredSpawn(rc.cls, at, {}) : nullptr;
        static R::InstanceOffset s_idx(L"index");
        const int32_t off = a ? s_idx.Of(a) : -1;
        if (off >= 0) *reinterpret_cast<int32_t*>(static_cast<char*>(a) + off) = s_hostPrint;
        const bool ok = a && E::FinishDeferredSpawn(a, at, {});
        if (ok) {
            void* const f = R::FindDispatchFunction(R::ClassOf(a), L"loadImage", nullptr);
            if (f) R::CallFunction(a, f, nullptr);
        }
        UE_LOGI("[PHOTO] host: photo %d laid in the world (ok=%d)", s_hostPrint, ok ? 1 : 0);
    }
    if (host && s_step == 6 && t >= 100000u) {
        s_step = 7;
        s_clientPrint = coop::photo_sync::LastClientPrint();
        const CR::Resolved rc = CR::ResolveClass(L"prop_photo_C", CR::AnyFamily(), CR::Load::Immediate);
        ue_wrap::FVector at{};
        ue_wrap::FRotator rot{};
        if (me) {
            E::TryGetActorLocation(me, at);
            E::TryGetActorRotation(me, rot);
        }
        const float yaw = rot.Yaw * 0.0174532925f;
        at.X += 80.f * std::cos(yaw);
        at.Y += 80.f * std::sin(yaw);
        void* const a = rc.cls ? E::BeginDeferredSpawn(rc.cls, at, {}) : nullptr;
        static R::InstanceOffset s_idx0(L"index");
        const int32_t off = a ? s_idx0.Of(a) : -1;
        if (off >= 0) *reinterpret_cast<int32_t*>(static_cast<char*>(a) + off) = s_clientPrint;
        const bool ok = a && E::FinishDeferredSpawn(a, at, {});
        if (ok) {
            void* const f = R::FindDispatchFunction(R::ClassOf(a), L"loadImage", nullptr);
            if (f) R::CallFunction(a, f, nullptr);
        }
        UE_LOGI("[PHOTO] host: photo %d, slot 1's print, laid before the host for the screenshots (ok=%d)", s_clientPrint,
                ok ? 1 : 0);
    }
    {
        static uint64_t s_seen = 0;
        static int s_shot = 0;
        void* zero = nullptr;
        void* all[16];
        const int found = ue_wrap::world_instances::Find(L"prop_photo_C", all, 16);
        // The screenshots' photo is the newest one laid (the highest element id), once both laid photos stand.
        uint32_t best = 0;
        for (int i = 0; i < found && found >= 2; ++i) {
            const auto eid = coop::element::Registry::Get().EidForActor(all[i]);
            if (eid != coop::element::kInvalidId && static_cast<uint32_t>(eid) > best) {
                best = static_cast<uint32_t>(eid);
                zero = all[i];
            }
        }
        // Host's copy is laid at 100 s; a client's appears with it, whatever that client's own clock reads.
        if (!zero && s_shot == 0) s_seen = 0;  // a copy seen only in passing starts nothing
        if (zero && !s_seen && (!host || t >= 100000u)) s_seen = t;
        const int slot = host ? 0 : coop::players::Registry::Get().LocalPeerId();
        const uint64_t turn = s_seen + static_cast<uint64_t>(slot) * 3000u;  // one peer at a time on the photo's face
        static ue_wrap::FVector s_home{};
        ue_wrap::FVector eye{}, at{}, body{};
        if (zero && s_seen && s_shot == 0 && t >= turn + 1000u && me && E::TryGetActorLocation(zero, at) &&
            E::TryGetActorLocation(me, body)) {
            s_shot = 1;  // 1.2 m off the photo's +x side, the side its picture faces from the host's spot
            s_home = body;
            const ue_wrap::FVector to{at.X + 120.f, at.Y, body.Z};
            UE_LOGI("[PHOTO] %s: stepped beside photo 0 (ok=%d)", host ? "host" : "client",
                    E::TeleportTo(me, to, ue_wrap::FRotator{}) ? 1 : 0);
        }
        static void* s_cam = nullptr;
        static int32_t s_fovOff = -1;
        static float s_fov = 0.f;
        if (zero && s_shot >= 1 && s_shot < 3 && t >= turn + 2000u && me && E::ReadMainPlayerCameraLocation(me, eye) &&
            E::TryGetActorLocation(zero, at)) {
            E::SetControlRotation(E::GetController(me), coop::director::LookAt(eye, at));
            if (s_shot == 1) {
                s_shot = 2;
                static R::InstanceOffset s_camO(L"camera");
                const int32_t co = s_camO.Of(me);
                s_cam = co >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(me) + co) : nullptr;
                s_fovOff = s_cam ? R::FindPropertyOffset(R::ClassOf(s_cam), L"FieldOfView") : -1;
                if (s_fovOff >= 0) std::memcpy(&s_fov, static_cast<char*>(s_cam) + s_fovOff, sizeof(float));
                UE_LOGI("[PHOTO] %s: turned to photo 0 at (%.0f,%.0f,%.0f), %.0f cm off, fov %.0f", host ? "host" : "client",
                        at.X, at.Y, at.Z, std::sqrt((eye.X - at.X) * (eye.X - at.X) + (eye.Y - at.Y) * (eye.Y - at.Y) +
                                                    (eye.Z - at.Z) * (eye.Z - at.Z)), s_fov);
            }
            if (s_fovOff >= 0) {  // a narrow view, so the photo fills the shot
                const float narrow = 16.f;
                std::memcpy(static_cast<char*>(s_cam) + s_fovOff, &narrow, sizeof(float));
            }
            if (t >= turn + 2800u) {
                s_shot = 3;
                const wchar_t* const label = slot == 0 ? L"photo-host" : slot == 1 ? L"photo-slot1" : L"photo-slot2";
                UE_LOGI("[PHOTO] %s: screenshot %ls saved=%d", host ? "host" : "client", label,
                        harness::screenshot::Capture(label) ? 1 : 0);
                if (s_fovOff >= 0) std::memcpy(static_cast<char*>(s_cam) + s_fovOff, &s_fov, sizeof(float));
                const ue_wrap::FVector home{s_home.X - 150.f, s_home.Y - 150.f * static_cast<float>(slot), s_home.Z};
                E::TeleportTo(me, home, ue_wrap::FRotator{});  // out of the next peer's view
            }
        }
    }
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    if (slot1 && s_step == 0 && t >= 50000u) {
        s_step = 1;
        UE_LOGI("[PHOTO] client: a paper pocketed (ok=%d)", Pocket(me, L"prop_notebook_paper_C") ? 1 : 0);
    }
    if (slot1 && s_step == 1 && t >= 55000u && cam) {
        s_step = 2;
        UE_LOGI("[PHOTO] client: clicked the camera (ran=%d)", CallPlayer(cam, L"playerHandUse_LMB", me) ? 1 : 0);
    }
    if (slot1 && s_step == 2 && t >= 70000u && cam) {
        s_step = 3;
        UE_LOGI("[PHOTO] client: clicked the camera with no paper (ran=%d)",
                CallPlayer(cam, L"playerHandUse_LMB", me) ? 1 : 0);
    }
    for (int i = 0; i < 2; ++i) {
        const uint64_t at = i ? 95000u : 90000u;
        if (slot1 && s_step == 3 + i && t >= at && tape && bottle) {
            s_step = 4 + i;
            static R::InstanceOffset s_prop(L"prop");
            const int32_t off = s_prop.Of(tape);
            if (off >= 0) *reinterpret_cast<void**>(static_cast<char*>(tape) + off) = bottle;
            UE_LOGI("[PHOTO] client: taped the bottle (ran=%d)", CallPlayer(tape, L"playerHandUse_LMB", me) ? 1 : 0);
        }
    }
    static uint64_t s_next = 0;
    if (t < 30000u || t > 125000u || t < s_next) return;
    s_next = t + 5000u;
    const int32_t gal = PS::Count(false), phys = PS::Count(true);
    std::vector<uint8_t> b;
    char last[160] = "";
    int len = 0;
    for (int32_t i = phys - 2 > 0 ? phys - 2 : 0; i < phys; ++i) {
        const bool ok = PS::Read(true, i, b);
        len += std::snprintf(last + len, sizeof(last) - static_cast<size_t>(len), " [%d] %zu/%08x", i, ok ? b.size() : 0,
                             ok ? Fnv(b) : 0u);
    }
    void* photos[16];
    const int n = ue_wrap::world_instances::Find(L"prop_photo_C", photos, 16);
    char copies[160] = "";
    len = 0;
    static R::InstanceOffset s_idx(L"index");
    for (int i = 0; i < n && len < 120; ++i) {
        const int32_t off = s_idx.Of(photos[i]);
        const int32_t idx = off >= 0 ? *reinterpret_cast<const int32_t*>(static_cast<const char*>(photos[i]) + off) : -1;
        const bool ok = PS::Read(true, idx, b);
        len += std::snprintf(copies + len, sizeof(copies) - static_cast<size_t>(len), " %d:%08x", idx, ok ? Fnv(b) : 0u);
    }
    float full = 0.f;
    const float* const bh = BottleHealth(bottle, &full);
    static R::InstanceOffset s_uses(L"uses");
    const int32_t uo = tape ? s_uses.Of(tape) : -1;
    UE_LOGI("[PHOTO] %s t=%llu: gallery %d, pictures %d:%s; photo copies %d:%s; bottle %.1f/%.1f; tape uses %d",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), gal, phys, last, n, copies,
            bh ? *bh : -1.f, full, uo >= 0 ? *reinterpret_cast<const int32_t*>(static_cast<const char*>(tape) + uo) : -1);
    if (t >= 118000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=pour: a client's tipped bucket over a stain. Every peer, 35 s: the cleanable decal nearest the
// host's spot with a process of 50 or more (each peer finds the same one). HOST 40 s: a water bucket 1.2 m off, filled.
// CLIENT slot 1, 50 s: to 1.6 m off the bucket, 52 s on: its grab (the director's aimed grab), then 6 s of its view on the
// decal and the bucket held turned over 60 cm above it, then let go. Every peer, each 2 s to 120 s (`[POUR]`): the decal's process, the
// bucket's water, the pour blobs standing and the lane's counts.
bool PourMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "pour";
    return v;
}

constexpr const wchar_t* kStains[] = {L"grime_dusty_C", L"grime_blood_C", L"grime_blood2_C",
                                      L"grime_blood2_drip_C", L"grime_coffee_C", L"grime_grainy_C", L"grime_oil_C",
                                      L"grime_poo_C",         L"grime_beer_C"};

// The cleanable decal nearest `at` with a process of at least `min` (nullptr when none within 8 m).
void* NearestStain(const ue_wrap::FVector& at, float min) {
    void* best = nullptr;
    float bestD = 800.f * 800.f;
    void* found[64];
    for (const wchar_t* c : kStains) {
        const int n = ue_wrap::world_instances::Find(c, found, 64);
        for (int i = 0; i < n; ++i) {
            float process = 0.f;
            bool cleanable = false;
            ue_wrap::FVector p{};
            if (!ue_wrap::grime::ReadProcess(found[i], process) || process < min ||
                !ue_wrap::grime::ReadIsCleanable(found[i], cleanable) || !cleanable || !E::TryGetActorLocation(found[i], p))
                continue;
            const float d = (p.X - at.X) * (p.X - at.X) + (p.Y - at.Y) * (p.Y - at.Y) + (p.Z - at.Z) * (p.Z - at.Z);
            if (d < bestD) {
                bestD = d;
                best = found[i];
            }
        }
    }
    return best;
}

void PourStep(bool host, uint64_t t) {
    static int s_step = 0;
    static ue_wrap::FVector s_stain{};
    static bool s_have = false;
    static std::unique_ptr<coop::director::AimedGrab> s_grab;
    static uint64_t s_grabbedAt = 0;
    void* const me = coop::players::Registry::Get().Local();
    void* const bucket = First(L"prop_bucket_C");
    if (!s_have && t >= 35000u) {
        s_have = true;  // the host's spot: every peer joined at the host and the decals are the save's
        const ue_wrap::FVector spot{-1044.f, 576.f, 6651.f};
        void* const d = NearestStain(spot, 50.f);
        float process = -1.f;
        if (d && E::TryGetActorLocation(d, s_stain)) ue_wrap::grime::ReadProcess(d, process);
        else s_have = false;
        ue_wrap::FVector centre{};
        float half = -1.f;
        if (d) ue_wrap::grime::ReadBox(d, centre, half);
        UE_LOGI("[POUR] %s: the stain %ls at (%.0f,%.0f,%.0f), process %.1f, its box %.0f cm across about (%.0f,%.0f,%.0f)",
                host ? "host" : "client", d ? R::ClassNameOf(d).c_str() : L"(none)", s_stain.X, s_stain.Y, s_stain.Z,
                process, 2.f * half, centre.X, centre.Y, centre.Z);
    }
    if (host && s_step == 0 && t >= 40000u && s_have) {
        s_step = 1;
        const CR::Resolved rc = CR::ResolveClass(L"prop_bucket_C", CR::AnyFamily(), CR::Load::Immediate);
        const ue_wrap::FVector to{s_stain.X + 120.f, s_stain.Y, s_stain.Z + 15.f};  // beside it: a landing splash cleans
        UE_LOGI("[POUR] host: the bucket spawned=%d", rc.cls && E::SpawnActor(rc.cls, to) ? 1 : 0);
    }
    if (host && s_step == 1 && t >= 42000u && bucket) {
        s_step = 2;
        ue_wrap::bucket::Plain w;
        if (ue_wrap::bucket::ReadPlain(bucket, w)) {
            ue_wrap::bucket::WritePlain(bucket, w.maxHeight, 0, 0.f, false, false);
            static R::InstanceOffset s_interp(L"height_interp");  // eased to the same, so the tick sees no change to pour
            const int32_t off = s_interp.Of(bucket);
            if (off >= 0) *reinterpret_cast<float*>(static_cast<char*>(bucket) + off) = w.maxHeight;
        }
        coop::bucket_sync::MarkDirty(bucket);
        UE_LOGI("[POUR] host: the bucket filled to %.1f", w.maxHeight);
    }
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    if (slot1 && s_step == 0 && t >= 50000u && bucket && me) {
        s_step = 1;
        ue_wrap::FVector b{}, body{};
        E::TryGetActorLocation(bucket, b);
        E::TryGetActorLocation(me, body);
        const ue_wrap::FVector to{b.X + 160.f, b.Y, body.Z};
        UE_LOGI("[POUR] client: stepped 1.6 m off the bucket (ok=%d)", E::TeleportTo(me, to, ue_wrap::FRotator{}) ? 1 : 0);
    }
    if (slot1 && s_step == 1 && t >= 52000u && bucket && me) {
        if (!s_grab) s_grab = std::make_unique<coop::director::AimedGrab>(me, bucket);
        const coop::director::GrabState gs = s_grab->Tick();
        if (gs != coop::director::GrabState::Working) {
            s_step = gs == coop::director::GrabState::Grabbed ? 2 : 9;
            s_grabbedAt = t;
            ue_wrap::FVector b{}, body{};
            E::TryGetActorLocation(bucket, b);
            E::TryGetActorLocation(me, body);
            UE_LOGI("[POUR] client: the grab %s (%s); bucket at (%.0f,%.0f,%.0f), body at (%.0f,%.0f,%.0f)",
                    gs == coop::director::GrabState::Grabbed ? "took the bucket" : "failed",
                    gs == coop::director::GrabState::Grabbed ? "" : s_grab->Why(), b.X, b.Y, b.Z, body.X, body.Y,
                    body.Z);
        }
    }
    if (slot1 && s_step == 2 && bucket && me) {
        ue_wrap::FVector eye{};
        if (E::ReadMainPlayerCameraLocation(me, eye))
            E::SetControlRotation(E::GetController(me), coop::director::LookAt(eye, s_stain));
        if (t >= s_grabbedAt + 1500u) {
            ue_wrap::FRotator over{};
            over.Roll = 160.f;  // turned over over the stain: the rim below the base
            E::SetActorLocation(bucket, ue_wrap::FVector{s_stain.X, s_stain.Y, s_stain.Z + 60.f});
            E::SetActorRotation(bucket, over);
        }
        if (t >= s_grabbedAt + 7500u) {
            s_step = 3;
            coop::director::CallOnPlayer(me, L"dropGrabObject");
            UE_LOGI("[POUR] client: let the bucket go");
        }
    }
    static uint64_t s_next = 0;
    if (t < 30000u || t > 125000u || t < s_next) return;
    s_next = t + 2000u;
    float process = -1.f;
    if (s_have) {
        void* const d = NearestStain(s_stain, 0.f);
        ue_wrap::FVector p{};
        if (d && E::TryGetActorLocation(d, p) && std::fabs(p.X - s_stain.X) < 5.f && std::fabs(p.Y - s_stain.Y) < 5.f)
            ue_wrap::grime::ReadProcess(d, process);
    }
    ue_wrap::bucket::Plain w;
    const bool hasW = bucket && ue_wrap::bucket::ReadPlain(bucket, w);
    void* blobs[64];
    const int nb = ue_wrap::world_instances::Find(L"prop_sponge_bucketPour_C", blobs, 64);
    const coop::bucket_pour::Counts c = coop::bucket_pour::GetCounts();
    UE_LOGI("[POUR] %s t=%llu: stain process %.1f; bucket water %.1f; blobs standing %d; asked %u spawned %u refused %u",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), process, hasW ? w.height : -1.f, nb,
            c.asked, c.spawned, c.refused);
    if (t >= 118000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=atv: a remote driver's body on the ATV. HOST 40 s: an ATV 4 m before the host. CLIENT slot 1,
// 55 s on: sits in it (the game's own seat verb), 10 s on its throttle down 4 s, 20 s on gets off. The host and slot 2, once
// slot 1 is seated there: each logs slot 1's
// body against the seat and `sitarrow`, looks at the seat from where it stands and captures
// its screen (coop-screenshots/, `atv-host`, `atv-slot2`).
bool AtvMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "atv";
    return v;
}

void AtvStep(bool host, uint64_t t) {
    static int s_step = 0;
    static coop::dev::atv_seat::SitTry s_try;
    static uint64_t s_seatedAt = 0;
    static ue_wrap::FVector s_look{};
    void* const me = coop::players::Registry::Get().Local();
    void* const atv = First(L"ATV_C");
    if (host && s_step == 0 && t >= 40000u && me) {
        s_step = 1;
        ue_wrap::FVector at{};
        ue_wrap::FRotator rot{};
        E::TryGetActorLocation(me, at);
        E::TryGetActorRotation(me, rot);
        const float yaw = rot.Yaw * 0.0174532925f;
        const CR::Resolved rc = CR::ResolveClass(L"ATV_C", CR::AnyFamily(), CR::Load::Immediate);
        const ue_wrap::FVector to{at.X + 400.f * std::cos(yaw), at.Y + 400.f * std::sin(yaw), at.Z};
        UE_LOGI("[ATV] host: an ATV spawned=%d", rc.cls && E::SpawnActor(rc.cls, to) ? 1 : 0);
    }
    const uint8_t mySlot = host ? 0 : static_cast<uint8_t>(coop::players::Registry::Get().LocalPeerId());
    static uint64_t s_satAt = 0;
    if (mySlot == 1 && s_step < 2 && t >= 55000u && atv && me) {
        s_step = 1;
        if (coop::dev::atv_seat::TrySit(me, atv, s_try)) {
            s_step = 2;
            s_satAt = t;
            UE_LOGI("[ATV] client: the seat verb finished (seated=%d)",
                    coop::atv_sync::ActorSeatedBy(1) == atv ? 1 : 0);
        }
    }
    // The driver's throttle held 4 s from 10 s after the seat, then up; 20 s after it the driver gets off.
    if (mySlot == 1 && atv && s_satAt) {
        if (s_step == 2 && t >= s_satAt + 10000u) {
            s_step = 3;
            UE_LOGI("[ATV] client: throttle down (ran=%d)", ue_wrap::atv::ReplayThrottle(atv, true) ? 1 : 0);
        }
        if (s_step == 3 && t >= s_satAt + 14000u) {
            s_step = 4;
            UE_LOGI("[ATV] client: throttle up (ran=%d)", ue_wrap::atv::ReplayThrottle(atv, false) ? 1 : 0);
        }
        if (s_step == 4 && t >= s_satAt + 20000u) {
            s_step = 5;
            UE_LOGI("[ATV] client: got off (ran=%d)", ue_wrap::atv::Dismount(atv) ? 1 : 0);
        }
    }
    if (mySlot != 1 && atv && me && coop::atv_sync::ActorSeatedBy(1) == atv) {
        if (!s_seatedAt) s_seatedAt = t;
        coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(1);
        void* const body = rp ? rp->actor() : nullptr;
        ue_wrap::FVector root{}, b{}, seat{}, sit{};
        ue_wrap::FRotator rot{}, seatRot{};
        if (t >= s_seatedAt + 2000u && s_step < 10 && body && ue_wrap::atv::GetRootTransform(atv, root, rot) &&
            E::TryGetActorLocation(body, b) && ue_wrap::atv::GetSeatTransform(atv, seat, seatRot) &&
            ue_wrap::atv::GetSitArrowLocation(atv, sit)) {
            s_step = 10;
            UE_LOGI("[ATV] %s: slot 1's body (%.0f,%.0f,%.0f), the seat (%.0f,%.0f,%.0f), sitarrow (%.0f,%.0f,%.0f); body - "
                    "seat (%.0f,%.0f,%.0f), body above sitarrow %.0f cm",
                    host ? "host" : "client", b.X, b.Y, b.Z, seat.X, seat.Y, seat.Z, sit.X, sit.Y, sit.Z, b.X - seat.X,
                    b.Y - seat.Y, b.Z - seat.Z, b.Z - sit.Z);
            s_look = ue_wrap::FVector{seat.X, seat.Y, seat.Z + 30.f};
        }
        ue_wrap::FVector eye{};
        if (s_step == 10 && t >= s_seatedAt + 3500u && E::ReadMainPlayerCameraLocation(me, eye)) {
            E::SetControlRotation(E::GetController(me), coop::director::LookAt(eye, s_look));
            if (t >= s_seatedAt + 5000u) {
                s_step = 11;
                const wchar_t* const label = host ? L"atv-host" : L"atv-slot2";
                UE_LOGI("[ATV] %s: screenshot %ls saved=%d", host ? "host" : "client", label,
                        harness::screenshot::Capture(label) ? 1 : 0);
            }
        }
    }
    if (host && t >= 140000u && s_step != 99) {
        s_step = 99;
        UE_LOGI("[ENTITY] done");
    }
}

// VOTVCOOP_ENTITY_PROBE=gas: the cremator's valve and a gas can's fuel. HOST 40 s: the cremator's fuel to 60 and an empty
// gas can at its nozzle (`gascanAlign1`). CLIENT slot 1, 55 s: its copy's valve pressed (the host's reach check off) (lookingAt_valve set, action 4);
// 75 s: pressed again; 85 s: 5 of its can copy's fuel spent. Every peer, each 2 s to 120 s (`[GAS]`): the cremator's fuel
// and valve and the can's fuel.
bool GasMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "gas";
    return v;
}

bool PressValve(void* c, void* me) {
    for (const auto& f : {std::make_pair(L"lookingAt_valve", true), std::make_pair(L"lookingAt_handle", false)}) {
        int32_t off = -1;
        uint8_t mask = 0;
        if (!R::FindBoolProperty(R::ClassOf(c), f.first, off, mask) || off < 0) return false;
        uint8_t& b = *(static_cast<uint8_t*>(c) + off);
        b = f.second ? static_cast<uint8_t>(b | mask) : static_cast<uint8_t>(b & ~mask);
    }
    return Press(c, me, ue_wrap::cremator::kPressAction);
}

void GasStep(bool host, uint64_t t) {
    static int s_step = 0;
    void* const me = coop::players::Registry::Get().Local();
    void* const c = First(L"cremator_C");
    static R::InstanceOffset s_amount(L"amount");
    static R::InstanceOffset s_align(L"gascanAlign1");
    ue_wrap::FVector nozzle{};
    {
        const int32_t off = c ? s_align.Of(c) : -1;
        void* const comp = off >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(c) + off) : nullptr;
        if (comp) E::TryGetComponentLocation(comp, nozzle);
    }
    void* can = nullptr;  // the can nearest the nozzle
    {
        void* all[64];
        const int n = ue_wrap::world_instances::Find(L"prop_gascan_C", all, 64);
        float best = 300.f * 300.f;
        for (int i = 0; i < n; ++i) {
            ue_wrap::FVector a{};
            if (!E::TryGetActorLocation(all[i], a)) continue;
            const float d = (a.X - nozzle.X) * (a.X - nozzle.X) + (a.Y - nozzle.Y) * (a.Y - nozzle.Y) +
                            (a.Z - nozzle.Z) * (a.Z - nozzle.Z);
            if (d < best) {
                best = d;
                can = all[i];
            }
        }
    }
    auto amount = [&](void* a) -> float* {
        const int32_t off = a ? s_amount.Of(a) : -1;
        return off >= 0 ? reinterpret_cast<float*>(static_cast<char*>(a) + off) : nullptr;
    };
    if (host && s_step == 0 && t >= 40000u && c) {
        s_step = 1;
        ue_wrap::cremator::WriteGasAmount(c, 60.f);
        ue_wrap::FVector at = nozzle;
        const bool where = nozzle.X != 0.f || nozzle.Y != 0.f;
        at.Z += 5.f;
        const CR::Resolved rc = CR::ResolveClass(L"prop_gascan_C", CR::AnyFamily(), CR::Load::Immediate);
        void* const a = where && rc.cls ? E::BeginDeferredSpawn(rc.cls, at, {}) : nullptr;
        if (float* const am = amount(a)) *am = 0.f;
        const bool ok = a && E::FinishDeferredSpawn(a, at, {});
        UE_LOGI("[GAS] host: the cremator's fuel to 60; an empty can at its nozzle (%.0f,%.0f,%.0f) spawned=%d", at.X,
                at.Y, at.Z, ok ? 1 : 0);
    }
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    if (slot1 && c && me) {
        if (s_step == 0 && t >= 55000u) {
            s_step = 1;
            UE_LOGI("[GAS] client: pressed the cremator's valve (ran=%d)", PressValve(c, me) ? 1 : 0);
        }
        if (s_step == 1 && t >= 75000u) {
            s_step = 2;
            UE_LOGI("[GAS] client: pressed the cremator's valve again (ran=%d)", PressValve(c, me) ? 1 : 0);
        }
        if (s_step == 2 && t >= 85000u && can) {
            s_step = 3;
            float* const am = amount(can);
            if (am) *am = *am > 5.f ? *am - 5.f : 0.f;
            UE_LOGI("[GAS] client: spent 5 of its can copy's fuel (%.1f left)", am ? *am : -1.f);
        }
    }
    static uint64_t s_next = 0;
    if (t < 30000u || t > 125000u || t < s_next) return;
    s_next = t + 2000u;
    float gas = -1.f;
    bool pouring = false;
    if (c) {
        ue_wrap::cremator::ReadGasAmount(c, gas);
        ue_wrap::cremator::ReadPouring(c, pouring);
    }
    const float* const am = amount(can);
    UE_LOGI("[GAS] %s t=%llu: cremator fuel %.1f valve %s; can fuel %.1f", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), gas, pouring ? "open" : "shut", am ? *am : -1.f);
    if (t >= 118000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=picture: a custom picture's pick on a frame, a held poster and a wall poster. HOST 40 s: a
// frame (prop_picture_h_C), a held custom poster (prop_poster_C_C) and a wall poster (poster_C, custom) before it.
// CLIENT slot 1, 55, 60 and 65 s: picks, on its copies nearest the host, the gamemode's first frame picture, first poster
// and second poster (each piece's intComs_texturePickerApply, as the picker's apply calls it). HOST 80 s: picks the
// second frame picture on its frame. Every peer, each 5 s to 140 s (`[PIC]`): the three pieces' file names.
// VOTVCOOP_PIC_FRAME names another frame class (prop_picture_s_C, _t_C, _v_C).
bool PicMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "picture";
    return v;
}

void* PicNearest(const wchar_t* cls, void* ref) {
    static void* found[64];
    ue_wrap::FVector at{}, b{};
    if (!ref || !E::TryGetActorLocation(ref, at)) return nullptr;
    const int n = ue_wrap::world_instances::Find(cls, found, 64);
    void* best = nullptr;
    float bestD = 1e18f;
    for (int i = 0; i < n; ++i) {
        if (!R::IsLive(found[i]) || !E::TryGetActorLocation(found[i], b)) continue;
        const float d = (b.X - at.X) * (b.X - at.X) + (b.Y - at.Y) * (b.Y - at.Y) + (b.Z - at.Z) * (b.Z - at.Z);
        if (d < bestD) {
            bestD = d;
            best = found[i];
        }
    }
    return best;
}

// The gamemode's `names`[i] and `texs`[i] (its picker lists), handed to the piece's apply as the picker does.
bool PicPick(void* piece, const wchar_t* names, const wchar_t* texs, int i, std::wstring& picked) {
    static R::InstanceOffset s_gm(L"gamemode");
    const int32_t go = piece ? s_gm.Of(piece) : -1;
    void* const gm = go >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(piece) + go) : nullptr;
    if (!gm || !R::IsLive(gm)) return false;
    const int32_t no = R::FindPropertyOffset(R::ClassOf(gm), names), to = R::FindPropertyOffset(R::ClassOf(gm), texs);
    if (no < 0 || to < 0) return false;
    struct Arr {
        void* data;
        int32_t num, max;
    };
    const Arr* const na = reinterpret_cast<const Arr*>(static_cast<char*>(gm) + no);
    const Arr* const ta = reinterpret_cast<const Arr*>(static_cast<char*>(gm) + to);
    if (i >= na->num || i >= ta->num) return false;
    const R::FName name = static_cast<const R::FName*>(na->data)[i];
    void* const tex = static_cast<void* const*>(ta->data)[i];
    picked = R::ToString(name);
    ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(piece), L"intComs_texturePickerApply"));
    if (!f.valid()) return false;
    f.Set<void*>(L"texture", tex);
    f.Set<int32_t>(L"index", i);
    f.Set<R::FName>(L"pickedfilename", name);
    return ue_wrap::Call(piece, f);
}

std::wstring PicName(void* piece) {
    static R::InstanceOffset s_fn(L"filename");
    const int32_t off = piece ? s_fn.Of(piece) : -1;
    return off >= 0 ? R::ToString(*reinterpret_cast<R::FName*>(static_cast<char*>(piece) + off)) : L"-";
}

const wchar_t* PicFrameClass() {
    static const std::wstring c = [] {
        const std::string v = coop::config::ReadEnv("VOTVCOOP_PIC_FRAME");
        return v.empty() ? std::wstring(L"prop_picture_h_C") : std::wstring(v.begin(), v.end());
    }();
    return c.c_str();
}
// The gamemode's picker lists for that frame: prop_picture_<x>_C reads filenames_pics<x> and pics_<x>.
const wchar_t* PicFrameNames() {
    static const std::wstring n = [] {
        const std::wstring c = PicFrameClass();
        return L"filenames_pics" + c.substr(13, c.size() - 15);
    }();
    return n.c_str();
}
const wchar_t* PicFrameTexs() {
    static const std::wstring n = [] {
        const std::wstring c = PicFrameClass();
        return L"pics_" + c.substr(13, c.size() - 15);
    }();
    return n.c_str();
}

void PicStep(bool host, uint64_t t) {
    static int s_step = 0;
    void* const me = coop::players::Registry::Get().Local();
    coop::RemotePlayer* const hp = host ? nullptr : coop::players::Registry::Get().Puppet(0);
    void* const ref = host ? me : (hp ? hp->actor() : nullptr);
    void* const frame = PicNearest(PicFrameClass(), ref);
    void* const held = PicNearest(L"prop_poster_C_C", ref);
    void* const wall = PicNearest(L"poster_C", ref);
    if (host && s_step == 0 && t >= 40000u && me) {
        s_step = 1;
        ue_wrap::FVector at{};
        ue_wrap::FRotator rot{};
        E::TryGetActorLocation(me, at);
        E::TryGetActorRotation(me, rot);
        const float yaw = rot.Yaw * 0.0174532925f;
        int k = 0;
        for (const wchar_t* c : {PicFrameClass(), L"prop_poster_C_C", L"poster_C"}) {
            const CR::Resolved rc = CR::ResolveClass(c, CR::AnyFamily(), CR::Load::Immediate);
            const float side = (static_cast<float>(k++) - 1.f) * 120.f;
            const ue_wrap::FVector to{at.X + 250.f * std::cos(yaw) - side * std::sin(yaw),
                                      at.Y + 250.f * std::sin(yaw) + side * std::cos(yaw), at.Z};
            void* const a = rc.cls ? E::BeginDeferredSpawn(rc.cls, to, {}) : nullptr;
            int32_t off = -1;
            uint8_t mask = 0;
            if (a && R::FindBoolProperty(R::ClassOf(a), L"custom", off, mask) && off >= 0)
                *(static_cast<uint8_t*>(a) + off) |= mask;
            UE_LOGI("[PIC] host: %ls spawned=%d", c, a && E::FinishDeferredSpawn(a, to, {}) ? 1 : 0);
        }
    }
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    std::wstring picked;
    if (slot1 && s_step == 0 && t >= 55000u && frame) {
        s_step = 1;
        const bool ran = PicPick(frame, PicFrameNames(), PicFrameTexs(), 0, picked);
        UE_LOGI("[PIC] client: picked '%ls' for its frame (ran=%d)", picked.c_str(), ran ? 1 : 0);
    }
    if (slot1 && s_step == 1 && t >= 60000u && held) {
        s_step = 2;
        const bool ran = PicPick(held, L"filenames_posters", L"posters", 0, picked);
        UE_LOGI("[PIC] client: picked '%ls' for its held poster (ran=%d)", picked.c_str(), ran ? 1 : 0);
    }
    if (slot1 && s_step == 2 && t >= 65000u && wall) {
        s_step = 3;
        const bool ran = PicPick(wall, L"filenames_posters", L"posters", 1, picked);
        UE_LOGI("[PIC] client: picked '%ls' for its wall poster (ran=%d)", picked.c_str(), ran ? 1 : 0);
    }
    if (host && s_step == 1 && t >= 80000u && frame) {
        s_step = 2;
        const bool ran = PicPick(frame, PicFrameNames(), PicFrameTexs(), 1, picked);
        UE_LOGI("[PIC] host: picked '%ls' for its frame (ran=%d)", picked.c_str(), ran ? 1 : 0);
    }
    static uint64_t s_next = 0;
    if (t < 30000u || t > 145000u || t < s_next) return;
    s_next = t + 5000u;
    UE_LOGI("[PIC] %s t=%llu: frame '%ls', held poster '%ls', wall poster '%ls'", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), PicName(frame).c_str(), PicName(held).c_str(),
            PicName(wall).c_str());
    if (t >= 140000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=zipcheck: HOST 30 s: each floppy class's default readWrites, and a spawned one's record run
// through the bound a client's put of it meets (floppy_disc::DiscLeafOk against prop_floppyDisc_C's default).
bool ZipMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "zipcheck";
    return v;
}

void ZipStep(bool host, uint64_t t) {
    static bool s_done = false;
    if (!host || s_done || t < 30000u) return;
    s_done = true;
    void* const me = coop::players::Registry::Get().Local();
    ue_wrap::FVector at{};
    if (me) E::TryGetActorLocation(me, at);
    at.X += 200.f;
    int32_t base = -1;
    ue_wrap::floppy_disc::ReadDefaultReadWrites(ue_wrap::object_index::ClassByName(L"prop_floppyDisc_C"), base);
    for (const wchar_t* c : {L"prop_floppyDisc_C", L"prop_floppyDisc_Wh_C", L"prop_floppyDisc_R_C", L"prop_floppyDisc_B_C",
                             L"prop_floppyDisc_Bl_C", L"prop_floppyDisc_G_C", L"prop_floppyDisc_O_C",
                             L"prop_floppyDisc_Y_C"}) {
        void* const cdo = R::FindClassDefaultObject(c);
        const int32_t off = cdo ? R::FindPropertyOffset(R::ClassOf(cdo), L"readWrites") : -1;
        const int32_t def = off >= 0 ? *reinterpret_cast<const int32_t*>(static_cast<const char*>(cdo) + off) : -1;
        const CR::Resolved rc = CR::ResolveClass(c, CR::AnyFamily(), CR::Load::Immediate);
        void* const a = rc.cls ? E::SpawnActor(rc.cls, at) : nullptr;
        ue_wrap::save_record::SaveRecord rec;
        const bool cap = a && ue_wrap::save_record::CaptureRecord(a, rec);
        const char* why = "";
        int32_t own = -1;
        ue_wrap::floppy_disc::ReadDefaultReadWrites(rc.cls, own);
        const bool ok = cap && ue_wrap::floppy_disc::DiscLeafOk(rec, own, &why);
        UE_LOGI("[ZIP] %ls: default readWrites %d (bound %d, the old bound %d); disc class %d; record captured %d, ints %d, readWrites %d, "
                "strings %d; a client's put passes %d (%s)",
                c, def, own, base, rc.cls && ue_wrap::floppy_disc::IsDiscClass(rc.cls) ? 1 : 0, cap ? 1 : 0,
                static_cast<int>(rec.ints.size()), !rec.ints.empty() && !rec.ints[0].empty() ? rec.ints[0][0] : -99,
                static_cast<int>(rec.strings.size()), ok ? 1 : 0, ok ? "ok" : why);
        at.Y += 40.f;
    }
    UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=grime: the bay window's dirt. HOST 40 s: its window's dirtify run six times. CLIENT slot 1,
// 50 s: its own dirtify run (refused). HOST 65 s: a sponge no one holds spawned; 70 s: the window's own cleanAtPoint
// with it, five dabs at the window's middle, which the stroke lane cannot send (as a thrown sponge's). Every peer, each
// 10 s from 35 s: its window's picture's size and hash, the picture written beside the log (`grime-<slot>.jpg`).
bool GrimeMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "grime";
    return v;
}

uint32_t GrimeFnv(const std::vector<uint8_t>& b) {
    uint32_t h = 2166136261u;
    for (uint8_t c : b) h = (h ^ c) * 16777619u;
    return h;
}

void GrimeStep(bool host, uint64_t t) {
    static int s_step = 0;
    static uint64_t s_next = 35000;
    void* const me = coop::players::Registry::Get().Local();
    void* const win = coop::window_stroke_sync::Window();
    const uint8_t slot = host ? 0 : static_cast<uint8_t>(coop::players::Registry::Get().LocalPeerId());
    auto call = [&](const wchar_t* fn) {
        ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(win), fn));
        return f.valid() && ue_wrap::Call(win, f);
    };
    if (!win) return;
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        int ran = 0;
        for (int i = 0; i < 6; ++i) ran += call(L"dirtify") ? 1 : 0;
        UE_LOGI("[GRIME] host: its window's dirtify run %d times", ran);
    }
    if (slot == 1 && s_step == 0 && t >= 50000u) {
        s_step = 1;
        UE_LOGI("[GRIME] client: its window's dirtify run (ran=%d)", call(L"dirtify") ? 1 : 0);
    }
    static void* s_sponge = nullptr;
    if (host && s_step == 1 && t >= 65000u) {
        s_step = 2;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(win, at);
        at.Z -= 300.f;
        const CR::Resolved rc = CR::ResolveClass(L"prop_sponge_C", CR::AnyFamily(), CR::Load::Immediate);
        s_sponge = rc.cls ? E::SpawnActor(rc.cls, at) : nullptr;
        UE_LOGI("[GRIME] host: a sponge spawned=%d", s_sponge ? 1 : 0);
    }
    if (host && s_step == 2 && t >= 70000u && s_sponge && R::IsLive(s_sponge)) {
        s_step = 3;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(win, at);
        void* const fn = R::FindDispatchFunctionCached(R::ClassOf(win), L"cleanAtPoint");
        const int32_t pw = R::FindPropertyOffset(R::ClassOf(s_sponge), L"power");
        int ran = 0;
        for (int i = 0; i < 5; ++i) {
            if (pw >= 0) *reinterpret_cast<float*>(static_cast<char*>(s_sponge) + pw) = 100.f;
            ue_wrap::ParamFrame f(fn);
            f.Set<void*>(L"sponge", s_sponge);
            f.Set<ue_wrap::FVector>(L"location", ue_wrap::FVector{at.X + 40.f * i, at.Y, at.Z});
            ran += f.valid() && ue_wrap::Call(win, f) ? 1 : 0;
        }
        UE_LOGI("[GRIME] host: the window's cleanAtPoint run %d times with an unheld sponge", ran);
    }
    if (t < s_next || t > 150000u) return;
    s_next = t + 10000u;
    std::vector<uint8_t> pic;
    const bool ok = ue_wrap::window_canvas::ReadImage(win, pic);
    UE_LOGI("[GRIME] %s t=%llu: its window's picture read=%d, %zu bytes, hash %08x", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), ok ? 1 : 0, pic.size(), GrimeFnv(pic));
    // Each peer's newest picture beside its log (`grime-<slot>.jpg`), to be compared by eye.
    if (ok) {
        char name[32];
        std::snprintf(name, sizeof(name), "grime-%u.jpg", static_cast<unsigned>(slot));
        if (FILE* f = std::fopen(name, "wb")) {
            std::fwrite(pic.data(), 1, pic.size(), f);
            std::fclose(f);
        }
    }
    if (host && t >= 140000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=rugs: rugs and stickers laid, and their custom pictures. HOST 40 s: a held custom rug
// (prop_rug_c_C), a laid custom rug (rug_c_C) and a sticker (sticker_C, the gamemode's first sticker) before it. CLIENT
// slot 1, 50 s: its own laid rug and sticker beside its body. Slot 1, 60 s and 65 s: picks the first custom rug picture
// on the held rug and the second on the laid rug nearest the host's body. HOST 80 s: picks the first on that rug. Every
// peer, each 5 s from 35 s (`[RUG]`): its laid rugs and stickers, their pictures, and the held rug's.
bool RugMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "rugs";
    return v;
}

// The gamemode's `names` list's `i`th entry, as a string.
std::wstring GmName(void* piece, const wchar_t* names, int i) {
    static R::InstanceOffset s_gm(L"gamemode");
    const int32_t go = piece ? s_gm.Of(piece) : -1;
    void* const gm = go >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(piece) + go) : nullptr;
    const int32_t no = gm ? R::FindPropertyOffset(R::ClassOf(gm), names) : -1;
    if (no < 0) return L"";
    struct Arr {
        R::FName* data;
        int32_t num, max;
    };
    const Arr* const a = reinterpret_cast<const Arr*>(static_cast<char*>(gm) + no);
    return i < a->num ? R::ToString(a->data[i]) : L"";
}

void* RugSpawn(const wchar_t* cls, const ue_wrap::FVector& at, const std::wstring& sticker) {
    const CR::Resolved rc = CR::ResolveClass(cls, CR::AnyFamily(), CR::Load::Immediate);
    void* const a = rc.cls ? E::BeginDeferredSpawn(rc.cls, at, {}) : nullptr;
    if (a && !sticker.empty()) {
        const int32_t off = R::FindPropertyOffset(R::ClassOf(a), L"name");
        if (off >= 0) ue_wrap::field_io::WriteFStringField(a, off, sticker);
    }
    return a && E::FinishDeferredSpawn(a, at, {}) ? a : nullptr;
}

std::wstring RugList(const wchar_t* cls, const wchar_t* field, bool fstr) {
    static void* found[64];
    const int n = ue_wrap::world_instances::Find(cls, found, 64);
    std::wstring out = std::to_wstring(n) + L"[";
    for (int i = 0; i < n; ++i) {
        const int32_t off = R::FindPropertyOffset(R::ClassOf(found[i]), field);
        std::wstring v = L"-";
        if (off >= 0) v = fstr ? ue_wrap::field_io::ReadFStringAt(found[i], off)
                               : R::ToString(*reinterpret_cast<R::FName*>(static_cast<char*>(found[i]) + off));
        out += (i ? L"," : L"") + v;
    }
    return out + L"]";
}

void RugStep(bool host, uint64_t t) {
    static int s_step = 0;
    void* const me = coop::players::Registry::Get().Local();
    coop::RemotePlayer* const hp = host ? nullptr : coop::players::Registry::Get().Puppet(0);
    void* const ref = host ? me : (hp ? hp->actor() : nullptr);
    void* const held = PicNearest(L"prop_rug_c_C", ref);
    void* const laid = PicNearest(L"rug_c_C", ref);
    const uint8_t slot = host ? 0 : static_cast<uint8_t>(coop::players::Registry::Get().LocalPeerId());
    auto before = [&](float fwd, float side) {
        ue_wrap::FVector at{};
        ue_wrap::FRotator rot{};
        E::TryGetActorLocation(me, at);
        E::TryGetActorRotation(me, rot);
        const float yaw = rot.Yaw * 0.0174532925f;
        return ue_wrap::FVector{at.X + fwd * std::cos(yaw) - side * std::sin(yaw),
                                at.Y + fwd * std::sin(yaw) + side * std::cos(yaw), at.Z - 80.f};
    };
    if (host && s_step == 0 && t >= 40000u && me) {
        s_step = 1;
        void* const a = RugSpawn(L"prop_rug_c_C", before(200.f, -150.f), L"");
        void* const b = RugSpawn(L"rug_c_C", before(250.f, 0.f), L"");
        const std::wstring stk = GmName(b, L"filenames_stickers", 0);
        void* const c = RugSpawn(L"sticker_C", before(200.f, 150.f), stk);
        UE_LOGI("[RUG] host: held rug %d, laid rug %d, sticker '%ls' %d", a ? 1 : 0, b ? 1 : 0, stk.c_str(), c ? 1 : 0);
    }
    if (slot == 1 && s_step == 0 && t >= 50000u && me && laid) {
        s_step = 1;
        void* const b = RugSpawn(L"rug_c_C", before(150.f, -100.f), L"");
        const std::wstring stk = GmName(laid, L"filenames_stickers", 1);
        void* const c = RugSpawn(L"sticker_C", before(150.f, 100.f), stk);
        UE_LOGI("[RUG] client: its own laid rug %d, sticker '%ls' %d", b ? 1 : 0, stk.c_str(), c ? 1 : 0);
    }
    std::wstring picked;
    if (slot == 1 && s_step == 1 && t >= 60000u && held) {
        s_step = 2;
        const bool ran = PicPick(held, L"filenames_rugs", L"rugs", 0, picked);
        UE_LOGI("[RUG] client: picked '%ls' for the held rug (ran=%d)", picked.c_str(), ran ? 1 : 0);
    }
    if (slot == 1 && s_step == 2 && t >= 65000u && laid) {
        s_step = 3;
        const bool ran = PicPick(laid, L"filenames_rugs", L"rugs", 1, picked);
        UE_LOGI("[RUG] client: picked '%ls' for the laid rug (ran=%d)", picked.c_str(), ran ? 1 : 0);
    }
    if (host && s_step == 1 && t >= 80000u && laid) {
        s_step = 2;
        const bool ran = PicPick(laid, L"filenames_rugs", L"rugs", 0, picked);
        UE_LOGI("[RUG] host: picked '%ls' for the laid rug (ran=%d)", picked.c_str(), ran ? 1 : 0);
    }
    static uint64_t s_next = 0;
    if (t < 35000u || t > 150000u || t < s_next) return;
    s_next = t + 5000u;
    UE_LOGI("[RUG] %s t=%llu: laid rugs %ls; stickers %ls; held rug '%ls'", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), RugList(L"rug_c_C", L"filename", false).c_str(),
            RugList(L"sticker_C", L"name", true).c_str(), PicName(held).c_str());
    if (host && t >= 140000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=atvsound: HOST 40 s: an ATV spawned; each of its engine audio components' spatialization and
// attenuation (its own override, its attenuation asset, or its sound's), logged (`[ATVSND]`).
bool AtvSoundMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "atvsound";
    return v;
}

int SndFlag(void* obj, const wchar_t* name) {
    int32_t off = -1;
    uint8_t mask = 0;
    if (!obj || !R::FindBoolProperty(R::ClassOf(obj), name, off, mask) || off < 0) return -1;
    return (static_cast<uint8_t*>(obj)[off] & mask) ? 1 : 0;
}

void* SndObj(void* obj, const wchar_t* name) {
    const int32_t off = obj ? R::FindPropertyOffset(R::ClassOf(obj), name) : -1;
    void* v = off >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(obj) + off) : nullptr;
    return v && R::IsLive(v) ? v : nullptr;
}

// An FSoundAttenuationSettings at `base`: whether it attenuates and spatializes, its falloff and its inner radius.
std::string SndSettings(void* st, const uint8_t* base) {
    if (!st || !base) return "-";
    auto boolAt = [&](const wchar_t* n) {
        int32_t off = -1;
        uint8_t mask = 0;
        return R::FindBoolProperty(st, n, off, mask) && off >= 0 ? ((base[off] & mask) ? 1 : 0) : -1;
    };
    auto floatAt = [&](const wchar_t* n) {
        const int32_t off = R::FindPropertyOffset(st, n);
        float v = -1.f;
        if (off >= 0) std::memcpy(&v, base + off, sizeof(v));
        return v;
    };
    const int32_t ext = R::FindPropertyOffset(st, L"AttenuationShapeExtents");
    float inner = -1.f;
    if (ext >= 0) std::memcpy(&inner, base + ext, sizeof(inner));
    char b[160];
    std::snprintf(b, sizeof(b), "attenuate=%d spatialize=%d falloff=%.0f cm inner=%.0f cm", boolAt(L"bAttenuate"),
                  boolAt(L"bSpatialize"), floatAt(L"FalloffDistance"), inner);
    return b;
}

void AtvSoundStep(bool host, uint64_t t) {
    static int s_step = 0;
    void* const me = coop::players::Registry::Get().Local();
    if (!host || !me) return;
    if (s_step == 0 && t >= 30000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        at.X += 400.f;
        const CR::Resolved rc = CR::ResolveClass(L"ATV_C", CR::AnyFamily(), CR::Load::Immediate);
        UE_LOGI("[ATVSND] an ATV spawned=%d", rc.cls && E::SpawnActor(rc.cls, at) ? 1 : 0);
    }
    void* const atv = First(L"ATV_C");
    if (s_step != 1 || t < 35000u || !atv) return;
    s_step = 2;
    for (const wchar_t* n : {L"audio_car_start_cue", L"audio_car_drive_loop", L"audio_car_drive_start",
                             L"audio_car_drive_brake", L"audio_car_turbo", L"audio_car_stop"}) {
        void* const comp = SndObj(atv, n);
        void* const sound = SndObj(comp, L"Sound");
        void* const asset = SndObj(comp, L"AttenuationSettings");
        void* const soundAsset = SndObj(sound, L"AttenuationSettings");
        const int32_t ovOff = comp ? R::FindPropertyOffset(R::ClassOf(comp), L"AttenuationOverrides") : -1;
        void* const st = comp ? R::PropertyInnerStruct(R::ClassOf(comp), L"AttenuationOverrides") : nullptr;
        const std::string ov = ovOff >= 0 ? SndSettings(st, static_cast<uint8_t*>(comp) + ovOff) : "-";
        void* const use = asset ? asset : soundAsset;
        const int32_t aOff = use ? R::FindPropertyOffset(R::ClassOf(use), L"Attenuation") : -1;
        void* const ast = use ? R::PropertyInnerStruct(R::ClassOf(use), L"Attenuation") : nullptr;
        const std::string as = aOff >= 0 ? SndSettings(ast, static_cast<uint8_t*>(use) + aOff) : "-";
        UE_LOGI("[ATVSND] %ls: comp=%d sound='%ls' spatialization=%d override=%d (override: %s); attenuation asset "
                "'%ls' from %s (%s)", n, comp ? 1 : 0, sound ? R::ToString(R::NameOf(sound)).c_str() : L"-",
                SndFlag(comp, L"bAllowSpatialization"), SndFlag(comp, L"bOverrideAttenuation"), ov.c_str(),
                use ? R::ToString(R::NameOf(use)).c_str() : L"-", asset ? "the component" : (soundAsset ? "the sound" : "none"),
                as.c_str());
    }
    UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=fill: a client's bucket fill judged by the host's water. HOST 40 s: an empty bucket upright in the
// water volume nearest the host (its bottom 15 cm under the surface, its own tick off, so only an ask fills it) and an empty
// one 3 m before the host on dry land. CLIENT slot 1, 45 s: beside the wet bucket; 55 s: its copy of it to 30 cm (the
// game's own fill as the client sees it); 65 s: back beside the dry bucket; 75 s: its copy of that to 25 cm. Every peer,
// each 5 s (`[FILL]`): both buckets' water.
bool FillMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "fill";
    return v;
}

void FillStep(bool host, uint64_t t) {
    static int s_step = 0;
    static ue_wrap::FVector s_wetAt{}, s_dryAt{};
    static bool s_placed = false;
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    auto nearestBucket = [&](const ue_wrap::FVector& at) -> void* {
        static void* found[64];
        const int n = ue_wrap::world_instances::Find(L"prop_bucket_C", found, 64);
        void* best = nullptr;
        float bestD = 1e18f;
        for (int i = 0; i < n; ++i) {
            ue_wrap::FVector b{};
            if (!R::IsLive(found[i]) || !E::TryGetActorLocation(found[i], b)) continue;
            const float d = (b.X - at.X) * (b.X - at.X) + (b.Y - at.Y) * (b.Y - at.Y) + (b.Z - at.Z) * (b.Z - at.Z);
            if (d < bestD) {
                bestD = d;
                best = found[i];
            }
        }
        return bestD < 300.f * 300.f ? best : nullptr;
    };
    auto height = [](void* b) {
        ue_wrap::bucket::Plain p;
        return b && ue_wrap::bucket::ReadPlain(b, p) ? p.height : -1.f;
    };
    // Where the host put them: the host logs them; a client finds the water volume and the host's start the same way.
    if (!s_placed && t >= 38000u) {
        ue_wrap::FVector at{};
        E::TryGetActorLocation(host ? me : (coop::players::Registry::Get().Puppet(0)
                                                ? coop::players::Registry::Get().Puppet(0)->actor() : nullptr), at);
        static void* vols[64];
        const int n = ue_wrap::world_instances::Find(L"waterVolume_C", vols, 64);
        float bestD = 1e18f;
        for (int i = 0; i < n; ++i) {
            const int32_t bo = R::FindPropertyOffset(R::ClassOf(vols[i]), L"Box");
            const int32_t dw = R::FindPropertyOffset(R::ClassOf(vols[i]), L"depth_w");
            void* const box = bo >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(vols[i]) + bo) : nullptr;
            ue_wrap::FVector c{};
            if (!box || dw < 0 || !E::TryGetComponentLocation(box, c)) continue;
            float surface = 0.f;
            std::memcpy(&surface, static_cast<char*>(vols[i]) + dw, sizeof(surface));
            const float d = (c.X - at.X) * (c.X - at.X) + (c.Y - at.Y) * (c.Y - at.Y);
            if (d < bestD) {
                bestD = d;
                s_wetAt = ue_wrap::FVector{c.X, c.Y, surface - 15.f};
            }
        }
        ue_wrap::FRotator rot{};
        E::TryGetActorRotation(host ? me : nullptr, rot);
        s_dryAt = ue_wrap::FVector{at.X + 300.f, at.Y, at.Z - 60.f};
        s_placed = n > 0;
        UE_LOGI("[FILL] %s: %d water volumes; the nearest's water at (%.0f,%.0f,%.0f); dry spot (%.0f,%.0f,%.0f)",
                host ? "host" : "client", n, s_wetAt.X, s_wetAt.Y, s_wetAt.Z, s_dryAt.X, s_dryAt.Y, s_dryAt.Z);
    }
    if (!s_placed) return;
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        const CR::Resolved rc = CR::ResolveClass(L"prop_bucket_C", CR::AnyFamily(), CR::Load::Immediate);
        for (int i = 0; i < 2; ++i) {
            void* const b = rc.cls ? E::SpawnActor(rc.cls, i == 0 ? s_wetAt : s_dryAt) : nullptr;
            if (!b) continue;
            E::SetActorTickEnabled(b, false);
            const int32_t mo = R::FindPropertyOffset(R::ClassOf(b), L"StaticMesh");
            void* const mesh = mo >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(b) + mo) : nullptr;
            if (mesh) E::SetComponentSimulatePhysics(mesh, false);
            ue_wrap::bucket::WritePlain(b, 0.f, 0, 0.f, false, false);
            coop::bucket_sync::MarkDirty(b);
        }
        UE_LOGI("[FILL] host: a wet and a dry bucket spawned, empty, their own ticks off");
    }
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    // The teleport refuses a place in water: the body is snapped there, again each tick through the wet phase so its
    // movement neither carries it off nor lets it fall through.
    if (slot1 && t >= 45000u && t < 64000u) {
        const ue_wrap::FVector to{s_wetAt.X + 150.f, s_wetAt.Y, s_wetAt.Z + 100.f};
        const bool ok = E::TeleportTo(me, to, {}) || E::SetActorLocation(me, to);
        if (s_step == 0) {
            UE_LOGI("[FILL] client: beside the wet bucket ok=%d", ok ? 1 : 0);
            s_step = 1;
        }
    }
    if (slot1 && s_step == 1 && t >= 55000u) {
        s_step = 2;
        void* const b = nearestBucket(s_wetAt);
        UE_LOGI("[FILL] client: its copy of the wet bucket to 30 (found=%d)",
                b && ue_wrap::bucket::WritePlain(b, 30.f, 0, 0.f, false, false) ? 1 : 0);
    }
    if (slot1 && s_step == 2 && t >= 65000u) {
        s_step = 3;
        const ue_wrap::FVector to{s_dryAt.X + 150.f, s_dryAt.Y, s_dryAt.Z + 100.f};
        UE_LOGI("[FILL] client: beside the dry bucket ok=%d", E::TeleportTo(me, to, {}) ? 1 : 0);
    }
    if (slot1 && s_step == 3 && t >= 75000u) {
        s_step = 4;
        void* const b = nearestBucket(s_dryAt);
        UE_LOGI("[FILL] client: its copy of the dry bucket to 25 (found=%d)",
                b && ue_wrap::bucket::WritePlain(b, 25.f, 0, 0.f, false, false) ? 1 : 0);
    }
    // HOST: each frame, a drop of the wet bucket's water names what its Sphere overlaps (the game's splash takes 1-2 cm off
    // a bucket over 10 cm when anything enters the sphere).
    static float s_lastWet = -1.f;
    if (host && s_step >= 1) {
        void* const wet = nearestBucket(s_wetAt);
        const float h = height(wet);
        if (wet && s_lastWet >= 0.f && std::fabs(h - s_lastWet) > 0.01f) {
            const int32_t so = R::FindPropertyOffset(R::ClassOf(wet), L"Sphere");
            void* const sphere = so >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(wet) + so) : nullptr;
            std::wstring names;
            ue_wrap::ParamFrame f(sphere ? R::FindDispatchFunctionCached(R::ClassOf(sphere), L"GetOverlappingActors")
                                         : nullptr);
            if (f.valid() && ue_wrap::Call(sphere, f)) {
                struct Arr {
                    void** data;
                    int32_t num, max;
                };
                const Arr a = f.Get<Arr>(L"OverlappingActors");
                ue_wrap::FVector wa{};
                E::TryGetActorLocation(wet, wa);
                for (int32_t i = 0; i < a.num && a.data; ++i) {
                    if (!R::IsLive(a.data[i])) continue;
                    ue_wrap::FVector oa{};
                    E::TryGetActorLocation(a.data[i], oa);
                    const float d = std::sqrt((oa.X - wa.X) * (oa.X - wa.X) + (oa.Y - wa.Y) * (oa.Y - wa.Y) +
                                              (oa.Z - wa.Z) * (oa.Z - wa.Z));
                    names += (names.empty() ? L"" : L", ") + R::ToString(R::NameOf(R::ClassOf(a.data[i]))) +
                             (a.data[i] == wet ? L" (itself)" : L" (another, " + std::to_wstring(static_cast<int>(d)) + L" cm)");
                }
                if (a.data) R::EngineFree(a.data);
            }
            UE_LOGI("[FILL] host: the wet bucket's water went %.1f -> %.1f; its sphere overlaps [%ls]", s_lastWet, h,
                    names.c_str());
        }
        s_lastWet = h;
    }
    static uint64_t s_next = 0;
    if (t < 42000u || t > 120000u || t < s_next) return;
    s_next = t + 5000u;
    UE_LOGI("[FILL] %s t=%llu: wet bucket %.1f, dry bucket %.1f", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), height(nearestBucket(s_wetAt)), height(nearestBucket(s_dryAt)));
    if (host && t >= 110000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=mopdip: whether a client's mop gets wet from a bucket each press. HOST 40 s: a full bucket 1.5 m
// before it (its own tick on). CLIENT slot 1, 48 s: a mop in its hand; from 52 s it looks at the bucket every frame, and
// each 3 s from 55 s (ten presses) its mop is made dry (`power` 0) and pressed on the bucket through the mop's own
// playerHandUse_LMB. 2.5 s after each press (`[MOP]`): the mop's power and both copies' water.
bool MopMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "mopdip";
    return v;
}

void MopStep(bool host, uint64_t t) {
    static int s_step = 0;
    static int s_press = 0;
    static float s_before = 0.f;
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    void* const bucket = First(L"prop_bucket_C");
    auto water = [](void* b) {
        ue_wrap::bucket::Plain p;
        return b && ue_wrap::bucket::ReadPlain(b, p) ? p.height : -1.f;
    };
    static R::InstanceOffset s_holding(L"holding_actor");
    static R::InstanceOffset s_power(L"power");
    auto held = [&]() -> void* {
        const int32_t off = s_holding.Of(me);
        void* const h = off >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(me) + off) : nullptr;
        return h && R::IsLive(h) ? h : nullptr;
    };
    auto power = [&](void* mop) -> float* {
        const int32_t off = mop ? s_power.Of(mop) : -1;
        return off >= 0 ? reinterpret_cast<float*>(static_cast<char*>(mop) + off) : nullptr;
    };
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        ue_wrap::FRotator rot{};
        E::TryGetActorLocation(me, at);
        E::TryGetActorRotation(me, rot);
        const float yaw = rot.Yaw * 0.0174532925f;
        const ue_wrap::FVector to{at.X + 150.f * std::cos(yaw), at.Y + 150.f * std::sin(yaw), at.Z - 60.f};
        const CR::Resolved rc = CR::ResolveClass(L"prop_bucket_C", CR::AnyFamily(), CR::Load::Immediate);
        void* const b = rc.cls ? E::SpawnActor(rc.cls, to) : nullptr;
        if (b) {
            ue_wrap::bucket::WritePlain(b, 38.f, 0, 0.f, false, false);
            ue_wrap::bucket::CallUpd(b);
            coop::bucket_sync::MarkDirty(b);
        }
        UE_LOGI("[MOP] host: a full bucket spawned=%d", b ? 1 : 0);
    }
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    if (!slot1) {
        static uint64_t s_next = 0;
        if (host && t >= 45000u && t >= s_next && t <= 95000u) {
            s_next = t + 5000u;
            UE_LOGI("[MOP] host t=%llu: its bucket %.1f", static_cast<unsigned long long>(t / 1000u), water(bucket));
        }
        if (host && t >= 96000u && s_step == 1) {
            s_step = 2;
            UE_LOGI("[ENTITY] done");
        }
        return;
    }
    if (s_step == 0 && t >= 48000u) {
        s_step = 1;
        UE_LOGI("[MOP] client: a mop in hand ok=%d",
                coop::dev::drill_hand::TakeIntoHandNow(L"mop", L"prop_mop_C") ? 1 : 0);
    }
    // VOTVCOOP_MOPDIP_AWAY=1: the view turns from the bucket in the frame after each press and back 1.5 s later, so the
    // grant's replay of the click traces past it.
    static const bool s_away = coop::config::ReadEnv("VOTVCOOP_MOPDIP_AWAY") == "1";
    static uint64_t s_awayUntil = 0;
    ue_wrap::FVector eye{}, b{};
    if (t >= 52000u && bucket && E::TryGetActorLocation(bucket, b) && E::ReadMainPlayerCameraLocation(me, eye)) {
        ue_wrap::FRotator look = coop::director::LookAt(eye, ue_wrap::FVector{b.X, b.Y, b.Z + 20.f});
        if (t < s_awayUntil) look.Yaw += 180.f;
        E::SetControlRotation(E::GetController(me), look);
    }
    const uint64_t pressAt = 55000u + 3000u * static_cast<uint64_t>(s_press);
    if (s_press < 10 && s_step == 1 && t >= pressAt) {
        void* const mop = held();
        if (float* const pw = power(mop)) *pw = 0.f;
        s_before = water(bucket);
        const bool ran = mop && ue_wrap::bucket::CallHandUseLmb(mop, me);
        if (s_away) s_awayUntil = t + 1500u;
        UE_LOGI("[MOP] client: press %d (held %ls, ran=%d), its bucket %.1f", s_press + 1,
                mop ? R::ToString(R::NameOf(R::ClassOf(mop))).c_str() : L"nothing", ran ? 1 : 0, s_before);
        s_step = 2;
    }
    if (s_step == 2 && t >= pressAt + 2500u) {
        void* const mop = held();
        const float* const pw = power(mop);
        const float now = water(bucket);
        UE_LOGI("[MOP] client: press %d -> mop power %.2f (%s), its bucket %.1f -> %.1f (%.1f taken)", s_press + 1,
                pw ? *pw : -1.f, pw && *pw > 0.f ? "wet" : "DRY", s_before, now, s_before - now);
        ++s_press;
        s_step = 1;
    }
}

// VOTVCOOP_ENTITY_PROBE=bombbox: a client opens the Arirals' bomb box. HOST 40 s: a bomb box 2.5 m before it. CLIENT
// slot 1, 55 s: its copy opened with action 4 (the box's own actionOptionIndex, as the player's press calls it). Every
// peer, each 5 s from 42 s (`[BOMB]`): how many bomb boxes stand in its world.
bool BombMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "bombbox";
    return v;
}

void BombStep(bool host, uint64_t t) {
    static int s_step = 0;
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        ue_wrap::FRotator rot{};
        E::TryGetActorLocation(me, at);
        E::TryGetActorRotation(me, rot);
        const float yaw = rot.Yaw * 0.0174532925f;
        const ue_wrap::FVector to{at.X + 250.f * std::cos(yaw), at.Y + 250.f * std::sin(yaw), at.Z - 40.f};
        const CR::Resolved rc = CR::ResolveClass(L"prop_bombbox_C", CR::AnyFamily(), CR::Load::Immediate);
        UE_LOGI("[BOMB] host: a bomb box spawned=%d", rc.cls && E::SpawnActor(rc.cls, to) ? 1 : 0);
    }
    void* const box = First(L"prop_bombbox_C");
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1 && s_step == 0 && t >= 55000u && box) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(box, at);
        UE_LOGI("[BOMB] client: opened its bomb box copy (ran=%d)",
                ue_wrap::prop_use::CallActionOptionIndex(box, me, nullptr, at, 4, nullptr) ? 1 : 0);
    }
    static uint64_t s_next = 0;
    if (t < 42000u || t > 100000u || t < s_next) return;
    s_next = t + 5000u;
    static void* found[16];
    UE_LOGI("[BOMB] %s t=%llu: %d bomb boxes", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u),
            ue_wrap::world_instances::Find(L"prop_bombbox_C", found, 16));
    if (host && t >= 95000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=skinmsg: the skin change line and the host's switch for it. CLIENT slot 1, 50 s: changes its skin
// (the menu's own announce). HOST 60 s: turns chat.skin_changes off. CLIENT slot 1, 70 s: changes its skin again. Each
// peer's handshake log says whether it showed the line.
bool SkinMsgMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "skinmsg";
    return v;
}

void SkinMsgStep(coop::net::Session& session, bool host, uint64_t t) {
    static int s_step = 0;
    const auto& skins = coop::skins::Entries();
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    if (slot1 && (s_step == 0 || s_step == 1) && t >= (s_step == 0 ? 50000u : 70000u) && skins.size() >= 2) {
        const std::string& name = skins[s_step].name;
        coop::player_handshake::AnnounceLocalSkin(session, name);
        UE_LOGI("[SKIN] client: changed its skin to '%s'", name.c_str());
        ++s_step;
    }
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        coop::config::SetValue(::coop::config_registry::rows::chat_skin_changes, "0");
        UE_LOGI("[SKIN] host: chat.skin_changes off");
    }
    if (host && s_step == 1 && t >= 90000u) {
        s_step = 2;
        coop::config::SetValue(::coop::config_registry::rows::chat_skin_changes, "1");
        UE_LOGI("[ENTITY] done");
    }
}

// VOTVCOOP_ENTITY_PROBE=fog: the rolling fog's density on every peer. HOST 40 s: the day-night cycle's own spawnFog.
// Every peer, each 5 s from 45 s (`[FOG]`): its fog controller's time, alpha, phase, duration and strength, and the
// cycle's thickFog that they make.
bool FogMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "fog";
    return v;
}

void FogStep(bool host, uint64_t t) {
    static int s_step = 0;
    void* const gm = ue_wrap::world_singleton::Gamemode();
    const int32_t co = gm ? R::FindPropertyOffset(R::ClassOf(gm), L"daynightCycle") : -1;
    void* const cycle = co >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(gm) + co) : nullptr;
    if (!cycle || !R::IsLive(cycle)) return;
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(cycle), L"spawnFog"));
        UE_LOGI("[FOG] host: the cycle's spawnFog ran=%d", f.valid() && ue_wrap::Call(cycle, f) ? 1 : 0);
    }
    static uint64_t s_next = 0;
    if (t < 45000u || t > 120000u || t < s_next) return;
    s_next = t + 5000u;
    auto fl = [](void* o, const wchar_t* n) {
        const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), n) : -1;
        float v = -1.f;
        if (off >= 0) std::memcpy(&v, static_cast<char*>(o) + off, sizeof(v));
        return v;
    };
    const int32_t eo = R::FindPropertyOffset(R::ClassOf(cycle), L"fogEventObject");
    void* const fog = eo >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(cycle) + eo) : nullptr;
    const bool live = fog && R::IsLive(fog);
    UE_LOGI("[FOG] %s t=%llu: thickFog %.4f; controller %d time %.3f alpha %.4f phase %.1f duration %.1f strength %.3f",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), fl(cycle, L"thickFog"), live ? 1 : 0,
            live ? fl(fog, L"time") : 0.f, live ? fl(fog, L"alpha") : 0.f, live ? fl(fog, L"fogphase") : 0.f,
            live ? fl(fog, L"duration") : 0.f, live ? fl(fog, L"strength") : 0.f);
    if (host && t >= 115000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=fridge: the basement fridge's knocks. HOST 45 s: its startKnocking (the big knock); 70 s: its
// knockamount to 3; 71 s: its knockObscurity (the quiet knock). The fridge knock lane says what each peer sent and played.
bool FridgeMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "fridge";
    return v;
}

void FridgeStep(bool host, uint64_t t) {
    static int s_step = 0;
    if (!host) return;
    void* const fridge = First(L"fridgeGlow_C");
    if (!fridge) return;
    auto call = [&](const wchar_t* fn) {
        ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(fridge), fn));
        return f.valid() && ue_wrap::Call(fridge, f);
    };
    if (s_step == 0 && t >= 45000u) {
        s_step = 1;
        UE_LOGI("[FRIDGE] host: startKnocking ran=%d", call(L"startKnocking") ? 1 : 0);
    }
    if (s_step == 1 && t >= 70000u) {   // as props pushed against its door would, a second before its timer
        s_step = 2;
        const int32_t off = R::FindPropertyOffset(R::ClassOf(fridge), L"knockamount");
        if (off >= 0) *reinterpret_cast<int32_t*>(static_cast<char*>(fridge) + off) = 3;
    }
    if (s_step == 2 && t >= 71000u) {
        s_step = 3;
        UE_LOGI("[FRIDGE] host: knockObscurity ran=%d", call(L"knockObscurity") ? 1 : 0);
    }
    if (s_step == 3 && t >= 85000u) {
        s_step = 4;
        UE_LOGI("[ENTITY] done");
    }
}

// VOTVCOOP_ENTITY_PROBE=camwatch: a camera's green light follows whoever watches it. The camera is the one of smallest
// key on every peer. CLIENT slot 1: 50 s its laptop added to the viewport, on its cameras panel, the camera picked
// through the laptop's own setCam; 58 s its light button clicked; 65 s the panel switched away; 75 s back; 115 s the laptop taken from the viewport.
// Every peer, each 3 s from 45 s (`[CAMW]`): the camera's `spec`.
bool CamWatchMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "camwatch";
    return v;
}

void CamWatchStep(bool host, uint64_t t) {
    namespace SC = ue_wrap::security_camera;
    static int s_step = 0;
    static void* found[64];
    void* cam = nullptr;
    std::wstring best;
    for (const wchar_t* cls : {L"prop_camera_bad_C", L"prop_camera_C", L"prop_camera_good_C", L"prop_camera_ultra_C",
                               L"prop_camera_s_C", L"prop_camera_cursed_C"}) {
        const int n = ue_wrap::world_instances::Find(cls, found, 64);
        for (int i = 0; i < n; ++i) {
            const std::wstring k = coop::interactable_sync::CameraKeyOf(found[i]);
            static int s_listed = 0;
            if (t >= 45000u && s_listed < 12) {
                ++s_listed;
                ue_wrap::FVector at{};
                E::TryGetActorLocation(found[i], at);
                void* owner = nullptr;
                ue_wrap::engine::GetAttachParentActor(found[i], owner);
                UE_LOGI("[CAMW] %s: %ls key '%ls' at (%.0f,%.0f,%.0f) on %ls (eid %u)", host ? "host" : "client", cls,
                        k.c_str(), at.X, at.Y, at.Z, owner ? R::ToString(R::NameOf(R::ClassOf(owner))).c_str() : L"-",
                        owner ? static_cast<unsigned>(coop::element::Registry::Get().EidForActor(owner)) : 0u);
            }
            // A Kerfur's camera first (keyed by its Omega), the hardest to name; else the smallest key.
            const bool kerf = k.rfind(L"kerfur:", 0) == 0, bestKerf = best.rfind(L"kerfur:", 0) == 0;
            if (!k.empty() && (best.empty() || (kerf && !bestKerf) || (kerf == bestKerf && k < best))) {
                best = k;
                cam = found[i];
            }
        }
    }
    void* const w = SC::LaptopWidget();
    auto call0 = [](void* o, const wchar_t* fn) {
        ue_wrap::ParamFrame f(o ? R::FindDispatchFunctionCached(R::ClassOf(o), fn) : nullptr);
        return f.valid() && ue_wrap::Call(o, f);
    };
    auto field = [](void* o, const wchar_t* name) -> void* {
        const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), name) : -1;
        return off >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(o) + off) : nullptr;
    };
    auto show = [&](bool cams) {
        void* const sw = field(w, L"switcher");
        if (!sw) return false;
        if (cams) {
            ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(sw), L"SetActiveWidget"));
            return f.valid() && f.Set<void*>(L"Widget", field(w, L"canvas_cams")) && ue_wrap::Call(sw, f);
        }
        ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(sw), L"SetActiveWidgetIndex"));
        return f.valid() && f.Set<int32_t>(L"Index", 0) && ue_wrap::Call(sw, f);
    };
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    if (slot1 && w && cam) {
        if (s_step == 0 && t >= 50000u) {
            s_step = 1;
            ue_wrap::ParamFrame add(R::FindDispatchFunctionCached(R::ClassOf(w), L"AddToViewport"));
            const bool added = add.valid() && ue_wrap::Call(w, add);
            ue_wrap::ParamFrame pick(R::FindDispatchFunctionCached(R::ClassOf(w), L"setCam"));
            const bool picked = pick.valid() && pick.Set<void*>(L"cam", cam) && ue_wrap::Call(w, pick);
            UE_LOGI("[CAMW] client: laptop open=%d, cameras panel=%d, picked '%ls'=%d", added ? 1 : 0, show(true) ? 1 : 0,
                    best.c_str(), picked ? 1 : 0);
        }
        if (s_step == 1 && t >= 55000u) {   // at the base laptop, as a player at its screen stands
            s_step = 11;
            void* const laptop = ue_wrap::laptop::Instance();
            ue_wrap::FVector at{};
            ue_wrap::FRotator rot{};
            bool ok = laptop && E::TryGetActorLocation(laptop, at) && E::TryGetActorRotation(laptop, rot);
            const float yaw = rot.Yaw * 0.0174532925f;   // 1.2 m before its screen, standing height
            const ue_wrap::FVector to{at.X + 120.f * std::cos(yaw), at.Y + 120.f * std::sin(yaw), at.Z + 60.f};
            ok = ok && E::TeleportTo(coop::players::Registry::Get().Local(), to, {});
            UE_LOGI("[CAMW] client: before the base laptop at (%.0f,%.0f,%.0f) yaw %.0f -> (%.0f,%.0f,%.0f) ok=%d", at.X,
                    at.Y, at.Z, rot.Yaw, to.X, to.Y, to.Z, ok ? 1 : 0);
        }
        if (s_step == 11 && t >= 58000u) {   // the camera panel's light button, as the player clicks it
            s_step = 10;
            UE_LOGI("[CAMW] client: the light button clicked=%d", SC::CallLaptopLightClick(w) ? 1 : 0);
        }
        if (s_step == 10 && t >= 65000u) {
            s_step = 2;
            UE_LOGI("[CAMW] client: another panel=%d", show(false) ? 1 : 0);
        }
        if (s_step == 2 && t >= 75000u) {
            s_step = 3;
            UE_LOGI("[CAMW] client: the cameras panel again=%d", show(true) ? 1 : 0);
        }
        if (s_step == 3 && t >= 115000u) {
            s_step = 4;
            UE_LOGI("[CAMW] client: laptop closed=%d", call0(w, L"RemoveFromParent") ? 1 : 0);
        }
    }
    static uint64_t s_next = 0;
    if (t < 45000u || t > 130000u || t < s_next) return;
    s_next = t + 3000u;
    bool spec = false, light = false;
    const bool read = cam && SC::ReadWatched(cam, spec);
    if (cam) SC::ReadLight(cam, light);
    UE_LOGI("[CAMW] %s t=%llu: camera '%ls' watched=%d light=%d (read=%d)", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), best.c_str(), spec ? 1 : 0, light ? 1 : 0, read ? 1 : 0);
    if (host && t >= 127000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=sndpath: HOST 30 s: the Ariral follower's and the door's classes loaded; every loaded sound whose
// name holds "alien", "slap", "hack" or "punch" said with its object path (`[SND]`).
bool SndPathMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "sndpath";
    return v;
}

void SndPathStep(bool host, uint64_t t) {
    static bool s_done = false;
    if (!host || s_done || t < 30000u) return;
    s_done = true;
    for (const wchar_t* c : {L"npc_arirFollower_C", L"arirSlapper_C", L"door_C"})
        UE_LOGI("[SND] class %ls loaded=%d", c, CR::ResolveClass(c, CR::AnyFamily(), CR::Load::Immediate).cls ? 1 : 0);
    for (const wchar_t* cls : {L"SoundCue", L"SoundWave"})
        for (void* o : R::FindObjectsByClass(cls)) {
            if (!o) continue;
            std::wstring n = R::ToString(R::NameOf(o));
            std::wstring low = n;
            for (wchar_t& ch : low) ch = static_cast<wchar_t>(towlower(ch));
            if (low.find(L"alien") != std::wstring::npos || low.find(L"slap") != std::wstring::npos ||
                low.find(L"hack") != std::wstring::npos || low.find(L"punch") != std::wstring::npos || low == L"eat" ||
                low == L"swing" || low.find(L"argemus") != std::wstring::npos || low.find(L"kerfur2meow") != std::wstring::npos)
                UE_LOGI("[SND] %ls %ls", cls, ue_wrap::object_path::Of(o).c_str());
        }
    UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=camaim: a camera turned by one player points the same way on every peer. The camera is the
// one of smallest key. CLIENT slot 1: 50 s setAngle(30, -10, 60) on its copy; 60 s ten addAngle(2, 0, 0), one a tick.
// HOST: 75 s setAngle(-20, 5, 80). Every peer, each 5 s from 45 s to 100 s (`[CAMA]`): the camera's rot_x, rot_y, zoom.
bool CamAimMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "camaim";
    return v;
}

void CamAimStep(bool host, uint64_t t) {
    namespace SC = ue_wrap::security_camera;
    static int s_step = 0, s_adds = 0;
    void* cam = nullptr;
    std::wstring best;
    for (const wchar_t* cls : {L"prop_camera_bad_C", L"prop_camera_C", L"prop_camera_good_C", L"prop_camera_ultra_C"}) {
        static void* found[64];
        const int n = ue_wrap::world_instances::Find(cls, found, 64);
        for (int i = 0; i < n; ++i) {
            const std::wstring k = coop::interactable_sync::CameraKeyOf(found[i]);
            if (!k.empty() && (best.empty() || k < best)) {
                best = k;
                cam = found[i];
            }
        }
    }
    auto angle = [&](const wchar_t* fn, float x, float y, float z) {
        ue_wrap::ParamFrame f(cam ? R::FindDispatchFunctionCached(R::ClassOf(cam), fn) : nullptr);
        return f.valid() && f.Set<float>(L"rot_x", x) && f.Set<float>(L"rot_y", y) && f.Set<float>(L"zoom", z) &&
               ue_wrap::Call(cam, f);
    };
    auto field = [&](const wchar_t* name) {
        const int32_t off = cam ? R::FindPropertyOffset(R::ClassOf(cam), name) : -1;
        return off >= 0 ? *reinterpret_cast<const float*>(static_cast<const char*>(cam) + off) : -999.f;
    };
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    if (cam && slot1 && s_step == 0 && t >= 50000u) {
        s_step = 1;
        UE_LOGI("[CAMA] client: setAngle(30, -10, 60) on '%ls'=%d", best.c_str(), angle(L"setAngle", 30.f, -10.f, 60.f) ? 1 : 0);
    }
    if (cam && slot1 && s_step == 1 && t >= 60000u && s_adds < 10) {
        ++s_adds;
        const bool ok = angle(L"addAngle", 2.f, 0.f, 0.f);
        if (s_adds == 10) UE_LOGI("[CAMA] client: ten addAngle(2, 0, 0), the last=%d", ok ? 1 : 0);
    }
    if (cam && host && s_step == 0 && t >= 75000u) {
        s_step = 1;
        UE_LOGI("[CAMA] host: setAngle(-20, 5, 80) on '%ls'=%d", best.c_str(), angle(L"setAngle", -20.f, 5.f, 80.f) ? 1 : 0);
    }
    // Both at once: slot 1 from 100 s turns the camera by -1 a tick for sixty ticks; the host, from 100 s, takes the
    // camera's rot_x and starts turning it by +1 a tick for sixty ticks the moment slot 1's turn arrives (rot_x below
    // what it took), so the two turns overlap. 8 s after each starts it says where the camera points (`final`), and
    // slot 2 at 140 s: the three must agree.
    static int s_both = 0, s_bothTicks = 0;
    static uint64_t s_bothAt = 0;
    static float s_base = 0.f;
    if (cam && (host || slot1) && t >= 100000u) {
        if (s_both == 0 && host && s_base == 0.f) s_base = field(L"rot_x") + 1000.f;   // +1000: taken
        const bool go = slot1 ? true : (s_base != 0.f && field(L"rot_x") < s_base - 1000.f - 0.5f);
        if (s_both == 0 && go) {
            s_both = 1;
            s_bothAt = t;
            UE_LOGI("[CAMA] %s: turning at once from rot_x=%.1f", host ? "host" : "client", field(L"rot_x"));
        }
        if (s_both == 1 && s_bothTicks < 60) {
            ++s_bothTicks;
            angle(L"addAngle", host ? 1.f : -1.f, 0.f, 0.f);
        }
        if (s_both == 1 && t >= s_bothAt + 8000u) {
            s_both = 2;
            UE_LOGI("[CAMA] %s final: camera '%ls' rot_x=%.1f rot_y=%.1f zoom=%.1f", host ? "host" : "client",
                    best.c_str(), field(L"rot_x"), field(L"rot_y"), field(L"zoom"));
        }
        if (host && s_both == 2 && t >= s_bothAt + 60000u) {
            s_both = 3;
            UE_LOGI("[CAMA] host final again: rot_x=%.1f", field(L"rot_x"));
            UE_LOGI("[ENTITY] done");
        }
    }
    if (cam && !host && !slot1 && t >= 100000u) {
        static bool s_said = false;
        static uint64_t s_at = 0;
        if (!s_at) s_at = t + 20000u;
        if (!s_said && t >= s_at) {
            s_said = true;
            UE_LOGI("[CAMA] client2 final: camera '%ls' rot_x=%.1f rot_y=%.1f zoom=%.1f", best.c_str(), field(L"rot_x"),
                    field(L"rot_y"), field(L"zoom"));
        }
    }
    static uint64_t s_next = 0;
    if (t < 45000u || t > 100000u || t < s_next) return;
    s_next = t + 5000u;
    UE_LOGI("[CAMA] %s t=%llu: camera '%ls' rot_x=%.1f rot_y=%.1f zoom=%.1f", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), best.c_str(), field(L"rot_x"), field(L"rot_y"), field(L"zoom"));
}

// VOTVCOOP_ENTITY_PROBE=uidump: HOST 40 s: every loaded widget or Blueprint class whose name holds one of
// VOTVCOOP_UIDUMP_MATCH's comma-separated words, its functions as text, one file per class into VOTVCOOP_UIDUMP_DIR
// (`[UID]`). Widgets are WidgetBlueprintGeneratedClass, which the class dump's every-class walk does not list.
bool UiDumpMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "uidump";
    return v;
}

void UiDumpStep(bool host, uint64_t t) {
    static bool s_done = false;
    if (!host || s_done || t < 40000u) return;
    s_done = true;
    const std::string dir = coop::config::ReadEnv("VOTVCOOP_UIDUMP_DIR");
    std::vector<std::wstring> words;
    {
        std::stringstream ss(coop::config::ReadEnv("VOTVCOOP_UIDUMP_MATCH"));
        std::string w;
        while (std::getline(ss, w, ',')) words.emplace_back(w.begin(), w.end());
    }
    size_t n = 0;
    for (const wchar_t* kind : {L"WidgetBlueprintGeneratedClass", L"BlueprintGeneratedClass"})
        for (void* cls : R::FindObjectsByClass(kind)) {
            const std::wstring name = R::ToString(R::NameOf(cls));
            std::wstring low = name;
            for (wchar_t& ch : low) ch = static_cast<wchar_t>(towlower(ch));
            bool hit = false;
            for (const std::wstring& w : words) hit = hit || (!w.empty() && low.find(w) != std::wstring::npos);
            if (!hit || dir.empty()) continue;
            std::ofstream out(dir + "/" + std::string(name.begin(), name.end()) + ".txt", std::ios::binary | std::ios::trunc);
            for (const R::ObjectRef& o : R::ChildObjectsOf(cls)) {
                if (o.className != L"Function") continue;
                const ue_wrap::script_fingerprint::Result fr = ue_wrap::script_fingerprint::Of(o.object);
                out << "=== " << std::string(o.name.begin(), o.name.end()) << '\n' << fr.text << '\n';
            }
            ++n;
            UE_LOGI("[UID] %ls %ls", kind, ue_wrap::object_path::Of(cls).c_str());
        }
    UE_LOGI("[UID] %zu class(es) written", n);
    UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=bagpile: a chip pile the host bags is gone on every peer. HOST 60 s: the three chip piles
// nearest its player and the three farthest are destroyed as a garbage bag's use destroys the pile it hit
// (K2_DestroyActor), their places logged (`[BAGP] host bagged`). Every peer, each 15 s from 40 s: every chip pile by
// place (`[BAGP]`), so a bagged place still listed on a peer is a pile left there.
bool BagPileMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "bagpile";
    return v;
}

void BagPileStep(bool host, uint64_t t) {
    static int s_step = 0;
    auto piles = [] {
        std::vector<void*> out;
        for (void* o : R::FindObjectsByClass(L"actorChipPile_C"))
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) out.push_back(o);
        return out;
    };
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        void* const me = coop::players::Registry::Get().Local();
        ue_wrap::FVector mine{};
        if (!me || !ue_wrap::engine::TryGetActorLocation(me, mine)) return;
        std::vector<std::pair<float, void*>> byDist;
        for (void* pile : piles()) {
            ue_wrap::FVector at{};
            if (!ue_wrap::engine::TryGetActorLocation(pile, at)) continue;
            const float d = std::sqrt((at.X - mine.X) * (at.X - mine.X) + (at.Y - mine.Y) * (at.Y - mine.Y));
            byDist.emplace_back(d, pile);
        }
        std::sort(byDist.begin(), byDist.end());
        std::vector<void*> pick;
        for (size_t i = 0; i < byDist.size() && i < 3; ++i) pick.push_back(byDist[i].second);
        for (size_t i = byDist.size(); i > 3 && i > byDist.size() - 3; --i) pick.push_back(byDist[i - 1].second);
        UE_LOGI("[BAGP] host: %zu chip piles, %zu picked", byDist.size(), pick.size());
        for (void* pile : pick) {
            ue_wrap::FVector at{};
            ue_wrap::engine::TryGetActorLocation(pile, at);
            ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(pile), L"K2_DestroyActor"));
            const bool ok = f.valid() && ue_wrap::Call(pile, f);
            UE_LOGI("[BAGP] host bagged (%.0f,%.0f,%.0f) ok=%d", at.X, at.Y, at.Z, ok ? 1 : 0);
        }
    }
    static uint64_t s_next = 0;
    if (t < 40000u || t < s_next) return;
    s_next = t + 15000u;
    size_t n = 0;
    std::string where;
    for (void* pile : piles()) {
        ue_wrap::FVector at{};
        if (!ue_wrap::engine::TryGetActorLocation(pile, at)) continue;
        char buf[48];
        std::snprintf(buf, sizeof(buf), " (%.0f,%.0f,%.0f)", at.X, at.Y, at.Z);
        where += buf;
        ++n;
    }
    UE_LOGI("[BAGP] %s t=%llu: %zu chip piles:%s", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), n,
            where.substr(0, 3000).c_str());
    if (host && t >= 150000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=disclist: every peer, each 10 s from 40 s to 240 s: every floppy disc (prop_floppyDisc_C and
// its children) by name, place, whether it simulates and what it is attached to (`[DISC]`). For the Omega's get_reports
// with a client's disc (Ghezra/Multivoid issue 53), beside the serve drill's leg D.
bool DiscListMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "disclist";
    return v;
}

void DiscListStep(bool host, uint64_t t) {
    static uint64_t s_next = 0;
    if (t < 40000u || t > 600000u || t < s_next) return;
    s_next = t + 10000u;
    size_t n = 0;
    for (const wchar_t* cls : {L"prop_floppyDisc_C", L"prop_floppyDisc_B_C", L"prop_floppyDisc_Bl_C", L"prop_floppyDisc_G_C",
                               L"prop_floppyDisc_O_C", L"prop_floppyDisc_R_C", L"prop_floppyDisc_Wh_C", L"prop_floppyDisc_Y_C"})
        for (void* o : R::FindObjectsByClass(cls)) {
            if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__")) continue;
            ue_wrap::FVector at{};
            ue_wrap::engine::TryGetActorLocation(o, at);
            void* const root = ue_wrap::engine::RootComponentOf(o);
            void* owner = nullptr;
            ue_wrap::engine::GetAttachParentActor(o, owner);
            UE_LOGI("[DISC] %s t=%llu %ls '%ls' at (%.0f,%.0f,%.0f) sim=%d attached=%ls", host ? "host" : "client",
                    static_cast<unsigned long long>(t / 1000u), cls, R::ToString(R::NameOf(o)).c_str(), at.X, at.Y,
                    at.Z, root && ue_wrap::engine::IsComponentSimulatingPhysics(root) ? 1 : 0,
                    owner ? R::ToString(R::NameOf(owner)).c_str() : L"-");
            ++n;
        }
    UE_LOGI("[DISC] %s t=%llu: %zu disc(s)", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), n);
}

// VOTVCOOP_ENTITY_PROBE=camscreen: a camera renamed and a TV set to it by a client show on every peer. The camera is the
// one of smallest key. CLIENT slot 1: 50 s a camera slot of its laptop (uicomp_camSlot_C) given that camera, its name
// box committed with "ENTRANCE-CAM" through the slot's own commit event; 60 s the first TV (prop_tv2_C or a child)
// bound to the camera by that name and set as a security screen, as the TV's search box does. HOST: 40 s a prop_tv2_C
// spawned beside its player; 75 s the first TV set back from security. Every peer, each 5 s
// from 45 s to 100 s (`[CAMS]`): the camera's name, and each TV's isSecurity and bound camera.
bool CamScreenMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "camscreen";
    return v;
}

void CamScreenStep(bool host, uint64_t t) {
    static int s_step = 0;
    void* cam = nullptr;
    std::wstring best;
    for (const wchar_t* cls : {L"prop_camera_bad_C", L"prop_camera_C", L"prop_camera_good_C", L"prop_camera_ultra_C"}) {
        static void* found[64];
        const int n = ue_wrap::world_instances::Find(cls, found, 64);
        for (int i = 0; i < n; ++i) {
            const std::wstring k = coop::interactable_sync::CameraKeyOf(found[i]);
            if (!k.empty() && (best.empty() || k < best)) {
                best = k;
                cam = found[i];
            }
        }
    }
    auto nameOf = [](void* c) {
        const int32_t off = c ? R::FindPropertyOffset(R::ClassOf(c), L"cameraName") : -1;
        return off >= 0 ? ue_wrap::field_io::ReadFStringAt(c, off) : std::wstring(L"?");
    };
    std::vector<void*> tvs;
    for (const wchar_t* cls : {L"prop_tv2_C", L"prop_tv2_floor_C", L"prop_tv2_floor1_C", L"prop_tv_plasma_C", L"prop_minitv_C",
                               L"prop_tv2_kerfur_C", L"prop_tv2_erie_C"})
        for (void* o : R::FindObjectsByClass(cls))
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) tvs.push_back(o);
    static int s_hostStep = 0;
    if (host && s_hostStep == 0 && t >= 40000u) {
        s_hostStep = 1;
        void* const me = coop::players::Registry::Get().Local();
        ue_wrap::FVector at{};
        void* const cls = CR::ResolveClass(L"prop_tv2_C", CR::AnyFamily(), CR::Load::Immediate).cls;
        void* tv = nullptr;
        if (me && cls && ue_wrap::engine::TryGetActorLocation(me, at)) tv = ue_wrap::engine::SpawnActor(cls, {at.X + 150.f, at.Y, at.Z});
        UE_LOGI("[CAMS] host: a TV spawned beside its player %p", tv);
    }
    if (host && s_hostStep == 1 && t >= 75000u && !tvs.empty()) {
        s_hostStep = 2;
        ue_wrap::ParamFrame g(R::FindDispatchFunctionCached(R::ClassOf(tvs[0]), L"setAsSecurity"));
        UE_LOGI("[CAMS] host: the first TV set back from security=%d",
                g.valid() && g.Set<bool>(L"isSecurity", false) && ue_wrap::Call(tvs[0], g) ? 1 : 0);
    }
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    // The laptop opened on its cameras panel first, so its camera slots are built.
    static bool s_opened = false;
    if (cam && slot1 && !s_opened && t >= 46000u) {
        s_opened = true;
        void* const w = ue_wrap::security_camera::LaptopWidget();
        auto fieldOf = [](void* o, const wchar_t* name) -> void* {
            const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), name) : -1;
            return off >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(o) + off) : nullptr;
        };
        ue_wrap::ParamFrame add(w ? R::FindDispatchFunctionCached(R::ClassOf(w), L"AddToViewport") : nullptr);
        const bool added = add.valid() && ue_wrap::Call(w, add);
        void* const sw = fieldOf(w, L"switcher");
        ue_wrap::ParamFrame f(sw ? R::FindDispatchFunctionCached(R::ClassOf(sw), L"SetActiveWidget") : nullptr);
        const bool shown = f.valid() && f.Set<void*>(L"Widget", fieldOf(w, L"canvas_cams")) && ue_wrap::Call(sw, f);
        ue_wrap::ParamFrame gen(w ? R::FindDispatchFunctionCached(R::ClassOf(w), L"genCams") : nullptr);
        const bool built = gen.valid() && ue_wrap::Call(w, gen);
        UE_LOGI("[CAMS] client: laptop open=%d, cameras panel=%d, genCams=%d", added ? 1 : 0, shown ? 1 : 0, built ? 1 : 0);
    }
    if (cam && slot1 && s_step == 0 && t >= 50000u) {
        s_step = 1;
        void* slot = nullptr;
        size_t slots = 0;
        for (void* o : R::FindObjectsByClass(L"uicomp_camSlot_C")) {
            if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__")) continue;
            ++slots;
            const int32_t co = R::FindPropertyOffset(R::ClassOf(o), L"cam");
            void* const c = co >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(o) + co) : nullptr;
            if (!slot || c == cam) slot = o;
        }
        UE_LOGI("[CAMS] client: %zu camera slot(s) built", slots);
        bool ok = false;
        if (slot) {
            const int32_t off = R::FindPropertyOffset(R::ClassOf(slot), L"cam");
            if (off >= 0) *reinterpret_cast<void**>(static_cast<char*>(slot) + off) = cam;
            ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(slot),
                L"BndEvt__umg_camSlot_EditableTextBox_342_K2Node_ComponentBoundEvent_2_OnEditableTextBoxCommittedEvent__DelegateSignature"));
            uint8_t text[ue_wrap::ftext_utils::kFTextSize] = {};
            // The commit reads the box's own text, as a player's typing leaves it: typed in first.
            const int32_t boxOff = R::FindPropertyOffset(R::ClassOf(slot), L"EditableTextBox_342");
            void* const box = boxOff >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(slot) + boxOff) : nullptr;
            ue_wrap::ParamFrame set(box ? R::FindDispatchFunctionCached(R::ClassOf(box), L"SetText") : nullptr);
            const bool typed = set.valid() && ue_wrap::ftext_utils::MintFText(L"ENTRANCE-CAM", text) &&
                               set.SetRaw(L"InText", text, sizeof(text)) && ue_wrap::Call(box, set);
            UE_LOGI("[CAMS] client: typed into the name box=%d", typed ? 1 : 0);
            ok = off >= 0 && f.valid() && ue_wrap::ftext_utils::MintFText(L"ENTRANCE-CAM", text) &&
                 f.SetRaw(L"Text", text, sizeof(text)) && f.Set<uint8_t>(L"CommitMethod", 1) && ue_wrap::Call(slot, f);
        }
        UE_LOGI("[CAMS] client: camera slot %p, '%ls' renamed by its commit=%d", slot, best.c_str(), ok ? 1 : 0);
    }
    if (cam && slot1 && s_step == 1 && t >= 60000u) {
        s_step = 2;
        bool valid = false, set = false;
        if (!tvs.empty()) {
            ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(tvs[0]), L"bindCamera"));
            const R::FName fname = ue_wrap::fname_utils::StringToFName(nameOf(cam));
            if (f.valid() && f.SetRaw(L"name", &fname, sizeof(fname)) && ue_wrap::Call(tvs[0], f)) valid = f.Get<bool>(L"validCamera");
            ue_wrap::ParamFrame g(R::FindDispatchFunctionCached(R::ClassOf(tvs[0]), L"setAsSecurity"));
            set = g.valid() && g.Set<bool>(L"isSecurity", valid) && ue_wrap::Call(tvs[0], g);
        }
        UE_LOGI("[CAMS] client: %zu TV(s); the first bound to '%ls' valid=%d set=%d", tvs.size(), nameOf(cam).c_str(),
                valid ? 1 : 0, set ? 1 : 0);
    }
    static uint64_t s_next = 0;
    if (t < 45000u || t > 100000u || t < s_next) return;
    s_next = t + 5000u;
    std::wstring tvLine;
    for (void* tv : tvs) {
        int32_t off = -1;
        uint8_t mask = 0;
        const bool sec = R::FindBoolProperty(R::ClassOf(tv), L"isSecurity", off, mask) && (static_cast<const uint8_t*>(tv)[off] & mask);
        const int32_t boff = R::FindPropertyOffset(R::ClassOf(tv), L"bindedCamera");
        void* const b = boff >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(tv) + boff) : nullptr;
        tvLine += L" [" + R::ToString(R::NameOf(tv)) + L" sec=" + (sec ? L"1" : L"0") + L" cam=" +
                  (b && R::IsLive(b) ? coop::interactable_sync::CameraKeyOf(b) : std::wstring(L"-")) + L"]";
    }
    UE_LOGI("[CAMS] %s t=%llu: camera '%ls' named '%ls'; TVs:%ls", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), best.c_str(), nameOf(cam).c_str(), tvLine.c_str());
    if (host && t >= 95000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=bagselect: how soon a client can look at and take a trash bag, against a resting floppy disc
// (Ghezra/Multivoid issue 45). HOST: 70 s a garbage bag spawned 1.5 m in front of its player (it falls and coasts);
// 90 s one dropped 60 cm above the surface of the water volume nearest it. CLIENT slot 1, for each new bag and once for the floppy
// disc nearest it: stands 1.2 m from it (the far bag and the disc only), aims at it, and logs the milliseconds until its
// look-at names it and until a press of use takes it into its hand, or that it never did within 8 s (`[BAGS]`).
bool BagSelectMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "bagselect";
    return v;
}

void BagSelectStep(bool host, uint64_t t) {
    namespace E = ue_wrap::engine;
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    ue_wrap::FVector mine{};
    E::TryGetActorLocation(me, mine);
    static int s_hostPhase = 0;
    if (host) {
        auto spawnBag = [&](const ue_wrap::FVector& at, const char* what) {
            void* const cls = CR::ResolveClass(L"prop_garbageBag_C", CR::AnyFamily(), CR::Load::Immediate).cls;
            void* const bag = cls ? E::SpawnActor(cls, at) : nullptr;
            UE_LOGI("[BAGS] host: a bag %s at (%.0f,%.0f,%.0f) %p", what, at.X, at.Y, at.Z, bag);
        };
        if (s_hostPhase == 0 && t >= 70000u) {
            s_hostPhase = 1;
            const ue_wrap::FRotator rot = E::GetCameraRotation();
            const float yaw = rot.Yaw * 3.14159265f / 180.f;
            spawnBag({mine.X + 150.f * std::cos(yaw), mine.Y + 150.f * std::sin(yaw), mine.Z + 40.f}, "dropped in front");
        }
        if (s_hostPhase == 1 && t >= 80000u) {
            s_hostPhase = 4;
            const ue_wrap::FRotator rot = E::GetCameraRotation();
            const float yaw = rot.Yaw * 3.14159265f / 180.f;
            void* const cls = CR::ResolveClass(L"prop_floppyDisc_R_C", CR::AnyFamily(), CR::Load::Immediate).cls;
            const ue_wrap::FVector at{mine.X + 150.f * std::cos(yaw), mine.Y + 150.f * std::sin(yaw), mine.Z + 80.f};
            void* const disc = cls ? E::SpawnActor(cls, at) : nullptr;
            UE_LOGI("[BAGS] host: a floppy disc dropped in front at (%.0f,%.0f,%.0f) %p", at.X, at.Y, at.Z, disc);
        }
        if (s_hostPhase == 4 && t >= 90000u) {
            s_hostPhase = 2;
            static void* found[64];
            const int n = ue_wrap::world_instances::Find(L"waterVolume_C", found, 64);
            void* best = nullptr;
            float bestD = 1e30f;
            ue_wrap::FVector bestAt{};
            for (int i = 0; i < n; ++i) {
                ue_wrap::FVector at{};
                if (!E::TryGetActorLocation(found[i], at)) continue;
                const float d = (at.X - mine.X) * (at.X - mine.X) + (at.Y - mine.Y) * (at.Y - mine.Y);
                if (d < bestD) { bestD = d; best = found[i]; bestAt = at; }
            }
            UE_LOGI("[BAGS] host: %d water volume(s), the nearest %.0f m away", n, best ? std::sqrt(bestD) / 100.f : -1.f);
            // Above the water's surface, the top of its box, as a player drops a bag into it.
            float top = bestAt.Z;
            const int32_t boxOff = best ? R::FindPropertyOffset(R::ClassOf(best), L"Box") : -1;
            void* const box = boxOff >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(best) + boxOff) : nullptr;
            ue_wrap::ParamFrame ext(box ? R::FindDispatchFunctionCached(R::ClassOf(box), L"GetScaledBoxExtent") : nullptr);
            if (ext.valid() && ue_wrap::Call(box, ext)) {
                ue_wrap::FVector c{};
                E::TryGetComponentLocation(box, c);
                top = c.Z + ext.Get<ue_wrap::FVector>(L"ReturnValue").Z;
            }
            if (best) spawnBag({bestAt.X, bestAt.Y, top + 60.f}, "dropped above the water");
        }
        if (t >= 150000u && s_hostPhase == 2) {
            s_hostPhase = 3;
            UE_LOGI("[ENTITY] done");
        }
        return;
    }
    if (coop::players::Registry::Get().LocalPeerId() != 1 || t < 50000u) return;
    // The target being measured, and when it was first aimed at.
    static void* s_target = nullptr;
    static const char* s_what = "";
    static uint64_t s_aimAt = 0, s_lookMs = 0;
    static std::set<void*> s_seen;
    static void* s_retry = nullptr;
    static uint64_t s_retryAt = 0;
    static bool s_discDone = false;
    auto standBy = [&](void* target) {
        ue_wrap::FVector at{};
        if (!E::TryGetActorLocation(target, at)) return;
        const float dx = mine.X - at.X, dy = mine.Y - at.Y, d = std::sqrt(dx * dx + dy * dy);
        const ue_wrap::FVector to{at.X + (d > 1.f ? dx / d : 1.f) * 120.f, at.Y + (d > 1.f ? dy / d : 0.f) * 120.f, at.Z + 60.f};
        E::TeleportTo(me, to, {0.f, 0.f, 0.f});
    };
    // The save's own bags, as the drill first finds them, are not the drill's.
    static bool s_baseline = false;
    if (!s_baseline) {
        s_baseline = true;
        for (void* o : R::FindObjectsByClass(L"prop_garbageBag_C")) s_seen.insert(o);
        for (void* o : R::FindObjectsByClass(L"prop_floppyDisc_R_C")) s_seen.insert(o);
    }
    if (!s_target) {
        // A new bag the host spawned, else (once) the nearest floppy disc.
        for (void* o : R::FindObjectsByClass(L"prop_garbageBag_C")) {
            if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || s_seen.count(o)) continue;
            s_seen.insert(o);
            ue_wrap::FVector at{};
            E::TryGetActorLocation(o, at);
            const float d = std::sqrt((at.X - mine.X) * (at.X - mine.X) + (at.Y - mine.Y) * (at.Y - mine.Y));
            s_target = o;
            s_what = d > 600.f ? "the bag in the water" : "the dropped bag";
            if (d > 600.f) {
                // In the water: 70 cm from the bag, at its height, so it is within the hand's reach of the eye.
                ue_wrap::FVector bag{};
                E::TryGetActorLocation(o, bag);
                const float dx = mine.X - bag.X, dy = mine.Y - bag.Y, dd = std::sqrt(dx * dx + dy * dy);
                E::TeleportTo(me, {bag.X + (dd > 1.f ? dx / dd : 1.f) * 70.f, bag.Y + (dd > 1.f ? dy / dd : 0.f) * 70.f, bag.Z},
                              {0.f, 0.f, 0.f});
            } else {
                standBy(o);
            }
            break;
        }
        // The rested retry of the dropped disc.
        if (!s_target && s_retry && ::GetTickCount64() >= s_retryAt) {
            if (R::IsLive(s_retry)) {
                s_target = s_retry;
                s_what = "the dropped floppy disc, rested";
                standBy(s_retry);
            }
            s_retry = nullptr;
        }
        // A floppy disc the host just dropped, coasting.
        if (!s_target)
            for (void* o : R::FindObjectsByClass(L"prop_floppyDisc_R_C")) {
                if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || s_seen.count(o)) continue;
                s_seen.insert(o);
                s_target = o;
                s_what = "the dropped floppy disc";
                standBy(o);
                break;
            }
        // The control: a bag of the save's own, at rest, which no coast parks.
        static bool s_restDone = false;
        if (!s_target && s_discDone && !s_restDone) {
            s_restDone = true;
            void* best = nullptr;
            float bestD = 1e30f;
            for (void* o : R::FindObjectsByClass(L"prop_garbageBag_C")) {
                ue_wrap::FVector at{};
                if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, at)) continue;
                const float d = (at.X - mine.X) * (at.X - mine.X) + (at.Y - mine.Y) * (at.Y - mine.Y);
                if (d < bestD && d > 1.f) { bestD = d; best = o; }
            }
            if (best) {
                s_target = best;
                s_what = "a resting bag of the save's";
                standBy(best);
            }
        }
        if (!s_target && !s_discDone && t >= 60000u) {
            s_discDone = true;
            void* best = nullptr;
            float bestD = 1e30f;
            for (const wchar_t* cls : {L"prop_floppyDisc_R_C", L"prop_floppyDisc_G_C", L"prop_floppyDisc_Y_C"})
                for (void* o : R::FindObjectsByClass(cls)) {
                    ue_wrap::FVector at{};
                    if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, at)) continue;
                    const float d = (at.X - mine.X) * (at.X - mine.X) + (at.Y - mine.Y) * (at.Y - mine.Y);
                    if (d < bestD) { bestD = d; best = o; }
                }
            if (best) {
                s_target = best;
                s_what = "the floppy disc";
                standBy(best);
            }
        }
        if (!s_target) return;
        s_aimAt = ::GetTickCount64();
        s_lookMs = 0;
        ue_wrap::FVector at{}, now{};
        E::TryGetActorLocation(s_target, at);
        E::TryGetActorLocation(me, now);
        UE_LOGI("[BAGS] client: aiming at %s at (%.0f,%.0f,%.0f) from (%.0f,%.0f,%.0f), parked by the coast=%d", s_what, at.X,
                at.Y, at.Z, now.X, now.Y, now.Z, coop::prop_drive_stream::IsParked(s_target) ? 1 : 0);
    }
    const uint64_t now = ::GetTickCount64();
    static std::unique_ptr<coop::director::AimedGrab> s_grab;
    static void* s_grabFor = nullptr;
    // A player looks before pressing: the aim is held ten ticks, so the game's own look-at has run on it.
    static int s_aimedTicks = 0;
    if (s_grabFor != s_target) {
        s_grab = std::make_unique<coop::director::AimedGrab>(me, s_target);
        s_grab->HoldAtAim();
        s_grabFor = s_target;
        s_aimedTicks = 0;
    }
    const coop::director::GrabState gstate = s_grab->Tick();
    if (!s_lookMs && s_grab->Aimed()) {
        s_lookMs = now - s_aimAt + 1;
        UE_LOGI("[BAGS] client: the trace took %s after %llu ms", s_what, static_cast<unsigned long long>(s_lookMs - 1));
    }
    if (s_grab->Aimed() && ++s_aimedTicks == 10) {
        // What the game's use reads at the press: the player's look flag, and the body it looks at.
        int32_t lo = -1;
        uint8_t lm = 0;
        const bool looking = R::FindBoolProperty(R::ClassOf(me), L"isLookingAt", lo, lm) && (static_cast<const uint8_t*>(me)[lo] & lm);
        void* const root = E::RootComponentOf(s_target);
        const int32_t smo = R::FindPropertyOffset(R::ClassOf(s_target), L"StaticMesh");
        void* const sm = smo >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(s_target) + smo) : nullptr;
        UE_LOGI("[BAGS] client: at the press -- isLookingAt=%d lookAtActor is it=%d root simulates=%d StaticMesh simulates=%d "
                "parked=%d", looking ? 1 : 0, E::ReadMainPlayerLookAtActor(me) == s_target ? 1 : 0,
                root && E::IsComponentSimulatingPhysics(root) ? 1 : 0, sm && E::IsComponentSimulatingPhysics(sm) ? 1 : 0,
                coop::prop_drive_stream::IsParked(s_target) ? 1 : 0);
        s_grab->Fire();
    }
    if (gstate != coop::director::GrabState::Working || now - s_aimAt > 8000u) {
        const bool held = gstate == coop::director::GrabState::Grabbed;
        UE_LOGI("[BAGS] client: %s %s after %llu ms (trace took it: %s%s%s)", s_what, held ? "taken into the hand" : "NOT taken",
                static_cast<unsigned long long>(now - s_aimAt), s_lookMs ? "yes" : "NO", held ? "" : "; ",
                held ? "" : (s_grab->Why() ? s_grab->Why() : "timed out"));
        if (held) ue_wrap::engine::ReleaseMainPlayerGrabIfHolding(me, s_target);
        // A dropped disc that was not taken is tried once more once it has rested, which tells a coast's park from
        // anything else about the copy.
        if (!held && std::strcmp(s_what, "the dropped floppy disc") == 0) {
            s_retry = s_target;
            s_retryAt = now + 6000u;
        }
        s_target = nullptr;
        s_grabFor = nullptr;
        s_grab.reset();
    }
}

// VOTVCOOP_ENTITY_PROBE=quitgame: HOST 150 s (after both clients have joined): KismetSystemLibrary::QuitGame, as the
// game's ending does last (lib_C::End, Ghezra/Multivoid issue 10), logged before and after (`[QUIT]`). The runner
// says whether the host's process went away.
bool QuitGameMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "quitgame";
    return v;
}

void QuitGameStep(bool host, uint64_t t) {
    static bool s_done = false;
    if (!host || s_done || t < 150000u) return;
    s_done = true;
    void* const lib = R::FindClass(L"KismetSystemLibrary");
    void* const fn = lib ? R::FindFunction(lib, L"QuitGame") : nullptr;
    void* const cdo = R::FindClassDefaultObject(L"KismetSystemLibrary");
    void* const me = coop::players::Registry::Get().Local();
    UE_LOGI("[QUIT] host: QuitGame as the ending does (fn=%p)", fn);
    ue_wrap::ParamFrame f(fn);
    const bool ok = f.valid() && f.Set<void*>(L"WorldContextObject", me) && f.Set<uint8_t>(L"QuitPreference", 0) &&
                    f.Set<bool>(L"bIgnorePlatformRestrictions", true) && cdo && ue_wrap::Call(cdo, f);
    UE_LOGI("[QUIT] host: QuitGame returned (ok=%d)", ok ? 1 : 0);
}

// VOTVCOOP_ENTITY_PROBE=pgun: a client's projectile guns. Every peer, 90 s: the guns unlocked in story. Slot 1, from
// 100 s, each 8 s, one gun into its hand (the nerf gun, the flare gun, the crossbow, the fireball gun) and 2 s later
// three shots a second apart, looking a little down along its facing. Every peer, each 2 s (`[PGUN]`): the props of
// the projectile classes within 30 m of slot 1's body.
bool PgunMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "pgun";
    return v;
}
void PgunStep(bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const int slot = coop::players::Registry::Get().LocalPeerId();
    static bool s_unlocked = false;
    if (!s_unlocked && t >= 90000u) {
        s_unlocked = true;
        for (void* g : R::FindObjectsByClass(L"mainGamemode_C")) {
            if (!g || !R::IsLive(g) || R::NameStartsWith(R::NameOf(g), L"Default__")) continue;
            const int32_t off = R::FindPropertyOffset(R::ClassOf(g), L"unlockFunGunsInStory");
            if (off >= 0) *reinterpret_cast<bool*>(static_cast<char*>(g) + off) = true;
        }
    }
    struct Gun { const wchar_t* row; const wchar_t* cls; };
    static const Gun kGuns[] = {{L"fungun_nerfgun", L"prop_funGun_nerfgun_C"}, {L"fungun_flaregun", L"prop_funGun_flaregun_C"},
                                {L"fungun_crossbow", L"prop_funGun_crossbow_C"}, {L"fungun_fireballgun", L"prop_funGun_fireballgun_C"}};
    if (!host && slot == 1 && t >= 100000u && t < 100000u + 8000u * 4u) {
        const uint64_t k = (t - 100000u) / 8000u, in = (t - 100000u) % 8000u;
        static int s_took = -1, s_shots = 0;
        if (static_cast<int>(k) != s_took) {
            s_took = static_cast<int>(k);
            s_shots = 0;
            const bool ok = coop::dev::drill_hand::TakeIntoHandNow(kGuns[k].row, kGuns[k].cls);
            UE_LOGI("[PGUN] slot 1: %ls into its hand (ok=%d)", kGuns[k].cls, ok ? 1 : 0);
        }
        if (in >= 2000u + 1000u * static_cast<uint64_t>(s_shots) && s_shots < 3) {
            ++s_shots;
            const int32_t oh = R::FindPropertyOffset(R::ClassOf(me), L"holding_actor");
            void* const gun = oh >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(me) + oh) : nullptr;
            ue_wrap::FRotator rot = E::GetControlRotation(E::GetController(me));
            rot.Pitch = -5.f;
            E::SetControlRotation(E::GetController(me), rot);
            bool ran = false;
            if (gun && R::IsLive(gun)) {
                for (const wchar_t* f : {L"ammo_primary"})
                    if (const int32_t o = R::FindPropertyOffset(R::ClassOf(gun), f); o >= 0) *reinterpret_cast<int32_t*>(static_cast<char*>(gun) + o) = 30;
                if (const int32_t o = R::FindPropertyOffset(R::ClassOf(gun), L"reload_primary"); o >= 0)
                    *reinterpret_cast<float*>(static_cast<char*>(gun) + o) = 0.f;
                ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(gun), L"playerHandUse_LMB"));
                ran = f.valid() && f.Set<void*>(L"player", me) && ue_wrap::Call(gun, f);
                ue_wrap::ParamFrame up(R::FindDispatchFunctionCached(R::ClassOf(gun), L"playerHandRelease_LMB"));
                if (up.valid() && up.Set<void*>(L"player", me)) ue_wrap::Call(gun, up);
            }
            UE_LOGI("[PGUN] slot 1: shot %d of %ls (hand %ls, ran=%d)", s_shots, kGuns[k].cls,
                    gun && R::IsLive(gun) ? R::ClassNameOf(gun).c_str() : L"-", ran ? 1 : 0);
        }
    }
    static uint64_t s_next = 0;
    if (t < 96000u || t > 140000u || t < s_next) return;
    s_next = t + 2000u;
    void* body = me;
    if (host || slot != 1) {
        coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(1);
        body = rp && rp->valid() ? rp->GetActor() : nullptr;
    }
    ue_wrap::FVector at{};
    if (!body || !E::TryGetActorLocation(body, at)) return;
    auto count = [&](const wchar_t* cls) {
        int n = 0;
        for (void* o : R::FindObjectsByClass(cls)) {
            ue_wrap::FVector q{};
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") && E::TryGetActorLocation(o, q) &&
                (q.X - at.X) * (q.X - at.X) + (q.Y - at.Y) * (q.Y - at.Y) < 3000.f * 3000.f)
                ++n;
        }
        return n;
    };
    UE_LOGI("[PGUN] %s t=%llu: near slot 1: darts (prop_C) %d, flares %d, flare grenades %d, bolts %d, fireballs %d",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), count(L"prop_C"), count(L"prop_flare_C"),
            count(L"prop_flaregren_C"), count(L"prop_fungunAmmo_crossbow_C"), count(L"fireball_C"));
    if (host && t >= 135000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=gun: a client's pistol. HOST 95 s: a zombie spawned 6 m before slot 1, along its facing.
// Slot 1: 98 s a pistol into its hand; from 100 s, every 0.6 s, twelve shots (firePrimary, the magazine kept full),
// each aimed at its copy of the zombie's chest. Every peer, each 2 s from 96 s (`[GUN]`): the gun lane's counters and
// the zombie's health here.
bool GunMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "gun";
    return v;
}
void GunStep(bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const int slot = coop::players::Registry::Get().LocalPeerId();
    auto zombie = [&]() -> void* {
        for (void* o : R::FindObjectsByClass(L"npc_zombie_C"))
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) return o;
        return nullptr;
    };
    // A story save forbids the guns (a held one is dropped with "the g*ns are prohibited!") unless the gamemode's
    // unlockFunGunsInStory is set: the drill sets it on every peer.
    static bool s_unlocked = false;
    if (!s_unlocked && t >= 90000u) {
        s_unlocked = true;
        for (void* g : R::FindObjectsByClass(L"mainGamemode_C")) {
            if (!g || !R::IsLive(g) || R::NameStartsWith(R::NameOf(g), L"Default__")) continue;
            const int32_t off = R::FindPropertyOffset(R::ClassOf(g), L"unlockFunGunsInStory");
            if (off >= 0) *reinterpret_cast<bool*>(static_cast<char*>(g) + off) = true;
            UE_LOGI("[GUN] %s: the guns unlocked in story for the drill (field %d)", host ? "host" : "client", off >= 0 ? 1 : 0);
        }
    }
    static int s_step = 0;
    if (host && s_step == 0 && t >= 95000u) {
        s_step = 1;
        coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(1);
        void* const body = rp && rp->valid() ? rp->GetActor() : nullptr;
        ue_wrap::FVector at{};
        ue_wrap::FRotator rot{};
        if (!ue_wrap::object_index::ClassByName(L"npc_zombie_C"))
            ue_wrap::asset_load::LoadObjectByPath(L"/Game/objects/npc/npc_zombie.npc_zombie_C");
        if (body && E::TryGetActorLocation(body, at) && E::TryGetActorRotation(body, rot)) {
            const float yaw = rot.Yaw * 3.14159265f / 180.f;
            // A bolt or a fireball falls as it flies: the zombie closer for them.
            const std::string g = coop::config::ReadEnv("VOTVCOOP_GUN");
            const float ahead = (g == "crossbow" || g == "fireball") ? 350.f : 600.f;
            void* const z = coop::dev::spawn_npc::SpawnAt(L"npc_zombie_C",
                                                           ue_wrap::FVector{at.X + ahead * std::cos(yaw), at.Y + ahead * std::sin(yaw), at.Z});
            UE_LOGI("[GUN] host: a zombie spawned 6 m before slot 1: %p", z);
        }
    }
    static int s_shots = 0;
    static uint64_t s_nextShot = 0;
    if (!host && slot == 1) {
        if (s_step == 0 && t >= 98000u) {
            s_step = 1;
            // VOTVCOOP_GUN=shotgun|crossbow|fireball: that gun, else the pistol.
            const std::string g = coop::config::ReadEnv("VOTVCOOP_GUN");
            const wchar_t* row = g == "shotgun" ? L"fungun_shotgun" : g == "crossbow" ? L"fungun_crossbow"
                                 : g == "fireball" ? L"fungun_fireballgun" : L"fungun_pistol";
            const wchar_t* cls = g == "shotgun" ? L"prop_funGun_shotgun_C" : g == "crossbow" ? L"prop_funGun_crossbow_C"
                                 : g == "fireball" ? L"prop_funGun_fireballgun_C" : L"prop_funGun_pistol_C";
            UE_LOGI("[GUN] slot 1: %ls into its hand (ok=%d)", cls, coop::dev::drill_hand::TakeIntoHandNow(row, cls) ? 1 : 0);
        }
        if (s_step == 1 && t >= 100000u && s_shots < 12 && t >= s_nextShot) {
            s_nextShot = t + 600u;
            ++s_shots;
            void* gun = coop::hand_item::LocalHandActor();
            if (!gun) {
                const int32_t oh = R::FindPropertyOffset(R::ClassOf(me), L"holding_actor");
                void* const h = oh >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(me) + oh) : nullptr;
                gun = h && R::IsLive(h) ? h : nullptr;
            }
            void* const z = zombie();
            ue_wrap::FVector zat{}, eye{};
            if (s_shots <= 2)
                UE_LOGI("[GUN] slot 1: shot %d: hand %p (%ls), zombie %p", s_shots, gun,
                        gun ? R::ClassNameOf(gun).c_str() : L"-", z);
            if (gun && z && E::TryGetActorLocation(z, zat)) {
                ue_wrap::ParamFrame v(R::FindDispatchFunctionCached(R::ClassOf(gun), L"getView"));
                if (v.valid() && ue_wrap::Call(gun, v)) eye = v.Get<ue_wrap::FVector>(L"outLocation");
                const float dx = zat.X - eye.X, dy = zat.Y - eye.Y, dz = zat.Z + 40.f - eye.Z;
                ue_wrap::FRotator rot = E::GetControlRotation(E::GetController(me));
                rot.Yaw = std::atan2(dy, dx) * 180.f / 3.14159265f;
                rot.Pitch = std::atan2(dz, std::sqrt(dx * dx + dy * dy)) * 180.f / 3.14159265f;
                E::SetControlRotation(E::GetController(me), rot);
                const int32_t oa = R::FindPropertyOffset(R::ClassOf(gun), L"ammo_primary");
                const int32_t orl = R::FindPropertyOffset(R::ClassOf(gun), L"reload_primary");
                if (oa >= 0) *reinterpret_cast<int32_t*>(static_cast<char*>(gun) + oa) = 30;
                if (orl >= 0) *reinterpret_cast<float*>(static_cast<char*>(gun) + orl) = 0.f;
                // The left button, as a player fires: it names the player the gun's holder and damager, then fires.
                ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(gun), L"playerHandUse_LMB"));
                bool ran = f.valid() && f.Set<void*>(L"player", me) && ue_wrap::Call(gun, f);
                ue_wrap::ParamFrame up(R::FindDispatchFunctionCached(R::ClassOf(gun), L"playerHandRelease_LMB"));
                if (up.valid() && up.Set<void*>(L"player", me)) ue_wrap::Call(gun, up);
                if (s_shots <= 3) UE_LOGI("[GUN] slot 1: shot %d at the zombie (ran=%d)", s_shots, ran ? 1 : 0);
            }
        }
    }
    static uint64_t s_next = 0;
    if (t < 96000u || t > 130000u || t < s_next) return;
    s_next = t + 2000u;
    void* const z = zombie();
    const int32_t oh = z ? R::FindPropertyOffset(R::ClassOf(z), L"health") : -1;
    UE_LOGI("[GUN] %s t=%llu: sent %u, shown %u, holes %u, particles %u, bolts %u, bolt copies %u; zombie %p health %.1f",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), coop::gun_sync::Sent(),
            coop::gun_sync::Shown(), coop::gun_sync::Holes(), coop::gun_sync::Particles(), coop::gun_sync::Bolts(),
            coop::gun_sync::BoltCopies(), z, oh >= 0 ? *reinterpret_cast<float*>(static_cast<char*>(z) + oh) : -1.f);
    if (host && t >= 125000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=flame: a client's flamethrower. HOST 95 s: three coals spawned 4 m before slot 1, along its
// facing. Slot 1: 98 s a flamethrower into its hand, 100 s its left button down, facing the coals a little down;
// 106 s up. Every peer, each 2 s from 96 s (`[FLAME]`): the flame lane's counters, and its copy of slot 1's flame active.
bool FlameMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "flame";
    return v;
}
void FlameStep(bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const int slot = coop::players::Registry::Get().LocalPeerId();
    static int s_step = 0;
    if (host && s_step == 0 && t >= 95000u) {
        s_step = 1;
        coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(1);
        void* const body = rp && rp->valid() ? rp->GetActor() : nullptr;
        ue_wrap::FVector at{};
        ue_wrap::FRotator rot{};
        void* const cls = CR::ResolveClass(L"prop_coal_C", CR::AnyFamily(), CR::Load::Immediate).cls;
        if (body && cls && E::TryGetActorLocation(body, at) && E::TryGetActorRotation(body, rot)) {
            const float yaw = rot.Yaw * 3.14159265f / 180.f;
            int n = 0;
            for (int i = -1; i <= 1; ++i)
                n += E::SpawnActor(cls, ue_wrap::FVector{at.X + 400.f * std::cos(yaw) - 40.f * i * std::sin(yaw),
                                                         at.Y + 400.f * std::sin(yaw) + 40.f * i * std::cos(yaw), at.Z - 40.f})
                         ? 1 : 0;
            UE_LOGI("[FLAME] host: %d coals spawned 4 m before slot 1 (yaw %.0f)", n, rot.Yaw);
        }
    }
    if (!host && slot == 1) {
        auto lmb = [&](const wchar_t* fn) {
            void* const hand = coop::hand_item::LocalHandActor();
            ue_wrap::ParamFrame f(hand ? R::FindDispatchFunctionCached(R::ClassOf(hand), fn) : nullptr);
            if (!f.valid()) return false;
            f.Set<void*>(L"player", me);
            return ue_wrap::Call(hand, f);
        };
        if (s_step == 0 && t >= 98000u) {
            s_step = 1;
            UE_LOGI("[FLAME] slot 1: a flamethrower into its hand (ok=%d)",
                    coop::dev::drill_hand::TakeIntoHandNow(L"flamethrower", L"prop_flamethrower_C") ? 1 : 0);
        }
        if (s_step == 1 && t >= 100000u) {
            s_step = 2;
            ue_wrap::FRotator rot = E::GetControlRotation(E::GetController(me));
            rot.Pitch = -12.f;
            E::SetControlRotation(E::GetController(me), rot);
            UE_LOGI("[FLAME] slot 1: its left button down (ran=%d)", lmb(L"playerHandUse_LMB") ? 1 : 0);
        }
        if (s_step == 2 && t >= 106000u) {
            s_step = 3;
            UE_LOGI("[FLAME] slot 1: its left button up (ran=%d)", lmb(L"playerHandRelease_LMB") ? 1 : 0);
        }
    }
    static uint64_t s_next = 0;
    if (t < 96000u || t > 130000u || t < s_next) return;
    s_next = t + 2000u;
    bool active = false;
    if (void* const m = coop::hand_item::MirrorActorForSlot(1)) {
        const int32_t off = R::FindPropertyOffset(R::ClassOf(m), L"eff_flamethrower");
        void* const eff = off >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(m) + off) : nullptr;
        ue_wrap::ParamFrame f(eff ? R::FindDispatchFunctionCached(R::ClassOf(eff), L"IsActive") : nullptr);
        if (f.valid() && ue_wrap::Call(eff, f)) active = f.Get<bool>(L"ReturnValue");
    }
    UE_LOGI("[FLAME] %s t=%llu: sent %u, shown %u, host casts %u; slot 1's flame here active %d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), coop::flame_sync::Sent(), coop::flame_sync::Shown(),
            coop::flame_sync::Casts(), active ? 1 : 0);
    if (host && t >= 125000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=chive: a treasure chest and a bee box. HOST 40 s: a chest and a bee box spawned 2.5 m before
// it; 46 s a treasure key dropped onto the chest; 72 s its hive filled (full, as its honey rolls would). Slot 1: 55 s
// the chest opened (action 4), 60 s its gold taken (action 7), 65 s bees (`bhive`) into its hand and put in, 80 s an
// empty jar into its hand and the honey taken. Every peer, each 5 s from 35 s (`[CHIVE]`): the chest's key, lid and
// gold, the hive's bees, fullness and honey, and the points.
bool ChiveMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "chive";
    return v;
}
void ChiveStep(bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const int slot = coop::players::Registry::Get().LocalPeerId();
    auto nearest = [&](const wchar_t* cls) -> void* {
        ue_wrap::FVector mine{};
        E::TryGetActorLocation(me, mine);
        void* best = nullptr;
        float bd = 1e12f;
        for (void* o : R::FindObjectsByClass(cls)) {
            ue_wrap::FVector q{};
            if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
            const float d = (q.X - mine.X) * (q.X - mine.X) + (q.Y - mine.Y) * (q.Y - mine.Y);
            if (d < bd) { bd = d; best = o; }
        }
        return best;
    };
    auto flag = [](void* o, const wchar_t* n) {
        const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), n) : -1;
        return off >= 0 && *reinterpret_cast<bool*>(static_cast<char*>(o) + off);
    };
    auto setFlag = [](void* o, const wchar_t* n, bool v) {
        const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), n) : -1;
        if (off >= 0) *reinterpret_cast<bool*>(static_cast<char*>(o) + off) = v;
    };
    auto call = [&](void* o, const wchar_t* fn, int action) {
        ue_wrap::ParamFrame f(o ? R::FindDispatchFunctionCached(R::ClassOf(o), fn) : nullptr);
        if (!f.valid()) return false;
        f.Set<void*>(L"player", me);
        if (action >= 0) f.Set<uint8_t>(L"action", static_cast<uint8_t>(action));
        return ue_wrap::Call(o, f);
    };
    static ue_wrap::FVector s_chestAt{};
    static int s_step = 0;
    if (host) {
        if (s_step == 0 && t >= 40000u) {
            s_step = 1;
            ue_wrap::FVector at{};
            E::TryGetActorLocation(me, at);
            s_chestAt = {at.X + 250.f, at.Y + 120.f, at.Z};
            void* const cc = CR::ResolveClass(L"prop_treasureChest_C", CR::AnyFamily(), CR::Load::Immediate).cls;
            void* const hc = CR::ResolveClass(L"prop_beebox_C", CR::AnyFamily(), CR::Load::Immediate).cls;
            void* const c = cc ? E::SpawnActor(cc, s_chestAt) : nullptr;
            void* const h = hc ? E::SpawnActor(hc, ue_wrap::FVector{at.X + 250.f, at.Y - 120.f, at.Z}) : nullptr;
            UE_LOGI("[CHIVE] host: a chest %p and a bee box %p spawned", c, h);
        }
        if (s_step == 1 && t >= 46000u) {
            s_step = 2;
            void* const kc = CR::ResolveClass(L"prop_treasureKey_C", CR::AnyFamily(), CR::Load::Immediate).cls;
            void* const c = nearest(L"prop_treasureChest_C");
            ue_wrap::FVector ca{};
            if (c) E::TryGetActorLocation(c, ca);
            void* const k = kc && c ? E::SpawnActor(kc, ue_wrap::FVector{ca.X, ca.Y, ca.Z + 60.f}) : nullptr;
            // A spawned chest has no gold, and the key's fall may miss its sphere: the drill gives it both, as the key's
            // touch and the treasure's spawner would.
            setFlag(c, L"hasKey", true);
            setFlag(c, L"hasGold", true);
            ue_wrap::ParamFrame f(c ? R::FindDispatchFunctionCached(R::ClassOf(c), L"upd") : nullptr);
            if (f.valid()) ue_wrap::Call(c, f);
            UE_LOGI("[CHIVE] host: a key dropped onto the chest: %p; the chest given its key and gold", k);
        }
        if (s_step == 2 && t >= 72000u) {
            s_step = 3;
            void* const h = nearest(L"prop_beebox_C");
            setFlag(h, L"full", true);
            ue_wrap::ParamFrame f(h ? R::FindDispatchFunctionCached(R::ClassOf(h), L"upd") : nullptr);
            if (f.valid()) ue_wrap::Call(h, f);
            UE_LOGI("[CHIVE] host: its hive filled for the drill");
        }
    } else if (slot == 1) {
        void* const c = nearest(L"prop_treasureChest_C");
        void* const h = nearest(L"prop_beebox_C");
        if (s_step == 0 && t >= 55000u) { s_step = 1; UE_LOGI("[CHIVE] slot 1: opens the chest (ran=%d)", call(c, L"actionOptionIndex", 4) ? 1 : 0); }
        if (s_step == 1 && t >= 60000u) { s_step = 2; UE_LOGI("[CHIVE] slot 1: takes the gold (ran=%d)", call(c, L"actionOptionIndex", 7) ? 1 : 0); }
        if (s_step == 2 && t >= 65000u) {
            s_step = 3;
            const bool held = coop::dev::drill_hand::TakeIntoHandNow(L"bhive", L"prop_C");
            UE_LOGI("[CHIVE] slot 1: bees into its hand (ok=%d) and put in (ran=%d)", held ? 1 : 0, call(h, L"playerUsedOn", -1) ? 1 : 0);
        }
        if (s_step == 3 && t >= 80000u) {
            s_step = 4;
            const bool held = coop::dev::drill_hand::TakeIntoHandNow(L"cleanjar", L"prop_cleanjar_C");
            UE_LOGI("[CHIVE] slot 1: an empty jar into its hand (ok=%d) and the honey taken (ran=%d)", held ? 1 : 0,
                    call(h, L"playerUsedOn", -1) ? 1 : 0);
        }
    }
    static uint64_t s_next = 0;
    if (t < 35000u || t > 110000u || t < s_next) return;
    s_next = t + 5000u;
    void* const c = nearest(L"prop_treasureChest_C");
    void* const h = nearest(L"prop_beebox_C");
    int32_t points = -1;
    ue_wrap::economy::ReadPoints(&points);
    const int32_t ho = h ? R::FindPropertyOffset(R::ClassOf(h), L"honey") : -1;
    int swarms = 0;
    for (void* w : R::FindObjectsByClass(L"waspSwarm_C")) swarms += w && R::IsLive(w) && !R::NameStartsWith(R::NameOf(w), L"Default__");
    UE_LOGI("[CHIVE] %s t=%llu: chest key %d open %d gold %d; hive bees %d full %d honey %d; points %d; wasp swarms %d",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), flag(c, L"hasKey") ? 1 : 0,
            flag(c, L"opened") ? 1 : 0, flag(c, L"hasGold") ? 1 : 0, flag(h, L"hasBees") ? 1 : 0, flag(h, L"full") ? 1 : 0,
            ho >= 0 ? *reinterpret_cast<int32_t*>(static_cast<char*>(h) + ho) : -1, points, swarms);
    if (host && t >= 105000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=vend: a vending machine. HOST 40 s: slot 1 set 1.5 m before the vending machine nearest the
// host. Every peer, 45 s: its copy powered (the drill's own, so the cord does not matter). Slot 1: 50 s and 56 s a coin
// (pmoney_c_5) into its hand and put in (playerUsedOn); 63 s the first item it can afford bought (action 4, looking at
// it); 75 s its change asked (action 7). Every peer, each 5 s from 35 s (`[VEND]`): the machine's balance, its stock
// summed, and the props within 3 m of its coin and item spots.
bool VendMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "vend";
    return v;
}
void VendStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const int slot = coop::players::Registry::Get().LocalPeerId();
    ue_wrap::FVector mine{};
    E::TryGetActorLocation(me, mine);
    static void* s_m = nullptr;
    if (!s_m || !R::IsLive(s_m)) {
        s_m = nullptr;
        float best = 1e12f;
        // VOTVCOOP_VEND_CLASS=soda: only the soda machine.
        static const bool s_soda = coop::config::ReadEnv("VOTVCOOP_VEND_CLASS") == "soda";
        for (const wchar_t* cls : {L"prop_vending_C", L"prop_vending_soda_C"})
            for (void* o : s_soda && cls[13] != L's' ? std::vector<void*>{} : R::FindObjectsByClass(cls)) {
                ue_wrap::FVector q{};
                if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
                const float d = (q.X - mine.X) * (q.X - mine.X) + (q.Y - mine.Y) * (q.Y - mine.Y);
                if (d < best) { best = d; s_m = o; }
            }
    }
    void* const m = s_m;
    if (!m) return;
    auto field = [](void* o, const wchar_t* n) -> char* {
        const int32_t off = R::FindPropertyOffset(R::ClassOf(o), n);
        return off >= 0 ? static_cast<char*>(o) + off : nullptr;
    };
    struct IArr { int32_t* data; int32_t num, max; };
    struct NArr { R::FName* data; int32_t num, max; };
    auto call = [&](const wchar_t* fn, uint8_t action, void* hold, const R::FName* name) {
        ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(m), fn));
        if (!f.valid()) return false;
        f.Set<void*>(L"player", me);
        if (hold) f.Set<void*>(L"holdObject", hold);
        if (name) f.Set<R::FName>(L"holdPropName", *name);
        if (f.ParamOffset(L"action") >= 0) f.Set<uint8_t>(L"action", action);
        return ue_wrap::Call(m, f);
    };
    static int s_step = 0;
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        ue_wrap::FRotator rot{};
        E::TryGetActorLocation(m, at);
        // Out from the machine toward its item tray (`spawn`, on its front), 1.5 m, facing it.
        void* const tray = field(m, L"spawn") ? *reinterpret_cast<void**>(field(m, L"spawn")) : nullptr;
        ue_wrap::FVector tr{};
        float dx = 1.f, dy = 0.f;
        if (tray && ue_wrap::engine::TryGetComponentLocation(tray, tr)) {
            dx = tr.X - at.X;
            dy = tr.Y - at.Y;
            const float len = std::sqrt(dx * dx + dy * dy);
            if (len > 1.f) { dx /= len; dy /= len; } else { dx = 1.f; dy = 0.f; }
        }
        const ue_wrap::FVector to{at.X + 150.f * dx, at.Y + 150.f * dy, at.Z + 90.f};
        rot.Yaw = std::atan2(-dy, -dx) * 180.f / 3.14159265f;
        const bool ok = coop::teleport_client::OrderToPose(session, 1, to, ue_wrap::FRotator{0.f, rot.Yaw, 0.f});
        UE_LOGI("[VEND] host: slot 1 set before the vending machine %p at (%.0f,%.0f,%.0f) (ok=%d)", m, at.X, at.Y, at.Z, ok ? 1 : 0);
    }
    static bool s_powered = false;
    if (!s_powered && t >= 45000u) {
        s_powered = true;
        if (char* pw = field(m, L"powered")) *reinterpret_cast<bool*>(pw) = true;
        UE_LOGI("[VEND] %s: its vending machine copy powered for the drill", host ? "host" : "client");
    }
    if (!host && slot == 1) {
        auto coin = [&](const char* when) {
            bool ok = coop::dev::drill_hand::TakeIntoHandNow(L"pmoney_c_5", L"prop_physmoney_s_C");
            if (!ok) ok = coop::dev::drill_hand::TakeIntoHandNow(L"pmoney_c_5", L"prop_physmoney_C");
            void* const hand = coop::hand_item::LocalHandActor();
            const R::FName n = ue_wrap::fname_utils::StringToFName(L"pmoney_c_5");
            const bool ran = hand && call(L"playerUsedOn", 0, hand, &n);
            UE_LOGI("[VEND] slot 1: %s coin into its hand (ok=%d) and put in (ran=%d)", when, ok ? 1 : 0, ran ? 1 : 0);
        };
        if (s_step == 0 && t >= 50000u) { s_step = 1; coin("a first"); }
        if (s_step == 1 && t >= 56000u) { s_step = 10; coin("a second"); }
        if (s_step == 10 && t >= 60000u) { s_step = 2; coin("a third"); }
        if (s_step == 2 && t >= 66000u) {
            s_step = 3;
            NArr* const items = reinterpret_cast<NArr*>(field(m, L"retarget_items"));
            IArr* const amt = reinterpret_cast<IArr*>(field(m, L"retarget_amounts"));
            IArr* const pr = reinterpret_cast<IArr*>(field(m, L"retarget_prices"));
            const int32_t bal = field(m, L"balance") ? *reinterpret_cast<int32_t*>(field(m, L"balance")) : 0;
            int pick = -1;
            for (int i = 0; items && amt && pr && i < items->num && i < amt->num && i < pr->num; ++i)
                if (amt->data[i] > 0 && pr->data[i] <= bal) { pick = i; break; }
            if (pick >= 0) {
                *reinterpret_cast<bool*>(field(m, L"lookAtButtons")) = true;
                *reinterpret_cast<R::FName*>(field(m, L"lookAtItem")) = items->data[pick];
            }
            UE_LOGI("[VEND] slot 1: buys '%ls' (price %d, balance %d) (ran=%d)",
                    pick >= 0 ? R::ToString(items->data[pick]).c_str() : L"nothing", pick >= 0 ? pr->data[pick] : 0, bal,
                    pick >= 0 && call(L"actionOptionIndex", 4, nullptr, nullptr) ? 1 : 0);
        }
        if (s_step == 3 && t >= 75000u) {
            s_step = 4;
            UE_LOGI("[VEND] slot 1: asks its change (ran=%d)", call(L"actionOptionIndex", 7, nullptr, nullptr) ? 1 : 0);
        }
    }
    static uint64_t s_next = 0;
    if (t < 35000u || t > 110000u || t < s_next) return;
    s_next = t + 5000u;
    const int32_t bal = field(m, L"balance") ? *reinterpret_cast<int32_t*>(field(m, L"balance")) : -1;
    IArr* const amt = reinterpret_cast<IArr*>(field(m, L"retarget_amounts"));
    int stock = 0;
    for (int i = 0; amt && amt->data && i < amt->num; ++i) stock += amt->data[i];
    ue_wrap::FVector at{};
    E::TryGetActorLocation(m, at);
    int foods = 0, coins = 0;
    for (const wchar_t* cls : {L"prop_physmoney_s_C", L"prop_physmoney_C"})
        for (void* o : R::FindObjectsByClass(cls)) {
            ue_wrap::FVector q{};
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") && E::TryGetActorLocation(o, q) &&
                (q.X - at.X) * (q.X - at.X) + (q.Y - at.Y) * (q.Y - at.Y) < 300.f * 300.f)
                ++coins;
        }
    for (void* o : R::FindObjectsByClass(L"prop_food_C")) {
        ue_wrap::FVector q{};
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") && E::TryGetActorLocation(o, q) &&
            (q.X - at.X) * (q.X - at.X) + (q.Y - at.Y) * (q.Y - at.Y) < 300.f * 300.f)
            ++foods;
    }
    UE_LOGI("[VEND] %s t=%llu: machine %p balance %d, stock %d; within 3 m: coins %d, foods %d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), m, bal, stock, coins, foods);
    if (host && t >= 105000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=mblood: a body's blood. HOST 40 s: a fallingBody_C dropped from 15 m, 3 m before the host; it
// stains the ground where it lands. Every peer, each 5 s from 35 s (`[MBLOOD]`): the blood marks (grime_blood2_C) within
// 20 m of that spot, which the host names to the clients at 38 s.
bool MbloodMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "mblood";
    return v;
}
void MbloodStep(bool host, uint64_t t) {
    static ue_wrap::FVector s_spot{};
    static bool s_have = false;
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    if (!s_have) {
        // Every peer counts around the host's body (a client's copy of it) at 38 s.
        void* body = host ? me : nullptr;
        if (!host) {
            coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(0);
            body = rp && rp->valid() ? rp->GetActor() : nullptr;
        }
        if (t >= 38000u && body && E::TryGetActorLocation(body, s_spot)) s_have = true;
    }
    static bool s_dropped = false;
    if (host && s_have && !s_dropped && t >= 40000u) {
        s_dropped = true;
        void* const cls = CR::ResolveClass(L"fallingBody_C", CR::AnyFamily(), CR::Load::Immediate).cls;
        void* const b = cls ? E::SpawnActor(cls, ue_wrap::FVector{s_spot.X + 300.f, s_spot.Y, s_spot.Z + 1500.f}) : nullptr;
        UE_LOGI("[MBLOOD] host: a falling body dropped from 15 m: %p", b);
    }
    static uint64_t s_next = 0;
    if (!s_have || t < 35000u || t > 120000u || t < s_next) return;
    s_next = t + 5000u;
    int n = 0;
    for (void* d : R::FindObjectsByClass(L"grime_blood2_C")) {
        ue_wrap::FVector q{};
        if (!d || !R::IsLive(d) || R::NameStartsWith(R::NameOf(d), L"Default__") || !E::TryGetActorLocation(d, q)) continue;
        if ((q.X - s_spot.X) * (q.X - s_spot.X) + (q.Y - s_spot.Y) * (q.Y - s_spot.Y) <= 2000.f * 2000.f) ++n;
    }
    UE_LOGI("[MBLOOD] %s t=%llu: %d blood mark(s) within 20 m", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), n);
    if (host && t >= 100000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=kcam (with the kerfur convert drill, which turns slot 1's Omega off and on): each 5 s from
// 35 s every peer logs the gamemode's allSecurityCameras, each entry's class and the actor it hangs off, and every live
// camera on an Omega that the list lacks (`[KCAM]`).
bool KcamMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "kcam";
    return v;
}
void KcamStep(bool host, uint64_t t) {
    static uint64_t s_next = 0;
    if (t < 35000u || t > 175000u || t < s_next) return;
    s_next = t + 5000u;
    void* gm = nullptr;
    for (void* g : R::FindObjectsByClass(L"mainGamemode_C"))
        if (g && R::IsLive(g) && !R::NameStartsWith(R::NameOf(g), L"Default__")) gm = g;
    const int32_t off = gm ? R::FindPropertyOffset(R::ClassOf(gm), L"allSecurityCameras") : -1;
    if (off < 0) {
        UE_LOGI("[KCAM] %s t=%llu: no gamemode list", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u));
        return;
    }
    struct Arr { void** data; int32_t num, max; };
    const Arr a = *reinterpret_cast<const Arr*>(static_cast<char*>(gm) + off);
    UE_LOGI("[KCAM] %s t=%llu: allSecurityCameras %d", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u),
            a.num);
    std::vector<void*> listed;
    for (int32_t i = 0; a.data && i < a.num && i < 64; ++i) {
        void* const c = a.data[i];
        listed.push_back(c);
        void* const parent = c && R::IsLive(c) ? E::ParentActorOf(c) : nullptr;
        const int32_t oa = c && R::IsLive(c) ? R::FindPropertyOffset(R::ClassOf(c), L"active") : -1;
        const int32_t on = c && R::IsLive(c) ? R::FindPropertyOffset(R::ClassOf(c), L"cameraName") : -1;
        const bool act = oa >= 0 && *reinterpret_cast<const bool*>(static_cast<char*>(c) + oa);
        const std::wstring nm = on >= 0 ? ue_wrap::field_io::ReadFStringAt(static_cast<const uint8_t*>(c), on) : L"?";
        UE_LOGI("[KCAM]   %d: %p %ls on %ls %p, active %d, name '%ls'", i, c,
                c && R::IsLive(c) ? R::ClassNameOf(c).c_str() : L"(dead)", parent ? R::ClassNameOf(parent).c_str() : L"-",
                parent, act ? 1 : 0, nm.c_str());
    }
    for (void* c : R::FindObjectsByClass(L"prop_camera_good_C")) {
        if (!c || !R::IsLive(c) || R::NameStartsWith(R::NameOf(c), L"Default__")) continue;
        void* const parent = E::ParentActorOf(c);
        if (!parent || R::ClassNameOf(parent).rfind(L"kerfurOmega", 0) != 0) continue;
        if (std::find(listed.begin(), listed.end(), c) != listed.end()) continue;
        UE_LOGI("[KCAM]   NOT LISTED: the camera %p on %ls %p", c, R::ClassNameOf(parent).c_str(), parent);
    }
    if (host && t >= 170000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=kreports: an Omega's get-reports and its disc. HOST 40 s: an Omega spawned. HOST 50 s: a red
// disc into its hand and its own get_reports on the Omega. CLIENT slot 1, 115 s: the same with its own disc, on its
// copy (the seat asks the host). Every peer counts the Omega's doTask, move and its montage's completion (each spends
// one of the disc's read-writes), and each 3 s logs the nearest Omega's state, disc and done dishes (`[KREP]`).
bool KrepMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "kreports";
    return v;
}
UE_FACT_FN(kRowKrepDoTask, "dev.entity_probe", L"kerfurOmega_C", L"doTask", Declared);
UE_FACT_FN(kRowKrepMove, "dev.entity_probe", L"kerfurOmega_C", L"move", Declared);
UE_FACT_FN(kRowKrepToss, "dev.entity_probe", L"kerfurOmega_C", L"OnNotifyBegin_7AC3DD824D2A2EBB4E59308080CEAB45", Declared);
UE_FACT_FN(kRowKrepLoad, "dev.entity_probe", L"kerfurOmega_C", L"loadData", Declared);
UE_FACT_FN(kRowKrepDone, "dev.entity_probe", L"kerfurOmega_C", L"OnCompleted_66CE33D54AFADA773A1C96B1EFEE3284", Declared);
std::atomic<uint32_t> g_krepTasks{0}, g_krepMoves{0}, g_krepDone{0};

template <typename T>
T KrepField(void* o, const wchar_t* name) {
    const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), name) : -1;
    T v{};
    if (off >= 0) std::memcpy(&v, static_cast<char*>(o) + off, sizeof(T));
    return v;
}
int32_t KrepArrayNum(void* o, const wchar_t* name) {
    const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), name) : -1;
    return off >= 0 ? *reinterpret_cast<const int32_t*>(static_cast<char*>(o) + off + sizeof(void*)) : -1;
}
void KrepLog(const char* what, void* o) {
    UE_LOGI("[KREP] %s on %p: state %u, hasFloppy %d, readWrites %d, data %d, done dishes %d", what, o,
            static_cast<unsigned>(KrepField<uint8_t>(o, L"state")), KrepField<bool>(o, L"hasFloppy") ? 1 : 0,
            KrepField<int32_t>(o, L"floppyReadwrites"), KrepArrayNum(o, L"floppyData"), KrepArrayNum(o, L"doneDishes"));
}
ue_wrap::script_gate::Verdict KrepPre(const ue_wrap::script_gate::Call& c) {
    const std::string from = c.callerFunction ? "move/doTask from " + [&] {
        const std::wstring w = R::ToString(R::NameOf(c.callerFunction));
        return std::string(w.begin(), w.end());
    }() : std::string("move/doTask from native/reflected");
    if (c.tag == 0x4B524501) { if (++g_krepTasks <= 40) { UE_LOGI("[KREP] doTask %s", from.c_str()); KrepLog("doTask", c.object); } }
    else if (c.tag == 0x4B524502) { if (++g_krepMoves <= 60) { UE_LOGI("[KREP] move %s", from.c_str()); KrepLog("move", c.object); } }
    else if (c.tag == 0x4B524505) { KrepLog("a disc toss notify", c.object); }
    else if (c.tag == 0x4B524504) {
        UE_LOGI("[KREP] loadData on %p, called from %ls", c.object,
                c.callerFunction ? R::ToString(R::NameOf(c.callerFunction)).c_str() : L"native/reflected");
        KrepLog("before loadData", c.object);
    }
    else if (c.tag == 0x4B524503) { if (++g_krepDone <= 40) KrepLog("montage completed (one read-write)", c.object); }
    return ue_wrap::script_gate::Verdict::Run;
}

void KrepStep(bool host, uint64_t t) {
    namespace sg = ue_wrap::script_gate;
    static bool s_watched = false;
    if (!s_watched) {
        s_watched = true;
        const bool ok = sg::WatchName(kRowKrepDoTask, 0x4B524501, &KrepPre, nullptr) &&
                        sg::WatchName(kRowKrepMove, 0x4B524502, &KrepPre, nullptr) &&
                        sg::WatchName(kRowKrepDone, 0x4B524503, &KrepPre, nullptr) &&
                        sg::WatchName(kRowKrepLoad, 0x4B524504, &KrepPre, nullptr) &&
                        sg::WatchName(kRowKrepToss, 0x4B524505, &KrepPre, nullptr);
        UE_LOGI("[KREP] watches %s", ok ? "taken" : "REFUSED");
    }
    sg::ResolvePendingNames();
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const int slot = coop::players::Registry::Get().LocalPeerId();
    ue_wrap::FVector mine{};
    E::TryGetActorLocation(me, mine);
    auto omega = [&]() -> void* {
        void* best = nullptr;
        float bestD = 1e12f;
        for (void* o : R::FindObjectsByClass(L"kerfurOmega_C")) {
            ue_wrap::FVector q{};
            if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q))
                continue;
            const float d = (q.X - mine.X) * (q.X - mine.X) + (q.Y - mine.Y) * (q.Y - mine.Y);
            if (d < bestD) { bestD = d; best = o; }
        }
        return best;
    };
    static void* s_disc = nullptr;
    auto take = [&](const char* who) {
        void* const cls = R::FindClass(L"prop_floppyDisc_R_C");
        void* disc = cls ? E::SpawnActor(cls, ue_wrap::FVector{mine.X + 60.f, mine.Y, mine.Z}) : nullptr;
        bool collected = false;
        const bool held = disc && E::CallMainPlayerHoldObject(me, disc, collected) && collected;
        s_disc = held ? disc : nullptr;
        UE_LOGI("[KREP] %s: a red disc into its hand (held=%d)", who, held ? 1 : 0);
    };
    auto press = [&](const char* who) {
        void* const o = omega();
        void* const hand = KrepField<void*>(me, L"holding_actor");
        void* const disc = hand && R::IsLive(hand) ? hand : (s_disc && R::IsLive(s_disc) ? s_disc : nullptr);
        const bool held = disc != nullptr;
        void* const fn = o ? R::FindFunction(R::ClassOf(o), L"actionName") : nullptr;
        std::wstring name = L"Get_reports";
        R::FString fs{name.data(), static_cast<int32_t>(name.size()) + 1, static_cast<int32_t>(name.size()) + 1};
        ue_wrap::ParamFrame pf(fn);
        bool ran = false;
        if (pf.valid() && held) {
            pf.Set<void*>(L"player", me);
            pf.Set<R::FString>(L"name", fs);
            ran = ue_wrap::Call(o, pf);
        }
        UE_LOGI("[KREP] %s: a red disc held=%d (readWrites %d), get_reports on the Omega %p ran=%d", who, held ? 1 : 0,
                disc ? KrepField<int32_t>(disc, L"readwrites") : -1, o, ran ? 1 : 0);
        if (o) KrepLog("after the press", o);
    };
    static int s_step = 0;
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        coop::dev::spawn_npc::SpawnKerfurOmega();
        UE_LOGI("[KREP] host: an Omega spawned");
    }
    // VOTVCOOP_KREP_WHO=client: slot 1 presses; else the host does.
    static const bool s_clientPress = coop::config::ReadEnv("VOTVCOOP_KREP_WHO") == "client";
    if (host && s_step == 1 && t >= 44000u && !s_clientPress) {
        s_step = 5;
        take("host");
    }
    if (host && s_step == 5 && t >= 50000u) {
        s_step = 2;
        press("host");
    }
    if (host && s_step == 1 && t >= 50000u && s_clientPress) s_step = 2;
    if (!host && slot == 1 && s_clientPress && s_step == 0 && t >= 55000u) {
        s_step = 1;
        take("slot 1");
    }
    if (!host && slot == 1 && s_step == 1 && t >= 65000u) {
        s_step = 2;
        // Beside the Omega first, within an arm's reach.
        if (void* o = omega()) {
            ue_wrap::FVector q{};
            E::TryGetActorLocation(o, q);
            E::SetActorLocation(me, ue_wrap::FVector{q.X + 120.f, q.Y, q.Z + 20.f});
            mine = {q.X + 120.f, q.Y, q.Z + 20.f};
        }
        press("slot 1");
    }
    // HOST: the Omega set down at each dish's target as its walk there begins, so the walk ends there at once (the rig's
    // walks to the dishes fail).
    if (host && (s_step == 2)) {
        static ue_wrap::FVector s_lastTarget{};
        for (void* o : R::FindObjectsByClass(L"kerfurOmega_C")) {
            if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__")) continue;
            // Done (the dishes read): beside slot 1, which it walks back to and tosses the disc at.
            if (KrepField<uint8_t>(o, L"state") == 0 && KrepField<bool>(o, L"gatheredFloppies") &&
                KrepField<bool>(o, L"hasFloppy")) {
                static uint64_t s_besideAt = 0;
                void* const body = [&]() -> void* {
                    coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(1);
                    return rp && rp->valid() ? rp->GetActor() : nullptr;
                }();
                ue_wrap::FVector b{};
                if (body && t >= s_besideAt && E::TryGetActorLocation(body, b)) {
                    s_besideAt = t + 6000u;
                    E::SetActorLocation(o, ue_wrap::FVector{b.X + 150.f, b.Y, b.Z + 30.f});
                    UE_LOGI("[KREP] host: the done Omega %p set down beside slot 1", o);
                }
                continue;
            }
            if (KrepField<uint8_t>(o, L"state") != 4 || !KrepField<bool>(o, L"hasFloppy")) continue;
            const ue_wrap::FVector tl = KrepField<ue_wrap::FVector>(o, L"targetloc");
            if ((tl.X == 0.f && tl.Y == 0.f) || (tl.X == s_lastTarget.X && tl.Y == s_lastTarget.Y)) continue;
            s_lastTarget = tl;
            E::SetActorLocation(o, ue_wrap::FVector{tl.X, tl.Y, tl.Z + 60.f});
            UE_LOGI("[KREP] host: the Omega %p set down at its dish target (%.0f,%.0f,%.0f)", o, tl.X, tl.Y, tl.Z);
        }
    }
    static uint64_t s_next = 0;
    if (t < 35000u || t > 245000u || t < s_next) return;
    s_next = t + 3000u;
    UE_LOGI("[KREP] %s t=%llu: doTask %u, move %u, completions %u", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), g_krepTasks.load(), g_krepMoves.load(), g_krepDone.load());
    if (void* o = omega()) KrepLog("now", o);
    for (const wchar_t* dc : {L"prop_floppyDisc_C", L"prop_floppyDisc_R_C", L"prop_floppyDisc_O_C", L"prop_floppyDisc_B_C"})
    for (void* d : R::FindObjectsByClass(dc)) {
        ue_wrap::FVector q{};
        if (!d || !R::IsLive(d) || R::NameStartsWith(R::NameOf(d), L"Default__") || !E::TryGetActorLocation(d, q)) continue;
        if ((q.X - mine.X) * (q.X - mine.X) + (q.Y - mine.Y) * (q.Y - mine.Y) > 1500.f * 1500.f) continue;
        UE_LOGI("[KREP] %s disc %p (%ls) within 15 m: readWrites %d, data %d", host ? "host" : "client", d,
                R::ClassNameOf(d).c_str(), KrepField<int32_t>(d, L"readwrites"), KrepArrayNum(d, L"data"));
    }
    if (host && t >= 240000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=dig: buried loot, digging and the metal detector. HOST 40 s: the underground spawner's own
// timer run twice. HOST 50 s and 88 s: a coal buried (a dirthole_item_C named coal) 2 m before slot 1's body; 44 s, slot 1 moved beside the nearest buried item, on the landscape. CLIENT slot
// 1, 60 s: a dig over the first coal, as its shovel digs one (dig_sync's drill door). Slot 1, 72 s: a shovel into its
// hand; 75 s: its own useShovel, looking down, as the right mouse button digs. Slot 1, 90 s: a metal detector into its
// hand; 92 s: switched on (its right mouse button), looking down before it; 120 s: switched off. Every peer, each 5 s
// from 35 s (`[DIG]`): the buried items, dirt holes and coals within 40 m of slot 1, and the detector counters.
bool DigMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "dig";
    return v;
}

void DigStep(coop::net::Session& session, bool host, uint64_t t) {
    namespace E = ue_wrap::engine;
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const int slot = coop::players::Registry::Get().LocalPeerId();
    ue_wrap::FVector mine{};
    E::TryGetActorLocation(me, mine);
    auto live = [](const wchar_t* cls, const ue_wrap::FVector& at, float within) {
        std::vector<void*> out;
        for (void* o : R::FindObjectsByClass(cls)) {
            ue_wrap::FVector p{};
            if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, p)) continue;
            if ((p.X - at.X) * (p.X - at.X) + (p.Y - at.Y) * (p.Y - at.Y) < within * within) out.push_back(o);
        }
        return out;
    };
    auto call = [](void* obj, const wchar_t* fn, void* player) {
        ue_wrap::ParamFrame f(obj ? R::FindDispatchFunctionCached(R::ClassOf(obj), fn) : nullptr);
        if (!f.valid()) return false;
        if (player && f.ParamOffset(L"player") >= 0) f.Set<void*>(L"player", player);
        return ue_wrap::Call(obj, f);
    };
    auto look = [&](float pitch) {
        ue_wrap::FRotator rot = E::GetControlRotation(E::GetController(me));
        rot.Pitch = pitch;
        E::SetControlRotation(E::GetController(me), rot);
    };
    // Slot 1 faced toward the nearest buried item, looking steeply down: the game's detector finds only an item past
    // its trace's hit along its own direction.
    auto faceBuried = [&]() {
        void* best = nullptr;
        float bestD = 1e12f;
        ue_wrap::FVector bestAt{};
        for (void* o : live(L"dirthole_item_C", mine, 2000.f)) {
            ue_wrap::FVector p{};
            E::TryGetActorLocation(o, p);
            const float d = (p.X - mine.X) * (p.X - mine.X) + (p.Y - mine.Y) * (p.Y - mine.Y);
            if (d < bestD) { bestD = d; best = o; bestAt = p; }
        }
        ue_wrap::FRotator rot = E::GetControlRotation(E::GetController(me));
        if (best) rot.Yaw = std::atan2(bestAt.Y - mine.Y, bestAt.X - mine.X) * 180.f / 3.14159265f;
        rot.Pitch = -75.f;
        E::SetControlRotation(E::GetController(me), rot);
    };
    // HOST: a coal buried 2 m past slot 1's spot (+X of it), at the ground of the spawner's item it was moved beside.
    static ue_wrap::FVector s_spot{};
    static bool s_haveSpot = false;
    auto bury = [&]() -> void* {
        if (!s_haveSpot) return nullptr;
        ue_wrap::FVector at{s_spot.X + 450.f, s_spot.Y, s_spot.Z};
        void* const cls = CR::ResolveClass(L"dirthole_item_C", CR::AnyFamily(), CR::Load::Immediate).cls;
        void* const item = cls ? E::BeginDeferredSpawn(cls, at, {}) : nullptr;
        if (!item) return nullptr;
        const int32_t on = R::FindPropertyOffset(R::ClassOf(item), L"name");
        if (on >= 0) *reinterpret_cast<R::FName*>(static_cast<char*>(item) + on) = ue_wrap::fname_utils::StringToFName(L"coal");
        E::FinishDeferredSpawn(item, at, {});
        UE_LOGI("[DIG] host: a coal buried at (%.0f,%.0f,%.0f): %p", at.X, at.Y, at.Z, item);
        return item;
    };
    static int s_step = 0;
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        int ran = 0;
        for (void* sp : R::FindObjectsByClass(L"undergroundGarbageSpawner_C"))
            if (sp && R::IsLive(sp) && !R::NameStartsWith(R::NameOf(sp), L"Default__"))
                for (int i = 0; i < 2; ++i) ran += call(sp, L"Timer", nullptr) ? 1 : 0;
        UE_LOGI("[DIG] host: the underground spawner's timer run %d times", ran);
    }
    // HOST 44 s: slot 1 beside the nearest buried item the spawner laid, outdoors on the landscape.
    if (host && s_step == 1 && t >= 44000u && t < 50000u) {
        static bool s_moved = false;
        if (!s_moved) {
            s_moved = true;
            void* hole = nullptr;
            float bestD = 1e12f;
            for (void* o : live(L"dirthole_item_C", mine, 20000.f)) {
                ue_wrap::FVector p{};
                E::TryGetActorLocation(o, p);
                if (p.X == 0.f && p.Y == 0.f) continue;
                const float d = (p.X - mine.X) * (p.X - mine.X) + (p.Y - mine.Y) * (p.Y - mine.Y);
                if (d < bestD) { bestD = d; hole = o; }
            }
            ue_wrap::FVector h{};
            if (hole && E::TryGetActorLocation(hole, h)) {
                s_spot = h;
                s_haveSpot = true;
                const bool moved = coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{h.X + 250.f, h.Y, h.Z + 800.f},
                                                                      ue_wrap::FRotator{});
                UE_LOGI("[DIG] host: slot 1 moved beside the buried item at (%.0f,%.0f,%.0f) (ok=%d)", h.X, h.Y,
                        h.Z, moved ? 1 : 0);
            }
        }
    }
    if (host && s_step == 1 && t >= 50000u) {
        s_step = 2;
        bury();
    }
    if (host && s_step == 2 && t >= 88000u) {
        s_step = 3;
        bury();
    }
    if (!host && slot == 1) {
        if (s_step == 0 && t >= 60000u) {
            s_step = 1;
            void* best = nullptr;
            float bestD = 1e12f;
            ue_wrap::FVector bestAt{};
            for (void* o : live(L"dirthole_item_C", mine, 600.f)) {
                ue_wrap::FVector p{};
                E::TryGetActorLocation(o, p);
                const float d = (p.X - mine.X) * (p.X - mine.X) + (p.Y - mine.Y) * (p.Y - mine.Y);
                if (d < bestD) { bestD = d; best = o; bestAt = p; }
            }
            if (best) coop::dig_sync::DigForDrill(bestAt, {}, 0);
            UE_LOGI("[DIG] slot 1: dug over the buried item %p at (%.0f,%.0f,%.0f)", best, bestAt.X, bestAt.Y, bestAt.Z);
        }
        if (s_step == 1 && t >= 72000u) {
            s_step = 2;
            UE_LOGI("[DIG] slot 1: a shovel into its hand (ok=%d)",
                    coop::dev::drill_hand::TakeIntoHandNow(L"shovel", L"prop_shovel_C") ? 1 : 0);
        }
        if (s_step == 2 && t >= 75000u) {
            s_step = 3;
            look(-55.f);
            UE_LOGI("[DIG] slot 1: its own useShovel (ran=%d)", call(me, L"useShovel", nullptr) ? 1 : 0);
        }
        if (s_step == 3 && t >= 90000u) {
            s_step = 4;
            UE_LOGI("[DIG] slot 1: a metal detector into its hand (ok=%d)",
                    coop::dev::drill_hand::TakeIntoHandNow(L"mdetect", L"prop_mdetect_C") ? 1 : 0);
        }
        if ((s_step == 4 && t >= 92000u) || (s_step == 5 && t >= 120000u)) {
            ++s_step;
            faceBuried();
            UE_LOGI("[DIG] slot 1: its detector switched (ran=%d)",
                    call(coop::hand_item::LocalHandActor(), L"playerHandUse_RMB", me) ? 1 : 0);
        }
        if (s_step == 5) faceBuried();
    }
    static uint64_t s_next = 0;
    if (t < 35000u || t > 155000u || t < s_next) return;
    s_next = t + 5000u;
    // Counted around slot 1, where the digging is.
    ue_wrap::FVector centre = mine;
    if (slot != 1) {
        coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(1);
        void* const b = rp && rp->valid() ? rp->GetActor() : nullptr;
        if (b) E::TryGetActorLocation(b, centre);
    }
    const size_t buried = live(L"dirthole_item_C", centre, 4000.f).size();
    const size_t holes = live(L"dirthole_C", centre, 4000.f).size();
    const size_t coals = live(L"prop_coal_C", centre, 4000.f).size();
    UE_LOGI("[DIG] %s t=%llu: within 40 m of slot 1: buried %zu, holes %zu, coals %zu; detector sent %u, pulses shown %u, beeps %u",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), buried, holes, coals,
            coop::detector_sync::Sent(), coop::detector_sync::Shown(), coop::detector_sync::Beeps());
    // Slot 1's detector: its hit, its direction and the nearest buried item, with the game's own facing test.
    if (!host && slot == 1 && s_step == 5) {
        void* const hand = coop::hand_item::LocalHandActor();
        for (void* comp : R::FindObjectsByClass(L"comp_metalDetector_C")) {
            if (!comp || !R::IsLive(comp) || R::OuterOf(comp) != hand) continue;
            const int32_t oh = R::FindPropertyOffset(R::ClassOf(comp), L"hitloc");
            const ue_wrap::FVector hit = oh >= 0 ? *reinterpret_cast<ue_wrap::FVector*>(static_cast<char*>(comp) + oh)
                                                 : ue_wrap::FVector{};
            ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(comp), L"getVector"));
            ue_wrap::FVector dir{};
            if (f.valid() && ue_wrap::Call(comp, f)) dir = f.Get<ue_wrap::FVector>(L"vector");
            float bestD = 1e12f, dot = 0.f;
            ue_wrap::FVector at{};
            for (void* o : live(L"dirthole_item_C", hit, 2500.f)) {
                ue_wrap::FVector q{};
                E::TryGetActorLocation(o, q);
                const float dx = q.X - hit.X, dy = q.Y - hit.Y, dz = q.Z - hit.Z;
                const float d = std::sqrt(dx * dx + dy * dy + dz * dz);
                if (d < bestD && d > 0.f) { bestD = d; at = q; dot = (dir.X * dx + dir.Y * dy + dir.Z * dz) / d; }
            }
            UE_LOGI("[DIG] slot 1 detector: hit (%.0f,%.0f,%.0f), direction (%.2f,%.2f,%.2f); nearest buried (%.0f,%.0f,%.0f) "
                    "%.0f cm, facing %.2f", hit.X, hit.Y, hit.Z, dir.X, dir.Y, dir.Z, at.X, at.Y, at.Z, bestD, dot);
            break;
        }
    }
    if (host && t >= 150000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=craft: the workbench's crafting. HOST 40 s: a workbench 1.2 m before it (each peer uses the bench nearest its player); 46 s and 76 s, a coal
// (prop_coal_C) dropped onto it. CLIENT slot 1, 60 s: its copy's own Update, then its craftItem with the first craft it
// offers (coalToSmall: the coal into four coal pieces), as the crafting menu's pick runs it. HOST 90 s: the same on its
// own copy. Every peer, each 5 s from 35 s (`[CRAFT]`): the coals and coal pieces within 4 m of the bench.
bool CraftMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "craft";
    return v;
}

void CraftStep(bool host, uint64_t t) {
    namespace E = ue_wrap::engine;
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const int slot = coop::players::Registry::Get().LocalPeerId();
    auto around = [](const wchar_t* cls, const ue_wrap::FVector& at) {
        int n = 0;
        for (void* o : R::FindObjectsByClass(cls)) {
            ue_wrap::FVector p{};
            if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, p)) continue;
            if ((p.X - at.X) * (p.X - at.X) + (p.Y - at.Y) * (p.Y - at.Y) + (p.Z - at.Z) * (p.Z - at.Z) < 400.f * 400.f) ++n;
        }
        return n;
    };
    auto spawn = [&](const wchar_t* cls, const ue_wrap::FVector& at) -> void* {
        void* const c = CR::ResolveClass(cls, CR::AnyFamily(), CR::Load::Immediate).cls;
        return c ? E::SpawnActor(c, at) : nullptr;
    };
    // The bench's own Update, then its craftItem with the first craft it offers.
    auto craft = [&](void* bench) -> std::wstring {
        ue_wrap::ParamFrame u(bench ? R::FindDispatchFunctionCached(R::ClassOf(bench), L"Update") : nullptr);
        if (!u.valid() || !ue_wrap::Call(bench, u)) return L"(no update)";
        const int32_t off = R::FindPropertyOffset(R::ClassOf(bench), L"objectCrafts");
        if (off < 0) return L"(no objectCrafts)";
        struct Str {
            const wchar_t* data;
            int32_t num, max;
        };
        struct Arr {
            const Str* data;
            int32_t num, max;
        };
        const Arr a = *reinterpret_cast<const Arr*>(static_cast<const char*>(bench) + off);
        if (a.num <= 0 || !a.data || !a.data[0].data) return L"(nothing to craft)";
        const std::wstring pick(a.data[0].data);
        ue_wrap::ParamFrame c(R::FindDispatchFunctionCached(R::ClassOf(bench), L"craftItem"));
        const bool ran = c.valid() && ue_wrap::field_io::WriteFStringField(c.data(), c.ParamOffset(L"result"), pick) &&
                         ue_wrap::Call(bench, c);
        return pick + (ran ? L" (ran)" : L" (did not run)");
    };
    static int s_step = 0;
    static ue_wrap::FVector s_benchAt{};
    // The bench nearest this player (every player stands at the host's place): the save may hold others.
    ue_wrap::FVector mine{};
    E::TryGetActorLocation(me, mine);
    void* bench = nullptr;
    float bestD = 600.f * 600.f;
    for (void* o : R::FindObjectsByClass(L"prop_workbench_C")) {
        ue_wrap::FVector p{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, p)) continue;
        const float d = (p.X - mine.X) * (p.X - mine.X) + (p.Y - mine.Y) * (p.Y - mine.Y);
        if (d < bestD) { bestD = d; bench = o; }
    }
    if (bench) E::TryGetActorLocation(bench, s_benchAt);
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        const float yaw = E::GetCameraRotation().Yaw * 3.14159265f / 180.f;
        void* const b = spawn(L"prop_workbench_C", {at.X + 120.f * std::cos(yaw), at.Y + 120.f * std::sin(yaw), at.Z - 60.f});
        UE_LOGI("[CRAFT] host: a workbench %p", b);
    }
    if (host && (s_step == 1 || s_step == 3) && t >= (s_step == 1 ? 46000u : 76000u) && bench) {
        ++s_step;
        UE_LOGI("[CRAFT] host: the bench %ls at (%.0f,%.0f,%.0f)", R::ToString(R::NameOf(bench)).c_str(), s_benchAt.X,
                s_benchAt.Y, s_benchAt.Z);
        UE_LOGI("[CRAFT] host: a coal dropped onto the bench %p", spawn(L"prop_coal_C", {s_benchAt.X, s_benchAt.Y, s_benchAt.Z + 140.f}));
    }
    if (!host && slot == 1 && s_step == 0 && t >= 60000u && bench) {
        UE_LOGI("[CRAFT] slot 1: the bench %ls at (%.0f,%.0f,%.0f)", R::ToString(R::NameOf(bench)).c_str(), s_benchAt.X,
                s_benchAt.Y, s_benchAt.Z);
        s_step = 1;
        UE_LOGI("[CRAFT] slot 1: crafted %ls", craft(bench).c_str());
    }
    if (host && s_step == 2 && t >= 60000u) s_step = 3;
    if (host && s_step == 4 && t >= 90000u && bench) {
        s_step = 5;
        UE_LOGI("[CRAFT] host: crafted %ls", craft(bench).c_str());
    }
    static uint64_t s_next = 0;
    if (t < 35000u || t > 130000u || t < s_next) return;
    s_next = t + 5000u;
    // Whether this save has learned the two coal recipes, and the craft sounds played here at a bench.
    auto knows = [](const wchar_t* recipe) {
        void* const save = ue_wrap::economy::SaveSlotPtr();
        const int32_t off = save ? R::FindPropertyOffset(R::ClassOf(save), L"crafts") : -1;
        if (off < 0) return -1;
        struct Arr {
            const R::FName* data;
            int32_t num, max;
        };
        const Arr a = *reinterpret_cast<const Arr*>(static_cast<const char*>(save) + off);
        for (int32_t i = 0; a.data && i < a.num; ++i)
            if (R::ToString(a.data[i]) == recipe) return 1;
        return 0;
    };
    UE_LOGI("[CRAFT] %s t=%llu: bench %d; within 4 m: coal %d, coal pieces %d; learned coalToSmall %d coalToBig %d; "
            "sounds at a bench %u, 2D refused %u", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u),
            bench ? 1 : 0, around(L"prop_coal_C", s_benchAt), around(L"prop_coal_s_C", s_benchAt), knows(L"coalToSmall"),
            knows(L"coalToBig"), coop::craft_sync::SoundsPlayed(), coop::craft_sync::SoundsRefused());
    if (host && t >= 125000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=whiteboard: a whiteboard's strokes on every peer. HOST 40 s: the world's first board, or one
// spawned 2.2 m before it; 46 s, turned until its view traces onto the board. A stroke is the game's own: the drawer
// aims at the board, its surface's initDraw(true, a pen), a sweep of its view across the board while the surface's tick
// draws, then the board's Release, as the mouse's release runs it. Slot 1 strokes at 60 s, the host at 80 s; slot 1
// holds a 25 s stroke from 95 s while the host strokes at 112 s, so the host's picture reaches slot 1 mid stroke. Every
// peer, each 5 s from 35 s (`[BOARD]`): the board's key, its picture's length, whether it is drawn on, and the lane's
// sent and applied counts.
bool BoardMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "whiteboard";
    return v;
}

void BoardStep(bool host, uint64_t t) {
    namespace E = ue_wrap::engine;
    namespace WB = ue_wrap::whiteboard;
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const int slot = coop::players::Registry::Get().LocalPeerId();
    auto board = []() -> void* {
        for (void* o : R::FindObjectsByClass(L"prop_whiteboard_C"))
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) return o;
        return nullptr;
    };
    auto aim = [&](void* b, float dyaw, float dpitch) {
        ue_wrap::FVector at{};
        void* const surf = WB::SurfaceOf(b);
        if (!surf || !E::TryGetActorLocation(surf, at)) return;
        ue_wrap::FRotator rot = coop::director::LookAt(E::GetCameraLocation(), at);
        rot.Yaw += dyaw;
        rot.Pitch += dpitch;
        E::SetControlRotation(E::GetController(me), rot);
    };
    auto hits = [&](void* b) {
        void* const surf = WB::SurfaceOf(b);
        ue_wrap::ParamFrame f(surf ? R::FindDispatchFunctionCached(R::ClassOf(surf), L"lineTrace") : nullptr);
        return f.valid() && ue_wrap::Call(surf, f) && f.Get<bool>(L"ReturnValue");
    };
    static void* s_pen = nullptr;
    auto begin = [&](void* b) {
        if (!s_pen || !R::IsLive(s_pen)) {
            void* const cls = CR::ResolveClass(L"prop_wbPen_R_C", CR::AnyFamily(), CR::Load::Immediate).cls;
            ue_wrap::FVector at{};
            E::TryGetActorLocation(me, at);
            s_pen = cls ? E::SpawnActor(cls, {at.X, at.Y, at.Z + 300.f}) : nullptr;
        }
        void* const surf = WB::SurfaceOf(b);
        ue_wrap::ParamFrame f(surf ? R::FindDispatchFunctionCached(R::ClassOf(surf), L"initDraw") : nullptr);
        return s_pen && f.valid() && f.Set<bool>(L"active", true) && f.Set<void*>(L"pen", s_pen) && ue_wrap::Call(surf, f);
    };
    auto end = [&](void* b) {
        ue_wrap::ParamFrame f(b ? R::FindDispatchFunctionCached(R::ClassOf(b), L"Release") : nullptr);
        return f.valid() && f.Set<bool>(L"pressed", false) && ue_wrap::Call(b, f);
    };
    static int s_step = 0;
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        void* b = board();
        if (!b) {
            ue_wrap::FVector at{};
            E::TryGetActorLocation(me, at);
            const float yaw = E::GetCameraRotation().Yaw;
            const float rad = yaw * 3.14159265f / 180.f;
            void* const cls = CR::ResolveClass(L"prop_whiteboard_C", CR::AnyFamily(), CR::Load::Immediate).cls;
            b = cls ? E::SpawnActor(cls, {at.X + 220.f * std::cos(rad), at.Y + 220.f * std::sin(rad), at.Z + 40.f}) : nullptr;
            if (b) E::SetActorRotation(b, ue_wrap::FRotator{0.f, yaw + 180.f, 0.f});
        }
        UE_LOGI("[BOARD] host: board %p", b);
    }
    // HOST 44 s on: aim at the board, and a second later read whether the view traces onto it (the camera follows the
    // aim a frame later); a board that does not face it is turned a quarter, up to three times.
    if (host && s_step >= 1 && s_step <= 8 && t >= 44000u + 1000u * static_cast<uint64_t>(s_step - 1)) {
        void* const b = board();
        if ((s_step & 1) == 1) {
            aim(b, 0.f, 0.f);
        } else if (hits(b)) {
            UE_LOGI("[BOARD] host: the view traces onto the board (after %d turn(s))", s_step / 2 - 1);
            s_step = 9;
        } else if (b) {
            ue_wrap::FRotator r{};
            E::TryGetActorRotation(b, r);
            E::SetActorRotation(b, ue_wrap::FRotator{r.Pitch, r.Yaw + 90.f, r.Roll});
            if (s_step == 8) UE_LOGI("[BOARD] host: the view never traced onto the board");
        }
        if (s_step != 9) ++s_step;
    }
    // The strokes: who (0 the host, 1 slot 1), start and length in ms.
    struct Stroke { int who; uint64_t at, len; };
    static const Stroke kStrokes[] = {{1, 60000, 1200}, {0, 80000, 1200}, {1, 95000, 25000}, {0, 112000, 1200}};
    static int s_state[4] = {};   // 0 not begun, 1 drawing, 2 released
    for (int i = 0; i < 4; ++i) {
        const Stroke& k = kStrokes[i];
        if ((k.who == 0) != host || (k.who == 1 && slot != 1)) continue;
        void* const b = board();
        if (!b) continue;
        const float pitch = -4.f + 2.f * static_cast<float>(i);
        if (s_state[i] == 0 && t >= k.at) {
            s_state[i] = 1;
            aim(b, -10.f, pitch);
            const bool began = begin(b);
            UE_LOGI("[BOARD] %s: stroke %d begins (initDraw=%d, traces=%d)", host ? "host" : "slot 1", i, began ? 1 : 0,
                    hits(b) ? 1 : 0);
        } else if (s_state[i] == 1 && t < k.at + k.len) {
            aim(b, -10.f + 20.f * static_cast<float>(t - k.at) / static_cast<float>(k.len), pitch);
        } else if (s_state[i] == 1) {
            s_state[i] = 2;
            const bool ran = end(b);
            UE_LOGI("[BOARD] %s: stroke %d released (ran=%d), picture %zu", host ? "host" : "slot 1", i, ran ? 1 : 0,
                    WB::PictureOf(WB::SurfaceOf(b)).size());
        }
    }
    static uint64_t s_next = 0;
    if (t < 35000u || t > 165000u || t < s_next) return;
    s_next = t + 5000u;
    void* const b = board();
    void* const surf = WB::SurfaceOf(b);
    UE_LOGI("[BOARD] %s t=%llu: board key %016llx picture %zu active %d; lane sent %llu applied %llu", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), static_cast<unsigned long long>(WB::KeyOf(b)),
            surf ? WB::PictureOf(surf).size() : static_cast<size_t>(0), surf && WB::IsActive(surf) ? 1 : 0,
            static_cast<unsigned long long>(coop::whiteboard_sync::SentCount()),
            static_cast<unsigned long long>(coop::whiteboard_sync::AppliedCount()));
    if (host && t >= 160000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=hosefaucet: a faucet and a hose a client lays where the host never held a coil. CLIENT slot 1,
// 50 s: a faucet 1.5 m before it, as a faucet kit's use leaves one; 55 s: a hose from it, laying (its tick on), as the
// coil's first use starts one; 58 s: the hose finished along three points from the faucet to 4 m past it, as the coil's
// second use finishes it. Slot 1, 95 s: the faucet's own action 7, as its radial menu takes it up. Every peer, each 5 s
// from 35 s (`[HOSE]`): whether the hose class is loaded, every faucet's key and every hose's key, laying and faucet.
bool HoseFaucetMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "hosefaucet";
    return v;
}

void HoseFaucetStep(bool host, uint64_t t) {
    namespace E = ue_wrap::engine;
    namespace H = ue_wrap::ground_hose;
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const int slot = coop::players::Registry::Get().LocalPeerId();
    static void* s_faucet = nullptr;
    static void* s_hose = nullptr;
    static int s_step = 0;
    auto live = [](void* o) { return o && R::IsLive(o); };
    if (!host && slot == 1 && s_step == 0 && t >= 50000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        const float yaw = E::GetCameraRotation().Yaw * 3.14159265f / 180.f;
        void* const cls = ue_wrap::asset_load::LoadObjectByPath(L"/Game/objects/faucet.faucet_C");
        s_faucet = cls ? E::SpawnActor(cls, {at.X + 150.f * std::cos(yaw), at.Y + 150.f * std::sin(yaw), at.Z - 80.f}) : nullptr;
        UE_LOGI("[HOSE] slot 1: a faucet %p", s_faucet);
    }
    if (!host && slot == 1 && s_step == 1 && t >= 55000u) {
        s_step = 2;
        ue_wrap::asset_load::LoadObjectByPath(L"/Game/objects/prop_hose.prop_hose_C");
        ue_wrap::FVector f{};
        if (live(s_faucet) && E::TryGetActorLocation(s_faucet, f) && (s_hose = H::Spawn(f)) != nullptr)
            E::SetActorTickEnabled(s_hose, true);
        UE_LOGI("[HOSE] slot 1: a hose laying from it %p", s_hose);
    }
    if (!host && slot == 1 && s_step == 2 && t >= 58000u) {
        s_step = 3;
        ue_wrap::FVector f{}, m{};
        ue_wrap::save_record::SaveRecord rec;
        bool ok = false;
        if (live(s_faucet) && live(s_hose) && E::TryGetActorLocation(s_faucet, f) && E::TryGetActorLocation(me, m) &&
            H::Capture(s_hose, rec)) {
            const float dx = f.X - m.X, dy = f.Y - m.Y, d = std::sqrt(dx * dx + dy * dy) + 1.f;
            const float ex = f.X + 400.f * dx / d, ey = f.Y + 400.f * dy / d;
            rec.vectors = {{{f.X, f.Y, f.Z - 70.f}, {(f.X + ex) / 2, (f.Y + ey) / 2, f.Z}, {ex, ey, f.Z}}};
            rec.names = {{ue_wrap::appliance::GetKeyString(s_faucet), L"None"}};
            ok = H::Apply(s_hose, rec, s_faucet, nullptr, ue_wrap::save_record::ClassLoad::Immediate);
        }
        UE_LOGI("[HOSE] slot 1: the hose finished (ok=%d)", ok ? 1 : 0);
    }
    if (!host && slot == 1 && s_step == 3 && t >= 95000u) {
        s_step = 4;
        UE_LOGI("[HOSE] slot 1: the faucet's action 7 (ok=%d)",
                live(s_faucet) && ue_wrap::appliance::CallAction(s_faucet, me, 7) ? 1 : 0);
    }
    static uint64_t s_next = 0;
    if (t < 35000u || t > 175000u || t < s_next) return;
    s_next = t + 5000u;
    std::wstring faucets, hoses;
    for (void* o : R::FindObjectsByClass(L"faucet_C"))
        if (live(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) faucets += ue_wrap::appliance::GetKeyString(o) + L" ";
    std::vector<void*> hs;
    H::ListHoses(hs);
    for (void* h : hs)
        hoses += H::KeyOf(h) + (H::IsLaying(h) ? L"(laying" : L"(done") + (H::FaucetOf(h) ? L",tied) " : L",untied) ");
    UE_LOGI("[HOSE] %s t=%llu: hose class %d; faucets [%ls]; hoses [%ls]", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), H::HoseClass() ? 1 : 0, faucets.c_str(), hoses.c_str());
    if (host && t >= 170000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=skelechair: the skeleton in the centre chair. HOST 40 s: every triggerBase_skeleChair_C, every
// trigger box whose `objects` names one (its class, name, place, count and filter), skeletonChair_C's class chain and the
// centre chair. HOST 60 s: slot 1 moved into that box, so the host's box runs for its puppet and slot 1's own; HOST 80 s,
// with no skeleton yet, the trigger's own runTrigger. Every peer, each 5 s from 35 s (`[SKELE]`):
// every skeletonChair_C here and its place, and the centre chair's place and yaw.
bool SkeleMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "skelechair";
    return v;
}

void SkeleStep(coop::net::Session& session, bool host, uint64_t t) {
    namespace E = ue_wrap::engine;
    auto live = [](const wchar_t* cls) {
        std::vector<void*> out;
        for (void* o : R::FindObjectsByClass(cls))
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) out.push_back(o);
        return out;
    };
    auto chair = [&]() -> void* {
        void* const gm = R::FindObjectByClass(L"mainGamemode_C");
        ue_wrap::ParamFrame f(gm ? R::FindDispatchFunctionCached(R::ClassOf(gm), L"getObjectFromKey") : nullptr);
        const R::FName key = ue_wrap::fname_utils::StringToFName(L"centerChair");
        if (!f.valid() || !(f.Set<R::FName>(L"key", key) || f.Set<R::FName>(L"Key", key)) || !ue_wrap::Call(gm, f)) return nullptr;
        void* const o = f.Get<void*>(L"output");
        return o && R::IsLive(o) ? o : nullptr;
    };
    static int s_step = 0;
    static ue_wrap::FVector s_box{};
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        const auto trig = live(L"triggerBase_skeleChair_C");
        for (void* tr : trig) {
            ue_wrap::FVector at{};
            E::TryGetActorLocation(tr, at);
            UE_LOGI("[SKELE] host: trigger %ls at (%.0f,%.0f,%.0f)", R::ToString(R::NameOf(tr)).c_str(), at.X, at.Y, at.Z);
        }
        for (const wchar_t* bc : {L"trigger_box_C", L"trigger_box_N_C", L"trigger_box_AB_C"})
            for (void* box : live(bc)) {
                const int32_t off = R::FindPropertyOffset(R::ClassOf(box), L"objects");
                if (off < 0) continue;
                void** const data = *reinterpret_cast<void***>(static_cast<char*>(box) + off);
                const int32_t num = *reinterpret_cast<int32_t*>(static_cast<char*>(box) + off + 8);
                for (int32_t i = 0; data && i < num && i < 64; ++i) {
                    void* const o = data[i];
                    if (!o || !R::IsLive(o) || !R::NameEquals(R::NameOf(R::ClassOf(o)), L"triggerBase_skeleChair_C")) continue;
                    ue_wrap::FVector at{};
                    E::TryGetActorLocation(box, at);
                    s_box = at;
                    const int32_t no = R::FindPropertyOffset(R::ClassOf(box), L"n");
                    const int32_t fo = R::FindPropertyOffset(R::ClassOf(box), L"filter");
                    UE_LOGI("[SKELE] host: box %ls (%ls) at (%.0f,%.0f,%.0f) n=%d filter=%d names it", R::ToString(R::NameOf(box)).c_str(), bc,
                            at.X, at.Y, at.Z, no >= 0 ? *reinterpret_cast<int32_t*>(static_cast<char*>(box) + no) : -1,
                            fo >= 0 ? *reinterpret_cast<int32_t*>(static_cast<char*>(box) + fo + 8) : -1);
                }
            }
        void* const cls = CR::ResolveClass(L"skeletonChair_C", CR::AnyFamily(), CR::Load::Immediate).cls;
        std::wstring chain;
        for (void* c = cls; c; c = R::SuperStructOf(c)) chain += R::ToString(R::NameOf(c)) + L" < ";
        UE_LOGI("[SKELE] host: skeletonChair_C chain %ls; %zu trigger(s); centre chair %p", chain.c_str(), trig.size(), chair());
    }
    if (host && s_step == 1 && t >= 60000u) {
        s_step = 2;
        UE_LOGI("[SKELE] host: slot 1 moved into the box (ok=%d)",
                coop::teleport_client::OrderToPose(session, 1, s_box, ue_wrap::FRotator{}) ? 1 : 0);
    }
    if (host && s_step == 2 && t >= 80000u) {
        s_step = 3;
        if (!live(L"skeletonChair_C").empty()) return;
        const auto trig = live(L"triggerBase_skeleChair_C");
        void* const tr = trig.empty() ? nullptr : trig.front();
        ue_wrap::ParamFrame f(tr ? R::FindDispatchFunctionCached(R::ClassOf(tr), L"runTrigger") : nullptr);
        const bool ran = f.valid() && f.Set<void*>(L"owner", nullptr) && f.Set<int32_t>(L"index", 0) && ue_wrap::Call(tr, f);
        UE_LOGI("[SKELE] host: runTrigger ran=%d", ran ? 1 : 0);
    }
    static uint64_t s_next = 0;
    if (t < 35000u || t > 120000u || t < s_next) return;
    s_next = t + 5000u;
    const auto sk = live(L"skeletonChair_C");
    ue_wrap::FVector at{};
    if (!sk.empty()) E::TryGetActorLocation(sk.front(), at);
    void* const c = chair();
    ue_wrap::FVector ca{};
    ue_wrap::FRotator cr{};
    if (c) E::TryGetActorLocation(c, ca);
    const float yaw = c && E::TryGetActorRotation(c, cr) ? cr.Yaw : 0.f;
    UE_LOGI("[SKELE] %s t=%llu: %zu skeleton(s) first at (%.0f,%.0f,%.0f); centre chair %ls at (%.0f,%.0f,%.0f) yaw %.0f",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), sk.size(), at.X, at.Y, at.Z,
            c ? R::ToString(R::NameOf(c)).c_str() : L"-", ca.X, ca.Y, ca.Z, yaw);
    if (host && t >= 115000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=soap: a soap bar's uses. HOST 40 s: a soap bar of five 1.5 m before it. CLIENT slot 1, 55 s: a
// sponge into its hand; 60 s and 64 s: the bar's own playerUsedOn with its held sponge, its sponge dried between, as a
// player's use with a dry sponge runs it. HOST 80 s: a sponge into its hand and one use of its own. Every peer, each 4 s
// from 35 s (`[SOAP]`): every bar's element id and count, and its held sponge's soap.
bool SoapMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "soap";
    return v;
}

void SoapStep(bool host, uint64_t t) {
    namespace E = ue_wrap::engine;
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const int slot = coop::players::Registry::Get().LocalPeerId();
    auto bar = []() -> void* {
        for (void* o : R::FindObjectsByClass(L"prop_food_soap_C"))
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) return o;
        return nullptr;
    };
    auto field = [](void* o, const wchar_t* n) -> char* {
        const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), n) : -1;
        return off >= 0 ? static_cast<char*>(o) + off : nullptr;
    };
    auto use = [&](void* b) {
        void* const sponge = coop::hand_item::LocalHandActor();
        if (char* const s = field(sponge, L"soapamount")) *reinterpret_cast<float*>(s) = 0.f;
        ue_wrap::ParamFrame f(b ? R::FindDispatchFunctionCached(R::ClassOf(b), L"playerUsedOn") : nullptr);
        return sponge && f.valid() && f.Set<void*>(L"player", me) && f.Set<void*>(L"holdObject", sponge) && ue_wrap::Call(b, f);
    };
    static int s_step = 0;
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        const float yaw = E::GetCameraRotation().Yaw * 3.14159265f / 180.f;
        void* const cls = CR::ResolveClass(L"prop_food_soap_C", CR::AnyFamily(), CR::Load::Immediate).cls;
        void* const b = cls ? E::SpawnActor(cls, {at.X + 150.f * std::cos(yaw), at.Y + 150.f * std::sin(yaw), at.Z}) : nullptr;
        char* const n = field(b, L"soapamount");
        const int32_t was = n ? *reinterpret_cast<int32_t*>(n) : -1;
        if (n) *reinterpret_cast<int32_t*>(n) = 5;
        UE_LOGI("[SOAP] host: a soap bar %p (its own count %d, set to 5)", b, was);
    }
    if (!host && slot == 1 && s_step == 0 && t >= 55000u) {
        s_step = 1;
        UE_LOGI("[SOAP] slot 1: a sponge into its hand (ok=%d)",
                coop::dev::drill_hand::TakeIntoHandNow(L"sponge", L"prop_sponge_C") ? 1 : 0);
    }
    if (!host && slot == 1 && (s_step == 1 || s_step == 2) && t >= (s_step == 1 ? 60000u : 64000u)) {
        ++s_step;
        UE_LOGI("[SOAP] slot 1: used the bar with its sponge (ran=%d)", use(bar()) ? 1 : 0);
    }
    if (host && s_step == 1 && t >= 80000u) {
        s_step = 2;
        const bool took = coop::dev::drill_hand::TakeIntoHandNow(L"sponge", L"prop_sponge_C");
        UE_LOGI("[SOAP] host: a sponge into its hand (ok=%d)", took ? 1 : 0);
    }
    if (host && s_step == 2 && t >= 84000u) {
        s_step = 3;
        UE_LOGI("[SOAP] host: used the bar with its sponge (ran=%d)", use(bar()) ? 1 : 0);
    }
    static uint64_t s_next = 0;
    if (t < 35000u || t > 120000u || t < s_next) return;
    s_next = t + 4000u;
    void* const b = bar();
    char* const n = field(b, L"soapamount");
    char* const sp = field(coop::hand_item::LocalHandActor(), L"soapamount");
    UE_LOGI("[SOAP] %s t=%llu: bar eid=%u count=%d; held sponge soap=%.0f", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), b ? static_cast<unsigned>(coop::element::Registry::Get().EidForActor(b)) : 0u,
            n ? *reinterpret_cast<int32_t*>(n) : -1, sp ? *reinterpret_cast<float*>(sp) : -1.f);
    if (host && t >= 115000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=xmaslights: strings of Christmas lights laid and taken down. HOST 40 s: a string of three points
// 2 m before it, laid as a held spool's clicks lay one (the string's own addLight, then Finish). CLIENT slot 1, 50 s: one
// of its own beside its body, without lights (`nolight`, as the no-light spool lays). Slot 1, 75 s: takes the host's
// down with its action 7, as its radial menu does. Every peer, each 5 s from 35 s (`[XMAS]`): every string, its key,
// whether it is finished, its nolight, its point and light counts, and its place.
bool XmasMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "xmaslights";
    return v;
}

int32_t XmasCount(void* o, const wchar_t* arr) {
    const int32_t off = R::FindPropertyOffset(R::ClassOf(o), arr);
    return off >= 0 ? *reinterpret_cast<const int32_t*>(static_cast<const char*>(o) + off + 8) : -1;
}

void* XmasLay(const ue_wrap::FVector& at, float yaw, bool noLight) {
    namespace E = ue_wrap::engine;
    void* const cls = CR::ResolveClass(L"xmaslight_C", CR::AnyFamily(), CR::Load::Immediate).cls;
    void* const s = cls ? E::SpawnActor(cls, at) : nullptr;
    if (!s) return nullptr;
    if (noLight) {
        int32_t off = -1;
        uint8_t mask = 0;
        if (R::FindBoolProperty(R::ClassOf(s), L"nolight", off, mask)) static_cast<uint8_t*>(s)[off] |= mask;
    }
    const float c = std::cos(yaw + 1.5708f), n = std::sin(yaw + 1.5708f);
    for (int i = 0; i < 3; ++i) {
        ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(s), L"addLight"));
        const ue_wrap::FVector p{at.X + c * 80.f * i, at.Y + n * 80.f * i, at.Z + 60.f + 20.f * (i % 2)};
        if (!f.valid() || !f.Set<ue_wrap::FVector>(L"loc", p) || !ue_wrap::Call(s, f)) return nullptr;
    }
    ue_wrap::ParamFrame fin(R::FindDispatchFunctionCached(R::ClassOf(s), L"Finish"));
    return fin.valid() && ue_wrap::Call(s, fin) ? s : nullptr;
}

void XmasStep(bool host, uint64_t t) {
    namespace E = ue_wrap::engine;
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    ue_wrap::FVector mine{};
    E::TryGetActorLocation(me, mine);
    const float yaw = E::GetCameraRotation().Yaw * 3.14159265f / 180.f;
    const int slot = coop::players::Registry::Get().LocalPeerId();
    static int s_step = 0;
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        void* const s = XmasLay({mine.X + 200.f * std::cos(yaw), mine.Y + 200.f * std::sin(yaw), mine.Z}, yaw, false);
        UE_LOGI("[XMAS] host: laid a string %p", s);
    }
    if (!host && slot == 1 && s_step == 0 && t >= 50000u) {
        s_step = 1;
        void* const s = XmasLay({mine.X - 150.f * std::sin(yaw), mine.Y + 150.f * std::cos(yaw), mine.Z}, yaw, true);
        UE_LOGI("[XMAS] slot 1: laid a string without lights %p", s);
    }
    if (!host && slot == 1 && s_step == 1 && t >= 75000u) {
        s_step = 2;
        void* pick = nullptr;
        float pickD = -1.f;
        for (void* o : R::FindObjectsByClass(L"xmaslight_C")) {
            ue_wrap::FVector at{};
            if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || BoolOf(o, L"nolight") == 1 ||
                !E::TryGetActorLocation(o, at))
                continue;
            const float d = (at.X - mine.X) * (at.X - mine.X) + (at.Y - mine.Y) * (at.Y - mine.Y);
            if (d > pickD) { pickD = d; pick = o; }
        }
        ue_wrap::ParamFrame pf(pick ? R::FindDispatchFunction(R::ClassOf(pick), L"actionOptionIndex", nullptr) : nullptr);
        const bool ran = pf.valid() && pf.Set<void*>(L"player", me) && pf.Set<uint8_t>(L"action", 7) && ue_wrap::Call(pick, pf);
        UE_LOGI("[XMAS] slot 1: took the host's string down (%.0f m away, ran=%d)", pickD >= 0.f ? std::sqrt(pickD) / 100.f : -1.f,
                ran ? 1 : 0);
    }
    static uint64_t s_next = 0;
    if (t < 35000u || t > 160000u || t < s_next) return;
    s_next = t + 5000u;
    int n = 0;
    for (void* o : R::FindObjectsByClass(L"xmaslight_C")) {
        ue_wrap::FVector at{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, at)) continue;
        ++n;
        static R::InstanceOffset s_key(L"Key");
        const int32_t ko = s_key.Of(o);
        const std::wstring key = ko >= 0 ? R::ToString(*reinterpret_cast<const R::FName*>(static_cast<const char*>(o) + ko)) : L"?";
        UE_LOGI("[XMAS] %s t=%llu: string key=%ls fin=%d nolight=%d points=%d lights=%d at=(%.0f,%.0f,%.0f)",
                host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), key.c_str(), BoolOf(o, L"fin"),
                BoolOf(o, L"nolight"), XmasCount(o, L"spheres"), XmasCount(o, L"lights"), at.X, at.Y, at.Z);
    }
    UE_LOGI("[XMAS] %s t=%llu: %d strings", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), n);
    if (host && t >= 155000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=chipcue: a woodchipper's chipping on every peer. HOST: 40 s the woodchipper nearest it, or one
// spawned 2 m before it; 110 s its chippingSnd(true), as its intake runs it when it eats; 130 s chippingSnd(false). Every
// peer, each 2 s from 60 s to 150 s (`[CHIP]`): that chipper's chip loop sound active, and its power2.
bool ChipCueMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "chipcue";
    return v;
}

void ChipCueStep(bool host, uint64_t t) {
    namespace E = ue_wrap::engine;
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    ue_wrap::FVector mine{};
    E::TryGetActorLocation(me, mine);
    auto nearest = [&]() -> void* {
        void* best = nullptr;
        float bestD = 1e30f;
        for (void* o : R::FindObjectsByClass(L"woodchipper_C")) {
            ue_wrap::FVector at{};
            if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, at)) continue;
            const float d = (at.X - mine.X) * (at.X - mine.X) + (at.Y - mine.Y) * (at.Y - mine.Y);
            if (d < bestD) { bestD = d; best = o; }
        }
        return best;
    };
    static int s_step = 0;
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        if (!nearest()) {
            void* const cls = CR::ResolveClass(L"woodchipper_C", CR::AnyFamily(), CR::Load::Immediate).cls;
            const ue_wrap::FRotator rot = E::GetCameraRotation();
            const float yaw = rot.Yaw * 3.14159265f / 180.f;
            void* const c = cls ? E::SpawnActor(cls, {mine.X + 200.f * std::cos(yaw), mine.Y + 200.f * std::sin(yaw), mine.Z}) : nullptr;
            UE_LOGI("[CHIP] host: a woodchipper spawned %p", c);
        }
    }
    auto chipping = [&](bool on) {
        void* const c = nearest();
        ue_wrap::ParamFrame f(c ? R::FindDispatchFunctionCached(R::ClassOf(c), L"chippingSnd") : nullptr);
        return f.valid() && f.Set<bool>(L"active", on) && ue_wrap::Call(c, f);
    };
    if (host && s_step == 1 && t >= 110000u) {
        s_step = 2;
        UE_LOGI("[CHIP] host: chippingSnd(true)=%d", chipping(true) ? 1 : 0);
    }
    if (host && s_step == 2 && t >= 130000u) {
        s_step = 3;
        UE_LOGI("[CHIP] host: chippingSnd(false)=%d", chipping(false) ? 1 : 0);
    }
    static uint64_t s_next = 0;
    if (t < 60000u || t > 150000u || t < s_next) return;
    s_next = t + 2000u;
    void* const c = nearest();
    if (!c) return;
    const int32_t lo = R::FindPropertyOffset(R::ClassOf(c), L"woodchipper_chiploop");
    void* const loop = lo >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(c) + lo) : nullptr;
    ue_wrap::ParamFrame act(loop ? R::FindDispatchFunctionCached(R::ClassOf(loop), L"IsActive") : nullptr);
    const bool active = act.valid() && ue_wrap::Call(loop, act) && act.Get<bool>(L"ReturnValue");
    const int32_t po = R::FindPropertyOffset(R::ClassOf(c), L"power2");
    const float power2 = po >= 0 ? *reinterpret_cast<const float*>(static_cast<const char*>(c) + po) : -1.f;
    UE_LOGI("[CHIP] %s t=%llu: chip loop active=%d power2=%.2f", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), active ? 1 : 0, power2);
    if (host && t >= 145000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=catalog: HOST, at 20 s, the game's store table (list_store) and prop table (list_props), a row a
// line (`[CATALOG]`, the table, the row, then each column's name and value), every column read through the engine's own
// column getter.
bool Catalog() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "catalog";
    return v;
}

void DumpTable(const wchar_t* name) {
    void* const table = R::FindObject(name, L"DataTable");
    void* const rs = table ? ue_wrap::data_table::RowStruct(table) : nullptr;
    std::vector<ue_wrap::data_table::RowRef> rows;
    if (!rs || !ue_wrap::data_table::Rows(table, rows, "entity_probe")) {
        UE_LOGW("[CATALOG] %ls: not found", name);
        return;
    }
    std::vector<std::wstring> cols;
    std::vector<std::vector<std::wstring>> vals;
    for (const auto& fld : R::EnumerateStructFields(rs)) {
        std::vector<std::wstring> v;
        if (!ue_wrap::data_table::ColumnAsStrings(table, fld.name, v)) continue;
        cols.push_back(fld.name.substr(0, fld.name.find(L'_')));
        vals.push_back(std::move(v));
    }
    UE_LOGI("[CATALOG] %ls: %zu rows, %zu columns (the first column holds %zu strings)", name, rows.size(), cols.size(),
            vals.empty() ? size_t{0} : vals[0].size());
    for (size_t i = 0; i < rows.size(); ++i) {
        std::wstring line = R::ToString(rows[i].key) + L" |";
        for (size_t c = 0; c < cols.size(); ++c) {
            // A column's strings are its rows', in the RowMap's order (no title row on this build).
            const size_t at = i;
            std::wstring v = at < vals[c].size() ? vals[c][at] : L"?";
            if (v.size() > 120) v = v.substr(0, 120);
            line += L" " + cols[c] + L"=" + v;
        }
        UE_LOGI("[CATALOG] %ls %ls", name, line.c_str());
    }
}

// VOTVCOOP_ENTITY_PROBE=scrap: a trash pile's scoop. HOST 40 s: slot 1 moved beside the first actorChipPile_C, whose
// place every peer is told by that pile; CLIENT slot 1, 55 s: the pile nearest its body runs its own turnIntoScrap,
// as the shovel's dig does. Every peer, each 5 s to 120 s (`[SCRAP]`): its piles, and whether one stands at the place.
bool Scrap() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "scrap";
    return v;
}

bool Four() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "four";
    return v;
}

bool Real() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "real";
    return v;
}

// `fn` on the first live `cls`, or on `holder`'s field when `cls` is null.
bool RunOn(const wchar_t* cls, const wchar_t* fn) {
    for (void* o : R::FindObjectsByClass(cls)) {
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__")) continue;
        void* const f = R::FindDispatchFunction(R::ClassOf(o), fn, nullptr);
        ue_wrap::ParamFrame pf(f);
        return pf.valid() && ue_wrap::Call(o, pf);
    }
    return false;
}

int g_realStep = 0;
void RealStep(uint64_t t) {
    if (g_realStep == 0 && t >= 35000u) {
        g_realStep = 1;
        // As the day cycle's superFogEvent does past its 5 % roll: the super fog at the origin, whose own spawnUfo mints
        // the Thunder Wisp.
        const CR::Resolved r = CR::ResolveClass(L"superFog_C", CR::AnyFamily(), CR::Load::Immediate);
        void* const fog = r.state == CR::ClassState::Found && r.cls ? E::SpawnActor(r.cls, ue_wrap::FVector{}) : nullptr;
        UE_LOGI("[ENTITY] host: the super fog spawned as its event spawns it (spawned=%d)", fog ? 1 : 0);
    }
    if (g_realStep == 1 && t >= 75000u) {
        g_realStep = 2;
        UE_LOGI("[ENTITY] host: the signal screen's spawn_trifo (ran=%d)",
                RunOn(L"analogDScreenTest_C", L"spawn_trifo") ? 1 : 0);
    }
}

uint64_t g_startAt = 0, g_nextLog = 0;
size_t g_next = 0;
void* g_spawned = nullptr;
uint64_t g_spawnedAt = 0;

size_t LiveCount(const wchar_t* cls) {
    size_t n = 0;
    for (void* o : R::FindObjectsByClass(cls))
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) ++n;
    return n;
}

void* Field(void* obj, const wchar_t* name) {
    const int32_t off = obj ? R::FindPropertyOffset(R::ClassOf(obj), name) : -1;
    if (off < 0) return nullptr;
    void* v = nullptr;
    std::memcpy(&v, static_cast<const uint8_t*>(obj) + off, sizeof(v));
    return v && R::IsLive(v) ? v : nullptr;
}

int RunMany(const wchar_t* cls, const wchar_t* fn, int times) {
    int n = 0;
    for (int i = 0; i < times; ++i) n += RunOn(cls, fn) ? 1 : 0;
    return n;
}

void Drive() {
    UE_LOGI("[ANOM] drive: log.Teleport=%d gost.Teleport=%d booth.Timer=%d goat.lookPlace=%d gm.tickerBody=%d "
            "gm.tickerFunguy=%d mimic.gen=%d",
            RunMany(L"log_C", L"Teleport", 1), RunMany(L"gost_C", L"Teleport", 1), RunMany(L"teleBooth_C", L"Timer", 40),
            RunMany(L"goat_C", L"lookPlace", 60), RunMany(L"mainGamemode_C", L"tickerBody", 300),
            RunMany(L"mainGamemode_C", L"tickerFunguy", 300),
            RunMany(L"impostorPropsMaster_C", L"gen", 10));
}

std::wstring Points(const wchar_t* cls) {
    std::wstring out;
    int k = 0;
    for (void* o : R::FindObjectsByClass(cls)) {
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__")) continue;
        ue_wrap::FVector at{};
        if (void* stand = std::wcscmp(cls, L"goat_C") == 0 ? Field(o, L"goatstand") : nullptr)
            at = ue_wrap::engine::GetComponentLocation(stand);
        else E::TryGetActorLocation(o, at);
        if (++k > 4) break;
        out += L"(" + std::to_wstring(static_cast<int>(at.X / 1000.f)) + L"," +
               std::to_wstring(static_cast<int>(at.Y / 1000.f)) + L")";
    }
    return out;
}

// Each class with a live one: its count and its first points; then the owners of each part.
void Census(bool host, uint64_t t) {
    std::wstring line;
    for (size_t i = 0; i < ListCount(); ++i)
        if (const size_t n = LiveCount(List()[i])) line += std::wstring(List()[i]) + L"=" + std::to_wstring(n) + Points(List()[i]) + L" ";
    UE_LOGI("[ANOM] %s t=%llu: %ls", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), line.c_str());
    for (const wchar_t* part : kParts) {
        std::map<std::wstring, std::wstring> owners;
        for (void* c : R::FindObjectsByClass(part)) {
            if (!c || !R::IsLive(c) || R::NameStartsWith(R::NameOf(c), L"Default__")) continue;
            void* const a = R::OuterOf(c);
            if (!a || !R::IsLive(a)) continue;
            ue_wrap::FVector at{};
            E::TryGetActorLocation(a, at);
            owners[R::ClassNameOf(a)] += L"(" + std::to_wstring(static_cast<int>(at.X / 1000.f)) + L"," +
                                         std::to_wstring(static_cast<int>(at.Y / 1000.f)) + L")";
        }
        std::wstring o;
        for (const auto& kv : owners) o += kv.first + kv.second + L" ";
        UE_LOGI("[ANOM] %s t=%llu %ls: %ls", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), part,
                o.c_str());
    }
}

void* First(const wchar_t* cls) {
    void* one[1];
    return ue_wrap::world_instances::Find(cls, one, 1) > 0 && R::IsLive(one[0]) ? one[0] : nullptr;
}

bool SetBool(void* obj, const wchar_t* name, bool v) {
    int32_t off = -1;
    uint8_t mask = 0;
    if (!obj || !R::FindBoolProperty(R::ClassOf(obj), name, off, mask)) return false;
    uint8_t* const b = static_cast<uint8_t*>(obj) + off;
    *b = static_cast<uint8_t>(v ? (*b | mask) : (*b & ~mask));
    return true;
}

bool SetFloat(void* obj, const wchar_t* name, float v) {
    const int32_t off = obj ? R::FindPropertyOffset(R::ClassOf(obj), name) : -1;
    if (off < 0) return false;
    std::memcpy(static_cast<uint8_t*>(obj) + off, &v, sizeof(v));
    return true;
}

void* SpawnStamped(const wchar_t* name, const ue_wrap::FVector& at) {
    const CR::Resolved r = CR::ResolveClass(name, CR::AnyFamily(), CR::Load::Immediate);
    if (r.state != CR::ClassState::Found || !r.cls) return nullptr;
    void* const a = E::BeginDeferredSpawn(r.cls, at, ue_wrap::FRotator{});
    if (!a) return nullptr;
    ue_wrap::spawner_stamp::Stamp(r.cls, a);
    return E::FinishDeferredSpawn(a, at, ue_wrap::FRotator{}) ? a : nullptr;
}

// VOTVCOOP_ENTITY_PROBE=wire: wires and their circuit. HOST 40 s: a battery, a button and two bulbs 2 m before it, and
// every client moved beside them. HOST 55 s: a wire from the battery to the second bulb, drawn as the wire tool draws.
// Slot 1, 65 s: a wire from the button to the first bulb; 75 s and 80 s: a press of the button; 90 s: a cut of the
// host's wire. Every peer, each 2 s from 50 s (`[WIRE]`): the wires near the layout, each bulb lit or not, and the
// lane's counters.
bool WireMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "wire";
    return v;
}
void* WireNearest(const wchar_t* cls, const ue_wrap::FVector& at, int skip = 0) {
    std::vector<std::pair<float, void*>> v;
    for (void* o : R::FindObjectsByClass(cls)) {
        ue_wrap::FVector q{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
        const float d = (q.X - at.X) * (q.X - at.X) + (q.Y - at.Y) * (q.Y - at.Y) + (q.Z - at.Z) * (q.Z - at.Z);
        if (d < 1500.f * 1500.f) v.push_back({d, o});
    }
    std::sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    return skip < static_cast<int>(v.size()) ? v[skip].second : nullptr;
}
void* WireDraw(void* a, void* b) {
    void* const me = coop::players::Registry::Get().Local();
    void* const cls = R::FindClass(L"wire_C");
    ue_wrap::FVector la{}, lb{};
    if (!me || !cls || !a || !b || !E::TryGetActorLocation(a, la) || !E::TryGetActorLocation(b, lb)) return nullptr;
    void* const w = E::SpawnActor(cls, la);
    if (!w) return nullptr;
    ue_wrap::ParamFrame fa(R::FindDispatchFunctionCached(R::ClassOf(w), L"attach_a"));
    if (fa.valid() && ue_wrap::hit_result::Write(fa, L"hit", a, E::RootComponentOf(a), la) && fa.Set<void*>(L"player", me))
        ue_wrap::Call(w, fa);
    if (!R::IsLive(w)) return nullptr;
    ue_wrap::ParamFrame fb(R::FindDispatchFunctionCached(R::ClassOf(w), L"attach_b"));
    if (fb.valid() && ue_wrap::hit_result::Write(fb, L"hit", b, E::RootComponentOf(b), lb) && fb.Set<void*>(L"player", me))
        ue_wrap::Call(w, fb);
    return R::IsLive(w) ? w : nullptr;
}
bool WireLit(void* bulb) {
    const int32_t off = bulb ? R::FindPropertyOffset(R::ClassOf(bulb), L"pointlight") : -1;
    void* const c = off >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(bulb) + off) : nullptr;
    if (!c || !R::IsLive(c)) return false;
    ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(c), L"IsVisible"));
    return f.valid() && ue_wrap::Call(c, f) && f.Get<bool>(L"ReturnValue");
}
void WireStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const int slot = coop::players::Registry::Get().LocalPeerId();
    static ue_wrap::FVector s_base{};
    static bool s_haveBase = false;
    static int s_step = 0;
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 200.f, at.Y, at.Z};
        s_haveBase = true;
        struct P { const wchar_t* cls; float dy; };
        static const P kLay[] = {{L"prop_wireComponent_button_C", 0.f}, {L"prop_wireComponent_bulb_C", 60.f},
                                 {L"prop_wirebattery_C", -60.f}, {L"prop_wireComponent_bulb_C", -120.f}};
        for (const P& q : kLay) {
            void* const a = SpawnStamped(q.cls, ue_wrap::FVector{s_base.X, s_base.Y + q.dy, s_base.Z});
            UE_LOGI("[WIRE] host: %ls laid (ok=%d)", q.cls, a ? 1 : 0);
        }
        for (int c = 1; c <= 2; ++c)
            coop::teleport_client::OrderToPose(session, c, ue_wrap::FVector{at.X + 50.f, at.Y + 100.f * c, at.Z + 20.f},
                                               ue_wrap::FRotator{});
    }
    if (!host && !s_haveBase) {
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 200.f, at.Y, at.Z};
                s_haveBase = true;
            }
        }
    }
    if (!s_haveBase) return;
    auto at = [&](float dy) { return ue_wrap::FVector{s_base.X, s_base.Y + dy, s_base.Z}; };
    void* const button = WireNearest(L"prop_wireComponent_button_C", at(0.f));
    void* const bulb1 = WireNearest(L"prop_wireComponent_bulb_C", at(60.f));
    void* const battery = WireNearest(L"prop_wirebattery_C", at(-60.f));
    void* const bulb2 = WireNearest(L"prop_wireComponent_bulb_C", at(-120.f));
    static void* s_hostWire = nullptr;
    if (host && s_step == 1 && t >= 55000u) {
        s_step = 2;
        s_hostWire = WireDraw(battery, bulb2);
        UE_LOGI("[WIRE] host: a wire from the battery to the second bulb drawn (ok=%d)", s_hostWire ? 1 : 0);
    }
    if (!host && slot == 1) {
        if (s_step == 0 && t >= 65000u) {
            s_step = 1;
            UE_LOGI("[WIRE] slot 1: a wire from the button to the first bulb drawn (ok=%d)", WireDraw(button, bulb1) ? 1 : 0);
        }
        auto press = [&](const char* which) {
            ue_wrap::ParamFrame f(button ? R::FindDispatchFunctionCached(R::ClassOf(button), L"actionOptionIndex") : nullptr);
            const bool ok = f.valid() && f.Set<void*>(L"player", me) && f.Set<uint8_t>(L"action", 4) && ue_wrap::Call(button, f);
            UE_LOGI("[WIRE] slot 1: %s press of the button (ran=%d)", which, ok ? 1 : 0);
        };
        if (s_step == 1 && t >= 75000u) { s_step = 2; press("a first"); }
        if (s_step == 2 && t >= 80000u) { s_step = 3; press("a second"); }
        if (s_step == 3 && t >= 90000u) {
            s_step = 4;
            void* const w = WireNearest(L"wire_C", at(-90.f));
            ue_wrap::ParamFrame f(w ? R::FindDispatchFunctionCached(R::ClassOf(w), L"actionOptionIndex") : nullptr);
            const bool ok = f.valid() && f.Set<void*>(L"player", me) && f.Set<uint8_t>(L"action", 4) && ue_wrap::Call(w, f);
            UE_LOGI("[WIRE] slot 1: a cut of the wire nearest the battery (ran=%d)", ok ? 1 : 0);
        }
    }
    static uint64_t s_next = 0;
    if ((host && t < 50000u) || t > 200000u || t < s_next) return;
    s_next = t + 2000u;
    int wires = 0;
    for (void* o : R::FindObjectsByClass(L"wire_C")) {
        ue_wrap::FVector q{};
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") && E::TryGetActorLocation(o, q) &&
            (q.X - s_base.X) * (q.X - s_base.X) + (q.Y - s_base.Y) * (q.Y - s_base.Y) < 1000.f * 1000.f)
            ++wires;
    }
    UE_LOGI("[WIRE] %s t=%llu: parts %d%d%d%d, wires %d, bulb1 lit %d, bulb2 lit %d; made %u, cuts %u, pulses %u, on %u, refused %u",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), button ? 1 : 0, bulb1 ? 1 : 0, battery ? 1 : 0,
            bulb2 ? 1 : 0, wires, WireLit(bulb1) ? 1 : 0, WireLit(bulb2) ? 1 : 0, coop::wire_sync::WiresMade(),
            coop::wire_sync::Cuts(), coop::wire_sync::Pulses(), coop::wire_sync::PartsOn(), coop::wire_sync::Refused());
    if (host && t >= 105000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=joint: welds, a strut and glue. HOST 40 s: three pairs of bulbs 2 m before it (y -150, 0,
// +150, each pair 40 cm apart), a glue bottle resting on a fourth bulb, and every client beside them. Slot 1, 60 s: a
// weld of the first pair, made as the welder makes one. HOST 66 s: a weld of the second pair; 72 s: a strut between the
// third pair, made as the strut maker makes one. Every peer, each 2 s (`[JOINT]`): whether each pair's first bulb is
// attached to its second, the welds, struts tied and glue points near, and the lane's counters.
bool JointMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "joint";
    return v;
}
void* JointWeld(void* a, void* b) {
    void* const cls = R::FindClass(L"weld_C");
    ue_wrap::FVector la{}, lb{};
    if (!cls || !a || !b || !E::TryGetActorLocation(a, la) || !E::TryGetActorLocation(b, lb)) return nullptr;
    void* const w = E::SpawnActor(cls, la);
    if (!w) return nullptr;
    E::AttachActorToActorKeepWorld(w, a, false);
    ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(w), L"weld"));
    if (f.valid() && f.Set<void*>(L"weld_a", a) && f.Set<void*>(L"weld_b", b) && f.Set<ue_wrap::FVector>(L"weldb", lb))
        ue_wrap::Call(w, f);
    return w;
}
void JointStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const int slot = coop::players::Registry::Get().LocalPeerId();
    static ue_wrap::FVector s_base{};
    static bool s_haveBase = false;
    static int s_step = 0;
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 200.f, at.Y, at.Z};
        s_haveBase = true;
        for (float y : {-150.f, 0.f, 150.f})
            for (float dx : {0.f, 40.f}) SpawnStamped(L"prop_wireComponent_bulb_C", ue_wrap::FVector{s_base.X + dx, s_base.Y + y, s_base.Z});
        void* glue = nullptr;
        for (float pitch : {-90.f, 90.f, 0.f}) {
            const float y = s_base.Y + 300.f + pitch;
            SpawnStamped(L"prop_wireComponent_bulb_C", ue_wrap::FVector{s_base.X, y, s_base.Z});
            glue = SpawnStamped(L"prop_glue_C", ue_wrap::FVector{s_base.X, y, s_base.Z + 20.f});
            if (glue) E::SetActorRotation(glue, ue_wrap::FRotator{pitch, 0.f, 0.f});
        }
        UE_LOGI("[JOINT] host: seven bulbs and a glue bottle laid (glue ok=%d)", glue ? 1 : 0);
        for (int c = 1; c <= 2; ++c)
            coop::teleport_client::OrderToPose(session, c, ue_wrap::FVector{at.X + 50.f, at.Y + 100.f * c, at.Z + 20.f},
                                               ue_wrap::FRotator{});
    }
    if (!host && !s_haveBase) {
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 200.f, at.Y, at.Z};
                s_haveBase = true;
            }
        }
    }
    if (!s_haveBase) return;
    auto bulb = [&](float y, float dx) {
        return WireNearest(L"prop_wireComponent_bulb_C", ue_wrap::FVector{s_base.X + dx, s_base.Y + y, s_base.Z});
    };
    void* const a1 = bulb(-150.f, 0.f); void* const b1 = bulb(-150.f, 40.f);
    void* const a2 = bulb(0.f, 0.f);    void* const b2 = bulb(0.f, 40.f);
    void* const a3 = bulb(150.f, 0.f);  void* const b3 = bulb(150.f, 40.f);
    if (!host && slot == 1 && s_step == 0 && t >= 60000u) {
        s_step = 1;
        UE_LOGI("[JOINT] slot 1: a weld of the first pair made (ok=%d)", JointWeld(a1, b1) ? 1 : 0);
    }
    if (host && s_step == 1 && t >= 66000u) {
        s_step = 2;
        UE_LOGI("[JOINT] host: a weld of the second pair made (ok=%d)", JointWeld(a2, b2) ? 1 : 0);
    }
    if (host && s_step == 2 && t >= 72000u) {
        s_step = 3;
        ue_wrap::FVector la{}, lb{};
        void* const cls = R::FindClass(L"prop_gst_C");
        void* gst = nullptr;
        if (cls && a3 && b3 && E::TryGetActorLocation(a3, la) && E::TryGetActorLocation(b3, lb)) {
            const ue_wrap::FVector mid{(la.X + lb.X) / 2, (la.Y + lb.Y) / 2, (la.Z + lb.Z) / 2 + 10.f};
            gst = E::BeginDeferredSpawn(cls, mid, ue_wrap::FRotator{});
            if (gst) {
                auto set = [&](const wchar_t* n, const void* v, size_t sz) {
                    const int32_t off = R::FindPropertyOffset(R::ClassOf(gst), n);
                    if (off >= 0) std::memcpy(static_cast<char*>(gst) + off, v, sz);
                };
                const bool yes = true;
                set(L"actor_a", &a3, sizeof(void*));
                set(L"actor_b", &b3, sizeof(void*));
                set(L"fix_a", &yes, 1);
                set(L"fix_b", &yes, 1);
                set(L"loc_b", &lb, sizeof(lb));
                E::FinishDeferredSpawn(gst, mid, ue_wrap::FRotator{});
                ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(gst), L"attach"));
                if (f.valid()) ue_wrap::Call(gst, f);
            }
        }
        UE_LOGI("[JOINT] host: a strut between the third pair made (ok=%d)", gst ? 1 : 0);
    }
    static uint64_t s_next = 0;
    if ((host && t < 50000u) || t > 200000u || t < s_next) return;
    s_next = t + 2000u;
    auto tied = [](void* a, void* b) {
        void* parent = nullptr;
        if (a && b && E::GetAttachParentActor(a, parent) && parent == b) return 1;
        return a && b && E::GetAttachParentActor(b, parent) && parent == a ? 1 : 0;
    };
    auto within = [&](const wchar_t* cls) {
        int n = 0;
        for (void* o : R::FindObjectsByClass(cls)) {
            ue_wrap::FVector q{};
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") && E::TryGetActorLocation(o, q) &&
                (q.X - s_base.X) * (q.X - s_base.X) + (q.Y - s_base.Y) * (q.Y - s_base.Y) < 1000.f * 1000.f)
                ++n;
        }
        return n;
    };
    int gstTied = 0;
    for (void* o : R::FindObjectsByClass(L"prop_gst_C")) {
        const int32_t off = o && R::IsLive(o) ? R::FindPropertyOffset(R::ClassOf(o), L"actor_a") : -1;
        if (off >= 0 && *reinterpret_cast<void**>(static_cast<char*>(o) + off)) ++gstTied;
    }
    UE_LOGI("[JOINT] %s t=%llu: pairs %d%d%d%d%d%d, welded %d%d, struts %d (tied %d), welds %d, glue points %d; welds %u, "
            "ties %u, glues %u, refused %u",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), a1 ? 1 : 0, b1 ? 1 : 0, a2 ? 1 : 0, b2 ? 1 : 0,
            a3 ? 1 : 0, b3 ? 1 : 0, tied(a1, b1), tied(a2, b2), within(L"prop_gst_C"), gstTied, within(L"weld_C"),
            within(L"gluePoint_C"), coop::joint_sync::Welds(), coop::joint_sync::Ties(), coop::joint_sync::Glues(),
            coop::joint_sync::Refused());
    if (host && t >= 105000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=spawns: what a wasp nest, the wend skull and a bomb bottle mint. HOST 40 s: the three 3 m
// before it, and every client beside them. Slot 1, 55 s: its copy of the nest's `hitted` (refused). HOST 60 s: the
// nest's `hitted`; 75 s: the skull's `ignite`; 85 s: the bottle's `broken`. Every peer, each 2 s (`[SPAWNS]`): the
// nest's `active`, and the swarms, wendigos, wendussies and ground fires within 20 m.
bool SpawnsMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "spawns";
    return v;
}
void SpawnsStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const int slot = coop::players::Registry::Get().LocalPeerId();
    static ue_wrap::FVector s_base{};
    static bool s_haveBase = false;
    static int s_step = 0;
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 300.f, at.Y, at.Z};
        s_haveBase = true;
        const bool a = SpawnStamped(L"prop_waspnest_C", ue_wrap::FVector{s_base.X, s_base.Y - 150.f, s_base.Z}) != nullptr;
        const bool b = SpawnStamped(L"prop_wendSkull_C", ue_wrap::FVector{s_base.X, s_base.Y, s_base.Z}) != nullptr;
        const bool c = SpawnStamped(L"prop_bombBottle_C", ue_wrap::FVector{s_base.X, s_base.Y + 150.f, s_base.Z}) != nullptr;
        UE_LOGI("[SPAWNS] host: a nest, a skull and a bomb bottle laid (ok=%d%d%d)", a ? 1 : 0, b ? 1 : 0, c ? 1 : 0);
        for (int k = 1; k <= 2; ++k)
            coop::teleport_client::OrderToPose(session, k, ue_wrap::FVector{at.X + 50.f, at.Y + 100.f * k, at.Z + 20.f},
                                               ue_wrap::FRotator{});
    }
    if (!host && !s_haveBase) {
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 300.f, at.Y, at.Z};
                s_haveBase = true;
            }
        }
    }
    if (!s_haveBase) return;
    void* const nest = WireNearest(L"prop_waspnest_C", s_base);
    void* const skull = WireNearest(L"prop_wendSkull_C", s_base);
    void* const bomb = WireNearest(L"prop_bombBottle_C", s_base);
    auto run = [&](void* o, const wchar_t* fn) {
        ue_wrap::ParamFrame f(o ? R::FindDispatchFunctionCached(R::ClassOf(o), fn) : nullptr);
        if (!f.valid()) return false;
        if (f.ParamOffset(L"chance") >= 0) f.Set<float>(L"chance", 1.f);
        if (f.ParamOffset(L"fuel") >= 0) f.Set<float>(L"fuel", 100.f);
        return ue_wrap::Call(o, f);
    };
    if (!host && slot == 1 && s_step == 0 && t >= 55000u) {
        s_step = 1;
        UE_LOGI("[SPAWNS] slot 1: its nest copy's hitted run (ran=%d)", run(nest, L"hitted") ? 1 : 0);
    }
    if (host && s_step == 1 && t >= 60000u) { s_step = 2; UE_LOGI("[SPAWNS] host: the nest's hitted (ran=%d)", run(nest, L"hitted") ? 1 : 0); }
    if (host && s_step == 2 && t >= 75000u) { s_step = 3; UE_LOGI("[SPAWNS] host: the skull's ignite (ran=%d)", run(skull, L"ignite") ? 1 : 0); }
    if (host && s_step == 3 && t >= 85000u) { s_step = 4; UE_LOGI("[SPAWNS] host: the bottle's broken (ran=%d)", run(bomb, L"broken") ? 1 : 0); }
    static uint64_t s_next = 0;
    if ((host && t < 50000u) || t > 200000u || t < s_next) return;
    s_next = t + 2000u;
    auto within = [&](const wchar_t* cls) {
        int n = 0;
        for (void* o : R::FindObjectsByClass(cls)) {
            ue_wrap::FVector q{};
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") && E::TryGetActorLocation(o, q) &&
                (q.X - s_base.X) * (q.X - s_base.X) + (q.Y - s_base.Y) * (q.Y - s_base.Y) < 2000.f * 2000.f)
                ++n;
        }
        return n;
    };
    const int32_t oa = nest ? R::FindPropertyOffset(R::ClassOf(nest), L"active") : -1;
    UE_LOGI("[SPAWNS] %s t=%llu: nest %d skull %d bomb %d, nest active %d; swarms %d, wendigos %d, wendussies %d, fires %d",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), nest ? 1 : 0, skull ? 1 : 0, bomb ? 1 : 0,
            oa >= 0 && *(static_cast<char*>(nest) + oa) ? 1 : 0, within(L"waspSwarm_C"), within(L"wendigoDreamer_C"),
            within(L"wendussy_C"), within(L"fire_C"));
    if (host && t >= 115000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=arir: an arir gun and an arir crate. HOST 40 s: a crate 3 m before it, and every client beside
// it. Slot 1, 55 s: an arir gun into its hand; 60 s: it opens it; 64 s, 67 s, 70 s: a shot each. Slot 1, 80 s: its use
// of the crate. Every peer, each 2 s (`[ARIR]`): the crate's alarm, the slappers and shooters within 200 m, the beams
// alive, and the gun lane's counters.
bool ArirMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "arir";
    return v;
}
void ArirStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const int slot = coop::players::Registry::Get().LocalPeerId();
    static ue_wrap::FVector s_base{};
    static bool s_haveBase = false;
    static int s_step = 0;
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 300.f, at.Y, at.Z};
        s_haveBase = true;
        UE_LOGI("[ARIR] host: a crate laid (ok=%d)", SpawnStamped(L"prop_arirContainer_v2_C", s_base) ? 1 : 0);
        for (int k = 1; k <= 2; ++k)
            coop::teleport_client::OrderToPose(session, k, ue_wrap::FVector{at.X + 150.f, at.Y + 100.f * k, at.Z + 20.f},
                                               ue_wrap::FRotator{});
    }
    if (!host && !s_haveBase) {
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 300.f, at.Y, at.Z};
                s_haveBase = true;
            }
        }
    }
    if (!s_haveBase) return;
    void* const crate = WireNearest(L"prop_arirContainer_v2_C", s_base);
    auto field = [](void* o, const wchar_t* n) -> char* {
        const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), n) : -1;
        return off >= 0 ? static_cast<char*>(o) + off : nullptr;
    };
    if (!host && slot == 1) {
        void* const gun = coop::hand_item::LocalHandActor();
        if (s_step == 0 && t >= 55000u) {
            s_step = 1;
            UE_LOGI("[ARIR] slot 1: an arir gun into its hand (ok=%d)",
                    coop::dev::drill_hand::TakeIntoHandNow(L"arirGun", L"prop_arirGun_C") ? 1 : 0);
        }
        auto call = [&](void* o, const wchar_t* fn, int action) {
            ue_wrap::ParamFrame f(o ? R::FindDispatchFunctionCached(R::ClassOf(o), fn) : nullptr);
            if (!f.valid()) return false;
            f.Set<void*>(L"player", me);
            if (action >= 0) f.Set<uint8_t>(L"action", static_cast<uint8_t>(action));
            return ue_wrap::Call(o, f);
        };
        if (s_step == 1 && t >= 60000u) { s_step = 2; UE_LOGI("[ARIR] slot 1: opens its gun (ran=%d)", call(gun, L"actionOptionIndex", 4) ? 1 : 0); }
        for (int k = 0; k < 3; ++k)
            if (s_step == 2 + k && t >= 64000u + 3000u * k) {
                s_step = 3 + k;
                if (char* u = field(gun, L"usable")) *reinterpret_cast<bool*>(u) = true;
                if (char* rl = field(gun, L"reload")) *reinterpret_cast<float*>(rl) = 0.f;
                UE_LOGI("[ARIR] slot 1: shot %d (ran=%d, opened=%d)", k + 1, call(gun, L"playerHandUse_LMB", -1) ? 1 : 0,
                        field(gun, L"opened") ? *field(gun, L"opened") : -1);
            }
        if (s_step == 5 && t >= 80000u) { s_step = 6; UE_LOGI("[ARIR] slot 1: uses the crate (ran=%d)", call(crate, L"actionOptionIndex", 4) ? 1 : 0); }
    }
    static uint64_t s_next = 0;
    if ((host && t < 50000u) || t > 200000u || t < s_next) return;
    s_next = t + 2000u;
    auto within = [&](const wchar_t* cls, float m) {
        int n = 0;
        for (void* o : R::FindObjectsByClass(cls)) {
            ue_wrap::FVector q{};
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") && E::TryGetActorLocation(o, q) &&
                (q.X - s_base.X) * (q.X - s_base.X) + (q.Y - s_base.Y) * (q.Y - s_base.Y) < m * m * 10000.f)
                ++n;
        }
        return n;
    };
    UE_LOGI("[ARIR] %s t=%llu: crate %d alarm %d; slappers %d, shooters %d, beams %d; sent %u, shown %u",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), crate ? 1 : 0,
            field(crate, L"alarm") ? *field(crate, L"alarm") : -1, within(L"arirSlapper_C", 200.f),
            within(L"npc_ariral_shooter_C", 200.f), within(L"arirGun_shoot_C", 200.f), coop::arir_gun_sync::Sent(),
            coop::arir_gun_sync::Shown());
    if (host && t >= 110000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=batch3: an arir lamp, a rune, a dodecahedron and a mature puffball. HOST 40 s: the four 3 m
// before it, and every client beside them. Slot 1, 60 s: its switch of the lamp; 66 s: its grab of the rune. HOST 72 s:
// 400 fire damage to the dodecahedron; 80 s: the puffball's break. Every peer, each 2 s (`[BATCH3]`): the lamp's
// `opened`, the rune's `active`, the dodecahedron's `isactive`, and the bursts and spores within 30 m.
bool Batch3Mode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "batch3";
    return v;
}
void Batch3Step(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const int slot = coop::players::Registry::Get().LocalPeerId();
    static ue_wrap::FVector s_base{};
    static bool s_haveBase = false;
    static int s_step = 0;
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 300.f, at.Y, at.Z};
        s_haveBase = true;
        int ok = 0;
        float y = -150.f;
        for (const wchar_t* c : {L"prop_arirLamp_C", L"prop_rune_C", L"prop_dodec_C", L"prop_puffballMature_C"}) {
            ok = ok * 10 + (SpawnStamped(c, ue_wrap::FVector{s_base.X, s_base.Y + y, s_base.Z}) ? 1 : 0);
            y += 100.f;
        }
        UE_LOGI("[BATCH3] host: the four laid (ok=%04d)", ok);
        for (int k = 1; k <= 2; ++k)
            coop::teleport_client::OrderToPose(session, k, ue_wrap::FVector{at.X + 150.f, at.Y + 100.f * k, at.Z + 20.f},
                                               ue_wrap::FRotator{});
    }
    if (!host && !s_haveBase) {
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 300.f, at.Y, at.Z};
                s_haveBase = true;
            }
        }
    }
    if (!s_haveBase) return;
    void* const lamp = WireNearest(L"prop_arirLamp_C", s_base);
    void* const rune = WireNearest(L"prop_rune_C", s_base);
    void* const dodec = WireNearest(L"prop_dodec_C", s_base);
    void* const puff = WireNearest(L"prop_puffballMature_C", s_base);
    auto call = [&](void* o, const wchar_t* fn, int action, float damage) {
        ue_wrap::ParamFrame f(o ? R::FindDispatchFunctionCached(R::ClassOf(o), fn) : nullptr);
        if (!f.valid()) return false;
        if (f.ParamOffset(L"player") >= 0) f.Set<void*>(L"player", me);
        if (action >= 0) f.Set<uint8_t>(L"action", static_cast<uint8_t>(action));
        if (damage > 0.f && f.ParamOffset(L"damage") >= 0) f.Set<float>(L"damage", damage);
        return ue_wrap::Call(o, f);
    };
    if (!host && slot == 1) {
        if (s_step == 0 && t >= 60000u) { s_step = 1; UE_LOGI("[BATCH3] slot 1: switches the lamp (ran=%d)", call(lamp, L"actionOptionIndex", 4, 0.f) ? 1 : 0); }
        if (s_step == 1 && t >= 66000u) { s_step = 2; UE_LOGI("[BATCH3] slot 1: grabs the rune (ran=%d)", call(rune, L"actionOptionIndex", 4, 0.f) ? 1 : 0); }
    }
    if (host && s_step == 1 && t >= 72000u) { s_step = 2; UE_LOGI("[BATCH3] host: fire damage to the dodecahedron (ran=%d)", call(dodec, L"fireDamage", -1, 400.f) ? 1 : 0); }
    if (host && s_step == 2 && t >= 80000u) { s_step = 3; UE_LOGI("[BATCH3] host: the puffball's break (ran=%d)", call(puff, L"broken", -1, 0.f) ? 1 : 0); }
    static uint64_t s_next = 0;
    if ((host && t < 50000u) || t > 200000u || t < s_next) return;
    s_next = t + 2000u;
    auto flag = [](void* o, const wchar_t* n) {
        const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), n) : -1;
        return off >= 0 ? (*(static_cast<char*>(o) + off) ? 1 : 0) : -1;
    };
    auto within = [&](const wchar_t* cls) {
        int n = 0;
        for (void* o : R::FindObjectsByClass(cls)) {
            ue_wrap::FVector q{};
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") && E::TryGetActorLocation(o, q) &&
                (q.X - s_base.X) * (q.X - s_base.X) + (q.Y - s_base.Y) * (q.Y - s_base.Y) < 3000.f * 3000.f)
                ++n;
        }
        return n;
    };
    UE_LOGI("[BATCH3] %s t=%llu: lamp opened %d, rune active %d, dodec active %d; bursts %d, spores %d",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), flag(lamp, L"opened"), flag(rune, L"active"),
            flag(dodec, L"isactive"), within(L"puffballExplosion_C"), within(L"mushroomSpore_C"));
    if (host && t >= 110000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=batch4: an obelisk, a vaccine, a sky piece, a water toy, a sauce and a fossil crystal. HOST
// 40 s: the six 3 m before it, every client beside them. Slot 1: 60 s its vaccine shot, 63 s its sky piece's capture,
// 66 s its toy's start, 70 s its step into the obelisk's walk box, 95 s a hook pulling the obelisk at 400.
// HOST 74-80 s: the sauce held upside down. Every peer, each 2 s (`[BATCH4]`): the vaccine's `used`, the toy's zero-g
// part and whirr, the obelisk's hum and physics, the sauce's drops, and the crystals and buried items within 30 m.
bool Batch4Mode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "batch4";
    return v;
}
void Batch4Step(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const int slot = coop::players::Registry::Get().LocalPeerId();
    static ue_wrap::FVector s_base{};
    static bool s_haveBase = false;
    static int s_step = 0;
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 300.f, at.Y, at.Z};
        s_haveBase = true;
        int ok = 0;
        float y = -250.f;
        for (const wchar_t* c : {L"prop_vaccine_C", L"prop_skypiece_C", L"prop_watoy_C", L"prop_sauce_C", L"prop_fossCrys_C"}) {
            ok = ok * 10 + (SpawnStamped(c, ue_wrap::FVector{s_base.X, s_base.Y + y, s_base.Z}) ? 1 : 0);
            y += 100.f;
        }
        ok = ok * 10 + (SpawnStamped(L"prop_obelisk_C", ue_wrap::FVector{s_base.X + 400.f, s_base.Y, s_base.Z + 50.f}) ? 1 : 0);
        UE_LOGI("[BATCH4] host: the six laid (ok=%06d)", ok);
        for (int k = 1; k <= 2; ++k)
            coop::teleport_client::OrderToPose(session, k, ue_wrap::FVector{at.X + 150.f, at.Y + 100.f * k, at.Z + 20.f},
                                               ue_wrap::FRotator{});
    }
    if (!host && !s_haveBase) {
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 300.f, at.Y, at.Z};
                s_haveBase = true;
            }
        }
    }
    if (!s_haveBase) return;
    void* const vac = WireNearest(L"prop_vaccine_C", s_base);
    void* const sky = WireNearest(L"prop_skypiece_C", s_base);
    void* const toy = WireNearest(L"prop_watoy_C", s_base);
    void* const sauce = WireNearest(L"prop_sauce_C", s_base);
    void* const obe = WireNearest(L"prop_obelisk_C", s_base);
    auto use = [&](void* o) {
        ue_wrap::ParamFrame f(o ? R::FindDispatchFunctionCached(R::ClassOf(o), L"actionOptionIndex") : nullptr);
        if (!f.valid()) return false;
        f.Set<void*>(L"player", me);
        f.Set<uint8_t>(L"action", 4);
        return ue_wrap::Call(o, f);
    };
    if (!host && slot == 1) {
        if (s_step == 0 && t >= 60000u) { s_step = 1; UE_LOGI("[BATCH4] slot 1: its vaccine shot (ran=%d)", use(vac) ? 1 : 0); }
        if (s_step == 1 && t >= 63000u) { s_step = 2; UE_LOGI("[BATCH4] slot 1: its sky piece's capture (ran=%d)", use(sky) ? 1 : 0); }
        if (s_step == 2 && t >= 66000u) { s_step = 3; UE_LOGI("[BATCH4] slot 1: its toy's start (ran=%d)", use(toy) ? 1 : 0); }
        if (s_step == 3 && t >= 70000u) {
            s_step = 4;
            ue_wrap::ParamFrame f(obe ? R::FindDispatchFunctionCached(R::ClassOf(obe),
                L"BndEvt__obelisk_walk_K2Node_ComponentBoundEvent_0_ComponentBeginOverlapSignature__DelegateSignature") : nullptr);
            bool ran = false;
            if (f.valid()) {
                f.Set<void*>(L"OtherActor", me);
                ran = ue_wrap::Call(obe, f);
            }
            UE_LOGI("[BATCH4] slot 1: its step into the obelisk's walk box (ran=%d)", ran ? 1 : 0);
        }
    }
    if (!host && slot == 1 && s_step == 4 && t >= 95000u) {
        s_step = 5;
        void* hook = nullptr;
        const CR::Resolved hc = CR::ResolveClass(L"hook_C", CR::AnyFamily(), CR::Load::Immediate);
        if (hc.state == CR::ClassState::Found && hc.cls) hook = E::SpawnActor(hc.cls, ue_wrap::FVector{s_base.X, s_base.Y, s_base.Z + 500.f});
        const int32_t ot = hook ? R::FindPropertyOffset(R::ClassOf(hook), L"tensionLinear") : -1;
        if (ot >= 0) *reinterpret_cast<float*>(static_cast<char*>(hook) + ot) = 400.f;
        ue_wrap::ParamFrame f(obe && ot >= 0 ? R::FindDispatchFunctionCached(R::ClassOf(obe), L"hookTension") : nullptr);
        bool ran = false;
        if (f.valid()) {
            f.Set<void*>(L"hook", hook);
            ran = ue_wrap::Call(obe, f);
        }
        UE_LOGI("[BATCH4] slot 1: a hook's pull on the obelisk (hook %d, ran=%d)", hook ? 1 : 0, ran ? 1 : 0);
    }
    if (host && sauce && t >= 74000u && t < 80000u) E::SetActorRotation(sauce, ue_wrap::FRotator{0.f, 0.f, 180.f});
    static uint64_t s_next = 0;
    if ((host && t < 50000u) || t > 200000u || t < s_next) return;
    s_next = t + 2000u;
    auto flag = [](void* o, const wchar_t* n) {
        const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), n) : -1;
        return off >= 0 ? (*(static_cast<char*>(o) + off) ? 1 : 0) : -1;
    };
    auto comp = [](void* o, const wchar_t* n) -> void* {
        const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), n) : -1;
        void* const c = off >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(o) + off) : nullptr;
        return c && R::IsLive(c) ? c : nullptr;
    };
    auto active = [&](void* o, const wchar_t* n) {
        void* const c = comp(o, n);
        ue_wrap::ParamFrame f(c ? R::FindDispatchFunctionCached(R::ClassOf(c), L"IsActive") : nullptr);
        return f.valid() && ue_wrap::Call(c, f) && f.Get<bool>(L"ReturnValue") ? 1 : 0;
    };
    auto physics = [&](void* o) {
        void* const m = comp(o, L"StaticMesh");
        ue_wrap::ParamFrame f(m ? R::FindDispatchFunctionCached(R::ClassOf(m), L"IsSimulatingPhysics") : nullptr);
        return f.valid() && ue_wrap::Call(m, f) && f.Get<bool>(L"ReturnValue") ? 1 : 0;
    };
    auto within = [&](const wchar_t* cls) {
        int n = 0;
        for (void* o : R::FindObjectsByClass(cls)) {
            ue_wrap::FVector q{};
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") && E::TryGetActorLocation(o, q) &&
                (q.X - s_base.X) * (q.X - s_base.X) + (q.Y - s_base.Y) * (q.Y - s_base.Y) < 3000.f * 3000.f)
                ++n;
        }
        return n;
    };
    const int32_t od = sauce ? R::FindPropertyOffset(R::ClassOf(sauce), L"drops") : -1;
    UE_LOGI("[BATCH4] %s t=%llu: vaccine used %d; toy zero-g %d whirr %d; obelisk hum %d physics %d; sauce drops %d; "
            "crystals %d, buried %d",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), flag(vac, L"used"), comp(toy, L"a") ? 1 : 0,
            active(toy, L"audio"), active(obe, L"obelisk_loop"), physics(obe),
            od >= 0 ? *reinterpret_cast<int32_t*>(static_cast<char*>(sauce) + od) : -1, within(L"prop_fossCrys_C"),
            within(L"dirthole_item_C"));
    if (host && t >= 120000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=batch5: a duck, a llama, a dream plush and a motion light. HOST 40 s: the first three 3 m before
// it, the light 12 m off, every client beside them; every peer powers its light. Slot 1, 60 s: its use of the duck. HOST
// 70 s: the llama's scare; 78 s: fire on the plush. Slot 1, 80 s: the plush's sphere touched by the host's body. HOST
// 85 s: slot 1 sent to the light, 90 s the duck dropped under its fall line (its tick hops it), 100 s slot 1 back. Each
// peer, each 2 s (`[BATCH5]`): the duck's place, the llama's `h` and light, the plush's `isevil` and this machine's
// dream odds, the motion light's light.
bool Batch5Mode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "batch5";
    return v;
}
void Batch5Step(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const int slot = coop::players::Registry::Get().LocalPeerId();
    static ue_wrap::FVector s_base{}, s_home{};
    static bool s_haveBase = false, s_powered = false;
    static int s_step = 0;
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        E::TryGetActorLocation(me, s_home);
        s_base = {s_home.X + 300.f, s_home.Y, s_home.Z};
        s_haveBase = true;
        int ok = 0;
        float y = -150.f;
        for (const wchar_t* c : {L"prop_duc_C", L"prop_llama_C", L"prop_dreamplush_C"}) {
            ok = ok * 10 + (SpawnStamped(c, ue_wrap::FVector{s_base.X, s_base.Y + y, s_base.Z}) ? 1 : 0);
            y += 150.f;
        }
        ok = ok * 10 + (SpawnStamped(L"prop_motionLight_C", ue_wrap::FVector{s_base.X + 1200.f, s_base.Y, s_base.Z}) ? 1 : 0);
        UE_LOGI("[BATCH5] host: the four laid (ok=%04d)", ok);
        for (int k = 1; k <= 2; ++k)
            coop::teleport_client::OrderToPose(session, k, ue_wrap::FVector{s_home.X + 150.f, s_home.Y + 100.f * k, s_home.Z + 20.f},
                                               ue_wrap::FRotator{});
    }
    static void* s_duc = nullptr;   // held once found: its hop takes it far from the layout
    if (!host && !s_duc) {
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 300.f, at.Y, at.Z};
                s_haveBase = true;
            }
        }
    }
    if (!s_haveBase) return;
    if (!s_duc || !R::IsLive(s_duc)) s_duc = WireNearest(L"prop_duc_C", s_base);
    void* const duc = s_duc;
    void* const llama = WireNearest(L"prop_llama_C", s_base);
    void* const dream = WireNearest(L"prop_dreamplush_C", s_base);
    void* const light = WireNearest(L"prop_motionLight_C", ue_wrap::FVector{s_base.X + 1200.f, s_base.Y, s_base.Z});
    auto call = [&](void* o, const wchar_t* fn, auto&& set) {
        ue_wrap::ParamFrame f(o ? R::FindDispatchFunctionCached(R::ClassOf(o), fn) : nullptr);
        if (!f.valid()) return false;
        set(f);
        return ue_wrap::Call(o, f);
    };
    if (light && !s_powered) {
        const int32_t op = R::FindPropertyOffset(R::ClassOf(light), L"power");
        if (op >= 0) *(static_cast<char*>(light) + op) = 1;
        s_powered = op >= 0;
        UE_LOGI("[BATCH5] %s: its motion light powered (%d)", host ? "host" : "client", s_powered ? 1 : 0);
    }
    if (!host && slot == 1) {
        if (s_step == 0 && t >= 60000u) {
            s_step = 1;
            UE_LOGI("[BATCH5] slot 1: its use of the duck (ran=%d)", call(duc, L"actionOptionIndex", [&](ue_wrap::ParamFrame& f) {
                f.Set<void*>(L"player", me);
                f.Set<uint8_t>(L"action", 4);
            }) ? 1 : 0);
        }
        if (s_step == 1 && t >= 80000u) {
            s_step = 2;
            coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0);
            void* const body = hp && hp->valid() ? hp->GetActor() : nullptr;
            UE_LOGI("[BATCH5] slot 1: the plush's sphere touched by the host's body (ran=%d)",
                    call(dream, L"BndEvt__prop_dreamplush_dreamrad_K2Node_ComponentBoundEvent_0_ComponentBeginOverlapSignature__DelegateSignature",
                         [&](ue_wrap::ParamFrame& f) { f.Set<void*>(L"OtherActor", body); }) ? 1 : 0);
        }
    }
    if (host && s_step == 4 && t >= 90000u) {
        s_step = 5;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(duc, at);
        UE_LOGI("[BATCH5] host: the duck dropped out of the world (from %.0f,%.0f,%.0f; ran=%d)", at.X, at.Y, at.Z,
                duc && E::SetActorLocation(duc, ue_wrap::FVector{at.X, at.Y, -1020000.f}) ? 1 : 0);
    }
    if (host && s_step == 1 && t >= 70000u) {
        s_step = 2;
        UE_LOGI("[BATCH5] host: the llama's scare (ran=%d)", call(llama, L"Jump", [](ue_wrap::ParamFrame&) {}) ? 1 : 0);
    }
    if (host && s_step == 2 && t >= 78000u) {
        s_step = 3;
        UE_LOGI("[BATCH5] host: fire on the plush (ran=%d)",
                call(dream, L"fireDamage", [](ue_wrap::ParamFrame& f) { f.Set<float>(L"damage", 10.f); }) ? 1 : 0);
    }
    if (host && s_step == 3 && t >= 85000u && light) {
        s_step = 4;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(light, at);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 120.f, at.Y, at.Z + 20.f}, ue_wrap::FRotator{});
        UE_LOGI("[BATCH5] host: slot 1 sent to the motion light");
    }
    if (host && s_step == 5 && t >= 100000u) {
        s_step = 6;
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_home.X + 150.f, s_home.Y + 100.f, s_home.Z + 20.f},
                                           ue_wrap::FRotator{});
        UE_LOGI("[BATCH5] host: slot 1 sent back");
    }
    static uint64_t s_next = 0;
    if ((host && t < 50000u) || t > 200000u || t < s_next) return;
    s_next = t + 2000u;
    auto flag = [](void* o, const wchar_t* n) {
        const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), n) : -1;
        return off >= 0 ? (*(static_cast<char*>(o) + off) ? 1 : 0) : -1;
    };
    auto visible = [](void* o, const wchar_t* n) {
        const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), n) : -1;
        void* const c = off >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(o) + off) : nullptr;
        ue_wrap::ParamFrame f(c && R::IsLive(c) ? R::FindDispatchFunctionCached(R::ClassOf(c), L"IsVisible") : nullptr);
        return f.valid() && ue_wrap::Call(c, f) && f.Get<bool>(L"ReturnValue") ? 1 : 0;
    };
    float odds = -9.f;
    if (dream) {
        const int32_t og = R::FindPropertyOffset(R::ClassOf(dream), L"gamemode");
        void* const gm = og >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(dream) + og) : nullptr;
        const int32_t oo = gm && R::IsLive(gm) ? R::FindPropertyOffset(R::ClassOf(gm), L"dreamProbability") : -1;
        if (oo >= 0) odds = *reinterpret_cast<float*>(static_cast<char*>(gm) + oo);
    }
    ue_wrap::FVector d{};
    E::TryGetActorLocation(duc, d);
    UE_LOGI("[BATCH5] %s t=%llu: duck at %.0f,%.0f,%.0f; llama h %d light %d; plush evil %d, dream odds %.0f; motion light %d",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), d.X, d.Y, d.Z, flag(llama, L"h"),
            visible(llama, L"pointlight"), flag(dream, L"isevil"), odds, visible(light, L"pointlight"));
    if (host && t >= 120000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=batch6: an argm, a radiant argem, an unwise arir and a fillable pot. HOST 40 s: the four 3 m
// before it (the arir beside slot 1's place), every client beside them. Slot 1, 60 s: its use of the argm. HOST 65 s: a
// shrimp's hit on the argem; 70-86 s: five shrimps' hits on the arir; 90 and 98 s: two dirt clumps into the pot. Every
// peer, each 2 s (`[BATCH6]`): the argm's `taken`, the argem's `i`, the arir's `i`, the pot's `dirtlevel`.
bool Batch6Mode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "batch6";
    return v;
}
constexpr float kBatch6Ys[4] = {-250.f, -100.f, 100.f, 250.f};   // each prop's place beside the layout's base
void Batch6Step(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const int slot = coop::players::Registry::Get().LocalPeerId();
    static ue_wrap::FVector s_base{};
    static bool s_haveBase = false;
    static int s_step = 0;
    static void* s_found[4] = {};
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 300.f, at.Y, at.Z};
        s_haveBase = true;
        int ok = 0;
        const wchar_t* cls[4] = {L"prop_argm_C", L"prop_radArgem_C", L"prop_unwiseArir_C", L"prop_emptyFillablePot_C"};
        for (int k = 0; k < 4; ++k)
            ok = ok * 10 + (SpawnStamped(cls[k], ue_wrap::FVector{s_base.X, s_base.Y + kBatch6Ys[k], s_base.Z}) ? 1 : 0);
        UE_LOGI("[BATCH6] host: the four laid (ok=%04d)", ok);
        for (int k = 1; k <= 2; ++k)
            coop::teleport_client::OrderToPose(session, k, ue_wrap::FVector{at.X + 150.f, at.Y + 100.f * k, at.Z + 20.f},
                                               ue_wrap::FRotator{});
    }
    if (!host && !s_found[0]) {
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 300.f, at.Y, at.Z};
                s_haveBase = true;
            }
        }
    }
    if (!s_haveBase) return;
    const wchar_t* const names[4] = {L"prop_argm_C", L"prop_radArgem_C", L"prop_unwiseArir_C", L"prop_emptyFillablePot_C"};
    for (int k = 0; k < 4; ++k)
        s_found[k] = WireNearest(names[k], ue_wrap::FVector{s_base.X, s_base.Y + kBatch6Ys[k], s_base.Z});
    void* const argm = s_found[0];
    void* const rad = s_found[1];
    void* const unwise = s_found[2];
    void* const pot = s_found[3];
    const wchar_t* const kHit = L"BndEvt__StaticMesh_K2Node_ComponentBoundEvent_0_ComponentHitSignature__DelegateSignature";
    auto hitWith = [&](void* o, const wchar_t* fn, const wchar_t* cls, int chip) {
        void* const thing = SpawnStamped(cls, ue_wrap::FVector{s_base.X - 150.f, s_base.Y, s_base.Z + 30.f});
        if (thing && chip >= 0) {
            const int32_t oc = R::FindPropertyOffset(R::ClassOf(thing), L"chiptype");
            if (oc >= 0) *(static_cast<uint8_t*>(thing) + oc) = static_cast<uint8_t>(chip);
        }
        ue_wrap::ParamFrame f(o && thing ? R::FindDispatchFunctionCached(R::ClassOf(o), fn) : nullptr);
        if (!f.valid()) return false;
        f.Set<void*>(L"OtherActor", thing);
        return ue_wrap::Call(o, f);
    };
    if (!host && slot == 1 && s_step == 0 && t >= 60000u) {
        s_step = 1;
        ue_wrap::ParamFrame f(argm ? R::FindDispatchFunctionCached(R::ClassOf(argm), L"actionOptionIndex") : nullptr);
        bool ran = false;
        if (f.valid()) {
            f.Set<void*>(L"player", me);
            f.Set<uint8_t>(L"action", 4);
            ran = ue_wrap::Call(argm, f);
        }
        UE_LOGI("[BATCH6] slot 1: its use of the argm (ran=%d)", ran ? 1 : 0);
    }
    if (host && s_step == 1 && t >= 65000u) {
        s_step = 2;
        UE_LOGI("[BATCH6] host: a shrimp's hit on the argem (ran=%d)", hitWith(rad, kHit, L"prop_food_shrimp_C", -1) ? 1 : 0);
    }
    if (host && s_step >= 2 && s_step < 7 && t >= 70000u + 4000u * static_cast<uint64_t>(s_step - 2)) {
        ++s_step;
        UE_LOGI("[BATCH6] host: shrimp %d's hit on the arir (ran=%d)", s_step - 2,
                hitWith(unwise, kHit, L"prop_food_shrimp_C", -1) ? 1 : 0);
    }
    if (host && s_step >= 7 && s_step < 9 && t >= 90000u + 8000u * static_cast<uint64_t>(s_step - 7)) {
        ++s_step;
        UE_LOGI("[BATCH6] host: dirt clump %d into the pot (ran=%d)", s_step - 7,
                hitWith(pot, L"BndEvt__prop_emptyFillablePot_dirtCollide_K2Node_ComponentBoundEvent_0_ComponentBeginOverlapSignature__DelegateSignature",
                        L"prop_garbageClump_C", 9) ? 1 : 0);
    }
    static uint64_t s_next = 0;
    if ((host && t < 50000u) || t > 200000u || t < s_next) return;
    s_next = t + 2000u;
    auto num = [](void* o, const wchar_t* n, bool byte) {
        const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), n) : -1;
        if (off < 0) return -1;
        return byte ? static_cast<int>(*(static_cast<uint8_t*>(o) + off)) : *reinterpret_cast<int32_t*>(static_cast<char*>(o) + off);
    };
    UE_LOGI("[BATCH6] %s t=%llu: argm taken %d; argem i %d; arir i %d; pot dirt %d (eid %u, pots %d)", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), num(argm, L"taken", true), num(rad, L"i", false),
            num(unwise, L"i", false), num(pot, L"dirtlevel", true),
            static_cast<unsigned>(coop::element::Registry::Get().EidForActor(pot)),
            static_cast<int>(R::FindObjectsByClass(L"prop_emptyFillablePot_C").size()));
    if (host && t >= 120000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=parts: a wire piston, a motor, a wire gun and two teleport beams. HOST 40 s: a battery and the
// parts 3 m before it, the second beam 12 m off as the first's `tpto`, every client beside them; 45 s: wires from the
// battery to the piston, the motor and the gun; 60 s: slot 1 sent onto the first beam; 66 s: a wire to the first beam.
// Every peer, each 2 s (`[PARTS]`): the piston's `alpha`, the motor's part's yaw, the shots within 30 m, and where this
// machine's own player stands.
constexpr float kPartsYs[4] = {-300.f, -100.f, 100.f, 300.f};   // piston, motor, gun, first beam
bool PartsMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "parts";
    return v;
}
void PartsStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_haveBase = false;
    static int s_step = 0;
    static void* s_battery = nullptr;
    const wchar_t* const names[4] = {L"prop_wireComponent_piston_C", L"prop_wireComponent_axis_C",
                                     L"prop_wireComponent_rozgun_C", L"prop_wireComponent_tpBeam_C"};
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 300.f, at.Y, at.Z};
        s_haveBase = true;
        int ok = 0;
        s_battery = SpawnStamped(L"prop_wirebattery_C", ue_wrap::FVector{s_base.X - 100.f, s_base.Y, s_base.Z});
        ok = s_battery ? 1 : 0;
        for (int k = 0; k < 4; ++k)
            ok = ok * 10 + (SpawnStamped(names[k], ue_wrap::FVector{s_base.X, s_base.Y + kPartsYs[k], s_base.Z}) ? 1 : 0);
        ok = ok * 10 + (SpawnStamped(names[3], ue_wrap::FVector{s_base.X + 1200.f, s_base.Y + 300.f, s_base.Z}) ? 1 : 0);
        UE_LOGI("[PARTS] host: the battery and parts laid (ok=%06d)", ok);
        for (int k = 1; k <= 2; ++k)
            coop::teleport_client::OrderToPose(session, k, ue_wrap::FVector{at.X + 150.f, at.Y - 100.f * k, at.Z + 20.f},
                                               ue_wrap::FRotator{});
    }
    if (!host) {
        static bool s_found = false;
        if (!s_found) {
            if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
                ue_wrap::FVector at{};
                if (E::TryGetActorLocation(hp->GetActor(), at)) {
                    s_base = {at.X + 300.f, at.Y, at.Z};
                    s_haveBase = true;
                    s_found = WireNearest(names[0], ue_wrap::FVector{s_base.X, s_base.Y + kPartsYs[0], s_base.Z}) != nullptr;
                }
            }
        }
    }
    if (!s_haveBase) return;
    void* part[4];
    for (int k = 0; k < 4; ++k) part[k] = WireNearest(names[k], ue_wrap::FVector{s_base.X, s_base.Y + kPartsYs[k], s_base.Z});
    void* const away = WireNearest(names[3], ue_wrap::FVector{s_base.X + 1200.f, s_base.Y + 300.f, s_base.Z});
    if (host && s_step == 1 && t >= 45000u) {
        s_step = 2;
        if (part[3] && away) {
            const int32_t ot = R::FindPropertyOffset(R::ClassOf(part[3]), L"tpto");
            if (ot >= 0) *reinterpret_cast<void**>(static_cast<char*>(part[3]) + ot) = away;
        }
        int ok = 0;
        for (int k = 0; k < 3; ++k) ok = ok * 10 + (WireDraw(s_battery, part[k]) ? 1 : 0);
        UE_LOGI("[PARTS] host: wires to the piston, the motor and the gun (ok=%03d)", ok);
    }
    if (host && s_step == 2 && t >= 60000u && part[3]) {
        s_step = 3;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(part[3], at);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X, at.Y, at.Z + 100.f}, ue_wrap::FRotator{});
        UE_LOGI("[PARTS] host: slot 1 sent onto the first beam");
    }
    if (host && s_step == 3 && t >= 66000u) {
        s_step = 4;
        UE_LOGI("[PARTS] host: a wire to the first beam (ok=%d)", WireDraw(s_battery, part[3]) ? 1 : 0);
    }
    if (host && s_step == 4 && t >= 80000u && part[3]) {
        s_step = 5;
        ue_wrap::FVector at{}, far2{};
        E::TryGetActorLocation(part[3], at);
        if (away) E::TryGetActorLocation(away, far2);
        UE_LOGI("[PARTS] host: its own player onto the first beam (the far beam at %.0f,%.0f,%.0f; ran=%d)", far2.X, far2.Y,
                far2.Z, E::SetActorLocation(me, ue_wrap::FVector{at.X, at.Y, at.Z + 100.f}) ? 1 : 0);
    }
    static uint64_t s_next = 0;
    if ((host && t < 50000u) || t > 200000u || t < s_next) return;
    s_next = t + 2000u;
    const int32_t oa = part[0] ? R::FindPropertyOffset(R::ClassOf(part[0]), L"alpha") : -1;
    const float alpha = oa >= 0 ? *reinterpret_cast<float*>(static_cast<char*>(part[0]) + oa) : -1.f;
    const int32_t oc = part[1] ? R::FindPropertyOffset(R::ClassOf(part[1]), L"component") : -1;
    void* const turn = oc >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(part[1]) + oc) : nullptr;
    ue_wrap::FRotator rot{};
    const bool haveRot = turn && R::IsLive(turn) && E::TryGetComponentWorldRotation(turn, rot);
    int shots = 0;
    for (const wchar_t* cls : {L"arirGun_shoot_C", L"tentacleBallShot_C", L"kavotiaShot_C"})
        for (void* o : R::FindObjectsByClass(cls)) {
            ue_wrap::FVector q{};
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") && E::TryGetActorLocation(o, q) &&
                (q.X - s_base.X) * (q.X - s_base.X) + (q.Y - s_base.Y) * (q.Y - s_base.Y) < 3000.f * 3000.f)
                ++shots;
        }
    ue_wrap::FVector mine{};
    E::TryGetActorLocation(me, mine);
    UE_LOGI("[PARTS] %s t=%llu: piston alpha %.2f; motor yaw %s%.0f; shots %d; this player at %.0f,%.0f,%.0f",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), alpha, haveRot ? "" : "?", rot.Yaw, shots,
            mine.X, mine.Y, mine.Z);
    if (host && t >= 120000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=ritual: a ritual knife, a furfur altar and its two pieces, a blood pipe, and the level's rune
// altar. HOST 40 s: the five 3 m before it, every client beside them; 50 s: each piece turned to the altar and touched
// to its slot; 55 s: a burning blood gib in the altar's sphere. Slot 1, 62 s: its knife's stab out; HOST 78 s: slot 1
// sent beside the rune altar; slot 1, 80 s: its knife's check of that altar; HOST 98 s: slot 1 back; slot 1, 92 s: its
// blood pipe's spray. Every peer, each 2 s (`[RITUAL]`): the knife's `bloody`, the altar's slots and `activated`, the
// furfur plushes near, and the blood marks on this machine.
constexpr float kRitualYs[3] = {-250.f, 0.f, -100.f};   // the knife, the altar, the pipe
int RitualBlood() {
    std::vector<void*> classes;
    ue_wrap::object_index::ForEachClass([](void* ctx, void* cls, void*) { static_cast<std::vector<void*>*>(ctx)->push_back(cls); },
                                        &classes);
    int n = 0;
    for (void* cls : classes) {
        if (!R::NameStartsWith(R::NameOf(cls), L"grime_blood")) continue;
        ue_wrap::object_index::ForEachInstance(cls, [](void* c, void* o, int32_t) {
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) ++*static_cast<int*>(c);
        }, &n);
    }
    return n;
}
bool RitualMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "ritual";
    return v;
}
void RitualStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const int slot = coop::players::Registry::Get().LocalPeerId();
    static ue_wrap::FVector s_base{}, s_home{};
    static bool s_haveBase = false;
    static int s_step = 0;
    const wchar_t* const names[3] = {L"prop_ritualKnife_C", L"prop_furfurPAltar_C", L"prop_bloodPipe_C"};
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        E::TryGetActorLocation(me, s_home);
        s_base = {s_home.X + 300.f, s_home.Y, s_home.Z};
        s_haveBase = true;
        int ok = 0;
        for (int k = 0; k < 3; ++k)
            ok = ok * 10 + (SpawnStamped(names[k], ue_wrap::FVector{s_base.X + (k == 1 ? 150.f : 0.f), s_base.Y + kRitualYs[k], s_base.Z}) ? 1 : 0);
        for (const wchar_t* c : {L"prop_furfurPaltar_1_C", L"prop_furfurPaltar_2_C"})
            ok = ok * 10 + (SpawnStamped(c, ue_wrap::FVector{s_base.X, s_base.Y + (c[18] == L'1' ? 200.f : 300.f), s_base.Z}) ? 1 : 0);
        UE_LOGI("[RITUAL] host: the five laid (ok=%05d)", ok);
        for (int k = 1; k <= 2; ++k)
            coop::teleport_client::OrderToPose(session, k, ue_wrap::FVector{s_home.X + 150.f, s_home.Y + 100.f * k, s_home.Z + 20.f},
                                               ue_wrap::FRotator{});
    }
    if (!host) {
        static bool s_found = false;
        if (!s_found) {
            if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
                ue_wrap::FVector at{};
                if (E::TryGetActorLocation(hp->GetActor(), at)) {
                    s_base = {at.X + 300.f, at.Y, at.Z};
                    s_haveBase = true;
                    s_found = WireNearest(names[0], ue_wrap::FVector{s_base.X, s_base.Y + kRitualYs[0], s_base.Z}) != nullptr;
                }
            }
        }
    }
    if (!s_haveBase) return;
    void* const knife = WireNearest(names[0], ue_wrap::FVector{s_base.X, s_base.Y + kRitualYs[0], s_base.Z});
    void* const altar = WireNearest(names[1], ue_wrap::FVector{s_base.X + 150.f, s_base.Y, s_base.Z});
    void* const pipe = WireNearest(names[2], ue_wrap::FVector{s_base.X, s_base.Y + kRitualYs[2], s_base.Z});
    auto call0 = [](void* o, const wchar_t* fn, auto&& set) {
        ue_wrap::ParamFrame f(o ? R::FindDispatchFunctionCached(R::ClassOf(o), fn) : nullptr);
        if (!f.valid()) return false;
        set(f);
        return ue_wrap::Call(o, f);
    };
    if (host && s_step == 1 && t >= 50000u && altar) {
        s_step = 2;
        ue_wrap::FRotator rot{};
        E::TryGetActorRotation(altar, rot);
        int ok = 0;
        const wchar_t* slotFn[2] = {
            L"BndEvt__prop_furfurPaltar_1_K2Node_ComponentBoundEvent_0_ComponentBeginOverlapSignature__DelegateSignature",
            L"BndEvt__prop_furfurPaltar_2_K2Node_ComponentBoundEvent_1_ComponentBeginOverlapSignature__DelegateSignature"};
        for (int k = 0; k < 2; ++k) {
            void* const piece = WireNearest(k ? L"prop_furfurPaltar_2_C" : L"prop_furfurPaltar_1_C", s_base);
            if (piece) E::SetActorRotation(piece, rot);
            ok = ok * 10 + (piece && call0(altar, slotFn[k], [&](ue_wrap::ParamFrame& f) { f.Set<void*>(L"OtherActor", piece); }) ? 1 : 0);
        }
        UE_LOGI("[RITUAL] host: the two pieces touched to their slots (ok=%02d)", ok);
    }
    if (host && s_step == 2 && t >= 55000u && altar) {
        s_step = 3;
        const int32_t os = R::FindPropertyOffset(R::ClassOf(altar), L"sphere");
        void* const sphere = os >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(altar) + os) : nullptr;
        ue_wrap::FVector at{};
        if (sphere) E::TryGetComponentLocation(sphere, at);
        void* const gib = SpawnStamped(L"prop_bloodGib_C", at);
        UE_LOGI("[RITUAL] host: a burning blood gib in the altar's sphere (gib %d, lit=%d)", gib ? 1 : 0,
                call0(gib, L"ignite", [](ue_wrap::ParamFrame& f) { f.Set<float>(L"fuel", 10.f); }) ? 1 : 0);
    }
    if (!host && slot == 1) {
        if (s_step == 0 && t >= 62000u) {
            s_step = 1;
            const int32_t op = knife ? R::FindPropertyOffset(R::ClassOf(knife), L"pl") : -1;
            if (op >= 0) *reinterpret_cast<void**>(static_cast<char*>(knife) + op) = me;
            UE_LOGI("[RITUAL] slot 1: its knife's stab out (ran=%d)", call0(knife, L"montageEvent", [](ue_wrap::ParamFrame& f) {
                f.Set<R::FName>(L"Name", ue_wrap::fname_utils::StringToFName(L"stabout"));
            }) ? 1 : 0);
        }
        if (s_step == 1 && t >= 80000u) {
            s_step = 2;
            void* rune = nullptr;
            for (void* o : R::FindObjectsByClass(L"altar_C"))
                if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) { rune = o; break; }
            UE_LOGI("[RITUAL] slot 1: its check of the rune altar (altar %d, ran=%d)", rune ? 1 : 0,
                    call0(rune, L"check", [](ue_wrap::ParamFrame&) {}) ? 1 : 0);
        }
        if (s_step == 2 && t >= 92000u) {
            s_step = 3;
            UE_LOGI("[RITUAL] slot 1: its blood pipe's spray (ran=%d)", call0(pipe, L"actionOptionIndex", [&](ue_wrap::ParamFrame& f) {
                f.Set<void*>(L"player", me);
                f.Set<uint8_t>(L"action", 4);
            }) ? 1 : 0);
        }
    }
    if (host && s_step == 3 && t >= 78000u) {
        s_step = 4;
        static void* found[4];
        const int n = ue_wrap::world_instances::Find(L"altar_C", found, 4);
        ue_wrap::FVector at{};
        if (n > 0 && E::TryGetActorLocation(found[0], at))
            coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 200.f, at.Y, at.Z + 100.f}, ue_wrap::FRotator{});
        UE_LOGI("[RITUAL] host: slot 1 sent beside the rune altar (%d found, at %.0f,%.0f,%.0f)", n, at.X, at.Y, at.Z);
    }
    if (host && s_step == 4 && t >= 98000u) {
        s_step = 5;
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_home.X + 150.f, s_home.Y + 100.f, s_home.Z + 20.f},
                                           ue_wrap::FRotator{});
        UE_LOGI("[RITUAL] host: slot 1 back");
    }
    static uint64_t s_next = 0;
    if ((host && t < 50000u) || t > 200000u || t < s_next) return;
    s_next = t + 2000u;
    auto flag = [](void* o, const wchar_t* n) {
        const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), n) : -1;
        return off >= 0 ? (*(static_cast<char*>(o) + off) ? 1 : 0) : -1;
    };
    // HOST, 55-100 s: the altar held upright and the gib in its sphere kept burning (the probe's own scaffolding).
    float upZ = -9.f;
    int burning = -1;
    if (altar) {
        ue_wrap::FRotator rot{};
        E::TryGetActorRotation(altar, rot);
        if (host && t >= 55000u && t < 100000u) E::SetActorRotation(altar, ue_wrap::FRotator{0.f, rot.Yaw, 0.f});
        upZ = std::cos(rot.Pitch * 0.0174533f) * std::cos(rot.Roll * 0.0174533f);
        const int32_t os = R::FindPropertyOffset(R::ClassOf(altar), L"sphere");
        void* const sphere = os >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(altar) + os) : nullptr;
        ue_wrap::FVector at{};
        if (sphere && E::TryGetComponentLocation(sphere, at))
            if (void* const gib = WireNearest(L"prop_bloodGib_C", at)) {
                const int32_t of = R::FindPropertyOffset(R::ClassOf(gib), L"flameBase");
                void* const fb = of >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(gib) + of) : nullptr;
                burning = fb && R::IsLive(fb) ? 1 : 0;
                if (host && t >= 55000u && t < 100000u) {
                    E::SetActorLocation(gib, at);
                    if (!burning) call0(gib, L"ignite", [](ue_wrap::ParamFrame& f) { f.Set<float>(L"fuel", 10.f); });
                }
            }
    }
    int plush = 0;
    for (void* o : R::FindObjectsByClass(L"prop_furfurPlush_C")) {
        ue_wrap::FVector q{};
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") && E::TryGetActorLocation(o, q) &&
            (q.X - s_base.X) * (q.X - s_base.X) + (q.Y - s_base.Y) * (q.Y - s_base.Y) < 3000.f * 3000.f)
            ++plush;
    }
    UE_LOGI("[RITUAL] %s t=%llu: knife bloody %d; altar slots %d%d, activated %d (up %.2f, gib burning %d); plushes %d; "
            "blood marks %d", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), flag(knife, L"bloody"),
            flag(altar, L"has_1"), flag(altar, L"has_2"), flag(altar, L"activated"), upZ, burning, plush, RitualBlood());
    if (host && t >= 120000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=carryfill: a client's bucket fill in water of a waterVolume_C subclass (dirty, black, blood, an
// aquarium, a basement flood, a spawned one). HOST 40 s: the count of each water class's live volumes, then an empty bucket,
// its own tick and physics off, 15 cm under the surface of the nearest subclass volume (its `depth_w`), once slot 1 has been
// ordered beside it (40 s). A client's copy simulates and fills by its own tick there, which asks the host; slot 1, 55 s:
// its copy to 30 cm besides. Every peer, each 5 s (`[CFILL]`): the bucket's water. The host's answer is the lane's line.
bool CarryFillMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "carryfill";
    return v;
}
void CarryFillStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    static ue_wrap::FVector s_wet{};
    static bool s_have = false;
    static int s_step = 0;
    if (!s_have && t >= 38000u) {
        void* const anchor = host ? me : (coop::players::Registry::Get().Puppet(0) ? coop::players::Registry::Get().Puppet(0)->actor() : nullptr);
        ue_wrap::FVector at{};
        if (anchor && E::TryGetActorLocation(anchor, at)) {
            float bestD = 1e18f;
            std::string counts;
            for (const wchar_t* cls : {L"waterVolume_C", L"waterVolume_dirty_C", L"waterVolume_black_C", L"waterVolume_blood_C",
                                       L"waterVolume_aquarium_C", L"waterVolume_basementFlooder_C", L"waterVolume_spawnable_C"}) {
                int n = 0;
                for (void* v : R::FindObjectsByClass(cls)) {
                    if (!v || !R::IsLive(v) || R::NameStartsWith(R::NameOf(v), L"Default__")) continue;
                    ++n;
                    if (cls[13] == L'C') continue;   // the plain class: the host's check already finds it
                    const int32_t bo = R::FindPropertyOffset(R::ClassOf(v), L"Box");
                    const int32_t dw = R::FindPropertyOffset(R::ClassOf(v), L"depth_w");
                    void* const box = bo >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(v) + bo) : nullptr;
                    ue_wrap::FVector c{};
                    if (!box || dw < 0 || !E::TryGetComponentLocation(box, c)) continue;
                    float surface = 0.f;
                    std::memcpy(&surface, static_cast<char*>(v) + dw, sizeof(surface));
                    const float d = (c.X - at.X) * (c.X - at.X) + (c.Y - at.Y) * (c.Y - at.Y);
                    if (d < bestD) {
                        bestD = d;
                        s_wet = ue_wrap::FVector{c.X, c.Y, surface - 15.f};
                        s_have = true;
                    }
                }
                counts += " " + std::string(cls, cls + std::wcslen(cls)) + "=" + std::to_string(n);
            }
            UE_LOGI("[CFILL] %s: water classes%s; the nearest subclass volume's water at (%.0f,%.0f,%.0f)", host ? "host" : "client",
                    counts.c_str(), s_wet.X, s_wet.Y, s_wet.Z);
            if (!s_have) s_have = true, s_wet = at, s_step = 99;   // no subclass volume: nothing to test
        }
    }
    if (!s_have || s_step == 99) return;
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_wet.X + 120.f, s_wet.Y, s_wet.Z + 110.f}, ue_wrap::FRotator{});
    }
    if (host && s_step == 1 && t >= 46000u) {
        s_step = 2;
        const CR::Resolved rc = CR::ResolveClass(L"prop_bucket_C", CR::AnyFamily(), CR::Load::Immediate);
        void* const b = rc.cls ? E::SpawnActor(rc.cls, s_wet) : nullptr;
        if (b) {
            E::SetActorTickEnabled(b, false);
            const int32_t mo = R::FindPropertyOffset(R::ClassOf(b), L"StaticMesh");
            void* const mesh = mo >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(b) + mo) : nullptr;
            if (mesh) E::SetComponentSimulatePhysics(mesh, false);
            ue_wrap::bucket::WritePlain(b, 0.f, 0, 0.f, false, false);
            coop::bucket_sync::MarkDirty(b);
        }
        UE_LOGI("[CFILL] host: an empty bucket in the subclass water, its tick and physics off (ok=%d)", b ? 1 : 0);
    }
    auto nearest = [&]() -> void* {
        void* best = nullptr;
        float bestD = 300.f * 300.f;
        for (void* b : R::FindObjectsByClass(L"prop_bucket_C")) {
            ue_wrap::FVector q{};
            if (!b || !R::IsLive(b) || R::NameStartsWith(R::NameOf(b), L"Default__") || !E::TryGetActorLocation(b, q)) continue;
            const float d = (q.X - s_wet.X) * (q.X - s_wet.X) + (q.Y - s_wet.Y) * (q.Y - s_wet.Y) + (q.Z - s_wet.Z) * (q.Z - s_wet.Z);
            if (d < bestD) {
                bestD = d;
                best = b;
            }
        }
        return best;
    };
    if (slot1 && s_step == 0 && t >= 55000u) {
        s_step = 1;
        void* const b = nearest();
        UE_LOGI("[CFILL] slot 1: its copy of the bucket to 30, as the game's fill writes it (found=%d)",
                b && ue_wrap::bucket::WritePlain(b, 30.f, 0, 0.f, false, false) ? 1 : 0);
    }
    static uint64_t s_next = 0;
    if (t < 42000u || t > 200000u || t < s_next) return;
    s_next = t + 5000u;
    void* const b = nearest();
    ue_wrap::bucket::Plain pl;
    UE_LOGI("[CFILL] %s t=%llu: the bucket's water %.1f", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u),
            b && ue_wrap::bucket::ReadPlain(b, pl) ? pl.height : -1.f);
    if (host && t >= 90000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=circuit: every logic part and every display part on a host battery. HOST 40 s: a battery, the
// seventeen logic parts each with a bulb beside it, and the six display parts, 3 m before it; every client beside them;
// 45 s: a wire from the battery to each logic part and each display part, and from each logic part to its bulb. Every
// peer, each 2 s from 50 s (`[CIRCUIT]`): which of the seventeen bulbs and six display parts it shows on (1) or off (0),
// in the one order, so the host's line and each client's line compare character by character.
constexpr const wchar_t* kCircuitLogic[] = {L"capacitor", L"delay", L"delayInit", L"delayInv", L"flipflop", L"gateAnd",
                                            L"gateOr", L"not", L"reader", L"route", L"sequence", L"wireless", L"binary",
                                            L"switch", L"pulsar", L"pendulum", L"laserReceiver"};
constexpr const wchar_t* kCircuitShow[] = {L"pixel", L"polarized", L"polarizedRef", L"piezo", L"laser", L"laserSensor"};
constexpr int kCircuitLogicN = 17, kCircuitShowN = 6;
std::wstring CircuitClass(const wchar_t* part) { return std::wstring(L"prop_wireComponent_") + part + L"_C"; }
bool CircuitMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "circuit";
    return v;
}
void CircuitStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_haveBase = false;
    static int s_step = 0;
    static void* s_battery = nullptr;
    auto logicAt = [&](int k) { return ue_wrap::FVector{s_base.X, s_base.Y - 600.f + 70.f * static_cast<float>(k), s_base.Z}; };
    auto bulbAt = [&](int k) { ue_wrap::FVector v = logicAt(k); v.X += 80.f; return v; };
    auto showAt = [&](int k) { return ue_wrap::FVector{s_base.X + 250.f, s_base.Y - 200.f + 80.f * static_cast<float>(k), s_base.Z}; };
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 300.f, at.Y, at.Z};
        s_haveBase = true;
        s_battery = SpawnStamped(L"prop_wirebattery_C", ue_wrap::FVector{s_base.X - 200.f, s_base.Y, s_base.Z});
        int ok = 0;
        for (int k = 0; k < kCircuitLogicN; ++k) {
            ok += SpawnStamped(CircuitClass(kCircuitLogic[k]).c_str(), logicAt(k)) ? 1 : 0;
            ok += SpawnStamped(L"prop_wireComponent_bulb_C", bulbAt(k)) ? 1 : 0;
        }
        for (int k = 0; k < kCircuitShowN; ++k) ok += SpawnStamped(CircuitClass(kCircuitShow[k]).c_str(), showAt(k)) ? 1 : 0;
        UE_LOGI("[CIRCUIT] host: a battery (%d) and %d of %d parts laid", s_battery ? 1 : 0, ok, 2 * kCircuitLogicN + kCircuitShowN);
        for (int k = 1; k <= 2; ++k)
            coop::teleport_client::OrderToPose(session, k, ue_wrap::FVector{at.X + 150.f, at.Y + 100.f * k, at.Z + 20.f},
                                               ue_wrap::FRotator{});
    }
    if (!host && !s_haveBase) {
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 300.f, at.Y, at.Z};
                s_haveBase = WireNearest(CircuitClass(kCircuitLogic[0]).c_str(), logicAt(0)) != nullptr;
            }
        }
    }
    if (!s_haveBase) return;
    auto at = [&](const wchar_t* cls, const ue_wrap::FVector& v) -> void* {
        void* best = nullptr;
        float bestD = 35.f * 35.f;   // the parts stand 70 cm apart: the nearest within half that is the one laid there
        for (void* o : R::FindObjectsByClass(cls)) {
            ue_wrap::FVector q{};
            if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
            const float d = (q.X - v.X) * (q.X - v.X) + (q.Y - v.Y) * (q.Y - v.Y);
            if (d < bestD) {
                bestD = d;
                best = o;
            }
        }
        return best;
    };
    if (host && s_step == 1 && t >= 45000u) {
        s_step = 2;
        int ok = 0, n = 0;
        for (int k = 0; k < kCircuitLogicN; ++k) {
            void* const part = at(CircuitClass(kCircuitLogic[k]).c_str(), logicAt(k));
            void* const bulb = at(L"prop_wireComponent_bulb_C", bulbAt(k));
            ok += WireDraw(s_battery, part) ? 1 : 0;
            ok += WireDraw(part, bulb) ? 1 : 0;
            n += 2;
        }
        for (int k = 0; k < kCircuitShowN; ++k) {
            ok += WireDraw(s_battery, at(CircuitClass(kCircuitShow[k]).c_str(), showAt(k))) ? 1 : 0;
            ++n;
        }
        UE_LOGI("[CIRCUIT] host: %d of %d wires drawn", ok, n);
    }
    static uint64_t s_next = 0;
    if ((host && t < 50000u) || t > 200000u || t < s_next) return;
    s_next = t + 2000u;
    std::string bulbs, shows;
    for (int k = 0; k < kCircuitLogicN; ++k) {
        void* const bulb = at(L"prop_wireComponent_bulb_C", bulbAt(k));
        const uint32_t eid = bulb ? static_cast<uint32_t>(coop::element::Registry::Get().EidForActor(bulb)) : 0;
        bulbs += !bulb ? '-' : coop::wire_sync::PartShown(eid) ? '1' : '0';
    }
    for (int k = 0; k < kCircuitShowN; ++k) {
        void* const part = at(CircuitClass(kCircuitShow[k]).c_str(), showAt(k));
        const uint32_t eid = part ? static_cast<uint32_t>(coop::element::Registry::Get().EidForActor(part)) : 0;
        shows += !part ? '-' : coop::wire_sync::PartShown(eid) ? '1' : '0';
    }
    UE_LOGI("[CIRCUIT] %s t=%llu: bulbs %s, displays %s", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u),
            bulbs.c_str(), shows.c_str());
    if (host && t >= 110000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=glue: a glue point on a prop, the host's and a client's. HOST 40 s: a glue bottle laid with its
// physics off, a crate frozen where its nozzle's trace ends (its own tick glues it), and a second crate frozen 1.5 m before
// slot 1's view. Slot 1, 44 s: a glue bottle into its hand; 50-70 s: its body moved each tick so the bottle's nozzle meets
// the second crate's near face, as a player presses it there. Every peer, each 2 s (`[GLUE]`): the glue points on each
// crate.
void* GlueFrozen(const wchar_t* cls, const ue_wrap::FVector& at) {
    void* const a = SpawnStamped(cls, at);
    const int32_t mo = a ? R::FindPropertyOffset(R::ClassOf(a), L"StaticMesh") : -1;
    void* const mesh = mo >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(a) + mo) : nullptr;
    if (mesh) E::SetComponentSimulatePhysics(mesh, false);
    return a;
}
bool GlueNozzle(void* bottle, ue_wrap::FVector& at, ue_wrap::FVector& fwd) {
    const int32_t go = bottle ? R::FindPropertyOffset(R::ClassOf(bottle), L"glue") : -1;
    void* const g = go >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(bottle) + go) : nullptr;
    ue_wrap::FRotator rot{};
    if (!g || !R::IsLive(g) || !E::TryGetComponentLocation(g, at) || !E::TryGetComponentWorldRotation(g, rot)) return false;
    const float p = rot.Pitch * 0.0174533f, y = rot.Yaw * 0.0174533f;
    fwd = {std::cos(p) * std::cos(y), std::cos(p) * std::sin(y), std::sin(p)};
    return true;
}
bool GlueMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "glue";
    return v;
}
void GlueStep(bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    static int s_step = 0;
    static ue_wrap::FVector s_crateA{}, s_crateB{};
    if (host && s_step == 0 && t >= 40000u) {
        coop::RemotePlayer* const p1 = coop::players::Registry::Get().Puppet(1);
        void* const body = p1 && p1->valid() ? p1->GetActor() : nullptr;
        if (!body) return;
        s_step = 1;
        ue_wrap::FVector at{}, b{}, nz{}, fwd{};
        E::TryGetActorLocation(me, at);
        void* const bottle = GlueFrozen(L"prop_glue_C", ue_wrap::FVector{at.X + 300.f, at.Y, at.Z});
        int ok = bottle ? 1 : 0;
        if (bottle && GlueNozzle(bottle, nz, fwd)) {
            s_crateA = {nz.X + fwd.X * 30.f, nz.Y + fwd.Y * 30.f, nz.Z + fwd.Z * 30.f};
            void* const crate = GlueFrozen(L"prop_box_C", s_crateA);
            ue_wrap::FVector o{}, e{};
            if (crate && E::GetActorBounds(crate, true, o, e)) {   // its near face where the nozzle's trace ends
                const float reach = std::fabs(e.X * fwd.X) + std::fabs(e.Y * fwd.Y) + std::fabs(e.Z * fwd.Z);
                s_crateA = {nz.X + fwd.X * (reach + 6.f), nz.Y + fwd.Y * (reach + 6.f), nz.Z + fwd.Z * (reach + 6.f)};
                E::SetActorLocation(crate, s_crateA);
                ok += 10;
            }
        }
        ue_wrap::FRotator rot{};
        E::TryGetActorLocation(body, b);
        E::TryGetActorRotation(body, rot);
        const float y = rot.Yaw * 0.0174533f;
        s_crateB = {b.X + 150.f * std::cos(y), b.Y + 150.f * std::sin(y), b.Z + 40.f};
        ok += GlueFrozen(L"prop_box_C", s_crateB) ? 100 : 0;
        UE_LOGI("[GLUE] host: the bottle, its crate and slot 1's crate laid (ok=%03d; crate A %.0f,%.0f,%.0f, B %.0f,%.0f,%.0f)", ok,
                s_crateA.X, s_crateA.Y, s_crateA.Z, s_crateB.X, s_crateB.Y, s_crateB.Z);
    }
    auto crateNear = [&](const ue_wrap::FVector& v, float within) -> void* {
        void* best = nullptr;
        float bestD = within * within;
        for (void* o : R::FindObjectsByClass(L"prop_box_C")) {
            ue_wrap::FVector q{};
            if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
            const float d = (q.X - v.X) * (q.X - v.X) + (q.Y - v.Y) * (q.Y - v.Y) + (q.Z - v.Z) * (q.Z - v.Z);
            if (d < bestD) {
                bestD = d;
                best = o;
            }
        }
        return best;
    };
    if (slot1) {
        if (s_step == 0 && t >= 44000u) {
            s_step = 1;
            bool ok = coop::dev::drill_hand::TakeIntoHandNow(L"glue", L"prop_glue_C");
            UE_LOGI("[GLUE] slot 1: a glue bottle into its hand (ok=%d)", ok ? 1 : 0);
        }
        static void* s_target = nullptr;
        if (!s_target && t >= 48000u) {
            ue_wrap::FVector at{};
            E::TryGetActorLocation(me, at);
            s_target = crateNear(at, 300.f);
        }
        void* const bottle = coop::hand_item::LocalHandActor();
        ue_wrap::FVector nz{}, fwd{}, c{}, o{}, e{}, mine{};
        if (s_target && bottle && t >= 50000u && t < 70000u && GlueNozzle(bottle, nz, fwd) && E::TryGetActorLocation(s_target, c) &&
            E::GetActorBounds(s_target, true, o, e) && E::TryGetActorLocation(me, mine)) {
            const float reach = std::fabs(e.X * fwd.X) + std::fabs(e.Y * fwd.Y) + std::fabs(e.Z * fwd.Z);
            const ue_wrap::FVector want{o.X - fwd.X * (reach + 4.f), o.Y - fwd.Y * (reach + 4.f), o.Z - fwd.Z * (reach + 4.f)};
            E::SetActorLocation(me, ue_wrap::FVector{mine.X + want.X - nz.X, mine.Y + want.Y - nz.Y, mine.Z + want.Z - nz.Z});
            static bool s_said = false;
            if (!s_said) {
                s_said = true;
                UE_LOGI("[GLUE] slot 1: its body moved so its bottle's nozzle meets the crate");
            }
        }
    }
    static uint64_t s_next = 0;
    if (t < 42000u || t > 200000u || t < s_next) return;
    s_next = t + 2000u;
    std::string line;
    int n = 0;
    for (void* g : R::FindObjectsByClass(L"gluePoint_C")) {
        if (!g || !R::IsLive(g) || R::NameStartsWith(R::NameOf(g), L"Default__")) continue;
        const int32_t go = R::FindPropertyOffset(R::ClassOf(g), L"glueda");
        void* const on = go >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(g) + go) : nullptr;
        char buf[96];
        std::snprintf(buf, sizeof(buf), " [on %ls eid %u]", on && R::IsLive(on) ? R::ClassNameOf(on).c_str() : L"-",
                      on && R::IsLive(on) ? static_cast<unsigned>(coop::element::Registry::Get().EidForActor(on)) : 0u);
        line += buf;
        ++n;
    }
    UE_LOGI("[GLUE] %s t=%llu: %d glue point(s):%s", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), n,
            line.c_str());
    if (host && t >= 100000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=strut: a client's strut maker. HOST 40 s: two crates frozen 1.5 m before slot 1's view, 1.6 m
// apart. Slot 1, 44 s: a strut maker into its hand (its row named by the class default's `name`); then its view turned until
// its own look trace names the first crate, the maker's own RMB; its view turned to the second, the maker's own release.
// Every peer, each 2 s (`[STRUT]`): the struts by the crates and the element ids of their two ends.
bool StrutMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "strut";
    return v;
}
void StrutStep(bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    static int s_step = 0;
    static ue_wrap::FVector s_mid{};
    static bool s_haveMid = false;
    if (host && s_step == 0 && t >= 40000u) {
        coop::RemotePlayer* const p1 = coop::players::Registry::Get().Puppet(1);
        void* const body = p1 && p1->valid() ? p1->GetActor() : nullptr;
        if (!body) return;
        s_step = 1;
        ue_wrap::FVector b{};
        ue_wrap::FRotator rot{};
        E::TryGetActorLocation(body, b);
        E::TryGetActorRotation(body, rot);
        const float y = rot.Yaw * 0.0174533f;
        s_mid = {b.X + 150.f * std::cos(y), b.Y + 150.f * std::sin(y), b.Z + 20.f};
        s_haveMid = true;
        int ok = 0;
        for (int k = -1; k <= 1; k += 2)
            ok += GlueFrozen(L"prop_box_C", ue_wrap::FVector{s_mid.X - 80.f * k * std::sin(y), s_mid.Y + 80.f * k * std::cos(y), s_mid.Z}) ? 1 : 0;
        UE_LOGI("[STRUT] host: %d crate(s) before slot 1", ok);
    }
    auto crates = [&](const ue_wrap::FVector& at, void** out) {
        int n = 0;
        for (void* o : R::FindObjectsByClass(L"prop_box_C")) {
            ue_wrap::FVector q{};
            if (n < 2 && o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") && E::TryGetActorLocation(o, q) &&
                (q.X - at.X) * (q.X - at.X) + (q.Y - at.Y) * (q.Y - at.Y) < 400.f * 400.f)
                out[n++] = o;
        }
        return n;
    };
    if (slot1) {
        static coop::director::AimFan s_fan;
        static void* s_crate[2] = {};
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        if (s_step == 0 && t >= 44000u) {
            s_step = 1;
            void* const cdo = R::FindClassDefaultObject(L"prop_gstMaker_C");
            const int32_t on = cdo ? R::FindPropertyOffset(R::ClassOf(cdo), L"name") : -1;
            std::wstring row = L"gstMaker";
            if (on >= 0) row = R::ToString(*reinterpret_cast<R::FName*>(static_cast<char*>(cdo) + on));
            UE_LOGI("[STRUT] slot 1: a strut maker '%ls' into its hand (ok=%d)", row.c_str(),
                    coop::dev::drill_hand::TakeIntoHandNow(row.c_str(), L"prop_gstMaker_C") ? 1 : 0);
        }
        if (s_step == 1 && t >= 48000u) {
            if (crates(at, s_crate) == 2) s_step = 2;
        }
        auto aimAt = [&](void* target) {
            ue_wrap::FVector o{}, e{};
            if (!target || !E::GetActorBounds(target, true, o, e)) return -1;
            const bool aimed = E::ReadMainPlayerHitActor(me) == target;
            const auto st = s_fan.Tick(me, o, aimed);
            return st == coop::director::AimFan::State::Aimed ? 1 : st == coop::director::AimFan::State::Failed ? -1 : 0;
        };
        auto call = [&](const wchar_t* fn) {
            void* const maker = coop::hand_item::LocalHandActor();
            ue_wrap::ParamFrame f(maker ? R::FindDispatchFunctionCached(R::ClassOf(maker), fn) : nullptr);
            if (!f.valid()) return false;
            f.Set<void*>(L"player", me);
            return ue_wrap::Call(maker, f);
        };
        if (s_step == 2) {
            const int a = aimAt(s_crate[0]);
            if (a != 0) {
                UE_LOGI("[STRUT] slot 1: aimed at the first crate (%d), the maker's RMB (ran=%d)", a, a > 0 && call(L"playerHandUse_RMB") ? 1 : 0);
                s_fan = coop::director::AimFan();
                s_step = a > 0 ? 3 : 9;
            }
        } else if (s_step == 3) {
            const int a = aimAt(s_crate[1]);
            if (a != 0) {
                UE_LOGI("[STRUT] slot 1: aimed at the second crate (%d), the maker's release (ran=%d)", a,
                        a > 0 && call(L"playerHandRelease_RMB") ? 1 : 0);
                s_step = 9;
            }
        }
    }
    static uint64_t s_next = 0;
    if (t < 42000u || t > 200000u || t < s_next) return;
    s_next = t + 2000u;
    std::string line;
    int n = 0;
    for (void* g : R::FindObjectsByClass(L"prop_gst_C")) {
        if (!g || !R::IsLive(g) || R::NameStartsWith(R::NameOf(g), L"Default__")) continue;
        auto end = [&](const wchar_t* f) -> unsigned {
            const int32_t o = R::FindPropertyOffset(R::ClassOf(g), f);
            void* const a = o >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(g) + o) : nullptr;
            return a && R::IsLive(a) ? static_cast<unsigned>(coop::element::Registry::Get().EidForActor(a)) : 0u;
        };
        char buf[80];
        std::snprintf(buf, sizeof(buf), " [eid %u: %u-%u]", static_cast<unsigned>(coop::element::Registry::Get().EidForActor(g)),
                      end(L"actor_a"), end(L"actor_b"));
        line += buf;
        ++n;
    }
    UE_LOGI("[STRUT] %s t=%llu: %d strut(s):%s", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), n, line.c_str());
    if (host && t >= 100000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=spark: a client's wire spark on a bulb with no wire. HOST 40 s: a bulb frozen 1.5 m before slot 1's
// view. Slot 1, 44 s: a spark into its hand (its row the class default's `name`), its view turned until its look trace names
// the bulb; 52 s: the spark's own LMB (one pass); 58 s: its RMB, held, released at 66 s. Every peer, each half second from
// 50 s to 86 s (`[SPARK]`): whether it shows the bulb on.
bool SparkMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "spark";
    return v;
}
void SparkStep(bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    static int s_step = 0;
    if (host && s_step == 0 && t >= 40000u) {
        coop::RemotePlayer* const p1 = coop::players::Registry::Get().Puppet(1);
        void* const body = p1 && p1->valid() ? p1->GetActor() : nullptr;
        if (!body) return;
        s_step = 1;
        ue_wrap::FVector b{};
        ue_wrap::FRotator rot{};
        E::TryGetActorLocation(body, b);
        E::TryGetActorRotation(body, rot);
        const float y = rot.Yaw * 0.0174533f;
        UE_LOGI("[SPARK] host: a bulb before slot 1 (ok=%d)",
                GlueFrozen(L"prop_wireComponent_bulb_C", ue_wrap::FVector{b.X + 150.f * std::cos(y), b.Y + 150.f * std::sin(y), b.Z + 20.f}) ? 1 : 0);
    }
    auto bulbNear = [&](const ue_wrap::FVector& at) -> void* {
        for (void* o : R::FindObjectsByClass(L"prop_wireComponent_bulb_C")) {
            ue_wrap::FVector q{};
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") && E::TryGetActorLocation(o, q) &&
                (q.X - at.X) * (q.X - at.X) + (q.Y - at.Y) * (q.Y - at.Y) < 400.f * 400.f)
                return o;
        }
        return nullptr;
    };
    static void* s_bulb = nullptr;
    coop::RemotePlayer* const p1 = host ? coop::players::Registry::Get().Puppet(1) : nullptr;
    void* const body1 = host ? (p1 && p1->valid() ? p1->GetActor() : nullptr) : me;
    if (!s_bulb && body1 && t >= 42000u) {
        ue_wrap::FVector at{};
        if (E::TryGetActorLocation(body1, at)) s_bulb = bulbNear(at);
    }
    if (slot1) {
        static coop::director::AimFan s_fan;
        auto call = [&](const wchar_t* fn) {
            void* const spark = coop::hand_item::LocalHandActor();
            ue_wrap::ParamFrame f(spark ? R::FindDispatchFunctionCached(R::ClassOf(spark), fn) : nullptr);
            if (!f.valid()) return false;
            f.Set<void*>(L"player", me);
            return ue_wrap::Call(spark, f);
        };
        if (s_step == 0 && t >= 44000u) {
            s_step = 1;
            void* const cdo = R::FindClassDefaultObject(L"prop_wireSpark_C");
            const int32_t on = cdo ? R::FindPropertyOffset(R::ClassOf(cdo), L"name") : -1;
            std::wstring row = L"wireSpark";
            if (on >= 0) row = R::ToString(*reinterpret_cast<R::FName*>(static_cast<char*>(cdo) + on));
            UE_LOGI("[SPARK] slot 1: a spark '%ls' into its hand (ok=%d)", row.c_str(),
                    coop::dev::drill_hand::TakeIntoHandNow(row.c_str(), L"prop_wireSpark_C") ? 1 : 0);
        }
        if (s_step == 1 && s_bulb) {   // aimed, and the aim held through the presses
            ue_wrap::FVector o{}, e{};
            if (E::GetActorBounds(s_bulb, true, o, e)) {
                const bool aimed = E::ReadMainPlayerHitActor(me) == s_bulb;
                const auto st = s_fan.Tick(me, o, aimed);
                if (st != coop::director::AimFan::State::Working) {
                    UE_LOGI("[SPARK] slot 1: its view %s the bulb", st == coop::director::AimFan::State::Aimed ? "names" : "never named");
                    s_step = st == coop::director::AimFan::State::Aimed ? 2 : 9;
                }
            }
        }
        if (s_step == 2 && t >= 52000u) { s_step = 3; UE_LOGI("[SPARK] slot 1: the spark's LMB (ran=%d)", call(L"playerHandUse_LMB") ? 1 : 0); }
        if (s_step == 3 && t >= 58000u) { s_step = 4; UE_LOGI("[SPARK] slot 1: the spark's RMB, held (ran=%d)", call(L"playerHandUse_RMB") ? 1 : 0); }
        if (s_step == 4 && t >= 66000u) { s_step = 5; UE_LOGI("[SPARK] slot 1: the RMB let go (ran=%d)", call(L"playerHandRelease_RMB") ? 1 : 0); }
    }
    static uint64_t s_next = 0;
    if (t < 50000u || t > 86000u || t < s_next || !s_bulb) return;
    s_next = t + 500u;
    static std::string s_line;
    s_line += coop::wire_sync::PartShown(static_cast<uint32_t>(coop::element::Registry::Get().EidForActor(s_bulb))) ? '1' : '0';
    if (s_line.size() % 8 == 0)
        UE_LOGI("[SPARK] %s t=%llu: the bulb on, each half second: %s", host ? "host" : "client",
                static_cast<unsigned long long>(t / 1000u), s_line.c_str());
    if (host && t >= 85500u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=propgun: a client's prop gun, loaded with a brick. Slot 1, 44 s: the prop gun into its hand, its
// `prop` the row `brick`; 50, 53 and 56 s: a shot by the gun's own LMB, its view level. Every peer, each 2 s
// (`[PROPGUN]`): the bricks (props named `brick`) within 30 m of slot 1's body.
bool PropGunMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "propgun";
    return v;
}
void PropGunStep(bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    static bool s_unlocked = false;
    if (!s_unlocked) {
        s_unlocked = true;
        for (void* g : R::FindObjectsByClass(L"mainGamemode_C")) {
            if (!g || !R::IsLive(g) || R::NameStartsWith(R::NameOf(g), L"Default__")) continue;
            const int32_t off = R::FindPropertyOffset(R::ClassOf(g), L"unlockFunGunsInStory");
            if (off >= 0) *reinterpret_cast<bool*>(static_cast<char*>(g) + off) = true;
        }
    }
    static int s_step = 0;
    if (slot1) {
        if (s_step == 0 && t >= 44000u) {
            s_step = 1;
            UE_LOGI("[PROPGUN] slot 1: the prop gun into its hand (ok=%d)",
                    coop::dev::drill_hand::TakeIntoHandNow(L"fungun_propgun", L"prop_funGun_propgun_C") ? 1 : 0);
        }
        if (s_step >= 1 && s_step <= 3 && t >= 47000u + 3000u * static_cast<uint64_t>(s_step)) {
            void* const gun = coop::hand_item::LocalHandActor();
            const int32_t gp = gun ? R::FindPropertyOffset(R::ClassOf(gun), L"prop") : -1;
            const int on = 0;
            if (gp >= 0) *reinterpret_cast<R::FName*>(static_cast<char*>(gun) + gp) = ue_wrap::fname_utils::StringToFName(L"brick");
            ue_wrap::FRotator rot = E::GetControlRotation(E::GetController(me));
            rot.Pitch = 5.f;
            E::SetControlRotation(E::GetController(me), rot);
            bool ran = false;
            if (gun && R::IsLive(gun)) {
                if (const int32_t o = R::FindPropertyOffset(R::ClassOf(gun), L"ammo_primary"); o >= 0)
                    *reinterpret_cast<int32_t*>(static_cast<char*>(gun) + o) = 30;
                if (const int32_t o = R::FindPropertyOffset(R::ClassOf(gun), L"reload_primary"); o >= 0)
                    *reinterpret_cast<float*>(static_cast<char*>(gun) + o) = 0.f;
                ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(gun), L"playerHandUse_LMB"));
                ran = f.valid() && f.Set<void*>(L"player", me) && ue_wrap::Call(gun, f);
                ue_wrap::ParamFrame up(R::FindDispatchFunctionCached(R::ClassOf(gun), L"playerHandRelease_LMB"));
                if (up.valid() && up.Set<void*>(L"player", me)) ue_wrap::Call(gun, up);
            }
            UE_LOGI("[PROPGUN] slot 1: shot %d (loaded %d, ran=%d)", s_step, on >= 0 && gp >= 0 ? 1 : 0, ran ? 1 : 0);
            ++s_step;
        }
    }
    static uint64_t s_next = 0;
    if (t < 42000u || t > 200000u || t < s_next) return;
    s_next = t + 2000u;
    void* body = me;
    if (!slot1) {
        coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(1);
        body = rp && rp->valid() ? rp->GetActor() : nullptr;
    }
    ue_wrap::FVector at{};
    if (!body || !E::TryGetActorLocation(body, at)) return;
    int n = 0;
    for (void* o : R::FindObjectsByClass(L"prop_C")) {
        ue_wrap::FVector q{};
        const int32_t pn = o ? R::FindPropertyOffset(R::ClassOf(o), L"name") : -1;
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") && pn >= 0 &&
            R::NameEquals(*reinterpret_cast<R::FName*>(static_cast<char*>(o) + pn), L"brick") && E::TryGetActorLocation(o, q) &&
            (q.X - at.X) * (q.X - at.X) + (q.Y - at.Y) * (q.Y - at.Y) < 3000.f * 3000.f)
            ++n;
    }
    UE_LOGI("[PROPGUN] %s t=%llu: %d brick(s) within 30 m of slot 1", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), n);
    if (host && t >= 85000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=boom: a hydrogen balloon, an explosive vehicle, wire dynamite, a wire jet and a wire laser.
// HOST 40 s: the balloon, the vehicle and a battery with the dynamite, the jet and the laser (all frozen) 15 m before it;
// every client beside the host. 45 s: wires from the battery to the jet and the laser; 50 s: the balloon lit, 53 s
// broken; 60 s: 500 impact damage to the vehicle; 68 s: a wire to the dynamite. Every peer, each 2 s (`[BOOM]`): the explosions born
// near the layout since the start, whether it shows the jet and the laser on (each half second), and whether the balloon, the vehicle and
// the dynamite still stand.
bool BoomMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "boom";
    return v;
}
void BoomStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_haveBase = false;
    static int s_step = 0;
    static void* s_battery = nullptr;
    const wchar_t* const names[5] = {L"prop_balloon_h_C", L"prop_explodVehicle_C", L"prop_wireComponent_dynamite_C",
                                     L"prop_wireComponent_jet_C", L"prop_wireComponent_laser_C"};
    auto spot = [&](int k) { return ue_wrap::FVector{s_base.X, s_base.Y - 400.f + 200.f * static_cast<float>(k), s_base.Z + 30.f}; };
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 1500.f, at.Y, at.Z};
        s_haveBase = true;
        int ok = 0;
        for (int k = 0; k < 5; ++k) ok = ok * 10 + (GlueFrozen(names[k], spot(k)) ? 1 : 0);
        s_battery = GlueFrozen(L"prop_wirebattery_C", ue_wrap::FVector{s_base.X - 150.f, s_base.Y, s_base.Z + 30.f});
        UE_LOGI("[BOOM] host: the five laid (ok=%05d), the battery (%d)", ok, s_battery ? 1 : 0);
        for (int k = 1; k <= 2; ++k)
            coop::teleport_client::OrderToPose(session, k, ue_wrap::FVector{at.X + 150.f, at.Y + 100.f * k, at.Z + 20.f},
                                               ue_wrap::FRotator{});
    }
    if (!host && !s_haveBase) {
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 1500.f, at.Y, at.Z};
                s_haveBase = WireNearest(names[3], spot(3)) != nullptr;
            }
        }
    }
    if (!s_haveBase) return;
    void* part[5];
    for (int k = 0; k < 5; ++k) part[k] = WireNearest(names[k], spot(k));
    if (host && s_step == 1 && t >= 45000u) {
        s_step = 2;
        UE_LOGI("[BOOM] host: wires to the jet and the laser (ok=%d%d)", WireDraw(s_battery, part[3]) ? 1 : 0,
                WireDraw(s_battery, part[4]) ? 1 : 0);
    }
    auto call = [](void* o, const wchar_t* fn, float damage) {
        ue_wrap::ParamFrame f(o ? R::FindDispatchFunctionCached(R::ClassOf(o), fn) : nullptr);
        if (!f.valid()) return false;
        if (damage > 0.f) f.Set<float>(L"damage", damage);
        return ue_wrap::Call(o, f);
    };
    if (host && s_step == 2 && t >= 50000u) {   // a balloon bursts into a blast only while it burns (its `flamebase`)
        s_step = 3;
        ue_wrap::ParamFrame f(part[0] ? R::FindDispatchFunctionCached(R::ClassOf(part[0]), L"ignite") : nullptr);
        UE_LOGI("[BOOM] host: the balloon lit (ran=%d)", f.valid() && f.Set<float>(L"fuel", 10.f) && ue_wrap::Call(part[0], f) ? 1 : 0);
    }
    if (host && s_step == 3 && t >= 53000u) { s_step = 4; UE_LOGI("[BOOM] host: the balloon broken (ran=%d)", call(part[0], L"broken", 0.f) ? 1 : 0); }
    if (host && s_step == 4 && t >= 60000u) {
        s_step = 5;
        // Its `canexplode` follows setPropProps' `active`, which the frozen spawn cleared.
        if (const int32_t oc = part[1] ? R::FindPropertyOffset(R::ClassOf(part[1]), L"canexplode") : -1; oc >= 0)
            *(static_cast<char*>(part[1]) + oc) = 1;
        UE_LOGI("[BOOM] host: 500 impact damage to the vehicle (ran=%d)", call(part[1], L"impactDamageCPP", 500.f) ? 1 : 0);
    }
    if (host && s_step == 5 && t >= 68000u) {
        s_step = 6;
        UE_LOGI("[BOOM] host: a wire to the dynamite (ok=%d)", WireDraw(s_battery, part[2]) ? 1 : 0);
    }
    // The explosions born near the layout: each one counted once, by its pointer, while it lives.
    static std::vector<void*> s_seen;
    for (void* o : R::FindObjectsByClass(L"explosion_C")) {
        ue_wrap::FVector q{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
        if ((q.X - s_base.X) * (q.X - s_base.X) + (q.Y - s_base.Y) * (q.Y - s_base.Y) > 2000.f * 2000.f) continue;
        if (std::find(s_seen.begin(), s_seen.end(), o) == s_seen.end()) s_seen.push_back(o);
    }
    static uint64_t s_next = 0;
    if ((host && t < 46000u) || t > 200000u || t < s_next) return;
    s_next = t + 500u;
    auto shown = [](void* o) {
        return o && coop::wire_sync::PartShown(static_cast<uint32_t>(coop::element::Registry::Get().EidForActor(o))) ? 1 : 0;
    };
    if (host && part[3] && s_battery) {
        ue_wrap::ParamFrame ti(R::FindDispatchFunctionCached(R::ClassOf(s_battery), L"GetActorTickInterval"));
        const float iv = ti.valid() && ue_wrap::Call(s_battery, ti) ? ti.Get<float>(L"ReturnValue") : -1.f;
        UE_LOGI("[BOOM] host: the battery's tick interval %.3f s; the jet's longest gap between passes %llu ms", iv,
                static_cast<unsigned long long>(coop::wire_sync::PartPassGapMax(
                    static_cast<uint32_t>(coop::element::Registry::Get().EidForActor(part[3])))));
    }
    UE_LOGI("[BOOM] %s t=%llu: explosions %zu; jet %d, laser %d; standing: balloon %d, vehicle %d, dynamite %d",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), s_seen.size(), shown(part[3]), shown(part[4]),
            part[0] ? 1 : 0, part[1] ? 1 : 0, part[2] ? 1 : 0);
    if (host && t >= 95000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=switch: two wall lights and a tripod spotlight's head, a bomb box and a cockroach nest. HOST
// 40 s: the three lights and the nest 3 m before it (frozen), the bomb box 12 m off; every client beside them; 64 s: slot 1
// sent beside the box. Slot 1: 50, 53 and 56 s its use (action 4) of each light; 62 s its use of the nest (its addRoach);
// 78 s its open of the bomb box.
// Every peer, each 2 s (`[SWITCH]`): each light's `active`, the roach master's roach count, the explosions near the box
// and whether the box stands.
bool SwitchMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "switch";
    return v;
}
void SwitchStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const int slot = coop::players::Registry::Get().LocalPeerId();
    static ue_wrap::FVector s_base{};
    static bool s_haveBase = false;
    static int s_step = 0;
    const wchar_t* const names[5] = {L"prop_lightIntWall1_C", L"prop_lightIntWall2_C", L"prop_spotlightHead_tripod_C",
                                     L"prop_cockroachNest_C", L"prop_bombbox_C"};
    auto spot = [&](int k) {
        return k == 4 ? ue_wrap::FVector{s_base.X + 1200.f, s_base.Y, s_base.Z + 30.f}
                      : ue_wrap::FVector{s_base.X, s_base.Y - 300.f + 200.f * static_cast<float>(k), s_base.Z + 30.f};
    };
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 300.f, at.Y, at.Z};
        s_haveBase = true;
        int ok = 0;
        for (int k = 0; k < 5; ++k) ok = ok * 10 + ((k == 4 ? SpawnStamped(names[k], spot(k)) : GlueFrozen(names[k], spot(k))) ? 1 : 0);
        UE_LOGI("[SWITCH] host: the five laid (ok=%05d)", ok);
        for (int k = 1; k <= 2; ++k)
            coop::teleport_client::OrderToPose(session, k, ue_wrap::FVector{at.X + 150.f, at.Y + 100.f * k, at.Z + 20.f},
                                               ue_wrap::FRotator{});
    }
    if (!host && !s_haveBase) {
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 300.f, at.Y, at.Z};
                s_haveBase = WireNearest(names[0], spot(0)) != nullptr;
            }
        }
    }
    if (!s_haveBase) return;
    void* part[5];
    for (int k = 0; k < 5; ++k) part[k] = WireNearest(names[k], spot(k));
    auto use = [&](void* o) {
        ue_wrap::ParamFrame f(o ? R::FindDispatchFunctionCached(R::ClassOf(o), L"actionOptionIndex") : nullptr);
        if (!f.valid()) return false;
        f.Set<void*>(L"player", me);
        f.Set<uint8_t>(L"action", 4);
        return ue_wrap::Call(o, f);
    };
    if (!host && slot == 1) {
        if (s_step <= 2 && t >= 50000u + 3000u * static_cast<uint64_t>(s_step)) {
            UE_LOGI("[SWITCH] slot 1: its use of %ls (ran=%d)", names[s_step], use(part[s_step]) ? 1 : 0);
            ++s_step;
        }
        if (s_step == 3 && t >= 62000u) { s_step = 4; UE_LOGI("[SWITCH] slot 1: its use of the nest (ran=%d)", use(part[3]) ? 1 : 0); }
        if (s_step == 4 && t >= 78000u) { s_step = 5; UE_LOGI("[SWITCH] slot 1: its open of the bomb box (ran=%d)", use(part[4]) ? 1 : 0); }
    }
    if (host && s_step == 1 && t >= 64000u && part[4]) {   // slot 1 beside the bomb box, within its reach
        s_step = 2;
        ue_wrap::FVector b{};
        E::TryGetActorLocation(part[4], b);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{b.X - 200.f, b.Y, b.Z + 60.f}, ue_wrap::FRotator{});
        UE_LOGI("[SWITCH] host: slot 1 sent beside the bomb box");
    }
    static std::vector<void*> s_seen;
    for (void* o : R::FindObjectsByClass(L"explosion_C")) {
        ue_wrap::FVector q{};
        const ue_wrap::FVector b = spot(4);
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
        if ((q.X - b.X) * (q.X - b.X) + (q.Y - b.Y) * (q.Y - b.Y) > 800.f * 800.f) continue;
        if (std::find(s_seen.begin(), s_seen.end(), o) == s_seen.end()) s_seen.push_back(o);
    }
    static uint64_t s_next = 0;
    if ((host && t < 46000u) || t > 200000u || t < s_next) return;
    s_next = t + 2000u;
    auto flag = [](void* o, const wchar_t* n) {
        const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), n) : -1;
        return off >= 0 ? (*(static_cast<char*>(o) + off) ? 1 : 0) : -1;
    };
    int roaches = -1;   // the roach master's own count: its roaches are its components, not actors
    for (void* m : R::FindObjectsByClass(L"cockroachMaster_C")) {
        const int32_t ro = m && R::IsLive(m) && !R::NameStartsWith(R::NameOf(m), L"Default__") ? R::FindPropertyOffset(R::ClassOf(m), L"roaches") : -1;
        if (ro >= 0) roaches = *reinterpret_cast<int32_t*>(static_cast<char*>(m) + ro + sizeof(void*));
    }
    UE_LOGI("[SWITCH] %s t=%llu: lights %d %d %d; the roach master's roaches %d; explosions by the box %zu, the box stands %d",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), flag(part[0], L"active"),
            flag(part[1], L"active"), flag(part[2], L"active"), roaches, s_seen.size(), part[4] ? 1 : 0);
    if (host && t >= 95000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=tools: four held tools whose effect may reach the world, and the pizza. HOST 60 s: a raw
// steak, a carrot, a can and a pizza on the floor 3 m before it, 60 cm apart across its view, and slot 1 sent 1.5 m
// before them. Slot 1, its own items into its hand and its view onto each target, as the game's own uses run: 70 s the
// knife's left use on the steak, 76 s on the carrot (slice); 82 s the spatula's right use on the can (its flip); 88 s the
// pizza's open (action 10), 92 s and 96 s two bites (action 4, its food written to 20 first); 102 s the red string's left
// use on the floor left of the row and 106 s its release on the floor right of it. Every peer, each 3 s from 62 s
// (`[TOOLS]`): its own count of steaks, patties, carrots, cut carrots and ropes near the row, the can's place, and the
// pizza's open and health.
bool ToolsMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "tools";
    return v;
}
int ToolsNear(const wchar_t* sub, const ue_wrap::FVector& at) {
    struct Scan { ue_wrap::FVector at; int n; } scan{at, 0};
    std::vector<void*> classes;
    ue_wrap::object_index::ForEachClass([](void* ctx, void* cls, void*) { static_cast<std::vector<void*>*>(ctx)->push_back(cls); },
                                        &classes);
    for (void* cls : classes) {
        if (R::ToString(R::NameOf(cls)).find(sub) == std::wstring::npos) continue;
        ue_wrap::object_index::ForEachInstance(cls, [](void* ctx, void* o, int32_t) {
            auto* s = static_cast<Scan*>(ctx);
            ue_wrap::FVector q{};
            if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) return;
            if ((q.X - s->at.X) * (q.X - s->at.X) + (q.Y - s->at.Y) * (q.Y - s->at.Y) < 600.f * 600.f) ++s->n;
        }, &scan);
    }
    return scan.n;
}
void ToolsStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_haveBase = false;
    static int s_step = 0;
    auto spot = [&](int k) { return ue_wrap::FVector{s_base.X, s_base.Y + 60.f * static_cast<float>(k - 1), s_base.Z + 30.f}; };
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 300.f, at.Y, at.Z};
        s_haveBase = true;
        const wchar_t* const cls[4] = {L"prop_cookingFood_rawSteak_C", L"prop_carrot_C", L"prop_cannedFood_C", L"prop_pizza_C"};
        int ok = 0;
        for (int k = 0; k < 4; ++k) ok = ok * 10 + (SpawnStamped(cls[k], spot(k)) ? 1 : 0);
        UE_LOGI("[TOOLS] host: laid steak, carrot, can and pizza (ok=%04d)", ok);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 150.f, s_base.Y + 30.f, at.Z + 20.f},
                                           ue_wrap::FRotator{});
    }
    if (!host && !s_haveBase) {
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 300.f, at.Y, at.Z};
                s_haveBase = WireNearest(L"prop_pizza_C", spot(3)) != nullptr;
            }
        }
    }
    if (!s_haveBase) return;
    void* const steak = WireNearest(L"prop_cookingFood_rawSteak_C", spot(0));
    void* const carrot = WireNearest(L"prop_carrot_C", spot(1));
    void* const can = WireNearest(L"prop_cannedFood_C", spot(2));
    void* const pizza = WireNearest(L"prop_pizza_C", spot(3));
    auto aim = [&](const ue_wrap::FVector& at) {
        ue_wrap::FVector eye{};
        if (E::ReadMainPlayerCameraLocation(me, eye)) E::SetControlRotation(E::GetController(me), coop::director::LookAt(eye, at));
    };
    auto aimAt = [&](void* o) {
        ue_wrap::FVector at{};
        if (o && E::TryGetActorLocation(o, at)) aim(at);
    };
    // The player's look trace as it lands on `o`: the knife and the spatula read their target from `hitresult`, which a
    // view turned this tick has not traced yet.
    auto target = [&](void* o) {
        ue_wrap::FVector at{};
        // The prop's simulating mesh, as the trace would hit it (the spatula's flip sets that component's velocity).
        const int32_t mo = o ? R::FindPropertyOffset(R::ClassOf(o), L"StaticMesh") : -1;
        void* const mesh = mo >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(o) + mo) : nullptr;
        void* const comp = mesh ? mesh : (o ? ue_wrap::engine::RootComponentOf(o) : nullptr);
        return comp && E::TryGetActorLocation(o, at) && ue_wrap::hit_result::WriteField(me, L"hitresult", o, comp, at);
    };
    auto handCall = [&](const wchar_t* fn) {
        void* const item = coop::hand_item::LocalHandActor();
        ue_wrap::ParamFrame f(item ? R::FindDispatchFunctionCached(R::ClassOf(item), fn) : nullptr);
        if (!f.valid()) return false;
        f.Set<void*>(L"player", me);
        return ue_wrap::Call(item, f);
    };
    auto action = [&](void* o, uint8_t a) {
        ue_wrap::ParamFrame f(o ? R::FindDispatchFunctionCached(R::ClassOf(o), L"actionOptionIndex") : nullptr);
        if (!f.valid()) return false;
        f.Set<void*>(L"player", me);
        f.Set<uint8_t>(L"action", a);
        return ue_wrap::Call(o, f);
    };
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static const uint64_t kAt[] = {66000u, 70000u, 74000u, 76000u, 78000u, 82000u, 88000u, 92000u, 96000u, 99000u,
                                       102000u, 104000u, 106000u};
        static const int kKind[] = {0, 1, 2, 3, 4, 5, 6, 7, 7, 8, 9, 10, 11};
        static size_t s_next = 0;
        const ue_wrap::FVector left{s_base.X, s_base.Y - 150.f, s_base.Z - 80.f};
        const ue_wrap::FVector right{s_base.X, s_base.Y + 210.f, s_base.Z - 80.f};
        while (s_next < std::size(kAt) && t >= kAt[s_next]) {
            const int k = kKind[s_next++];
            bool ok = false;
            const char* what = "";
            switch (k) {
            case 0: what = "the knife into the hand"; ok = coop::dev::drill_hand::TakeIntoHandNow(L"ut_knife", L"prop_kitchenKnife_C"); aimAt(steak); break;
            case 1: what = "the knife's use on the steak"; aimAt(steak); ok = target(steak) && handCall(L"playerHandUse_LMB"); break;
            case 2: what = "the view onto the carrot"; aimAt(carrot); ok = carrot != nullptr; break;
            case 3: what = "the knife's use on the carrot"; aimAt(carrot); ok = target(carrot) && handCall(L"playerHandUse_LMB"); break;
            case 4: what = "the spatula into the hand"; ok = coop::dev::drill_hand::TakeIntoHandNow(L"ut_spatula", L"prop_spatula_C"); aimAt(can); break;
            case 5: what = "the spatula's flip of the can"; aimAt(can); ok = target(can) && handCall(L"playerHandUse_RMB"); break;
            case 6: what = "the pizza's open"; aimAt(pizza); ok = action(pizza, 10); break;
            case 7: what = "a bite of the pizza"; ue_wrap::vitals::Write(ue_wrap::vitals::Field::Food, 20.f); aimAt(pizza); ok = action(pizza, 4); break;
            case 8: what = "the red string into the hand"; ok = coop::dev::drill_hand::TakeIntoHandNow(L"rope", L"prop_rope_C"); aim(left); break;
            case 9: what = "the string's use on the floor"; aim(left); ok = handCall(L"playerHandUse_LMB"); break;
            case 10: what = "the view along the row"; aim(right); ok = true; break;
            default: what = "the string's release on the floor"; aim(right); ok = handCall(L"playerHandRelease_LMB"); break;
            }
            UE_LOGI("[TOOLS] slot 1: %hs (ok=%d)", what, ok ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 150000u || t < s_report) return;
    s_report = t + 3000u;
    ue_wrap::FVector cp{};
    const bool canRead = can && E::TryGetActorLocation(can, cp);
    const int32_t ho = pizza ? R::FindPropertyOffset(R::ClassOf(pizza), L"health") : -1;
    const ue_wrap::FVector mid = spot(1);
    UE_LOGI("[TOOLS] %s t=%llu: steaks %d patties %d carrots %d ropes %d | can %d at (%.0f,%.0f,%.0f) | pizza open=%d health=%d",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), ToolsNear(L"rawSteak", mid),
            ToolsNear(L"rawPatty", mid), ToolsNear(L"arrot", mid), ToolsNear(L"rope_C", mid), canRead ? 1 : 0, cp.X, cp.Y,
            cp.Z, [&] { int32_t off = -1; uint8_t mask = 0;
                        return pizza && R::FindBoolProperty(R::ClassOf(pizza), L"open", off, mask) && off >= 0
                                   ? ((static_cast<uint8_t*>(pizza)[off] & mask) ? 1 : 0) : -1; }(),
            ho >= 0 ? *reinterpret_cast<int32_t*>(static_cast<uint8_t*>(pizza) + ho) : -1);
    if (host && t >= 140000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=fish: a client's fishing rod. HOST 60 s: a fish bait 3 m before it and slot 1 sent 1.5 m before
// that; 84 s: slot 1 sent to the edge of the nearest water. Slot 1: 66 s its rod into the hand; 70 s the rod's right use on the
// bait (the load, asked of the host); its left use (the cast) once it was moved 10 m, 4 s and 6 s on the line 25 shorter;
// the right use (the reel-in) 3 s after a catch shows on its line or 30 s after the cast; 3 s on, the right use again (the
// bait given back, while it has one). Every peer, each 3 s from 62 s
// (`[FISH]`): slot 1's rod as it shows it (its own, or its mirror of that hand), its bait, its line, the line's length and
// float, the catch on it, and the bait props near slot 1.
bool FishMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "fish";
    return v;
}
void* FishObj(void* o, const wchar_t* f) {
    const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), f) : -1;
    void* const v = off >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(o) + off) : nullptr;
    return v && R::IsLive(v) ? v : nullptr;
}
float FishFl(void* o, const wchar_t* f) {
    const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), f) : -1;
    return off >= 0 ? *reinterpret_cast<float*>(static_cast<char*>(o) + off) : -1.f;
}
void FishStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const bool one = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    static ue_wrap::FVector s_bait{};
    static int s_step = 0;
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_bait = {at.X + 300.f, at.Y, at.Z + 30.f};
        UE_LOGI("[FISH] host: laid a fish bait (ok=%d)", SpawnStamped(L"prop_fishbait_shroom_1_C", s_bait) ? 1 : 0);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 150.f, at.Y, at.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (host && s_step == 1 && t >= 84000u) {
        // The water: the nearest volume, not frozen, at least 50 m across, by its actor's bounds (as the bucket drill finds
        // it); slot 1 stood 2 m off its west edge, facing east across it.
        s_step = 2;
        static void* vols[64];
        const int n = ue_wrap::world_instances::Find(L"waterVolume_C", vols, 64);
        ue_wrap::FVector at{}, best{}, bestExt{};
        E::TryGetActorLocation(me, at);
        float bestD = 1e18f;
        for (int i = 0; i < n; ++i) {
            ue_wrap::FVector o{}, x{};
            int32_t fo = -1;
            uint8_t fm = 0;
            const bool frozen = R::FindBoolProperty(R::ClassOf(vols[i]), L"frozen", fo, fm) && fo >= 0 &&
                                (static_cast<uint8_t*>(vols[i])[fo] & fm) != 0;
            if (!E::GetActorBounds(vols[i], false, o, x)) continue;
            UE_LOGI("[FISH] host: water %d %ls at (%.0f,%.0f,%.0f) half (%.0f,%.0f,%.0f)%s", i, R::ToString(R::NameOf(vols[i])).c_str(),
                    o.X, o.Y, o.Z, x.X, x.Y, x.Z, frozen ? " frozen" : "");
            if (frozen || x.X < 2500.f || x.Y < 2500.f) continue;
            const float d = (o.X - at.X) * (o.X - at.X) + (o.Y - at.Y) * (o.Y - at.Y);
            if (d < bestD) {
                bestD = d;
                best = o;
                bestExt = x;
            }
        }
        const ue_wrap::FVector stand{best.X - bestExt.X - 200.f, best.Y, best.Z + bestExt.Z + 150.f};
        UE_LOGI("[FISH] host: %d water volumes; slot 1 sent to (%.0f,%.0f,%.0f), the west edge of the water at (%.0f,%.0f,%.0f)", n,
                stand.X, stand.Y, stand.Z, best.X, best.Y, best.Z);
        if (bestD < 1e18f) coop::teleport_client::OrderToPose(session, 1, stand, ue_wrap::FRotator{});
    }
    void* const rod = one ? coop::hand_item::LocalHandActor() : coop::hand_item::MirrorActorForSlot(1);
    auto handCall = [&](const wchar_t* fn) {
        ue_wrap::ParamFrame f(rod ? R::FindDispatchFunctionCached(R::ClassOf(rod), fn) : nullptr);
        if (!f.valid()) return false;
        f.Set<void*>(L"player", me);
        return ue_wrap::Call(rod, f);
    };
    if (one) {
        static uint64_t kAt[] = {66000u, 70000u, ~0ull, ~0ull, ~0ull, ~0ull, ~0ull};
        static size_t s_next = 0;
        static ue_wrap::FVector s_from{};
        ue_wrap::FVector now{};
        E::TryGetActorLocation(me, now);
        if (s_next == 2 && kAt[2] == ~0ull) {
            if (s_from.X == 0.f && s_from.Y == 0.f) s_from = now;
            const float dx = now.X - s_from.X, dy = now.Y - s_from.Y;
            if (dx * dx + dy * dy > 1000.f * 1000.f) {
                kAt[2] = t + 2000u;
                kAt[3] = t + 6000u;
                kAt[4] = t + 8000u;
                kAt[5] = t + 32000u;   // the reel-in: 30 s after the cast at the latest, before the water drowns slot 1
            }
        }
        // A catch on this player's own line brings the reel-in to 3 s on; the give-back follows the reel-in by 3 s.
        if (s_next == 5 && kAt[5] != ~0ull) {
            void* const own = coop::hand_item::LocalHandActor();
            void* const ownLine = own ? FishObj(own, L"string") : nullptr;
            if (ownLine && FishObj(ownLine, L"catched") && t + 3000u < kAt[5]) kAt[5] = t + 3000u;
        }
        if (s_next == 6 && kAt[6] == ~0ull) kAt[6] = t + 3000u;
        if (s_bait.X == 0.f && s_bait.Y == 0.f)
            if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
                ue_wrap::FVector at{};
                if (E::TryGetActorLocation(hp->GetActor(), at)) s_bait = {at.X + 300.f, at.Y, at.Z + 30.f};
            }
        void* const bait = WireNearest(L"prop_fishbait_shroom_1_C", s_bait);
        while (s_next < std::size(kAt) && t >= kAt[s_next]) {
            const size_t k = s_next++;
            bool ok = false;
            const char* what = "";
            ue_wrap::FVector eye{}, ba{};
            if (k == 0) {
                what = "the rod into the hand";
                ok = coop::dev::drill_hand::TakeIntoHandNow(L"fishingRod", L"prop_fishingRod_C");
            } else if (k == 1) {
                what = "the rod's right use on the bait (its load)";
                if (bait && E::TryGetActorLocation(bait, ba) && E::ReadMainPlayerCameraLocation(me, eye))
                    E::SetControlRotation(E::GetController(me), coop::director::LookAt(eye, ba));
                void* const mesh = FishObj(bait, L"StaticMesh");
                ok = bait && mesh && ue_wrap::hit_result::WriteField(me, L"hitresult", bait, mesh, ba) && handCall(L"playerHandUse_RMB");
            } else if (k == 2) {
                what = "the rod's left use (the cast)";
                E::SetControlRotation(E::GetController(me), ue_wrap::FRotator{20.f, 0.f, 0.f});
                ok = handCall(L"playerHandUse_LMB");
            } else if (k == 3 || k == 4) {
                what = "the line 25 shorter";
                ok = handCall(L"Down");
            } else {
                what = k == 5 ? "the rod's right use (the reel-in)" : "the rod's right use (the bait given back)";
                ok = handCall(L"playerHandUse_RMB");
            }
            UE_LOGI("[FISH] slot 1: %s (ok=%d)", what, ok ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 150000u || t < s_report) return;
    s_report = t + 3000u;
    const bool isRod = rod && R::IsLive(rod) && R::NameEquals(R::NameOf(R::ClassOf(rod)), L"prop_fishingRod_C");
    void* const line = isRod ? FishObj(rod, L"string") : nullptr;
    void* const buoy = line ? FishObj(line, L"buoycomp") : nullptr;
    void* const fish = line ? FishObj(line, L"catched") : nullptr;
    ue_wrap::FVector bp{}, holder{};
    if (buoy) E::TryGetComponentLocation(buoy, bp);
    coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(1);
    void* const holderBody = one ? me : (hp && hp->valid() ? hp->GetActor() : nullptr);
    E::TryGetActorLocation(holderBody, holder);
    std::wstring row;
    if (isRod) {
        const int32_t bo = R::FindPropertyOffset(R::ClassOf(rod), L"bait");
        if (bo >= 0) row = R::ToString(*reinterpret_cast<R::FName*>(static_cast<char*>(rod) + bo));
    }
    const coop::element::ElementId fe = fish ? coop::element::Registry::Get().EidForActor(fish) : coop::element::kInvalidId;
    const std::wstring fishCls = fish ? R::ToString(R::NameOf(R::ClassOf(fish))) : std::wstring(L"-");
    ue_wrap::FVector rodAt{}, endAt{}, lineAt{}, hookAt{};
    if (isRod) E::TryGetActorLocation(rod, rodAt);
    if (void* const end = isRod ? FishObj(rod, L"end") : nullptr) E::TryGetComponentLocation(end, endAt);
    if (line) E::TryGetActorLocation(line, lineAt);
    if (void* const hook = line ? FishObj(line, L"hookcomp") : nullptr) E::TryGetComponentLocation(hook, hookAt);
    UE_LOGI("[FISH] %s places: holder (%.0f,%.0f,%.0f) rod (%.0f,%.0f,%.0f) tip (%.0f,%.0f,%.0f) line (%.0f,%.0f,%.0f) hook (%.0f,%.0f,%.0f)",
            host ? "host" : one ? "slot 1" : "client", holder.X, holder.Y, holder.Z, rodAt.X, rodAt.Y, rodAt.Z, endAt.X, endAt.Y,
            endAt.Z, lineAt.X, lineAt.Y, lineAt.Z, hookAt.X, hookAt.Y, hookAt.Z);
    UE_LOGI("[FISH] %s t=%llu: rod %d bait '%ls' luck %.2f | line %d length %.0f float (%.0f,%.0f,%.0f) | catch %ls eid %u | "
            "baits near slot 1: %d",
            host ? "host" : one ? "slot 1" : "client", static_cast<unsigned long long>(t / 1000u), isRod ? 1 : 0, row.c_str(),
            static_cast<double>(FishFl(rod, L"luck")), line ? 1 : 0, static_cast<double>(FishFl(rod, L"length")), bp.X, bp.Y,
            bp.Z, fishCls.c_str(), fe == coop::element::kInvalidId ? 0u : static_cast<unsigned>(fe), ToolsNear(L"fishbait", holder));
    if (host && t >= 140000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=poo: a poo's splats. HOST 60 s: a poo dropped from 1.5 m 3 m before it (its impact's splat) and
// a second laid on the floor 1 m to its side, slot 1 sent 1.2 m before the second. Slot 1, 72 s: its own step on the
// second (the poo's steppedOn, its player and a hit on the poo). Every peer, each 3 s from 62 s (`[POO]`): the poo splats
// near the two poos.
bool PooMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "poo";
    return v;
}
void PooStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 300.f, at.Y, at.Z};
        s_have = true;
        const bool a = SpawnStamped(L"prop_poo_C", ue_wrap::FVector{s_base.X, s_base.Y, s_base.Z + 150.f}) != nullptr;
        const bool b = SpawnStamped(L"prop_poo_C", ue_wrap::FVector{s_base.X, s_base.Y + 100.f, s_base.Z - 60.f}) != nullptr;
        UE_LOGI("[POO] host: dropped a poo and laid another (ok=%d%d)", a ? 1 : 0, b ? 1 : 0);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_base.X - 120.f, s_base.Y + 100.f, at.Z + 20.f},
                                           ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 300.f, at.Y, at.Z};
                s_have = WireNearest(L"prop_poo_C", ue_wrap::FVector{s_base.X, s_base.Y + 100.f, s_base.Z - 60.f}) != nullptr;
            }
        }
    if (!s_have) return;
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1 && s_step == 0 && t >= 72000u) {
        s_step = 1;
        const ue_wrap::FVector laid{s_base.X, s_base.Y + 100.f, s_base.Z - 60.f};
        void* const poo = WireNearest(L"prop_poo_C", laid);
        ue_wrap::FVector pa{};
        const int32_t mo = poo ? R::FindPropertyOffset(R::ClassOf(poo), L"StaticMesh") : -1;
        void* const mesh = mo >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(poo) + mo) : nullptr;
        ue_wrap::ParamFrame f(poo ? R::FindDispatchFunctionCached(R::ClassOf(poo), L"steppedOn") : nullptr);
        const bool ok = poo && mesh && E::TryGetActorLocation(poo, pa) && f.valid() && f.Set<void*>(L"player", me) &&
                        ue_wrap::hit_result::Write(f, L"hit", poo, mesh, pa) && ue_wrap::Call(poo, f);
        UE_LOGI("[POO] slot 1: its step on the laid poo at (%.0f,%.0f,%.0f) (ok=%d)", pa.X, pa.Y, pa.Z, ok ? 1 : 0);
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 110000u || t < s_report) return;
    s_report = t + 3000u;
    const ue_wrap::FVector mid{s_base.X, s_base.Y + 50.f, s_base.Z};
    UE_LOGI("[POO] %s t=%llu: poo splats near the poos %d, poos %d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), ToolsNear(L"grime_poo", mid), ToolsNear(L"prop_poo", mid));
    if (host && t >= 100000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=usedon: a client's held item used on a world prop that turns it into another. HOST 60 s: a baking tray,
// a bread mold and a meatball 3 m before it, 80 cm apart across its view, and slot 1 sent 1.5 m before them. Slot 1, its item
// into its hand and its use on each target through the target's own playerUsedOn: 66 s and 68 s cookie dough on the tray,
// 74 s and 76 s a dough ball on the mold, 82 s and 84 s fries on the meatball. HOST 60 s also: a water bucket (filled to 40
// at 62 s) and a scuba mask, whose tank it takes off at 62 s. Slot 1: 90 s and 92 s flour on the bucket (its look-at set to
// it), 98 s and 100 s a scuba tank on the mask (its look trace on it). Every peer, each 3 s from 62 s (`[USEDON]`): at each
// place, the target and what it turns into; the bucket's water, the dough balls by it, the mask's fuel and the tanks by it.
// HOST 60 s also a torch holder and a camcorder tripod; slot 1: 106 s and 108 s a torch in the holder, 114 s and 116 s a
// camcorder on the tripod, 122 s the tripod turned (angles 20, 0, 30, its setAngle). Each peer reports the torches and
// camcorders by them and the tripod's angles.
bool UsedOnMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "usedon";
    return v;
}
void UsedOnStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    auto spot = [&](int k) { return ue_wrap::FVector{s_base.X, s_base.Y + 80.f * static_cast<float>(k - 1), s_base.Z + 30.f}; };
    const wchar_t* const kTarget[3] = {L"prop_bakingtray_C", L"prop_breadmold_C", L"prop_meatball_C"};
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 300.f, at.Y, at.Z};
        s_have = true;
        int ok = 0;
        for (int k = 0; k < 3; ++k) ok = ok * 10 + (SpawnStamped(kTarget[k], spot(k)) ? 1 : 0);
        ok = ok * 10 + (SpawnStamped(L"prop_bucket_C", spot(3)) ? 1 : 0);
        ok = ok * 10 + (SpawnStamped(L"prop_equipment_scuba_C", spot(4)) ? 1 : 0);
        ok = ok * 10 + (SpawnStamped(L"prop_torchHolder_C", spot(5)) ? 1 : 0);
        ok = ok * 10 + (SpawnStamped(L"prop_vidcamTripod_C", spot(-1)) ? 1 : 0);
        UE_LOGI("[USEDON] host: laid the tray, the mold, the meatball, the bucket, the mask, the holder and the tripod (ok=%07d)", ok);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 150.f, at.Y, at.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 300.f, at.Y, at.Z};
                s_have = WireNearest(kTarget[2], spot(2)) != nullptr;
            }
        }
    if (!s_have) return;
    auto fuelOf = [](void* o) {
        const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), L"fuel") : -1;
        return off >= 0 ? *reinterpret_cast<float*>(static_cast<char*>(o) + off) : -9.f;
    };
    if (host && s_step == 1 && t >= 62000u) {
        s_step = 2;
        void* const bucket = WireNearest(L"prop_bucket_C", spot(3));
        ue_wrap::bucket::Plain bp;
        const bool filled = bucket && ue_wrap::bucket::ReadPlain(bucket, bp) &&
                            ue_wrap::bucket::WritePlain(bucket, 40.f, bp.soap, bp.alcoholP, bp.alcohol, bp.alcReady);
        if (filled) coop::bucket_sync::MarkDirty(bucket);
        void* const mask = WireNearest(L"prop_equipment_scuba_C", spot(4));
        ue_wrap::ParamFrame f(mask ? R::FindDispatchFunctionCached(R::ClassOf(mask), L"actionOptionIndex") : nullptr);
        const bool off = f.valid() && f.Set<void*>(L"player", me) && f.Set<uint8_t>(L"action", 4) && ue_wrap::Call(mask, f);
        UE_LOGI("[USEDON] host: the bucket filled to 40 (ok=%d), the mask's tank taken off (ok=%d, fuel now %.1f)", filled ? 1 : 0,
                off ? 1 : 0, static_cast<double>(fuelOf(mask)));
    }
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static const uint64_t kAt[] = {66000u, 68000u, 74000u, 76000u, 82000u, 84000u, 90000u, 92000u, 98000u, 100000u,
                                       106000u, 108000u, 114000u, 116000u, 122000u};
        static size_t s_next = 0;
        while (s_next < std::size(kAt) && t >= kAt[s_next]) {
            const size_t k = s_next++;
            if (k >= 10) {
                bool ok = false;
                if (k == 14) {   // the tripod turned as its ActionName turns it: the angles, then its own setAngle
                    void* const tri = WireNearest(L"prop_vidcamTripod_C", spot(-1));
                    const int32_t xo = tri ? R::FindPropertyOffset(R::ClassOf(tri), L"angle_x") : -1;
                    const int32_t zo = tri ? R::FindPropertyOffset(R::ClassOf(tri), L"angle_z") : -1;
                    if (xo >= 0 && zo >= 0) {
                        *reinterpret_cast<int32_t*>(static_cast<char*>(tri) + xo) = 20;
                        *reinterpret_cast<int32_t*>(static_cast<char*>(tri) + zo) = 30;
                        ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(tri), L"setAngle"));
                        ok = f.valid() && ue_wrap::Call(tri, f);
                    }
                    UE_LOGI("[USEDON] slot 1: the tripod turned to 20, 0, 30 (ok=%d)", ok ? 1 : 0);
                    continue;
                }
                const bool torch = k < 12;
                if (k % 2 == 0) {
                    ok = torch ? coop::dev::drill_hand::TakeIntoHandNow(L"torch", L"prop_torch_C")
                               : coop::dev::drill_hand::TakeIntoHandNow(L"vidcam", L"prop_vidcam_C");
                    UE_LOGI("[USEDON] slot 1: %s into the hand (ok=%d)", torch ? "a torch" : "a camcorder", ok ? 1 : 0);
                    continue;
                }
                void* const o = torch ? WireNearest(L"prop_torchHolder_C", spot(5)) : WireNearest(L"prop_vidcamTripod_C", spot(-1));
                std::wstring name;
                void* held = nullptr;
                ue_wrap::FVector at{};
                if (o && E::TryGetActorLocation(o, at) && ue_wrap::miner::ReadHold(me, name, held) && held)
                    ok = ue_wrap::prop_use::CallPlayerUsedOn(o, me, nullptr, at, nullptr, held,
                                                             ue_wrap::fname_utils::StringToFName(name));
                UE_LOGI("[USEDON] slot 1: %s used on the %s (ok=%d)", torch ? "the torch" : "the camcorder",
                        torch ? "holder" : "tripod", ok ? 1 : 0);
                continue;
            }
            if (k >= 6) {
                const bool flour = k < 8;
                bool ok = false;
                if (k % 2 == 0) {
                    ok = flour ? coop::dev::drill_hand::TakeIntoHandNow(L"flour", L"prop_flour_C")
                               : coop::dev::drill_hand::TakeIntoHandNow(L"scuba_t", L"prop_scubaTank_C");
                    UE_LOGI("[USEDON] slot 1: %s into the hand (ok=%d)", flour ? "flour" : "a scuba tank", ok ? 1 : 0);
                    continue;
                }
                void* const o = flour ? WireNearest(L"prop_bucket_C", spot(3)) : WireNearest(L"prop_equipment_scuba_C", spot(4));
                void* const item = coop::hand_item::LocalHandActor();
                ue_wrap::FVector at{};
                if (o && item && E::TryGetActorLocation(o, at)) {
                    if (flour) {
                        const int32_t la = R::FindPropertyOffset(R::ClassOf(me), L"lookAtActor");
                        if (la >= 0) *reinterpret_cast<void**>(static_cast<char*>(me) + la) = o;
                    } else {
                        const int32_t mo = R::FindPropertyOffset(R::ClassOf(o), L"StaticMesh");
                        void* const mesh = mo >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(o) + mo) : nullptr;
                        ue_wrap::hit_result::WriteField(me, L"hitresult", o, mesh, at);
                    }
                    ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(item), L"playerHandUse_LMB"));
                    ok = f.valid() && f.Set<void*>(L"player", me) && ue_wrap::Call(item, f);
                }
                UE_LOGI("[USEDON] slot 1: %s used on the %s (ok=%d)", flour ? "flour" : "the tank", flour ? "bucket" : "mask",
                        ok ? 1 : 0);
                continue;
            }
            const int target = static_cast<int>(k / 2);
            bool ok = false;
            if (k % 2 == 0) {
                static const wchar_t* const kItem[3][2] = {{L"cookiedough", L"prop_cookingFood_cookiedough_C"},
                                                          {L"doughball", L"prop_doughball_C"},
                                                          {L"french_sl", L"prop_food_C"}};
                ok = coop::dev::drill_hand::TakeIntoHandNow(kItem[target][0], kItem[target][1]);
                UE_LOGI("[USEDON] slot 1: %ls into the hand (ok=%d)", kItem[target][0], ok ? 1 : 0);
                continue;
            }
            void* const o = WireNearest(kTarget[target], spot(target));
            std::wstring name;
            void* held = nullptr;
            ue_wrap::FVector at{};
            if (o && E::TryGetActorLocation(o, at) && ue_wrap::miner::ReadHold(me, name, held) && held)
                ok = ue_wrap::prop_use::CallPlayerUsedOn(o, me, nullptr, at, nullptr, held,
                                                         ue_wrap::fname_utils::StringToFName(name));
            UE_LOGI("[USEDON] slot 1: its %ls used on the %ls (ok=%d)", name.c_str(), kTarget[target], ok ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 145000u || t < s_report) return;
    s_report = t + 3000u;
    void* const bucket = WireNearest(L"prop_bucket_C", spot(3));
    ue_wrap::bucket::Plain bp;
    const float water = bucket && ue_wrap::bucket::ReadPlain(bucket, bp) ? bp.height : -1.f;
    UE_LOGI("[USEDON] %s t=%llu: trays %d cookie trays %d | molds %d filled molds %d | meatballs %d foods %d | bucket water %.1f "
            "dough balls %d | mask fuel %.1f tanks %d",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), ToolsNear(L"prop_bakingtray_C", spot(0)),
            ToolsNear(L"cookietray", spot(0)), ToolsNear(L"prop_breadmold_C", spot(1)), ToolsNear(L"cfood_breadmold", spot(1)),
            ToolsNear(L"prop_meatball_C", spot(2)), ToolsNear(L"prop_food_C", spot(2)), static_cast<double>(water),
            ToolsNear(L"doughball", spot(3)), static_cast<double>(fuelOf(WireNearest(L"prop_equipment_scuba_C", spot(4)))),
            ToolsNear(L"scubaTank", spot(4)));
    void* const tri = WireNearest(L"prop_vidcamTripod_C", spot(-1));
    auto angle = [&](const wchar_t* f) {
        const int32_t off = tri ? R::FindPropertyOffset(R::ClassOf(tri), f) : -1;
        return off >= 0 ? *reinterpret_cast<int32_t*>(static_cast<char*>(tri) + off) : -999;
    };
    UE_LOGI("[USEDON] %s t=%llu: torches by the holder %d | camcorders by the tripod %d, its angles %d %d %d",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), ToolsNear(L"prop_torch_C", spot(5)),
            ToolsNear(L"prop_vidcam_C", spot(-1)), angle(L"angle_x"), angle(L"angle_y"), angle(L"angle_z"));
    if (host && t >= 135000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=hostact: a client's action 4 on props that make props and keep state. HOST 60 s: a bandage bag, a
// scuba mask (a tank of 50 put in it at 63 s), a toilet roll and a brick stack 3 m before it, 80 cm apart, and slot 1 sent 1.5 m before them.
// Slot 1, the props' own actionOptionIndex(4): 70 s the bag, 74 s the mask, 78 s and 80 s the roll, 84 s and 86 s the stack.
// Every peer, each 3 s from 62 s (`[HOSTACT]`): the bags and everything bandage by the first place, the mask's fuel and the
// tanks by it, the roll's sheets and the paper sheets by it, the stack's bricks.
bool HostActMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "hostact";
    return v;
}
void HostActStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    auto spot = [&](int k) { return ue_wrap::FVector{s_base.X, s_base.Y + 80.f * static_cast<float>(k - 1), s_base.Z + 30.f}; };
    const wchar_t* const kTarget[4] = {L"prop_bandageBag_C", L"prop_equipment_scuba_C", L"prop_toiletPaperRoll_C",
                                       L"prop_container_brickstack_C"};
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 300.f, at.Y, at.Z};
        s_have = true;
        int ok = 0;
        for (int k = 0; k < 4; ++k) ok = ok * 10 + (SpawnStamped(kTarget[k], spot(k)) ? 1 : 0);
        UE_LOGI("[HOSTACT] host: laid the bag, the mask, the roll and the stack (ok=%04d)", ok);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 150.f, at.Y, at.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 300.f, at.Y, at.Z};
                s_have = WireNearest(kTarget[3], spot(3)) != nullptr;
            }
        }
    if (!s_have) return;
    if (host && s_step == 1 && t >= 63000u) {   // after the sweep's first look, so the tank goes out as a change
        s_step = 2;
        if (void* const mask = WireNearest(kTarget[1], spot(1))) {   // a tank in the mask, for slot 1 to take off
            const int32_t fo = R::FindPropertyOffset(R::ClassOf(mask), L"fuel");
            if (fo >= 0) *reinterpret_cast<float*>(static_cast<char*>(mask) + fo) = 50.f;
            ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(mask), L"init"));
            if (f.valid()) ue_wrap::Call(mask, f);
        }
    }
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static const uint64_t kAt[] = {70000u, 74000u, 78000u, 80000u, 84000u, 86000u};
        static const int kWhich[] = {0, 1, 2, 2, 3, 3};
        static size_t s_next = 0;
        while (s_next < std::size(kAt) && t >= kAt[s_next]) {
            const int k = kWhich[s_next++];
            void* const o = WireNearest(kTarget[k], spot(k));
            const bool ok = o && ue_wrap::prop_use::CallActionOptionIndex(o, me, nullptr, {}, 4, nullptr);
            UE_LOGI("[HOSTACT] slot 1: action 4 on the %ls (ok=%d)", kTarget[k], ok ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 120000u || t < s_report) return;
    s_report = t + 3000u;
    auto num = [](void* o, const wchar_t* f) -> double {
        const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), f) : -1;
        if (off < 0) return -999.0;
        return std::wstring(f) == L"fuel" ? static_cast<double>(*reinterpret_cast<float*>(static_cast<char*>(o) + off))
                                          : static_cast<double>(*reinterpret_cast<int32_t*>(static_cast<char*>(o) + off));
    };
    UE_LOGI("[HOSTACT] %s t=%llu: bags %d bandage things %d | mask fuel %.1f tanks %d | roll sheets %.0f paper sheets %d | "
            "stack bricks %.0f stacks %d",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), ToolsNear(L"bandageBag", spot(0)),
            ToolsNear(L"andage", spot(0)), num(WireNearest(kTarget[1], spot(1)), L"fuel"), ToolsNear(L"scubaTank", spot(1)),
            num(WireNearest(kTarget[2], spot(2)), L"sheets"), ToolsNear(L"papersheet", spot(2)),
            num(WireNearest(kTarget[3], spot(3)), L"bricks"), ToolsNear(L"brickstack", spot(3)));
    if (host && t >= 110000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=leftover: a client's eaten banana and food box leave their leftovers on the host. HOST 60 s: a banana
// and a food box 3 m before it, 80 cm apart, and slot 1 sent 1.5 m before them. Slot 1, each food's own eaten (the last
// bite's call): 70 s the banana, 74 s the food box; 80 s a banana into its hand, 82 s that banana's eaten. Every peer, each
// 3 s from 62 s (`[LEFTOVER]`): the bananas and husks by the first place, the food boxes and empty boxes by the second, and
// the husks by slot 1.
bool LeftoverMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "leftover";
    return v;
}
int NamedNear(const wchar_t* row, const ue_wrap::FVector& at) {
    int n = 0;
    for (void* o : R::FindObjectsByClass(L"prop_C")) {
        ue_wrap::FVector q{};
        const int32_t off = o && R::IsLive(o) ? R::FindPropertyOffset(R::ClassOf(o), L"name") : -1;
        if (off < 0 || !E::TryGetActorLocation(o, q)) continue;
        if ((q.X - at.X) * (q.X - at.X) + (q.Y - at.Y) * (q.Y - at.Y) > 600.f * 600.f) continue;
        if (R::ToString(*reinterpret_cast<R::FName*>(static_cast<char*>(o) + off)) == row) ++n;
    }
    return n;
}
void LeftoverStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    auto spot = [&](int k) { return ue_wrap::FVector{s_base.X, s_base.Y + 80.f * static_cast<float>(k - 1), s_base.Z + 30.f}; };
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 300.f, at.Y, at.Z};
        s_have = true;
        const bool a = SpawnStamped(L"prop_food_banana_C", spot(0)) != nullptr;
        const bool b = SpawnStamped(L"prop_foodBox_C", spot(1)) != nullptr;
        UE_LOGI("[LEFTOVER] host: laid a banana and a food box (ok=%d%d)", a ? 1 : 0, b ? 1 : 0);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 150.f, at.Y, at.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 300.f, at.Y, at.Z};
                s_have = WireNearest(L"prop_foodBox_C", spot(1)) != nullptr;
            }
        }
    if (!s_have) return;
    auto eaten = [&](void* food) {
        ue_wrap::ParamFrame f(food ? R::FindDispatchFunctionCached(R::ClassOf(food), L"eaten") : nullptr);
        return f.valid() && f.Set<void*>(L"player", me) && ue_wrap::Call(food, f);
    };
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        if (s_did == 0 && t >= 70000u) {
            s_did = 1;
            UE_LOGI("[LEFTOVER] slot 1: the banana's eaten (ok=%d)", eaten(WireNearest(L"prop_food_banana_C", spot(0))) ? 1 : 0);
        }
        if (s_did == 1 && t >= 74000u) {
            s_did = 2;
            UE_LOGI("[LEFTOVER] slot 1: the food box's eaten (ok=%d)", eaten(WireNearest(L"prop_foodBox_C", spot(1))) ? 1 : 0);
        }
        if (s_did == 2 && t >= 80000u) {
            s_did = 3;
            UE_LOGI("[LEFTOVER] slot 1: a banana into its hand (ok=%d)",
                    coop::dev::drill_hand::TakeIntoHandNow(L"banana", L"prop_food_banana_C") ? 1 : 0);
        }
        if (s_did == 3 && t >= 82000u) {
            s_did = 4;
            UE_LOGI("[LEFTOVER] slot 1: its hand's banana's eaten (ok=%d)", eaten(coop::hand_item::LocalHandActor()) ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 110000u || t < s_report) return;
    s_report = t + 3000u;
    coop::RemotePlayer* const one = coop::players::Registry::Get().Puppet(1);
    void* const oneBody = !host && coop::players::Registry::Get().LocalPeerId() == 1 ? me : (one && one->valid() ? one->GetActor() : nullptr);
    ue_wrap::FVector ob{};
    E::TryGetActorLocation(oneBody, ob);
    UE_LOGI("[LEFTOVER] %s t=%llu: bananas %d husks %d | food boxes %d empty boxes %d | husks by slot 1 %d",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), ToolsNear(L"prop_food_banana_C", spot(0)),
            ToolsNear(L"bananaHusk", spot(0)), ToolsNear(L"prop_foodBox_C", spot(1)), NamedNear(L"g_foodbox", spot(1)),
            ToolsNear(L"bananaHusk", ob));
    if (host && t >= 100000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=compost: a compost bucket's level and harvest. HOST 60 s: a compost bucket 3 m before it and slot 1
// sent 1.5 m before it; 63 s its level to 5 (its upd). Slot 1: 70 s scrap paper into its hand, 72 s its use on the bucket (the
// harvest, asked of the host). Every peer, each 3 s from 62 s (`[COMPOST]`): the bucket's level and the fertilizer by slot 1.
bool CompostMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "compost";
    return v;
}
void CompostStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    const ue_wrap::FVector place{s_base.X, s_base.Y, s_base.Z + 30.f};
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 300.f, at.Y, at.Z};
        s_have = true;
        UE_LOGI("[COMPOST] host: laid a compost bucket (ok=%d)",
                SpawnStamped(L"prop_compostBucket_C", ue_wrap::FVector{s_base.X, s_base.Y, s_base.Z + 30.f}) ? 1 : 0);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 150.f, at.Y, at.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 300.f, at.Y, at.Z};
                s_have = WireNearest(L"prop_compostBucket_C", ue_wrap::FVector{s_base.X, s_base.Y, s_base.Z + 30.f}) != nullptr;
            }
        }
    if (!s_have) return;
    void* const bucket = WireNearest(L"prop_compostBucket_C", place);
    const int32_t lo = bucket ? R::FindPropertyOffset(R::ClassOf(bucket), L"level") : -1;
    if (host && s_step == 1 && t >= 63000u && lo >= 0) {
        s_step = 2;
        *reinterpret_cast<int32_t*>(static_cast<char*>(bucket) + lo) = 5;
        ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(bucket), L"upd"));
        UE_LOGI("[COMPOST] host: the bucket's level to 5 (upd ran=%d)", f.valid() && ue_wrap::Call(bucket, f) ? 1 : 0);
    }
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        if (s_did == 0 && t >= 70000u) {
            s_did = 1;
            UE_LOGI("[COMPOST] slot 1: scrap paper into its hand (ok=%d)",
                    coop::dev::drill_hand::TakeIntoHandNow(L"scrap_paper", L"prop_C") ? 1 : 0);
        }
        if (s_did == 1 && t >= 72000u) {
            s_did = 2;
            std::wstring name;
            void* held = nullptr;
            ue_wrap::FVector at{};
            const bool ok = bucket && E::TryGetActorLocation(bucket, at) && ue_wrap::miner::ReadHold(me, name, held) && held &&
                            ue_wrap::prop_use::CallPlayerUsedOn(bucket, me, nullptr, at, nullptr, held,
                                                                ue_wrap::fname_utils::StringToFName(name));
            UE_LOGI("[COMPOST] slot 1: its %ls used on the bucket (ok=%d)", name.c_str(), ok ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 100000u || t < s_report) return;
    s_report = t + 3000u;
    coop::RemotePlayer* const one = coop::players::Registry::Get().Puppet(1);
    void* const oneBody = !host && coop::players::Registry::Get().LocalPeerId() == 1 ? me : (one && one->valid() ? one->GetActor() : nullptr);
    ue_wrap::FVector ob{};
    E::TryGetActorLocation(oneBody, ob);
    UE_LOGI("[COMPOST] %s t=%llu: level %d | fertilizer by slot 1 %d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), lo >= 0 ? *reinterpret_cast<int32_t*>(static_cast<char*>(bucket) + lo) : -1,
            ToolsNear(L"fertilizer", ob));
    if (host && t >= 92000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=groupa: a TV spawner, a pencil's paper and a candle. HOST 60 s: a TV spawner 3 m before it and slot 1
// sent 1.5 m before it. Slot 1: 66 s a drawable paper born on its own copy 1 m aside (as a pencil's use on a sheet makes
// it), 68 s a candle standing 1 m to the other side (as a held candle's put leaves it), 80 s the candle's use (taken back
// into the hand). Every peer, each 3 s from 62 s (`[GROUPA]`): the TVs, spawners, drawable papers and candles there.
bool GroupAMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "groupa";
    return v;
}
int GroupACount(const wchar_t* cls, const ue_wrap::FVector& at) {
    int n = 0;
    for (void* o : R::FindObjectsByClass(cls)) {
        ue_wrap::FVector q{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
        if ((q.X - at.X) * (q.X - at.X) + (q.Y - at.Y) * (q.Y - at.Y) < 800.f * 800.f) ++n;
    }
    return n;
}
void* GroupAPlain(const wchar_t* name, const ue_wrap::FVector& at) {
    const CR::Resolved r = CR::ResolveClass(name, CR::AnyFamily(), CR::Load::Immediate);
    if (r.state != CR::ClassState::Found || !r.cls) return nullptr;
    void* const a = E::BeginDeferredSpawn(r.cls, at, ue_wrap::FRotator{});
    return a && E::FinishDeferredSpawn(a, at, ue_wrap::FRotator{}) ? a : nullptr;
}
void GroupAStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 300.f, at.Y, at.Z};
        s_have = true;
        UE_LOGI("[GROUPA] host: laid a TV spawner (ok=%d)",
                SpawnStamped(L"prop_tvSpawner_C", ue_wrap::FVector{s_base.X, s_base.Y, s_base.Z + 30.f}) ? 1 : 0);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 150.f, at.Y, at.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (t >= 62000u && E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 300.f, at.Y, at.Z};
                s_have = true;
            }
        }
    if (!s_have) return;
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        if (s_did == 0 && t >= 66000u) {
            s_did = 1;
            UE_LOGI("[GROUPA] slot 1: a drawable paper born here (ok=%d)",
                    GroupAPlain(L"prop_paper_drawable_C", ue_wrap::FVector{s_base.X, s_base.Y + 100.f, s_base.Z + 30.f}) ? 1 : 0);
        }
        if (s_did == 1 && t >= 68000u) {
            s_did = 2;
            UE_LOGI("[GROUPA] slot 1: a candle put down (ok=%d)",
                    GroupAPlain(L"candle_C", ue_wrap::FVector{s_base.X, s_base.Y - 100.f, s_base.Z + 5.f}) ? 1 : 0);
        }
        if (s_did == 2 && t >= 80000u) {
            s_did = 3;
            void* const c = WireNearest(L"candle_C", ue_wrap::FVector{s_base.X, s_base.Y - 100.f, s_base.Z});
            UE_LOGI("[GROUPA] slot 1: the candle's use (ok=%d)",
                    c && ue_wrap::prop_use::CallActionOptionIndex(c, me, nullptr, {}, 4, nullptr) ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 100000u || t < s_report) return;
    s_report = t + 3000u;
    UE_LOGI("[GROUPA] %s t=%llu: tv %d | spawner %d | drawable paper %d | candle %d | candle item %d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u),
            GroupACount(L"prop_tv2_floor_C", s_base) + GroupACount(L"prop_tv2_floor1_C", s_base),
            GroupACount(L"prop_tvSpawner_C", s_base), GroupACount(L"prop_paper_drawable_C", s_base),
            GroupACount(L"candle_C", s_base), GroupACount(L"prop_candle_C", s_base));
    if (host && t >= 92000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=groupb: a flag's picture and a spawn-menu witch broom. HOST 60 s: a flag 3 m before it and slot 1
// sent 1.5 m before it. Slot 1: 68 s the flag's first picture picked (its apply, as the picker calls it), 72 s a witch broom
// made on its own copy 4 m aside and asked of the host as its spawn menu's is (every peer's gamemode set to Halloween,
// outside which the broom ends itself). Every peer, each 3 s from 62 s
// (`[GROUPB]`): the flag's picture name, and the brooms and ATVs there.
bool GroupBMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "groupb";
    return v;
}
void GroupBStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 300.f, at.Y, at.Z};
        s_have = true;
        UE_LOGI("[GROUPB] host: laid a flag (ok=%d)",
                SpawnStamped(L"prop_flag_C", ue_wrap::FVector{s_base.X, s_base.Y, s_base.Z + 30.f}) ? 1 : 0);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 150.f, at.Y, at.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (t >= 62000u && E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 300.f, at.Y, at.Z};
                s_have = true;
            }
        }
    if (!s_have) return;
    void* const flag = WireNearest(L"prop_flag_C", s_base);
    // The broom's begin play ends it, with a refund, outside Halloween: every peer's gamemode is told it is Halloween.
    static bool s_halloween = false;
    if (!s_halloween && flag) {
        static R::InstanceOffset s_gm(L"gamemode");
        const int32_t go = s_gm.Of(flag);
        void* const gm = go >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(flag) + go) : nullptr;
        int32_t off = -1;
        uint8_t mask = 0;
        if (gm && R::IsLive(gm) && R::FindBoolProperty(R::ClassOf(gm), L"isHalloween", off, mask) && off >= 0) {
            static_cast<uint8_t*>(gm)[off] |= mask;
            s_halloween = true;
            UE_LOGI("[GROUPB] %s: the gamemode's isHalloween set", host ? "host" : "client");
        }
    }
    // And outside story mode (the game instance's `gamemode` 0): every peer's is 1 from 70 s to 80 s (the host's,
    // whose clock runs ahead, to 90 s) alone, then put back.
    static int s_mode = 0;   // 0 untouched, 1 set, 2 put back
    static uint8_t s_was = 0;
    if (s_mode < 2 && t >= 70000u) {
        void* const gi = ue_wrap::world_singleton::GameInstance();
        const int32_t mo = gi ? R::FindPropertyOffset(R::ClassOf(gi), L"gamemode") : -1;
        uint8_t* const mode = mo >= 0 ? static_cast<uint8_t*>(gi) + mo : nullptr;
        if (mode && s_mode == 0) {
            s_was = *mode;
            *mode = 1;
            s_mode = 1;
            UE_LOGI("[GROUPB] %s: the game instance's mode %u -> 1 for the broom", host ? "host" : "client", s_was);
        } else if (mode && s_mode == 1 && t >= (host ? 90000u : 80000u)) {
            *mode = s_was;
            s_mode = 2;
            UE_LOGI("[GROUPB] %s: the game instance's mode put back to %u", host ? "host" : "client", s_was);
        }
    }
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        if (s_did == 0 && t >= 68000u) {
            s_did = 1;
            // The gamemode's flag list is the player's own pictures (iscustom), which the rig has none of: a name is handed
            // to the apply as the picker hands one.
            std::wstring picked;
            bool ok = flag && PicPick(flag, L"filenames_flags", L"flags", 0, picked);
            if (flag && !ok) {
                picked = L"drill_flag";
                ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(flag), L"intComs_texturePickerApply"));
                if (f.valid()) {
                    f.Set<int32_t>(L"index", 0);
                    f.Set<R::FName>(L"pickedfilename", ue_wrap::fname_utils::StringToFName(picked));
                    ok = ue_wrap::Call(flag, f);
                }
            }
            UE_LOGI("[GROUPB] slot 1: the flag's picture '%ls' picked (ok=%d)", picked.c_str(), ok ? 1 : 0);
        }
        if (s_did == 1 && t >= 72000u) {
            s_did = 2;
            const CR::Resolved r = CR::ResolveClass(L"car1_witch_C", CR::AnyFamily(), CR::Load::Immediate);
            const ue_wrap::FVector at{s_base.X, s_base.Y + 400.f, s_base.Z + 60.f};
            void* const a = r.cls ? E::BeginDeferredSpawn(r.cls, at, ue_wrap::FRotator{}) : nullptr;
            const bool ok = a && E::FinishDeferredSpawn(a, at, ue_wrap::FRotator{});
            if (ok) coop::atv_spawn_ask::OnPlayerSpawnedAtv(a);
            UE_LOGI("[GROUPB] slot 1: a witch broom made and asked of the host (ok=%d)", ok ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 100000u || t < s_report) return;
    s_report = t + 3000u;
    UE_LOGI("[GROUPB] %s t=%llu: flag '%ls' | broom %d | atv %d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), flag ? PicName(flag).c_str() : L"-",
            GroupACount(L"car1_witch_C", s_base), GroupACount(L"ATV_C", s_base));
    for (void* o : R::FindObjectsByClass(L"car1_witch_C")) {
        ue_wrap::FVector q{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
        UE_LOGI("[GROUPB]   a broom '%ls' at (%.0f, %.0f, %.0f)", ue_wrap::atv::GetKeyString(o).c_str(), q.X, q.Y, q.Z);
    }
    if (host && t >= 92000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=groupc: a varg's coal and a Tio's gift. HOST 60 s: a varg and a Tio 3 m before it and slot 1 sent
// 1.5 m before it; 66 s the varg's song ends (coal), 80 s it enters water (varg). Slot 1: 70 s 51 hits on the Tio, each
// its own swing's addDamage. Every peer, each 3 s from 62 s (`[GROUPC]`): the varg's name, the Tio's hits and the gifts.
bool GroupCMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "groupc";
    return v;
}
void GroupCStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    auto run0 = [](void* o, const wchar_t* fn) {
        ue_wrap::ParamFrame f(o ? R::FindDispatchFunctionCached(R::ClassOf(o), fn) : nullptr);
        return f.valid() && ue_wrap::Call(o, f);
    };
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 300.f, at.Y, at.Z};
        s_have = true;
        const bool v = SpawnStamped(L"prop_varg_C", ue_wrap::FVector{s_base.X, s_base.Y + 80.f, s_base.Z + 30.f}) != nullptr;
        const bool l = SpawnStamped(L"prop_shitlog_C", ue_wrap::FVector{s_base.X, s_base.Y - 80.f, s_base.Z + 30.f}) != nullptr;
        UE_LOGI("[GROUPC] host: laid a varg (ok=%d) and a Tio (ok=%d)", v ? 1 : 0, l ? 1 : 0);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 150.f, at.Y, at.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (t >= 62000u && E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 300.f, at.Y, at.Z};
                s_have = true;
            }
        }
    if (!s_have) return;
    void* const varg = WireNearest(L"prop_varg_C", ue_wrap::FVector{s_base.X, s_base.Y + 80.f, s_base.Z});
    void* const tio = WireNearest(L"prop_shitlog_C", ue_wrap::FVector{s_base.X, s_base.Y - 80.f, s_base.Z});
    if (host && s_step == 1 && t >= 66000u) {
        s_step = 2;
        UE_LOGI("[GROUPC] host: the varg's song ended (ran=%d)",
                run0(varg, L"BndEvt__prop_varg_joleMonkeMode_K2Node_ComponentBoundEvent_0_OnAudioFinished__DelegateSignature") ? 1 : 0);
    }
    if (host && s_step == 2 && t >= 80000u) {
        s_step = 3;
        UE_LOGI("[GROUPC] host: the varg in water (ran=%d)", run0(varg, L"enteredTheWater") ? 1 : 0);
    }
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static bool s_did = false;
        if (!s_did && t >= 70000u && tio) {
            s_did = true;
            int ran = 0;
            for (int i = 0; i < 51; ++i) {
                ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(tio), L"addDamage"));
                if (f.valid() && f.Set<void*>(L"actor", me) && f.Set<float>(L"damage", 5.f) && ue_wrap::Call(tio, f)) ++ran;
            }
            UE_LOGI("[GROUPC] slot 1: %d hits on the Tio", ran);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 100000u || t < s_report) return;
    s_report = t + 3000u;
    static R::InstanceOffset s_name(L"name");
    const int32_t no = varg ? s_name.Of(varg) : -1;
    const int32_t ho = tio ? R::FindPropertyOffset(R::ClassOf(tio), L"hits") : -1;
    UE_LOGI("[GROUPC] %s t=%llu: varg '%ls' | Tio hits %d | gifts %d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u),
            no >= 0 ? R::ToString(*reinterpret_cast<R::FName*>(static_cast<char*>(varg) + no)).c_str() : L"-",
            ho >= 0 ? *reinterpret_cast<int32_t*>(static_cast<char*>(tio) + ho) : -1, GroupACount(L"prop_xmasgift_C", s_base));
    if (host && t >= 92000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=groupd: a thrown plunger and a crank flashlight. HOST 60 s: slot 1 sent 1.5 m before it. Slot 1:
// 66 s a plunger into its hand, 68 s its throw (the plunger's own right use, as the hand's press runs it), 74 s a crank
// flashlight into its hand, 77 s to 80 s a crank each second. Every peer, each 3 s from 62 s (`[GROUPD]`): the plungers
// within 30 m of slot 1's body, those frozen, and the cranks shown here.
bool GroupDMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "groupd";
    return v;
}
void GroupDStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static bool s_sent = false;
    if (host && !s_sent && t >= 60000u) {
        s_sent = true;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 150.f, at.Y, at.Z + 20.f}, ue_wrap::FRotator{});
    }
    const bool one = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    if (one) {
        static int s_did = 0;
        if (s_did == 0 && t >= 66000u) {
            s_did = 1;
            UE_LOGI("[GROUPD] slot 1: a plunger into its hand (ok=%d)",
                    coop::dev::drill_hand::TakeIntoHandNow(L"plunger", L"prop_plunger_C") ? 1 : 0);
        }
        if (s_did == 1 && t >= 68000u) {
            s_did = 2;
            std::wstring name;
            void* held = nullptr;
            bool ok = ue_wrap::miner::ReadHold(me, name, held) && held;
            if (ok) {
                ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(held), L"playerHandUse_RMB"));
                ok = f.valid() && f.Set<void*>(L"player", me) && ue_wrap::Call(held, f);
            }
            UE_LOGI("[GROUPD] slot 1: its %ls thrown (ok=%d)", name.c_str(), ok ? 1 : 0);
        }
        if (s_did == 2 && t >= 74000u) {
            s_did = 3;
            UE_LOGI("[GROUPD] slot 1: a crank flashlight into its hand (ok=%d)",
                    coop::dev::drill_hand::TakeIntoHandNow(L"flashlight_c", L"prop_equipment_flashlight_c_C") ? 1 : 0);
        }
        static uint64_t s_nextCrank = 77000u;
        if (s_did == 3 && t >= s_nextCrank && t <= 80500u) {
            s_nextCrank = t + 1000u;
            void* const held = coop::hand_item::LocalHandActor();
            ue_wrap::ParamFrame f(held ? R::FindDispatchFunctionCached(R::ClassOf(held), L"crank") : nullptr);
            UE_LOGI("[GROUPD] slot 1: a crank (ok=%d)", f.valid() && ue_wrap::Call(held, f) ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 100000u || t < s_report) return;
    s_report = t + 3000u;
    coop::RemotePlayer* const p1 = coop::players::Registry::Get().Puppet(1);
    void* const oneBody = one ? me : (p1 && p1->valid() ? p1->GetActor() : nullptr);
    ue_wrap::FVector ob{};
    if (!E::TryGetActorLocation(oneBody, ob)) return;
    int n = 0, frozen = 0;
    for (void* o : R::FindObjectsByClass(L"prop_plunger_C")) {
        ue_wrap::FVector q{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
        if ((q.X - ob.X) * (q.X - ob.X) + (q.Y - ob.Y) * (q.Y - ob.Y) > 3000.f * 3000.f) continue;
        ++n;
        int32_t off = -1;
        uint8_t mask = 0;
        if (R::FindBoolProperty(R::ClassOf(o), L"frozen", off, mask) && off >= 0 && (static_cast<uint8_t*>(o)[off] & mask)) {
            ++frozen;
            UE_LOGI("[GROUPD]   a stuck plunger at (%.0f, %.0f, %.0f)", q.X, q.Y, q.Z);
        }
    }
    UE_LOGI("[GROUPD] %s t=%llu: plungers %d | frozen %d | cranks shown %u", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), n, frozen, coop::flame_sync::Cranks());
    if (host && t >= 92000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=groupe: a cig pack's last cig and a copper wire's uses. HOST 60 s: a copper wire 3 m before it,
// slot 1 sent 1.5 m before it; 66 s the wire's uses to 2. Slot 1: 68 s a cig pack with one cig into its hand, 70 s its
// right use (the last cig, the pack left empty). Every peer, each 3 s from 62 s (`[GROUPE]`): the empty packs within 30 m
// of slot 1 and the wire's uses.
bool GroupEMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "groupe";
    return v;
}
void GroupEStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 300.f, at.Y, at.Z};
        s_have = true;
        const bool w = SpawnStamped(L"prop_copperwire_C", ue_wrap::FVector{s_base.X, s_base.Y + 80.f, s_base.Z + 30.f}) != nullptr;
        UE_LOGI("[GROUPE] host: laid a copper wire (ok=%d)", w ? 1 : 0);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 150.f, at.Y, at.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (t >= 62000u && E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 300.f, at.Y, at.Z};
                s_have = true;
            }
        }
    if (!s_have) return;
    void* const wire = WireNearest(L"prop_copperwire_C", ue_wrap::FVector{s_base.X, s_base.Y + 80.f, s_base.Z});
    const int32_t uo = wire ? R::FindPropertyOffset(R::ClassOf(wire), L"uses") : -1;
    if (host && s_step == 1 && t >= 66000u && uo >= 0) {
        s_step = 2;
        *reinterpret_cast<int32_t*>(static_cast<char*>(wire) + uo) = 2;
        UE_LOGI("[GROUPE] host: the wire's uses to 2");
    }
    const bool one = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    if (one) {
        static int s_did = 0;
        if (s_did == 0 && t >= 68000u) {
            s_did = 1;
            const bool ok = coop::dev::drill_hand::TakeIntoHandNow(L"cigp", L"prop_cigpack_C");
            void* const held = coop::hand_item::LocalHandActor();
            const int32_t ao = held ? R::FindPropertyOffset(R::ClassOf(held), L"amount") : -1;
            if (ao >= 0) *reinterpret_cast<int32_t*>(static_cast<char*>(held) + ao) = 1;
            UE_LOGI("[GROUPE] slot 1: a cig pack with one cig into its hand (ok=%d, amount set=%d)", ok ? 1 : 0, ao >= 0 ? 1 : 0);
        }
        if (s_did == 1 && t >= 70000u) {
            s_did = 2;
            void* const held = coop::hand_item::LocalHandActor();
            ue_wrap::ParamFrame f(held ? R::FindDispatchFunctionCached(R::ClassOf(held), L"playerHandUse_RMB") : nullptr);
            UE_LOGI("[GROUPE] slot 1: its last cig taken (ok=%d)",
                    f.valid() && f.Set<void*>(L"player", me) && ue_wrap::Call(held, f) ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 100000u || t < s_report) return;
    s_report = t + 3000u;
    coop::RemotePlayer* const p1 = coop::players::Registry::Get().Puppet(1);
    void* const oneBody = one ? me : (p1 && p1->valid() ? p1->GetActor() : nullptr);
    ue_wrap::FVector ob{};
    E::TryGetActorLocation(oneBody, ob);
    int packs = 0;
    static R::InstanceOffset s_name(L"name");
    for (void* o : R::FindObjectsByClass(L"prop_C")) {
        ue_wrap::FVector q{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
        const int32_t no = s_name.Of(o);
        if (no < 0 || R::ToString(*reinterpret_cast<R::FName*>(static_cast<char*>(o) + no)) != L"cigop") continue;
        if ((q.X - ob.X) * (q.X - ob.X) + (q.Y - ob.Y) * (q.Y - ob.Y) <= 3000.f * 3000.f) ++packs;
    }
    UE_LOGI("[GROUPE] %s t=%llu: empty packs %d | wire uses %d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), packs, uo >= 0 ? *reinterpret_cast<int32_t*>(static_cast<char*>(wire) + uo) : -1);
    if (host && t >= 92000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=groupf: a client's take of a mounted torch and a thrown plunger's flight. HOST 60 s: slot 1 sent
// 1.5 m before the map's torch holder at (-1420, 290, 5525), whose torch its begin play made (on the host alone: a client's
// copy makes none). Slot 1: 68 s its take of the holder's torch (action 7, asked of the host); 76 s a plunger into its
// hand, 78 s its throw.
// HOST: 84 s a plunger into its hand, 86 s its throw. Every peer, each 3 s from 62 s (`[GROUPF]`): the torches at the
// holder's hold, the holder's own torch, slot 1's hand (a torch or not), the frozen plungers within 30 m of slot 1, and
// the plungers this peer threw, flew for others and ended.
bool GroupFMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "groupf";
    return v;
}
void GroupFStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static int s_step = 0;
    const ue_wrap::FVector spot{-1420.f, 290.f, 5525.f};
    auto throwHeld = [&](const char* who) {
        std::wstring name;
        void* held = nullptr;
        bool ok = ue_wrap::miner::ReadHold(me, name, held) && held;
        if (ok) {
            ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(held), L"playerHandUse_RMB"));
            ok = f.valid() && f.Set<void*>(L"player", me) && ue_wrap::Call(held, f);
        }
        UE_LOGI("[GROUPF] %s: its %ls thrown (ok=%d)", who, name.c_str(), ok ? 1 : 0);
    };
    void* const holder = WireNearest(L"prop_torchHolder_C", spot);
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 3;
        ue_wrap::FVector at{};
        const bool found = holder && E::TryGetActorLocation(holder, at);
        UE_LOGI("[GROUPF] host: the map's torch holder at (%.0f, %.0f, %.0f) (found=%d)", at.X, at.Y, at.Z, found ? 1 : 0);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{spot.X, spot.Y - 150.f, spot.Z - 20.f}, ue_wrap::FRotator{});
    }
    if (host && s_step == 3 && t >= 84000u) {
        s_step = 4;
        UE_LOGI("[GROUPF] host: a plunger into its hand (ok=%d)",
                coop::dev::drill_hand::TakeIntoHandNow(L"plunger", L"prop_plunger_C") ? 1 : 0);
    }
    if (host && s_step == 4 && t >= 86000u) {
        s_step = 5;
        throwHeld("host");
    }
    const bool one = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    if (one) {
        static int s_did = 0;
        if (s_did == 0 && t >= 68000u) {
            s_did = 1;
            UE_LOGI("[GROUPF] slot 1: its take of the holder's torch (ran=%d)",
                    holder && ue_wrap::prop_use::CallActionOptionIndex(holder, me, nullptr, {}, 7, nullptr) ? 1 : 0);
        }
        if (s_did == 1 && t >= 76000u) {
            s_did = 2;
            UE_LOGI("[GROUPF] slot 1: a plunger into its hand (ok=%d)",
                    coop::dev::drill_hand::TakeIntoHandNow(L"plunger", L"prop_plunger_C") ? 1 : 0);
        }
        if (s_did == 2 && t >= 78000u) {
            s_did = 3;
            throwHeld("slot 1");
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 100000u || t < s_report) return;
    s_report = t + 3000u;
    ue_wrap::FVector hold{};
    int mounted = 0;
    if (holder) {
        const int32_t ho = R::FindPropertyOffset(R::ClassOf(holder), L"hold");
        void* const comp = ho >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(holder) + ho) : nullptr;
        if (!(comp && E::TryGetComponentLocation(comp, hold))) E::TryGetActorLocation(holder, hold);
        for (void* o : R::FindObjectsByClass(L"prop_torch_C")) {
            ue_wrap::FVector q{};
            if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
            if ((q.X - hold.X) * (q.X - hold.X) + (q.Y - hold.Y) * (q.Y - hold.Y) + (q.Z - hold.Z) * (q.Z - hold.Z) <= 40.f * 40.f)
                ++mounted;
        }
    }
    const int32_t to = holder ? R::FindPropertyOffset(R::ClassOf(holder), L"torch") : -1;
    void* const own = to >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(holder) + to) : nullptr;
    bool oneTorch = false;
    if (one) {
        std::wstring name;
        void* held = nullptr;
        oneTorch = ue_wrap::miner::ReadHold(me, name, held) && held && R::NameEquals(R::NameOf(R::ClassOf(held)), L"prop_torch_C");
    } else {
        oneTorch = coop::hand_item::HeldClassIsA(1, L"prop_torch_C");
    }
    coop::RemotePlayer* const p1 = coop::players::Registry::Get().Puppet(1);
    void* const oneBody = one ? me : (p1 && p1->valid() ? p1->GetActor() : nullptr);
    ue_wrap::FVector ob{};
    E::TryGetActorLocation(oneBody, ob);
    int frozen = 0;
    for (void* o : R::FindObjectsByClass(L"prop_plunger_C")) {
        ue_wrap::FVector q{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
        if ((q.X - ob.X) * (q.X - ob.X) + (q.Y - ob.Y) * (q.Y - ob.Y) > 3000.f * 3000.f) continue;
        int32_t off = -1;
        uint8_t mask = 0;
        if (R::FindBoolProperty(R::ClassOf(o), L"frozen", off, mask) && off >= 0 && (static_cast<uint8_t*>(o)[off] & mask)) ++frozen;
    }
    UE_LOGI("[GROUPF] %s t=%llu: torches at the hold %d | holder's own torch %d | slot 1 holds a torch %d | frozen plungers %d"
            " | plungers thrown %u, flown here %u, ended %u",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), mounted, own && R::IsLive(own) ? 1 : 0,
            oneTorch ? 1 : 0, frozen, coop::gun_sync::Plungers(), coop::gun_sync::PlungerCopies(),
            coop::gun_sync::PlungersLanded());
    if (host && t >= 98000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=groupg: a balloon tied to a nail, a baguette's plush and a goose's Rufus. HOST 60 s: two boxes 3 m
// before it 60 cm apart, two baguettes and a goose to their side, slot 1 sent 1.5 m before them; 64 s the boxes nailed
// together (the nailgun's own nailNail); 66 s a balloon pack into its hand, 67 s its left use on the nail. Slot 1: 70 s a
// balloon pack into its hand, 71 s its left use on the nail; 76 s a cigarette lit here and its seat set, 77 s its eat of a
// baguette (asked of the host; its replay's `eaten` makes the plush of the other), 84 s the seat cleared; 88 s its copy
// of the goose broken. Every peer, each 3 s from 62 s (`[GROUPG]`): the balloons by the nail and those tied, the
// baguettes and plushes by them, and the Rufus here.
bool GroupGMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "groupg";
    return v;
}
class GroupGVoice final : public coop::dev::nail_act::Voice {
public:
    void Info(const char* line) override { UE_LOGI("[GROUPG] %s", line); }
    void Warn(const char* line) override { UE_LOGW("[GROUPG] %s", line); }
    void Event(const char* line) override { UE_LOGI("[GROUPG] %s", line); }
    void Unmeasured(const char* act, const char* line) override { UE_LOGW("[GROUPG] %s: %s", act, line); }
    std::string TransformOf(void* actor) override {
        ue_wrap::FVector at{};
        char b[96] = "unread";
        if (E::TryGetActorLocation(actor, at)) std::snprintf(b, sizeof(b), "(%.0f,%.0f,%.0f)", at.X, at.Y, at.Z);
        return b;
    }
    std::string LabelOf(void* actor) override { return actor ? "box" : "none"; }
    std::string NailState(void*) override { return "-"; }
};
void GroupGStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    auto at = [&](float dx, float dy) { return ue_wrap::FVector{s_base.X + dx, s_base.Y + dy, s_base.Z + 30.f}; };
    auto tieTo = [&](void* nail, const char* who) {
        // A pack of this machine's own: its left use is the hand's Blueprint, which reads only the player's hit and itself.
        static ue_wrap::CachedObjRef s_pack;
        if (!s_pack.Get()) {
            const CR::Resolved r = CR::ResolveClass(L"prop_balloonPack_C", CR::AnyFamily(), CR::Load::Immediate);
            void* const cls = r.state == CR::ClassState::Found ? r.cls : nullptr;
            ue_wrap::FVector m{};
            E::TryGetActorLocation(me, m);
            s_pack.Set(cls ? E::SpawnActor(cls, ue_wrap::FVector{m.X, m.Y, m.Z + 400.f}) : nullptr);
        }
        void* const pack = s_pack.Get();
        ue_wrap::FVector q{};
        bool ok = nail && pack && E::TryGetActorLocation(nail, q) &&
                  ue_wrap::hit_result::WriteField(me, L"hitresult", nail, E::RootComponentOf(nail), q);
        if (ok) {
            ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(pack), L"playerHandUse_LMB"));
            ok = f.valid() && f.Set<void*>(L"player", me) && ue_wrap::Call(pack, f);
        }
        UE_LOGI("[GROUPG] %s: its balloon pack used on the nail (ok=%d; nail %d, pack %d)", who, ok ? 1 : 0, nail ? 1 : 0,
                pack ? 1 : 0);
    };
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        ue_wrap::FVector me0{};
        E::TryGetActorLocation(me, me0);
        s_base = {me0.X + 300.f, me0.Y, me0.Z};
        s_have = true;
        void* const box = R::FindClass(L"prop_box_C");
        int ok = (box && E::SpawnActor(box, at(0.f, 0.f))) ? 1 : 0;
        ok = ok * 10 + ((box && E::SpawnActor(box, at(0.f, 60.f))) ? 1 : 0);
        ok = ok * 10 + (SpawnStamped(L"prop_cookingFood_french_C", at(-100.f, -150.f)) ? 1 : 0);
        ok = ok * 10 + (SpawnStamped(L"prop_cookingFood_french_C", at(-100.f, -110.f)) ? 1 : 0);
        ok = ok * 10 + (SpawnStamped(L"prop_goose_C", at(0.f, -300.f)) ? 1 : 0);
        UE_LOGI("[GROUPG] host: laid two boxes, two baguettes and a goose (ok=%05d)", ok);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{me0.X + 150.f, me0.Y - 60.f, me0.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector h{};
            if (E::TryGetActorLocation(hp->GetActor(), h)) {
                s_base = {h.X + 300.f, h.Y, h.Z};
                s_have = WireNearest(L"prop_goose_C", at(0.f, -300.f)) != nullptr;
            }
        }
    if (!s_have) return;
    if (host && s_step == 1 && t >= 64000u) {
        s_step = 2;
        static GroupGVoice v;
        void* const a = WireNearest(L"prop_box_C", at(0.f, 0.f));
        void* const b = WireNearest(L"prop_box_C", at(0.f, 60.f));
        void* nail = nullptr;
        const bool ok = a && b && a != b &&
                        coop::dev::nail_act::NailThePair(v, "groupg", "G1",
                                                         ue_wrap::asset_load::LoadObjectByPath(L"/Game/objects/nail.nail_C"), a, b, nail);
        UE_LOGI("[GROUPG] host: the boxes nailed (ok=%d)", ok ? 1 : 0);
    }
    if (host && s_step == 2 && t >= 66000u) {
        s_step = 3;

    }
    if (host && s_step == 3 && t >= 67000u) {
        s_step = 4;
        tieTo(WireNearest(L"nail_C", at(0.f, 30.f)), "host");
    }
    const bool one = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    static ue_wrap::CachedObjRef s_cig;
    if (one) {
        static int s_did = 0;
        if (s_did == 0 && t >= 70000u) {
            s_did = 1;

        }
        if (s_did == 1 && t >= 71000u) {
            s_did = 2;
            tieTo(WireNearest(L"nail_C", at(0.f, 30.f)), "slot 1");
        }
        const int32_t so = R::FindPropertyOffset(R::ClassOf(me), L"sittingOn");
        if (s_did == 2 && t >= 76000u) {
            s_did = 3;
            const CR::Resolved cig = CR::ResolveClass(L"cig_C", CR::AnyFamily(), CR::Load::Immediate);
            ue_wrap::FVector q{};
            E::TryGetActorLocation(me, q);
            void* const c = cig.state == CR::ClassState::Found && cig.cls ? E::SpawnActor(cig.cls, ue_wrap::FVector{q.X, q.Y, q.Z + 300.f}) : nullptr;
            s_cig.Set(c);
            void* const seat = WireNearest(L"prop_box_C", at(0.f, 0.f));
            if (so >= 0) *reinterpret_cast<void**>(static_cast<char*>(me) + so) = seat;
            UE_LOGI("[GROUPG] slot 1: a cigarette lit here (ok=%d) and its seat set (ok=%d)", c ? 1 : 0, so >= 0 && seat ? 1 : 0);
        }
        if (s_did == 3 && t >= 77000u) {
            s_did = 4;
            // Its last bite's `eaten`, as the granted eat's replay runs it on this machine.
            void* const bag = WireNearest(L"prop_cookingFood_french_C", at(-100.f, -150.f));
            ue_wrap::ParamFrame f(bag ? R::FindDispatchFunctionCached(R::ClassOf(bag), L"eaten") : nullptr);
            UE_LOGI("[GROUPG] slot 1: its baguette eaten (ran=%d)", f.valid() && f.Set<void*>(L"player", me) && ue_wrap::Call(bag, f) ? 1 : 0);
        }
        if (s_did == 4 && t >= 84000u) {
            s_did = 5;
            if (so >= 0) *reinterpret_cast<void**>(static_cast<char*>(me) + so) = nullptr;
            if (void* const c = s_cig.Get()) E::DestroyActor(c);
            UE_LOGI("[GROUPG] slot 1: its seat cleared, the cigarette gone");
        }
        if (s_did == 5 && t >= 88000u) {
            s_did = 6;
            void* const goose = WireNearest(L"prop_goose_C", at(0.f, -300.f));
            ue_wrap::ParamFrame f(goose ? R::FindDispatchFunctionCached(R::ClassOf(goose), L"broken") : nullptr);
            UE_LOGI("[GROUPG] slot 1: its goose broken (ran=%d)", f.valid() && ue_wrap::Call(goose, f) ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 110000u || t < s_report) return;
    s_report = t + 3000u;
    const ue_wrap::FVector nailAt = at(0.f, 30.f);
    int balloons = 0, tied = 0;
    for (const wchar_t* cls : {L"prop_balloon_C", L"prop_balloon_b_C", L"prop_balloon_h_C"})
        for (void* o : R::FindObjectsByClass(cls)) {
            ue_wrap::FVector q{};
            if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
            if ((q.X - nailAt.X) * (q.X - nailAt.X) + (q.Y - nailAt.Y) * (q.Y - nailAt.Y) > 1500.f * 1500.f) continue;
            ++balloons;
            const int32_t no = R::FindPropertyOffset(R::ClassOf(o), L"nail");
            if (no >= 0 && *reinterpret_cast<void**>(static_cast<char*>(o) + no)) ++tied;
        }
    int rufus = 0;
    for (void* o : R::FindObjectsByClass(L"rufus_C"))
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) ++rufus;
    UE_LOGI("[GROUPG] %s t=%llu: balloons %d, tied %d | baguettes %d, plushes %d | geese %d, Rufus %d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), balloons, tied, GroupACount(L"prop_cookingFood_french_C", s_base),
            GroupACount(L"prop_moniquePlush_C", s_base), GroupACount(L"prop_goose_C", s_base), rufus);
    if (host && t >= 102000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=groupr: a mic repeater's recording, play and stream (run with the voice's test tone and activation
// mode, so a peer's voice transmits throughout). HOST 60 s: a mic repeater 3 m before it, slot 1 sent 1.5 m before it.
// Slot 1: 66 s its record (action 5), 72 s its record again (the end). HOST: 76 s its play (action 8; it has no recording
// of its own). Slot 1: 86 s its stream (action 13), 92 s its stream again (the end). Every peer, each 3 s from 62 s
// (`[GROUPR]`): its recording's state and the lane's counters.
bool GroupRMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "groupr";
    return v;
}
void GroupRStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    const ue_wrap::FVector spot{s_base.X, s_base.Y, s_base.Z + 30.f};
    auto act = [&](uint8_t action, const char* who) {
        void* const rep = WireNearest(L"prop_micRepeater_C", spot);
        UE_LOGI("[GROUPR] %s: action %u on the repeater (ran=%d)", who, static_cast<unsigned>(action),
                rep && ue_wrap::prop_use::CallActionOptionIndex(rep, me, nullptr, {}, action, nullptr) ? 1 : 0);
    };
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 300.f, at.Y, at.Z};
        s_have = true;
        UE_LOGI("[GROUPR] host: laid a mic repeater (ok=%d)",
                SpawnStamped(L"prop_micRepeater_C", ue_wrap::FVector{s_base.X, s_base.Y, s_base.Z + 30.f}) ? 1 : 0);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 150.f, at.Y, at.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 300.f, at.Y, at.Z};
                s_have = WireNearest(L"prop_micRepeater_C", ue_wrap::FVector{s_base.X, s_base.Y, s_base.Z + 30.f}) != nullptr;
            }
        }
    if (!s_have) return;
    if (host && s_step == 1 && t >= 76000u) {
        s_step = 2;
        act(8, "host");
    }
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        static const uint64_t kAt[] = {66000u, 72000u, 86000u, 92000u};
        static const uint8_t kAct[] = {5, 5, 13, 13};
        while (s_did < 4 && t >= kAt[s_did]) {
            act(kAct[s_did], "slot 1");
            ++s_did;
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 110000u || t < s_report) return;
    s_report = t + 3000u;
    void* const rep = WireNearest(L"prop_micRepeater_C", spot);
    const int32_t ro = rep ? R::FindPropertyOffset(R::ClassOf(rep), L"recorded") : -1;
    void* const rec = ro >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(rep) + ro) : nullptr;
    namespace RV = coop::voice::repeater_voice;
    UE_LOGI("[GROUPR] %s t=%llu: own recording %d | recorded %u, clip frames %u, played from clips %u, from streams %u",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), rec ? 1 : 0, RV::Recorded(), RV::ClipFrames(),
            RV::PlayedFromClips(), RV::PlayedFromStreams());
    if (host && t >= 106000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=groupk: the subclasses the lanes now take as their parents. HOST 60 s: a store pizza (pizza_1), a
// rune (rune_0), a hidden argem (radArgem_3), a big full gas can and a mop bucket 3 m before it, 80 cm apart, and slot 1
// sent 1.5 m before them; 63 s the mop bucket to 40 cm of water, the can to 7 of fuel, the argem's reveal (`ht`). Slot 1:
// 68 s the pizza's lid (action 10), 72 s the rune's grab (action 4), 76 s flour into its hand, 78 s the flour on the mop
// bucket. Every peer, each 3 s from 62 s (`[GROUPK]`): the pizza's lid, the rune active, the argem shown, the can's fuel,
// the bucket's water and the dough balls by it.
bool GroupKMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "groupk";
    return v;
}
void GroupKStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    auto spot = [&](int k) { return ue_wrap::FVector{s_base.X, s_base.Y + 80.f * static_cast<float>(k - 2), s_base.Z + 30.f}; };
    const wchar_t* const kCls[5] = {L"prop_pizza_1_C", L"prop_rune_0_C", L"prop_radArgem_3_C", L"prop_gascan_big_full_C",
                                    L"prop_bucket_mop_C"};
    auto bool_ = [](void* o, const wchar_t* f) {
        const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), f) : -1;
        return off >= 0 ? (*reinterpret_cast<uint8_t*>(static_cast<char*>(o) + off) != 0 ? 1 : 0) : -1;
    };
    auto float_ = [](void* o, const wchar_t* f) {
        const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), f) : -1;
        return off >= 0 ? *reinterpret_cast<float*>(static_cast<char*>(o) + off) : -1.f;
    };
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 300.f, at.Y, at.Z};
        s_have = true;
        int ok = 0;
        for (int k = 0; k < 5; ++k) ok = ok * 10 + (SpawnStamped(kCls[k], spot(k)) ? 1 : 0);
        UE_LOGI("[GROUPK] host: laid the five (ok=%05d)", ok);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 150.f, at.Y, at.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 300.f, at.Y, at.Z};
                s_have = WireNearest(kCls[4], spot(4)) != nullptr;
            }
        }
    if (!s_have) return;
    void* o[5];
    for (int k = 0; k < 5; ++k) o[k] = WireNearest(kCls[k], spot(k));
    if (host && s_step == 1 && t >= 63000u) {
        s_step = 2;
        ue_wrap::bucket::Plain bp;
        const bool filled = o[4] && ue_wrap::bucket::ReadPlain(o[4], bp) &&
                            ue_wrap::bucket::WritePlain(o[4], bp.maxHeight > 0.f ? bp.maxHeight : 20.f, bp.soap, bp.alcoholP, bp.alcohol,
                                                        bp.alcReady);   // full: the mop bucket holds less than a plain one
        if (filled) coop::bucket_sync::MarkDirty(o[4]);
        const int32_t ao = o[3] ? R::FindPropertyOffset(R::ClassOf(o[3]), L"amount") : -1;
        if (ao >= 0) *reinterpret_cast<float*>(static_cast<char*>(o[3]) + ao) = 7.f;
        ue_wrap::ParamFrame f(o[2] ? R::FindDispatchFunctionCached(R::ClassOf(o[2]), L"ht") : nullptr);
        UE_LOGI("[GROUPK] host: the bucket filled (ok=%d), the can's fuel set (ok=%d), the argem revealed (ok=%d)", filled ? 1 : 0,
                ao >= 0 ? 1 : 0, f.valid() && ue_wrap::Call(o[2], f) ? 1 : 0);
    }
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        if (s_did == 0 && t >= 68000u) {
            s_did = 1;
            UE_LOGI("[GROUPK] slot 1: the pizza's lid (ran=%d)",
                    o[0] && ue_wrap::prop_use::CallActionOptionIndex(o[0], me, nullptr, {}, 10, nullptr) ? 1 : 0);
        }
        if (s_did == 1 && t >= 72000u) {
            s_did = 2;
            UE_LOGI("[GROUPK] slot 1: the rune's grab (ran=%d)",
                    o[1] && ue_wrap::prop_use::CallActionOptionIndex(o[1], me, nullptr, {}, 4, nullptr) ? 1 : 0);
        }
        if (s_did == 2 && t >= 76000u) {
            s_did = 3;
            UE_LOGI("[GROUPK] slot 1: flour into its hand (ok=%d)",
                    coop::dev::drill_hand::TakeIntoHandNow(L"flour", L"prop_flour_C") ? 1 : 0);
        }
        if (s_did == 3 && t >= 78000u) {
            s_did = 4;
            void* const item = coop::hand_item::LocalHandActor();
            bool ok = false;
            if (o[4] && item) {
                const int32_t la = R::FindPropertyOffset(R::ClassOf(me), L"lookAtActor");
                if (la >= 0) *reinterpret_cast<void**>(static_cast<char*>(me) + la) = o[4];
                ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(item), L"playerHandUse_LMB"));
                ok = f.valid() && f.Set<void*>(L"player", me) && ue_wrap::Call(item, f);
            }
            UE_LOGI("[GROUPK] slot 1: its flour on the mop bucket (ok=%d)", ok ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 110000u || t < s_report) return;
    s_report = t + 3000u;
    ue_wrap::bucket::Plain bp{};
    const bool read = o[4] && ue_wrap::bucket::ReadPlain(o[4], bp);
    UE_LOGI("[GROUPK] %s t=%llu: pizza open %d | rune active %d | argem shown %d | can fuel %.1f | bucket water %.1f, dough balls %d",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), bool_(o[0], L"open"), bool_(o[1], L"active"),
            bool_(o[2], L"b"), static_cast<double>(float_(o[3], L"amount")), read ? static_cast<double>(bp.height) : -1.0,
            ToolsNear(L"doughball", spot(4)));
    if (host && t >= 100000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=groupv: what a client's verb on a shared prop makes (coop/props/verb_birth). HOST 60 s: a log, a
// bait box, a cookie tray, a mushroom, an empty bottle and a gas can (10 of fuel) 3 m before it, 80 cm apart, and slot 1 sent
// 1.5 m before them. Slot 1: 66 s the log broken (as its chop's last hit runs it), 68 s the bait box opened (action 4), 70 s
// the cookie tray's take (action 4), 72 s the mushroom cut (slice), 74 s the bottle filled from the can (gascanFuel). Every
// peer, each 3 s from 62 s (`[GROUPV]`): what each made, by it.
bool GroupVMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "groupv";
    return v;
}
void GroupVStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    auto spot = [&](int k) { return ue_wrap::FVector{s_base.X, s_base.Y + 80.f * static_cast<float>(k - 3), s_base.Z + 30.f}; };
    const wchar_t* const kCls[6] = {L"prop_logcut_C", L"prop_ubaitBox_C", L"prop_cookietray_C", L"prop_food_mushroom_C",
                                    L"prop_emptyBottle_C", L"prop_gascan_C"};
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 300.f, at.Y, at.Z};
        s_have = true;
        int ok = 0;
        for (int k = 0; k < 6; ++k) ok = ok * 10 + (SpawnStamped(kCls[k], spot(k)) ? 1 : 0);
        UE_LOGI("[GROUPV] host: laid the six (ok=%06d)", ok);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 150.f, at.Y, at.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 300.f, at.Y, at.Z};
                s_have = WireNearest(kCls[5], spot(5)) != nullptr;
            }
        }
    if (!s_have) return;
    if (host && s_step == 1 && t >= 63000u) {
        s_step = 2;
        void* const can = WireNearest(kCls[5], spot(5));
        const int32_t ao = can ? R::FindPropertyOffset(R::ClassOf(can), L"amount") : -1;
        if (ao >= 0) *reinterpret_cast<float*>(static_cast<char*>(can) + ao) = 20.f;   // a bottle's fill takes 15
        UE_LOGI("[GROUPV] host: the can's fuel to 20 (ok=%d)", ao >= 0 ? 1 : 0);
    }
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        static const uint64_t kAt[] = {66000u, 68000u, 70000u, 72000u, 74000u};
        while (s_did < 5 && t >= kAt[s_did]) {
            const int k = s_did++;
            void* const o = WireNearest(kCls[k], spot(k));
            bool ran = false;
            if (o && (k == 1 || k == 2)) {
                ran = ue_wrap::prop_use::CallActionOptionIndex(o, me, nullptr, {}, 4, nullptr);
            } else if (o) {
                ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(o), k == 0 ? L"broken" : k == 3 ? L"slice" : L"gascanFuel"));
                if (f.valid()) {
                    if (k == 4) {
                        f.Set<void*>(L"gascan", WireNearest(kCls[5], spot(5)));
                        f.Set<void*>(L"player", me);
                    }
                    ran = ue_wrap::Call(o, f);
                }
            }
            UE_LOGI("[GROUPV] slot 1: %ls's verb (ran=%d)", kCls[k], ran ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 110000u || t < s_report) return;
    s_report = t + 3000u;
    int baits = 0;
    for (const wchar_t* b : {L"prop_fishbait_ultra_luck_C", L"prop_fishbait_ultra_lure_C", L"prop_fishbait_ultra_nobite_C",
                             L"prop_fishbait_ultra_ultimate_C"})
        baits += GroupACount(b, s_base);
    UE_LOGI("[GROUPV] %s t=%llu: logs %d, log pieces %d | bait boxes %d, baits %d | trays %d, cookies %d | mushrooms %d, slices %d | "
            "empty bottles %d, gas bottles %d", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u),
            GroupACount(kCls[0], s_base), ToolsNear(L"logcut_0", s_base) + ToolsNear(L"coal_s", s_base), GroupACount(kCls[1], s_base), baits,
            GroupACount(kCls[2], s_base), ToolsNear(L"cookie", s_base), GroupACount(kCls[3], s_base), ToolsNear(L"fishbaitm", s_base),
            GroupACount(kCls[4], s_base), GroupACount(L"prop_gasBottle_C", s_base));
    if (host && t >= 100000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=groupx: a client's shared prop's explosion (coop/world/explosion_sync). HOST 60 s: a bomb barrel 4 m
// before it and slot 1 sent 1.5 m before the host. Slot 1: 70 s its copy of the barrel broken (as its last hit runs it).
// Every peer, each 3 s from 62 s (`[GROUPX]`): the barrels there, the explosions applied here and the prop explosions made
// (host) or asked (client).
bool GroupXMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "groupx";
    return v;
}
void GroupXStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 400.f, at.Y, at.Z};
        s_have = true;
        UE_LOGI("[GROUPX] host: laid a bomb barrel (ok=%d)",
                SpawnStamped(L"prop_bombBarrel_C", ue_wrap::FVector{s_base.X, s_base.Y, s_base.Z + 40.f}) ? 1 : 0);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 150.f, at.Y, at.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 400.f, at.Y, at.Z};
                s_have = WireNearest(L"prop_bombBarrel_C", ue_wrap::FVector{s_base.X, s_base.Y, s_base.Z + 40.f}) != nullptr;
            }
        }
    if (!s_have) return;
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static bool s_did = false;
        if (!s_did && t >= 70000u) {
            s_did = true;
            void* const b = WireNearest(L"prop_bombBarrel_C", ue_wrap::FVector{s_base.X, s_base.Y, s_base.Z + 40.f});
            ue_wrap::ParamFrame f(b ? R::FindDispatchFunctionCached(R::ClassOf(b), L"broken") : nullptr);
            UE_LOGI("[GROUPX] slot 1: its barrel broken (ran=%d)", f.valid() && ue_wrap::Call(b, f) ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 100000u || t < s_report) return;
    s_report = t + 3000u;
    const coop::explosion_sync::Counters c = coop::explosion_sync::GetCounters();
    uint32_t applied = 0;
    for (uint32_t a : c.applied) applied += a;
    UE_LOGI("[GROUPX] %s t=%llu: barrels %d | captured %u, applied %u, dissolved %u | prop explosions %u", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), GroupACount(L"prop_bombBarrel_C", s_base), c.captured, applied, c.dissolved,
            coop::explosion_sync::PropRequestsMade());
    if (host && t >= 92000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=groupn: the spawners that mint creatures, the host's alone (coop/world/spawn_authority, the EX spawn
// sources). HOST 60 s: an underground slither and an Erie hold 4 m before it, and slot 1 sent 1.5 m before it. Every peer,
// each 3 s from 62 s (`[GROUPN]`): the spawners there and the gore slithers and Eries in the world.
bool GroupNMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "groupn";
    return v;
}
void GroupNStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static int s_step = 0;
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 400.f, at.Y, at.Z};
        const int a = SpawnStamped(L"prop_slitherUnderground_C", ue_wrap::FVector{s_base.X, s_base.Y - 100.f, s_base.Z + 40.f}) ? 1 : 0;
        const int b = SpawnStamped(L"prop_erieHold_C", ue_wrap::FVector{s_base.X, s_base.Y + 100.f, s_base.Z + 40.f}) ? 1 : 0;
        UE_LOGI("[GROUPN] host: laid a slither (ok=%d) and an Erie hold (ok=%d)", a, b);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 150.f, at.Y, at.Z + 20.f}, ue_wrap::FRotator{});
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 100000u || t < s_report) return;
    s_report = t + 3000u;
    auto count = [](const wchar_t* cls) {
        int n = 0;
        for (void* o : R::FindObjectsByClass(cls))
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) ++n;
        return n;
    };
    UE_LOGI("[GROUPN] %s t=%llu: slither spawners %d, gore slithers %d | Erie holds %d, Eries alive %d, Eries dragged %d",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), count(L"prop_slitherUnderground_C"),
            count(L"npc_goreSlither_C"), count(L"prop_erieHold_C"), count(L"eriePlushLive_C"), count(L"erieDrag_C"));
    if (host && t >= 92000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=groupw: an Arg2's size, a safe's opening, a plank's cut and a honey jar's eat. HOST 60 s: an Arg2, a
// safe, a plank and a honey jar 3 m before it, 80 cm apart, and slot 1 sent 1.5 m before them; 63 s the Arg2's size to 10
// (its upd). Slot 1: 68 s its copy of the safe opened (as a crack's end runs it, asked of the host), 72 s the plank cut (its
// Cut, as a saw's right use runs it, at its middle), 76 s the honey jar eaten (action 4, asked of the host). Every peer,
// each 3 s from 62 s (`[GROUPW]`): the Arg2's size, the props by the safe, the planks and the jars.
bool GroupWMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "groupw";
    return v;
}
void GroupWStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    auto spot = [&](int k) { return ue_wrap::FVector{s_base.X, s_base.Y + 80.f * static_cast<float>(k - 2), s_base.Z + 30.f}; };
    const wchar_t* const kCls[4] = {L"prop_arg2_C", L"prop_safe_C", L"customPlank_C", L"prop_jar_honey_C"};
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 300.f, at.Y, at.Z};
        s_have = true;
        int ok = 0;
        for (int k = 0; k < 4; ++k) ok = ok * 10 + (SpawnStamped(kCls[k], spot(k)) ? 1 : 0);
        UE_LOGI("[GROUPW] host: laid the four (ok=%04d)", ok);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 150.f, at.Y, at.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 300.f, at.Y, at.Z};
                s_have = WireNearest(kCls[0], spot(0)) != nullptr;
            }
        }
    if (!s_have) return;
    void* o[4];
    for (int k = 0; k < 4; ++k) o[k] = WireNearest(kCls[k], spot(k));
    if (host && s_step == 1 && t >= 63000u) {
        s_step = 2;
        const int32_t so = o[0] ? R::FindPropertyOffset(R::ClassOf(o[0]), L"size") : -1;
        if (so >= 0) *reinterpret_cast<int32_t*>(static_cast<char*>(o[0]) + so) = 10;
        ue_wrap::ParamFrame f(o[0] ? R::FindDispatchFunctionCached(R::ClassOf(o[0]), L"upd") : nullptr);
        UE_LOGI("[GROUPW] host: the Arg2's size to 10 (ok=%d)", so >= 0 && f.valid() && ue_wrap::Call(o[0], f) ? 1 : 0);
    }
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        if (s_did == 0 && t >= 68000u) {
            s_did = 1;
            ue_wrap::ParamFrame f(o[1] ? R::FindDispatchFunctionCached(R::ClassOf(o[1]), L"opened") : nullptr);
            UE_LOGI("[GROUPW] slot 1: its safe opened (ran=%d)", f.valid() && ue_wrap::Call(o[1], f) ? 1 : 0);
        }
        if (s_did == 1 && t >= 72000u) {
            s_did = 2;
            bool ran = false;
            ue_wrap::FVector at{};
            if (o[2] && E::TryGetActorLocation(o[2], at)) {
                ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(o[2]), L"Cut"));
                if (f.valid() && ue_wrap::hit_result::Write(f, L"hit", o[2], E::RootComponentOf(o[2]), at))
                    ran = ue_wrap::Call(o[2], f);
            }
            UE_LOGI("[GROUPW] slot 1: the plank cut (ran=%d)", ran ? 1 : 0);
        }
        if (s_did == 2 && t >= 76000u) {
            s_did = 3;
            UE_LOGI("[GROUPW] slot 1: the honey jar eaten (ran=%d)",
                    o[3] && ue_wrap::prop_use::CallActionOptionIndex(o[3], me, nullptr, {}, 4, nullptr) ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 110000u || t < s_report) return;
    s_report = t + 3000u;
    const int32_t so = o[0] ? R::FindPropertyOffset(R::ClassOf(o[0]), L"size") : -1;
    int nearSafe = 0;
    ue_wrap::FVector sat{};
    if (o[1] && E::TryGetActorLocation(o[1], sat))
        for (void* a : R::FindObjectsByClass(L"prop_C")) {
            ue_wrap::FVector q{};
            if (a && R::IsLive(a) && E::TryGetActorLocation(a, q) &&
                (q.X - sat.X) * (q.X - sat.X) + (q.Y - sat.Y) * (q.Y - sat.Y) + (q.Z - sat.Z) * (q.Z - sat.Z) < 150.f * 150.f)
                ++nearSafe;
        }
    UE_LOGI("[GROUPW] %s t=%llu: arg2 size %d | plain props by the safe %d | planks %d | honey jars %d, clean jars %d",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u),
            so >= 0 ? *reinterpret_cast<int32_t*>(static_cast<char*>(o[0]) + so) : -1, nearSafe, GroupACount(kCls[2], s_base),
            GroupACount(kCls[3], s_base), GroupACount(L"prop_cleanjar_C", s_base));
    if (host && t >= 100000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=groupy: an oil lamp, a wire switch, a pumpkin pie and a shrimp plate. HOST 60 s: the four 3 m before
// it, 80 cm apart, and slot 1 sent 1.5 m before them; 62 s the lamp's fuel to 50. Slot 1: 66 s the lamp's use (action 4), 70 s
// the switch's flip (action 5), 74 s a slice of the pie (action 4), 78 s a shrimp (action 4). Every peer, each 3 s from 62 s
// (`[GROUPY]`): the lamp lit, the switch on, the pie's slices left and the shrimps left.
bool GroupYMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "groupy";
    return v;
}
void GroupYStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    auto spot = [&](int k) { return ue_wrap::FVector{s_base.X, s_base.Y + 80.f * static_cast<float>(k - 2), s_base.Z + 30.f}; };
    const wchar_t* const kCls[4] = {L"prop_lamp_C", L"prop_wireComponent_switch_C", L"prop_pumpkinpie_C", L"prop_food_shrimp_C"};
    auto field = [](void* o, const wchar_t* f, bool b) {
        const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), f) : -1;
        if (off < 0) return -1;
        return b ? (*reinterpret_cast<uint8_t*>(static_cast<char*>(o) + off) ? 1 : 0) : *reinterpret_cast<int32_t*>(static_cast<char*>(o) + off);
    };
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 300.f, at.Y, at.Z};
        s_have = true;
        int ok = 0;
        for (int k = 0; k < 4; ++k) ok = ok * 10 + (SpawnStamped(kCls[k], spot(k)) ? 1 : 0);
        UE_LOGI("[GROUPY] host: laid the four (ok=%04d)", ok);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 150.f, at.Y, at.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 300.f, at.Y, at.Z};
                s_have = WireNearest(kCls[0], spot(0)) != nullptr;
            }
        }
    if (!s_have) return;
    void* o[4];
    for (int k = 0; k < 4; ++k) o[k] = WireNearest(kCls[k], spot(k));
    if (host && s_step == 1 && t >= 62000u) {
        s_step = 2;
        const int32_t fo = o[0] ? R::FindPropertyOffset(R::ClassOf(o[0]), L"fuel") : -1;
        if (fo >= 0) *reinterpret_cast<float*>(static_cast<char*>(o[0]) + fo) = 50.f;
        UE_LOGI("[GROUPY] host: the lamp's fuel to 50 (ok=%d)", fo >= 0 ? 1 : 0);
    }
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        static const uint64_t kAt[] = {66000u, 70000u, 74000u, 78000u};
        static const uint8_t kAct[] = {4, 5, 4, 4};
        while (s_did < 4 && t >= kAt[s_did]) {
            const int k = s_did++;
            UE_LOGI("[GROUPY] slot 1: %ls's action %u (ran=%d)", kCls[k], static_cast<unsigned>(kAct[k]),
                    o[k] && ue_wrap::prop_use::CallActionOptionIndex(o[k], me, nullptr, {}, kAct[k], nullptr) ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 110000u || t < s_report) return;
    s_report = t + 3000u;
    UE_LOGI("[GROUPY] %s t=%llu: lamp lit %d | switch on %d | pie slices %d | shrimps %d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), field(o[0], L"active", true), field(o[1], L"active", true),
            field(o[2], L"piecesLeft", false), field(o[3], L"shrimps", false));
    if (host && t >= 100000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=groupz: a Lambert's heal and a table clock's alarm. HOST 60 s: slot 1 sent 4 m from it; 62 s a
// Lambert beside where slot 1 stands and a table clock 2 m before the host, the host's health to 50. Slot 1: 70 s its copy of
// the clock's alarm set to 7:30 and on (as its menu writes it). Every peer, each 3 s from 62 s (`[GROUPZ]`): its own health
// and the clock's alarm.
bool GroupZMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "groupz";
    return v;
}
void GroupZStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = at;
        s_have = true;
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 400.f, at.Y, at.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (host && s_step == 1 && t >= 62000u) {
        s_step = 2;
        const int a = SpawnStamped(L"prop_lambert_C", ue_wrap::FVector{s_base.X + 400.f, s_base.Y + 60.f, s_base.Z + 30.f}) ? 1 : 0;
        const int b = SpawnStamped(L"prop_tableclock_C", ue_wrap::FVector{s_base.X + 200.f, s_base.Y - 100.f, s_base.Z + 30.f}) ? 1 : 0;
        UE_LOGI("[GROUPZ] host: laid a Lambert by slot 1 (ok=%d) and a table clock (ok=%d), its health to 50 (ok=%d)", a, b,
                ue_wrap::vitals::Write(ue_wrap::vitals::Field::Health, 50.f) ? 1 : 0);
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = at;
                s_have = WireNearest(L"prop_tableclock_C", ue_wrap::FVector{at.X + 200.f, at.Y - 100.f, at.Z + 30.f}) != nullptr;
            }
        }
    if (!s_have) return;
    void* const clock = WireNearest(L"prop_tableclock_C", ue_wrap::FVector{s_base.X + 200.f, s_base.Y - 100.f, s_base.Z + 30.f});
    auto i32 = [](void* o, const wchar_t* f) {
        const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), f) : -1;
        return off >= 0 ? reinterpret_cast<int32_t*>(static_cast<char*>(o) + off) : nullptr;
    };
    auto b8 = [](void* o, const wchar_t* f) {
        const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), f) : -1;
        return off >= 0 ? reinterpret_cast<uint8_t*>(static_cast<char*>(o) + off) : nullptr;
    };
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static bool s_did = false;
        if (!s_did && t >= 70000u && clock) {
            s_did = true;
            int32_t* const h = i32(clock, L"alarmHour");
            int32_t* const m = i32(clock, L"alarmMin");
            uint8_t* const a = b8(clock, L"alarm");
            if (h) *h = 7;
            if (m) *m = 30;
            if (a) *a = 1;
            UE_LOGI("[GROUPZ] slot 1: its clock's alarm to 7:30, on (ok=%d)", h && m && a ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 110000u || t < s_report) return;
    s_report = t + 3000u;
    float health = -1.f;
    ue_wrap::vitals::Read(ue_wrap::vitals::Field::Health, &health);
    const int32_t* const h = i32(clock, L"alarmHour");
    const int32_t* const m = i32(clock, L"alarmMin");
    const uint8_t* const a = b8(clock, L"alarm");
    UE_LOGI("[GROUPZ] %s t=%llu: health %.1f | clock alarm %d at %d:%02d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), static_cast<double>(health), a ? (*a ? 1 : 0) : -1, h ? *h : -1, m ? *m : -1);
    if (host && t >= 100000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=groupq: held tools whose use was the holder's alone. HOST 60 s: slot 1 sent 1.5 m before it. Slot 1:
// 66 s a doohickey into its hand, 68 s its fire (its left use, which fires the laser); 72 s a lightning rod into its hand,
// 74 s its left use (a strike at its aim); 78 s a rifle into its hand, 80 s its left use. Each item's row is read off a copy
// spawned a moment here. Every peer, each 3 s from 62 s (`[GROUPQ]`): held or prop blasts made
// (host) or asked (client), and lightning strikes in the world.
bool GroupQMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "groupq";
    return v;
}
// A prop class's list_props row: the `name` its default spawn carries (a copy made and ended here).
std::wstring RowOfClass(const wchar_t* cls) {
    const CR::Resolved r = CR::ResolveClass(cls, CR::AnyFamily(), CR::Load::Immediate);
    if (r.state != CR::ClassState::Found || !r.cls) return L"";
    void* const a = E::SpawnActor(r.cls, ue_wrap::FVector{0.f, 0.f, -100000.f});
    static R::InstanceOffset s_name(L"name");
    const int32_t off = a ? s_name.Of(a) : -1;
    const std::wstring row = off >= 0 ? R::ToString(*reinterpret_cast<const R::FName*>(static_cast<const char*>(a) + off)) : L"";
    if (a) E::DestroyActor(a);
    return row;
}
void GroupQStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static int s_step = 0;
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 150.f, at.Y, at.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        static const wchar_t* const kItem[3] = {L"prop_funGun_doohickey_C", L"prop_lightningRod_C", L"prop_rifle_C"};
        static const wchar_t* const kUse[3] = {L"playerHandUse_LMB", L"playerHandUse_LMB", L"playerHandUse_LMB"};
        static const uint64_t kAt[6] = {66000u, 68000u, 72000u, 74000u, 78000u, 80000u};
        while (s_did < 6 && t >= kAt[s_did]) {
            const int k = s_did / 2;
            if (s_did % 2 == 0) {
                const std::wstring row = RowOfClass(kItem[k]);
                UE_LOGI("[GROUPQ] slot 1: %ls (row %ls) into its hand (ok=%d)", kItem[k], row.c_str(),
                        !row.empty() && coop::dev::drill_hand::TakeIntoHandNow(row.c_str(), kItem[k]) ? 1 : 0);
            } else {
                void* const held = coop::hand_item::LocalHandActor();
                ue_wrap::ParamFrame f(held ? R::FindDispatchFunctionCached(R::ClassOf(held), kUse[k]) : nullptr);
                if (f.valid()) f.Set<void*>(L"player", me);
                UE_LOGI("[GROUPQ] slot 1: its %ls's %ls (ran=%d)", kItem[k], kUse[k], f.valid() && ue_wrap::Call(held, f) ? 1 : 0);
            }
            ++s_did;
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 110000u || t < s_report) return;
    s_report = t + 3000u;
    int strikes = 0;
    for (void* o : R::FindObjectsByClass(L"lightningStrike_C"))
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) ++strikes;
    UE_LOGI("[GROUPQ] %s t=%llu: blasts made or asked %u | strikes %d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), coop::explosion_sync::PropRequestsMade(), strikes);
    if (host && t >= 100000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=groupj: a gray boar and a spooky pumpkin. HOST 60 s: a boar 6 m before it and a pumpkin 3 m before it,
// slot 1 sent 1.5 m before it. Slot 1: 70 s its take of the pumpkin (action 4, asked of the host). Every peer, each 3 s from
// 62 s (`[GROUPJ]`): the pumpkins there and the boar's place.
bool GroupJMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "groupj";
    return v;
}
void GroupJStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = at;
        s_have = true;
        const int a = SpawnStamped(L"prop_boarGray_C", ue_wrap::FVector{at.X + 600.f, at.Y, at.Z + 40.f}) ? 1 : 0;
        const int b = SpawnStamped(L"prop_spookyPumpkin_C", ue_wrap::FVector{at.X + 300.f, at.Y, at.Z + 30.f}) ? 1 : 0;
        UE_LOGI("[GROUPJ] host: laid a boar (ok=%d) and a pumpkin (ok=%d)", a, b);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 150.f, at.Y, at.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = at;
                s_have = WireNearest(L"prop_spookyPumpkin_C", ue_wrap::FVector{at.X + 300.f, at.Y, at.Z + 30.f}) != nullptr;
            }
        }
    if (!s_have) return;
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static bool s_did = false;
        if (!s_did && t >= 70000u) {
            s_did = true;
            void* const pk = WireNearest(L"prop_spookyPumpkin_C", ue_wrap::FVector{s_base.X + 300.f, s_base.Y, s_base.Z + 30.f});
            UE_LOGI("[GROUPJ] slot 1: its take of the pumpkin (ran=%d)",
                    pk && ue_wrap::prop_use::CallActionOptionIndex(pk, me, nullptr, {}, 4, nullptr) ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 110000u || t < s_report) return;
    s_report = t + 3000u;
    ue_wrap::FVector boar{};
    void* const b = WireNearest(L"prop_boarGray_C", ue_wrap::FVector{s_base.X + 600.f, s_base.Y, s_base.Z});
    E::TryGetActorLocation(b, boar);
    UE_LOGI("[GROUPJ] %s t=%llu: pumpkins %d | boar at (%.0f, %.0f, %.0f)", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), GroupACount(L"prop_spookyPumpkin_C", s_base), boar.X, boar.Y, boar.Z);
    if (host && t >= 100000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=seats: a seat's drive claimed by its sitter (coop/props/rdrone_sync). HOST 60 s: a swivel seat and a
// swing seat 3 m before it, 1 m apart, and slot 1 sent 1.5 m before them. Slot 1: 66 s its seat set to the swivel seat (as its
// sit sets it), 74 s to the swing seat, 82 s cleared. Every peer, each 3 s from 62 s (`[SEATS]`): the seats' places.
bool SeatsMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "seats";
    return v;
}
void SeatsStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    auto spot = [&](int k) { return ue_wrap::FVector{s_base.X + 300.f, s_base.Y + 100.f * static_cast<float>(k), s_base.Z + 30.f}; };
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        E::TryGetActorLocation(me, s_base);
        s_have = true;
        const int a = SpawnStamped(L"prop_seat_C", spot(0)) ? 1 : 0;
        const int b = SpawnStamped(L"prop_sitSwingSeat_C", spot(1)) ? 1 : 0;
        UE_LOGI("[SEATS] host: laid a swivel seat (ok=%d) and a swing seat (ok=%d)", a, b);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_base.X + 150.f, s_base.Y, s_base.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            if (E::TryGetActorLocation(hp->GetActor(), s_base)) s_have = WireNearest(L"prop_seat_C", spot(0)) != nullptr;
        }
    if (!s_have) return;
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        const int32_t so = R::FindPropertyOffset(R::ClassOf(me), L"sittingOn");
        static const uint64_t kAt[] = {66000u, 74000u, 82000u};
        while (s_did < 3 && t >= kAt[s_did]) {
            void* const seat = s_did == 0 ? WireNearest(L"prop_seat_C", spot(0)) : s_did == 1 ? WireNearest(L"prop_sitSwingSeat_C", spot(1)) : nullptr;
            if (so >= 0) *reinterpret_cast<void**>(static_cast<char*>(me) + so) = seat;
            UE_LOGI("[SEATS] slot 1: its seat set to %s (ok=%d)", s_did == 0 ? "the swivel seat" : s_did == 1 ? "the swing seat" : "none",
                    so >= 0 ? 1 : 0);
            ++s_did;
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 100000u || t < s_report) return;
    s_report = t + 3000u;
    ue_wrap::FVector a{}, b{};
    E::TryGetActorLocation(WireNearest(L"prop_seat_C", spot(0)), a);
    E::TryGetActorLocation(WireNearest(L"prop_sitSwingSeat_C", spot(1)), b);
    UE_LOGI("[SEATS] %s t=%llu: swivel seat (%.0f, %.0f, %.0f) | swing seat (%.0f, %.0f, %.0f)", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), a.X, a.Y, a.Z, b.X, b.Y, b.Z);
    if (host && t >= 94000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=physgun: a prop a client's physgun holds is that client's to sync (coop/props/rdrone_sync). HOST 60 s:
// a box 3 m before it, slot 1 sent 1.5 m before it. Slot 1: 66 s a physgun into its hand, 68 s its pickup set to the box (as
// its grab sets it), 70 s the box moved 1 m up on its copy, 80 s its pickup cleared. A soft physgun 1.5 m aside of the box:
// slot 1 charges its copy at 72 s (refused), the host its own at 84 s; slot 1 takes a soft physgun into its hand at 86 s and
// charges it at 88 s. Every peer, each 3 s from 62 s (`[PHYSGUN]`): the box's place, the soft physguns and gravity guns there.
bool PhysgunMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "physgun";
    return v;
}
void PhysgunStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    const auto spot = [&]() { return ue_wrap::FVector{s_base.X + 300.f, s_base.Y, s_base.Z + 30.f}; };
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        E::TryGetActorLocation(me, s_base);
        s_have = true;
        void* const box = R::FindClass(L"prop_box_C");
        UE_LOGI("[PHYSGUN] host: laid a box (ok=%d) and a soft physgun (ok=%d)", box && E::SpawnActor(box, spot()) ? 1 : 0,
                SpawnStamped(L"prop_physgun_soft_C", ue_wrap::FVector{s_base.X + 300.f, s_base.Y + 150.f, s_base.Z + 30.f}) ? 1 : 0);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_base.X + 150.f, s_base.Y, s_base.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid())
            if (E::TryGetActorLocation(hp->GetActor(), s_base)) s_have = WireNearest(L"prop_box_C", spot()) != nullptr;
    if (!s_have) return;
    void* const box = WireNearest(L"prop_box_C", spot());
    const auto charge = [&](const char* who) {
        void* const soft = WireNearest(L"prop_physgun_soft_C", ue_wrap::FVector{s_base.X + 300.f, s_base.Y + 150.f, s_base.Z + 30.f});
        void* const f = soft ? R::FindDispatchFunction(R::ClassOf(soft), L"microwaveElec", nullptr) : nullptr;
        alignas(16) unsigned char parms[256] = {};
        if (f) R::CallFunction(soft, f, parms);
        UE_LOGI("[PHYSGUN] %s: charged its soft physgun (ok=%d)", who, f ? 1 : 0);
    };
    static bool s_charged = false;
    if (host && !s_charged && t >= 84000u) {
        s_charged = true;
        charge("host");
    }
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        if (!s_charged && t >= 72000u) {
            s_charged = true;
            charge("slot 1");
        }
        void* const gun = coop::hand_item::LocalHandActor();
        const int32_t po = gun ? R::FindPropertyOffset(R::ClassOf(gun), L"objectPickup") : -1;
        if (s_did == 0 && t >= 66000u) {
            s_did = 1;
            UE_LOGI("[PHYSGUN] slot 1: a physgun into its hand (ok=%d)",
                    coop::dev::drill_hand::TakeIntoHandNow(L"physgun", L"prop_physgun_C") ? 1 : 0);
        }
        if (s_did == 1 && t >= 68000u) {
            s_did = 2;
            if (po >= 0) *reinterpret_cast<void**>(static_cast<char*>(gun) + po) = box;
            UE_LOGI("[PHYSGUN] slot 1: its pickup set to the box (ok=%d)", po >= 0 && box ? 1 : 0);
        }
        if (s_did == 2 && t >= 70000u) {
            s_did = 3;
            ue_wrap::FVector at{};
            const bool ok = box && E::TryGetActorLocation(box, at) && E::SetActorLocation(box, ue_wrap::FVector{at.X, at.Y, at.Z + 100.f});
            UE_LOGI("[PHYSGUN] slot 1: the box moved up 1 m on its copy (ok=%d)", ok ? 1 : 0);
        }
        if (s_did == 3 && t >= 80000u) {
            s_did = 4;
            if (po >= 0) *reinterpret_cast<void**>(static_cast<char*>(gun) + po) = nullptr;
            UE_LOGI("[PHYSGUN] slot 1: its pickup cleared");
        }
        if (s_did == 4 && t >= 86000u) {
            s_did = 5;
            const std::wstring row = RowOfClass(L"prop_physgun_soft_C");
            UE_LOGI("[PHYSGUN] slot 1: a soft physgun into its hand (ok=%d)",
                    !row.empty() && coop::dev::drill_hand::TakeIntoHandNow(row.c_str(), L"prop_physgun_soft_C") ? 1 : 0);
        }
        if (s_did == 5 && t >= 88000u) {
            s_did = 6;
            void* const held = coop::hand_item::LocalHandActor();
            void* const f = held ? R::FindDispatchFunction(R::ClassOf(held), L"microwaveElec", nullptr) : nullptr;
            alignas(16) unsigned char parms[256] = {};
            if (f) R::CallFunction(held, f, parms);
            UE_LOGI("[PHYSGUN] slot 1: charged the soft physgun in its hand (ok=%d)", f ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 108000u || t < s_report) return;
    s_report = t + 3000u;
    ue_wrap::FVector at{};
    E::TryGetActorLocation(box, at);
    UE_LOGI("[PHYSGUN] %s t=%llu: box at (%.0f, %.0f, %.0f) | soft %d gravgun %d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), at.X, at.Y, at.Z, GroupACount(L"prop_physgun_soft_C", s_base),
            GroupACount(L"prop_gravgun_C", s_base));
    if (host && t >= 102000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=births2: a held tool's or a verb's births. HOST 60 s: a rolling snowball 3 m before it, slot 1 sent
// 1.5 m before it. Slot 1: 66 s a garbage gun into its hand, 68 s its LMB; 72 s a star spawner into its hand, 74 s its LMB;
// 78 s its snowman of the snowball (action 4); 100 s a garbage gun into its hand again, 102 s its LMB. Every peer, each 3 s from
// 62 s (`[BIRTHS2]`): the clumps within 30 m, the stars, snowballs and snowmen there.
bool Births2Mode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "births2";
    return v;
}
void Births2Step(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    const auto spot = [&]() { return ue_wrap::FVector{s_base.X + 300.f, s_base.Y, s_base.Z + 30.f}; };
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        E::TryGetActorLocation(me, s_base);
        s_have = true;
        UE_LOGI("[BIRTHS2] host: laid a snowball (ok=%d)", SpawnStamped(L"prop_snowballRoll_C", spot()) ? 1 : 0);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_base.X + 150.f, s_base.Y, s_base.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid())
            if (E::TryGetActorLocation(hp->GetActor(), s_base)) s_have = WireNearest(L"prop_snowballRoll_C", spot()) != nullptr;
    if (!s_have) return;
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        const auto take = [&](const wchar_t* cls) {
            const std::wstring row = RowOfClass(cls);
            return !row.empty() && coop::dev::drill_hand::TakeIntoHandNow(row.c_str(), cls);
        };
        if (s_did == 0 && t >= 66000u) {
            s_did = 1;
            UE_LOGI("[BIRTHS2] slot 1: a garbage gun into its hand (ok=%d)", take(L"prop_garbageGun_C") ? 1 : 0);
        }
        if (s_did == 1 && t >= 68000u) {
            s_did = 2;
            UE_LOGI("[BIRTHS2] slot 1: its garbage gun's LMB (ran=%d)",
                    CallPlayer(coop::hand_item::LocalHandActor(), L"playerHandUse_LMB", me) ? 1 : 0);
        }
        if (s_did == 2 && t >= 72000u) {
            s_did = 3;
            UE_LOGI("[BIRTHS2] slot 1: a star spawner into its hand (ok=%d)", take(L"prop_ceilingstarsspawn_C") ? 1 : 0);
        }
        if (s_did == 3 && t >= 74000u) {
            s_did = 4;
            UE_LOGI("[BIRTHS2] slot 1: its star spawner's LMB (ran=%d)",
                    CallPlayer(coop::hand_item::LocalHandActor(), L"playerHandUse_LMB", me) ? 1 : 0);
        }
        if (s_did == 4 && t >= 78000u) {
            s_did = 5;
            void* const ball = WireNearest(L"prop_snowballRoll_C", spot());
            UE_LOGI("[BIRTHS2] slot 1: its snowman of the snowball (ran=%d)",
                    ball && ue_wrap::prop_use::CallActionOptionIndex(ball, me, nullptr, {}, 4, nullptr) ? 1 : 0);
        }
        if (s_did == 5 && t >= 100000u) {
            s_did = 6;
            UE_LOGI("[BIRTHS2] slot 1: a garbage gun into its hand again (ok=%d)", take(L"prop_garbageGun_C") ? 1 : 0);
        }
        if (s_did == 6 && t >= 102000u) {
            s_did = 7;
            UE_LOGI("[BIRTHS2] slot 1: its garbage gun's second LMB (ran=%d)",
                    CallPlayer(coop::hand_item::LocalHandActor(), L"playerHandUse_LMB", me) ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 116000u || t < s_report) return;
    s_report = t + 3000u;
    int clumps = 0;
    for (void* o : R::FindObjectsByClass(L"prop_garbageClump_C")) {
        ue_wrap::FVector q{};
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") && E::TryGetActorLocation(o, q) &&
            (q.X - s_base.X) * (q.X - s_base.X) + (q.Y - s_base.Y) * (q.Y - s_base.Y) < 3000.f * 3000.f)
            ++clumps;
    }
    UE_LOGI("[BIRTHS2] %s t=%llu: clumps %d | stars %d | snowballs %d | snowmen %d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), clumps,
            GroupACount(L"ceilingstars_C", s_base), GroupACount(L"prop_snowballRoll_C", s_base), GroupACount(L"snowman_C", s_base));
    if (host && t >= 112000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=states: a gas tank's fill, a glowstick's colour and a wind machine's wind. HOST 60 s: a gas tank,
// a colourable glowstick and a wind machine 3 m before it, 1 m apart, slot 1 sent 1.5 m before them; 62 s its tank's fuel set
// to 500. Slot 1: 66 s a gas can into its hand, 68 s its fill from the tank; 72 s the glowstick's colour picked red; 76 s
// the wind machine's colour picked (0.8, 0.6, 0). Every peer, each 3 s from 62 s (`[STATES]`): the tank's fuel, the
// glowstick's hsv and the world's wind.
bool StatesMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "states";
    return v;
}
bool StatesPick(void* a, float r, float g, float b) {
    void* const fn = a ? R::FindDispatchFunctionCached(R::ClassOf(a), L"intComs_applyColor") : nullptr;
    ue_wrap::ParamFrame f(fn);
    const float color[4] = {r, g, b, 1.f};
    return fn && f.valid() && f.SetRaw(L"color", color, sizeof(color)) && ue_wrap::Call(a, f);
}
float StatesFloat(void* a, const wchar_t* field) {
    const int32_t off = a ? R::FindPropertyOffset(R::ClassOf(a), field) : -1;
    return off >= 0 ? *reinterpret_cast<const float*>(static_cast<const char*>(a) + off) : -1.f;
}
void* StatesObj(void* a, const wchar_t* field) {
    const int32_t off = a ? R::FindPropertyOffset(R::ClassOf(a), field) : -1;
    return off >= 0 ? *reinterpret_cast<void* const*>(static_cast<const char*>(a) + off) : nullptr;
}
void StatesStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    const auto spot = [&](int k) { return ue_wrap::FVector{s_base.X + 300.f, s_base.Y + 100.f * static_cast<float>(k), s_base.Z + 30.f}; };
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        E::TryGetActorLocation(me, s_base);
        s_have = true;
        const int a = SpawnStamped(L"prop_firetankGastank_C", spot(0)) ? 1 : 0;
        const int b = SpawnStamped(L"prop_glowstick_col_C", spot(1)) ? 1 : 0;
        const int c = SpawnStamped(L"prop_winder_C", spot(2)) ? 1 : 0;
        UE_LOGI("[STATES] host: laid a gas tank (ok=%d), a glowstick (ok=%d) and a wind machine (ok=%d)", a, b, c);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_base.X + 150.f, s_base.Y, s_base.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (host && s_step == 1 && t >= 62000u) {
        s_step = 2;
        void* const tank = WireNearest(L"prop_firetankGastank_C", spot(0));
        const int32_t off = tank ? R::FindPropertyOffset(R::ClassOf(tank), L"fuel") : -1;
        if (off >= 0) *reinterpret_cast<float*>(static_cast<char*>(tank) + off) = 500.f;
        UE_LOGI("[STATES] host: its tank's fuel set to 500 (ok=%d)", off >= 0 ? 1 : 0);
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid())
            if (E::TryGetActorLocation(hp->GetActor(), s_base)) s_have = WireNearest(L"prop_winder_C", spot(2)) != nullptr;
    if (!s_have) return;
    void* const tank = WireNearest(L"prop_firetankGastank_C", spot(0));
    void* const glow = WireNearest(L"prop_glowstick_col_C", spot(1));
    void* const wind = WireNearest(L"prop_winder_C", spot(2));
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        if (s_did == 0 && t >= 66000u) {
            s_did = 1;
            const std::wstring row = RowOfClass(L"prop_gascan_C");
            const float none = 0.f;
            UE_LOGI("[STATES] slot 1: a gas can into its hand (ok=%d)",
                    !row.empty() && coop::dev::drill_hand::TakeIntoHandNow(row.c_str(), L"prop_gascan_C", &none) ? 1 : 0);
        }
        if (s_did == 1 && t >= 68000u) {
            s_did = 2;
            ue_wrap::FVector at{};
            E::TryGetActorLocation(tank, at);
            const bool ran = tank && ue_wrap::prop_use::CallPlayerUsedOn(tank, me, E::RootComponentOf(tank), at, nullptr,
                                                                         coop::hand_item::LocalHandActor(), R::FName{});
            UE_LOGI("[STATES] slot 1: its fill from the tank (ran=%d, its tank's fuel now %.1f)", ran ? 1 : 0, StatesFloat(tank, L"fuel"));
        }
        if (s_did == 2 && t >= 72000u) {
            s_did = 3;
            UE_LOGI("[STATES] slot 1: the glowstick picked red (ran=%d)", StatesPick(glow, 1.f, 0.f, 0.f) ? 1 : 0);
        }
        if (s_did == 3 && t >= 76000u) {
            s_did = 4;
            UE_LOGI("[STATES] slot 1: the wind machine picked (0.8, 0.6, 0) (ran=%d)", StatesPick(wind, 0.8f, 0.6f, 0.f) ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 100000u || t < s_report) return;
    s_report = t + 3000u;
    const int32_t ho = glow ? R::FindPropertyOffset(R::ClassOf(glow), L"hsv") : -1;
    const float* const hsv = ho >= 0 ? reinterpret_cast<const float*>(static_cast<const char*>(glow) + ho) : nullptr;
    void* const dw = StatesObj(StatesObj(wind, L"gamemode"), L"directionalWind");
    UE_LOGI("[STATES] %s t=%llu: tank fuel %.1f | glow hsv (%.1f, %.2f, %.2f) | wind strength %.2f speed %.2f", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), StatesFloat(tank, L"fuel"), hsv ? hsv[0] : -1.f, hsv ? hsv[1] : -1.f,
            hsv ? hsv[2] : -1.f, StatesFloat(dw, L"windStrength_total"), StatesFloat(dw, L"windSpeed_total"));
    if (host && t >= 94000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=tools2: a cookinator's shot, a party demon's hit and a server breaker. HOST 60 s: a raw patty and a
// party demon 3 m before it, 1 m apart, slot 1 sent 1.5 m before them; 86 s slot 1 sent 1.5 m from the nearest server box.
// Slot 1: 66 s a cookinator into its hand, 68 s its shot at the patty; 72 s its hit of the demon (addDamage 10); 94 s a
// server breaker into its hand, 96 s its look set on the box and its right use.
// Every peer, each 3 s from 62 s (`[TOOLS2]`): the food at the patty's place, the demon's flame and the box's broken flag.
bool Tools2Mode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "tools2";
    return v;
}
void* Tools2NearestOf(const wchar_t* cls, const ue_wrap::FVector& at, float within) {
    void* best = nullptr;
    float bd = within * within;
    for (void* o : R::FindObjectsByClass(cls)) {
        ue_wrap::FVector q{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
        const float d = (q.X - at.X) * (q.X - at.X) + (q.Y - at.Y) * (q.Y - at.Y) + (q.Z - at.Z) * (q.Z - at.Z);
        if (d < bd) {
            bd = d;
            best = o;
        }
    }
    return best;
}
void Tools2Step(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    const auto spot = [&](int k) { return ue_wrap::FVector{s_base.X + 300.f, s_base.Y + 100.f * static_cast<float>(k), s_base.Z + 30.f}; };
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        E::TryGetActorLocation(me, s_base);
        s_have = true;
        const int a = SpawnStamped(L"prop_cookingFood_rawPatty_C", spot(0)) ? 1 : 0;
        const int b = SpawnStamped(L"prop_partydemon_C", spot(1)) ? 1 : 0;
        UE_LOGI("[TOOLS2] host: laid a raw patty (ok=%d) and a party demon (ok=%d)", a, b);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_base.X + 150.f, s_base.Y, s_base.Z + 20.f}, ue_wrap::FRotator{});
    }
    static void* s_box = nullptr;
    if (s_have && !s_box) s_box = Tools2NearestOf(L"serverBox_C", s_base, 1.0e6f);
    if (host && s_step == 1 && t >= 86000u) {
        s_step = 2;
        ue_wrap::FVector at{};
        const bool ok = s_box && E::TryGetActorLocation(s_box, at) &&
                        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 150.f, at.Y, at.Z + 20.f}, ue_wrap::FRotator{});
        UE_LOGI("[TOOLS2] host: slot 1 sent 1.5 m from the nearest server box (ok=%d)", ok ? 1 : 0);
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid())
            if (E::TryGetActorLocation(hp->GetActor(), s_base)) s_have = WireNearest(L"prop_partydemon_C", spot(1)) != nullptr;
    if (!s_have) return;
    void* const demon = WireNearest(L"prop_partydemon_C", spot(1));
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        const auto take = [&](const wchar_t* cls) {
            const std::wstring row = RowOfClass(cls);
            return !row.empty() && coop::dev::drill_hand::TakeIntoHandNow(row.c_str(), cls);
        };
        if (s_did == 0 && t >= 66000u) {
            s_did = 1;
            UE_LOGI("[TOOLS2] slot 1: a cookinator into its hand (ok=%d)", take(L"prop_cookinator_C") ? 1 : 0);
        }
        if (s_did == 1 && t >= 68000u) {
            s_did = 2;
            void* const gun = coop::hand_item::LocalHandActor();
            void* const patty = Tools2NearestOf(L"prop_cookingFood_rawPatty_C", spot(0), 150.f);
            ue_wrap::FVector at{};
            E::TryGetActorLocation(patty, at);
            void* const fn = gun ? R::FindDispatchFunctionCached(R::ClassOf(gun), L"fired") : nullptr;
            ue_wrap::ParamFrame f(fn);
            const bool ran = fn && f.valid() && patty &&
                             ue_wrap::hit_result::Write(f, L"hit", patty, E::RootComponentOf(patty), at) && ue_wrap::Call(gun, f);
            UE_LOGI("[TOOLS2] slot 1: its cookinator's shot at the patty (ran=%d)", ran ? 1 : 0);
        }
        if (s_did == 2 && t >= 72000u) {
            s_did = 3;
            void* const fn = demon ? R::FindDispatchFunctionCached(R::ClassOf(demon), L"addDamage") : nullptr;
            ue_wrap::ParamFrame f(fn);
            const bool ran = fn && f.valid() && f.Set<float>(L"damage", 10.f) && ue_wrap::Call(demon, f);
            UE_LOGI("[TOOLS2] slot 1: its hit of the party demon (ran=%d)", ran ? 1 : 0);
        }
        if (s_did == 3 && t >= 94000u) {
            s_did = 4;
            ue_wrap::FVector at{};
            E::TryGetActorLocation(s_box, at);
            const bool held = take(L"prop_serverBreaker_C");
            const bool look = s_box && ue_wrap::hit_result::WriteField(me, L"hitResult", s_box, E::RootComponentOf(s_box), at);
            UE_LOGI("[TOOLS2] slot 1: a server breaker into its hand (ok=%d), its look on the box (ok=%d)", held ? 1 : 0, look ? 1 : 0);
        }
        if (s_did == 4 && t >= 96000u) {
            s_did = 5;
            ue_wrap::FVector at{};
            E::TryGetActorLocation(s_box, at);
            const bool look = s_box && ue_wrap::hit_result::WriteField(me, L"hitResult", s_box, E::RootComponentOf(s_box), at);
            UE_LOGI("[TOOLS2] slot 1: its server breaker's right use, its look on the box again (ok=%d) (ran=%d)", look ? 1 : 0,
                    CallPlayer(coop::hand_item::LocalHandActor(), L"playerHandUse_RMB", me) ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 116000u || t < s_report) return;
    s_report = t + 3000u;
    void* const food = Tools2NearestOf(L"prop_food_C", spot(0), 150.f);
    ue_wrap::prop::FireState fire{};
    ue_wrap::prop::ReadPropFire(demon, fire);
    UE_LOGI("[TOOLS2] %s t=%llu: food %ls | demon burning %d | box broken %d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), food ? R::ToString(R::NameOf(R::ClassOf(food))).c_str() : L"none",
            fire.burning ? 1 : 0, s_box && ue_wrap::serverbox::ReadIsBroken(s_box) ? 1 : 0);
    if (host && t >= 112000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=bowls: an open container's glue of what lies in it. HOST 60 s: a large bowl 3 m before it, slot 1
// sent 1.5 m before it; 64 s a raw patty laid in the bowl; 72 s the bowl moved 1 m aside on the host's copy. Slot 1: 80 s a
// physgun into its hand, 82 s its pickup set to the bowl, 84 s the bowl moved 1 m along x on its copy, 94 s its pickup cleared.
// Every peer, each 3 s from 62 s (`[BOWLS]`): the bowl's and the patty's places and whether the patty is attached.
bool BowlsMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "bowls";
    return v;
}
void BowlsStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    const auto spot = [&]() { return ue_wrap::FVector{s_base.X + 300.f, s_base.Y, s_base.Z + 10.f}; };
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        E::TryGetActorLocation(me, s_base);
        s_have = true;
        const ue_wrap::FVector at = spot();
        const int a = SpawnStamped(L"prop_openContainer_bowl_L_C", at) ? 1 : 0;
        UE_LOGI("[BOWLS] host: laid a bowl (ok=%d)", a);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_base.X + 150.f, s_base.Y, s_base.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid())
            if (E::TryGetActorLocation(hp->GetActor(), s_base))
                s_have = Tools2NearestOf(L"prop_openContainer_bowl_L_C", spot(), 400.f) != nullptr;
    if (!s_have) return;
    static void* s_bowl = nullptr;
    static void* s_patty = nullptr;
    if (!s_bowl || !R::IsLive(s_bowl)) s_bowl = Tools2NearestOf(L"prop_openContainer_bowl_L_C", spot(), 600.f);
    if (!s_patty || !R::IsLive(s_patty)) s_patty = Tools2NearestOf(L"prop_cookingFood_rawPatty_C", spot(), 600.f);
    if (host && s_step == 1 && t >= 64000u) {
        s_step = 2;
        ue_wrap::FVector at{};
        const bool ok = s_bowl && E::TryGetActorLocation(s_bowl, at) &&
                        SpawnStamped(L"prop_cookingFood_rawPatty_C", ue_wrap::FVector{at.X, at.Y, at.Z + 8.f});
        UE_LOGI("[BOWLS] host: laid a patty in the bowl (ok=%d)", ok ? 1 : 0);
    }
    if (host && s_step == 2 && t >= 72000u) {
        s_step = 3;
        ue_wrap::FVector at{};
        const bool ok = s_bowl && E::TryGetActorLocation(s_bowl, at) && E::SetActorLocation(s_bowl, ue_wrap::FVector{at.X, at.Y + 100.f, at.Z + 5.f});
        UE_LOGI("[BOWLS] host: the bowl moved 1 m aside (ok=%d)", ok ? 1 : 0);
    }
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        void* const gun = coop::hand_item::LocalHandActor();
        const int32_t po = gun ? R::FindPropertyOffset(R::ClassOf(gun), L"objectPickup") : -1;
        if (s_did == 0 && t >= 80000u) {
            s_did = 1;
            UE_LOGI("[BOWLS] slot 1: a physgun into its hand (ok=%d)",
                    coop::dev::drill_hand::TakeIntoHandNow(L"physgun", L"prop_physgun_C") ? 1 : 0);
        }
        if (s_did == 1 && t >= 82000u) {
            s_did = 2;
            if (po >= 0) *reinterpret_cast<void**>(static_cast<char*>(gun) + po) = s_bowl;
            UE_LOGI("[BOWLS] slot 1: its pickup set to the bowl (ok=%d)", po >= 0 && s_bowl ? 1 : 0);
        }
        if (s_did == 2 && t >= 84000u) {
            s_did = 3;
            ue_wrap::FVector at{};
            const bool ok = s_bowl && E::TryGetActorLocation(s_bowl, at) && E::SetActorLocation(s_bowl, ue_wrap::FVector{at.X + 100.f, at.Y, at.Z + 2.f});
            UE_LOGI("[BOWLS] slot 1: the bowl moved 1 m on along x on its copy (ok=%d)", ok ? 1 : 0);
        }
        if (s_did == 3 && t >= 94000u) {
            s_did = 4;
            if (po >= 0) *reinterpret_cast<void**>(static_cast<char*>(gun) + po) = nullptr;
            UE_LOGI("[BOWLS] slot 1: its pickup cleared");
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 110000u || t < s_report) return;
    s_report = t + 3000u;
    ue_wrap::FVector a{}, b{};
    E::TryGetActorLocation(s_bowl, a);
    E::TryGetActorLocation(s_patty, b);
    void* parent = nullptr;
    const bool glued = s_patty && R::IsLive(s_patty) && E::GetAttachParentActor(s_patty, parent) && parent != nullptr;
    UE_LOGI("[BOWLS] %s t=%llu: bowl (%.0f, %.0f, %.0f) | patty (%.0f, %.0f, %.0f) glued %d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), a.X, a.Y, a.Z, b.X, b.Y, b.Z, glued ? 1 : 0);
    if (host && t >= 106000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=misc: a yogurt's open, a librarian's light, the car keys' alarm and a gas bottle's spill. HOST 60 s:
// a yogurt, a librarian and a gas bottle 3 m before it, 1 m apart, slot 1 sent 1.5 m before them; 80 s its gas bottle's
// break (its `broken`); 92 s its car's alarm. Slot 1: 66 s its open of the yogurt (action 4); 70 s its light of the
// librarian (attemptIgnite); 86 s its car's alarm. Every peer, each 3 s from 62 s (`[MISC]`): the yogurt's open, cap and
// uses, the librarian's light and seconds.
bool MiscMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "misc";
    return v;
}
void MiscStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    const auto spot = [&](int k) { return ue_wrap::FVector{s_base.X + 300.f, s_base.Y + 100.f * static_cast<float>(k), s_base.Z + 30.f}; };
    const auto run0 = [](void* a, const wchar_t* fn) {
        ue_wrap::ParamFrame f(a ? R::FindDispatchFunctionCached(R::ClassOf(a), fn) : nullptr);
        return f.valid() && ue_wrap::Call(a, f);
    };
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        E::TryGetActorLocation(me, s_base);
        s_have = true;
        const int a = SpawnStamped(L"prop_arirGamerYogur_C", spot(0)) ? 1 : 0;
        const int b = SpawnStamped(L"prop_librarian_C", spot(1)) ? 1 : 0;
        const int c = SpawnStamped(L"prop_gasBottle_C", spot(2)) ? 1 : 0;
        UE_LOGI("[MISC] host: laid a yogurt (ok=%d), a librarian (ok=%d) and a gas bottle (ok=%d)", a, b, c);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_base.X + 150.f, s_base.Y, s_base.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid())
            if (E::TryGetActorLocation(hp->GetActor(), s_base)) s_have = WireNearest(L"prop_librarian_C", spot(1)) != nullptr;
    if (!s_have) return;
    void* const yog = WireNearest(L"prop_arirGamerYogur_C", spot(0));
    void* const lib = WireNearest(L"prop_librarian_C", spot(1));
    if (host && s_step == 1 && t >= 80000u) {
        s_step = 2;
        void* const gas = WireNearest(L"prop_gasBottle_C", spot(2));
        UE_LOGI("[MISC] host: its gas bottle's break (ran=%d)", run0(gas, L"broken") ? 1 : 0);
    }
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        if (s_did == 0 && t >= 66000u) {
            s_did = 1;
            UE_LOGI("[MISC] slot 1: its open of the yogurt (ran=%d)",
                    yog && ue_wrap::prop_use::CallActionOptionIndex(yog, me, nullptr, {}, 4, nullptr) ? 1 : 0);
        }
        if (s_did == 1 && t >= 70000u) {
            s_did = 2;
            UE_LOGI("[MISC] slot 1: its light of the librarian (ran=%d)", run0(lib, L"attemptIgnite") ? 1 : 0);
        }
        if (s_did == 2 && t >= 86000u) {
            s_did = 3;
            void* car = nullptr;
            for (void* g : R::FindObjectsByClass(L"mainGamemode_C")) {
                const int32_t off = g && R::IsLive(g) ? R::FindPropertyOffset(R::ClassOf(g), L"car") : -1;
                if (off >= 0 && !R::NameStartsWith(R::NameOf(g), L"Default__")) car = *reinterpret_cast<void**>(static_cast<char*>(g) + off);
            }
            UE_LOGI("[MISC] slot 1: its car's alarm (ran=%d)", car && run0(car, L"alarm") ? 1 : 0);
        }
    }
    if (host && s_step == 2 && t >= 92000u) {
        s_step = 3;
        void* car = nullptr;
        for (void* g : R::FindObjectsByClass(L"mainGamemode_C")) {
            const int32_t off = g && R::IsLive(g) ? R::FindPropertyOffset(R::ClassOf(g), L"car") : -1;
            if (off >= 0 && !R::NameStartsWith(R::NameOf(g), L"Default__")) car = *reinterpret_cast<void**>(static_cast<char*>(g) + off);
        }
        UE_LOGI("[MISC] host: its car's alarm (ran=%d)", car && run0(car, L"alarm") ? 1 : 0);
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 100000u || t < s_report) return;
    s_report = t + 3000u;
    const auto i32 = [](void* a, const wchar_t* f) {
        const int32_t off = a ? R::FindPropertyOffset(R::ClassOf(a), f) : -1;
        return off >= 0 ? *reinterpret_cast<const int32_t*>(static_cast<const char*>(a) + off) : -1;
    };
    const auto b8 = [](void* a, const wchar_t* f) {
        const int32_t off = a ? R::FindPropertyOffset(R::ClassOf(a), f) : -1;
        return off >= 0 ? static_cast<int>(*(static_cast<const uint8_t*>(a) + off)) : -1;
    };
    UE_LOGI("[MISC] %s t=%llu: yogurt open %d cap %d uses %d | librarian lig %d secs %d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), b8(yog, L"open"), b8(yog, L"cap"), i32(yog, L"uses"), b8(lib, L"lig"),
            i32(lib, L"secs"));
    if (host && t >= 96000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=guns: a zero-g gun's and a disintegrator's shot at a shared box. HOST 60 s: two boxes 3 m before it,
// 1 m apart, slot 1 sent 1.5 m before them. Slot 1: 66 s a zero-g gun into its hand, 68 s its look on the first box, 69 s
// its shot; 76 s a disintegrator into its hand, 78 s its look on the second box, 79 s its shot. Every peer, each 2 s from
// 62 s (`[GUNS]`): the first box's height and whether a zero-g component is on it, and whether the second box stands.
bool GunsMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "guns";
    return v;
}
void GunsStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    const auto spot = [&](int k) { return ue_wrap::FVector{s_base.X + 300.f, s_base.Y + 100.f * static_cast<float>(k), s_base.Z + 30.f}; };
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        E::TryGetActorLocation(me, s_base);
        s_have = true;
        const int a = SpawnStamped(L"prop_box_C", spot(0)) ? 1 : 0;
        const int b = SpawnStamped(L"prop_box_C", spot(1)) ? 1 : 0;
        UE_LOGI("[GUNS] host: laid two boxes (ok=%d, %d)", a, b);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_base.X + 150.f, s_base.Y, s_base.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid())
            if (E::TryGetActorLocation(hp->GetActor(), s_base)) s_have = Tools2NearestOf(L"prop_box_C", spot(1), 150.f) != nullptr;
    if (!s_have) return;
    static void* s_a = nullptr;
    static void* s_b = nullptr;
    if (!s_a) s_a = Tools2NearestOf(L"prop_box_C", spot(0), 80.f);
    if (!s_b) s_b = Tools2NearestOf(L"prop_box_C", spot(1), 80.f);
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        const auto take = [&](const wchar_t* cls) {
            const std::wstring row = RowOfClass(cls);
            return !row.empty() && coop::dev::drill_hand::TakeIntoHandNow(row.c_str(), cls);
        };
        const auto look = [&](void* at) {
            ue_wrap::FVector eye{}, to{};
            const bool ok = at && R::IsLive(at) && E::ReadMainPlayerCameraLocation(me, eye) && E::TryGetActorLocation(at, to);
            if (ok) E::SetControlRotation(E::GetController(me), coop::director::LookAt(eye, to));
            return ok;
        };
        static const uint64_t kAt[] = {66000u, 68000u, 69000u, 76000u, 78000u, 79000u};
        if (s_did < 6 && t >= kAt[s_did]) {
            const int k = s_did++;
            if (k == 0) UE_LOGI("[GUNS] slot 1: a zero-g gun into its hand (ok=%d)", take(L"prop_zerogun_C") ? 1 : 0);
            if (k == 1) UE_LOGI("[GUNS] slot 1: its look on the first box (ok=%d)", look(s_a) ? 1 : 0);
            if (k == 2 || k == 5)
                UE_LOGI("[GUNS] slot 1: its shot (ran=%d)", CallPlayer(coop::hand_item::LocalHandActor(), L"playerHandUse_LMB", me) ? 1 : 0);
            if (k == 3) UE_LOGI("[GUNS] slot 1: a disintegrator into its hand (ok=%d)", take(L"prop_arirDisint_C") ? 1 : 0);
            if (k == 4) UE_LOGI("[GUNS] slot 1: its look on the second box (ok=%d)", look(s_b) ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 100000u || t < s_report) return;
    s_report = t + 2000u;
    ue_wrap::FVector a{};
    const bool aLive = s_a && R::IsLive(s_a) && E::TryGetActorLocation(s_a, a);
    int zerog = 0;
    for (void* c : R::FindObjectsByClass(L"comp_zerog_C"))
        if (c && R::IsLive(c) && R::OuterOf(c) == s_a) ++zerog;
    UE_LOGI("[GUNS] %s t=%llu: first box z %.0f (live %d) zero-g %d | second box live %d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), a.Z, aLive ? 1 : 0, zerog, s_b && R::IsLive(s_b) ? 1 : 0);
    if (host && t >= 96000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=stars: a star spawner's ceiling stars. Slot 1: 66 s itself moved 1.5 m from the nearest server box,
// 68 s a star spawner into its hand, 70 s its look set on the box and its left use. Every peer, each 3 s from 62 s
// (`[STARS]`): the ceiling stars within 4 m of that box.
bool StarsMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "stars";
    return v;
}
void StarsStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static void* s_box = nullptr;
    static ue_wrap::FVector s_at{};
    if (!s_box) {
        ue_wrap::FVector base{};
        if (!E::TryGetActorLocation(me, base)) return;
        s_box = Tools2NearestOf(L"serverBox_C", base, 1.0e6f);
        if (!s_box || !E::TryGetActorLocation(s_box, s_at)) return;
    }
    if (host && t >= 60000u) {
        static bool s_sent = false;
        if (!s_sent) {
            s_sent = true;
            UE_LOGI("[STARS] host: slot 1 sent 1.5 m from the nearest server box (ok=%d)",
                    coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_at.X + 150.f, s_at.Y, s_at.Z + 20.f}, ue_wrap::FRotator{}) ? 1 : 0);
        }
    }
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        if (s_did == 0 && t >= 68000u) {
            s_did = 1;
            const std::wstring row = RowOfClass(L"prop_ceilingstarsspawn_C");
            UE_LOGI("[STARS] slot 1: a star spawner into its hand (ok=%d)",
                    !row.empty() && coop::dev::drill_hand::TakeIntoHandNow(row.c_str(), L"prop_ceilingstarsspawn_C") ? 1 : 0);
        }
        if (s_did == 1 && t >= 70000u) {
            s_did = 2;
            const bool look = ue_wrap::hit_result::WriteField(me, L"hitResult", s_box, E::RootComponentOf(s_box),
                                                              ue_wrap::FVector{s_at.X, s_at.Y, s_at.Z + 40.f});
            UE_LOGI("[STARS] slot 1: its look on the box (ok=%d) and its left use (ran=%d)", look ? 1 : 0,
                    CallPlayer(coop::hand_item::LocalHandActor(), L"playerHandUse_LMB", me) ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 100000u || t < s_report) return;
    s_report = t + 3000u;
    int n = 0;
    for (void* o : R::FindObjectsByClass(L"ceilingstars_C")) {
        ue_wrap::FVector q{};
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") && E::TryGetActorLocation(o, q) &&
            (q.X - s_at.X) * (q.X - s_at.X) + (q.Y - s_at.Y) * (q.Y - s_at.Y) < 400.f * 400.f)
            ++n;
    }
    UE_LOGI("[STARS] %s t=%llu: ceiling stars %d", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), n);
    if (host && t >= 92000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=remote: a TV remote's press of a desk lamp from 10 m. HOST 60 s: a desk lamp 3 m before it, slot 1
// sent 10 m before it. Slot 1: 66 s a TV remote into its hand, 68 s the remote linked to the lamp (its objectUse, use 1),
// 70 s its right use. Every peer, each 3 s from 62 s (`[REMOTE]`): whether the lamp is on.
bool RemoteMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "remote";
    return v;
}
void RemoteStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    const auto spot = [&]() { return ue_wrap::FVector{s_base.X + 300.f, s_base.Y, s_base.Z + 30.f}; };
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        E::TryGetActorLocation(me, s_base);
        s_have = true;
        UE_LOGI("[REMOTE] host: laid a desk lamp (ok=%d)", SpawnStamped(L"prop_deskLamp_C", spot()) ? 1 : 0);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_base.X + 1300.f, s_base.Y, s_base.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid())
            if (E::TryGetActorLocation(hp->GetActor(), s_base)) s_have = Tools2NearestOf(L"prop_deskLamp_C", spot(), 200.f) != nullptr;
    if (!s_have) return;
    void* const lamp = Tools2NearestOf(L"prop_deskLamp_C", spot(), 200.f);
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        if (s_did == 0 && t >= 66000u) {
            s_did = 1;
            const std::wstring row = RowOfClass(L"prop_tvremote_C");
            UE_LOGI("[REMOTE] slot 1: a TV remote into its hand (ok=%d)",
                    !row.empty() && coop::dev::drill_hand::TakeIntoHandNow(row.c_str(), L"prop_tvremote_C") ? 1 : 0);
        }
        void* const rem = coop::hand_item::LocalHandActor();
        if (s_did == 1 && t >= 68000u) {
            s_did = 2;
            const int32_t uo = rem ? R::FindPropertyOffset(R::ClassOf(rem), L"objectUse") : -1;
            const int32_t ut = rem ? R::FindPropertyOffset(R::ClassOf(rem), L"useType") : -1;
            if (uo >= 0) *reinterpret_cast<void**>(static_cast<char*>(rem) + uo) = lamp;
            if (ut >= 0) *(static_cast<uint8_t*>(rem) + ut) = 1;   // its second use, action 5: the lamp's switch
            UE_LOGI("[REMOTE] slot 1: its remote linked to the lamp (ok=%d)", uo >= 0 && ut >= 0 && lamp ? 1 : 0);
        }
        if (s_did == 2 && t >= 70000u) {
            s_did = 3;
            UE_LOGI("[REMOTE] slot 1: its right use (ran=%d)", CallPlayer(rem, L"playerHandUse_RMB", me) ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 96000u || t < s_report) return;
    s_report = t + 3000u;
    const int32_t ao = lamp ? R::FindPropertyOffset(R::ClassOf(lamp), L"active") : -1;
    UE_LOGI("[REMOTE] %s t=%llu: lamp on %d", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u),
            ao >= 0 ? static_cast<int>(*(static_cast<const uint8_t*>(lamp) + ao)) : -1);
    if (host && t >= 92000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=shotguns: a kavotia gun's and an Igetis gun's shot. HOST 60 s: slot 1 sent 1.5 m before it. Slot 1:
// 66 s a kavotia gun into its hand, 68 s its fire; 74 s an Igetis gun into its hand, 76 s its fire; 80 s a doohickey gun,
// 82 s its fire. Every peer, each 1 s from 62 s (`[SHOTGUNS]`): the kavotia and tentacle-ball shots it holds.
bool ShotgunsMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "shotguns";
    return v;
}
void ShotgunsStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    if (host) {
        static bool s_sent = false;
        ue_wrap::FVector at{};
        if (!s_sent && t >= 60000u && E::TryGetActorLocation(me, at)) {
            s_sent = true;
            coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 150.f, at.Y, at.Z + 20.f}, ue_wrap::FRotator{});
        }
    }
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        const auto take = [&](const wchar_t* cls) {
            const std::wstring row = RowOfClass(cls);
            return !row.empty() && coop::dev::drill_hand::TakeIntoHandNow(row.c_str(), cls);
        };
        const auto fire = [&]() {
            void* const gun = coop::hand_item::LocalHandActor();
            void* const fn = gun ? R::FindDispatchFunctionCached(R::ClassOf(gun), L"fireBulletPrimary") : nullptr;
            ue_wrap::ParamFrame f(fn);
            return fn && f.valid() && ue_wrap::Call(gun, f);
        };
        static const uint64_t kAt[] = {66000u, 68000u, 74000u, 76000u, 80000u, 82000u};
        if (s_did == 0 && t >= 65000u)   // a story save keeps fun guns locked, and the hand drops a locked one
            for (void* g : R::FindObjectsByClass(L"mainGamemode_C")) {
                const int32_t off = g && R::IsLive(g) ? R::FindPropertyOffset(R::ClassOf(g), L"unlockFunGunsInStory") : -1;
                if (off >= 0 && !R::NameStartsWith(R::NameOf(g), L"Default__")) *reinterpret_cast<bool*>(static_cast<char*>(g) + off) = true;
            }
        if (s_did < 6 && t >= kAt[s_did]) {
            const int k = s_did++;
            if (k == 4) UE_LOGI("[SHOTGUNS] slot 1: a doohickey gun into its hand (ok=%d)", take(L"prop_funGun_doohickey_C") ? 1 : 0);
            if (k == 5) UE_LOGI("[SHOTGUNS] slot 1: its fire (ran=%d)", fire() ? 1 : 0);
            if (k == 0) UE_LOGI("[SHOTGUNS] slot 1: a kavotia gun into its hand (ok=%d)", take(L"prop_funGun_kavotia_C") ? 1 : 0);
            if (k == 2) UE_LOGI("[SHOTGUNS] slot 1: an Igetis gun into its hand (ok=%d)", take(L"prop_funGun_igetis_C") ? 1 : 0);
            if (k == 1 || k == 3) UE_LOGI("[SHOTGUNS] slot 1: its fire (ran=%d)", fire() ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 90000u || t < s_report) return;
    s_report = t + 1000u;
    const auto count = [](const wchar_t* cls) {
        int n = 0;
        for (void* o : R::FindObjectsByClass(cls)) n += o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__");
        return n;
    };
    UE_LOGI("[SHOTGUNS] %s t=%llu: kavotia shots %d | tentacle balls %d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), count(L"kavotiaShot_C"), count(L"tentacleBallShot_C"));
    if (host && t >= 86000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=sonic: a sonic gun's blast. HOST 60 s: three boxes 2 m before it, 0.5 m apart, slot 1 sent 1 m
// behind it facing them. Slot 1: 66 s a sonic gun into its hand, 68 s its blast. Every peer, each 1 s from 62 s (`[SONIC]`):
// the boxes' mean distance from where they were laid.
bool SonicMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "sonic";
    return v;
}
void SonicStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    const auto spot = [&](int k) { return ue_wrap::FVector{s_base.X + 200.f, s_base.Y + 50.f * static_cast<float>(k - 1), s_base.Z + 30.f}; };
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        E::TryGetActorLocation(me, s_base);
        s_have = true;
        int n = 0;
        for (int k = 0; k < 3; ++k) n += SpawnStamped(L"prop_box_C", spot(k)) ? 1 : 0;
        UE_LOGI("[SONIC] host: laid %d boxes", n);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_base.X + 100.f, s_base.Y, s_base.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid())
            if (E::TryGetActorLocation(hp->GetActor(), s_base)) s_have = Tools2NearestOf(L"prop_box_C", spot(1), 100.f) != nullptr;
    if (!s_have) return;
    static void* s_box[3] = {};
    static ue_wrap::FVector s_at[3] = {};
    for (int k = 0; k < 3; ++k)
        if (!s_box[k] && (s_box[k] = Tools2NearestOf(L"prop_box_C", spot(k), 40.f)) != nullptr) E::TryGetActorLocation(s_box[k], s_at[k]);
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        if (s_did == 0 && t >= 66000u) {
            s_did = 1;
            const std::wstring row = RowOfClass(L"prop_sonicGun_C");
            UE_LOGI("[SONIC] slot 1: a sonic gun into its hand (ok=%d)",
                    !row.empty() && coop::dev::drill_hand::TakeIntoHandNow(row.c_str(), L"prop_sonicGun_C") ? 1 : 0);
        }
        if (s_did == 1 && t >= 68000u) {
            s_did = 2;
            UE_LOGI("[SONIC] slot 1: its blast (ran=%d)", CallPlayer(coop::hand_item::LocalHandActor(), L"playerHandUse_LMB", me) ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 84000u || t < s_report) return;
    s_report = t + 1000u;
    float sum = 0.f;
    int n = 0;
    for (int k = 0; k < 3; ++k) {
        ue_wrap::FVector q{};
        if (!s_box[k] || !R::IsLive(s_box[k]) || !E::TryGetActorLocation(s_box[k], q)) continue;
        sum += std::sqrt((q.X - s_at[k].X) * (q.X - s_at[k].X) + (q.Y - s_at[k].Y) * (q.Y - s_at[k].Y) + (q.Z - s_at[k].Z) * (q.Z - s_at[k].Z));
        ++n;
    }
    UE_LOGI("[SONIC] %s t=%llu: boxes %d moved %.0f cm on average", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), n,
            n ? sum / static_cast<float>(n) : 0.f);
    if (host && t >= 80000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=discs: a disc box's take and put. HOST 60 s: a disc box 3 m before it, slot 1 sent 1.5 m before it.
// Slot 1: 66 s its take (action 7); 72 s a USB stick into its hand, 74 s its put (playerUsedOn); 80 s its take again. Every
// peer, each 2 s from 62 s (`[DISCS]`): the box's list.
bool DiscsMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "discs";
    return v;
}
void DiscsStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    const auto spot = [&]() { return ue_wrap::FVector{s_base.X + 300.f, s_base.Y, s_base.Z + 30.f}; };
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        E::TryGetActorLocation(me, s_base);
        s_have = true;
        UE_LOGI("[DISCS] host: laid a disc box (ok=%d)", SpawnStamped(L"prop_discBox_C", spot()) ? 1 : 0);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_base.X + 150.f, s_base.Y, s_base.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid())
            if (E::TryGetActorLocation(hp->GetActor(), s_base)) s_have = Tools2NearestOf(L"prop_discBox_C", spot(), 200.f) != nullptr;
    if (!s_have) return;
    void* const box = Tools2NearestOf(L"prop_discBox_C", spot(), 200.f);
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        if (s_did == 0 && t >= 66000u) {
            s_did = 1;
            UE_LOGI("[DISCS] slot 1: its take (ran=%d)",
                    box && ue_wrap::prop_use::CallActionOptionIndex(box, me, nullptr, {}, 7, nullptr) ? 1 : 0);
        }
        if (s_did == 1 && t >= 72000u) {
            s_did = 2;
            const std::wstring row = RowOfClass(L"prop_usb_C");
            UE_LOGI("[DISCS] slot 1: a USB stick into its hand (ok=%d)",
                    !row.empty() && coop::dev::drill_hand::TakeIntoHandNow(row.c_str(), L"prop_usb_C") ? 1 : 0);
        }
        if (s_did == 2 && t >= 74000u) {
            s_did = 3;
            ue_wrap::FVector at{};
            E::TryGetActorLocation(box, at);
            UE_LOGI("[DISCS] slot 1: its put (ran=%d)",
                    box && ue_wrap::prop_use::CallPlayerUsedOn(box, me, E::RootComponentOf(box), at, nullptr,
                                                               coop::hand_item::LocalHandActor(), R::FName{}) ? 1 : 0);
        }
        if (s_did == 3 && t >= 80000u) {
            s_did = 4;
            UE_LOGI("[DISCS] slot 1: its second take (ran=%d)",
                    box && ue_wrap::prop_use::CallActionOptionIndex(box, me, nullptr, {}, 7, nullptr) ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 92000u || t < s_report) return;
    s_report = t + 2000u;
    const int32_t off = box ? R::FindPropertyOffset(R::ClassOf(box), L"discs") : -1;
    std::string list;
    if (off >= 0) {
        const auto* a = reinterpret_cast<const int32_t* const*>(static_cast<const char*>(box) + off);
        const int32_t num = *reinterpret_cast<const int32_t*>(static_cast<const char*>(box) + off + 8);
        for (int32_t i = 0; i < num && i < 24; ++i) list += static_cast<char>('0' + (*a)[i]);
    }
    UE_LOGI("[DISCS] %s t=%llu: discs [%s]", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), list.c_str());
    if (host && t >= 88000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=dart: a dart thrown into the floor sticks. HOST 60 s: slot 1 sent 1 m before it. Slot 1: 66 s a dart
// into its hand, 68 s its look 60 degrees down, 69 s its throw. Every peer, each 2 s from 62 s (`[DART]`): the nearest
// dart's place and rotation.
bool DartMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "dart";
    return v;
}
void DartStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    if (host && !s_have && t >= 60000u) {
        E::TryGetActorLocation(me, s_base);
        s_have = true;
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_base.X + 100.f, s_base.Y, s_base.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid())
            s_have = E::TryGetActorLocation(hp->GetActor(), s_base);
    if (!s_have) return;
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        if (s_did == 0 && t >= 66000u) {
            s_did = 1;
            const std::wstring row = RowOfClass(L"prop_dart_C");
            UE_LOGI("[DART] slot 1: a dart into its hand (ok=%d)",
                    !row.empty() && coop::dev::drill_hand::TakeIntoHandNow(row.c_str(), L"prop_dart_C") ? 1 : 0);
        }
        if (s_did == 1 && t >= 68000u) {
            s_did = 2;
            E::SetControlRotation(E::GetController(me), ue_wrap::FRotator{-60.f, 0.f, 0.f});
            UE_LOGI("[DART] slot 1: its look 60 degrees down");
        }
        if (s_did == 2 && t >= 69000u) {
            s_did = 3;
            UE_LOGI("[DART] slot 1: its throw (ran=%d)", coop::dev::drive_drill_verbs::Throw(me) ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 96000u || t < s_report) return;
    s_report = t + 2000u;
    void* const dart = Tools2NearestOf(L"prop_dart_C", s_base, 1500.f);
    ue_wrap::FVector at{};
    ue_wrap::FRotator rot{};
    const bool ok = dart && E::TryGetActorLocation(dart, at) && E::TryGetActorRotation(dart, rot);
    UE_LOGI("[DART] %s t=%llu: dart %d at (%.0f, %.0f, %.0f) rot (%.0f, %.0f, %.0f) physics %d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), ok ? 1 : 0, at.X, at.Y, at.Z, rot.Pitch, rot.Yaw, rot.Roll,
            dart && E::IsActorRootSimulatingPhysics(dart) ? 1 : 0);
    if (host && t >= 92000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=evilerie: a held evil Erie hold's 100th hit drags it off. HOST 60 s: slot 1 sent 1 m before it. Slot
// 1: 66 s an evil Erie hold into its hand, 68 s its count set to 99 and a hit with it (playerHitWith). Every peer, each 2 s
// from 62 s (`[EVIL]`): the dragged Eries.
bool EvilErieMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "evilerie";
    return v;
}
void EvilErieStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    if (host) {
        static bool s_sent = false;
        ue_wrap::FVector at{};
        if (!s_sent && t >= 60000u && E::TryGetActorLocation(me, at)) {
            s_sent = true;
            coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 100.f, at.Y, at.Z + 20.f}, ue_wrap::FRotator{});
        }
    }
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        if (s_did == 0 && t >= 66000u) {
            s_did = 1;
            const std::wstring row = RowOfClass(L"prop_erieHold_evil_C");
            UE_LOGI("[EVIL] slot 1: an evil Erie hold into its hand (ok=%d)",
                    !row.empty() && coop::dev::drill_hand::TakeIntoHandNow(row.c_str(), L"prop_erieHold_evil_C") ? 1 : 0);
        }
        if (s_did == 1 && t >= 68000u) {
            s_did = 2;
            void* const hold = coop::hand_item::LocalHandActor();
            const int32_t off = hold ? R::FindPropertyOffset(R::ClassOf(hold), L"bonks") : -1;
            if (off >= 0) *reinterpret_cast<int32_t*>(static_cast<char*>(hold) + off) = 99;
            ue_wrap::FVector at{};
            E::TryGetActorLocation(me, at);
            void* const fn = hold ? R::FindDispatchFunctionCached(R::ClassOf(hold), L"playerHitWith") : nullptr;
            ue_wrap::ParamFrame f(fn);
            const bool ran = fn && f.valid() && ue_wrap::hit_result::Write(f, L"hit", me, E::RootComponentOf(me), at) &&
                             f.Set<void*>(L"player", me) && ue_wrap::Call(hold, f);
            UE_LOGI("[EVIL] slot 1: its count set to 99 (ok=%d) and its hit (ran=%d)", off >= 0 ? 1 : 0, ran ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 92000u || t < s_report) return;
    s_report = t + 2000u;
    int drags = 0;
    for (void* d : R::FindObjectsByClass(L"erieDrag_C")) drags += d && R::IsLive(d) && !R::NameStartsWith(R::NameOf(d), L"Default__");
    UE_LOGI("[EVIL] %s t=%llu: dragged Eries %d", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), drags);
    if (host && t >= 88000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=bunny: a bunny egg eaten by a client starts the angry bunny. HOST 60 s: a bunny egg 2 m before it,
// slot 1 sent 1 m before it. Slot 1: 66 s to 72 s its four bites of the egg (action 4). Every peer, each 2 s from 62 s
// (`[BUNNY]`): the eggs there, the bunny spawners and the angry bunnies.
bool BunnyMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "bunny";
    return v;
}
void BunnyStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    const auto spot = [&]() { return ue_wrap::FVector{s_base.X + 200.f, s_base.Y, s_base.Z + 30.f}; };
    if (host && !s_have && t >= 60000u) {
        E::TryGetActorLocation(me, s_base);
        s_have = true;
        UE_LOGI("[BUNNY] host: laid a bunny egg (ok=%d)", SpawnStamped(L"prop_easteregg_bunnyOwn_C", spot()) ? 1 : 0);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_base.X + 100.f, s_base.Y, s_base.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid())
            if (E::TryGetActorLocation(hp->GetActor(), s_base)) s_have = Tools2NearestOf(L"prop_easteregg_bunnyOwn_C", spot(), 200.f) != nullptr;
    if (!s_have) return;
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        if (s_did < 4 && t >= 66000u + 2000u * static_cast<uint64_t>(s_did)) {
            ++s_did;
            ue_wrap::vitals::Write(ue_wrap::vitals::Field::Food, 40.f);   // hungry enough to bite (the rig keeps it at 100)
            void* const egg = Tools2NearestOf(L"prop_easteregg_bunnyOwn_C", spot(), 200.f);
            UE_LOGI("[BUNNY] slot 1: its bite of the egg (ran=%d)",
                    egg && ue_wrap::prop_use::CallActionOptionIndex(egg, me, nullptr, {}, 4, nullptr) ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 96000u || t < s_report) return;
    s_report = t + 2000u;
    const auto count = [](const wchar_t* cls) {
        int n = 0;
        for (void* o : R::FindObjectsByClass(cls)) n += o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__");
        return n;
    };
    UE_LOGI("[BUNNY] %s t=%llu: eggs %d | spawners %d | angry bunnies %d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), count(L"prop_easteregg_bunnyOwn_C"), count(L"bunnySpawner_C"),
            count(L"superHolyShitAngryBunny_C"));
    if (host && t >= 92000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=spawners: the world spawners whose rolls were each machine's. Every peer at 60 s runs the
// treehouse's pig shooter, the slither field's Spawn and the sugarcane's Spawn (spawning the field and the grower beside
// it where the level has none); a client's are refused. HOST 60 s: the Firetank's UFO 10 m up, a blue brain cheese ticked
// forty times and the boar war's event 20 m off. Every peer, each 2 s from
// 62 s (`[SPAWNERS]`): what they made.
bool SpawnersMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "spawners";
    return v;
}
void SpawnersStep(bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const auto count = [](const wchar_t* cls) {
        int n = 0;
        for (void* o : R::FindObjectsByClass(cls)) n += o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__");
        return n;
    };
    static bool s_did = false;
    if (!s_did && t >= 60000u) {
        s_did = true;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        for (const wchar_t* c : {L"goreSlithersSpawner_C", L"sugarcaneGrower_C"})
            if (host && count(c) == 0)
                UE_LOGI("[SPAWNERS] host: no %ls in the level -- one spawned (ok=%d)", c,
                        SpawnStamped(c, ue_wrap::FVector{at.X + 600.f, at.Y, at.Z}) ? 1 : 0);
        UE_LOGI("[SPAWNERS] %s: treehouse pig shooter (ran=%d), slither field (ran=%d), sugarcane (ran=%d)",
                host ? "host" : "client", RunOn(L"treehouse_C", L"trySpawnPigShooter") ? 1 : 0,
                RunOn(L"goreSlithersSpawner_C", L"Spawn") ? 1 : 0, RunOn(L"sugarcaneGrower_C", L"Spawn") ? 1 : 0);
        if (host) {
            UE_LOGI("[SPAWNERS] host: the Firetank's UFO (ok=%d)",
                    SpawnStamped(L"ufoAbducter_C", ue_wrap::FVector{at.X, at.Y + 800.f, at.Z + 1000.f}) ? 1 : 0);
            // A blue brain cheese's tick rolls its slither at one in ten: forty ticks of one, run as the engine runs them.
            void* const cheese = SpawnStamped(L"prop_food_blueBrainCheese_C", ue_wrap::FVector{at.X + 300.f, at.Y, at.Z + 30.f});
            int ticks = 0;
            if (cheese)
                if (void* const f = R::FindDispatchFunction(R::ClassOf(cheese), L"ReceiveTick", nullptr))
                    for (int i = 0; i < 40; ++i) {
                        ue_wrap::ParamFrame pf(f);
                        ticks += pf.valid() && ue_wrap::Call(cheese, pf);
                    }
            UE_LOGI("[SPAWNERS] host: a blue brain cheese (ok=%d), its tick run %d times", cheese ? 1 : 0, ticks);
            UE_LOGI("[SPAWNERS] host: the boar war's event (ok=%d)",
                    SpawnStamped(L"event_fossilBoarWar_C", ue_wrap::FVector{at.X - 2000.f, at.Y, at.Z}) ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 100000u || t < s_report) return;
    s_report = t + 2000u;
    UE_LOGI("[SPAWNERS] %s t=%llu: pig beaters %d | shooters %d | gore slithers %d | underground slithers %d | dirt holes %d "
            "| growing plants %d | UFOs %d | cheese slithers %d | fossilhounds %d | gray boars %d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), count(L"npc_ariral_pigBeater_C"), count(L"npc_ariral_shooter_C"),
            count(L"npc_goreSlither_C"), count(L"prop_slitherUnderground_C"), count(L"dirthole_C"), count(L"growingPlant_C"),
            count(L"ufoAbducter_C"), count(L"npc_goreSlither_cheese_C"), count(L"fossilhound_C"), count(L"grayboar_C"));
    std::map<std::wstring, int> holes;
    for (void* o : R::FindObjectsByClass(L"dirthole_C"))
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) ++holes[R::ClassNameOf(o)];
    for (const auto& [c, n] : holes) UE_LOGI("[SPAWNERS] %s   holes of %ls: %d", host ? "host" : "client", c.c_str(), n);
    static bool s_listed = false;
    if (!s_listed && t >= 80000u) {
        s_listed = true;
        for (void* o : R::FindObjectsByClass(L"dirthole_C")) {
            ue_wrap::FVector q{};
            if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
            UE_LOGI("[SPAWNERS] %s   hole %ls '%ls' at (%.0f,%.0f,%.0f)", host ? "host" : "client", R::ClassNameOf(o).c_str(),
                    R::ToString(R::NameOf(o)).c_str(), q.X, q.Y, q.Z);
        }
    }
    if (host && t >= 96000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=buildask: a client's building acts, asked of the host (coop/building/building_ask). HOST 60 s: two
// boxes, a finished wall, a wall builder and a poster item before it, slot 1 sent 1 m before it. Slot 1, by the game's own
// bodies on what the host made: 66 s the wall builder's addWall; 70 s the poster item's put, its hit on the ground below;
// 74 s the take of the poster that put made; 78 s tryGetNail, then a nail between the two boxes as a nailgun's makes one;
// 84 s a hit on that nail; 88 s a hit on the wall; 92 s its fix. Every peer, each 2 s from 62 s (`[BASK]`): the pieces
// there and the wall's health.
bool BuildAskMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "buildask";
    return v;
}
bool BaskCall(void* obj, const wchar_t* fn, const std::function<void(ue_wrap::ParamFrame&)>& set = {}) {
    void* const f = obj ? R::FindDispatchFunction(R::ClassOf(obj), fn, nullptr) : nullptr;
    ue_wrap::ParamFrame pf(f);
    if (!f || !pf.valid()) return false;
    if (set) set(pf);
    return ue_wrap::Call(obj, pf);
}
template <class T>
bool BaskWrite(void* obj, const wchar_t* name, const T& v) {
    const int32_t off = obj ? R::FindPropertyOffset(R::ClassOf(obj), name) : -1;
    if (off < 0) return false;
    std::memcpy(static_cast<uint8_t*>(obj) + off, &v, sizeof(v));
    return true;
}
void BuildAskStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    const auto at = [&](float x, float y, float z) { return ue_wrap::FVector{s_base.X + x, s_base.Y + y, s_base.Z + z}; };
    if (host && !s_have && t >= 60000u) {
        E::TryGetActorLocation(me, s_base);
        s_have = true;
        UE_LOGI("[BASK] host: boxes (%d %d), wall (%d), wall builder (%d), poster item (%d)",
                SpawnStamped(L"prop_box_C", at(300.f, 0.f, 30.f)) ? 1 : 0, SpawnStamped(L"prop_box_C", at(300.f, 70.f, 30.f)) ? 1 : 0,
                SpawnStamped(L"customWall_C", at(0.f, 400.f, 0.f)) ? 1 : 0,
                SpawnStamped(L"prop_wallbuilder_C", at(200.f, -200.f, 30.f)) ? 1 : 0,
                SpawnStamped(L"prop_poster_C", at(200.f, -300.f, 30.f)) ? 1 : 0);
        coop::teleport_client::OrderToPose(session, 1, at(100.f, 0.f, 20.f), ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid())
            if (E::TryGetActorLocation(hp->GetActor(), s_base)) s_have = Tools2NearestOf(L"prop_wallbuilder_C", at(200.f, -200.f, 30.f), 300.f) != nullptr;
    if (!s_have) return;
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_step = 0;
        static const uint64_t kAt[] = {66000u, 70000u, 74000u, 78000u, 84000u, 88000u, 92000u};
        if (s_step < 7 && t >= kAt[s_step]) {
            const int step = s_step++;
            if (step == 0) {
                // The holder's aim puts the tool's `rot` where the wall goes: here 4 m before the boxes.
                void* const tool = Tools2NearestOf(L"prop_wallbuilder_C", at(200.f, -200.f, 30.f), 400.f);
                void* rot = nullptr;
                const int32_t ro = tool ? R::FindPropertyOffset(R::ClassOf(tool), L"rot") : -1;
                if (ro >= 0) std::memcpy(&rot, static_cast<uint8_t*>(tool) + ro, sizeof(rot));
                const ue_wrap::FVector spot = at(-300.f, 0.f, 0.f);
                const bool placed = BaskCall(rot, L"K2_SetWorldLocation", [&](ue_wrap::ParamFrame& f) {
                    f.Set(L"NewLocation", spot);
                    f.Set<bool>(L"bTeleport", true);
                });
                UE_LOGI("[BASK] slot 1: the wall builder's addWall (aimed=%d ran=%d)", placed ? 1 : 0, BaskCall(tool, L"addWall") ? 1 : 0);
            } else if (step == 1) {
                void* const item = Tools2NearestOf(L"prop_poster_C", at(200.f, -300.f, 30.f), 400.f);
                ue_wrap::FVector p{};
                E::TryGetActorLocation(item, p);
                ue_wrap::trace::Hit h;
                const bool hit = item && ue_wrap::trace::LineHitStatDyn(me, ue_wrap::FVector{p.X, p.Y, p.Z + 50.f},
                                                                        ue_wrap::FVector{p.X, p.Y, p.Z - 500.f}, &h) && h.blocked;
                void* decal = nullptr;
                const int32_t dOff = item ? R::FindPropertyOffset(R::ClassOf(item), L"decal") : -1;
                if (dOff >= 0) std::memcpy(&decal, static_cast<uint8_t*>(item) + dOff, sizeof(decal));
                const bool aimed = hit && BaskWrite<void*>(item, L"holdingPlayer", me) &&
                                   ue_wrap::engine::WriteMainPlayerHitResult(me, h.actor, h.component, h.point) &&
                                   BaskCall(decal, L"K2_SetWorldLocation", [&](ue_wrap::ParamFrame& f) {
                                       f.Set(L"NewLocation", h.point);
                                       f.Set<bool>(L"bTeleport", true);
                                   });
                UE_LOGI("[BASK] slot 1: the poster item's put (aimed=%d ran=%d)", aimed ? 1 : 0,
                        aimed && BaskCall(item, L"put") ? 1 : 0);
            } else if (step == 2) {
                void* const poster = Tools2NearestOf(L"poster_C", at(200.f, -300.f, 30.f), 600.f);
                UE_LOGI("[BASK] slot 1: the poster's take (found=%d ran=%d)", poster ? 1 : 0,
                        BaskCall(poster, L"actionOptionIndex", [&](ue_wrap::ParamFrame& f) {
                            f.Set<void*>(L"player", me);
                            f.Set<uint8_t>(L"action", 7);
                        }) ? 1 : 0);
            } else if (step == 3) {
                const bool asked = BaskCall(me, L"tryGetNail");
                void* const a = Tools2NearestOf(L"prop_box_C", at(300.f, 0.f, 30.f), 200.f);
                void* b = nullptr;
                for (void* o : R::FindObjectsByClass(L"prop_box_C")) {
                    ue_wrap::FVector q{};
                    if (o && o != a && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") && E::TryGetActorLocation(o, q) &&
                        (q.X - s_base.X - 300.f) * (q.X - s_base.X - 300.f) + (q.Y - s_base.Y - 35.f) * (q.Y - s_base.Y - 35.f) < 300.f * 300.f)
                        b = o;
                }
                ue_wrap::FVector pa{};
                E::TryGetActorLocation(a, pa);
                void* nail = nullptr;
                if (a && b && a != b) {
                    const CR::Resolved r = CR::ResolveClass(L"nail_C", CR::AnyFamily(), CR::Load::Immediate);
                    nail = r.state == CR::ClassState::Found ? E::SpawnActor(r.cls, pa) : nullptr;
                    R::FName ka{}, kb{};
                    const int32_t ko = R::FindPropertyOffset(R::ClassOf(a), L"Key");
                    if (nail && ko >= 0) {
                        std::memcpy(&ka, static_cast<uint8_t*>(a) + ko, sizeof(ka));
                        std::memcpy(&kb, static_cast<uint8_t*>(b) + ko, sizeof(kb));
                        BaskWrite<void*>(nail, L"actor_a", a);
                        BaskWrite<void*>(nail, L"actor_b", b);
                        BaskWrite(nail, L"actor_a_key", ka);
                        BaskWrite(nail, L"actor_b_key", kb);
                        BaskCall(nail, L"aea");
                    }
                }
                UE_LOGI("[BASK] slot 1: tryGetNail (ran=%d) and a nail between the boxes (box a=%d b=%d made=%d)", asked ? 1 : 0,
                        a ? 1 : 0, b && b != a ? 1 : 0, nail ? 1 : 0);
            } else if (step == 4) {
                void* const nail = Tools2NearestOf(L"nail_C", at(300.f, 0.f, 30.f), 3000.f);
                ue_wrap::FVector np{};
                E::TryGetActorLocation(nail, np);
                UE_LOGI("[BASK] slot 1: the nail stands %.0f cm from box A's spot", std::sqrt((np.X - s_base.X - 300.f) * (np.X - s_base.X - 300.f) +
                        (np.Y - s_base.Y) * (np.Y - s_base.Y) + (np.Z - s_base.Z - 30.f) * (np.Z - s_base.Z - 30.f)));
                UE_LOGI("[BASK] slot 1: a hit on the nail (found=%d ran=%d)", nail ? 1 : 0,
                        BaskCall(nail, L"addDamage", [&](ue_wrap::ParamFrame& f) {
                            f.Set<void*>(L"actor", me);
                            f.Set<float>(L"damage", 10.f);
                        }) ? 1 : 0);
            } else if (step == 5) {
                void* const wall = Tools2NearestOf(L"customWall_C", at(0.f, 400.f, 0.f), 300.f);
                UE_LOGI("[BASK] slot 1: a hit on the wall (found=%d ran=%d)", wall ? 1 : 0,
                        BaskCall(wall, L"addDamage", [&](ue_wrap::ParamFrame& f) {
                            f.Set<void*>(L"actor", me);
                            f.Set<float>(L"damage", 30.f);
                        }) ? 1 : 0);
            } else {
                void* const wall = Tools2NearestOf(L"customWall_C", at(0.f, 400.f, 0.f), 300.f);
                UE_LOGI("[BASK] slot 1: the wall's fix (found=%d ran=%d)", wall ? 1 : 0, BaskCall(wall, L"fix") ? 1 : 0);
            }
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 104000u || t < s_report) return;
    s_report = t + 2000u;
    const auto count = [](const wchar_t* cls) {
        int n = 0;
        for (void* o : R::FindObjectsByClass(cls)) n += o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__");
        return n;
    };
    float health = -1.f;
    if (void* const wall = Tools2NearestOf(L"customWall_C", at(0.f, 400.f, 0.f), 300.f)) {
        const int32_t off = R::FindPropertyOffset(R::ClassOf(wall), L"health");
        if (off >= 0) std::memcpy(&health, static_cast<uint8_t*>(wall) + off, sizeof(health));
    }
    UE_LOGI("[BASK] %s t=%llu: unfinished walls %d | walls %d | posters %d | poster items %d | nails %d | wall health %.1f",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), count(L"customWall_unfinished_C"),
            count(L"customWall_C"), count(L"poster_C") + count(L"poster_c_C"), count(L"prop_poster_C"), count(L"nail_C"),
            static_cast<double>(health));
    if (host && t >= 102000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=omegahold: an Omega's carried object and murder mode, and a client's take_object
// (coop/creatures/kerfur_hold_sync). HOST 40 s: an Omega, Asmodena's Omega and a zombie beside it; slot 1 sent beside the
// Omega. Slot 1: 55 s a banana into its hand; 60 s take_object on the Omega (the give); 70 s take_object again (the take
// back); 80 s kill. Every peer, each 2 s from 50 s (`[OHOLD]`): the Omega's held object, whether it is attached to it,
// murder mode, and the hand's item.
bool OmegaHoldMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "omegahold";
    return v;
}
void OmegaHoldStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    ue_wrap::FVector mine{};
    E::TryGetActorLocation(me, mine);
    const auto omega = [&]() -> void* {
        void* best = nullptr;
        float bestD = 1e12f;
        for (void* o : R::FindObjectsByClass(L"kerfurOmega_C")) {
            ue_wrap::FVector q{};
            if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
            const float d = (q.X - mine.X) * (q.X - mine.X) + (q.Y - mine.Y) * (q.Y - mine.Y);
            if (d < bestD) {
                bestD = d;
                best = o;
            }
        }
        return best;
    };
    const auto press = [&](const wchar_t* verb) {
        void* const o = omega();
        void* const fn = o ? R::FindFunction(R::ClassOf(o), L"actionName") : nullptr;
        std::wstring name = verb;
        R::FString fs{name.data(), static_cast<int32_t>(name.size()) + 1, static_cast<int32_t>(name.size()) + 1};
        ue_wrap::ParamFrame pf(fn);
        bool ran = false;
        if (pf.valid()) {
            pf.Set<void*>(L"player", me);
            pf.Set<R::FString>(L"name", fs);
            ran = ue_wrap::Call(o, pf);
        }
        UE_LOGI("[OHOLD] slot 1: %ls on the Omega %p (ran=%d)", verb, o, ran ? 1 : 0);
    };
    static int s_step = 0;
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        ue_wrap::FVector at{mine.X + 250.f, mine.Y, mine.Z + 30.f};
        void* const o = SpawnStamped(L"kerfurOmega_C", at);
        UE_LOGI("[OHOLD] host: an Omega (%d), Asmodena (%d) and a zombie beside her (%d)", o ? 1 : 0,
                SpawnStamped(L"kerfurOmega_asmodena_C", ue_wrap::FVector{at.X - 3000.f, at.Y, at.Z + 50.f}) ? 1 : 0,
                SpawnStamped(L"npc_zombie_C", ue_wrap::FVector{at.X - 3300.f, at.Y, at.Z + 50.f}) ? 1 : 0);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{mine.X + 100.f, mine.Y, mine.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        if (s_did == 0 && t >= 55000u) {
            s_did = 1;
            void* const cls = R::FindClass(L"prop_food_banana_C");
            void* const item = cls ? E::SpawnActor(cls, ue_wrap::FVector{mine.X + 60.f, mine.Y, mine.Z}) : nullptr;
            bool collected = false;
            UE_LOGI("[OHOLD] slot 1: a banana into its hand (held=%d)",
                    item && E::CallMainPlayerHoldObject(me, item, collected) && collected ? 1 : 0);
        } else if (s_did == 1 && t >= 60000u) {
            s_did = 2;
            press(L"take_object");
        } else if (s_did == 2 && t >= 70000u) {
            s_did = 3;
            press(L"take_object");
        } else if (s_did == 3 && t >= 80000u) {
            s_did = 4;
            press(L"kill");
        }
    }
    static uint64_t s_report = 0;
    if (t < 50000u || t > 98000u || t < s_report) return;
    s_report = t + 2000u;
    void* const o = omega();
    void* held = nullptr;
    const int32_t ho = o ? R::FindPropertyOffset(R::ClassOf(o), L"holdObject") : -1;
    if (ho >= 0) std::memcpy(&held, static_cast<uint8_t*>(o) + ho, sizeof(held));
    if (held && !R::IsLive(held)) held = nullptr;
    void* parent = nullptr;
    const bool attached = held && E::GetAttachParentActor(held, parent) && parent == o;
    int32_t ko = -1;
    uint8_t km = 0;
    const bool kill = o && R::FindBoolProperty(R::ClassOf(o), L"kill", ko, km) && ko >= 0 && (static_cast<uint8_t*>(o)[ko] & km);
    void* hand = nullptr;
    const int32_t hf = R::FindPropertyOffset(R::ClassOf(me), L"holding_actor");
    if (hf >= 0) std::memcpy(&hand, static_cast<uint8_t*>(me) + hf, sizeof(hand));
    UE_LOGI("[OHOLD] %s t=%llu: the Omega holds %ls (attached=%d) | murder mode %d | the hand holds %ls",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u),
            held ? R::ClassNameOf(held).c_str() : L"nothing", attached ? 1 : 0, kill ? 1 : 0,
            hand && R::IsLive(hand) ? R::ClassNameOf(hand).c_str() : L"nothing");
    if (host && t >= 96000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=erie: a client's acts on the living Erie (coop/creatures/erie_sync). HOST 60 s: a living Erie
// 2 m before it, slot 1 sent 1 m before it. Slot 1, through the Erie's own bodies on its copy: 66 s a cheese into its
// hand, 68 s the feed (playerUsedOn); 74 s a hit (addDamage); 80 s a cut (slice); 92 s the pick-up of the nearest Erie
// (actionOptionIndex 7). Every peer, each 2 s from 62 s (`[ERIE]`): the Eries, chops, drags and Erie holds, and the hand.
bool ErieMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "erie";
    return v;
}
void ErieStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    const auto count = [](const wchar_t* cls) {
        int n = 0;
        for (void* o : R::FindObjectsByClass(cls)) n += o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__");
        return n;
    };
    const auto erie = [&]() -> void* {
        for (const wchar_t* c : {L"eriePlushLive_C", L"eriePlushLive_evil_C", L"eriePlushLive_good_C"})
            if (void* o = Tools2NearestOf(c, s_base, 3000.f)) return o;
        return nullptr;
    };
    if (host && !s_have && t >= 60000u) {
        E::TryGetActorLocation(me, s_base);
        s_have = true;
        UE_LOGI("[ERIE] host: two living Eries (ok=%d %d)",
                SpawnStamped(L"eriePlushLive_C", ue_wrap::FVector{s_base.X + 200.f, s_base.Y, s_base.Z + 30.f}) ? 1 : 0,
                SpawnStamped(L"eriePlushLive_C", ue_wrap::FVector{s_base.X + 200.f, s_base.Y + 400.f, s_base.Z + 30.f}) ? 1 : 0);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_base.X + 100.f, s_base.Y, s_base.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid())
            if (E::TryGetActorLocation(hp->GetActor(), s_base)) s_have = erie() != nullptr;
    if (!s_have) return;
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        ue_wrap::FVector mine{};
        E::TryGetActorLocation(me, mine);
        if (s_did == 0 && t >= 66000u) {
            s_did = 1;
            void* const cls = R::FindClass(L"prop_food_cheese_C");
            void* const item = cls ? E::SpawnActor(cls, ue_wrap::FVector{mine.X + 60.f, mine.Y, mine.Z}) : nullptr;
            bool collected = false;
            UE_LOGI("[ERIE] slot 1: a cheese into its hand (held=%d)",
                    item && E::CallMainPlayerHoldObject(me, item, collected) && collected ? 1 : 0);
        } else if (s_did == 1 && t >= 68000u) {
            s_did = 2;
            void* hand = nullptr;
            const int32_t hf = R::FindPropertyOffset(R::ClassOf(me), L"holding_actor");
            if (hf >= 0) std::memcpy(&hand, static_cast<uint8_t*>(me) + hf, sizeof(hand));
            UE_LOGI("[ERIE] slot 1: the feed (ran=%d)", BaskCall(erie(), L"playerUsedOn", [&](ue_wrap::ParamFrame& f) {
                        f.Set<void*>(L"player", me);
                        f.Set<void*>(L"holdObject", hand);
                    }) ? 1 : 0);
        } else if (s_did == 2 && t >= 74000u) {
            s_did = 3;
            UE_LOGI("[ERIE] slot 1: a hit (ran=%d)", BaskCall(erie(), L"addDamage", [&](ue_wrap::ParamFrame& f) {
                        f.Set<void*>(L"actor", me);
                        f.Set<float>(L"damage", 10.f);
                    }) ? 1 : 0);
        } else if (s_did == 3 && t >= 80000u) {
            s_did = 4;
            UE_LOGI("[ERIE] slot 1: the pick-up (ran=%d)", BaskCall(erie(), L"actionOptionIndex", [&](ue_wrap::ParamFrame& f) {
                        f.Set<void*>(L"player", me);
                        f.Set<uint8_t>(L"action", 7);
                    }) ? 1 : 0);
        } else if (s_did == 4 && t >= 86000u) {
            s_did = 5;
            UE_LOGI("[ERIE] slot 1: a cut of the other (ran=%d)", BaskCall(erie(), L"slice", [&](ue_wrap::ParamFrame& f) {
                        f.Set<bool>(L"clean", false);
                    }) ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 104000u || t < s_report) return;
    s_report = t + 2000u;
    void* hand = nullptr;
    const int32_t hf = R::FindPropertyOffset(R::ClassOf(me), L"holding_actor");
    if (hf >= 0) std::memcpy(&hand, static_cast<uint8_t*>(me) + hf, sizeof(hand));
    UE_LOGI("[ERIE] %s t=%llu: Eries %d (evil %d good %d) | chops %d | drags %d | Erie holds %d | the hand holds %ls",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), count(L"eriePlushLive_C"),
            count(L"eriePlushLive_evil_C"), count(L"eriePlushLive_good_C"), count(L"erieChop_C"), count(L"erieDrag_C"),
            count(L"prop_erieHold_C"), hand && R::IsLive(hand) ? R::ClassNameOf(hand).c_str() : L"nothing");
    if (host && t >= 102000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=plank: a saw's cut of a plank. HOST 60 s: a plank 2 m before it, slot 1 sent 1 m before it. Slot 1:
// 66 s a saw into its hand, 68 s its look set on the plank and its right use. Every peer, each 2 s from 62 s (`[PLANK]`): the
// planks there and their scales.
bool PlankMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "plank";
    return v;
}
void PlankStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    const auto spot = [&]() { return ue_wrap::FVector{s_base.X + 200.f, s_base.Y, s_base.Z + 30.f}; };
    if (host && !s_have && t >= 60000u) {
        E::TryGetActorLocation(me, s_base);
        s_have = true;
        UE_LOGI("[PLANK] host: laid a plank (ok=%d)", SpawnStamped(L"customPlank_C", spot()) ? 1 : 0);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_base.X + 100.f, s_base.Y, s_base.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid())
            s_have = E::TryGetActorLocation(hp->GetActor(), s_base);
    if (!s_have) return;
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        if (s_did == 0 && t >= 66000u) {
            s_did = 1;
            const std::wstring row = RowOfClass(L"prop_saw_C");
            UE_LOGI("[PLANK] slot 1: a saw into its hand (ok=%d)",
                    !row.empty() && coop::dev::drill_hand::TakeIntoHandNow(row.c_str(), L"prop_saw_C") ? 1 : 0);
        }
        if (s_did == 1 && t >= 68000u) {
            s_did = 2;
            void* const plank = Tools2NearestOf(L"customPlank_C", spot(), 300.f);
            ue_wrap::FVector at{};
            E::TryGetActorLocation(plank, at);
            const bool look = plank && ue_wrap::hit_result::WriteField(me, L"hitResult", plank, E::RootComponentOf(plank), at);
            UE_LOGI("[PLANK] slot 1: its look on the plank (ok=%d) and its cut (ran=%d)", look ? 1 : 0,
                    CallPlayer(coop::hand_item::LocalHandActor(), L"playerHandUse_RMB", me) ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 90000u || t < s_report) return;
    s_report = t + 2000u;
    std::string list;
    int n = 0;
    for (void* o : R::FindObjectsByClass(L"customPlank_C")) {
        ue_wrap::FVector q{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
        if ((q.X - s_base.X) * (q.X - s_base.X) + (q.Y - s_base.Y) * (q.Y - s_base.Y) > 800.f * 800.f) continue;
        ++n;
        const ue_wrap::FVector sc = E::GetActorScale3D(o);
        char b[48];
        std::snprintf(b, sizeof(b), " %.2f", sc.X);
        list += b;
    }
    UE_LOGI("[PLANK] %s t=%llu: planks %d, scales%s", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), n, list.c_str());
    if (host && t >= 86000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=paper: a drawable paper's drawing. HOST 60 s: a drawable paper 2 m before it, slot 1 sent 1 m before
// it. Slot 1: 66 s a pencil into its hand, 68 s its drawing screen opened on the paper (the gamemode's enterDrawPaper), 70 s
// the paper's render target painted red, 72 s the screen closed (its active interface cleared). Every peer, each 2 s from
// 62 s (`[PAPER]`): a hash of its copy's picture.
bool PaperMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "paper";
    return v;
}
void PaperStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    const auto spot = [&]() { return ue_wrap::FVector{s_base.X + 200.f, s_base.Y, s_base.Z + 30.f}; };
    if (host && !s_have && t >= 60000u) {
        E::TryGetActorLocation(me, s_base);
        s_have = true;
        UE_LOGI("[PAPER] host: laid a drawable paper (ok=%d)", SpawnStamped(L"prop_paper_drawable_C", spot()) ? 1 : 0);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_base.X + 100.f, s_base.Y, s_base.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid())
            if (E::TryGetActorLocation(hp->GetActor(), s_base)) s_have = Tools2NearestOf(L"prop_paper_drawable_C", spot(), 300.f) != nullptr;
    if (!s_have) return;
    void* const paper = Tools2NearestOf(L"prop_paper_drawable_C", spot(), 300.f);
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        void* gm = nullptr;
        for (void* g : R::FindObjectsByClass(L"mainGamemode_C"))
            if (g && R::IsLive(g) && !R::NameStartsWith(R::NameOf(g), L"Default__")) gm = g;
        if (s_did == 0 && t >= 66000u) {
            s_did = 1;
            const std::wstring row = RowOfClass(L"prop_pencil_C");
            UE_LOGI("[PAPER] slot 1: a pencil into its hand (ok=%d)",
                    !row.empty() && coop::dev::drill_hand::TakeIntoHandNow(row.c_str(), L"prop_pencil_C") ? 1 : 0);
        }
        if (s_did == 1 && t >= 68000u) {
            s_did = 2;
            ue_wrap::ParamFrame f(gm ? R::FindDispatchFunctionCached(R::ClassOf(gm), L"enterDrawPaper") : nullptr);
            const bool ran = f.valid() && paper && f.Set<void*>(L"paperDraw", paper) &&
                             f.Set<void*>(L"pencil", coop::hand_item::LocalHandActor()) && ue_wrap::Call(gm, f);
            UE_LOGI("[PAPER] slot 1: its drawing screen opened (ran=%d)", ran ? 1 : 0);
        }
        if (s_did == 2 && t >= 70000u) {
            s_did = 3;
            const int32_t off = paper ? R::FindPropertyOffset(R::ClassOf(paper), L"rt") : -1;
            void* const rt = off >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(paper) + off) : nullptr;
            void* const rl = R::FindClass(L"KismetRenderingLibrary");
            ue_wrap::ParamFrame f(rl ? R::FindFunction(rl, L"ClearRenderTarget2D") : nullptr);
            const bool ran = rt && f.valid() && f.Set<void*>(L"WorldContextObject", paper) && f.Set<void*>(L"TextureRenderTarget", rt) &&
                             f.Set<ue_wrap::FLinearColor>(L"ClearColor", ue_wrap::FLinearColor{1.f, 0.f, 0.f, 1.f}) &&
                             ue_wrap::Call(R::FindClassDefaultObject(L"KismetRenderingLibrary"), f);
            UE_LOGI("[PAPER] slot 1: the paper painted red (ran=%d)", ran ? 1 : 0);
        }
        if (s_did == 3 && t >= 72000u) {
            s_did = 4;
            const int32_t off = R::FindPropertyOffset(R::ClassOf(me), L"activeInterface");
            if (off >= 0) *reinterpret_cast<void**>(static_cast<char*>(me) + off) = nullptr;
            UE_LOGI("[PAPER] slot 1: its drawing screen closed (ok=%d)", off >= 0 ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 96000u || t < s_report) return;
    s_report = t + 2000u;
    std::vector<uint8_t> png;
    const bool ok = paper && ue_wrap::paper_canvas::ReadPicture(paper, png);
    uint32_t h = 2166136261u;
    for (uint8_t b : png) h = (h ^ b) * 16777619u;
    UE_LOGI("[PAPER] %s t=%llu: paper %d picture %zu bytes hash %08x", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u),
            ok ? 1 : 0, png.size(), h);
    if (host && t >= 92000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=doll: the Store's bunny doll, a ragdoll. HOST 60 s: a bunny doll 2 m before it, slot 1 sent 1 m
// before it; 70 s the doll moved 1.5 m aside on the host's copy. Slot 1: 78 s its grab of the doll (its grabbing_actor set),
// 80 s its copy moved 1 m along x, 86 s its grab released. Every peer, each 2 s from 62 s (`[DOLL]`): the dolls it holds and
// the nearest one's place.
// The doll's body (its skeletal mesh): where it is, and a teleport of it.
bool DollMeshPlace(void* doll, ue_wrap::FVector& at) {
    const int32_t off = doll ? R::FindPropertyOffset(R::ClassOf(doll), L"skeletalMesh") : -1;
    void* const m = off >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(doll) + off) : nullptr;
    return m && ue_wrap::engine::TryGetComponentLocation(m, at);
}
bool DollMeshMove(void* doll, const ue_wrap::FVector& to) {
    const int32_t off = doll ? R::FindPropertyOffset(R::ClassOf(doll), L"skeletalMesh") : -1;
    void* const m = off >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(doll) + off) : nullptr;
    void* const sc = R::FindClass(L"SceneComponent");
    ue_wrap::ParamFrame f(sc ? R::FindFunction(sc, L"K2_SetWorldLocation") : nullptr);
    E::SetActorLocation(doll, to);
    return m && f.valid() && f.Set<ue_wrap::FVector>(L"NewLocation", to) && f.Set<bool>(L"bSweep", false) &&
           f.Set<bool>(L"bTeleport", true) && ue_wrap::Call(m, f);
}
bool DollMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "doll" ||
                          coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "corpse";
    return v;
}
// The ragdoll the doll drill lays: the bunny doll, or for `corpse` a zombie's corpse (ragdoll_zombie_C), one no client has.
const wchar_t* DollClass() {
    static const bool corpse = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "corpse";
    return corpse ? L"ragdoll_zombie_C" : L"ragdoll_bunnydoll_C";
}
void DollStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        E::TryGetActorLocation(me, s_base);
        s_have = true;
        const CR::Resolved rc = CR::ResolveClass(DollClass(), CR::AnyFamily(), CR::Load::Immediate);
        void* const cls = rc.state == CR::ClassState::Found ? rc.cls : nullptr;
        const ue_wrap::FVector at{s_base.X + 200.f, s_base.Y, s_base.Z + 40.f};
        void* const a = cls ? E::BeginDeferredSpawn(cls, at, ue_wrap::FRotator{}) : nullptr;
        UE_LOGI("[DOLL] host: laid a %ls (ok=%d)", DollClass(), a && E::FinishDeferredSpawn(a, at, ue_wrap::FRotator{}) ? 1 : 0);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_base.X + 100.f, s_base.Y, s_base.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid())
            s_have = E::TryGetActorLocation(hp->GetActor(), s_base);
    if (!s_have) return;
    void* const doll = Tools2NearestOf(DollClass(), s_base, 2000.f);
    if (host && s_step == 1 && t >= 70000u) {
        s_step = 2;
        ue_wrap::FVector at{};
        const bool ok = DollMeshPlace(doll, at) && DollMeshMove(doll, ue_wrap::FVector{at.X, at.Y + 150.f, at.Z + 20.f});
        UE_LOGI("[DOLL] host: the doll moved 1.5 m aside (ok=%d)", ok ? 1 : 0);
    }
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        const int32_t go = R::FindPropertyOffset(R::ClassOf(me), L"grabbing_actor");
        if (s_did == 0 && t >= 78000u) {
            s_did = 1;
            if (go >= 0) *reinterpret_cast<void**>(static_cast<char*>(me) + go) = doll;
            UE_LOGI("[DOLL] slot 1: its grab of the doll (ok=%d)", go >= 0 && doll ? 1 : 0);
        }
        if (s_did == 1 && t >= 80000u) {
            s_did = 2;
            ue_wrap::FVector at{};
            const bool ok = DollMeshPlace(doll, at) && DollMeshMove(doll, ue_wrap::FVector{at.X + 100.f, at.Y, at.Z + 10.f});
            UE_LOGI("[DOLL] slot 1: the doll moved 1 m along x on its copy (ok=%d)", ok ? 1 : 0);
        }
        if (s_did == 2 && t >= 86000u) {
            s_did = 3;
            if (go >= 0) *reinterpret_cast<void**>(static_cast<char*>(me) + go) = nullptr;
            UE_LOGI("[DOLL] slot 1: its grab released");
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 150000u || t < s_report) return;
    s_report = t + 2000u;
    int n = 0;
    for (void* o : R::FindObjectsByClass(DollClass())) n += o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__");
    ue_wrap::FVector at{};
    DollMeshPlace(doll, at);
    UE_LOGI("[DOLL] %s t=%llu: dolls %d | nearest at (%.0f, %.0f, %.0f)", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u),
            n, at.X, at.Y, at.Z);
    if (host && t >= 130000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=halloween: the Halloween pumpkins, a zombie's rise and the alien dropper (coop/world/
// halloween_sync, coop/creatures/zombie_sync). HOST 60 s: a Halloween master named the gamemode's, three pumpkins 2 to 4 m
// before it, slot 1 sent 1 m before it. Slot 1, 64 s: a pumpkin of its own beside it (the host has none there); 72 s
// the take of the nearest pumpkin (actionOptionIndex). HOST 80 s: a zombie 3 m up beside it (its landing rises it);
// 100 s: the alien summoner 4 m up 15 m away. Every peer, each 2 s from 62 s (`[HLW]`): pumpkins, the master's count,
// zombies and the nearest one's skin, hidden, rise and mesh height, droppers and alien zombies.
bool HalloweenMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "halloween";
    return v;
}
void HalloweenStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_hostDid = 0;
    const auto count = [](const wchar_t* cls) {
        int n = 0;
        for (void* o : R::FindObjectsByClass(cls)) n += o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__");
        return n;
    };
    void* const gm = ue_wrap::world_singleton::Gamemode();
    if (host && s_hostDid == 0 && t >= 60000u) {
        s_hostDid = 1;
        E::TryGetActorLocation(me, s_base);
        s_have = true;
        void* const master = SpawnStamped(L"halloweenMaster_C", ue_wrap::FVector{s_base.X, s_base.Y, s_base.Z - 500.f});
        const bool named = master && gm && BaskWrite(gm, L"halloweenMaster", master);
        int made = 0;
        for (int i = 0; i < 3; ++i)
            made += SpawnStamped(L"halloweenPumpkin_C", ue_wrap::FVector{s_base.X + 200.f + 100.f * i, s_base.Y - 150.f, s_base.Z}) ? 1 : 0;
        UE_LOGI("[HLW] host: a master (named=%d) and %d pumpkin(s)", named ? 1 : 0, made);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_base.X + 100.f, s_base.Y, s_base.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (host && s_hostDid == 1 && t >= 80000u) {
        s_hostDid = 2;
        UE_LOGI("[HLW] host: a zombie 3 m up (ok=%d)",
                SpawnStamped(L"npc_zombie_C", ue_wrap::FVector{s_base.X - 300.f, s_base.Y + 200.f, s_base.Z + 300.f}) ? 1 : 0);
    }
    if (host && s_hostDid == 2 && t >= 100000u) {
        s_hostDid = 3;
        UE_LOGI("[HLW] host: the alien summoner 4 m up (ok=%d)",
                SpawnStamped(L"npc_zombie_alienSummoner_C", ue_wrap::FVector{s_base.X - 1500.f, s_base.Y, s_base.Z + 400.f}) ? 1 : 0);
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid())
            s_have = E::TryGetActorLocation(hp->GetActor(), s_base);
    if (!s_have) return;
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        ue_wrap::FVector mine{};
        E::TryGetActorLocation(me, mine);
        if (s_did == 0 && t >= 64000u) {
            s_did = 1;
            UE_LOGI("[HLW] slot 1: a pumpkin of its own (ok=%d)",
                    SpawnStamped(L"halloweenPumpkin_C", ue_wrap::FVector{mine.X, mine.Y + 300.f, mine.Z}) ? 1 : 0);
        } else if (s_did == 1 && t >= 72000u) {
            s_did = 2;
            void* const p = Tools2NearestOf(L"halloweenPumpkin_C", mine, 1000.f);
            UE_LOGI("[HLW] slot 1: the take of the nearest pumpkin (ran=%d)", BaskCall(p, L"actionOptionIndex", [&](ue_wrap::ParamFrame& f) {
                        f.Set<void*>(L"player", me);
                        f.Set<uint8_t>(L"action", 0);
                    }) ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 136000u || t < s_report) return;
    s_report = t + 2000u;
    int32_t counted = -1;
    void* master = nullptr;
    const int32_t mo = gm ? R::FindPropertyOffset(R::ClassOf(gm), L"halloweenMaster") : -1;
    if (mo >= 0) std::memcpy(&master, static_cast<uint8_t*>(gm) + mo, sizeof(master));
    const int32_t co = master && R::IsLive(master) ? R::FindPropertyOffset(R::ClassOf(master), L"pumpkins") : -1;
    if (co >= 0) std::memcpy(&counted, static_cast<uint8_t*>(master) + co, sizeof(counted));
    void* const z = Tools2NearestOf(L"npc_zombie_C", s_base, 3000.f);
    int skinAt = -1, hidden = -1, rise = -1;
    float meshZ = 0.f;
    if (z) {
        void* body = nullptr;
        const int32_t bo = R::FindPropertyOffset(R::ClassOf(z), L"Mesh");
        if (bo >= 0) std::memcpy(&body, static_cast<uint8_t*>(z) + bo, sizeof(body));
        if (body) {
            meshZ = ue_wrap::engine::GetComponentRelativeLocation(body).Z;
            void* worn = nullptr;
            const int32_t so = R::FindPropertyOffset(R::ClassOf(body), L"SkeletalMesh");
            if (so >= 0) std::memcpy(&worn, static_cast<uint8_t*>(body) + so, sizeof(worn));
            const int32_t lo = R::FindPropertyOffset(R::ClassOf(z), L"randomZombieSkin");
            struct Arr { void* const* d; int32_t n, m; } a{};
            if (lo >= 0) std::memcpy(&a, static_cast<uint8_t*>(z) + lo, sizeof(a));
            for (int32_t i = 0; worn && a.d && i < a.n && i < 256; ++i)
                if (a.d[i] == worn) skinAt = i;
        }
        int32_t off = -1;
        uint8_t mask = 0;
        if (R::FindBoolProperty(R::ClassOf(z), L"bHidden", off, mask) && off >= 0) hidden = (static_cast<uint8_t*>(z)[off] & mask) ? 1 : 0;
        void* anim = nullptr;
        const int32_t ao = R::FindPropertyOffset(R::ClassOf(z), L"anim");
        if (ao >= 0) std::memcpy(&anim, static_cast<uint8_t*>(z) + ao, sizeof(anim));
        if (anim && R::IsLive(anim) && R::FindBoolProperty(R::ClassOf(anim), L"rise", off, mask) && off >= 0)
            rise = (static_cast<uint8_t*>(anim)[off] & mask) ? 1 : 0;
    }
    UE_LOGI("[HLW] %s t=%llu: pumpkins %d (counted %d) | zombies %d, nearest skin %d hidden %d rise %d mesh %.0f | droppers %d | "
            "alien zombies %d",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), count(L"halloweenPumpkin_C"), counted,
            count(L"npc_zombie_C"), skinAt, hidden, rise, meshZ, count(L"ufoAlienDropper_C"), count(L"npc_zombie_alien_C"));
    if (host && t >= 134000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=pranks: the eventer's pranks made the host's (coop/world/prank_sync, the catch). HOST 60 s: the
// salt event; 66 s: the oil prank; 72 s: the jumping alien prank; 80 s: the nearest alien shown, as its box does.
// Every peer, each 2 s from 62 s (`[PRANK]`): salt piles, oil spawners, oil stains, aliens and whether the nearest hides.
bool PrankMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "pranks";
    return v;
}
void PrankStep(bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    namespace EF = coop::event_fire_sync;
    static int s_did = 0;
    if (host && s_did == 0 && t >= 60000u) {
        s_did = 1;
        UE_LOGI("[PRANK] host: the salt event (ok=%d)", EF::HostFire(EF::FireKind::RunEvent, L"salt", L"") ? 1 : 0);
    } else if (host && s_did == 1 && t >= 66000u) {
        s_did = 2;
        UE_LOGI("[PRANK] host: the oil prank (ok=%d)", EF::HostFire(EF::FireKind::SpecialEvent, L"oil", L"") ? 1 : 0);
    } else if (host && s_did == 2 && t >= 72000u) {
        s_did = 3;
        UE_LOGI("[PRANK] host: the jumping alien (ok=%d)", EF::HostFire(EF::FireKind::SpecialEvent, L"alienJump", L"") ? 1 : 0);
    } else if (host && s_did == 3 && t >= 80000u) {
        s_did = 4;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        void* const a = Tools2NearestOf(L"alienJump_C", at, 1e6f);
        UE_LOGI("[PRANK] host: the alien shown (ok=%d)", a && E::SetActorHiddenInGame(a, false) ? 1 : 0);
    }
    const auto count = [](const wchar_t* cls) {
        int n = 0;
        for (void* o : R::FindObjectsByClass(cls)) n += o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__");
        return n;
    };
    static uint64_t s_report = 0;
    if (t < 62000u || t > 112000u || t < s_report) return;
    s_report = t + 2000u;
    ue_wrap::FVector at{};
    E::TryGetActorLocation(me, at);
    void* const a = Tools2NearestOf(L"alienJump_C", at, 1e6f);
    int hidden = -1;
    int32_t off = -1;
    uint8_t mask = 0;
    if (a && R::FindBoolProperty(R::ClassOf(a), L"bHidden", off, mask) && off >= 0) hidden = (static_cast<uint8_t*>(a)[off] & mask) ? 1 : 0;
    UE_LOGI("[PRANK] %s t=%llu: salt piles %d | oil spawners %d | oil stains %d | aliens %d (nearest hidden %d)",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), count(L"saltpile_C"), count(L"oilStainSpawn_C"),
            count(L"grime_oil_C"), count(L"alienJump_C"), hidden);
    if (host && t >= 110000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=easter: the Easter bunny the host's (coop/world/easter_sync, coop/world/prank_sync). HOST 60 s:
// an ominous bunny 3 m before it, slot 1 sent 1 m before it; 64 s: its talk's end (fin: the eggs and the thrown items).
// Slot 1, 72 s: an egg given to the bunny (playerUsedOn). HOST 84 s: the bunny hidden, as an eaten egg's spawner does;
// 92 s: the bunny ended with its eggs out (the angry bunny). Every peer, each 2 s from 62 s (`[EASTER]`): bunnies and
// whether the nearest hides, eggs, angry bunnies.
bool EasterMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "easter";
    return v;
}
void EasterStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_hostDid = 0;
    const auto count = [](const wchar_t* cls) {
        int n = 0;
        for (void* o : R::FindObjectsByClass(cls)) n += o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__");
        return n;
    };
    const auto bunny = [&]() { return Tools2NearestOf(L"ominousBunny_C", s_base, 5000.f); };
    if (host && s_hostDid == 0 && t >= 60000u) {
        s_hostDid = 1;
        E::TryGetActorLocation(me, s_base);
        s_have = true;
        UE_LOGI("[EASTER] host: an ominous bunny (ok=%d)",
                SpawnStamped(L"ominousBunny_C", ue_wrap::FVector{s_base.X + 300.f, s_base.Y, s_base.Z}) ? 1 : 0);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_base.X + 150.f, s_base.Y + 100.f, s_base.Z + 20.f}, ue_wrap::FRotator{});
    } else if (host && s_hostDid == 1 && t >= 64000u) {
        s_hostDid = 2;
        UE_LOGI("[EASTER] host: the bunny's talk ends (ran=%d)", BaskCall(bunny(), L"fin") ? 1 : 0);
    } else if (host && s_hostDid == 2 && t >= 84000u) {
        s_hostDid = 3;
        void* const b = bunny();
        UE_LOGI("[EASTER] host: the bunny hidden (ok=%d)", b && E::SetActorHiddenInGame(b, true) ? 1 : 0);
    } else if (host && s_hostDid == 3 && t >= 92000u) {
        s_hostDid = 4;
        UE_LOGI("[EASTER] host: the bunny ended (ok=%d)", E::DestroyActor(bunny()) ? 1 : 0);
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid())
            s_have = E::TryGetActorLocation(hp->GetActor(), s_base);
    if (!s_have) return;
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        if (s_did == 0 && t >= 72000u) {
            s_did = 1;
            void* const egg = Tools2NearestOf(L"prop_easteregg_bunnyOwn_C", s_base, 1e7f);
            UE_LOGI("[EASTER] slot 1: an egg given to the bunny (egg=%d ran=%d)", egg ? 1 : 0,
                    BaskCall(bunny(), L"playerUsedOn", [&](ue_wrap::ParamFrame& f) {
                        f.Set<void*>(L"player", me);
                        f.Set<void*>(L"holdObject", egg);
                    }) ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 116000u || t < s_report) return;
    s_report = t + 2000u;
    void* const b = bunny();
    int hidden = -1;
    int32_t off = -1;
    uint8_t mask = 0;
    if (b && R::FindBoolProperty(R::ClassOf(b), L"bHidden", off, mask) && off >= 0) hidden = (static_cast<uint8_t*>(b)[off] & mask) ? 1 : 0;
    UE_LOGI("[EASTER] %s t=%llu: bunnies %d (nearest hidden %d) | eggs %d | angry bunnies %d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), count(L"ominousBunny_C"), hidden, count(L"prop_easteregg_bunnyOwn_C"),
            count(L"superHolyShitAngryBunny_C"));
    if (host && t >= 114000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=church: the church and the fires the host's (coop/world/prank_sync, the catch, the refusals).
// HOST 60 s: the wandering church moved 8 m; 66 s: a lightning height probe 15 m away (its strikes); 72 s: a green fire
// 6 m before it; 84 s: that fire ended. Every peer, each 2 s from 62 s (`[CHURCH]`): the church's place, green fires,
// lightning strikes and probes.
bool ChurchMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "church";
    return v;
}
void ChurchStep(bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static int s_did = 0;
    static ue_wrap::FVector s_base{};
    const auto count = [](const wchar_t* cls) {
        int n = 0;
        for (void* o : R::FindObjectsByClass(cls)) n += o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__");
        return n;
    };
    const auto church = []() -> void* {
        for (void* o : R::FindObjectsByClass(L"church_C"))
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) return o;
        return nullptr;
    };
    if (host && s_did == 0 && t >= 60000u) {
        s_did = 1;
        E::TryGetActorLocation(me, s_base);
        void* const c = church();
        ue_wrap::FVector at{};
        const bool ok = c && E::TryGetActorLocation(c, at) && E::SetActorLocation(c, ue_wrap::FVector{at.X + 800.f, at.Y, at.Z});
        UE_LOGI("[CHURCH] host: the church moved 8 m (ok=%d)", ok ? 1 : 0);
    } else if (host && s_did == 1 && t >= 66000u) {
        s_did = 2;
        UE_LOGI("[CHURCH] host: a lightning probe (ok=%d)",
                SpawnStamped(L"lightningHeightAnalyzer_C", ue_wrap::FVector{s_base.X + 1500.f, s_base.Y, s_base.Z}) ? 1 : 0);
    } else if (host && s_did == 2 && t >= 72000u) {
        s_did = 3;
        UE_LOGI("[CHURCH] host: a green fire (ok=%d)",
                SpawnStamped(L"greenfire_C", ue_wrap::FVector{s_base.X + 600.f, s_base.Y, s_base.Z}) ? 1 : 0);
    } else if (host && s_did == 3 && t >= 84000u) {
        s_did = 4;
        UE_LOGI("[CHURCH] host: the green fire ended (ok=%d)", E::DestroyActor(Tools2NearestOf(L"greenfire_C", s_base, 3000.f)) ? 1 : 0);
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 102000u || t < s_report) return;
    s_report = t + 2000u;
    ue_wrap::FVector at{};
    if (void* const c = church()) E::TryGetActorLocation(c, at);
    UE_LOGI("[CHURCH] %s t=%llu: church at (%.0f, %.0f, %.0f) | green fires %d | strikes %d | probes %d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), at.X, at.Y, at.Z, count(L"greenfire_C"), count(L"lightningStrike_C"),
            count(L"lightningHeightAnalyzer_C"));
    if (host && t >= 100000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=apparitions: the world's movers the host's, the falling sky each player's (coop/world/prank_sync).
// HOST 60 s: the wandering graffiti moved 3 m; 66 s: the falling sky's trigger touched by slot 1's puppet (refused).
// Every peer, each 2 s from 62 s (`[APPAR]`): the graffiti's place, falling-sky triggers and skies, mannequin movers,
// spookers.
bool ApparMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "apparitions";
    return v;
}
void ApparStep(bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static int s_did = 0;
    const auto first = [](const wchar_t* cls) -> void* {
        for (void* o : R::FindObjectsByClass(cls))
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) return o;
        return nullptr;
    };
    const auto count = [](const wchar_t* cls) {
        int n = 0;
        for (void* o : R::FindObjectsByClass(cls)) n += o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__");
        return n;
    };
    if (host && s_did == 0 && t >= 60000u) {
        s_did = 1;
        void* const g = first(L"rorGraf_C");
        ue_wrap::FVector at{};
        const bool ok = g && E::TryGetActorLocation(g, at) && E::SetActorLocation(g, ue_wrap::FVector{at.X + 300.f, at.Y, at.Z});
        UE_LOGI("[APPAR] host: the graffiti moved 3 m (ok=%d)", ok ? 1 : 0);
    } else if (host && s_did == 1 && t >= 66000u) {
        s_did = 2;
        coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(1);
        void* const body = rp && rp->valid() ? rp->GetActor() : nullptr;
        void* const trig = first(L"triggerFallingSky_C");
        const bool ran = body && BaskCall(trig,
            L"BndEvt__triggerFallingSky_Sphere_K2Node_ComponentBoundEvent_0_ComponentBeginOverlapSignature__DelegateSignature",
            [&](ue_wrap::ParamFrame& f) { f.Set<void*>(L"OtherActor", body); });
        UE_LOGI("[APPAR] host: slot 1's puppet touches the falling sky's trigger (trigger=%d ran=%d)", trig ? 1 : 0, ran ? 1 : 0);
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 90000u || t < s_report) return;
    s_report = t + 2000u;
    ue_wrap::FVector at{};
    if (void* const g = first(L"rorGraf_C")) E::TryGetActorLocation(g, at);
    UE_LOGI("[APPAR] %s t=%llu: graffiti at (%.0f, %.0f, %.0f) | sky triggers %d, skies %d | mannequin movers %d | spookers %d",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), at.X, at.Y, at.Z, count(L"triggerFallingSky_C"),
            count(L"skyFallingEvent_C"), count(L"mannequinTp_C"), count(L"spooker_C"));
    if (host && t >= 88000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=hunt: the host's hunters go for the nearest player (coop/creatures/hunt_target). HOST 60 s: slot 1
// sent 25 m away; 64 s: a wasp swarm and a Krampus 5 m from slot 1; 96 s: both ended. Every peer, each 2 s from 62 s
// (`[HUNT]`): the swarm's and the Krampus's distance to the host's player and to slot 1's.
bool HuntMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "hunt";
    return v;
}
void HuntStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static int s_did = 0;
    static ue_wrap::FVector s_base{};
    const ue_wrap::FVector away{s_base.X + 2500.f, s_base.Y, s_base.Z + 20.f};
    if (host && s_did == 0 && t >= 60000u) {
        s_did = 1;
        E::TryGetActorLocation(me, s_base);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_base.X + 2500.f, s_base.Y, s_base.Z + 20.f}, ue_wrap::FRotator{});
        UE_LOGI("[HUNT] host: slot 1 sent 25 m away");
    } else if (host && s_did == 1 && t >= 64000u) {
        s_did = 2;
        const bool w = SpawnStamped(L"waspSwarm_C", ue_wrap::FVector{away.X + 300.f, away.Y + 300.f, away.Z + 100.f}) != nullptr;
        const bool k = SpawnStamped(L"npc_krampus_C", ue_wrap::FVector{away.X + 500.f, away.Y - 300.f, away.Z + 50.f}) != nullptr;
        UE_LOGI("[HUNT] host: a wasp swarm (ok=%d) and a Krampus (ok=%d) by slot 1", w ? 1 : 0, k ? 1 : 0);
    } else if (host && s_did == 2 && t >= 96000u) {
        s_did = 3;
        E::DestroyActor(Tools2NearestOf(L"waspSwarm_C", away, 1e6f));
        E::DestroyActor(Tools2NearestOf(L"npc_krampus_C", away, 1e6f));
        UE_LOGI("[HUNT] host: both ended");
    }
    if (!host || s_did < 2) return;
    static uint64_t s_report = 0;
    if (t < 62000u || t > 100000u || t < s_report) return;
    s_report = t + 2000u;
    coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(1);
    void* const p1 = rp && rp->valid() ? rp->GetActor() : nullptr;
    const auto dist = [](void* a, void* b) {
        ue_wrap::FVector p{}, q{};
        if (!a || !b || !E::TryGetActorLocation(a, p) || !E::TryGetActorLocation(b, q)) return -1.f;
        return std::sqrt((p.X - q.X) * (p.X - q.X) + (p.Y - q.Y) * (p.Y - q.Y) + (p.Z - q.Z) * (p.Z - q.Z)) / 100.f;
    };
    void* const w = Tools2NearestOf(L"waspSwarm_C", away, 1e6f);
    void* const k = Tools2NearestOf(L"npc_krampus_C", away, 1e6f);
    UE_LOGI("[HUNT] host t=%llu: swarm to host %.1f m, to slot 1 %.1f m | Krampus to host %.1f m, to slot 1 %.1f m",
            static_cast<unsigned long long>(t / 1000u), dist(w, me), dist(w, p1), dist(k, me), dist(k, p1));
    if (t >= 98000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=charge: the two battery chargers. HOST 60 s: a battery charger 2 m before it, powered, slot 1 at
// 20; a car battery charger 1.5 m to its side, its cord in by its own cordPlugged; an ATV battery beside that at 10.
// Slot 1, 80 s: its take of the battery charger's slot 1 (lookingAt 0, its press); 95 s: both clips of the car charger on
// the battery, red on red and blue on blue. Every peer, each 5 s from 62 s (`[CHARGE]`): the charger's slots, powered and
// plugged; the car charger's clips, done and cord; the battery's charge and pins.
bool ChargeMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "charge";
    return v;
}
bool ProbeSetBool(void* o, const wchar_t* n, bool v) {
    int32_t off = -1;
    uint8_t mask = 0;
    if (!o || !R::FindBoolProperty(R::ClassOf(o), n, off, mask) || off < 0) return false;
    uint8_t& b = static_cast<uint8_t*>(o)[off];
    b = v ? static_cast<uint8_t>(b | mask) : static_cast<uint8_t>(b & ~mask);
    return true;
}
int ProbeGetBool(void* o, const wchar_t* n) {
    int32_t off = -1;
    uint8_t mask = 0;
    if (!o || !R::FindBoolProperty(R::ClassOf(o), n, off, mask) || off < 0) return -1;
    return (static_cast<uint8_t*>(o)[off] & mask) ? 1 : 0;
}
float ProbeGetFloat(void* o, const wchar_t* n) {
    const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), n) : -1;
    float v = -99.f;
    if (off >= 0) std::memcpy(&v, static_cast<uint8_t*>(o) + off, sizeof(v));
    return v;
}
void** ProbeRef(void* o, const wchar_t* n) {
    const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), n) : -1;
    return off >= 0 ? reinterpret_cast<void**>(static_cast<uint8_t*>(o) + off) : nullptr;
}
unsigned ProbeEid(void* o) {
    return o && R::IsLive(o) ? static_cast<unsigned>(coop::element::Registry::Get().EidForActor(o)) : 0u;
}
void ChargeStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_haveBase = false;
    static int s_step = 0;
    auto spot = [&](int k) {
        return ue_wrap::FVector{s_base.X, s_base.Y + 150.f * static_cast<float>(k), s_base.Z + 30.f};
    };
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 200.f, at.Y, at.Z};
        s_haveBase = true;
        void* const ch = SpawnStamped(L"prop_batteryCharger_C", spot(0));
        void* const car = SpawnStamped(L"prop_carBatteryCharger_C", spot(1));
        void* const bat = SpawnStamped(L"prop_atvcarbattery_C", spot(2));
        const bool b1 = SetFloat(ch, L"b1", 20.f) && ProbeSetBool(ch, L"powered", true);
        // The cord's own event: it sets `plugged` and turns the charger's tick on, which the flag alone does not.
        ue_wrap::ParamFrame cf(car ? R::FindDispatchFunctionCached(R::ClassOf(car), L"cordPlugged") : nullptr);
        const bool cord = cf.valid() && ue_wrap::Call(car, cf);
        const bool charge = SetFloat(bat, L"battery", 10.f);
        UE_LOGI("[CHARGE] host: laid charger=%d car=%d battery=%d (slot 1 at 20 and powered=%d, cord=%d, charge 10=%d)",
                ch ? 1 : 0, car ? 1 : 0, bat ? 1 : 0, b1 ? 1 : 0, cord ? 1 : 0, charge ? 1 : 0);
        for (int k = 1; k <= 2; ++k)
            coop::teleport_client::OrderToPose(session, k, ue_wrap::FVector{at.X + 80.f, at.Y + 60.f * k, at.Z + 20.f},
                                               ue_wrap::FRotator{});
    }
    if (!host && !s_haveBase) {
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 200.f, at.Y, at.Z};
                s_haveBase = WireNearest(L"prop_batteryCharger_C", spot(0)) != nullptr;
            }
        }
    }
    if (!s_haveBase) return;
    void* const ch = WireNearest(L"prop_batteryCharger_C", spot(0));
    void* const car = WireNearest(L"prop_carBatteryCharger_C", spot(1));
    void* const bat = WireNearest(L"prop_atvcarbattery_C", spot(2));
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        if (s_step == 0 && t >= 80000u && ch) {
            s_step = 1;
            const int32_t lo = R::FindPropertyOffset(R::ClassOf(ch), L"lookingAt");
            if (lo >= 0) *reinterpret_cast<int32_t*>(static_cast<uint8_t*>(ch) + lo) = 0;
            ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(ch), L"actionOptionIndex"));
            bool ran = false;
            if (f.valid()) {
                f.Set<void*>(L"player", me);
                f.Set<uint8_t>(L"action", 4);
                ran = ue_wrap::Call(ch, f);
            }
            UE_LOGI("[CHARGE] slot 1: its take of the charger's slot 1 (lookingAt=%d, ran=%d)", lo >= 0 ? 1 : 0, ran ? 1 : 0);
        }
        if (s_step == 1 && t >= 95000u && car && bat) {
            s_step = 2;
            void** const red = ProbeRef(car, L"carBatteryRed");
            void** const blue = ProbeRef(car, L"carBatteryBlue");
            if (red) *red = bat;
            if (blue) *blue = bat;
            const bool ok = red && blue && ProbeSetBool(car, L"pluggedRedToRed", true) &&
                            ProbeSetBool(car, L"pluggedBlueToRed", false);
            UE_LOGI("[CHARGE] slot 1: both clips of the car charger on the battery, red on red (ok=%d)", ok ? 1 : 0);
        }
    }
    static uint64_t s_next = 0;
    if (t < 62000u || t > 200000u || t < s_next) return;
    s_next = t + 5000u;
    void** const red = ProbeRef(car, L"carBatteryRed");
    void** const blue = ProbeRef(car, L"carBatteryBlue");
    const int32_t po = ch ? R::FindPropertyOffset(R::ClassOf(ch), L"plugged") : -1;
    UE_LOGI("[CHARGE] %s t=%llu: charger eid=%u slots %.1f %.1f %.1f %.1f powered=%d plugged=%d | car eid=%u red=%u "
            "blue=%u redToRed=%d blueToRed=%d done=%d cord=%d | battery eid=%u charge=%.2f pins %d/%d",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), ProbeEid(ch), ProbeGetFloat(ch, L"b1"),
            ProbeGetFloat(ch, L"b2"), ProbeGetFloat(ch, L"b3"), ProbeGetFloat(ch, L"b4"), ProbeGetBool(ch, L"powered"),
            po >= 0 ? *reinterpret_cast<int32_t*>(static_cast<uint8_t*>(ch) + po) : -1, ProbeEid(car),
            ProbeEid(red ? *red : nullptr), ProbeEid(blue ? *blue : nullptr), ProbeGetBool(car, L"pluggedRedToRed"),
            ProbeGetBool(car, L"pluggedBlueToRed"), ProbeGetBool(car, L"doneCharging"), ProbeGetBool(car, L"plugged"),
            ProbeEid(bat), ProbeGetFloat(bat, L"battery"), ProbeGetBool(bat, L"plugged_red"),
            ProbeGetBool(bat, L"plugged_blue"));
    if (host && t >= 160000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=spray: the save's fridge's doors and a pressure washer's spray. Every peer, 35 s: the save's fridge
// nearest the host's spot and the cleanable stain nearest it. Slot 1: 40 s beside the fridge; 50 s its open of the bottom
// door, 58 s its close; the host 64 s its open of the top door, 72 s its close. Slot 1: 80 s 3 m from the stain, a pressure
// washer in its hand, filled; 82-90 s its left button held at the stain. The host: 96 s the same, 98-106 s. Every peer, each
// 2 s (`[SPRAY]`): each door's `opened`, the fridge's `openedtop`/`openedbottom`, the stain's process and the judge's counts.
bool SprayMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "spray";
    return v;
}
void* SprayDoor(void* fridge, const wchar_t* comp) {
    const int32_t co = fridge ? R::FindPropertyOffset(R::ClassOf(fridge), comp) : -1;
    void* const c = co >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(fridge) + co) : nullptr;
    const int32_t ao = c ? R::FindPropertyOffset(R::ClassOf(c), L"ChildActor") : -1;
    void* const a = ao >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(c) + ao) : nullptr;
    return a && R::IsLive(a) ? a : nullptr;
}
void SprayStep(bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    static void* s_fridge = nullptr;
    static ue_wrap::FVector s_stain{};
    static bool s_have = false, s_haveStain = false;
    static int s_step = 0;
    const ue_wrap::FVector spot{-1044.f, 576.f, 6651.f};
    if (!s_have && t >= 35000u) {
        s_have = true;
        s_fridge = WireNearest(L"prop_fridge_C", spot);
        if (!s_fridge) {
            float best = 1e18f;
            for (void* o : R::FindObjectsByClass(L"prop_fridge_C")) {
                ue_wrap::FVector q{};
                if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
                const float d = (q.X - spot.X) * (q.X - spot.X) + (q.Y - spot.Y) * (q.Y - spot.Y);
                if (d < best) { best = d; s_fridge = o; }
            }
        }
        void* const d = NearestStain(spot, 50.f);
        s_haveStain = d && E::TryGetActorLocation(d, s_stain);
        ue_wrap::FVector f{};
        if (s_fridge) E::TryGetActorLocation(s_fridge, f);
        void* const db = SprayDoor(s_fridge, L"door_b");
        void* const dt = SprayDoor(s_fridge, L"door_t");
        UE_LOGI("[SPRAY] %s: the fridge %p at (%.0f,%.0f,%.0f), doors b=%p '%ls' t=%p '%ls'; the stain %ls at (%.0f,%.0f,%.0f)",
                host ? "host" : "client", s_fridge, f.X, f.Y, f.Z, db, db ? ue_wrap::prop::GetKeyString(db).c_str() : L"",
                dt, dt ? ue_wrap::prop::GetKeyString(dt).c_str() : L"", d ? R::ClassNameOf(d).c_str() : L"(none)",
                s_stain.X, s_stain.Y, s_stain.Z);
    }
    if (!s_have) return;
    void* const doorB = SprayDoor(s_fridge, L"door_b");
    void* const doorT = SprayDoor(s_fridge, L"door_t");
    auto stand = [&](const ue_wrap::FVector& at, float off) {
        ue_wrap::FVector body{};
        E::TryGetActorLocation(me, body);
        return E::TeleportTo(me, ue_wrap::FVector{at.X + off, at.Y, at.Z + 100.f}, ue_wrap::FRotator{});
    };
    auto door = [](void* d, bool open) {
        return d && (open ? ue_wrap::swinger::CallOpen(d, false) : ue_wrap::swinger::CallClose(d));
    };
    auto lmb = [&](const wchar_t* fn) {
        void* const hand = coop::hand_item::LocalHandActor();
        ue_wrap::ParamFrame f(hand ? R::FindDispatchFunctionCached(R::ClassOf(hand), fn) : nullptr);
        if (!f.valid()) return false;
        f.Set<void*>(L"player", me);
        return ue_wrap::Call(hand, f);
    };
    auto aim = [&]() {
        ue_wrap::FVector eye{};
        if (s_haveStain && E::ReadMainPlayerCameraLocation(me, eye))
            E::SetControlRotation(E::GetController(me), coop::director::LookAt(eye, s_stain));
    };
    // The sprayer's own timeline: slot 1 from 80 s, the host from 96 s.
    const uint64_t base = slot1 ? 80000u : 96000u;
    if ((slot1 || host) && s_haveStain) {
        if (s_step == 10 && t >= base) {
            s_step = 11;
            const bool st = stand(s_stain, 300.f);
            const bool in = coop::dev::drill_hand::TakeIntoHandNow(L"rifle_4", L"prop_waterShooter_C");
            void* const hand = coop::hand_item::LocalHandActor();
            const bool full = hand && SetFloat(hand, L"level", 100.f);
            UE_LOGI("[SPRAY] %s: 3 m from the stain (ok=%d), a pressure washer in hand (ok=%d, %ls), filled (ok=%d)",
                    host ? "host" : "slot 1", st ? 1 : 0, in ? 1 : 0,
                    hand ? R::ClassNameOf(hand).c_str() : L"nothing", full ? 1 : 0);
        }
        if (s_step == 11 && t >= base + 2000u) { s_step = 12; aim(); UE_LOGI("[SPRAY] %s: its button down (ran=%d)", host ? "host" : "slot 1", lmb(L"playerHandUse_LMB") ? 1 : 0); }
        if (s_step == 12) aim();
        if (s_step == 12 && t >= base + 10000u) { s_step = 13; UE_LOGI("[SPRAY] %s: its button up (ran=%d)", host ? "host" : "slot 1", lmb(L"playerHandRelease_LMB") ? 1 : 0); }
    }
    if (slot1 && s_fridge) {
        ue_wrap::FVector f{};
        E::TryGetActorLocation(s_fridge, f);
        if (s_step == 0 && t >= 40000u) { s_step = 1; UE_LOGI("[SPRAY] slot 1: beside the fridge (ok=%d)", stand(f, 200.f) ? 1 : 0); }
        if (s_step == 1 && t >= 50000u) { s_step = 2; UE_LOGI("[SPRAY] slot 1: its open of the bottom door (ran=%d)", door(doorB, true) ? 1 : 0); }
        if (s_step == 2 && t >= 58000u) { s_step = 10; UE_LOGI("[SPRAY] slot 1: its close of the bottom door (ran=%d)", door(doorB, false) ? 1 : 0); }
    }
    if (host && s_fridge) {
        if (s_step == 0 && t >= 64000u) { s_step = 1; UE_LOGI("[SPRAY] host: its open of the top door (ran=%d)", door(doorT, true) ? 1 : 0); }
        if (s_step == 1 && t >= 72000u) { s_step = 10; UE_LOGI("[SPRAY] host: its close of the top door (ran=%d)", door(doorT, false) ? 1 : 0); }
    }
    static uint64_t s_next = 0;
    if (t < 44000u || t > 125000u || t < s_next) return;
    s_next = t + 2000u;
    auto flag = [](void* o, const wchar_t* n) {
        int32_t off = -1;
        uint8_t mask = 0;
        return o && R::FindBoolProperty(R::ClassOf(o), n, off, mask) ? ((*(static_cast<uint8_t*>(o) + off) & mask) ? 1 : 0) : -1;
    };
    float process = -1.f;
    if (s_haveStain) {
        void* const d = NearestStain(s_stain, 0.f);
        ue_wrap::FVector q{};
        if (d && E::TryGetActorLocation(d, q) && std::fabs(q.X - s_stain.X) < 5.f && std::fabs(q.Y - s_stain.Y) < 5.f)
            ue_wrap::grime::ReadProcess(d, process);
    }
    const coop::grime_judge::Stats j = coop::grime_judge::GetStats();
    UE_LOGI("[SPRAY] %s t=%llu: doors b %d t %d; the fridge's bottom %d top %d powered %d; the stain %.1f; drops %zu; judge "
            "asked %llu granted %llu tool %llu notool %llu reach %llu",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), flag(doorB, L"opened"),
            flag(doorT, L"opened"), flag(s_fridge, L"openedbottom"), flag(s_fridge, L"openedtop"), flag(s_fridge, L"powered"),
            process, R::FindObjectsByClass(L"prop_sponge_p_C").size(), static_cast<unsigned long long>(j.asked),
            static_cast<unsigned long long>(j.granted), static_cast<unsigned long long>(j.toolGrants),
            static_cast<unsigned long long>(j.refusedNotool), static_cast<unsigned long long>(j.refusedReach));
    if (host && t >= 118000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=rake: a rake's swing over fallen leaves. Every peer, 35 s: two fallen-leaves decals laid on the floor
// beside the host's spot, the same places on every peer. Slot 1: 50 s 1.2 m off the leaf,
// a rake in its hand (0.5 m off); from 52 s its view on the leaf; 54 s and 60 s its RMB (the swing whose `clean` notify rakes). The host:
// 72 s the same on the leaf nearest that one, 76 s and 82 s its RMB. Every peer, each 2 s (`[RAKE]`): whether each leaf still
// stands, the leaf clumps within 1 m of it and the grime judge's held destroys.
bool RakeMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "rake";
    return v;
}
void* RakeLeafNear(const ue_wrap::FVector& at, float within, const ue_wrap::FVector* not_at) {
    void* best = nullptr;
    float bestD = within * within;
    for (void* o : R::FindObjectsByClass(L"grime_fallenLeaves_C")) {
        ue_wrap::FVector q{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
        if (not_at && std::fabs(q.X - not_at->X) < 30.f && std::fabs(q.Y - not_at->Y) < 30.f) continue;
        const float d = (q.X - at.X) * (q.X - at.X) + (q.Y - at.Y) * (q.Y - at.Y) + (q.Z - at.Z) * (q.Z - at.Z);
        if (d < bestD) { bestD = d; best = o; }
    }
    return best;
}
void RakeStep(bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    static ue_wrap::FVector s_leaf[2]{};
    static bool s_have[2] = {false, false};
    static int s_step = 0;
    static uint64_t s_tryAt = 0;
    const ue_wrap::FVector spot{-1044.f, 576.f, 6651.f};
    // Two leaves on the floor beside the host's spot, laid by every peer at the same place, as a save's leaves stand: the same
    // position, so the same grime key on each machine (the spill lane takes only a leaf spawner's own).
    if (!s_have[0] && t >= 35000u && t >= s_tryAt) {
        s_tryAt = t + 1000u;
        const CR::Resolved rc = CR::ResolveClass(L"grime_fallenLeaves_C", CR::AnyFamily(), CR::Load::Immediate);
        for (int i = 0; i < 2 && rc.cls; ++i) {
            // The first 1.5 m off the spot (slot 1 is moved beside it), the second 0.5 m behind it (the host stays where it is:
            // a teleport of the host's own body measured landing it under the world).
            s_leaf[i] = ue_wrap::FVector{i == 0 ? spot.X + 150.f : spot.X - 50.f, spot.Y, spot.Z - 88.f};
            void* const l = E::SpawnActor(rc.cls, s_leaf[i]);
            s_have[i] = l != nullptr;
            UE_LOGI("[RAKE] %s: leaf %d laid at (%.0f,%.0f,%.0f) (ok=%d)", host ? "host" : "client", i + 1, s_leaf[i].X,
                    s_leaf[i].Y, s_leaf[i].Z, l ? 1 : 0);
        }
    }
    auto rmb = [&](const wchar_t* fn) {
        void* const hand = coop::hand_item::LocalHandActor();
        ue_wrap::ParamFrame f(hand ? R::FindDispatchFunctionCached(R::ClassOf(hand), fn) : nullptr);
        if (!f.valid()) return false;
        f.Set<void*>(L"player", me);
        return ue_wrap::Call(hand, f);
    };
    const int k = slot1 ? 0 : 1;
    const uint64_t base = slot1 ? 50000u : 72000u;
    if ((slot1 || host) && s_have[k]) {
        const ue_wrap::FVector& at = s_leaf[k];
        if (s_step == 0 && t >= base) {
            s_step = 1;
            const bool st = host || E::TeleportTo(me, ue_wrap::FVector{at.X + 50.f, at.Y, spot.Z}, ue_wrap::FRotator{});
            UE_LOGI("[RAKE] %s: 0.5 m off its leaf (ok=%d), a rake in hand (ok=%d)", host ? "host" : "slot 1", st ? 1 : 0,
                    coop::dev::drill_hand::TakeIntoHandNow(L"rake", L"prop_rake_C") ? 1 : 0);
        }
        if (s_step >= 1 && s_step < 9 && t >= base + 2000u) {
            ue_wrap::FVector eye{};
            if (E::ReadMainPlayerCameraLocation(me, eye))
                E::SetControlRotation(E::GetController(me), coop::director::LookAt(eye, at));
        }
        if ((s_step == 1 && t >= base + 4000u) || (s_step == 3 && t >= base + 10000u)) {
            ++s_step;
            const bool ran = rmb(L"playerHandUse_RMB");
            void* const rake = coop::hand_item::LocalHandActor();   // the swing's montage runs the clean notify itself
            UE_LOGI("[RAKE] %s: its RMB (ran=%d)", host ? "host" : "slot 1", ran ? 1 : 0);
            {   // what the rake's own trace meets: the view, the arm's 200, WorldStatic and WorldDynamic
                ue_wrap::FVector eye{}, body{};
                E::ReadMainPlayerCameraLocation(me, eye);
                E::TryGetActorLocation(me, body);
                const ue_wrap::FRotator rot = E::GetControlRotation(E::GetController(me));
                const float pr = rot.Pitch * 0.0174533f, yr = rot.Yaw * 0.0174533f;
                const ue_wrap::FVector end{eye.X + 200.f * std::cos(pr) * std::cos(yr), eye.Y + 200.f * std::cos(pr) * std::sin(yr),
                                           eye.Z + 200.f * std::sin(pr)};
                const uint8_t types[2] = {0, 1};
                void* const ign[1] = {me};
                ue_wrap::trace::Hit h;
                const bool tr = ue_wrap::trace::LineHitForObjects(rake ? rake : me, eye, end, types, 2, ign, 1, &h);
                UE_LOGI("[RAKE] %s: body (%.0f,%.0f,%.0f) eye (%.0f,%.0f,%.0f) pitch %.0f; trace %d blocked %d by %ls at (%.0f,%.0f,%.0f), "
                        "%.0f from the leaf", host ? "host" : "slot 1", body.X, body.Y, body.Z, eye.X, eye.Y, eye.Z, rot.Pitch, tr ? 1 : 0,
                        h.blocked ? 1 : 0, h.actor ? R::ClassNameOf(h.actor).c_str() : L"-", h.point.X, h.point.Y, h.point.Z,
                        std::sqrt((h.point.X - at.X) * (h.point.X - at.X) + (h.point.Y - at.Y) * (h.point.Y - at.Y) +
                                  (h.point.Z - at.Z) * (h.point.Z - at.Z)));
            }
        }
        if ((s_step == 2 && t >= base + 6000u) || (s_step == 4 && t >= base + 12000u)) {
            ++s_step;
            if (s_step == 5) s_step = 9;
            rmb(L"playerHandRelease_RMB");
        }
    }
    static uint64_t s_next = 0;
    if (t < 44000u || t > 125000u || t < s_next) return;
    s_next = t + 2000u;
    int stands[2] = {-1, -1};
    size_t clumps[2] = {0, 0};
    for (int i = 0; i < 2; ++i) {
        if (!s_have[i]) continue;
        void* const l = RakeLeafNear(s_leaf[i], 30.f, nullptr);
        stands[i] = l ? 1 : 0;
        for (void* o : R::FindObjectsByClass(L"prop_garbageClump_leaves_C")) {
            ue_wrap::FVector q{};
            if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
            if ((q.X - s_leaf[i].X) * (q.X - s_leaf[i].X) + (q.Y - s_leaf[i].Y) * (q.Y - s_leaf[i].Y) < 100.f * 100.f) ++clumps[i];
        }
    }
    const coop::grime_judge::Stats j = coop::grime_judge::GetStats();
    UE_LOGI("[RAKE] %s t=%llu: leaf 1 stands %d, clumps %zu; leaf 2 stands %d, clumps %zu; judge held %llu asked %llu granted "
            "%llu notool %llu",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), stands[0], clumps[0], stands[1], clumps[1],
            static_cast<unsigned long long>(j.held), static_cast<unsigned long long>(j.asked),
            static_cast<unsigned long long>(j.granted), static_cast<unsigned long long>(j.refusedNotool));
    if (host && t >= 100000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=feed: a player feeding the hunting Ariral (npc_arirFollower_C). The follower's loop takes the
// item from the hand of the first mainPlayer_C within 1 m of it (its pickup: a shrimp pack +20, other food +3) and
// punches an empty hand. The timeline is FeedStep's own comment. Every peer, each 0.5 s (`[FEED]`): the followers, the
// nearest one's distance to this player, its `fed`, `eat`, `eat_s` and `slapped`, the montage its `throwhands` plays,
// this player's hand and the reputation; the host also each puppet's holding_actor.
bool FeedMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "feed";
    return v;
}
void* FeedObj(void* o, const wchar_t* n) {
    const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), n) : -1;
    void* const v = off >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(o) + off) : nullptr;
    return v && R::IsLive(v) ? v : nullptr;
}
int FeedFlag(void* o, const wchar_t* n) {
    int32_t off = -1;
    uint8_t mask = 0;
    return o && R::FindBoolProperty(R::ClassOf(o), n, off, mask) ? ((*(static_cast<uint8_t*>(o) + off) & mask) ? 1 : 0) : -1;
}
// The montage the follower's `throwhands` plays now, by name, or empty.
std::wstring FeedMontage(void* follower) {
    void* const mesh = FeedObj(follower, L"throwhands");
    if (!mesh) return L"";
    ue_wrap::ParamFrame g(R::FindDispatchFunctionCached(R::ClassOf(mesh), L"GetAnimInstance"));
    void* const anim = g.valid() && ue_wrap::Call(mesh, g) ? g.Get<void*>(L"ReturnValue") : nullptr;
    if (!anim) return L"";
    ue_wrap::ParamFrame m(R::FindDispatchFunctionCached(R::ClassOf(anim), L"GetCurrentActiveMontage"));
    void* const montage = m.valid() && ue_wrap::Call(anim, m) ? m.Get<void*>(L"ReturnValue") : nullptr;
    return montage ? R::ToString(R::NameOf(montage)) : L"";
}
void FeedStep(bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    const ue_wrap::FVector spot{-1044.f, 576.f, 6651.f};
    static int s_step = 0;
    auto followers = [] {
        std::vector<void*> v;
        for (void* o : R::FindObjectsByClass(L"npc_arirFollower_C"))
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) v.push_back(o);
        return v;
    };
    // HOST 35, 60 and 80 s: the arirFollower event; each follower held at the pin (2.5 m off the host's spot until 80 s,
    // then beside the host). Slot 1: 48 s beside it, hand empty (the slap); 56 s 3 m off; 66 s beside the next one, a
    // shrimp pack in hand (the feed); 74 s 3 m off. HOST 82 s: a shrimp pack in its own hand.
    auto fire = [] {
        bool ok = false;
        for (const auto& ev : coop::dev::event_trigger::Events())
            if (std::strcmp(ev.name, "arirFollower") == 0) ok = coop::dev::event_trigger::Trigger(ev);
        return ok;
    };
    if (host && ((s_step == 0 && t >= 35000u) || (s_step == 1 && t >= 60000u) || (s_step == 2 && t >= 80000u))) {
        ++s_step;
        UE_LOGI("[FEED] host: the arirFollower event #%d (ok=%d)", s_step, fire() ? 1 : 0);
    }
    if (host && t >= 38000u && t < 100000u) {
        const ue_wrap::FVector pin = t < 80000u ? ue_wrap::FVector{spot.X + 250.f, spot.Y, spot.Z}
                                                : ue_wrap::FVector{spot.X + 70.f, spot.Y, spot.Z};
        for (void* f : followers()) E::TeleportTo(f, pin, ue_wrap::FRotator{});
    }
    const ue_wrap::FVector beside{spot.X + 250.f + 60.f, spot.Y, spot.Z};
    const ue_wrap::FVector away{spot.X - 300.f, spot.Y, spot.Z};
    if (slot1 && s_step == 0 && t >= 48000u) {
        s_step = 1;
        UE_LOGI("[FEED] slot 1: beside the follower (ok=%d), hand emptied (ok=%d)", E::TeleportTo(me, beside, ue_wrap::FRotator{}) ? 1 : 0,
                coop::dev::drill_hand::TakeIntoHandNow(L"None", nullptr) ? 1 : 0);
    }
    if (slot1 && (s_step == 1 || s_step == 3) && t >= (s_step == 1 ? 56000u : 74000u)) {
        ++s_step;
        UE_LOGI("[FEED] slot 1: 3 m away (ok=%d)", E::TeleportTo(me, away, ue_wrap::FRotator{}) ? 1 : 0);
    }
    if (slot1 && s_step == 2 && t >= 66000u) {
        s_step = 3;
        const bool st = E::TeleportTo(me, beside, ue_wrap::FRotator{});
        UE_LOGI("[FEED] slot 1: beside the follower (ok=%d), a shrimp pack in hand (ok=%d)", st ? 1 : 0,
                coop::dev::drill_hand::TakeIntoHandNow(L"shrimp", L"prop_food_shrimp_C") ? 1 : 0);
    }
    if (host && s_step == 3 && t >= 82000u) {
        s_step = 4;
        UE_LOGI("[FEED] host: a shrimp pack in hand (ok=%d)",
                coop::dev::drill_hand::TakeIntoHandNow(L"shrimp", L"prop_food_shrimp_C") ? 1 : 0);
    }
    static uint64_t s_next = 0;
    if (t < 36000u || t > 104000u || t < s_next) return;
    s_next = t + 500u;
    const std::vector<void*> fs = followers();
    ue_wrap::FVector body{};
    E::TryGetActorLocation(me, body);
    void* closest = nullptr;
    float bestD = 1e18f;
    for (void* f : fs) {
        ue_wrap::FVector q{};
        if (!E::TryGetActorLocation(f, q)) continue;
        const float d = (q.X - body.X) * (q.X - body.X) + (q.Y - body.Y) * (q.Y - body.Y) + (q.Z - body.Z) * (q.Z - body.Z);
        if (d < bestD) { bestD = d; closest = f; }
    }
    float rep = -9999.f;
    if (void* const ss = ue_wrap::economy::SaveSlotPtr()) {
        const int32_t off = R::FindPropertyOffset(R::ClassOf(ss), L"arirReputation");
        if (off >= 0) std::memcpy(&rep, static_cast<uint8_t*>(ss) + off, sizeof(rep));
    }
    void* const held = FeedObj(me, L"holding_actor");
    std::wstring puppets;
    if (host)
        for (int k = 1; k < 4; ++k) {
            coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(static_cast<uint8_t>(k));
            void* const pb = rp ? rp->actor() : nullptr;
            if (!pb) continue;
            void* const ph = FeedObj(pb, L"holding_actor");
            puppets += L" slot" + std::to_wstring(k) + L"=" + (ph ? R::ClassNameOf(ph) : std::wstring(L"nothing"));
        }
    UE_LOGI("[FEED] %s t=%llu: followers %zu, nearest %.0f cm, fed %d eat %d eat_s %d slapped %d; montage '%ls'; hand %ls; shrimps %zu; rep %.2f;%ls",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), fs.size(), closest ? std::sqrt(bestD) : -1.f,
            FeedFlag(closest, L"fed"), FeedFlag(closest, L"eat"), FeedFlag(closest, L"eat_s"), FeedFlag(closest, L"slapped"), FeedMontage(closest).c_str(),
            held ? R::ClassNameOf(held).c_str() : L"nothing", R::FindObjectsByClass(L"prop_food_shrimp_C").size(), rep,
            puppets.c_str());
    if (host && t >= 102000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=fork: a fork held into a powered cord socket (the sphere overlap that sparks, blows and blacks the
// base out through powerControl's solar). Every peer, 35 s: the cord socket nearest the host's spot on its floor, its
// `powered` set. HOST 36 s: a
// fork spawned 1.5 m from it. Slot 1: 45 s between the socket and the fork, held there; from 53 s its grab of it; once held, its view on the socket
// from the held distance, stepping 1 m closer over 6 s. HOST 75 s: its fork put onto the socket. Every peer, each 0.5 s (`[FORK]`): the socket's `powered`, the panel's breakers, the
// fork's distance to the socket, whether this player's grab holds it and the explosions standing.
bool ForkMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "fork";
    return v;
}
int ForkPowered(void* o) {
    int32_t off = -1;
    uint8_t mask = 0;
    return o && R::IsLive(o) && R::FindBoolProperty(R::ClassOf(o), L"powered", off, mask)
               ? ((*(static_cast<uint8_t*>(o) + off) & mask) ? 1 : 0)
               : -1;
}
// The fork nearest `at`: the host's, spawned beside the socket, not one a save left elsewhere.
void* ForkFind(const ue_wrap::FVector& at) {
    void* best = nullptr;
    float bestD = 1e18f;
    for (void* o : R::FindObjectsByClass(L"prop_fork_C")) {
        ue_wrap::FVector q{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
        const float d = (q.X - at.X) * (q.X - at.X) + (q.Y - at.Y) * (q.Y - at.Y) + (q.Z - at.Z) * (q.Z - at.Z);
        if (d < bestD) { bestD = d; best = o; }
    }
    return best;
}
void ForkStep(bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    const ue_wrap::FVector spot{-1044.f, 576.f, 6651.f};
    static void* s_socket = nullptr;
    static bool s_looked = false;
    static ue_wrap::FVector s_sock{};
    static int s_step = 0;
    static uint64_t s_holdUntil = 0;
    static float s_held = 0.f;
    static std::unique_ptr<coop::director::AimedGrab> s_grab;
    if (!s_looked && t >= 35000u) {
        s_looked = true;
        float best = 1e18f;
        for (void* o : R::FindObjectsByClass(L"cordsocket_C")) {
            ue_wrap::FVector q{};
            if (!o || ForkPowered(o) < 0 || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
            if (std::fabs(q.Z - spot.Z) > 250.f) continue;   // the spot's floor: a basement piece a client teleports into is not loaded
            const float d = (q.X - spot.X) * (q.X - spot.X) + (q.Y - spot.Y) * (q.Y - spot.Y) + (q.Z - spot.Z) * (q.Z - spot.Z);
            if (d < best) { best = d; s_socket = o; s_sock = q; }
        }
        // The probe's own power on it, on every peer: the base's breakers decide `powered`, and the spot's floor may have
        // none on in the rig's save.
        if (s_socket && ForkPowered(s_socket) == 0) {
            int32_t off = -1;
            uint8_t mask = 0;
            if (R::FindBoolProperty(R::ClassOf(s_socket), L"powered", off, mask)) *(static_cast<uint8_t*>(s_socket) + off) |= mask;
        }
        UE_LOGI("[FORK] %s: the powered socket %p at (%.0f,%.0f,%.0f), %.1f m from the spot", host ? "host" : "client", s_socket,
                s_sock.X, s_sock.Y, s_sock.Z, s_socket ? std::sqrt(best) / 100.f : -1.f);
    }
    // The socket's facing, flattened: the room side of its wall. The fork lies 1.5 m along it; the grabber stands between.
    ue_wrap::FVector way = s_socket ? E::GetActorForwardVector(s_socket) : ue_wrap::FVector{1.f, 0.f, 0.f};
    way.Z = 0.f;
    const float wl = std::sqrt(way.X * way.X + way.Y * way.Y);
    if (wl > 0.1f) { way.X /= wl; way.Y /= wl; } else way = ue_wrap::FVector{1.f, 0.f, 0.f};
    static bool s_saidWay = false;
    if (s_socket && !s_saidWay) {
        s_saidWay = true;
        UE_LOGI("[FORK] %s: the socket faces (%.2f,%.2f)", host ? "host" : "client", way.X, way.Y);
    }
    if (host && s_socket && s_step == 0 && t >= 36000u) {
        s_step = 1;
        void* cls = ue_wrap::object_index::ClassByName(L"prop_fork_C");
        if (!cls) cls = R::FindClass(L"prop_fork_C");
        void* const f = cls ? E::SpawnActor(cls, ue_wrap::FVector{s_sock.X + way.X * 150.f, s_sock.Y + way.Y * 150.f, s_sock.Z + 40.f}) : nullptr;
        UE_LOGI("[FORK] host: a fork spawned 1.5 m from the socket (%p)", f);
    }
    if (slot1 && s_socket) {
        void* const f = ForkFind(s_sock);
        ue_wrap::FVector fp{};
        if (s_step == 0 && t >= 45000u && f && E::TryGetActorLocation(f, fp)) {
            s_step = 1;
            UE_LOGI("[FORK] slot 1: beside the fork (ok=%d)",
                    E::TeleportTo(me, ue_wrap::FVector{s_sock.X + way.X * 60.f, s_sock.Y + way.Y * 60.f, s_sock.Z + 80.f}, ue_wrap::FRotator{}) ? 1 : 0);
        }
        // Held at the stand until 53 s: a level piece streams in only round a player, and one teleported into it
        // before then falls through its floor.
        if (s_step == 1 && t < 53000u) {
            const ue_wrap::FVector stand{s_sock.X + way.X * 60.f, s_sock.Y + way.Y * 60.f, s_sock.Z + 80.f};
            ue_wrap::FVector body{};
            if (E::TryGetActorLocation(me, body) && std::fabs(body.Z - stand.Z) > 30.f) E::TeleportTo(me, stand, ue_wrap::FRotator{});
        }
        if (s_step == 1 && t >= 53000u && f) {
            if (!s_grab) s_grab = std::make_unique<coop::director::AimedGrab>(me, f);
            const coop::director::GrabState gs = s_grab->Tick();
            if (gs != coop::director::GrabState::Working) {
                s_step = gs == coop::director::GrabState::Grabbed ? 2 : 9;
                ue_wrap::FVector eye{};
                if (s_step == 2 && E::ReadMainPlayerCameraLocation(me, eye) && E::TryGetActorLocation(f, fp))
                    s_held = std::sqrt((fp.X - eye.X) * (fp.X - eye.X) + (fp.Y - eye.Y) * (fp.Y - eye.Y) + (fp.Z - eye.Z) * (fp.Z - eye.Z));
                s_holdUntil = t + 6000u;
                UE_LOGI("[FORK] slot 1: the grab %s (%s), held %.0f cm from its eye", s_step == 2 ? "took the fork" : "failed",
                        s_step == 2 ? "" : s_grab->Why(), s_held);
            }
        }
        if (s_step == 2) {
            // Stand so the eye is the held distance off the socket, toward the spot, and look at it.
            ue_wrap::FVector body{}, eye{};
            E::TryGetActorLocation(me, body);
            const float rise = E::ReadMainPlayerCameraLocation(me, eye) ? eye.Z - body.Z : 64.f;
            // Stepping in over the hold, so the fork is pressed to the wall at the socket.
            const float left = s_holdUntil > t ? static_cast<float>(s_holdUntil - t) / 6000.f : 0.f;
            const float d = (s_held > 20.f ? s_held : 150.f) - 100.f + 90.f * left;
            const ue_wrap::FVector want{s_sock.X + way.X * d, s_sock.Y + way.Y * d, s_sock.Z + 80.f};
            if ((body.X - want.X) * (body.X - want.X) + (body.Y - want.Y) * (body.Y - want.Y) > 400.f)
                E::TeleportTo(me, want, ue_wrap::FRotator{});
            E::SetControlRotation(E::GetController(me),
                                  coop::director::LookAt(ue_wrap::FVector{want.X, want.Y, want.Z + rise}, s_sock));
            if (t >= s_holdUntil) {
                s_step = 3;
                UE_LOGI("[FORK] slot 1: done holding it at the socket");
            }
        }
    }
    // HOST 75 s: its own fork put onto the socket, the overlap the game's own fork makes, run where the host's copy is.
    static int s_hostPut = 0;
    if (host && s_socket && s_hostPut == 0 && t >= 75000u) {
        s_hostPut = 1;
        void* const hf = ForkFind(s_sock);
        UE_LOGI("[FORK] host: its fork put onto the socket (ok=%d)",
                hf && E::TeleportTo(hf, ue_wrap::FVector{s_sock.X + way.X * 5.f, s_sock.Y + way.Y * 5.f, s_sock.Z}, ue_wrap::FRotator{}) ? 1 : 0);
    }
    static uint64_t s_next = 0;
    if (t < 36000u || t > 100000u || t < s_next) return;
    s_next = t + 500u;
    void* const f = ForkFind(s_sock);
    ue_wrap::FVector fp{};
    const float fd = f && s_socket && E::TryGetActorLocation(f, fp)
                         ? std::sqrt((fp.X - s_sock.X) * (fp.X - s_sock.X) + (fp.Y - s_sock.Y) * (fp.Y - s_sock.Y) +
                                     (fp.Z - s_sock.Z) * (fp.Z - s_sock.Z))
                         : -1.f;
    uint8_t mask = 0;
    void* const panel = ue_wrap::power_control::Panel();
    const bool pread = panel && ue_wrap::power_control::ReadPress(panel, mask);
    UE_LOGI("[FORK] %s t=%llu: socket powered %d; panel 0x%02X (read=%d); fork %.0f cm from it, held by me %d; explosions %zu",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), ForkPowered(s_socket), mask, pread ? 1 : 0, fd,
            f && coop::director::Grabbing(me) == f ? 1 : 0, R::FindObjectsByClass(L"explosion_C").size());
    if (host && t >= 95000u) UE_LOGI("[ENTITY] done");
}

void ScrapStep(coop::net::Session& session, bool host, uint64_t t) {
    static int s_step = 0;
    static ue_wrap::FVector s_place{};
    static bool s_havePlace = false;
    static void* piles[16384];
    const int n = ue_wrap::world_instances::Find(L"actorChipPile_C", piles, 16384);
    void* const me = coop::players::Registry::Get().Local();
    ue_wrap::FVector meAt{};
    if (me) E::TryGetActorLocation(me, meAt);
    if (host && s_step == 0 && t >= 40000u && n > 0) {
        s_step = 1;
        E::TryGetActorLocation(piles[0], s_place);
        s_havePlace = true;
        UE_LOGI("[SCRAP] host: slot 1 moved beside the pile at (%.0f,%.0f,%.0f) (ok=%d)", s_place.X, s_place.Y, s_place.Z,
                coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_place.X + 150.f, s_place.Y, s_place.Z + 120.f},
                                                   ue_wrap::FRotator{}) ? 1 : 0);
    }
    if (!host && s_step == 0 && t >= 55000u && coop::players::Registry::Get().LocalPeerId() == 1) {
        s_step = 1;
        void* best = nullptr;
        float bestD = 500.f * 500.f;
        for (int k = 0; k < n; ++k) {
            ue_wrap::FVector at{};
            if (!E::TryGetActorLocation(piles[k], at)) continue;
            const float dx = at.X - meAt.X, dy = at.Y - meAt.Y, dz = at.Z - meAt.Z, d = dx * dx + dy * dy + dz * dz;
            if (d < bestD) {
                bestD = d;
                best = piles[k];
                s_place = at;
            }
        }
        s_havePlace = best != nullptr;
        ue_wrap::ParamFrame pf(best ? R::FindDispatchFunction(R::ClassOf(best), L"turnIntoScrap", nullptr) : nullptr);
        const bool ran = pf.valid() && ue_wrap::Call(best, pf);
        UE_LOGI("[SCRAP] client: the pile at (%.0f,%.0f,%.0f) scooped as the shovel does (found=%d ran=%d)", s_place.X,
                s_place.Y, s_place.Z, best ? 1 : 0, ran ? 1 : 0);
    }
    // A client learns the place from the pile nearest its body once it stands there.
    if (!host && !s_havePlace && t >= 50000u) {
        for (int k = 0; k < n; ++k) {
            ue_wrap::FVector at{};
            if (!E::TryGetActorLocation(piles[k], at)) continue;
            const float dx = at.X - meAt.X, dy = at.Y - meAt.Y;
            if (dx * dx + dy * dy < 400.f * 400.f) {
                s_place = at;
                s_havePlace = true;
            }
        }
    }
    static uint64_t s_next = 0;
    if (t < 30000u || t > 120000u || t < s_next) return;
    s_next = t + 5000u;
    int atPlace = 0;
    for (int k = 0; k < n && s_havePlace; ++k) {
        ue_wrap::FVector at{};
        if (!E::TryGetActorLocation(piles[k], at)) continue;
        const float dx = at.X - s_place.X, dy = at.Y - s_place.Y, dz = at.Z - s_place.Z;
        atPlace += dx * dx + dy * dy + dz * dz < 150.f * 150.f ? 1 : 0;
    }
    UE_LOGI("[SCRAP] %s t=%llu: piles=%d placeKnown=%d pileAtPlace=%d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), n, s_havePlace ? 1 : 0, atPlace);
    if (t >= 115000u) UE_LOGI("[ENTITY] done");
}

void FourStep(coop::net::Session& session, bool host, uint64_t t) {
    static int s_step = 0;
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    void* const me = coop::players::Registry::Get().Local();
    ue_wrap::FVector meAt{};
    ue_wrap::FRotator meRot{};
    if (me) {
        E::TryGetActorLocation(me, meAt);
        E::TryGetActorRotation(me, meRot);
    }
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        void* const stone = First(L"prop_hexpillar_C");
        if (stone && E::TryGetActorLocation(stone, at))
            UE_LOGI("[FOUR] host: slot 1 moved beside the stone (ok=%d)",
                    coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 300.f, at.Y, at.Z + 150.f},
                                                       ue_wrap::FRotator{}) ? 1 : 0);
    }
    if (slot1 && s_step == 0 && t >= 55000u) {
        s_step = 1;
        UE_LOGI("[FOUR] client: its own digUp of the stone (ran=%d)", RunOn(L"prop_hexpillar_C", L"digUp") ? 1 : 0);
    }
    if (host && s_step == 1 && t >= 70000u) {
        s_step = 2;
        void* const p = First(L"hexpillar_C");
        UE_LOGI("[FOUR] host: the pillar's a set to 0.95 (ok=%d)", p && SetFloat(p, L"a", 0.95f) ? 1 : 0);
    }
    if (host && s_step == 2 && t >= 80000u) {
        s_step = 3;
        const bool ran = RunOn(L"antibreatherSPawner_C", L"cencipede");
        // The spawner's loop ends its Wolfgang while player 0 is far and not looking: let go of her.
        void* const cave = First(L"antibreatherSPawner_C");
        const int32_t off = cave ? R::FindPropertyOffset(R::ClassOf(cave), L"brether") : -1;
        if (off >= 0) std::memset(static_cast<uint8_t*>(cave) + off, 0, sizeof(void*));
        UE_LOGI("[FOUR] host: the cave spawner's cencipede (ran=%d), its hold on her let go (ok=%d)", ran ? 1 : 0,
                off >= 0 ? 1 : 0);
    }
    if (slot1 && s_step == 1 && t >= 90000u) {
        s_step = 2;
        UE_LOGI("[FOUR] client: its own cave spawner's cencipede (ran=%d)",
                RunOn(L"antibreatherSPawner_C", L"cencipede") ? 1 : 0);
    }
    const float yaw = meRot.Yaw * 0.0174532925f;
    const CR::Resolved tree = CR::ResolveClass(L"prop_xmastree_C", CR::AnyFamily(), CR::Load::Immediate);
    if (host && s_step == 3 && t >= 100000u) {
        s_step = 4;
        void* const n = SpawnStamped(L"tomtenisse_C", ue_wrap::FVector{meAt.X + 500.f * std::cos(yaw),
                                                                     meAt.Y + 500.f * std::sin(yaw), meAt.Z});
        UE_LOGI("[FOUR] host: a Nisse (ok=%d) beside the host", n ? 1 : 0);
    }
    // A raw tree is not a keyed prop and lasts seconds: each side stands its own just before the wake.
    if (host && s_step == 4 && t >= 112000u && !First(L"prop_xmastree_C")) {
        void* const tr = tree.cls ? E::SpawnActor(tree.cls, ue_wrap::FVector{meAt.X + 600.f * std::cos(yaw),
                                                                              meAt.Y + 600.f * std::sin(yaw), meAt.Z})
                                  : nullptr;
        UE_LOGI("[FOUR] host: a Christmas tree beside the host (ok=%d)", tr ? 1 : 0);
    }
    if (slot1 && s_step == 2 && t >= 113000u && !First(L"prop_xmastree_C") && tree.cls)
        E::SpawnActor(tree.cls, ue_wrap::FVector{meAt.X + 600.f, meAt.Y, meAt.Z});
    if (slot1 && s_step == 2 && t >= 115000u) {
        s_step = 3;
        void* const tr = First(L"prop_xmastree_C");
        const bool marked = SetBool(tr, L"sleptThroughMidnight", true);
        UE_LOGI("[FOUR] client: its tree's night marked (ok=%d) and its woken (ran=%d)", marked ? 1 : 0,
                RunOn(L"prop_xmastree_C", L"woken") ? 1 : 0);
    }
    if (host && s_step == 4 && t >= 130000u) {
        s_step = 5;
        const ue_wrap::FVector at{meAt.X - 2500.f * std::cos(yaw), meAt.Y - 2500.f * std::sin(yaw), meAt.Z};
        void* const b = SpawnStamped(L"birch_C", at);
        bool set = b != nullptr;
        set = set && SetBool(b, L"angry", true) && SetBool(b, L"active", true) && SetBool(b, L"appeared", true);
        set = set && SetFloat(b, L"lookAwayTime", 5.f);
        const bool moved = b && coop::teleport_client::OrderToPose(
                                    session, 1, ue_wrap::FVector{at.X + 60.f, at.Y, at.Z + 100.f}, ue_wrap::FRotator{});
        UE_LOGI("[FOUR] host: a birch 25 m behind (ok=%d), angry and looked away from (set=%d), slot 1 into it (ok=%d)",
                b ? 1 : 0, set ? 1 : 0, moved ? 1 : 0);
    }
    // The birch's tick spends its anger at once; once slot 1 stands at it, it is angry again, each 10 s.
    static uint64_t s_reArm = 0;
    if (host && s_step == 5 && t >= 140000u && t >= s_reArm && t < 230000u) {
        s_reArm = t + 10000u;
        void* const b = First(L"birch_C");
        ue_wrap::FVector bAt{};
        if (b && E::TryGetActorLocation(b, bAt)) {
            coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{bAt.X, bAt.Y + 90.f, bAt.Z + 100.f},
                                               ue_wrap::FRotator{});
            UE_LOGI("[FOUR] host: the birch angry again (ok=%d), slot 1 moved to it", SetBool(b, L"angry", true) ? 1 : 0);
        }
    }
    static uint64_t s_next = 0;
    if (t < 30000u || t > 300000u || t < s_next) return;
    s_next = t + 10000u;
    static const wchar_t* const kSeen[] = {L"hexpillar_C", L"centipedeHead_C", L"centipedeSegmet_C",
                                           L"tomtenisse_C", L"birch_C",         L"prop_xmastree_C"};
    std::wstring line;
    void* all[512];
    for (const wchar_t* cls : kSeen) {
        const int n = ue_wrap::world_instances::Find(cls, all, 512);
        int mirrors = 0;
        for (int k = 0; k < n; ++k) mirrors += coop::world_actor_sync::IsMirroredActor(all[k]) ? 1 : 0;
        line += std::wstring(cls) + L"=" + std::to_wstring(n) + L"/" + std::to_wstring(mirrors) + L" ";
    }
    UE_LOGI("[FOUR] %s t=%llu: (count/mirrors) %ls", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u),
            line.c_str());
    if (void* const b = host ? First(L"birch_C") : nullptr) {
        auto bit = [&](const wchar_t* n) {
            int32_t off = -1;
            uint8_t mask = 0;
            return R::FindBoolProperty(R::ClassOf(b), n, off, mask) ? ((static_cast<const uint8_t*>(b)[off] & mask) ? 1 : 0) : -1;
        };
        auto flt = [&](const wchar_t* n) {
            const int32_t off = R::FindPropertyOffset(R::ClassOf(b), n);
            float v = -1.f;
            if (off >= 0) std::memcpy(&v, static_cast<const uint8_t*>(b) + off, sizeof(v));
            return v;
        };
        ue_wrap::FVector bAt{}, pAt{};
        E::TryGetActorLocation(b, bAt);
        coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(1);
        if (rp && rp->actor()) E::TryGetActorLocation(rp->actor(), pAt);
        const float dx = bAt.X - pAt.X, dy = bAt.Y - pAt.Y, dz = bAt.Z - pAt.Z;
        UE_LOGI("[FOUR] host birch: newvar_1=%d active=%d appeared=%d angry=%d rendered=%d lookAway=%.1f lookAt=%.1f "
                "slot1 at %.0f cm", bit(L"NewVar_1"), bit(L"active"), bit(L"appeared"), bit(L"angry"), bit(L"rendered"),
                flt(L"lookAwayTime"), flt(L"lookAtTime"), std::sqrt(dx * dx + dy * dy + dz * dz));
    }
    if (t >= 290000u) UE_LOGI("[ENTITY] done");
}

void HostStep(uint64_t now, uint64_t t) {
    if (g_spawned && now - g_spawnedAt >= 12000u) {
        const bool live = R::IsLive(g_spawned);
        UE_LOGI("[ENTITY] host: destroy %ls (live=%d ok=%d)", R::ClassNameOf(g_spawned).c_str(), live ? 1 : 0,
                live && E::DestroyActor(g_spawned) ? 1 : 0);
        g_spawned = nullptr;
    }
    const uint64_t first = Anom() ? 80000u : 35000u;
    if (g_next >= ListCount() || t < first + static_cast<uint64_t>(g_next) * 20000u) return;
    const wchar_t* const name = List()[g_next++];
    const CR::Resolved r = CR::ResolveClass(name, CR::AnyFamily(), CR::Load::Immediate);
    void* const me = coop::players::Registry::Get().Local();
    ue_wrap::FVector at{};
    ue_wrap::FRotator rot{};
    if (!me || !E::TryGetActorLocation(me, at)) return;
    E::TryGetActorRotation(me, rot);
    const float yaw = rot.Yaw * 0.0174532925f;
    const ue_wrap::FVector to{at.X + 3000.f * std::cos(yaw), at.Y + 3000.f * std::sin(yaw), at.Z + 200.f};
    g_spawned = r.state == CR::ClassState::Found && r.cls ? E::SpawnActor(r.cls, to) : nullptr;
    g_spawnedAt = now;
    UE_LOGI("[ENTITY] host: spawn %ls (class %s, spawned=%d)", name,
            r.state == CR::ClassState::Found ? "found" : r.state == CR::ClassState::Absent ? "absent" : "not ready",
            g_spawned ? 1 : 0);
}

}  // namespace

void Tick(coop::net::Session* session) {
    if (!Armed() || !session || !session->running() || !session->connected()) return;
    const bool host = session->role() == coop::net::Role::Host;
    const uint64_t now = ::GetTickCount64();
    if (!g_startAt) {
        g_startAt = now;
        UE_LOGI("[ENTITY] probe armed");
    }
    const uint64_t t = now - g_startAt;
    if (host) {
        if (Real()) RealStep(t);
        else HostStep(now, t);
    }
    if (Lamps()) {
        LampsStep(host, t);
        return;
    }
    if (ChurnMode()) {
        ChurnStep(host, t);
        return;
    }
    if (DroneMode()) {
        DroneStep(host, t);
        return;
    }
    if (PhotoMode()) {
        PhotoStep(host, t);
        return;
    }
    if (PourMode()) {
        PourStep(host, t);
        return;
    }
    if (AtvMode()) {
        AtvStep(host, t);
        return;
    }
    if (GasMode()) {
        GasStep(host, t);
        return;
    }
    if (PicMode()) {
        PicStep(host, t);
        return;
    }
    if (ZipMode()) {
        ZipStep(host, t);
        return;
    }
    if (GrimeMode()) {
        GrimeStep(host, t);
        return;
    }
    if (RugMode()) {
        RugStep(host, t);
        return;
    }
    if (AtvSoundMode()) {
        AtvSoundStep(host, t);
        return;
    }
    if (FillMode()) {
        FillStep(host, t);
        return;
    }
    if (MopMode()) {
        MopStep(host, t);
        return;
    }
    if (BombMode()) {
        BombStep(host, t);
        return;
    }
    if (SkinMsgMode()) {
        SkinMsgStep(*session, host, t);
        return;
    }
    if (FogMode()) {
        FogStep(host, t);
        return;
    }
    if (FridgeMode()) {
        FridgeStep(host, t);
        return;
    }
    if (CamWatchMode()) {
        CamWatchStep(host, t);
        return;
    }
    if (SndPathMode()) {
        SndPathStep(host, t);
        return;
    }
    if (CamAimMode()) {
        CamAimStep(host, t);
        return;
    }
    if (UiDumpMode()) {
        UiDumpStep(host, t);
        return;
    }
    if (BagPileMode()) {
        BagPileStep(host, t);
        return;
    }
    if (DiscListMode()) {
        DiscListStep(host, t);
        return;
    }
    if (CamScreenMode()) {
        CamScreenStep(host, t);
        return;
    }
    if (BagSelectMode()) {
        BagSelectStep(host, t);
        return;
    }
    if (QuitGameMode()) {
        QuitGameStep(host, t);
        return;
    }
    if (SoapMode()) {
        SoapStep(host, t);
        return;
    }
    if (ForkMode()) {
        ForkStep(host, t);
        return;
    }
    if (FeedMode()) {
        FeedStep(host, t);
        return;
    }
    if (RakeMode()) {
        RakeStep(host, t);
        return;
    }
    if (SprayMode()) {
        SprayStep(host, t);
        return;
    }
    if (SwitchMode()) {
        SwitchStep(*session, host, t);
        return;
    }
    if (ChargeMode()) {
        ChargeStep(*session, host, t);
        return;
    }
    if (ToolsMode()) {
        ToolsStep(*session, host, t);
        return;
    }
    if (FishMode()) {
        FishStep(*session, host, t);
        return;
    }
    if (PooMode()) {
        PooStep(*session, host, t);
        return;
    }
    if (UsedOnMode()) {
        UsedOnStep(*session, host, t);
        return;
    }
    if (HostActMode()) {
        HostActStep(*session, host, t);
        return;
    }
    if (LeftoverMode()) {
        LeftoverStep(*session, host, t);
        return;
    }
    if (CompostMode()) {
        CompostStep(*session, host, t);
        return;
    }
    if (GroupAMode()) {
        GroupAStep(*session, host, t);
        return;
    }
    if (GroupBMode()) {
        GroupBStep(*session, host, t);
        return;
    }
    if (GroupCMode()) {
        GroupCStep(*session, host, t);
        return;
    }
    if (GroupDMode()) {
        GroupDStep(*session, host, t);
        return;
    }
    if (GroupEMode()) {
        GroupEStep(*session, host, t);
        return;
    }
    if (GroupFMode()) {
        GroupFStep(*session, host, t);
        return;
    }
    if (GroupGMode()) {
        GroupGStep(*session, host, t);
        return;
    }
    if (GroupRMode()) {
        GroupRStep(*session, host, t);
        return;
    }
    if (GroupKMode()) {
        GroupKStep(*session, host, t);
        return;
    }
    if (GroupVMode()) {
        GroupVStep(*session, host, t);
        return;
    }
    if (GroupXMode()) {
        GroupXStep(*session, host, t);
        return;
    }
    if (GroupNMode()) {
        GroupNStep(*session, host, t);
        return;
    }
    if (GroupWMode()) {
        GroupWStep(*session, host, t);
        return;
    }
    if (GroupYMode()) {
        GroupYStep(*session, host, t);
        return;
    }
    if (GroupZMode()) {
        GroupZStep(*session, host, t);
        return;
    }
    if (GroupQMode()) {
        GroupQStep(*session, host, t);
        return;
    }
    if (GroupJMode()) {
        GroupJStep(*session, host, t);
        return;
    }
    if (SeatsMode()) {
        SeatsStep(*session, host, t);
        return;
    }
    if (PhysgunMode()) {
        PhysgunStep(*session, host, t);
        return;
    }
    if (Births2Mode()) {
        Births2Step(*session, host, t);
        return;
    }
    if (StatesMode()) {
        StatesStep(*session, host, t);
        return;
    }
    if (Tools2Mode()) {
        Tools2Step(*session, host, t);
        return;
    }
    if (BowlsMode()) {
        BowlsStep(*session, host, t);
        return;
    }
    if (MiscMode()) {
        MiscStep(*session, host, t);
        return;
    }
    if (GunsMode()) {
        GunsStep(*session, host, t);
        return;
    }
    if (StarsMode()) {
        StarsStep(*session, host, t);
        return;
    }
    if (RemoteMode()) {
        RemoteStep(*session, host, t);
        return;
    }
    if (ShotgunsMode()) {
        ShotgunsStep(*session, host, t);
        return;
    }
    if (SonicMode()) {
        SonicStep(*session, host, t);
        return;
    }
    if (DiscsMode()) {
        DiscsStep(*session, host, t);
        return;
    }
    if (DartMode()) {
        DartStep(*session, host, t);
        return;
    }
    if (EvilErieMode()) {
        EvilErieStep(*session, host, t);
        return;
    }
    if (BunnyMode()) {
        BunnyStep(*session, host, t);
        return;
    }
    if (SpawnersMode()) {
        SpawnersStep(host, t);
        return;
    }
    if (BuildAskMode()) {
        BuildAskStep(*session, host, t);
        return;
    }
    if (OmegaHoldMode()) {
        OmegaHoldStep(*session, host, t);
        return;
    }
    if (ErieMode()) {
        ErieStep(*session, host, t);
        return;
    }
    if (HalloweenMode()) {
        HalloweenStep(*session, host, t);
        return;
    }
    if (PrankMode()) {
        PrankStep(host, t);
        return;
    }
    if (EasterMode()) {
        EasterStep(*session, host, t);
        return;
    }
    if (ChurchMode()) {
        ChurchStep(host, t);
        return;
    }
    if (ApparMode()) {
        ApparStep(host, t);
        return;
    }
    if (HuntMode()) {
        HuntStep(*session, host, t);
        return;
    }
    if (PlankMode()) {
        PlankStep(*session, host, t);
        return;
    }
    if (PaperMode()) {
        PaperStep(*session, host, t);
        return;
    }
    if (DollMode()) {
        DollStep(*session, host, t);
        return;
    }
    if (BoomMode()) {
        BoomStep(*session, host, t);
        return;
    }
    if (PropGunMode()) {
        PropGunStep(host, t);
        return;
    }
    if (SparkMode()) {
        SparkStep(host, t);
        return;
    }
    if (StrutMode()) {
        StrutStep(host, t);
        return;
    }
    if (GlueMode()) {
        GlueStep(host, t);
        return;
    }
    if (CircuitMode()) {
        CircuitStep(*session, host, t);
        return;
    }
    if (CarryFillMode()) {
        CarryFillStep(*session, host, t);
        return;
    }
    if (RitualMode()) {
        RitualStep(*session, host, t);
        return;
    }
    if (PartsMode()) {
        PartsStep(*session, host, t);
        return;
    }
    if (Batch6Mode()) {
        Batch6Step(*session, host, t);
        return;
    }
    if (Batch5Mode()) {
        Batch5Step(*session, host, t);
        return;
    }
    if (Batch4Mode()) {
        Batch4Step(*session, host, t);
        return;
    }
    if (Batch3Mode()) {
        Batch3Step(*session, host, t);
        return;
    }
    if (ArirMode()) {
        ArirStep(*session, host, t);
        return;
    }
    if (SpawnsMode()) {
        SpawnsStep(*session, host, t);
        return;
    }
    if (JointMode()) {
        JointStep(*session, host, t);
        return;
    }
    if (WireMode()) {
        WireStep(*session, host, t);
        return;
    }
    if (PgunMode()) {
        PgunStep(host, t);
        return;
    }
    if (GunMode()) {
        GunStep(host, t);
        return;
    }
    if (FlameMode()) {
        FlameStep(host, t);
        return;
    }
    if (ChiveMode()) {
        ChiveStep(host, t);
        return;
    }
    if (VendMode()) {
        VendStep(*session, host, t);
        return;
    }
    if (MbloodMode()) {
        MbloodStep(host, t);
        return;
    }
    if (KcamMode()) {
        KcamStep(host, t);
        return;
    }
    if (KrepMode()) {
        KrepStep(host, t);
        return;
    }
    if (DigMode()) {
        DigStep(*session, host, t);
        return;
    }
    if (CraftMode()) {
        CraftStep(host, t);
        return;
    }
    if (BoardMode()) {
        BoardStep(host, t);
        return;
    }
    if (HoseFaucetMode()) {
        HoseFaucetStep(host, t);
        return;
    }
    if (SkeleMode()) {
        SkeleStep(*session, host, t);
        return;
    }
    if (XmasMode()) {
        XmasStep(host, t);
        return;
    }
    if (ChipCueMode()) {
        ChipCueStep(host, t);
        return;
    }
    if (Catalog()) {
        static bool s_dumped = false;
        if (host && !s_dumped && t >= 20000u) {
            s_dumped = true;
            DumpTable(L"list_store");
            DumpTable(L"list_props");
            UE_LOGI("[ENTITY] done");
        }
        return;
    }
    if (Scrap()) {
        ScrapStep(*session, host, t);
        return;
    }
    if (Four()) {
        FourStep(*session, host, t);
        return;
    }
    if (Anom()) {
        static bool s_driven = false;
        if (!s_driven && t >= 45000u) {
            s_driven = true;
            Drive();
        }
        const uint64_t end = 80000u + ListCount() * 20000u + 20000u;
        if (t >= 30000u && now >= g_nextLog && t <= end) {
            g_nextLog = now + (t < 80000u ? 10000u : 4000u);
            if (t < 80000u) Census(host, t);
            else {
                std::wstring line;
                for (size_t i = 0; i < ListCount(); ++i)
                    if (const size_t n = LiveCount(List()[i])) line += std::wstring(List()[i]) + L"=" + std::to_wstring(n) + L" ";
                UE_LOGI("[ENTITY] %s t=%llu: %ls", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u),
                        line.c_str());
            }
        }
        static bool s_adone = false;
        if (!s_adone && t >= end + 2000u) {
            s_adone = true;
            Census(host, t);
            UE_LOGI("[ENTITY] done");
        }
        return;
    }
    if (t >= 30000u && now >= g_nextLog && t <= 35000u + kCount * 20000u + 20000u) {
        g_nextLog = now + 4000u;
        std::wstring line;
        for (const wchar_t* c : kClasses)
            if (const size_t n = LiveCount(c)) line += std::wstring(c) + L"=" + std::to_wstring(n) + L" ";
        if (const size_t n = LiveCount(L"superFog_C")) line += L"superFog_C=" + std::to_wstring(n) + L" ";
        UE_LOGI("[ENTITY] %s t=%llu: %ls", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u),
                line.c_str());
    }
    static bool s_done = false;
    if (!s_done && t >= 35000u + kCount * 20000u + 22000u) {
        s_done = true;
        UE_LOGI("[ENTITY] done");
    }
}

}  // namespace coop::dev::entity_probe
