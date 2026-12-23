// coop/dev/quit_drill.cpp -- see coop/dev/quit_drill.h.

#include "coop/dev/quit_drill.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/dev/drill_chat.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/run_end_travel.h"
#include "coop/session/host_world_settle.h"
#include "coop/session/net_pump.h"
#include "coop/session/rig_verdict.h"
#include "coop/session/world_load_episode.h"

#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/engine/ui_menu.h"
#include "ue_wrap/world/world_singleton.h"

#include <windows.h>

#include <cstdint>
#include <string>

namespace coop::dev::quit_drill {
namespace {

namespace R  = ue_wrap::reflection;
namespace DC = coop::dev::drill_chat;
namespace RV = coop::rig_verdict;

constexpr const char* kHead     = "[QUIT] ";
constexpr uint64_t    kBoundMs  = 90000;  // any step to its event; past it the run says INVALID
constexpr uint32_t    kAfterTicks = 240;  // a refused quit to the client's word that it still runs

bool Enabled() {
    static const bool on = coop::config::ResolveFlag(::coop::config_registry::rows::quit_drill);
    return on;
}

// The game's own ways of closing itself, run as a blueprint would, with the game mode as the author.
bool CallEnd() {
    void* const cdo = R::FindClassDefaultObject(L"lib_C");
    ue_wrap::ParamFrame f(cdo ? R::FindFunction(R::ClassOf(cdo), L"End") : nullptr);
    return f.valid() && f.Set<void*>(L"__WorldContext", ue_wrap::world_singleton::Gamemode()) && ue_wrap::Call(cdo, f);
}
bool CallQuit() {
    void* const cdo = R::FindClassDefaultObject(L"KismetSystemLibrary");
    ue_wrap::ParamFrame f(cdo ? R::FindFunction(R::ClassOf(cdo), L"QuitGame") : nullptr);
    return f.valid() && f.Set<void*>(L"WorldContextObject", ue_wrap::world_singleton::Gamemode()) && ue_wrap::Call(cdo, f);
}

// The Okay of the dialog the pause menu's Exit button raises.
bool PressExitOkay() {
    void* const menu = ue_wrap::ui_menu::PauseMenu();
    const int32_t off = menu ? R::FindPropertyOffset(R::ClassOf(menu), L"umg_exitConfirm") : -1;
    void* const dialog = off >= 0 ? *reinterpret_cast<void**>(static_cast<uint8_t*>(menu) + off) : nullptr;
    ue_wrap::ParamFrame f(dialog ? R::FindFunction(R::ClassOf(dialog),
        L"BndEvt__button_okay_K2Node_ComponentBoundEvent_1_OnButtonClickedEvent__DelegateSignature") : nullptr);
    return f.valid() && ue_wrap::Call(dialog, f);
}

enum class Step : uint8_t { Arm, End, Quit, Exit, Done };
Step     g_step = Step::Arm;
uint64_t g_stepMs = 0;
uint32_t g_ticks = 0;
bool     g_seenUp = false;

void Next(Step s) {
    g_step = s;
    g_stepMs = ::GetTickCount64();
    g_ticks = 0;
}
bool Expired() { return ::GetTickCount64() - g_stepMs > kBoundMs; }
void HostEnds(RV::Outcome o, const std::string& why) {
    UE_LOGI("%shost %s: %s", kHead, o == RV::Outcome::Pass ? "PASS" : o == RV::Outcome::Fail ? "FAIL" : "INVALID", why.c_str());
    RV::Say("quit", o, "%s", why.c_str());
    Next(Step::Done);
}
void ClientSays(const std::string& what) {
    UE_LOGI("%sclient: %s", kHead, what.c_str());
    DC::Say(std::string(kHead) + "c1 " + what);
}

// Slot 1's game is gone: what the Exit must do, and what no refused quit may.
void SlotGone() {
    if (g_step == Step::Exit)
        HostEnds(RV::Outcome::Pass, "a client's lib_C::End and QuitGame were both refused, and its own Exit closed its game");
    else
        HostEnds(RV::Outcome::Fail, std::string("slot 1 left the session at the ") + (g_step == Step::End ? "End" : "QuitGame"));
}

void HostTick(coop::net::Session* s) {
    if (g_step == Step::Arm) {
        if (!coop::host_world_settle::Settled() || !s->IsSlotWorldReady(1) || !DC::SeenHas(std::string(kHead) + "c1 ready")) {
            if (g_stepMs == 0) g_stepMs = ::GetTickCount64();
            if (Expired()) HostEnds(RV::Outcome::Invalid, "the client never became ready");
            return;
        }
        g_seenUp = true;
        DC::Say(std::string(kHead) + "host go");
        Next(Step::End);
        return;
    }
    // The client's game closing takes it out of the session: the host loses slot 1.
    if (g_seenUp && !s->IsSlotReady(1)) {
        SlotGone();
        return;
    }
    std::string rest;
    if (g_step == Step::End) {
        if (DC::SeenRestOf(std::string(kHead) + "c1 after end ", &rest)) Next(Step::Quit);
        else if (Expired()) HostEnds(RV::Outcome::Invalid, "the client never ran its End");
        return;
    }
    if (g_step == Step::Quit) {
        if (DC::SeenRestOf(std::string(kHead) + "c1 after quit ", &rest))
            Next(Step::Exit);
        else if (Expired()) HostEnds(RV::Outcome::Invalid, "the client never ran its QuitGame");
        return;
    }
    if (g_step == Step::Exit && Expired()) HostEnds(RV::Outcome::Fail, "the client pressed Exit and its game did not close");
}

std::string Counts() {
    namespace RET = coop::player::run_end_travel;
    return "seen=" + std::to_string(RET::QuitsSeen()) + " refused=" + std::to_string(RET::QuitsRefused());
}

void ClientTick() {
    switch (g_step) {
    case Step::Arm:
        if (!coop::net_pump::HasAnnouncedWorldReady() || !coop::players::Registry::Get().Local() ||
            coop::world_load_episode::InReconcileWindow())
            return;
        ClientSays("ready");
        Next(Step::End);
        return;
    case Step::End:
        if (!DC::SeenHas(std::string(kHead) + "host go")) return;
        if (g_ticks++ == 0) UE_LOGI("%sclient: lib_C::End ran=%d", kHead, CallEnd() ? 1 : 0);
        if (g_ticks < kAfterTicks) return;
        ClientSays("after end " + Counts());
        Next(Step::Quit);
        return;
    case Step::Quit:
        if (g_ticks++ == 0) UE_LOGI("%sclient: QuitGame ran=%d", kHead, CallQuit() ? 1 : 0);
        if (g_ticks < kAfterTicks) return;
        ClientSays("after quit " + Counts());
        Next(Step::Exit);
        return;
    case Step::Exit:
        if (g_ticks++ < kAfterTicks) return;
        UE_LOGI("%sclient: the Exit dialog's Okay ran=%d", kHead, PressExitOkay() ? 1 : 0);
        Next(Step::Done);
        return;
    default:
        return;
    }
}

}  // namespace

void Tick(coop::net::Session* s) {
    if (!Enabled() || !s || !s->running() || !s->connected() || g_step == Step::Done) return;
    if (s->role() == coop::net::Role::Host) HostTick(s);
    else if (coop::players::Registry::Get().LocalPeerId() == 1) ClientTick();
}

void OnDisconnect() {
    if (g_step == Step::Done) return;
    // The host's last client leaving ends the session before a tick can see slot 1 gone: judge it here.
    if (g_seenUp) {
        SlotGone();
        return;
    }
    g_step = Step::Arm;
    g_stepMs = 0;
    g_ticks = 0;
    g_seenUp = false;
}

}  // namespace coop::dev::quit_drill
