// src/coop/dev/entity_probe_actsound.cpp -- part of entity_probe (see coop/dev/entity_probe.h): the actsound arm. TEST-ONLY.

#include "entity_probe_detail.h"   // co-located private header

#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/world/sound_catalog.h"
#include "coop/world/sound_relay.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/component_calls.h"
#include "ue_wrap/core/fname_utils.h"
#include "ue_wrap/engine/engine_mainplayer.h"
#include "ue_wrap/engine/engine_pawn.h"
#include "ue_wrap/engine/hit_result.h"

#include <cstring>

namespace coop::dev::entity_probe::detail {

// VOTVCOOP_ENTITY_PROBE=actsound on three players (coop/world/act_sounds). Once all three bodies stand and the sound table is
// built, slot 1 makes each act below by the game's own function, then names the round's end with a sound of the table no act
// plays (`kEnd`). The host judges the round at that sound, makes the same acts and one on an ATV, and ends its own round the
// same way; each client judges at the host's end. `rig: VERDICT actsound` PASS: every act of another player played here, one
// the game plays once exactly once. Red act_sound_off: FAIL.
bool ActSoundMode() {
    return ArmIs("actsound");
}

namespace {

namespace C = coop::sound_catalog;
namespace CC = ue_wrap::component_calls;

constexpr uint64_t kStepMs = 1400u;    // under the host's four asks a second, and a hold's settling
constexpr uint64_t kSettleMs = 12000u; // the third body's stand to the first act
constexpr const wchar_t* kEnd = L"/Game/audio/effects/fuel1.fuel1";

enum class How : uint8_t { Held, World, Mine, Body, Atv };
struct Act {
    How how;
    const wchar_t* cls;     // spawned here for the act; nullptr: this player's body, or the nearest ATV
    const wchar_t* fn;
    const wchar_t* sound;   // what the others must hear
    bool repeats;           // the game may play it more than once
};
constexpr Act kActs[] = {
    {How::Held, L"prop_hacksaw_C", L"sawSound", L"/Game/audio/effects/sawSaw_Cue.sawSaw_Cue", false},
    {How::Held, L"prop_toolbox_C", L"sawSound", L"/Game/audio/effects/toolboxFix_Cue.toolboxFix_Cue", false},
    {How::Held, L"prop_physgun_soft_C", L"grab", L"/Game/audio/effects/gravigun_object_grab.gravigun_object_grab", false},
    {How::World, L"prop_safeDoor_C", L"tick_next", L"/Game/audio/effects/tick1.tick1", false},
    {How::World, L"prop_safeDoor_C", L"openanim", L"/Game/audio/effects/rozdoor.rozdoor", false},
    {How::World, L"prop_cannedFood_0_C", L"Open", L"/Game/audio/effects/physics/damage/damage_metal_0.damage_metal_0", false},
    {How::Mine, L"prop_coalVein_C", L"damageByPlayer",
     L"/Game/audio/effects/physics/impact/concrete_damage_Cue.concrete_damage_Cue", false},
    {How::Mine, L"prop_radCrystal_C", L"damageByPlayer",
     L"/Game/audio/effects/physics/impact/glass_impact_Cue.glass_impact_Cue", false},
    {How::Body, nullptr, L"breathTimer", L"/Game/audio/effects/player_drowning_Cue.player_drowning_Cue", true},
    {How::Body, nullptr, L"startBurning", L"/Game/audio/ui/pain_fire_Cue.pain_fire_Cue", true},
    {How::Atv, nullptr, L"sawSound", L"/Game/audio/effects/toolboxFix_Cue.toolboxFix_Cue", false},   // the host's round alone
};
constexpr int kActCount = static_cast<int>(sizeof(kActs) / sizeof(kActs[0]));
constexpr int kBothMake = kActCount - 1;

template <class T>
T* Field(void* o, const wchar_t* name) {
    const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), name) : -1;
    return off >= 0 ? reinterpret_cast<T*>(static_cast<char*>(o) + off) : nullptr;
}

void* NearestAtv(const ue_wrap::FVector& at) {
    void* best = nullptr;
    float d = 1e30f;
    for (void* o : R::FindObjectsByClass(L"ATV_C")) {
        ue_wrap::FVector q{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
        const float x = (q.X - at.X) * (q.X - at.X) + (q.Y - at.Y) * (q.Y - at.Y) + (q.Z - at.Z) * (q.Z - at.Z);
        if (x < d) d = x, best = o;
    }
    return best;
}

// The act by the game's own function; a held one's item was put in the hand a step before.
bool Make(const Act& a, void* me, const ue_wrap::FVector& at) {
    if (a.how == How::Held) {
        E::MainPlayerGrabState hand{};
        if (!E::ReadMainPlayerGrabState(me, hand) || !hand.holdingActor || R::ClassNameOf(hand.holdingActor) != a.cls) return false;
        // A saw and a repair sound only while the view is on what they work: here, on what the player looks down at.
        ue_wrap::hit_result::Hit hit;
        for (const wchar_t* target : {L"sawingprop", L"fixingactor"})
            if (void** const work = Field<void*>(hand.holdingActor, target)) {
                void** const player = Field<void*>(hand.holdingActor, L"player");
                if (!player || !ue_wrap::hit_result::ReadField(me, L"hitresult", &hit) || !hit.blocking || !hit.actor) return false;
                *player = me;
                *work = hit.actor;
                const bool ran = CC::CallParamlessNamed(hand.holdingActor, a.fn);
                *work = nullptr;
                return ran;
            }
        return CC::CallParamlessNamed(hand.holdingActor, a.fn);
    }
    if (a.how == How::Body) {
        if (float* const air = Field<float>(me, L"air"); air && std::wcscmp(a.fn, L"breathTimer") == 0) *air = 0.f;
        if (float* const burn = Field<float>(me, L"burningtime"); burn && std::wcscmp(a.fn, L"startBurning") == 0) *burn = 0.5f;
        return CC::CallParamlessNamed(me, a.fn);
    }
    if (a.how == How::Atv) return CC::CallParamlessNamed(NearestAtv(at), a.fn);
    void* const o = SpawnStamped(a.cls, {at.X + 120.f, at.Y, at.Z + 40.f});
    if (!o) return false;
    if (a.how == How::World) return CC::CallParamlessNamed(o, a.fn);
    // Mined with the pickaxe in hand: its name is what the script asks of the hand.
    R::FName* const holding = Field<R::FName>(me, L"holding_name");
    ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(o), a.fn));
    if (!holding || !f.valid() || !f.Set<void*>(L"player", me) || !f.Set<float>(L"damage", 1.f)) return false;
    const R::FName was = *holding;
    *holding = ue_wrap::fname_utils::StringToFName(L"pickaxe");
    const bool ran = ue_wrap::Call(o, f);
    *holding = was;
    return ran;
}

void Hold(const Act& a, void* me, const ue_wrap::FVector& at) {
    if (void* const pc = E::GetController(me)) E::SetControlRotation(pc, ue_wrap::FRotator{-80.f, E::GetControlRotation(pc).Yaw, 0.f});
    ue_wrap::ParamFrame drop(R::FindDispatchFunctionCached(R::ClassOf(me), L"simulateDrop"));
    E::MainPlayerGrabState hand{};
    if (E::ReadMainPlayerGrabState(me, hand) && hand.holdingActor && drop.valid() && drop.Set<bool>(L"dontCollect", true))
        ue_wrap::Call(me, drop);
    void* const item = SpawnStamped(a.cls, {at.X, at.Y, at.Z + 60.f});
    bool collected = false;
    const bool ran = item && E::CallMainPlayerHoldObject(me, item, collected);
    UE_LOGI("[ACTSND] %ls to the hand: spawned=%d ran=%d collected=%d", a.cls, item ? 1 : 0, ran ? 1 : 0, collected ? 1 : 0);
}

void SayEnd(coop::net::Session& s, const ue_wrap::FVector& at) {
    coop::net::SoundAtPayload p{};
    p.sound = C::IndexOf(kEnd);
    p.loc[0] = at.X, p.loc[1] = at.Y, p.loc[2] = at.Z;
    p.volume = 0.5f;
    p.pitch = 1.f;
    p.catalogue = C::Digest();
    s.SendReliable(coop::net::ReliableKind::SoundAt, &p, sizeof(p));
    UE_LOGI("[ACTSND] this player's round is made");
}

// `makers`: how many other players have made their round by now; the ATV's is the host's.
void Judge(int makers, bool withAtv) {
    int missing = 0, twice = 0;
    const int n = withAtv ? kActCount : kBothMake;
    for (int i = 0; i < n; ++i) {
        const uint16_t index = C::IndexOf(kActs[i].sound);
        const C::Entry* const e = C::Find(index);
        uint32_t want = 0;   // two acts may play one sound
        for (int k = 0; k < n; ++k)
            if (std::wcscmp(kActs[k].sound, kActs[i].sound) == 0) want += static_cast<uint32_t>(kActs[k].how == How::Atv ? 1 : makers);
        const uint32_t got = coop::sound_relay::PlayedOf(index);
        const bool once = e && !(e->callers & C::kImpact) && !kActs[i].repeats;   // a prop's landing plays the impact sounds too
        if (got < want) ++missing;
        if (once && got > want) ++twice;
        UE_LOGI("[ACTSND] %ls: heard %u of %u%s", kActs[i].sound, got, want, got < want ? " MISSING" : once && got > want ? " TWICE" : "");
    }
    UE_LOGI("rig: VERDICT actsound %s -- of %d acts by %d player(s), %d not heard here, %d heard too often",
            missing || twice ? "FAIL" : "PASS", n, makers, missing, twice);
}

}  // namespace

void ActSoundStep(coop::net::Session& session, bool host, uint64_t t) {
    auto& reg = coop::players::Registry::Get();
    void* const me = reg.Local();
    const int slot = reg.LocalPeerId();
    static uint64_t s_allAt = 0, s_nextAt = 0;
    static int s_act = 0;
    static bool s_putInHand = false, s_judged = false, s_done = false;
    static uint32_t s_ends = 0;
    ue_wrap::FVector at{};
    if (!me || !E::TryGetActorLocation(me, at) || !C::Ready()) return;
    if (!s_allAt) {
        void* bodies[8];
        if (reg.LiveBodies(bodies, 8) < 3) return;
        s_allAt = t;
        UE_LOGI("[ACTSND] three bodies stand (slot %d)", slot);
    }
    const uint32_t ends = coop::sound_relay::PlayedOf(C::IndexOf(kEnd));
    if (ends != s_ends) {
        s_ends = ends;
        UE_LOGI("[ACTSND] a round's end is heard here (%u)", ends);
    }
    // Slot 1 and slot 2 judge at the host's end: slot 2 has heard two rounds by then, slot 1 the host's.
    const uint32_t judgeAt = slot == 2 ? 2u : 1u;
    if (!s_judged && ends >= judgeAt) {
        s_judged = true;
        Judge(slot == 2 ? 2 : 1, !host);
    }
    const bool myTurn = slot == 1 ? t >= s_allAt + kSettleMs : host && s_judged;
    if (!myTurn || s_done || slot > 1 || t < s_nextAt) return;
    s_nextAt = t + kStepMs;
    const int mine = host ? kActCount : kBothMake;
    if (s_act >= mine) {
        s_done = true;
        SayEnd(session, at);
        return;
    }
    const Act& a = kActs[s_act];
    if (a.how == How::Held && !s_putInHand) {
        s_putInHand = true;
        Hold(a, me, at);
        return;
    }
    s_putInHand = false;
    const bool ran = Make(a, me, at);
    UE_LOGI("[ACTSND] act %d %ls::%ls ran=%d", s_act, a.cls ? a.cls : a.how == How::Atv ? L"ATV_C" : L"mainPlayer_C", a.fn, ran ? 1 : 0);
    ++s_act;
}

}  // namespace coop::dev::entity_probe::detail
