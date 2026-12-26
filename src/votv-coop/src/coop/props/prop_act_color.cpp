// coop/props/prop_act_color.cpp -- see coop/props/prop_act_color.h.
//
// 0.9.0n. A coloured Kerfur's apply stores RGBToHSV of the pick in `hsv` and paints from it with a function of its own class; the
// glowstick's (its light and glow) and the wind machine's (the world's wind, from the red and green) keep no colour, so the pick
// itself is their state and each copy runs the apply with it.

#include "coop/props/prop_act_color.h"

#include "prop_act_kit.h"  // co-located private header

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/element/element.h"
#include "coop/element/registry.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/props/prop_act_families.h"
#include "coop/props/prop_act_judge.h"
#include "coop/props/prop_act_request.h"
#include "coop/props/prop_act_state.h"

#include "ue_wrap/core/call.h"
#include "ue_wrap/core/component_calls.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/facts/function_row.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>
#include <unordered_map>

namespace coop::prop_act_color {
namespace {

namespace N  = coop::net;
namespace R  = ue_wrap::reflection;
namespace EL = coop::element;
namespace sg = ue_wrap::script_gate;
namespace PF = coop::prop_act_families;
namespace K  = coop::prop_act_kit;
using coop::prop_act_host::Tally;

UE_FACT_FN(kRowOmega, "prop_act_color", L"prop_kerfurOmega_col_C", L"intComs_applyColor", Declared);
UE_FACT_FN(kRowKerfus, "prop_act_color", L"p_kerfus_col_C", L"intComs_applyColor", Declared);
UE_FACT_FN(kRowGlow, "prop_act_color", L"prop_glowstick_col_C", L"intComs_applyColor", Declared);
UE_FACT_FN(kRowWinder, "prop_act_color", L"prop_winder_C", L"intComs_applyColor", Declared);
constexpr int kTag = 0x4B4C0001;   // 'KL' 1
constexpr uint8_t kOpPick = 1;
constexpr uint8_t kKind = static_cast<uint8_t>(N::PropActFamily::ColorLook);

// The classes a pick may name, then the walking Kerfur. `kPaint` paints `hsv` onto each; none for a class whose apply is the effect.
constexpr const wchar_t* kTargets[] = {L"prop_kerfurOmega_col_C", L"p_kerfus_col_C", L"prop_glowstick_col_C", L"prop_winder_C", nullptr};
constexpr const wchar_t* kAll[] = {L"prop_kerfurOmega_col_C", L"p_kerfus_col_C", L"prop_glowstick_col_C", L"prop_winder_C",
                                   L"kerfurOmega_col_C", nullptr};
constexpr const wchar_t* kPaint[] = {L"setColor", L"upd", nullptr, nullptr, L"SetStyle"};

using Color = std::array<float, 4>;
std::unordered_map<uint32_t, Color> g_picked;   // HOST: the last pick of a class that keeps none, by element id
std::unordered_map<uint32_t, Color> g_next;     // CLIENT: the newest pick made while an ask is in flight, by element id
bool g_writing = false;                         // CLIENT: the host's colour is being applied here

uint32_t EidOf(void* actor) {
    const EL::ElementId eid = EL::Registry::Get().EidForActor(actor);
    return eid == EL::kInvalidId ? 0u : static_cast<uint32_t>(eid);
}

bool RunApply(void* actor, const Color& color) {
    ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(actor), L"intComs_applyColor"));
    return f.valid() && f.SetRaw(L"color", color.data(), sizeof(color)) && ue_wrap::Call(actor, f);
}

bool ReadColorParam(const sg::Call& c, Color& out) {
    const int32_t off = c.locals ? R::FindParamOffset(c.function, L"color") : -1;
    if (off < 0) return false;
    std::memcpy(out.data(), c.locals + off, sizeof(out));
    return true;
}

// ---- the client's half ----

bool AskPick(void* actor, const Color& color) {
    return K::Ask(actor, EL::ElementType::Prop, N::PropActFamily::Color, kOpPick, color.data(), sizeof(color));
}

// The picker applies as it drags: one ask is in flight, and the newest pick made meanwhile goes at its answer.
sg::Verdict PreApply(const sg::Call& c) {
    Color color{};
    if (!c.object || !ReadColorParam(c, color)) return sg::Verdict::Run;
    if (K::IsHost()) {
        const int i = K::KindIndex(c.object, kTargets);
        if (i >= 0 && !kPaint[i])
            if (const uint32_t eid = EidOf(c.object)) g_picked[eid] = color;
        return sg::Verdict::Run;
    }
    EL::ElementId eid = EL::kInvalidId;
    if (g_writing || !K::IsClient() || !PF::SharedTarget(c.object, EL::ElementType::Prop, eid)) return sg::Verdict::Run;
    // [dev] the sibling drill's red: the pick runs on this copy alone.
    static const bool askOff = coop::config::ResolveFlag(coop::config_registry::rows::kerfur_color_ask_off);
    if (askOff) return sg::Verdict::Run;
    if (coop::prop_act_request::InFlight(static_cast<uint8_t>(N::PropActFamily::Color))) g_next[static_cast<uint32_t>(eid)] = color;
    else if (AskPick(c.object, color)) g_next.erase(static_cast<uint32_t>(eid));
    return sg::Verdict::Cancel;
}

void OnReply(uint32_t eid, const PF::Verb& verb, bool granted) {
    K::OnReply(eid, verb, granted);
    while (!g_next.empty()) {
        const auto it = g_next.begin();
        void* const actor = EL::LiveActorOfType(static_cast<EL::ElementId>(it->first), EL::ElementType::Prop);
        const Color color = it->second;
        g_next.erase(it);
        if (actor && AskPick(actor, color)) return;
    }
}

// ---- the host's half ----

void PostApply(const sg::Call& c) {
    if (c.object && K::IsHost()) HostAnnounce(c.object);
}

std::optional<Tally> Judge(N::Session&, uint8_t slot, const N::PropActRequestPayload& req, void*) {
    Color color{};
    std::memcpy(color.data(), req.verb + 1, sizeof(color));
    if (req.verb[0] != kOpPick || !K::ZeroFrom(req.verb, 1 + sizeof(color))) return Tally::FitFamilyArg;
    for (const float v : color)
        if (!std::isfinite(v) || v < 0.f || v > 64.f) return Tally::FitFamilyArg;
    if (!coop::prop_act_judge::TakeBudget(static_cast<uint8_t>(N::PropActFamily::Color), slot)) return Tally::FitFamilyBudget;
    return std::nullopt;
}

bool ApplyHostRun(N::Session&, uint8_t slot, const N::PropActRequestPayload& req, void* target) {
    const K::HostRunScope running;
    Color color{};
    std::memcpy(color.data(), req.verb + 1, sizeof(color));
    const bool ran = RunApply(target, color);   // its POST tells every peer
    UE_LOGI("prop_act_color: HOST slot %u's pick (%.2f,%.2f,%.2f) on eid %u (ran=%d)", static_cast<unsigned>(slot), color[0],
            color[1], color[2], EidOf(target), ran ? 1 : 0);
    return ran;
}

void OnDisconnect() {
    g_picked.clear();
    g_next.clear();
}

// ---- the look: three floats, the `hsv` of a class that keeps it, else the pick ----

bool Read(void* actor, uint8_t* buf, uint8_t& len) {
    const int i = K::KindIndex(actor, kAll);
    if (i < 0) return false;
    len = 3 * sizeof(float);
    if (kPaint[i]) {
        const float* const hsv = K::FloatAt(actor, L"hsv");
        if (hsv) std::memcpy(buf, hsv, len);
        return hsv != nullptr;
    }
    const auto it = g_picked.find(EidOf(actor));
    if (it == g_picked.end()) return false;
    std::memcpy(buf, it->second.data(), len);
    return true;
}

bool Write(void* actor, const uint8_t* buf, uint8_t, bool) {
    const int i = K::KindIndex(actor, kAll);
    if (i < 0) return false;
    Color color{0.f, 0.f, 0.f, 1.f};
    std::memcpy(color.data(), buf, 3 * sizeof(float));
    bool ran = false;
    if (kPaint[i]) {
        float* const hsv = K::FloatAt(actor, L"hsv");
        if (!hsv) return false;
        std::memcpy(hsv, buf, 3 * sizeof(float));
        ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(actor), kPaint[i]));   // its bool, if any, left false
        ran = f.valid() && ue_wrap::Call(actor, f);
    } else {
        g_writing = true;
        ran = RunApply(actor, color);
        g_writing = false;
    }
    UE_LOGI("prop_act_color: CLIENT eid %u (%ls) takes the host's colour (%.2f,%.2f,%.2f), painted=%d", EidOf(actor), kAll[i],
            color[0], color[1], color[2], ran ? 1 : 0);
    return true;
}

bool Valid(const uint8_t* buf, uint8_t len) {
    float v[3] = {};
    if (len != sizeof(v)) return false;
    std::memcpy(v, buf, sizeof(v));
    for (const float f : v)
        if (!std::isfinite(f) || f < 0.f || f > 360.f) return false;
    return true;
}

void Snapshot(void (*emit)(void* ctx, void* actor), void* ctx) {
    struct Out {
        void (*emit)(void*, void*);
        void* ctx;
    } out{emit, ctx};
    for (int i = 0; kAll[i]; ++i)
        if (void* const cls = ue_wrap::object_index::ClassByName(kAll[i]))
            ue_wrap::object_index::ForEachInstance(cls, [](void* p, void* obj, int32_t) {
                const Out& o = *static_cast<Out*>(p);
                if (obj && R::IsLive(obj) && EidOf(obj)) o.emit(o.ctx, obj);
            }, &out);
}

constexpr const char* kDead = "a colour a player picks stays on that player's copy";
const PF::WatchDef kWatches[] = {{kRowOmega, kTag, &PreApply, "a Kerfur's colour", kDead, &PostApply},
                                 {kRowKerfus, kTag, &PreApply, "a Kerfus's colour", kDead, &PostApply},
                                 {kRowGlow, kTag, &PreApply, "a glowstick's colour", kDead, &PostApply},
                                 {kRowWinder, kTag, &PreApply, "a wind machine's colour", kDead, &PostApply}};

const PF::Family kFamily = {
    .id = static_cast<uint8_t>(N::PropActFamily::Color),
    .name = "colour",
    .target = EL::ElementType::Prop,
    .apply = PF::Apply::HostRun,
    .watches = kWatches,
    .watchCount = sizeof(kWatches) / sizeof(kWatches[0]),
    .judge = &Judge,
    .onDisconnect = &OnDisconnect,
    .budget = {20.0f, 20.0f},
    .applyHostRun = &ApplyHostRun,
    .reachUU = 800.0f,   // the picker stays open while its player steps about
    .targetClasses = kTargets,
    .ignoresHold = true,
    .onReply = &OnReply,
};
const PF::Registrar kRegister(kFamily);

const PF::Family kLook = {
    .id = kKind,
    .name = "colour look",
    .target = EL::ElementType::Prop,
    .apply = PF::Apply::None,
    .stateKind = kKind,
    .read = &Read,
    .write = &Write,
    .valid = &Valid,
    .aspect = true,
    .snapshotVisit = &Snapshot,
};
const PF::Registrar kRegisterLook(kLook);

}  // namespace

void HostAnnounce(void* actor) {
    if (!K::IsHost() || !actor || K::KindIndex(actor, kAll) < 0) return;
    if (coop::prop_act_state::Changed(actor, kKind))
        UE_LOGI("prop_act_color: HOST eid %u's colour told to every peer", EidOf(actor));
}

}  // namespace coop::prop_act_color
