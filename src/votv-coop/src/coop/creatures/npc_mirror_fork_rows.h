// coop/creatures/npc_mirror_fork_rows.h -- what the shooter, the Hole's guard, the scout ball, the deer, Rufus and the Gray
// show on a client's copy: the entries each copy runs, its looks, its mesh's parent and its set-up, for their rows of the
// family table. Src-local, included by npc_mirror_families.cpp alone, whose head says what an entry is.

#pragma once

#include "npc_mirror_families.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/element/mirror_managers.h"
#include "coop/element/npc.h"
#include "coop/player/players_registry.h"  // kMaxPeers

#include "ue_wrap/actors/creature_body.h"
#include "ue_wrap/actors/creature_look.h"  // a Gray's presentation
#include "ue_wrap/actors/rufus.h"
#include "ue_wrap/core/log.h"

#include <cstdint>

namespace coop::npc_mirror_brain {

// npc_ariral_shooter_C. Refused with the rest: BeginPlay (the event count, the sight and the shot's timer), the shot (it
// turns the body and bears the bullet) and the walk.
inline constexpr int32_t kShooter[] = {
    // ReceiveTick: the gun laid between the two hands. Its step away needs `target`, which only refused entries write.
    3684,
    // step: the footstep notify.
    4951,
};

// kavotia_C, the Hole's guard. Refused with the rest: BeginPlay, the sight, the walk, the doors, the talk, the charge and
// its end (the shots), the lying down and addDamage (a guest's hit is judged on the host, whose guards it wakes).
inline constexpr int32_t kKavotia[] = {
    // ReceiveTick: the aim's place written from where `lookingAt` stands, which the look carries.
    4950,
    // The charge timeline's update: the charging sound's pitch. The look starts the timeline.
    6787,
};

// tentacleBall_C, the scout ball. Refused with the rest: BeginPlay, the tick (its whole hunt), the walk, the talk and its
// timer, the charge and its end (the shot), the stare and the sphere's touch.
inline constexpr int32_t kTentacleBall[] = {
    // The talk light's update (two lights' strength) and the charge timeline's (the charging sound's pitch).
    5246, 8458,
};

// deer_C. Refused with the rest: BeginPlay (the walk and the head's montage, which the host's shows carry), the walk's
// waits and the montage's.
inline constexpr int32_t kDeerMaterial = 1198;
inline constexpr int32_t kDeer[] = {
    // BeginPlay's dissolve material, alone: the set-up enters it.
    kDeerMaterial,
    // ReceiveTick: the lean on the floor, and the dissolve once this machine's camera is within 50 m.
    1395,
    // disappear, its timeline's update and its finish: each viewer's own dissolve, which ends that viewer's copy.
    1947, 1283, 1380,
};

// A guard's pose, the player it aims at and its charge; the ball's talk light and its charge.
inline constexpr Look kKavotiaLooks[] = {
    {Look::Where::Anim, L"isLaying", Look::Kind::Bool, 0, 1, nullptr},
    {Look::Where::Actor, L"lookingAt", Look::Kind::Player, -1, coop::players::kMaxPeers - 1, nullptr},
    {Look::Where::Anim, L"isShooting", Look::Kind::Bool, 0, 1, nullptr},
    {Look::Where::Actor, L"Timeline_0", Look::Kind::Timeline, -1, kTimelineMaxMs, nullptr},
};
inline constexpr Look kTentacleBallLooks[] = {
    {Look::Where::Actor, L"talkLight", Look::Kind::Timeline, -1, kTimelineMaxMs, nullptr},
    {Look::Where::Actor, L"Timeline_0", Look::Kind::Timeline, -1, kTimelineMaxMs, nullptr},
};

inline constexpr MeshParent kKavotiaMesh{L"SpringArm"};
inline constexpr MeshParent kTentacleBallMesh{L"SpringArm"};
inline constexpr const wchar_t* kKavotiaAnim = L"kavotia_Skeleton_AnimBlueprint_C";
inline constexpr const wchar_t* kTentacleBallAnim = L"tentacleBall_prot_Skeleton_AnimBlueprint1_C";

// An adopted twin ran its own BeginPlay, which did this.
inline bool SetUpDeer(void* actor, bool adopted) {
    return adopted || ue_wrap::creature_body::EnterGraph(actor, L"ExecuteUbergraph_deer", kDeerMaterial);
}

// rufus_C allows none: its BeginPlay (4128) starts the walk to this machine's camera and runs the first pass of the grab
// poll, whose grab freezes this machine's player and whose 0.3 s resume repeats it; its ReceiveDestroyed (4430) ends the
// setEvent and screen overlay that BeginPlay made. The host's Rufus grabs and its hurt is delivered
// (coop/player/player_damage).
inline bool SetUpRufus(void* actor, bool) { return ue_wrap::rufus::ApplyBeginPlayPresentation(actor); }

// A class whose BeginPlay a client refuses (coop/world/spawn_authority: it also starts the creature's own decisions)
// lost its presentation with it; `apply` puts that back on the mirror (ue_wrap::creature_look). `what` names it in the log.
inline void ArmLook(coop::element::ElementId eid, const char* what, bool (*apply)(void*)) {
    coop::element::Npc* const el = coop::element::NpcMirrors().Get(eid);
    void* const actor = el ? el->LiveActor() : nullptr;
    if (!actor) {
        UE_LOGW("npc-sync[client OnSpawn]: %s mirror eid=%u not retrievable post-install -- its presentation NOT set up",
                what, eid);
        return;
    }
    UE_LOGI("npc-sync[client OnSpawn]: %s mirror eid=%u presentation %s", what, eid, apply(actor) ? "set up" : "incomplete");
}

// The Gray, whose brain is not parked here: the mesh on the spring arm and the hum's own timer.
inline void ArmGrayLook(coop::element::ElementId eid) {
    // [dev] gray_look_off, the week six drill's grays red arm: the mirror stays as the refused BeginPlay left it.
    static const bool s_off = coop::config::ResolveFlag(::coop::config_registry::rows::gray_look_off);
    if (!s_off) ArmLook(eid, "gray", &ue_wrap::creature_look::ApplyGray);
}

}  // namespace coop::npc_mirror_brain
