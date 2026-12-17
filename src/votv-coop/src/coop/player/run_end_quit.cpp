// coop/player/run_end_quit.cpp -- the quit half of coop/player/run_end_travel (see its header).
//
// The game ends a run a second way, by closing itself: lib_C::End calls QuitGame, and about thirty blueprints call one or
// the other (the birch, the fridge, the map's borders, the black orb, the screaming corpse, the Dry Throngler, the locker
// looker, two wisps, the unwise Ariral, the Kerfur Omega, the prying crowbar). In a session that quit took a client out of
// it, or every player with the host. Each is judged as a run-ending travel is: the pause menu's own is let through, a
// peer's puppet's is refused with nothing revived, and any other is refused and answered with the revive. End is a
// script-body watch here; QuitGame, a native call, is coop/player/level_visit's hook, which asks RefuseQuit when no visit
// is under way. The red (quit_refuse_off) lets every quit through.

#include "coop/player/run_end_travel.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/player/death_revive.h"
#include "coop/player/level_visit.h"
#include "coop/player/players_registry.h"
#include "coop/player/run_end_deliver.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/script_gate.h"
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

// lib_C::End's author is its __WorldContext, the blueprint that asked. A visit's own End is coop/player/level_visit's.
sg::Verdict OnEndPre(const sg::Call& c) {
    if (coop::level_visit::Visiting()) return sg::Verdict::Run;
    static R::ParamOffset sCtx(L"__WorldContext");
    const int32_t at = c.function ? sCtx.Of(c.function) : -1;
    void* author = nullptr;
    if (at >= 0 && c.locals) std::memcpy(&author, c.locals + at, sizeof(author));
    return RefuseQuit(author, L"lib_C::End") ? sg::Verdict::Cancel : sg::Verdict::Run;
}

}  // namespace

bool RefuseQuit(void* author, const wchar_t* via) {
    g_quits.fetch_add(1, std::memory_order_relaxed);
    if (QuitRefuseOff()) return false;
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
