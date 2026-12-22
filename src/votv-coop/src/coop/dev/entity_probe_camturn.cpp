// src/coop/dev/entity_probe_camturn.cpp -- part of entity_probe (see coop/dev/entity_probe.h): the camturn arm. TEST-ONLY.

#include "entity_probe_detail.h"   // co-located private header

#include "coop/dev/drill_chat.h"
#include "coop/interactables/interactable_sync.h"
#include "ue_wrap/devices/security_camera.h"
#include "ue_wrap/engine/engine_component.h"

#include <cmath>
#include <cstdio>
#include <string>

namespace coop::dev::entity_probe::detail {
namespace DC = coop::dev::drill_chat;

// VOTVCOOP_ENTITY_PROBE=camturn (issue 58: a camera a client turns and lights at the PC must turn and shine where it hangs, for
// every player). The camera is the world's turning camera of smallest key, no Kerfur's. CLIENT slot 1 enters the base PC on the
// cameras page and, once slot 2 says it is here, picks the camera, drags its two turn sliders to 45 and -20 as their own change events run, and clicks the light
// button; 4 s on it says a [CAMT] go word, and 2 s after that every client says the camera's `head` turn, whether its
// `spotlight` shines, and the light's own direction and place, all in the world. `rig: VERDICT camturn` PASS when the host's
// head turned over 20 degrees and its light changed, and both clients' head, light, direction (2 degrees) and place (10 cm) are
// the host's. Red: camera_lane_ask_off on every peer (the turn stays on the client that made it).
bool CamTurnMode() {
    return ArmIs("camturn");
}

namespace {

namespace SC = ue_wrap::security_camera;

struct Look {
    float yaw = 0.f, pitch = 0.f;    // the head's world turn
    int lit = -1;                    // the spotlight is visible
    float lyaw = 0.f, lpitch = 0.f;  // the light's own world direction
    ue_wrap::FVector at{};           // and its place
    bool ok = false;
};

void* Part(void* cam, const wchar_t* name) {
    const int32_t off = cam ? R::FindPropertyOffset(R::ClassOf(cam), name) : -1;
    void* const p = off >= 0 ? *reinterpret_cast<void* const*>(static_cast<const char*>(cam) + off) : nullptr;
    return p && R::IsLive(p) ? p : nullptr;
}

void* Camera() {
    std::wstring best;
    void* cam = nullptr;
    for (const wchar_t* cls : {L"prop_camera_bad_C", L"prop_camera_C", L"prop_camera_good_C", L"prop_camera_s_C", L"prop_camera_ultra_C"})
        for (void* o : R::FindObjectsByClass(cls)) {
            if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__")) continue;
            const std::wstring k = coop::interactable_sync::CameraKeyOf(o);
            if (k.empty() || k.rfind(L"kerfur:", 0) == 0 || (!best.empty() && k >= best)) continue;
            best = k;
            cam = o;
        }
    return cam;
}

Look Read(void* cam) {
    Look l;
    void* const head = Part(cam, L"head");
    void* const light = Part(cam, L"spotlight");
    if (!head || !light) return l;
    const ue_wrap::FRotator h = ue_wrap::engine::GetComponentWorldRotation(head), r = ue_wrap::engine::GetComponentWorldRotation(light);
    l.yaw = h.Yaw, l.pitch = h.Pitch, l.lyaw = r.Yaw, l.lpitch = r.Pitch;
    l.lit = ue_wrap::engine::IsComponentVisible(light) ? 1 : 0;
    l.at = ue_wrap::engine::GetComponentLocation(light);
    l.ok = true;
    return l;
}

float Off(float a, float b) {
    float d = std::fmod(std::fabs(a - b), 360.f);
    return d > 180.f ? 360.f - d : d;
}

void Say(const char* who, const Look& l) {
    UE_LOGI("[CAMT] %s: head yaw %.1f pitch %.1f; light %s, pointing yaw %.1f pitch %.1f from (%.0f,%.0f,%.0f)", who, l.yaw, l.pitch,
            l.lit == 1 ? "ON" : l.lit == 0 ? "off" : "unread", l.lyaw, l.lpitch, l.at.X, l.at.Y, l.at.Z);
}

// One slider of the page set to `v` and its own change event run, as a drag runs it.
bool Drag(void* widget, const wchar_t* slider, const wchar_t* event, float v) {
    void* const s = Part(widget, slider);
    ue_wrap::ParamFrame set(s ? R::FindDispatchFunctionCached(R::ClassOf(s), L"SetValue") : nullptr);
    if (!set.valid() || !set.Set<float>(L"InValue", v) || !ue_wrap::Call(s, set)) return false;
    ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(widget), event));
    return f.valid() && f.Set<float>(L"Value", v) && ue_wrap::Call(widget, f);
}

void AskerStep(coop::net::Session& session, void* me, uint64_t t, void* cam) {
    static int s_step = 0, s_tick = 0;
    static uint64_t s_at = 0;
    void* const w = SC::LaptopWidget();
    if (s_step == 0) {
        const int in = EnterPcOn(session, me, t, 5);
        if (in < 0) {
            UE_LOGI("rig: VERDICT camturn INVALID -- the client did not enter the PC");
            s_step = 9;
        }
        if (in <= 0 || !DC::SeenHas("[CAMT] slot 2 is here")) return;
        UE_LOGI("[CAMT] client: the camera picked=%d", w && SC::SetLaptopCam(w, cam) ? 1 : 0);
        Say("client before", Read(cam));
        s_at = t;
        s_step = 1;
    } else if (s_step == 1 && t >= s_at + 1000u + static_cast<uint64_t>(s_tick) * 50u) {   // a drag of 2 s, a step each 50 ms
        const float f = static_cast<float>(++s_tick) / 40.f;
        const bool x = Drag(w, L"Slider_camX", L"BndEvt__Slider_camX_K2Node_ComponentBoundEvent_14_OnFloatValueChangedEvent__DelegateSignature", 45.f * f);
        const bool y = Drag(w, L"Slider_camY", L"BndEvt__Slider_camY_K2Node_ComponentBoundEvent_13_OnFloatValueChangedEvent__DelegateSignature", -20.f * f);
        if (s_tick < 40) return;
        UE_LOGI("[CAMT] client: the sliders dragged to 45 (ran=%d) and -20 (ran=%d)", x ? 1 : 0, y ? 1 : 0);
        s_at = t;
        s_step = 2;
    } else if (s_step == 2 && t >= s_at + 1000u) {
        UE_LOGI("[CAMT] client: the light button clicked=%d", SC::CallLaptopLightClick(w) ? 1 : 0);
        s_at = t;
        s_step = 3;
    } else if (s_step == 3 && t >= s_at + 4000u) {
        DC::Say("[CAMT] go");
        s_step = 4;
    }
}

}  // namespace

void CamTurnStep(coop::net::Session& session, bool host, uint64_t t) {
    auto& reg = coop::players::Registry::Get();
    void* const me = reg.Local();
    if (!me) return;
    if (host) PowerThePc(me, t);
    static void* s_cam = nullptr;
    static Look s_before, s_mine;
    static uint64_t s_go = 0;
    static bool s_said = false, s_done = false;
    if (t < 10000u || s_done) return;
    if (!s_cam) {
        s_cam = Camera();
        if (!s_cam) return;
        s_before = Read(s_cam);
        UE_LOGI("[CAMT] %s: the camera %ls ('%ls')", host ? "host" : "client", R::ToString(R::NameOf(s_cam)).c_str(),
                coop::interactable_sync::CameraKeyOf(s_cam).c_str());
        Say("before", s_before);
        if (!host && reg.LocalPeerId() == 2) DC::Say("[CAMT] slot 2 is here");
    }
    const uint8_t slot = reg.LocalPeerId();
    if (!host && slot == 1) AskerStep(session, me, t, s_cam);
    if (!s_go && DC::SeenHas("[CAMT] go")) s_go = t;
    if (!s_go || t < s_go + 2000u) return;
    if (!s_said) {
        s_said = true;
        s_mine = Read(s_cam);
        Say(host ? "host after" : "client after", s_mine);
        if (!host) {
            char line[160];
            std::snprintf(line, sizeof line, "[CAMT] s%u %.1f %.1f %d %.1f %.1f %.0f %.0f %.0f", static_cast<unsigned>(slot), s_mine.yaw,
                          s_mine.pitch, s_mine.lit, s_mine.lyaw, s_mine.lpitch, s_mine.at.X, s_mine.at.Y, s_mine.at.Z);
            DC::Say(line);
        }
    }
    if (!host) return;
    std::string a, b;
    const bool both = DC::SeenRestOf("[CAMT] s1 ", &a) && DC::SeenRestOf("[CAMT] s2 ", &b);
    if (!both && t < s_go + 20000u) return;
    s_done = true;
    bool same[2] = {false, false};
    for (int k = 0; k < 2; ++k) {
        Look c;
        const std::string& r = k ? b : a;
        c.ok = std::sscanf(r.c_str(), "%f %f %d %f %f %f %f %f", &c.yaw, &c.pitch, &c.lit, &c.lyaw, &c.lpitch, &c.at.X, &c.at.Y, &c.at.Z) == 8;
        const float gap = std::fabs(c.at.X - s_mine.at.X) + std::fabs(c.at.Y - s_mine.at.Y) + std::fabs(c.at.Z - s_mine.at.Z);
        same[k] = c.ok && Off(c.yaw, s_mine.yaw) < 2.f && Off(c.pitch, s_mine.pitch) < 2.f && c.lit == s_mine.lit &&
                  Off(c.lyaw, s_mine.lyaw) < 2.f && Off(c.lpitch, s_mine.lpitch) < 2.f && gap < 10.f;
        Say(k ? "slot 2" : "slot 1", c);
    }
    const bool turned = s_mine.ok && Off(s_mine.yaw, s_before.yaw) > 20.f, lit = s_mine.ok && s_mine.lit != s_before.lit;
    UE_LOGI("rig: VERDICT camturn %s -- the host's camera %s and its light %s; slot 1's is %s, slot 2's %s",
            !both ? "INVALID" : turned && lit && same[0] && same[1] ? "PASS" : "FAIL", turned ? "turned" : "did NOT turn",
            lit ? "changed" : "did NOT change", same[0] ? "the same" : "DIFFERENT", same[1] ? "the same" : "DIFFERENT");
    ArmDone();
}

}  // namespace coop::dev::entity_probe::detail
