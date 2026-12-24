// src/coop/dev/entity_probe_atvlook.cpp -- part of entity_probe (see coop/dev/entity_probe.h): the atvlook arm. TEST-ONLY.

#include "entity_probe_detail.h"   // co-located private header

#include "coop/player/local_body.h"
#include "ue_wrap/core/component_calls.h"
#include "ue_wrap/core/trace.h"
#include "ue_wrap/devices/atv.h"
#include "coop/interactables/atv_passenger_places.h"
#include "ue_wrap/devices/atv_passenger_seat.h"
#include "ue_wrap/engine/engine_component.h"
#include "ue_wrap/engine/engine_pawn.h"
#include "ue_wrap/engine/engine_skel_physics.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

namespace coop::dev::entity_probe::detail {

// VOTVCOOP_ENTITY_PROBE=atvlook (a player's report: the ATV they ride is silent when they look up and out, loud when they look
// down at it). HOST, 25 s on: an ATV beside it, its driver's seat taken, every other sound off. The view is held 3 s each at
// the ATV, ahead, up, to the side and back, twice, then with the engine loop off; the same from the passenger's sit box; then
// CLIENT does the driver's part, its second round in the native body. `rig: VERDICT atvlook` PASS when nothing blocks the
// occlusion channel at any look; red body_muffles, seen in a kerfur skin. Each POSE line is matched by the clock
// with the output level read from outside (the audio session's peak), and each HELD one names what stands on the line.
bool AtvLookMode() {
    return ArmIs("atvlook");
}

namespace {

constexpr uint64_t kPoseMs = 3000u;
constexpr uint8_t kOcclusionChannel = 14;   // the ATV sounds' OcclusionTraceChannel, as `settings` logs it

struct Pose {
    const char* name;
    float pitch, yaw;
};
int g_judged = 0, g_muffled = 0;   // poses judged, and those with something on the line that blocks the occlusion channel

constexpr Pose kPoses[] = {{"down", -80.f, 0.f}, {"ahead", 0.f, 0.f}, {"up", 60.f, 0.f}, {"side", 0.f, 90.f}, {"back", 0.f, 180.f}};

void* Obj(void* o, const wchar_t* name) {
    const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), name) : -1;
    void* const v = off >= 0 ? *reinterpret_cast<void* const*>(static_cast<const char*>(o) + off) : nullptr;
    return v && R::IsLive(v) ? v : nullptr;
}

void SayStruct(const char* what, void* st, const uint8_t* base) {
    if (!st || !base) return;
    std::string line;
    char b[96];
    for (const wchar_t* n : {L"bAttenuate", L"bSpatialize", L"bAttenuateWithLPF", L"bEnableListenerFocus", L"bEnableFocusInterpolation",
                             L"bEnableOcclusion", L"bUseComplexCollisionForOcclusion", L"bEnableReverbSend", L"bEnablePriorityAttenuation",
                             L"bApplyNormalizationToStereoSounds", L"bEnableLogFrequencyScaling"}) {
        int32_t off = -1;
        uint8_t mask = 0;
        const bool ok = R::FindBoolProperty(st, n, off, mask) && off >= 0;
        std::snprintf(b, sizeof(b), " %ls=%d", n, ok ? ((base[off] & mask) ? 1 : 0) : -1);
        line += b;
    }
    for (const wchar_t* n : {L"FocusAzimuth", L"NonFocusAzimuth", L"FocusDistanceScale", L"NonFocusDistanceScale", L"FocusVolumeAttenuation",
                             L"NonFocusVolumeAttenuation", L"OcclusionLowPassFilterFrequency", L"OcclusionVolumeAttenuation",
                             L"OcclusionInterpolationTime", L"FalloffDistance", L"StereoSpread", L"OmniRadius"}) {
        const int32_t off = R::FindPropertyOffset(st, n);
        float v = -1.f;
        if (off >= 0) std::memcpy(&v, base + off, sizeof(v));
        std::snprintf(b, sizeof(b), " %ls=%.2f", n, v);
        line += b;
    }
    for (const wchar_t* n : {L"OcclusionTraceChannel", L"SpatializationAlgorithm", L"DistanceAlgorithm"}) {
        const int32_t off = R::FindPropertyOffset(st, n);
        std::snprintf(b, sizeof(b), " %ls=%d", n, off >= 0 ? base[off] : -1);
        line += b;
    }
    UE_LOGI("[ATVLOOK] %s:%s", what, line.c_str());
}

void SaySettings(void* comp) {
    void* const sound = Obj(comp, L"Sound");
    void* const asset = Obj(comp, L"AttenuationSettings") ? Obj(comp, L"AttenuationSettings") : Obj(sound, L"AttenuationSettings");
    void* const cls = Obj(sound, L"SoundClassObject");
    const int32_t off = asset ? R::FindPropertyOffset(R::ClassOf(asset), L"Attenuation") : -1;
    UE_LOGI("[ATVLOOK] loop: sound '%ls', attenuation '%ls', class '%ls'", sound ? R::ToString(R::NameOf(sound)).c_str() : L"-",
            asset ? R::ToString(R::NameOf(asset)).c_str() : L"-", cls ? R::ToString(R::NameOf(cls)).c_str() : L"-");
    if (off >= 0)
        SayStruct("settings", R::PropertyInnerStruct(R::ClassOf(asset), L"Attenuation"), static_cast<const uint8_t*>(asset) + off);
}

// What stands on the sound's own path, from the eye to the loop: everything any trace channel stops at, the ATV skipped as the
// engine skips a sound's owner, and whether it blocks the occlusion channel (OcclusionTraceChannel, read above).
int SayBlockers(void* me, void* atv, const ue_wrap::FVector& eye, const ue_wrap::FVector& at) {
    int blocking = 0;
    for (uint8_t q = 0; q < 6; ++q) {
        void* ignore[6] = {atv};
        int n = 1;
        ue_wrap::trace::Hit h;
        // A context actor is skipped too, so the ATV is the context: the player's own body must show.
        while (n < 6 && ue_wrap::trace::LineHitChannel(atv, eye, at, q, ignore, n, &h) && h.blocked && h.actor) {
            const int resp = h.component ? E::GetCollisionResponseToChannel(h.component, kOcclusionChannel) : -1;
            if (resp == 2) ++blocking;
            UE_LOGI("[ATVLOOK]   on the line, query %d: '%ls' of '%ls'%s, occlusion response %d", q,
                    h.component ? R::ToString(R::NameOf(h.component)).c_str() : L"-", R::ToString(R::NameOf(h.actor)).c_str(),
                    h.actor == me ? " (this player)" : "", resp);
            ignore[n++] = h.actor;
            h = {};
        }
    }
    return blocking;
}

void SayPose(const char* seat, const char* sound, const char* pose, void* me, void* atv, void* loop, bool head) {
    const ue_wrap::FVector eye = E::GetCameraLocation(), at = E::GetComponentLocation(loop);
    const ue_wrap::FRotator rot = E::GetCameraRotation();
    bool on = false;
    ue_wrap::component_calls::IsActive(loop, on);
    const float dx = at.X - eye.X, dy = at.Y - eye.Y, dz = at.Z - eye.Z;
    UE_LOGI("[ATVLOOK] %s %s %s %s: camera pitch %.0f yaw %.0f at (%.1f,%.1f,%.1f); loop on=%d %.0f cm away", head ? "POSE" : "HELD",
            seat, sound, pose, rot.Pitch, rot.Yaw, eye.X, eye.Y, eye.Z, on ? 1 : 0, std::sqrt(dx * dx + dy * dy + dz * dz));
    if (!head && SayBlockers(me, atv, eye, at)) ++g_muffled;
    if (!head) ++g_judged;
}

// The view turned as the seat turns it: the ATV's own camera arm (its mouse events write that), or the passenger's camera.
void Turn(void* comp, const wchar_t* verb, const ue_wrap::FRotator& rot) {
    ue_wrap::ParamFrame f(comp ? R::FindDispatchFunctionCached(R::ClassOf(comp), verb) : nullptr);
    if (f.valid() && f.Set<ue_wrap::FRotator>(L"NewRotation", rot)) ue_wrap::Call(comp, f);
}

// Every other sound off, so the output level is the engine's alone.
void Hush(void* loop) {
    for (void* c : R::FindObjectsByClass(L"AudioComponent")) {
        bool on = false;
        if (c && c != loop && R::IsLive(c) && ue_wrap::component_calls::IsActive(c, on) && on) ue_wrap::component_calls::SetActive(c, false, false);
    }
}

}  // namespace

void AtvLookStep(bool host, uint64_t t) {
    static int s_step = 0;
    static uint64_t s_from = 0;
    static int s_pose = -1;
    static bool s_held = false;
    static coop::dev::atv_seat::SitTry s_try;
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    void* const atv = First(L"ATV_C");
    if (host && s_step == 0 && t >= 25000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        at.X += 400.f;
        const CR::Resolved rc = CR::ResolveClass(L"ATV_C", CR::AnyFamily(), CR::Load::Immediate);
        UE_LOGI("[ATVLOOK] an ATV spawned=%d", rc.cls && E::SpawnActor(rc.cls, at) ? 1 : 0);
        return;
    }
    // The client's turn comes when the host has left the seat it was seen in.
    static bool s_hostSat = false;
    static std::string s_skin;
    // HOST, the client driving: what a passenger's ear has between it and the engine, the driver's body among it.
    if (host && s_step == 4 && atv && coop::atv_sync::ActorSeatedBy(1) == atv && t >= s_from) {
        s_from = t + 10000u;
        ue_wrap::FVector seatAt{}, rootAt{};
        ue_wrap::FRotator seatRot{}, rootRot{};
        void* const engine = Obj(atv, L"audio_car_drive_loop");
        if (engine && E::TryGetActorLocation(atv, rootAt) && E::TryGetActorRotation(atv, rootRot) &&
            coop::atv_passenger_places::PlaceOf(1, rootAt, rootRot, seatAt, seatRot))
            UE_LOGI("[ATVLOOK] a passenger's ear behind slot 1: %d thing(s) muffle the engine",
                    SayBlockers(me, atv, seatAt, E::GetComponentLocation(engine)));
    }
    if (!host && s_step == 0 && atv) {
        const bool seated = coop::atv_sync::ActorSeatedBy(0) == atv;
        if (seated) s_hostSat = true;
        else if (s_hostSat) s_step = 1, s_from = t + 70000u;
        return;
    }
    if (!atv || s_step == 0) return;
    void* const loop = Obj(atv, L"audio_car_drive_loop");
    ue_wrap::FVector root{};
    ue_wrap::FRotator face{};
    if (!loop || !ue_wrap::atv::GetRootTransform(atv, root, face)) return;
    if (s_step == 1 && t >= (host ? 32000u : s_from) && coop::dev::atv_seat::TrySit(me, atv, s_try)) {
        s_step = 2;
        s_from = t + 4000u;
        s_skin = coop::local_body::LocalSkinName();
        UE_LOGI("[ATVLOOK] the seat verb finished (driven=%d)", ue_wrap::atv::IsDriven(atv) ? 1 : 0);
        SaySettings(loop);
    }
    if ((s_step != 2 && s_step != 3) || t < s_from) return;
    // Two rounds of the poses with the engine, then two quiet ones.
    const char* const seat = s_step == 2 ? "driver" : "passenger";
    const int kinds = static_cast<int>(sizeof(kPoses) / sizeof(kPoses[0])), engine = 2 * kinds;
    const int n = static_cast<int>((t - s_from) / kPoseMs);
    if (n >= engine + 2) {
        ue_wrap::atv::Dismount(atv);
        if (s_step == 3 || !host) {
            if (s_step == 3) ue_wrap::atv_passenger_seat::Unsit(me);
            if (!host) coop::local_body::RequestSkin(s_skin);
            UE_LOGI("rig: VERDICT atvlook %s -- %d of %d looks had a body between the ear and the engine",
                    !g_judged ? "INVALID" : g_muffled ? "FAIL" : "PASS", g_muffled, g_judged);
            s_step = 4;
            return;
        }
        ue_wrap::FVector rootAt{}, seatAt{};
        ue_wrap::FRotator rootRot{}, seatRot{};
        const bool placed = E::TryGetActorLocation(atv, rootAt) && E::TryGetActorRotation(atv, rootRot) &&
                            coop::atv_passenger_places::PlaceOf(1, rootAt, rootRot, seatAt, seatRot);
        void* const box = placed ? ue_wrap::atv_passenger_seat::SpawnSitBox(atv, seatAt, seatRot) : nullptr;
        const bool sat = box && ue_wrap::atv_passenger_seat::Sit(me, atv, box);
        UE_LOGI("[ATVLOOK] the passenger's sit ran=%d", sat ? 1 : 0);
        s_step = 3;
        s_pose = -1;
        s_from = t + 4000u;
        return;
    }
    const Pose& p = kPoses[n % kinds];
    static uint64_t s_hushAt = 0;
    if (t >= s_hushAt) {
        s_hushAt = t + 250u;
        Hush(loop);
    }
    ue_wrap::component_calls::SetVolumeMultiplier(loop, 4.f);   // the idle is quiet: over what no component plays
    if (s_step == 2) Turn(Obj(atv, L"lagrot"), L"K2_SetRelativeRotation", ue_wrap::FRotator{p.pitch, p.yaw, 0.f});
    else Turn(Obj(me, L"camera"), L"K2_SetWorldRotation", ue_wrap::FRotator{p.pitch, face.Yaw + p.yaw, 0.f});
    if (n != s_pose) {
        s_pose = n;
        s_held = false;
        // The client's second round in the game's own body, its chosen skin back at the end.
        if (!host && n == kinds) coop::local_body::RequestSkin(coop::skins::kNativeSkinName);
        ue_wrap::component_calls::SetActive(loop, n < engine, false);
        SayPose(seat, n < engine ? "engine" : "quiet", p.name, me, atv, loop, true);
    } else if (!s_held && t >= s_from + static_cast<uint64_t>(n) * kPoseMs + kPoseMs / 2) {
        s_held = true;
        SayPose(seat, n < engine ? "engine" : "quiet", p.name, me, atv, loop, false);
    }
}

}  // namespace coop::dev::entity_probe::detail
