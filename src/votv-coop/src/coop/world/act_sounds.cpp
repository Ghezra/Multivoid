// coop/world/act_sounds.cpp -- see coop/world/act_sounds.h.

#include "coop/world/act_sounds.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"

#include "ue_wrap/core/reflection.h"

#include <cwchar>
#include <string>

namespace coop::act_sounds {
namespace {

namespace R = ue_wrap::reflection;

constexpr const wchar_t* kBodyClass = L"mainPlayer_C";

// Read off each class's PlaySound2D calls in the 0.9.0n scripts.
constexpr Row kRows[] = {
    // The item in the hand: the welder, the hacksaw, the toolbox and the tape, the toolgun, the gravity gun, the comet
    // rifle, the sonic gun, the garbage gun's eight, the coin gun, a grenade's pin, the yeeter, the Erie gun, the crank
    // flashlight, batteries, a vaccine, coal, car keys, the metal detector, a drink, a fuel pour, a tin.
    {nullptr, L"/Game/audio/effects/weld_A.weld_A", 1.f, 1.f, 1.f, 1.f},
    {nullptr, L"/Game/audio/effects/weld_B.weld_B", 1.f, 1.f, 1.f, 1.f},
    {nullptr, L"/Game/audio/effects/sawSaw_Cue.sawSaw_Cue", 1.f, 1.f, 1.f, 1.f},
    {nullptr, L"/Game/audio/effects/toolboxFix_Cue.toolboxFix_Cue", 1.f, 1.f, 1.f, 1.f},
    {nullptr, L"/Game/audio/newsounds/effects/ductTapeTear_Cue.ductTapeTear_Cue", 1.f, 1.f, 1.f, 1.f},
    {nullptr, L"/Game/audio/effects/atvgunshoot-01.atvgunshoot-01", 1.f, 1.f, 1.f, 1.f},
    {nullptr, L"/Game/audio/effects/atvgunshoot-02.atvgunshoot-02", 1.f, 1.f, 1.f, 1.f},
    {nullptr, L"/Game/audio/effects/gravigun_object_grab.gravigun_object_grab", 1.f, 1.f, 1.25f, 1.25f},
    {nullptr, L"/Game/audio/effects/gravigun_object_release.gravigun_object_release", 1.f, 1.f, 1.25f, 1.25f},
    {nullptr, L"/Game/audio/effects/gravigun_object_throw_Cue.gravigun_object_throw_Cue", 1.f, 1.f, 1.9f, 2.f},
    {nullptr, L"/Game/audio/effects/sonicGun.sonicGun", 10.f, 10.f, 0.1f, 4.f},
    {nullptr, L"/Game/audio/effects/physics/break/break_metal_cue.break_metal_cue", 1.f, 1.f, 1.f, 1.f},
    {nullptr, L"/Game/audio/effects/physics/break/break_paper_cue.break_paper_cue", 1.f, 1.f, 1.f, 1.f},
    {nullptr, L"/Game/audio/effects/physics/break/break_plastic_Cue.break_plastic_Cue", 1.f, 1.f, 1.f, 1.f},
    {nullptr, L"/Game/audio/effects/physics/break/break_wood_Cue.break_wood_Cue", 1.f, 1.f, 1.f, 1.f},
    {nullptr, L"/Game/audio/effects/physics/break/break_drive_cue.break_drive_cue", 1.f, 1.f, 1.f, 1.f},
    {nullptr, L"/Game/audio/effects/break_flesh_Cue.break_flesh_Cue", 1.f, 1.f, 1.f, 1.f},
    {nullptr, L"/Game/audio/effects/physics/impact/impact_bodyH_slap_Cue.impact_bodyH_slap_Cue", 1.f, 1.f, 1.f, 1.f},
    {nullptr, L"/Game/audio/effects/physics/impact/impact_rubber_Cue.impact_rubber_Cue", 1.f, 1.f, 1.f, 1.f},
    {nullptr, L"/Game/audio/effects/coinslot.coinslot", 1.f, 1.f, 1.f, 1.f},
    {nullptr, L"/Game/audio/effects/tick1.tick1", 0.5f, 1.f, 0.5f, 2.f},
    {nullptr, L"/Game/audio/effects/SUPERBOOM.SUPERBOOM", 1.f, 1.f, 0.95f, 2.f},
    {nullptr, L"/Game/audio/effects/qwak.qwak", 1.f, 1.f, 2.f, 2.f},
    {nullptr, L"/Game/audio/ui/crankFlashlight.crankFlashlight", 0.5f, 0.5f, 1.f, 1.5f},
    {nullptr, L"/Game/audio/effects/fleshlightReload.fleshlightReload", 1.f, 1.f, 1.f, 1.f},
    {nullptr, L"/Game/audio/effects/physics/impact/flesh_impact_Cue.flesh_impact_Cue", 0.5f, 0.5f, 2.f, 2.f},
    {nullptr, L"/Game/audio/effects/physics/impact/impact_concrete_Cue.impact_concrete_Cue", 0.5f, 0.5f, 1.25f, 1.25f},
    {nullptr, L"/Game/audio/sort/buttonshort12.buttonshort12", 1.f, 1.f, 1.f, 1.f},
    {nullptr, L"/Game/audio/sort/buttonlong6.buttonlong6", 1.f, 1.f, 1.f, 1.f},
    {nullptr, L"/Game/audio/sort/buttonlong7.buttonlong7", 1.f, 1.f, 1.f, 1.f},
    {nullptr, L"/Game/audio/ui/eat_drink_Cue.eat_drink_Cue", 1.f, 1.f, 1.f, 1.f},
    {nullptr, L"/Game/audio/effects/fuel1.fuel1", 0.5f, 1.f, 1.f, 1.f},
    {nullptr, L"/Game/audio/effects/eat.eat", 0.5f, 1.f, 1.f, 1.1f},
    {nullptr, L"/Game/audio/effects/physics/damage/damage_metal_0.damage_metal_0", 0.2f, 0.2f, 2.f, 2.f},
    // The body: a fall, a death by one, a hurt, drowning, burning, a blow the armour took, a snowball made.
    {kBodyClass, L"/Game/audio/falldamage.falldamage", 1.f, 1.f, 1.f, 1.f},
    {kBodyClass, L"/Game/audio/effects/pl_fallDeath.pl_fallDeath", 1.f, 1.f, 1.f, 1.f},
    {kBodyClass, L"/Game/audio/effects/player_hurt_Cue.player_hurt_Cue", 1.f, 1.f, 1.f, 1.f},
    {kBodyClass, L"/Game/audio/effects/player_drowning_Cue.player_drowning_Cue", 1.f, 1.f, 1.f, 1.f},
    {kBodyClass, L"/Game/audio/ui/pain_fire_Cue.pain_fire_Cue", 1.f, 1.f, 1.f, 1.f},
    {kBodyClass, L"/Game/audio/effects/physics/impact/impact_plastic_Cue.impact_plastic_Cue", 1.f, 1.f, 1.25f, 1.25f},
    {kBodyClass, L"/Game/audio/effects/physics/footsteps/foot_snow_Cue.foot_snow_Cue", 1.5f, 1.5f, 1.5f, 1.5f},
    // A device or a thing in the world the player acts on.
    {L"ATV_C", L"/Game/audio/effects/car_fix.car_fix", 1.f, 1.f, 1.f, 1.f},
    {L"ATV_C", L"/Game/audio/effects/toolboxFix_Cue.toolboxFix_Cue", 1.f, 1.f, 1.f, 1.f},
    {L"ATV_C", L"/Game/audio/effects/fuel1.fuel1", 1.f, 1.f, 0.5f, 0.5f},
    {L"ATV_C", L"/Game/audio/effects/poop_Cue.poop_Cue", 0.1f, 0.1f, 2.f, 2.f},
    {L"ATV_C", L"/Game/audio/effects/button_atvFlashlight.button_atvFlashlight", 0.5f, 0.5f, 1.f, 1.f},
    {L"ATV_C", L"/Game/audio/effects/flashlight.flashlight", 0.5f, 0.5f, 0.5f, 0.5f},
    {L"prop_atvWheel_C", L"/Game/audio/effects/car_fix.car_fix", 1.f, 1.f, 1.f, 1.f},
    {L"prop_atvWheel_C", L"/Game/audio/effects/poop_Cue.poop_Cue", 0.1f, 0.1f, 2.f, 2.f},
    {L"prop_coalVein_C", L"/Game/audio/effects/concrete_break2.concrete_break2", 1.f, 1.f, 1.2f, 1.2f},
    {L"prop_coalVein_C", L"/Game/audio/effects/concrete_break_Cue.concrete_break_Cue", 1.f, 1.f, 0.8f, 0.8f},
    {L"prop_coalVein_C", L"/Game/audio/effects/physics/impact/concrete_damage_Cue.concrete_damage_Cue", 0.8f, 0.8f, 1.2f, 1.2f},
    {L"prop_radCrystal_C", L"/Game/audio/effects/physics/break/break_glass_Cue.break_glass_Cue", 1.f, 1.f, 2.f, 2.f},
    {L"prop_radCrystal_C", L"/Game/audio/effects/physics/impact/glass_impact_Cue.glass_impact_Cue", 1.f, 1.f, 2.f, 2.f},
    {L"generator_C", L"/Game/audio/effects/turnon.turnon", 1.f, 1.f, 1.f, 1.f},
    {L"prop_safeDoor_C", L"/Game/audio/effects/tick1.tick1", 0.4f, 0.6f, 1.7f, 2.f},
    {L"prop_safeDoor_C", L"/Game/audio/sort/mechanicalssmaller1.mechanicalssmaller1", 0.3f, 0.3f, 2.f, 2.f},
    {L"prop_safeDoor_C", L"/Game/audio/sort/mechanicalssmaller2.mechanicalssmaller2", 0.5f, 0.5f, 1.5f, 1.5f},
    {L"prop_safeDoor_C", L"/Game/audio/sort/mechanicalssmaller4.mechanicalssmaller4", 0.5f, 0.5f, 1.5f, 1.5f},
    {L"prop_safeDoor_C", L"/Game/audio/effects/rozdoor.rozdoor", 1.f, 1.f, 0.f, 0.f},
    {L"prop_bbq_C", L"/Game/audio/effects/ignite.ignite", 1.f, 1.f, 1.f, 1.f},
    {L"prop_lamp_C", L"/Game/audio/effects/fuel1.fuel1", 1.f, 1.f, 1.f, 1.f},
    {L"prop_torch_C", L"/Game/audio/effects/fuel1.fuel1", 1.f, 1.f, 1.f, 1.f},
    {L"prop_emptyBottle_C", L"/Game/audio/effects/fuel1.fuel1", 1.f, 1.f, 1.f, 1.f},
    {L"prop_cannedFood_C", L"/Game/audio/effects/physics/damage/damage_metal_0.damage_metal_0", 0.2f, 0.2f, 2.f, 2.f},
    {L"prop_cannedFood_C", L"/Game/audio/effects/eat.eat", 1.f, 1.f, 1.f, 1.f},
    {L"prop_saltLamp_C", L"/Game/audio/effects/eat.eat", 0.5f, 0.5f, 1.1f, 1.1f},
    {L"prop_vaccine_C", L"/Game/audio/effects/physics/impact/flesh_impact_Cue.flesh_impact_Cue", 0.5f, 0.5f, 2.f, 2.f},
    {L"prop_batts_C", L"/Game/audio/effects/fleshlightReload.fleshlightReload", 1.f, 1.f, 1.f, 1.f},
};
constexpr size_t kRowCount = sizeof(kRows) / sizeof(kRows[0]);

const wchar_t* Leaf(const wchar_t* path) {
    const wchar_t* const dot = std::wcsrchr(path, L'.');
    return dot ? dot + 1 : path;
}

bool IsKind(void* cls, const wchar_t* name) {
    for (void* c = cls; c; c = R::SuperStructOf(c))
        if (R::NameEquals(R::NameOf(c), name)) return true;
    return false;
}

}  // namespace

const Row* Rows(size_t& count) {
    count = kRowCount;
    return kRows;
}

const Row* Match(void* source, void* sound, bool held) {
    if (!source || !sound) return nullptr;
    const std::wstring name = R::ToString(R::NameOf(sound));
    void* const cls = R::ClassOf(source);
    for (const Row& row : kRows) {   // the hand's rows stand first
        if ((!row.cls && !held) || ::_wcsicmp(Leaf(row.path), name.c_str()) != 0) continue;
        if (!row.cls || IsKind(cls, row.cls)) return &row;
    }
    return nullptr;
}

bool IsBody(const Row& row) { return row.cls == kBodyClass; }

bool Off() {
    static const bool s = coop::config::ResolveFlag(coop::config_registry::rows::act_sound_off);
    return s;
}

}  // namespace coop::act_sounds
