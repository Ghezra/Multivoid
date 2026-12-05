// coop/props/prop_verb_varg_tio.cpp -- the prop verb lane's varg plush (prop_varg_C) and Tio (prop_shitlog_C), and their
// subclasses.
//
// 0.9.0n prop_varg_C: lit, its song's end names it `coal` (and its init the coal's look); water names it `varg` again. Each
// copy changed its own, and the host's change was never shown. Only the host's change runs: a client refuses both, and the
// core's sweep names coal or not to every client, whose copy takes the name and runs its init (its look follows its name).
// prop_shitlog_C (the Tio): each hit counts, and past 50 it gives a gift (6 a day). A client's own hit counted on its copy
// and gave its gift there alone; now the client plays its knock and asks the host, whose copy counts the hit as that
// player's swing and gives the gift, which crosses as a host birth. The Tio has no state of the lane's: its hit is an op on
// a prop of no kind (`targets`).

#include "prop_verb_internal.h"  // co-located private header

#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/player/hit_intent.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/fname_utils.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/facts/function_row.h"

#include <cstdint>
#include <iterator>

namespace coop::prop_verb_sync::internal {
namespace {

namespace N  = coop::net;
namespace R  = ue_wrap::reflection;
namespace sg = ue_wrap::script_gate;

UE_FACT_FN(kRowVargCoal, "prop_verb_sync", L"prop_varg_C",
           L"BndEvt__prop_varg_joleMonkeMode_K2Node_ComponentBoundEvent_0_OnAudioFinished__DelegateSignature", Declared);
UE_FACT_FN(kRowVargWater, "prop_verb_sync", L"prop_varg_C", L"enteredTheWater", Declared);
constexpr int kTagVargCoal = 0x50565332, kTagVargWater = 0x50565333, kTagTioHit = 0x50565334;  // 'PVS'

constexpr const wchar_t* kVarg = L"prop_varg_C";
constexpr const wchar_t* kTio = L"prop_shitlog_C";
constexpr const wchar_t* kClasses[] = {kVarg, nullptr};  // the Tio keeps no state of the lane's
constexpr uint8_t kKindVarg = 29;
constexpr uint8_t kOpTioHit = 27;
constexpr uint8_t kCoal = 1;
constexpr float kReachCm = 400.f;

bool g_installed = false;
bool g_settled = false;

uint8_t KindOf(void* prop) { return IsKind(prop, kVarg) ? kKindVarg : 0; }
bool OwnsKind(uint8_t kind) { return kind == kKindVarg; }

// Coal (1) or not.
bool Read(void* prop, N::PropVerbStatePayload& p) {
    p.flags = PropNameIs(prop, L"coal") ? kCoal : 0;
    p.value = 0;
    return true;
}

// The host's name on this copy, and its init for the look that follows it.
void Write(void* prop, const N::PropVerbStatePayload& p, bool /*join: the look follows the name either way*/) {
    const bool coal = (p.flags & kCoal) != 0;
    if (PropNameIs(prop, L"coal") == coal) return;
    static R::InstanceOffset s_name(L"name");
    const int32_t off = s_name.Of(prop);
    if (off < 0) return;
    *reinterpret_cast<R::FName*>(static_cast<char*>(prop) + off) =
        ue_wrap::fname_utils::StringToFName(coal ? L"coal" : L"varg");
    Run0(prop, L"init");
}

bool Valid(const N::PropVerbStatePayload& p) { return p.flags <= kCoal && p.granted == 0 && p.value == 0; }



// CLIENT: a varg's coal and its water are the host's.
sg::Verdict OnRefusePre(const sg::Call&) { return Live() ? sg::Verdict::Cancel : sg::Verdict::Run; }


const Watch kWatches[] = {{&kRowVargCoal, kTagVargCoal, &OnRefusePre, nullptr},
                          {&kRowVargWater, kTagVargWater, &OnRefusePre, nullptr}};

void Install() {
    if (g_installed) return;
    g_installed = true;
    InstallWatches(kWatches, std::size(kWatches), L"the varg and the Tio");
}

bool Settle() {
    if (!g_settled) g_settled = SettleWatches(kWatches, std::size(kWatches), L"the varg and the Tio");
    return g_settled;
}

}  // namespace

const Family kVargTio{.name = L"the varg plush and the Tio",
                      .classes = kClasses,
                      .kindOf = &KindOf,
                      .ownsKind = &OwnsKind,
                      .read = &Read,
                      .write = &Write,
                      .valid = &Valid,
                      .swept = true,
                      .flagsOnly = true,
                      .install = &Install,
                      .settle = &Settle};

}  // namespace coop::prop_verb_sync::internal
