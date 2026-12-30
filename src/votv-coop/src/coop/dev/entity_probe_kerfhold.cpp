// coop/dev/entity_probe_kerfhold.cpp -- part of entity_probe (see coop/dev/entity_probe.h): the kerfhold arm. TEST-ONLY.

#include "entity_probe_detail.h"   // co-located private header
#include "coop/dev/drill_hand.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/session/teleport_client.h"
#include "ue_wrap/actors/kerfur.h"
#include "ue_wrap/actors/kerfur_dress.h"
#include "ue_wrap/actors/puppet.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_anim.h"
#include "ue_wrap/engine/engine_attach.h"
#include "ue_wrap/engine/engine_component.h"

#include <cstdint>
#include <cstring>
#include <string>

namespace coop::dev::entity_probe::detail {

namespace E = ue_wrap::engine;
namespace K = ue_wrap::kerfur;
namespace R = ue_wrap::reflection;

// The kerfhold arm (a player's report: a guest sees what a kerfur holds at its feet, its arms down). HOST, once slot 1 is
// ready: two Omegas, one given a glowstick and one a floppy disc by the game's own take, so that slot 2 joins to both
// held. Every peer says each 3 s where the hands, the hand points and the item are from the kerfur, and the arms' lift.
bool KerfHoldMode() { return ArmIs("kerfhold"); }

namespace {

void* Ref(void* o, const wchar_t* name) {
    void** const p = o ? ProbeRef(o, name) : nullptr;
    return p && *p && R::IsLive(*p) ? *p : nullptr;
}

ue_wrap::FVector From(void* component, const ue_wrap::FVector& at) {
    ue_wrap::FVector v{};
    if (!component || !E::TryGetComponentLocation(component, v)) return {-999.f, -999.f, -999.f};
    return {v.X - at.X, v.Y - at.Y, v.Z - at.Z};
}

int g_bad = 0, g_good = 0;   // of the newest look at every Omega

void Say(const char* who, void* omega) {
    ue_wrap::FVector at{}, item{};
    if (!E::TryGetActorLocation(omega, at)) return;
    void* const held = K::HeldObject(omega);
    void* const mesh = ue_wrap::anim::CharacterMesh(omega);
    void* const kept = Ref(omega, L"anim");
    void* const runs = mesh ? ue_wrap::anim::RunningAnimInstance(mesh) : nullptr;
    ue_wrap::FVector grab{};
    const int32_t g = kept ? R::FindPropertyOffset(R::ClassOf(kept), L"grabLoc") : -1;
    if (g >= 0) std::memcpy(&grab, static_cast<const uint8_t*>(kept) + g, sizeof grab);
    if (held) E::TryGetActorLocation(held, item);
    const ue_wrap::FVector m = From(mesh, at), p = From(Ref(omega, L"grabPivot"), at), a = From(Ref(omega, L"grabPivot1"), at),
                           b = From(Ref(omega, L"grabPivot2"), at);
    const float dx = item.X - at.X - a.X, dy = item.Y - at.Y - a.Y, dz = item.Z - at.Z - a.Z;
    if (held) ++(dx * dx + dy * dy + dz * dz <= 100.f && kept && AwFloat(kept, L"grabAlpha") > 0.99f ? g_good : g_bad);
    uint8_t tick = 255;
    E::ReadAnimTickOption(mesh, tick);
    UE_LOGI("[KHOLD] %s: at (%.0f,%.0f) %ls holds %ls; from the kerfur: mesh z %.0f, hand 1 (%.0f,%.0f,%.0f), hand 2 (%.0f,%.0f,%.0f), pivot (%.0f,%.0f,%.0f), "
            "item (%.0f,%.0f,%.0f), grabLoc z %.0f; lift %.2f here, %.2f on the running instance (the same=%d), size %.1f, pose option %u",
            who, at.X, at.Y, R::ClassNameOf(omega).c_str(), held ? R::ClassNameOf(held).c_str() : L"nothing", m.Z, a.X, a.Y, a.Z, b.X, b.Y, b.Z, p.X, p.Y,
            p.Z, held ? item.X - at.X : 0.f, held ? item.Y - at.Y : 0.f, held ? item.Z - at.Z : 0.f, grab.Z - at.Z,
            kept ? AwFloat(kept, L"grabAlpha") : -1.f, runs ? AwFloat(runs, L"grabAlpha") : -1.f, kept == runs ? 1 : 0,
            kept ? AwFloat(kept, L"objectSize") : -1.f, tick);
}

}  // namespace

namespace {

// Every Omega class of the game, then the plain one three times more: dressed, given twice, and the guest's.
constexpr const wchar_t* kHoldClasses[] = {
    L"kerfurOmega_C", L"kerfurOmega_0_C", L"kerfurOmega_1_C", L"kerfurOmega_2_C", L"kerfurOmega_col_C", L"kerfurOmega_col_gamer_C",
    L"kerfurOmega_alien_C", L"kerfurOmega_antibreather_C", L"kerfurOmega_argpl_C", L"kerfurOmega_asmodena_C", L"kerfurOmega_bonerman1_C",
    L"kerfurOmega_erieV4_C", L"kerfurOmega_erie_C", L"kerfurOmega_furfur_C", L"kerfurOmega_igetis_C", L"kerfurOmega_keith_C",
    L"kerfurOmega_keljoy_C", L"kerfurOmega_mannequin_C", L"kerfurOmega_monique_C", L"kerfurOmega_mynet_C", L"kerfurOmega_vargman_C",
    L"kerfurOmega_C", L"kerfurOmega_C", L"kerfurOmega_C"};
constexpr int kHoldCount = static_cast<int>(sizeof kHoldClasses / sizeof kHoldClasses[0]);
constexpr int kDressed = kHoldCount - 3, kTwice = kHoldCount - 2, kGuests = kHoldCount - 1;
constexpr const wchar_t* kGlow = L"prop_glowstick_Y_C";

}  // namespace

void KerfHoldStep(coop::net::Session& session, bool host, uint64_t t) {
    static uint64_t s_born = 0, s_next = 0, s_two = 0;
    static int s_did = 0;
    static void* s_omega[kHoldCount] = {};
    static void* s_item[kHoldCount] = {};
    static ue_wrap::FVector s_at[kHoldCount] = {};
    auto& reg = coop::players::Registry::Get();
    void* const me = reg.Local();
    if (!me || t < 5000u) return;
    if (host) {
        auto take = [&](int i) {
            const bool took = s_omega[i] && s_item[i] && R::IsLive(s_omega[i]) && R::IsLive(s_item[i]) && K::TakeObject(s_omega[i], me, s_item[i]);
            UE_LOGI("[KHOLD] host: %d, %ls, takes its item (%d)", i, kHoldClasses[i], took ? 1 : 0);
        };
        if (s_did == 0 && session.IsSlotWorldReady(1)) {
            s_did = 1;
            s_born = t;
            ue_wrap::FVector at{};
            E::TryGetActorLocation(me, at);
            for (int i = 0; i < kHoldCount; ++i) {
                s_at[i] = {at.X + 200.f + 130.f * static_cast<float>(i % 6), at.Y - 200.f + 130.f * static_cast<float>(i / 6), at.Z + 10.f};
                s_omega[i] = SpawnStamped(kHoldClasses[i], s_at[i]);
                if (s_omega[i]) ue_wrap::puppet::DisableMovementTick(s_omega[i]);
                if (i != kGuests) s_item[i] = SpawnStamped(kGlow, {s_at[i].X - 60.f, s_at[i].Y, s_at[i].Z + 20.f});
                UE_LOGI("[KHOLD] host: %d is a %ls (%d)", i, kHoldClasses[i], s_omega[i] ? 1 : 0);
            }
            if (s_omega[kDressed]) ue_wrap::kerfur_dress::ApplyDrip(s_omega[kDressed], {L"maid", L"sneakers"});
        } else if (s_did == 1 && t >= s_born + 5000u) {
            s_did = 2;
            for (int i = 0; i < kGuests; ++i) take(i);
            coop::teleport_client::OrderToPose(session, 1, {s_at[kGuests].X - 90.f, s_at[kGuests].Y, s_at[kGuests].Z + 10.f}, ue_wrap::FRotator{});
        } else if (s_did == 2 && t >= s_born + 12000u) {
            s_did = 3;
            K::DropHeld(s_omega[kTwice]);
            s_item[kTwice] = SpawnStamped(kGlow, {s_at[kTwice].X - 60.f, s_at[kTwice].Y, s_at[kTwice].Z + 20.f});
        } else if (s_did == 3 && t >= s_born + 15000u) {
            s_did = 4;
            take(kTwice);
        }
        if (!s_two && session.IsSlotWorldReady(2)) s_two = t;
        if (s_two && t >= s_two + 26000u) ArmDone();
    } else if (reg.LocalPeerId() == 1) {   // the nearest Omega that holds nothing, once the host has put this player by it
        static uint64_t s_seen = 0;
        ue_wrap::FVector at{}, q{};
        E::TryGetActorLocation(me, at);
        void* closest = nullptr;
        float best = 150.f * 150.f;
        for (void* o : R::FindObjectsByClass(L"kerfurOmega_C")) {
            if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || K::HeldObject(o) || !E::TryGetActorLocation(o, q)) continue;
            const float d = (q.X - at.X) * (q.X - at.X) + (q.Y - at.Y) * (q.Y - at.Y);
            if (d < best) best = d, closest = o;
        }
        if (s_did == 0 && closest) {
            if (!s_seen) s_seen = t;
            if (t < s_seen + 6000u) return;   // the host's own gives are over
            s_did = 1;
            const bool held = coop::dev::drill_hand::TakeRowMatching(L"glowstick", kGlow);
            UE_LOGI("[KHOLD] slot 1: a glowstick in its hand (%d), take_object pressed (%d)", held ? 1 : 0,
                    K::RunActionName(closest, me, L"take_object") ? 1 : 0);
        }
    }
    static uint64_t s_heldAt = 0;
    static bool s_said = false;
    if (t < s_next) return;
    if (!s_heldAt && g_good + g_bad >= kGuests - 1) s_heldAt = t;
    g_good = g_bad = 0;
    s_next = t + 6000u;
    const std::string who = host ? "host" : "slot " + std::to_string(reg.LocalPeerId());
    for (int i = 0; i < kDressed; ++i)   // each class once
        for (void* o : R::FindObjectsByClass(kHoldClasses[i]))
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) Say(who.c_str(), o);
    if (s_said || !s_heldAt || t < s_heldAt + 11000u) return;
    s_said = true;
    UE_LOGI("rig: VERDICT kerfhold %s -- %s: %d kerfurs hold their item within 10 cm of the hand with the arms up, %d do not",
            g_bad || g_good < kGuests - 1 ? "FAIL" : "PASS", who.c_str(), g_good, g_bad);
}

}  // namespace coop::dev::entity_probe::detail
