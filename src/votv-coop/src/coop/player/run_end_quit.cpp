// coop/player/run_end_quit.cpp -- the quit half of coop/player/run_end_travel (see its header).
//
// The game ends a run a second way, by closing itself: lib_C::End calls QuitGame, and about thirty blueprints call one or
// the other (the birch, the fridge, the map's borders, the black orb, the screaming corpse, the Dry Throngler, the locker
// looker, two wisps, the unwise Ariral, the Kerfur Omega, the prying crowbar). In a session that quit took a client out of
// it, or every player with the host. Each is judged as a run-ending travel is: a widget's is the player's own and is let
// through (the pause menu's Exit closes the game from its dialog, ui_exitConfirm_C, not from ui_menu_C), a
// peer's puppet's is refused with nothing revived, and any other is refused and answered with the revive. End is a
// script-body watch here; QuitGame, a native call, is coop/player/level_visit's hook, which asks RefuseQuit when no visit
// is under way. The red (quit_refuse_off) lets every quit through.
//
// The super physgun (prop_physgun_s_C) calls End from its own BeginPlay when the game mode's hasWeapon is false (no
// Sandbox, no dev key): the game closes rather than let the item exist. In a session that is no run ending: the item is
// removed on every copy, a chat line says why, and nobody is revived or moved. Its red (super_physgun_guard_off) judges it as any other quit.

#include "coop/player/run_end_travel.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/player/death_revive.h"
#include "coop/player/level_visit.h"
#include "coop/player/players_registry.h"
#include "coop/comms/chat_feed.h"
#include "coop/player/run_end_deliver.h"
#include "l10n/l10n.h"
#include "ue_wrap/core/game_thread.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/facts/function_row.h"

#include <atomic>
#include <cstring>
#include <string>

namespace coop::player::run_end_travel {
namespace {

namespace R  = ue_wrap::reflection;
namespace sg = ue_wrap::script_gate;

UE_FACT_FN(kRowEnd, "run_end_travel", L"lib_C", L"End", Declared);
constexpr int kEndTag = 0x52554551;  // 'RUEQ'

std::atomic<unsigned long long> g_quits{0}, g_quitsRefused{0};
bool g_endWatched = false;

bool QuitRefuseOff() {
    static const bool v = coop::config::ResolveFlag(coop::config_registry::rows::quit_refuse_off);
    return v;
}

// Does `obj`'s class chain reach a class of this name?
bool IsA(void* obj, const wchar_t* className) {
    void* c = obj ? R::ClassOf(obj) : nullptr;
    for (int hops = 0; c && hops < 16; ++hops, c = R::SuperStructOf(c))
        if (R::NameEquals(R::NameOf(c), className)) return true;
    return false;
}

// A super physgun the game refuses: its End is cancelled and the actor destroyed once the script body has returned (a
// destroy inside its own BeginPlay's VM frame would re-enter the interpreter). Every peer refuses it alike: the host's game
// mode is the session's. A client's destroy of a shared copy reaches the others by the destroy seam.
bool RefusedSuperPhysgun(void* author) {
    static const bool s_off = coop::config::ResolveFlag(coop::config_registry::rows::super_physgun_guard_off);
    if (s_off || !author || !R::IsLive(author) || R::ClassNameOf(author) != L"prop_physgun_s_C") return false;
    UE_LOGW("run_end_travel: the super physgun %p is not allowed in this game mode -- its quit is refused and the item "
            "removed; nobody is revived or moved", author);
    ue_wrap::game_thread::Post([author] {
        if (R::IsLive(author)) ue_wrap::engine::DestroyActor(author);
    });
    coop::chat_feed::Push(std::string(l10n::T("The Super Physgun is only allowed in Sandbox mode.")),
                          coop::chat_feed::Keep::Transient);
    return true;
}

// lib_C::End's author is its __WorldContext, the blueprint that asked. A visit's own End is coop/player/level_visit's.
sg::Verdict OnEndPre(const sg::Call& c) {
    if (coop::level_visit::Visiting()) return sg::Verdict::Run;
    static R::ParamOffset sCtx(L"__WorldContext");
    const int32_t at = c.function ? sCtx.Of(c.function) : -1;
    void* author = nullptr;
    if (at >= 0 && c.locals) std::memcpy(&author, c.locals + at, sizeof(author));
    if (RefusedSuperPhysgun(author)) return sg::Verdict::Cancel;
    return RefuseQuit(author, L"lib_C::End") ? sg::Verdict::Cancel : sg::Verdict::Run;
}

}  // namespace

bool RefuseQuit(void* author, const wchar_t* via) {
    g_quits.fetch_add(1, std::memory_order_relaxed);
    if (QuitRefuseOff()) return false;
    // The player's own quit, and the QuitGame of a lib_C::End that was already judged and let through.
    static const bool s_exitRed = coop::config::ResolveFlag(coop::config_registry::rows::quit_exit_red);
    if (!s_exitRed && (IsA(author, L"UserWidget") || IsA(author, L"lib_C"))) {
        UE_LOGI("run_end_travel: let %ls by %ls through (the player asked)", via, R::ClassNameOf(author).c_str());
        return false;
    }
    const bool diverted = coop::run_end_deliver::Divert(author);  // a client's ending run on the host's copy: sent there
    coop::run_end_deliver::Finish(author);  // an ending that loops on until a quit is ended here
    if (diverted) {
        g_quitsRefused.fetch_add(1, std::memory_order_relaxed);
        return true;
    }
    auto& reg = coop::players::Registry::Get();
    const std::wstring cls = author ? R::ClassNameOf(author) : std::wstring(L"?");
    if (author && author != reg.Local() && reg.IsPuppet(author)) {
        if (JudgeMenuTravel(author) == Judgement::RunNoSession) return false;
        g_quitsRefused.fetch_add(1, std::memory_order_relaxed);
        UE_LOGW("run_end_travel: REFUSED %ls authored by a peer's puppet -- its run did not end here", via);
        coop::death_revive::NotePeerPuppetRunEndCancelled();
        return true;
    }
    const Judgement v = JudgeMenuTravel(author);
    if (v != Judgement::Cancel) {
        if (v != Judgement::RunNoSession)
            UE_LOGI("run_end_travel: let %ls by %ls through (%s)", via, cls.c_str(),
                    v == Judgement::RunPlayerAsked ? "the player asked" : "no revive to answer it");
        return false;
    }
    const bool isLocalPawn = author && author == reg.Local();
    g_quitsRefused.fetch_add(1, std::memory_order_relaxed);
    UE_LOGW("run_end_travel: REFUSED %ls authored by %ls -- the game is closing itself to end the run and this is a coop "
            "session, so the game stays open and the player is revived in place", via, cls.c_str());
    coop::death_revive::NoteRunEndCancelled(author, cls.c_str(), isLocalPawn);
    return true;
}

void InstallQuitWatch() {
    if (g_endWatched) return;
    g_endWatched = sg::WatchName(kRowEnd, kEndTag, &OnEndPre, nullptr);
    if (g_endWatched) UE_LOGI("run_end_travel: watching lib_C::End -- a run the game ends by closing itself is judged too");
}

unsigned long long QuitsSeen() { return g_quits.load(std::memory_order_relaxed); }
unsigned long long QuitsRefused() { return g_quitsRefused.load(std::memory_order_relaxed); }

}  // namespace coop::player::run_end_travel
