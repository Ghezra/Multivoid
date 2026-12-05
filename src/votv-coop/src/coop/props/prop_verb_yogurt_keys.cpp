// coop/props/prop_verb_yogurt_keys.cpp -- the prop verb lane's gamer yogurt, librarian candle and car keys' alarm.
//
// 0.9.0n prop_arirGamerYogur_C: its first action 4 opens it (`open`, and a rolled `cap`), each later one is an eat that
// spends one of its `uses`. A client's eat runs on its copy; its open is asked after (with its cap) and its fall of the
// count is asked as its own count-down; the sweep names all three (kind 38), redrawn by its own `set`.
// prop_librarian_C: a light (its attemptIgnite) burns it four to five minutes (`lig`, `secs`). A client's light is asked of
// the host, and the sweep names whether it burns and its seconds (kind 37), redrawn by its own `upd`.
// ATV_C::alarm: the car keys' locator (its beeps and lights). It sounds the ATV on the presser's machine; a client's press
// is asked of the host (no prop: the keys work from anywhere), which sounds its own car and has every other peer sound
// theirs (EventCue 144). A client's replay of the host's word is no press.

#include "prop_verb_internal.h"  // co-located private header

#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/core/types.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/facts/function_row.h"

#include <cstdint>
#include <iterator>

namespace coop::prop_verb_sync::internal {
namespace {

namespace N  = coop::net;
namespace R  = ue_wrap::reflection;
namespace E  = ue_wrap::engine;
namespace sg = ue_wrap::script_gate;

// prop_arirGamerYogur_C: its open and its eats (one action, the first open and each later an eat).
UE_FACT_FN(kRowYogurtEat, "prop_verb_sync", L"prop_arirGamerYogur_C", L"actionOptionIndex", Declared);
// prop_librarian_C: its light.
UE_FACT_FN(kRowLibrarianIgnite, "prop_verb_sync", L"prop_librarian_C", L"attemptIgnite", Declared);
// ATV_C::alarm: the car keys' locator.
constexpr int kTagYogurtEat = 0x50565347, kTagLibrarianIgnite = 0x50565348, kTagCarAlarm = 0x50565349;  // 'PVS'

// The car keys' alarm, as the host sounded it: each copy sounds its own car.
constexpr uint32_t kCueCarAlarm = 144;

constexpr const wchar_t* kYogurt = L"prop_arirGamerYogur_C";
constexpr const wchar_t* kLibrarian = L"prop_librarian_C";
constexpr const wchar_t* kClasses[] = {kYogurt, kLibrarian, nullptr};
constexpr uint8_t kKindLibrarian = 37, kKindYogurt = 38;
constexpr uint8_t kOpLibrarian = 35, kOpCarAlarm = 36, kOpYogurtOpen = 37, kOpYogurtCount = 43;
constexpr uint8_t kYogurtOpen = 1, kYogurtCap = 2;
constexpr uint8_t kLibrarianLit = 1;
constexpr int32_t kMaxUses = 1000;
constexpr int32_t kMaxSecs = 600;    // a light burns four to five minutes
constexpr int32_t kSecsStep = 30;    // its seconds as the flags carry them: half-minute steps
constexpr float kReachCm = 400.f;

bool g_installed = false;
bool g_settled = false;
void* g_eaten = nullptr;      // CLIENT: the yogurt whose action runs now
int32_t g_usesBefore = 0;
bool g_openBefore = false;
bool g_alarmReplay = false;   // the host's word (or a client's ask) replayed: no press




// ---- the family's table entries ----

uint8_t KindOf(void* prop) { return IsKind(prop, kYogurt) ? kKindYogurt : IsKind(prop, kLibrarian) ? kKindLibrarian : 0; }
bool OwnsKind(uint8_t kind) { return kind == kKindYogurt || kind == kKindLibrarian; }

bool Read(void* prop, N::PropVerbStatePayload& p) {
    if (IsKind(prop, kYogurt)) {
        const int32_t* const n = IntAt(prop, L"uses");
        p.value = n ? *n : 0;
        p.flags = static_cast<uint8_t>((GetBool(prop, L"open") ? kYogurtOpen : 0) | (GetBool(prop, L"cap") ? kYogurtCap : 0) |
                                       ((p.value & 0x3F) << 2));
        return true;
    }
    if (IsKind(prop, kLibrarian)) {
        // Whether it burns, and its seconds left in half-minute steps (its own tick counts them down on every copy).
        const int32_t* const secs = IntAt(prop, L"secs");
        p.value = secs ? *secs : 0;
        p.flags = static_cast<uint8_t>((GetBool(prop, L"lig") ? kLibrarianLit : 0) | ((p.value / kSecsStep) << 1));
        return true;
    }
    return false;
}

void Write(void* prop, const N::PropVerbStatePayload& p, bool /*join: its look either way*/) {
    if (p.kind == kKindYogurt) {
        bool* const open = BoolAt(prop, L"open");
        bool* const cap = BoolAt(prop, L"cap");
        int32_t* const n = IntAt(prop, L"uses");
        const bool o1 = (p.flags & kYogurtOpen) != 0, c1 = (p.flags & kYogurtCap) != 0;
        if ((open && *open != o1) || (cap && *cap != c1) || (n && *n != p.value)) {
            if (open) *open = o1;
            if (cap) *cap = c1;
            if (n) *n = p.value;
            Run0(prop, L"set");
        }
        return;
    }
    // Its light and its seconds: its own upd draws the light (and rolls seconds of its own, put back after).
    const bool lit = (p.flags & kLibrarianLit) != 0;
    bool* const lig = BoolAt(prop, L"lig");
    int32_t* const secs = IntAt(prop, L"secs");
    if (lig && *lig != lit) {
        *lig = lit;
        Run0(prop, L"upd");
    }
    if (secs) *secs = p.value;
}

// A yogurt's open and cap and its uses (their low six bits in the flags too); a librarian's light and its seconds (their
// half-minute steps in the flags too).
bool Valid(const N::PropVerbStatePayload& p) {
    if (p.granted != 0) return false;
    if (p.kind == kKindYogurt)
        return p.value >= 0 && p.value <= kMaxUses && (p.flags >> 2) == (p.value & 0x3F);
    return p.value >= 0 && p.value <= kMaxSecs && (p.flags >> 1) == p.value / kSecsStep;
}

bool OwnsVerb(uint8_t op) { return op == kOpLibrarian || op == kOpYogurtOpen || op == kOpYogurtCount; }
float ReachOf(uint8_t op) { return OwnsVerb(op) ? kReachCm : 0.f; }


// HOST: a yogurt's open (its cap in arg[0]) or count-down, or a librarian's light, its sender in reach of it.
bool Judge(N::Session& s, uint8_t slot, void* prop, const N::PropVerbAskPayload& p) {
    const uint32_t eid = EidOf(prop);
    const bool argsOk = p.op == kOpYogurtOpen ? p.arg[0] <= 1 && !p.arg[1] && !p.arg[2] : !p.arg[0] && !p.arg[1] && !p.arg[2];
    const bool classOk = p.op == kOpLibrarian ? IsKind(prop, kLibrarian) : IsKind(prop, kYogurt);
    if (!argsOk || !classOk) { Refuse(s, slot, eid, Why::BadOp, prop); return true; }
    if (p.op == kOpLibrarian) {
        if (GetBool(prop, L"lig")) { Refuse(s, slot, eid, Why::NotNow, prop); return true; }
        Run0(prop, L"attemptIgnite");  // its own light on the host's copy
    } else if (p.op == kOpYogurtOpen) {
        if (GetBool(prop, L"open")) { Refuse(s, slot, eid, Why::NotNow, prop); return true; }
        // Opened, with the cap the asker's roll gave it.
        if (bool* const open = BoolAt(prop, L"open")) *open = true;
        if (bool* const cap = BoolAt(prop, L"cap")) *cap = p.arg[0] != 0;
        Run0(prop, L"set");
    } else {
        // One off the host's count: the eat itself was the eater's.
        int32_t* const n = IntAt(prop, L"uses");
        if (!n || *n <= 0) { Refuse(s, slot, eid, Why::NotNow, prop); return true; }
        --*n;
        Run0(prop, L"set");
    }
    ++CountsRef().ran;
    UE_LOGI("prop_verb: HOST slot %u's %hs of eid %u ran", static_cast<unsigned>(slot),
            p.op == kOpLibrarian ? "light" : p.op == kOpYogurtOpen ? "yogurt open" : "yogurt eat", eid);
    Changed(prop);
    return true;
}

// ---- the watches ----

// CLIENT: a yogurt's action runs here; its open (with its cap) and a fall of its uses are asked of the host after.
sg::Verdict OnYogurtEatPre(const sg::Call& c) {
    g_eaten = nullptr;
    if (!Live() || c.object == Applying() || !IsKind(c.object, kYogurt)) return sg::Verdict::Run;
    const int32_t* const n = IntAt(c.object, L"uses");
    g_eaten = c.object;
    g_usesBefore = n ? *n : 0;
    g_openBefore = GetBool(c.object, L"open");
    return sg::Verdict::Run;
}
void OnYogurtEatPost(const sg::Call& c) {
    if (!c.object || c.object != g_eaten || !Live()) return;
    g_eaten = nullptr;
    if (!R::IsLive(c.object)) return;  // its last: the end crosses as the prop's destroy
    const int32_t* const n = IntAt(c.object, L"uses");
    if (n && *n < g_usesBefore) Ask(c.object, kOpYogurtCount);
    if (!g_openBefore && GetBool(c.object, L"open")) Ask(c.object, kOpYogurtOpen, GetBool(c.object, L"cap") ? 1 : 0);
}

// CLIENT: a librarian's light is the host's: refused here and asked.
sg::Verdict OnLibrarianIgnitePre(const sg::Call& c) {
    if (!Live() || c.object == Applying() || !IsKind(c.object, kLibrarian)) return sg::Verdict::Run;
    return AskOrRun(c.object, kOpLibrarian) ? sg::Verdict::Cancel : sg::Verdict::Run;
}


const Watch kWatches[] = {
    {&kRowYogurtEat, kTagYogurtEat, &OnYogurtEatPre, &OnYogurtEatPost},
    {&kRowLibrarianIgnite, kTagLibrarianIgnite, &OnLibrarianIgnitePre, nullptr},
};
constexpr const wchar_t* kName = L"the gamer yogurt, the librarian candle and the car keys";

void Install() {
    if (g_installed) return;
    g_installed = true;
    InstallWatches(kWatches, std::size(kWatches), kName);
}

bool Settle() {
    if (!g_settled) g_settled = SettleWatches(kWatches, std::size(kWatches), kName);
    return g_settled;
}

void Reset() {
    g_eaten = nullptr;
    g_alarmReplay = false;
}


}  // namespace

const Family kYogurtKeys{.name = kName,
                         .classes = kClasses,
                         .kindOf = &KindOf,
                         .ownsKind = &OwnsKind,
                         .read = &Read,
                         .write = &Write,
                         .valid = &Valid,
                         .swept = true,
                         .flagsOnly = true,
                         .judge = &Judge,
                         .ownsVerb = &OwnsVerb,
                         .reachOf = &ReachOf,
                         .install = &Install,
                         .settle = &Settle,
                         .reset = &Reset};

}  // namespace coop::prop_verb_sync::internal
