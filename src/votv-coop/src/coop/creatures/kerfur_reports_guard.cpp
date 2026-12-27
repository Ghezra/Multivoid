// coop/creatures/kerfur_reports_guard.cpp -- see coop/creatures/kerfur_reports_guard.h.
//
// 0.9.0n kerfurOmega_C. `move` in state 4: with a disc held, clears `doneDishes` and calls `doTask`; without one, takes
// the main player's held disc, then does the same. `doTask`: `findTask` (a required dish of the save's task not yet in
// `doneDishes`); none left sets state 0 and calls `move`, else walks to the dish, whose montage's completion adds the
// dish's report to `floppyData`, takes one off `floppyReadwrites` and calls `doTask` again. The idle walk's failure
// handlers call `move` again after a short delay, whatever the state has become.

#include "coop/creatures/kerfur_reports_guard.h"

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
constexpr int kTagMove = 0x4B524701;    // 'KRG' 1
constexpr int kTagDoTask = 0x4B524702;  // 'KRG' 2
constexpr uint8_t kStateReports = 4;

N::Session* g_session = nullptr;
bool g_watched = false;
std::unordered_map<void*, int32_t> g_running;  // HOST: an Omega whose get-reports chain runs, by its object index
uint32_t g_restartsRefused = 0;

bool Running(N::Role role) { return g_session && g_session->running() && g_session->role() == role; }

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
    if (Running(N::Role::Host)) g_running[c.object] = R::InternalIndexOf(c.object);
    return sg::Verdict::Run;
}

}  // namespace

void Install(N::Session* session) {
    g_session = session;
    if (g_watched) return;
    g_watched = true;
    if (!sg::WatchName(kRowMove, kTagMove, &OnMovePre, nullptr) ||
        !sg::WatchName(kRowDoTask, kTagDoTask, &OnDoTaskPre, nullptr))
        UE_LOGE("kerfur_reports_guard: a watch on the Omega's move or doTask was refused");
}

void OnDisconnect() {
    if (g_restartsRefused) UE_LOGI("kerfur_reports_guard: session end -- second chains refused %u", g_restartsRefused);
    g_restartsRefused = 0;
    g_running.clear();
}

}  // namespace coop::kerfur_reports_guard
