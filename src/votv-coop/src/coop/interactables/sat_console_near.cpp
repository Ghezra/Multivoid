// coop/interactables/sat_console_near.cpp -- see coop/interactables/sat_console_near.h.

#include "coop/interactables/sat_console_near.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/player/players_registry.h"

#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/desk/sat_console.h"
#include "ue_wrap/facts/function_row.h"

#include <cstring>

namespace coop::sat_console_near {
namespace {

namespace R  = ue_wrap::reflection;
namespace SC = ue_wrap::sat_console;
namespace sg = ue_wrap::script_gate;

UE_FACT_FN(kRowIn, "sat_console_near", L"panel_SATconsole_C",
           L"BndEvt__updName_K2Node_ComponentBoundEvent_0_ComponentBeginOverlapSignature__DelegateSignature", Declared);
UE_FACT_FN(kRowOut, "sat_console_near", L"panel_SATconsole_C",
           L"BndEvt__panel_SATconsole_updName_K2Node_ComponentBoundEvent_1_ComponentEndOverlapSignature__DelegateSignature",
           Declared);
constexpr int kTagIn = 0x53434E49;   // 'SCNI'
constexpr int kTagOut = 0x53434E4F;  // 'SCNO'

Counts g_counts{};
bool g_installed = false;

// The player the event names, when it is a player: this machine's own, or a puppet.
void* Toucher(const sg::Call& c, bool& isPlayer) {
    static int32_t s_off = -2;
    if (s_off == -2) s_off = R::FindParamOffset(c.function, L"OtherActor");
    void* other = nullptr;
    if (s_off >= 0 && c.locals) std::memcpy(&other, c.locals + s_off, sizeof(other));
    isPlayer = other && R::IsLive(other) && R::ClassNameOf(other) == L"mainPlayer_C";
    return other;
}

bool Off() {
    // sat_near_off, the near arm's red: a puppet's step renames this machine's terminal, as before.
    static const bool s_off = coop::config::ResolveFlag(coop::config_registry::rows::sat_near_off);
    return s_off;
}

sg::Verdict OnPre(const sg::Call& c) {
    bool isPlayer = false;
    void* const who = Toucher(c, isPlayer);
    if (!isPlayer || who == coop::players::Registry::Get().Local()) return sg::Verdict::Run;
    ++g_counts.puppetSeen;
    if (Off()) return sg::Verdict::Run;
    ++g_counts.puppetRefused;
    return sg::Verdict::Cancel;
}

// This player stepped in: con() named the console on the terminal, which now shows that console's lines too.
void OnInPost(const sg::Call& c) {
    bool isPlayer = false;
    if (Off() || Toucher(c, isPlayer) != coop::players::Registry::Get().Local() || !isPlayer || !c.object) return;
    void* const term = SC::LocalTerminal();
    if (!term || SC::ReadUsed(term) == c.object || !SC::WriteUsed(term, c.object)) return;
    ++g_counts.localFollowed;
    UE_LOGI("sat_console_near: this player stepped up to console '%ls' -- the terminal shows it",
            SC::PanelName(c.object).c_str());
}

}  // namespace

void Install() {
    if (g_installed) return;
    g_installed = true;
    const bool in = sg::WatchName(kRowIn, kTagIn, OnPre, OnInPost);
    const bool out = sg::WatchName(kRowOut, kTagOut, OnPre, nullptr);
    if (!in || !out) {
        if (in) sg::UnwatchName(kRowIn, kTagIn, OnPre, OnInPost);
        if (out) sg::UnwatchName(kRowOut, kTagOut, OnPre, nullptr);
        UE_LOGW("sat_console_near: a console box watch did not register -- none kept, a puppet's step renames the terminal");
    }
}

Counts GetCounts() { return g_counts; }

}  // namespace coop::sat_console_near
