// coop/creatures/kerfur_reports_guard.cpp -- see coop/creatures/kerfur_reports_guard.h.
//
// 0.9.0n kerfurOmega_C. `move` in state 4: with a disc held, clears `doneDishes` and calls `doTask`; without one, takes
// the main player's held disc, then does the same. `doTask`: `findTask` (a required dish of the save's task not yet in
// `doneDishes`); none left sets state 0 and calls `move`, else walks to the dish, whose montage's completion adds the
// dish's report to `floppyData`, takes one off `floppyReadwrites` and calls `doTask` again. The idle walk's failure
// handlers call `move` again after a short delay, whatever the state has become.

#include "coop/creatures/kerfur_reports_guard.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/net/session.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/facts/function_row.h"

#include <cstdint>
#include <cstring>
#include <unordered_map>

namespace coop::kerfur_reports_guard {
namespace {

namespace N  = coop::net;
namespace R  = ue_wrap::reflection;
namespace sg = ue_wrap::script_gate;

UE_FACT_FN(kRowMove, "kerfur_reports_guard", L"kerfurOmega_C", L"move", Declared);
UE_FACT_FN(kRowDoTask, "kerfur_reports_guard", L"kerfurOmega_C", L"doTask", Declared);
UE_FACT_FN(kRowToss, "kerfur_reports_guard", L"kerfurOmega_C", L"OnNotifyBegin_7AC3DD824D2A2EBB4E59308080CEAB45",
           Declared);
constexpr int kTagMove = 0x4B524701;    // 'KRG' 1
constexpr int kTagDoTask = 0x4B524702;  // 'KRG' 2
constexpr int kTagToss = 0x4B524703;    // 'KRG' 3
constexpr uint8_t kStateReports = 4;

N::Session* g_session = nullptr;
bool g_watched = false, g_settled = false;
std::unordered_map<void*, int32_t> g_running;  // HOST: an Omega whose get-reports chain runs, by its object index
uint32_t g_restartsRefused = 0, g_copyTasksRefused = 0, g_copyMovesRefused = 0, g_copyTossesRefused = 0;

bool Running(N::Role role) { return g_session && g_session->running() && g_session->role() == role; }

// [dev] kerfur_reports_guard_off, the red arm: a client's copy is let run get-reports as the game would.
bool CopyGuardOff() {
    static const bool s_off = coop::config::ResolveFlag(::coop::config_registry::rows::kerfur_reports_guard_off);
    return s_off;
}

template <typename T>
bool ReadField(void* o, const wchar_t* name, T& out) {
    const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), name) : -1;
    if (off < 0) return false;
    std::memcpy(&out, static_cast<const char*>(o) + off, sizeof(T));
    return true;
}

bool Tracked(void* o) {
    const auto it = g_running.find(o);
    return it != g_running.end() && it->second == R::InternalIndexOf(o);
}

sg::Verdict OnMovePre(const sg::Call& c) {
    if (c.tag != kTagMove || !c.object) return sg::Verdict::Run;
    uint8_t state = 0;
    bool hasFloppy = false;
    if (!ReadField(c.object, L"state", state) || !ReadField(c.object, L"hasFloppy", hasFloppy)) return sg::Verdict::Run;
    // CLIENT: a copy's get-reports `move` would take this player's held disc and start the copy's own chain.
    if (Running(N::Role::Client)) {
        if (state != kStateReports || CopyGuardOff()) return sg::Verdict::Run;
        if (++g_copyMovesRefused <= 2)
            UE_LOGI("kerfur_reports_guard: CLIENT its Omega copy's get-reports move refused -- the host's Omega has the disc");
        return sg::Verdict::Cancel;
    }
    if (!Running(N::Role::Host)) return sg::Verdict::Run;
    if (state != kStateReports) {
        g_running.erase(c.object);   // the chain ended (its last doTask set state 0), or another verb took over
        return sg::Verdict::Run;
    }
    if (!hasFloppy || !Tracked(c.object)) return sg::Verdict::Run;
    if (++g_restartsRefused <= 4)
        UE_LOGI("kerfur_reports_guard: HOST a second get-reports chain on Omega %p refused -- its running one goes on",
                c.object);
    return sg::Verdict::Cancel;
}

sg::Verdict OnDoTaskPre(const sg::Call& c) {
    if (c.tag != kTagDoTask || !c.object) return sg::Verdict::Run;
    if (Running(N::Role::Client) && !CopyGuardOff()) {
        if (++g_copyTasksRefused <= 2)
            UE_LOGI("kerfur_reports_guard: CLIENT its Omega copy's task refused -- the host's Omega does it");
        return sg::Verdict::Cancel;
    }
    if (Running(N::Role::Host)) g_running[c.object] = R::InternalIndexOf(c.object);
    return sg::Verdict::Run;
}

// CLIENT: a copy's toss would spawn a disc of its own here; the host's Omega tosses the one disc, which the prop lanes
// carry to every player.
sg::Verdict OnTossPre(const sg::Call& c) {
    if (c.tag != kTagToss || !Running(N::Role::Client) || CopyGuardOff()) return sg::Verdict::Run;
    if (++g_copyTossesRefused <= 2)
        UE_LOGI("kerfur_reports_guard: CLIENT its Omega copy's disc toss refused -- the host's Omega tosses it");
    return sg::Verdict::Cancel;
}

}  // namespace

void Install(N::Session* session) {
    g_session = session;
    if (g_watched) return;
    g_watched = true;
    if (!sg::WatchName(kRowMove, kTagMove, &OnMovePre, nullptr) ||
        !sg::WatchName(kRowDoTask, kTagDoTask, &OnDoTaskPre, nullptr) ||
        !sg::WatchName(kRowToss, kTagToss, &OnTossPre, nullptr))
        UE_LOGE("kerfur_reports_guard: a watch on the Omega's move, doTask or disc toss was refused");
}

void Tick() {
    if (!g_watched || g_settled) return;
    sg::ResolvePendingNames();
    if (!sg::NameWatchSettled(kRowMove, kTagMove) || !sg::NameWatchSettled(kRowDoTask, kTagDoTask) ||
        !sg::NameWatchSettled(kRowToss, kTagToss))
        return;
    g_settled = true;
    if (sg::NameWatchLive(kRowMove, kTagMove) && sg::NameWatchLive(kRowDoTask, kTagDoTask) &&
        sg::NameWatchLive(kRowToss, kTagToss))
        UE_LOGI("kerfur_reports_guard: the watches on the Omega's move, doTask and disc toss are live");
    else
        UE_LOGE("kerfur_reports_guard: a watch is not live (move %d, doTask %d, toss %d) -- an Omega's get-reports "
                "may read each dish twice", sg::NameWatchLive(kRowMove, kTagMove) ? 1 : 0,
                sg::NameWatchLive(kRowDoTask, kTagDoTask) ? 1 : 0, sg::NameWatchLive(kRowToss, kTagToss) ? 1 : 0);
}

void OnDisconnect() {
    if (g_restartsRefused || g_copyTasksRefused || g_copyMovesRefused || g_copyTossesRefused)
        UE_LOGI("kerfur_reports_guard: session end -- second chains refused %u; a copy's tasks refused %u, moves %u, "
                "tosses %u", g_restartsRefused, g_copyTasksRefused, g_copyMovesRefused, g_copyTossesRefused);
    g_restartsRefused = g_copyTasksRefused = g_copyMovesRefused = g_copyTossesRefused = 0;
    g_running.clear();
}

}  // namespace coop::kerfur_reports_guard
