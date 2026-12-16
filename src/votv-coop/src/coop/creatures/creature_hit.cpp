// coop/creatures/creature_hit.cpp -- see coop/creatures/creature_hit.h.

#include "coop/creatures/creature_hit.h"

#include "coop/creatures/arir_feed.h"
#include "coop/creatures/erie_hunt_sync.h"
#include "coop/creatures/murderfur_sync.h"
#include "coop/creatures/npc_mirror_brain.h"
#include "coop/element/element.h"
#include "coop/element/registry.h"

#include "ue_wrap/actors/ambient_creature.h"
#include "ue_wrap/core/reflection.h"
#include "coop/config/config.h"
#include "coop/config/config_registry.h"

namespace coop::creature_hit {

namespace R  = ue_wrap::reflection;
namespace EL = coop::element;

bool IsCreature(void* actor) {
    if (!actor) return false;
    const EL::Registry& reg = EL::Registry::Get();
    const EL::ElementId eid = reg.EidForActor(actor);
    if (eid == EL::kInvalidId) return false;
    const EL::Element* el = reg.Get(eid);
    return el && el->GetType() == EL::ElementType::Npc;
}

namespace {

// A Rozital's shot (tentacleBallShot_C, and kavotiaShot_C under it): its shooters, the scouts' balls and the Hole's
// guards, are mirrors on a client whose charge and tick are refused (coop/world/spawn_authority), so a client fires
// none and the host's shot is the only one.
bool IsRozitalShot(void* actor) {
    int hops = 0;
    for (void* cls = actor ? R::ClassOf(actor) : nullptr; cls && hops < 4; cls = R::SuperStructOf(cls), ++hops)
        if (R::ToString(R::NameOf(cls)) == L"tentacleBallShot_C") return true;
    return false;
}

}  // namespace

bool IsLaser(void* actor) {
    if (!actor) return false;
    const std::wstring cls = R::ClassNameOf(actor);
    return cls == L"doohickeyLazer_red_C" || cls == L"doohickeyLazer_C";
}

bool IsRufus(void* actor) {
    static const bool off = coop::config::ResolveFlag(coop::config_registry::rows::rufus_hunt_off);
    return !off && actor && R::ClassNameOf(actor) == L"rufus_C";
}

bool IsDelivered(void* actor) {
    if (ue_wrap::ambient_creature::IsWalker(actor)) return true;  // a prop, not an Npc, and its copy's timers are off
    if (IsRozitalShot(actor)) return true;
    // A Firetank, a world-actor mirror on a client whose drive, sight and flame are refused (coop/world/spawn_authority).
    if (actor && R::ClassNameOf(actor) == L"firetank_C") return true;
    // The Grays' controller, whose knock-down of the body that took a Gray runs on the host alone (coop/creatures/gray_sync).
    if (actor && R::ClassNameOf(actor) == L"grayEventController_C") return true;
    // The Thunder Wisp's zap, which its mirror on a client never makes (its tick is parked there).
    if (actor && R::ClassNameOf(actor) == L"hoelUfoAttack_C") return true;
    // The Killer Birch, a world-actor mirror on a client whose tick is parked (coop/creatures/birch_sync).
    if (actor && R::ClassNameOf(actor) == L"birch_C") return true;
    // The angry flesh, whose kill sphere keeps only its target's body and whose copy kills no one (coop/creatures/erie_hunt_sync).
    if (actor && coop::erie_hunt_sync::Active() && R::ClassNameOf(actor) == coop::erie_hunt_sync::kAngerClass) return true;
    // The hunting Ariral (and the lantern prank's under it), whose copy's grab and punch are refused on a client
    // (coop/creatures/arir_feed); a punch on a client holding food is the host's feed instead.
    if (coop::arir_feed::IsFollower(actor)) return true;
    // The murderfur, a prop whose copy's tick, attack and damage events are refused on a client (coop/world/spawn_authority).
    if (actor && coop::murderfur_sync::Active() && R::ClassNameOf(actor) == coop::murderfur_sync::kMurderfurClass) return true;
    // A laser: the angry bunny's (doohickeyLazer_red_C) and the dodecahedron's. Its begin play, where it shoots, is refused on
    // a client (coop/world/spawn_authority), and the bunny's own fireLasers with it, so the host's laser is the only hit.
    static const bool laserOff = coop::config::ResolveFlag(coop::config_registry::rows::laser_hit_off);
    if (!laserOff && IsLaser(actor)) return true;
    return IsCreature(actor) && coop::npc_mirror_brain::IsParkedClass(R::ClassOf(actor));
}

}  // namespace coop::creature_hit
