// coop/dev/entity_probe_fixes.cpp -- part of entity_probe (see coop/dev/entity_probe.h): the wheelfix and pcclick arms. TEST-ONLY.

#include "coop/dev/director/director.h"
#include "coop/dev/director/stand_check.h"
#include "coop/dev/drill_chat.h"
#include "coop/dev/drill_hand.h"
#include "entity_probe_detail.h"   // co-located private header
#include "coop/net/session.h"
#include "coop/player/hand_item.h"
#include "coop/player/players_registry.h"
#include "coop/props/prop_act_state.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/fname_utils.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/desk/device_screen.h"
#include "ue_wrap/devices/laptop.h"
#include "ue_wrap/devices/laptop_widget.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_attach.h"
#include "ue_wrap/engine/engine_component.h"
#include "ue_wrap/engine/engine_skel_physics.h"
#include "ue_wrap/engine/engine_mainplayer.h"
#include "ue_wrap/engine/widget_state.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace coop::dev::entity_probe::detail {

namespace DC = coop::dev::drill_chat;
namespace E = ue_wrap::engine;
namespace R = ue_wrap::reflection;
namespace U = ue_wrap::umg;
namespace UL = ue_wrap::laptop_widget;

// The wheelfix arm (a player's report: another player's repair of a wheel changed nothing for the host). HOST, once both clients are
// ready: a loose wheel worn to 30 with two repairs left; T is each peer's first sight of that wear. T+3: slot 1 by the wheel, a
// toolbox in its hand, the fire key held until T+19. T+22: 100 on every peer. T+24: the host wears it to 31 with no repair left;
// T+28 slot 1 runs its toolboxFix itself, which the host must refuse and put back: T+34, 31 on every peer. T+36: one repair left, and
// the host's own toolboxFix; T+40: 100 on every peer. Each peer says its verdict. Red (every peer): wheel_fix_off.
bool WheelFixMode() { return ArmIs("wheelfix"); }

// The pcclick arm (a player's report: sometimes nothing on the computer can be clicked). HOST powers the PC and presses its power button. Slot 1 enters it, its own
// on-screen pointer is set before the screen and finds a tab button; then slot 2 walks up to where slot 1's camera is, and slot 1
// clicks that tab from behind slot 2's body: ten times as the mod leaves it, ten with the body stopping the pointer (none may work),
// ten with it let through. Then slot 1 leaves the PC and the body must stop the pointer again. Red: body_blocks_click. A click worked when the game changed the tab.
bool PcClickMode() { return ArmIs("pcclick"); }

namespace {

int32_t* IntOf(void* o, const wchar_t* name) {
    const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), name) : -1;
    return off >= 0 ? reinterpret_cast<int32_t*>(static_cast<uint8_t*>(o) + off) : nullptr;
}

void Wear(void* wheel, float durability, int32_t fixes) {
    SetFloat(wheel, L"durability", durability);
    if (int32_t* const f = IntOf(wheel, L"fixes")) *f = fixes;
    coop::prop_act_state::Changed(wheel);
}

bool RunFix(void* wheel, void* toolbox) {
    ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(wheel), L"toolboxFix"));
    return f.valid() && (!toolbox || f.Set<void*>(L"toolbox", toolbox)) && ue_wrap::Call(wheel, f) && f.Get<bool>(L"return");
}

bool StandBy(void* me, void* thing) {
    ue_wrap::FVector c{}, half{};
    if (!E::GetActorBounds(thing, true, c, half)) return false;
    const char* why = "";
    std::wstring what;
    for (float r = 80.f; r <= 170.f; r += 30.f)
        for (int k = 0; k < 12; ++k) {
            const float w = static_cast<float>(k) * 0.5236f;
            ue_wrap::FVector to{};
            if (coop::director::CheckedStand(me, {c.X + r * std::cos(w), c.Y + r * std::sin(w), c.Z}, c.Z, nullptr, &to, &why) &&
                AwSees(me, {to.X, to.Y, to.Z + 64.f}, c, thing, &what) && E::TeleportTo(me, to, ue_wrap::FRotator{}))
                return true;
        }
    UE_LOGW("[WFIX] no place by the wheel: %s; the last line met '%ls'", why, what.c_str());
    return false;
}

}  // namespace

void WheelFixStep(coop::net::Session& session, bool host, uint64_t t) {
    static uint64_t s_born = 0, s_t0 = 0, s_nextLook = 0;
    static void* s_wheel = nullptr;
    static int s_did = 0, s_bad = 0;
    auto& reg = coop::players::Registry::Get();
    void* const me = reg.Local();
    if (!me || t < 5000u) return;
    const unsigned slot = host ? 0u : reg.LocalPeerId();
    if (host && !s_born) {
        if (!session.IsSlotWorldReady(1) || !session.IsSlotWorldReady(2)) return;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_wheel = SpawnStamped(L"prop_atvWheel_C", {at.X + 120.f, at.Y, at.Z + 20.f});
        s_born = t;
        return;
    }
    if (!s_t0) {
        if (t < s_nextLook || (host && t < s_born + 8000u)) return;
        s_nextLook = t + 500u;
        if (host) {
            Wear(s_wheel, 30.f, 2);
        } else {
            s_wheel = nullptr;
            for (void* w : R::FindObjectsByClass(L"prop_atvWheel_C"))
                if (R::IsLive(w) && std::fabs(AwFloat(w, L"durability") - 30.f) < 0.5f) s_wheel = w;
            if (!s_wheel) return;
        }
        s_t0 = t;
        const int32_t* const f = IntOf(s_wheel, L"fixes");
        UE_LOGI("[WFIX] slot %u: T starts, the wheel's durability %.1f, repairs left %d", slot, AwFloat(s_wheel, L"durability"), f ? *f : -9);
    }
    if (!s_wheel || !R::IsLive(s_wheel)) return;
    const uint64_t T = t - s_t0;
    auto say = [&](const char* what, float want) {
        const float now = AwFloat(s_wheel, L"durability");
        const bool ok = std::fabs(now - want) < 0.5f;
        if (!ok) ++s_bad;
        UE_LOGI("[WFIX] slot %u, %s: durability %.1f, wanted %.0f, %s", slot, what, now, want, ok ? "PASS" : "FAIL");
    };
    if (slot == 1 && T >= 4000u && T < 19000u) {
        ue_wrap::FVector eye{}, c{}, half{};
        if (E::GetActorBounds(s_wheel, true, c, half) && E::ReadMainPlayerCameraLocation(me, eye))
            E::SetControlRotation(E::GetController(me), coop::director::LookAt(eye, c));
    }
    if (s_did == 0 && T >= 3000u) {
        s_did = 1;
        if (slot != 1) return;
        const bool stood = StandBy(me, s_wheel);
        const bool held = coop::dev::drill_hand::TakeIntoHandNow(L"toolbox", L"prop_toolbox_C");
        if (int32_t* const f = IntOf(coop::hand_item::LocalHandActor(), L"fixes")) *f = 10;
        UE_LOGI("[WFIX] slot 1: by the wheel (ok=%d), a toolbox in hand (ok=%d)", stood ? 1 : 0, held ? 1 : 0);
    } else if (s_did == 1 && T >= 6000u) {
        s_did = 2;
        if (slot == 1) AwHand(me, L"playerHandUse_LMB");
    } else if (s_did == 2 && T >= 19000u) {
        s_did = 3;
        if (slot == 1) AwHand(me, L"playerHandRelease_LMB");
    } else if (s_did == 3 && T >= 22000u) {
        s_did = 4;
        say("a client's repair", 100.f);
    } else if (s_did == 4 && T >= 24000u) {
        s_did = 5;
        if (host) Wear(s_wheel, 31.f, 0);
    } else if (s_did == 5 && T >= 28000u) {
        s_did = 6;
        if (slot != 1) return;
        const float was = AwFloat(s_wheel, L"durability");
        const bool ran = RunFix(s_wheel, coop::hand_item::LocalHandActor());
        UE_LOGI("[WFIX] slot 1: its own toolboxFix on a wheel with no repair left (ran=%d): %.1f -> %.1f here", ran ? 1 : 0, was,
                AwFloat(s_wheel, L"durability"));
    } else if (s_did == 6 && T >= 34000u) {
        s_did = 7;
        say("a refused repair", 31.f);
    } else if (s_did == 7 && T >= 36000u) {
        s_did = 8;
        if (host) {
            Wear(s_wheel, 31.f, 1);
            RunFix(s_wheel, nullptr);
        }
    } else if (s_did == 8 && T >= 40000u) {
        s_did = 9;
        say("the host's own repair", 100.f);
        UE_LOGI("rig: VERDICT wheelfix %s -- slot %u: %d of 3 readings wrong", s_bad ? "FAIL" : "PASS", slot, s_bad);
        ArmDone();
    }
}

namespace {

void* PointerOf(void* body) {
    const int32_t off = body ? R::FindPropertyOffset(R::ClassOf(body), L"WidgetInteraction") : -1;
    void* const c = off >= 0 ? *reinterpret_cast<void* const*>(static_cast<const uint8_t*>(body) + off) : nullptr;
    return c && R::IsLive(c) ? c : nullptr;
}

int ByteOf(void* o, const wchar_t* name) {
    const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), name) : -1;
    return off >= 0 ? static_cast<const uint8_t*>(o)[off] : -1;
}

constexpr uint8_t kPointerChannel = 4;   // ECC_Camera, the pointer's own trace

void Answer(const std::vector<void*>& parts, uint8_t response) {
    for (void* c : parts)
        if (R::IsLive(c)) E::SetCollisionResponseToChannel(c, kPointerChannel, response);
}

// How many of the parts stop the pointer.
int SayAnswers(const std::vector<void*>& parts, const char* when) {
    int blocks = 0;
    for (void* c : parts) {
        const int is = R::IsLive(c) ? E::GetCollisionResponseToChannel(c, kPointerChannel) : -1;
        if (is == 2) ++blocks;
        UE_LOGI("[PCCLICK] %s, '%ls' of slot 2's body answers the pointer %d (2 stops it)", when, R::ToString(R::NameOf(c)).c_str(), is);
    }
    return blocks;
}

ue_wrap::FVector Axis(void* comp, const wchar_t* fn) {
    ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(comp), fn));
    return f.valid() && ue_wrap::Call(comp, f) ? f.Get<ue_wrap::FVector>(L"ReturnValue") : ue_wrap::FVector{};
}

bool Place(void* pointer, const ue_wrap::FVector& from, const ue_wrap::FVector& at) {
    ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(pointer), L"K2_SetWorldLocationAndRotation"));
    return f.valid() && f.Set(L"NewLocation", from) && f.Set(L"NewRotation", coop::director::LookAt(from, at)) && f.Set<bool>(L"bTeleport", true) &&
           ue_wrap::Call(pointer, f);
}

bool Key(void* pointer, const wchar_t* fn) {
    ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(pointer), fn));
    return f.valid() && f.Set(L"Key", ue_wrap::fname_utils::StringToFName(L"LeftMouseButton")) && ue_wrap::Call(pointer, f);
}

void* HitScreen(void* pointer) {
    ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(pointer), L"GetHoveredWidgetComponent"));
    return f.valid() && ue_wrap::Call(pointer, f) ? f.Get<void*>(L"ReturnValue") : nullptr;
}

bool OverSomething(void* pointer) {
    ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(pointer), L"IsOverInteractableWidget"));
    return f.valid() && ue_wrap::Call(pointer, f) && f.Get<bool>(L"ReturnValue");
}

void* HoveredTabButton() {
    for (void* b : R::FindObjectsByClass(L"Button")) {
        bool on = false;
        if (R::IsLive(b) && U::WidgetIsHovered(b, on) && on && R::ToString(R::NameOf(b)).find(L"tab") != std::wstring::npos) return b;
    }
    return nullptr;
}

struct Tally {
    int clicks = 0, worked = 0, held = 0, ticks = 0, hovered = 0;
};

}  // namespace

void PcClickStep(coop::net::Session& session, bool host, uint64_t t) {
    static int s_step = 0, s_cell = 0, s_wait = 0, s_mode = 0, s_base = 0, s_calib = 0;
    static void* s_button = nullptr;
    static void* s_screen = nullptr;
    static int s_way = 0, s_over = 0;
    static float s_dist = 20.f;
    constexpr float kWays[] = {20.f, 6.f, 50.f, 2.f, -20.f, -6.f, -50.f};   // cm before the screen, then behind it
    static ue_wrap::FVector s_at{}, s_from{}, s_c{}, s_n{}, s_r{}, s_u{}, s_ext{};
    static Tally s_tally[3];
    constexpr int kSide = 30, kClicks = 10;
    void* const me = coop::players::Registry::Get().Local();
    if (!me || s_step == 9) return;
    if (host) {
        PowerThePc(me, t);
        static bool s_booted = false;
        ue_wrap::laptop::PowerState power;
        if (!s_booted && t >= 24000u && ue_wrap::laptop::EnsureResolved() && ue_wrap::laptop::ReadPower(power) && power.powered) {
            void* const pc = ue_wrap::laptop::Instance();   // its own power button, as the player's press ends in it
            ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(pc), L"actionOptionIndex"));
            s_booted = f.valid() && f.Set<void*>(L"player", me) && f.Set<uint8_t>(L"action", 8) && (power.isOpened || ue_wrap::Call(pc, f));
            UE_LOGI("[PCCLICK] host: the PC's power button (was on=%d, ran=%d)", power.isOpened ? 1 : 0, s_booted ? 1 : 0);
        }
        if (DC::PollDue() && DC::SeenHas("[PCCLICK] over")) ArmDone();
        return;
    }
    if (coop::players::Registry::Get().LocalPeerId() == 2) {
        static std::shared_ptr<coop::director::BackgroundWalk> s_walk;
        static uint64_t s_until = 0;
        static ue_wrap::FVector s_to{};
        std::string rest;
        if (s_step == 0 && DC::PollDue() && DC::SeenRestOf("[PCCLICK] come ", &rest)) {
            if (std::sscanf(rest.c_str(), "%f %f %f", &s_to.X, &s_to.Y, &s_to.Z) != 3) return;
            s_walk = coop::director::StartBackgroundWalk({s_to.X - 31.f, s_to.Y, s_to.Z}, 30.f, 30);   // the floor slot 1 stands on
            s_until = t + 32000u;
            s_step = 1;
        } else if (s_step == 1 && (t >= s_until || (s_walk && s_walk->state.load() != 0))) {
            s_walk = coop::director::StartBackgroundWalk(s_to, 5.f, 4, false, nullptr, true, true);   // and on, against the desk
            s_until = t + 6000u;
            s_step = 2;
        } else if (s_step == 2 && (t >= s_until || (s_walk && s_walk->state.load() != 0))) {
            ue_wrap::FVector at{};
            E::TryGetActorLocation(me, at);
            UE_LOGI("[PCCLICK] slot 2 came to (%.0f,%.0f,%.0f)", at.X, at.Y, at.Z);
            s_walk.reset();
            DC::Say("[PCCLICK] there");
            s_step = 9;
        }
        return;
    }
    if (coop::players::Registry::Get().LocalPeerId() != 1) return;
    static ue_wrap::FVector s_cam{};
    static std::vector<void*> s_parts;
    auto end = [&](const char* outcome, const char* why) {
        s_step = 9;
        UE_LOGI("rig: VERDICT pcclick %s -- %s; as the mod leaves the body %d/%d clicks worked (hovered %d/%d ticks), the body stopping it %d/%d (%d/%d), "
                "let through %d/%d (%d/%d)", outcome, why, s_tally[0].worked, s_tally[0].clicks, s_tally[0].hovered, s_tally[0].ticks,
                s_tally[1].worked, s_tally[1].clicks, s_tally[1].hovered, s_tally[1].ticks, s_tally[2].worked, s_tally[2].clicks,
                s_tally[2].hovered, s_tally[2].ticks);
        DC::Say("[PCCLICK] over");
    };
    void* const pointer = PointerOf(me);
    if (s_step == 0) {
        const int in = EnterPcOn(session, me, t, 1);
        if (in < 0) end("INVALID", "the client did not enter the PC");
        if (in <= 0 || !pointer) return;
        ue_wrap::laptop::PowerState power;
        if (!ue_wrap::laptop::ReadPower(power) || !power.isOpened) return end("INVALID", "the PC was not started on this peer");
        for (void* b : R::FindObjectsByClass(L"mainPlayer_C")) {
            void* const p = PointerOf(b);
            const int32_t* const user = IntOf(p, L"VirtualUserIndex");
            const int32_t* const finger = IntOf(p, L"PointerIndex");
            if (p) UE_LOGI("[PCCLICK] a body (mine=%d, another player's=%d): its pointer ticks=%d, source %d, virtual user %d, pointer %d", b == me ? 1 : 0,
                           coop::players::Registry::Get().IsPuppet(b) ? 1 : 0, E::IsComponentTickEnabled(p) ? 1 : 0, ByteOf(p, L"InteractionSource"),
                           user ? *user : -1, finger ? *finger : -1);
        }
        ue_wrap::laptop::EnsureResolved();
        void* const laptop = ue_wrap::laptop::Instance();
        const int32_t off = laptop ? R::FindPropertyOffset(R::ClassOf(laptop), L"screen") : -1;
        void* const screen = off >= 0 ? *reinterpret_cast<void* const*>(static_cast<const uint8_t*>(laptop) + off) : nullptr;
        if (!screen || !E::TryGetComponentBounds(screen, s_c, s_ext)) return end("INVALID", "the PC's screen was not found");
        s_n = Axis(screen, L"GetForwardVector");
        s_r = Axis(screen, L"GetRightVector");
        s_u = Axis(screen, L"GetUpVector");
        const int32_t src = R::FindPropertyOffset(R::ClassOf(pointer), L"InteractionSource");
        if (src < 0) return end("INVALID", "the pointer's source was not found");
        static_cast<uint8_t*>(pointer)[src] = 0;   // World: along the pointer's own forward, so no person's mouse is needed
        s_screen = screen;
        UE_LOGI("[PCCLICK] the screen at (%.1f,%.1f,%.1f), half (%.1f,%.1f,%.1f), out (%.2f,%.2f,%.2f), up (%.2f,%.2f,%.2f)", s_c.X, s_c.Y, s_c.Z,
                s_ext.X, s_ext.Y, s_ext.Z, s_n.X, s_n.Y, s_n.Z, s_u.X, s_u.Y, s_u.Z);
        s_step = 4;
        s_wait = 0;
        return;
    }
    if (!pointer) return;
    if (s_step == 4) {   // which way the pointer meets the screen
        if (s_wait > 0) {
            Place(pointer, s_from, s_c);
            if (--s_wait) return;
            void* const hit = HitScreen(pointer);
            UE_LOGI("[PCCLICK] from %.0f cm the pointer meets '%ls' (the screen=%d), source %d", s_dist,
                    hit ? R::ToString(R::NameOf(hit)).c_str() : L"nothing", hit == s_screen ? 1 : 0, ByteOf(pointer, L"InteractionSource"));
            if (hit != s_screen) {
                const ue_wrap::FVector at = E::GetComponentLocation(pointer), out = Axis(pointer, L"GetForwardVector");
                const int channel = ByteOf(pointer, L"TraceChannel");
                UE_LOGI("[PCCLICK]   asked (%.1f,%.1f,%.1f), the pointer is at (%.1f,%.1f,%.1f) facing (%.2f,%.2f,%.2f), reach %.0f, channel %d, ticks=%d; "
                        "the screen visible=%d, collision %d, its answer to the channel %d", s_from.X, s_from.Y, s_from.Z, at.X, at.Y, at.Z, out.X, out.Y,
                        out.Z, AwFloat(pointer, L"InteractionDistance"), channel, E::IsComponentTickEnabled(pointer) ? 1 : 0,
                        E::IsComponentVisible(s_screen) ? 1 : 0, E::GetComponentCollisionEnabled(s_screen),
                        channel >= 0 ? E::GetCollisionResponseToChannel(s_screen, static_cast<uint8_t>(channel)) : -1);
            }
            if (hit == s_screen) {
                s_step = 1;
                return;
            }
        }
        if (s_way >= static_cast<int>(sizeof kWays / sizeof kWays[0])) return end("INVALID", "the pointer never met the screen");
        s_dist = kWays[s_way++];
        s_from = {s_c.X + s_n.X * s_dist, s_c.Y + s_n.Y * s_dist, s_c.Z + s_n.Z * s_dist};
        s_wait = 5;
        Place(pointer, s_from, s_c);
        return;
    }
    if (s_step == 1) {   // the grid over the screen, until a tab button is under the pointer
        if (s_wait > 0) {
            Place(pointer, s_from, s_at);
            if (--s_wait) return;
            const bool over = OverSomething(pointer);
            if (over && s_over++ % 40 == 0) UE_LOGI("[PCCLICK] something to click at cell %d", s_cell - 1);
            if (over && (s_button = HoveredTabButton()) != nullptr) {
                UE_LOGI("[PCCLICK] the pointer is over '%ls' at cell %d", R::ToString(R::NameOf(s_button)).c_str(), s_cell - 1);
                s_step = 2;
                return;
            }
        }
        if (s_cell >= kSide * kSide) return end("INVALID", "no tab button was found under the pointer");
        auto half = [&](const ue_wrap::FVector& a) {
            return std::fabs(a.X) * s_ext.X + std::fabs(a.Y) * s_ext.Y + std::fabs(a.Z) * s_ext.Z;
        };
        const float a = (static_cast<float>(s_cell % kSide) + 0.5f) * 2.f / kSide - 1.f, b = 1.f - (static_cast<float>(s_cell / kSide) + 0.5f) * 2.f / kSide;
        const float x = a * half(s_r), y = b * half(s_u);
        s_at = {s_c.X + s_r.X * x + s_u.X * y, s_c.Y + s_r.Y * x + s_u.Y * y, s_c.Z + s_r.Z * x + s_u.Z * y};
        s_from = {s_at.X + s_n.X * s_dist, s_at.Y + s_n.Y * s_dist, s_at.Z + s_n.Z * s_dist};
        ++s_cell;
        s_wait = 3;
        Place(pointer, s_from, s_at);
        return;
    }
    if (s_step == 5) {   // slot 2 asked over, once it is in the game
        coop::RemotePlayer* const two = coop::players::Registry::Get().Puppet(2);
        if (!two || !two->valid() || !E::ReadMainPlayerCameraLocation(me, s_cam)) return;
        ue_wrap::FVector mine{};
        E::TryGetActorLocation(me, mine);
        char line[96];
        std::snprintf(line, sizeof line, "[PCCLICK] come %.0f %.0f %.0f", s_cam.X, s_cam.Y, mine.Z);
        UE_LOGI("[PCCLICK] the camera is at (%.0f,%.0f,%.0f), the body at (%.0f,%.0f,%.0f); slot 2 is asked over", s_cam.X, s_cam.Y, s_cam.Z, mine.X,
                mine.Y, mine.Z);
        DC::Say(line);
        s_step = 6;
        s_wait = 0;
        return;
    }
    if (s_step == 7) {   // out of the screen: the body's own answers are back
        if (++s_wait < 60) return;
        const bool out = ue_wrap::device_screen::ReadActiveInterface(me) == nullptr;
        const int blocks = SayAnswers(s_parts, "after the screen");
        if (!out || s_parts.size() != 2) return end("INVALID", "slot 1 did not leave the PC, or the body's parts were not found");
        if (s_tally[1].worked || s_tally[2].worked != kClicks) return end("INVALID", "the body did not stop the pointer, or the button was not reached");
        const bool ok = s_tally[0].worked == kClicks && blocks == 2;
        return end(ok ? "PASS" : "FAIL", ok ? "another player's body stops no click, and stops the pointer again after the screen"
                                            : "another player's body stopped a click, or its answer did not come back");
    }
    if (s_step == 6) {
        if (!DC::PollDue() || !DC::SeenHas("[PCCLICK] there")) return;
        if (++s_wait < 4) return;   // its last pose arrives
        s_wait = 0;
        E::ReadMainPlayerCameraLocation(me, s_cam);
        // The pointer stands behind slot 2's body, on the line from the button through its middle: the desk keeps it beside the camera.
        coop::RemotePlayer* const two = coop::players::Registry::Get().Puppet(2);
        if (!two || !two->valid()) return end("INVALID", "slot 2 left");
        ue_wrap::FVector at{};
        E::TryGetActorLocation(two->GetActor(), at);
        UE_LOGI("[PCCLICK] slot 2's body at (%.0f,%.0f,%.0f), the camera at (%.0f,%.0f,%.0f)", at.X, at.Y, at.Z, s_cam.X, s_cam.Y, s_cam.Z);
        if (std::fabs(at.X - s_cam.X) > 80.f || std::fabs(at.Y - s_cam.Y) > 80.f) return end("INVALID", "slot 2 did not come to the PC");
        at.Z -= 40.f;
        s_from = {2.f * at.X - s_at.X, 2.f * at.Y - s_at.Y, 2.f * at.Z - s_at.Z};
        for (const wchar_t* name : {L"CapsuleComponent", L"Mesh"})
            if (void** const part = ProbeRef(two->GetActor(), name); part && *part) s_parts.push_back(*part);
        SayAnswers(s_parts, "in the screen");
        s_step = 3;
        return;
    }
    // Clicks, 14 ticks each: a base tab written, the press at 5, the release at 10, the tab read at 13. The first two find a base tab the
    // button leaves.
    Place(pointer, s_from, s_at);
    void* const w = UL::Widget();
    const int k = s_wait++;
    bool hovered = false, pressed = false;
    U::WidgetIsHovered(s_button, hovered);
    Tally& tally = s_tally[s_mode];
    if (s_step == 3) {
        ++tally.ticks;
        if (hovered) ++tally.hovered;
    }
    if (k == 0) UL::WriteTab(w, s_base);
    if (k == 5) Key(pointer, L"PressPointerKey");
    if (k == 10) {
        U::ButtonIsPressed(s_button, pressed);
        if (s_step == 3 && pressed && hovered) ++tally.held;
        Key(pointer, L"ReleasePointerKey");
    }
    if (k < 13) return;
    s_wait = 0;
    int tab = -1;
    UL::ReadTab(w, tab);
    const bool worked = tab >= 0 && tab != s_base;
    if (s_step == 2) {
        if (worked) {
            s_step = 5;
            UE_LOGI("[PCCLICK] the button's tab is %d, from %d", tab, s_base);
        } else if (++s_calib == 1) {
            s_base = 1;
        } else {
            end("INVALID", "the button changed no tab");
        }
        return;
    }
    ++tally.clicks;
    if (worked) ++tally.worked;
    if (tally.clicks < kClicks) return;
    if (++s_mode < 3) {
        Answer(s_parts, s_mode == 1 ? 2 : 0);
        return;
    }
    s_mode = 2;
    Answer(s_parts, 0);
    ue_wrap::device_screen::ForceExitInterface(me);
    s_step = 7;
    s_wait = 0;
}

}  // namespace coop::dev::entity_probe::detail
