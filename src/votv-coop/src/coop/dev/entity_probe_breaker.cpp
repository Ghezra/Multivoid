// src/coop/dev/entity_probe_breaker.cpp -- part of entity_probe (see coop/dev/entity_probe.h): the breaker arms. TEST-ONLY.

#include "entity_probe_detail.h"   // co-located private header
#include "laptop_tab_drill_steps.h"  // co-located private header: the walk to the laptop, the aim and the enter

#include "coop/dev/drill_chat.h"
#include "ue_wrap/desk/device_screen.h"
#include "ue_wrap/devices/laptop.h"
#include "ue_wrap/engine/engine_component.h"
#include "ue_wrap/devices/power_control.h"

#include <cstdio>
#include <memory>
#include <string>

namespace coop::dev::entity_probe::detail {
namespace DC = coop::dev::drill_chat;

// VOTVCOOP_ENTITY_PROBE=breakerexit (issue 432: a breaker page press stuck loading after its client left the PC) and its
// control breakerstay. CLIENT slot 1 at t >= 40 s walks to the floor in the laptop's Box, aims and enters it on the
// breaker page (tab 8), clicks the download breaker's toggle as its button does, says a [BRK] press word, and leaves the
// PC 500 ms later (breakerstay does not); every 2 s for 45 s each peer logs its panel's breakers and the client its
// toggle's switcher (1 is the loading icon). breakeraway also goes 18 m off (red: power_page_red=noclick on the client); in
// breakerdark the host cuts the PC's power 1 s after the click, for 15 s. The client's last word carries its breakers and
// switcher. `rig: VERDICT breaker` PASS when the host's breakers took the flip, the client's equal the host's, and the
// client's toggle is out of its loading icon.
bool BreakerMode() {
    return ArmIs("breakerexit") || ArmIs("breakerstay") || ArmIs("breakeraway") || ArmIs("breakerdark");
}

namespace {

namespace LS = coop::dev::laptop_tab_drill_steps;
namespace PC = ue_wrap::power_control;

constexpr int kToggleIndex = 1;  // ui_breakerComp_C's index: calc, downl, coord, play, light (the PC's own power)
constexpr int kLightBit = 4;     // the panel mask's light breaker, which powers the PC

uint8_t Bits() {
    uint8_t m = 0;
    void* const p = PC::Panel();
    if (p) PC::ReadPress(p, m);
    return m;
}

// The page's toggle for the breaker: of the rows with that index, one the game constructed (its `laptop` set).
void* Toggle() {
    void* found = nullptr;
    void* const pc = ue_wrap::laptop::Instance();
    for (void* o : R::FindObjectsByClass(L"ui_breakerComp_C")) {
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__")) continue;
        const int32_t off = R::FindPropertyOffset(R::ClassOf(o), L"index");
        const int32_t lo = R::FindPropertyOffset(R::ClassOf(o), L"laptop");
        const int32_t idx = off >= 0 ? *reinterpret_cast<const int32_t*>(static_cast<const char*>(o) + off) : -1;
        void* const lap = lo >= 0 ? *reinterpret_cast<void* const*>(static_cast<const char*>(o) + lo) : nullptr;
        UE_LOGI("[BRK] a breaker row %ls index %d, its laptop %s", R::ToString(R::NameOf(o)).c_str(), idx,
                lap == pc && pc ? "the base PC" : lap ? "another" : "none");
        if (idx == kToggleIndex && lap && (!found || lap == pc)) found = o;
    }
    return found;
}

int SwitcherIndex(void* toggle) {
    const int32_t off = toggle ? R::FindPropertyOffset(R::ClassOf(toggle), L"switcher_button") : -1;
    void* const sw = off >= 0 ? *reinterpret_cast<void* const*>(static_cast<const char*>(toggle) + off) : nullptr;
    if (!sw || !R::IsLive(sw)) return off < 0 ? -2 : -3;
    void* const fn = R::FindDispatchFunctionCached(R::ClassOf(sw), L"GetActiveWidgetIndex");
    ue_wrap::ParamFrame f(fn);
    if (!fn || !f.valid()) return -4;
    return ue_wrap::Call(sw, f) ? f.Get<int32_t>(L"ReturnValue") : -5;
}

void ClientStep(coop::net::Session& session, void* me, uint64_t t) {
    static int s_step = 0;
    static uint64_t s_at = 0, s_next = 0;
    static void* s_toggle = nullptr;
    static ue_wrap::FVector s_from{};   // where this client stood before its walk to the PC
    static std::shared_ptr<coop::director::BackgroundWalk> s_walk;
    if (s_step == 0) {
        if (t < 40000u) E::TryGetActorLocation(me, s_from);
        const int in = EnterPcOn(session, me, t, 8);
        if (in < 0) {
            UE_LOGI("rig: VERDICT breaker INVALID -- the client did not enter the PC");
            s_step = 9;
        }
        if (in <= 0) return;
        s_toggle = Toggle();
        const uint8_t before = Bits();
        bool ran = false;
        if (s_toggle) {
            ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(s_toggle),
                L"BndEvt__ui_breakerComp_button_toggle_K2Node_ComponentBoundEvent_0_OnButtonClickedEvent__DelegateSignature"));
            ran = f.valid() && ue_wrap::Call(s_toggle, f);
        }
        char line[96];
        std::snprintf(line, sizeof line, "[BRK] c pressed %u", static_cast<unsigned>(before));
        UE_LOGI("[BRK] client: the download breaker's toggle clicked=%d, breakers 0x%02X, switcher %d", ran ? 1 : 0, before,
                SwitcherIndex(s_toggle));
        DC::Say(line);
        s_at = t;
        s_step = 2;
    } else if (s_step == 2 && t >= s_at + 500u) {
        if (!ArmIs("breakerstay"))
            UE_LOGI("[BRK] client: the PC left=%d", ue_wrap::device_screen::ForceExitInterface(me) ? 1 : 0);
        if (ArmIs("breakeraway"))   // back to where it came from, 18 m off; the stage may start it near there
            s_walk = coop::director::StartBackgroundWalk(s_from, 60.f, 60);
        s_step = 3;
    } else if (s_step == 3) {
        if (t >= s_next) {
            s_next = t + 2000u;
            ue_wrap::FVector now{};
            E::TryGetActorLocation(me, now);
            UE_LOGI("[BRK] client t=%llu: breakers 0x%02X, switcher %d, at (%.0f,%.0f,%.0f)",
                    static_cast<unsigned long long>((t - s_at) / 1000u), Bits(), SwitcherIndex(s_toggle), now.X, now.Y, now.Z);
        }
        if (t < s_at + 45000u) return;
        char line[96];
        std::snprintf(line, sizeof line, "[BRK] c end %u %d", static_cast<unsigned>(Bits()), SwitcherIndex(s_toggle));
        UE_LOGI("%s", line);
        DC::Say(line);
        s_step = 4;
    }
}

void HostStep(void* me, uint64_t t) {
    static int s_step = 0;
    static int s_dark = 0;
    static uint64_t s_pressedAt = 0;
    static uint64_t s_next = 0;
    static unsigned s_before = 0;
    std::string rest;
    PowerThePc(me, t);
    if (s_step == 0 && DC::SeenRestOf("[BRK] c pressed ", &rest)) {
        std::sscanf(rest.c_str(), "%u", &s_before);
        s_pressedAt = t;
        UE_LOGI("[BRK] host: the client pressed; breakers here 0x%02X, the client's 0x%02X", Bits(), s_before);
        s_step = 1;
    }
    if (ArmIs("breakerdark") && s_step == 1 && s_dark < 2 && t >= s_pressedAt + (s_dark ? 16000u : 1000u)) {
        void* const p = PC::Panel();   // the PC's power cut inside the page's wait, and back 15 s on
        const bool ok = p && PC::WritePress(p, static_cast<uint8_t>(Bits() ^ (1u << kLightBit))) && PC::ButtonsVisibility(p);
        UE_LOGI("[BRK] host: the PC's power %s=%d", s_dark ? "back" : "cut", ok ? 1 : 0);
        ++s_dark;
    }
    if (s_step == 1 && t >= s_next) {
        s_next = t + 2000u;
        UE_LOGI("[BRK] host: breakers 0x%02X", Bits());
    }
    if (s_step != 1 || !DC::SeenRestOf("[BRK] c end ", &rest)) return;
    s_step = 2;
    unsigned cb = 0;
    int sw = -1;
    std::sscanf(rest.c_str(), "%u %d", &cb, &sw);
    const unsigned hb = Bits();
    const bool took = hb != s_before, same = cb == hb, out = sw == 0;
    UE_LOGI("rig: VERDICT breaker %s -- host breakers 0x%02X (were 0x%02X) %s, the client's 0x%02X %s, its toggle %s",
            took && same && out ? "PASS" : "FAIL", hb, s_before, took ? "took the flip" : "did NOT take it", cb,
            same ? "match" : "DIFFER", out ? "out of loading" : sw == 1 ? "STUCK loading" : "unread");
    ArmDone();
}

}  // namespace

void PowerThePc(void* me, uint64_t t) {
    static bool s_lit = false;
    if (s_lit || t < 20000u || !PC::EnsureResolved() || !PC::Panel()) return;
    s_lit = true;
    void* const p = PC::Panel();
    const bool on = (Bits() >> kLightBit) & 1u;
    bool lit = on || PC::PressLever(p, me, kLightBit);
    if (!lit) lit = PC::WritePress(p, static_cast<uint8_t>(Bits() | (1u << kLightBit))) && PC::ButtonsVisibility(p);
    UE_LOGI("[PC] host: the light breaker, which powers the PC, %s", on ? "is on" : lit ? "put on" : "NOT on");
}

int EnterPcOn(coop::net::Session& session, void* me, uint64_t t, int tab) {
    static int s_step = 0;
    static uint64_t s_at = 0;
    static std::shared_ptr<coop::director::BackgroundWalk> s_walk;
    if (s_step == 0) {
        if (t < 40000u) return 0;
        ue_wrap::laptop::EnsureResolved();
        void* const laptop = ue_wrap::laptop::Instance();
        const int32_t off = laptop ? R::FindPropertyOffset(R::ClassOf(laptop), L"Box") : -1;
        void* const box = off >= 0 ? *reinterpret_cast<void* const*>(static_cast<const char*>(laptop) + off) : nullptr;
        if (!box || !R::IsLive(box)) return 0;
        // The Box's own floor: the holder's ring is at the player's height, a floor above the rig's PC.
        const ue_wrap::FVector c = ue_wrap::engine::GetComponentLocation(box);
        s_walk = coop::director::StartBackgroundWalk(ue_wrap::FVector{c.X + 12.f, c.Y, c.Z + 18.f}, 30.f, 60);
        s_at = t;
        s_step = 1;
    } else if (s_step == 1) {
        if (s_walk && s_walk->state.load() == 0 && t < s_at + 70000u) return 0;
        s_walk.reset();
        LS::HolderStart(&tab, 1, -1);
        s_step = 2;
    } else if (s_step == 2) {
        LS::HolderTick(&session);
        if (LS::Done()) return -1;   // the holder abandoned: said by laptop_tab_drill
        if (LS::HolderDone()) s_step = 3;
    }
    return s_step == 3 ? 1 : 0;
}

void BreakerStep(coop::net::Session& session, bool host, uint64_t t) {
    auto& reg = coop::players::Registry::Get();
    void* const me = reg.Local();
    if (!me) return;
    if (host) HostStep(me, t);
    else if (reg.LocalPeerId() == 1) ClientStep(session, me, t);
}

}  // namespace coop::dev::entity_probe::detail
