// coop/props/prop_verb_safe_arg2_takes.cpp -- the prop verb lane's Arg2 (prop_arg2_C, and its subclasses).
//
// 0.9.0n prop_arg2_C: a shrimp's hit feeds it (a `shrimp_e`, its `size` up, at past 25 an egg). Whichever copy the shrimp struck
// ran it, so a client's copy fed alone; a client refuses the hit and the sweep names `size` (its own `upd`). The safe, the pie, the
// shrimp bowl and the oil lamp's fuel are prop_act's (coop/props/prop_act_touch, _stock, _switch); the wire switch is wire_sync's.

#include "prop_verb_internal.h"  // co-located private header

#include "coop/net/protocol.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/facts/function_row.h"

#include <cstdint>
#include <iterator>

namespace coop::prop_verb_sync::internal {
namespace {

namespace N  = coop::net;
namespace sg = ue_wrap::script_gate;

UE_FACT_FN(kRowArg2Hit, "prop_verb_sync", L"prop_arg2_C",
           L"BndEvt__StaticMesh_K2Node_ComponentBoundEvent_0_ComponentHitSignature__DelegateSignature", Declared);
constexpr int kTagArg2Hit = 0x50565337;  // 'PVS'

constexpr const wchar_t* kArg2 = L"prop_arg2_C";
constexpr const wchar_t* kClasses[] = {kArg2, nullptr};
constexpr uint8_t kKindArg2 = 31;
constexpr int32_t kMaxCount = 0xFFFF;

bool g_installed = false;
bool g_settled = false;

uint8_t KindOf(void* prop) { return IsKind(prop, kArg2) ? kKindArg2 : 0; }
bool OwnsKind(uint8_t kind) { return kind == kKindArg2; }

bool Read(void* prop, N::PropVerbStatePayload& p) {
    const int32_t* const n = IntAt(prop, L"size");
    p.value = n ? *n : 0;
    p.flags = static_cast<uint8_t>(p.value & 0xFF);
    return true;
}

void Write(void* prop, const N::PropVerbStatePayload& p, bool /*join: its look either way*/) {
    if (int32_t* const n = IntAt(prop, L"size"); n && *n != p.value) {
        *n = p.value;
        Run0(prop, L"upd");
    }
}

bool Valid(const N::PropVerbStatePayload& p) {
    return p.granted == 0 && p.value >= 0 && p.value <= kMaxCount && p.flags == static_cast<uint8_t>(p.value & 0xFF);
}

// CLIENT: an Arg2's shrimp hit is the host's.
sg::Verdict OnRefusePre(const sg::Call&) { return Live() ? sg::Verdict::Cancel : sg::Verdict::Run; }

const Watch kWatches[] = {{&kRowArg2Hit, kTagArg2Hit, &OnRefusePre, nullptr}};

void Install() {
    if (g_installed) return;
    g_installed = true;
    InstallWatches(kWatches, std::size(kWatches), L"the Arg2");
}

bool Settle() {
    if (!g_settled) g_settled = SettleWatches(kWatches, std::size(kWatches), L"the Arg2");
    return g_settled;
}

}  // namespace

const Family kSafeArg2Takes{.name = L"the Arg2",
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
