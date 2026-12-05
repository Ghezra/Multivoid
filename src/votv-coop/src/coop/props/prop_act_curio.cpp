// coop/props/prop_act_curio.cpp -- the curios (family 201 of prop_act's registry, state kind 201): twelve props whose look the
// host keeps, and the client verbs on them the host runs. See coop/props/prop_act_curio.h.
//
// 0.9.0n. A wasp nest wakes on `hitted` (`active`, its cloud and buzz) and sleeps in water. An arir crate's first use sounds its
// alarm 10 s and sends an Ariral; an arir lamp's action 4 slides it (`opened`); a rune's use is its grab, `active` its lights; a
// dodecahedron's fire damage wakes it (`isactive`). An obelisk wakes for a step into its walk box and a hook's pull past 350 frees
// it; a sky piece's action 4 captures, a water toy's starts its flight, a sauce upside down pours a drop at a time. A varg lit
// turns to coal and back in water; a ritual knife's stab bloodies it; a furfur altar takes its two pieces and wakes. Each ran on
// the machine that touched it. Now a client's verb is cancelled and asked (Apply::HostRun): the host runs it on its copy for the
// asker's body, inside its feedback scope. A client's copy runs none of the host's own bodies (a sauce's pour, a varg's change,
// the altar's slots). The host's bodies that move the state are watched and tell it (coop/props/prop_act_state); a joiner takes
// it in the snapshot. The state is six bytes (prop_act_kit): the prop's place in kClasses, its flags, a value.
// Ported from Ghezra/Multivoid's prop verb lane (#312-#349), whose 250 ms host sweep these watches replace.

#include "coop/props/prop_act_curio.h"

#include "prop_act_kit.h"  // co-located private header

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/element/element.h"
#include "coop/element/registry.h"
#include "coop/net/net_clock.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/props/prop_act_families.h"
#include "coop/props/prop_act_judge.h"
#include "coop/props/prop_act_request.h"
#include "coop/props/prop_act_state.h"

#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/class_resolve.h"
#include "ue_wrap/core/fname_utils.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/facts/function_row.h"

#include <cmath>
#include <cstdint>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace coop::prop_act_curio {
namespace {

namespace N  = coop::net;
namespace R  = ue_wrap::reflection;
namespace E  = ue_wrap::engine;
namespace EL = coop::element;
namespace sg = ue_wrap::script_gate;
namespace RQ = coop::prop_act_request;
namespace PF = coop::prop_act_families;
namespace CR = ue_wrap::class_resolve;
namespace K  = coop::prop_act_kit;
using coop::prop_act_host::Tally;

UE_FACT_FN(kRowNestHit, "prop_act_curio", L"prop_waspnest_C", L"hitted", Declared);
UE_FACT_FN(kRowNestWater, "prop_act_curio", L"prop_waspnest_C", L"enterWater", Declared);
UE_FACT_FN(kRowCrateUse, "prop_act_curio", L"prop_arirContainer_v2_C", L"actionOptionIndex", Declared);
UE_FACT_FN(kRowLampUse, "prop_act_curio", L"prop_arirLamp_C", L"actionOptionIndex", Declared);
UE_FACT_FN(kRowRuneUse, "prop_act_curio", L"prop_rune_C", L"actionOptionIndex", Declared);
UE_FACT_FN(kRowRuneActive, "prop_act_curio", L"prop_rune_C", L"SetActive", Declared);
UE_FACT_FN(kRowDodecWake, "prop_act_curio", L"prop_dodec_C", L"Activate", Declared);
UE_FACT_FN(kRowObeliskWalk, "prop_act_curio", L"prop_obelisk_C",
           L"BndEvt__obelisk_walk_K2Node_ComponentBoundEvent_0_ComponentBeginOverlapSignature__DelegateSignature", Declared);
UE_FACT_FN(kRowObeliskHook, "prop_act_curio", L"prop_obelisk_C", L"hookTension", Declared);
UE_FACT_FN(kRowSkyUse, "prop_act_curio", L"prop_skypiece_C", L"actionOptionIndex", Declared);
UE_FACT_FN(kRowToyUse, "prop_act_curio", L"prop_watoy_C", L"actionOptionIndex", Declared);
UE_FACT_FN(kRowToyStart, "prop_act_curio", L"prop_watoy_C", L"Activate", Declared);
// The toy's tick runs only while it flies (its Activate enables it, its last tick disables it): its end is told there.
UE_FACT_FN(kRowToyTick, "prop_act_curio", L"prop_watoy_C", L"ReceiveTick", Declared);
UE_FACT_FN(kRowSauceTick, "prop_act_curio", L"prop_sauce_C", L"ReceiveTick", Declared);
UE_FACT_FN(kRowVargCoal, "prop_act_curio", L"prop_varg_C",
           L"BndEvt__prop_varg_joleMonkeMode_K2Node_ComponentBoundEvent_0_OnAudioFinished__DelegateSignature", Declared);
UE_FACT_FN(kRowVargWater, "prop_act_curio", L"prop_varg_C", L"enteredTheWater", Declared);
UE_FACT_FN(kRowKnifeUpd, "prop_act_curio", L"prop_ritualKnife_C", L"upd", Declared);
UE_FACT_FN(kRowFurSlot1, "prop_act_curio", L"prop_furfurPAltar_C",
           L"BndEvt__prop_furfurPAltar_1_K2Node_ComponentBoundEvent_0_ComponentBeginOverlapSignature__DelegateSignature", Declared);
UE_FACT_FN(kRowFurSlot2, "prop_act_curio", L"prop_furfurPAltar_C",
           L"BndEvt__prop_furfurPAltar_2_K2Node_ComponentBoundEvent_1_ComponentBeginOverlapSignature__DelegateSignature", Declared);
UE_FACT_FN(kRowFurTick, "prop_act_curio", L"prop_furfurPAltar_C", L"ReceiveTick", Declared);
constexpr int kTagBase = 0x504D4300;   // "PMC" + the watch's place

// The classes of the state, in the order a prop's kind byte names them.
enum Kind : uint8_t { kNest, kCrate, kLamp, kRune, kDodec, kObelisk, kSky, kToy, kSauce, kVarg, kKnife, kFur, kKinds };
constexpr const wchar_t* kClasses[] = {L"prop_waspnest_C", L"prop_arirContainer_v2_C", L"prop_arirLamp_C", L"prop_rune_C",
                                       L"prop_dodec_C", L"prop_obelisk_C", L"prop_skypiece_C", L"prop_watoy_C", L"prop_sauce_C",
                                       L"prop_varg_C", L"prop_ritualKnife_C", L"prop_furfurPAltar_C", nullptr};
// The ops a client asks (verb[0]), each of one kind; none takes an argument.
enum Op : uint8_t { kOpAlarm = 1, kOpLamp, kOpRune, kOpWake, kOpPull, kOpSky, kOpToy, kOpBlood, kOpEnd };
constexpr Kind kOpKind[] = {kKinds, kCrate, kLamp, kRune, kObelisk, kObelisk, kSky, kToy, kKnife};
constexpr const char* kOpName[] = {"", "arir crate alarm", "arir lamp switch", "rune grab", "obelisk waking", "obelisk pull",
                                   "sky piece capture", "water toy start", "ritual knife blood"};

constexpr uint8_t kActUse = 4;
constexpr uint8_t kOn = 1;                            // the one flag of a nest, crate, lamp, rune, dodecahedron, toy, varg, knife
constexpr uint8_t kAwake = 1, kLoose = 2;             // an obelisk
constexpr uint8_t kFurHas1 = 1, kFurHas2 = 2, kFurActive = 4;
constexpr float kPullTension = 350.f;                 // a hook's pull past this frees an obelisk
constexpr int32_t kMaxDrops = 0xFFFF;                 // a sauce's drops (64 in a full one), bounded for the receive check
constexpr uint64_t kAlarmMs = 10000;                  // an arir crate's alarm sounds this long
constexpr uint64_t kOwnAlarmMs = 10500;               // the BP's own alarm ends after its 0.1 s and 10 s delays
constexpr uint64_t kFlashMs = 2000;                   // a woken furfur altar's light shows this long
constexpr const char* kDead = "a client's verb on a curio runs on its own copy alone, unasked, and the copies diverge";
constexpr const char* kTellDead = "a curio's own change on the host is told to no client, and a joiner's copy keeps the class default";
constexpr const char* kGateDead = "a client's copy of a curio runs a body that is the host's, and its copy goes its own way";

bool AskOff() {
    static const bool s = coop::config::ResolveFlag(coop::config_registry::rows::prop_act_port_ask_off);
    return s;
}
bool TellOff() {
    static const bool s = coop::config::ResolveFlag(coop::config_registry::rows::prop_act_port_tell_off);
    return s;
}
bool GateOff() {
    static const bool s = coop::config::ResolveFlag(coop::config_registry::rows::prop_act_port_gate_off);
    return s;
}

uint32_t EidOf(void* prop) {
    const EL::ElementId eid = EL::Registry::Get().EidForActor(prop);
    return eid == EL::kInvalidId ? 0u : static_cast<uint32_t>(eid);
}
int KindOf(void* o) { return K::KindIndex(o, kClasses); }

// ---- what each side keeps ----

std::unordered_set<uint32_t> g_loose;              // HOST: obelisks a hook freed; CLIENT: the ones it let go
std::unordered_set<uint32_t> g_pullAsked;          // CLIENT: obelisks whose pull it asked
std::unordered_set<uint32_t> g_bloodAsked;         // CLIENT: knives whose blood it asked
std::unordered_map<uint32_t, uint8_t> g_captures;  // HOST: each sky piece's captures; CLIENT: the count it last showed
std::unordered_map<uint32_t, bool> g_toyTold;      // CLIENT: each water toy's flight as the host told it
void* g_applying = nullptr;                        // CLIENT: the copy a host's state is written onto; its own bodies run
struct Deadline {
    ue_wrap::CachedObjRef prop;
    uint64_t at;
    bool ours = false;   // HOST: an alarm the host raised for a client, which it ends itself
};
std::vector<Deadline> g_alarms;    // HOST: the crates whose alarm sounds, each told at its deadline
std::vector<Deadline> g_flashes;   // CLIENT: a woken furfur altar's light, while it shows

// ---- the state ----

bool ReadKv(void* prop, K::Kv& kv) {
    const int kind = KindOf(prop);
    if (kind < 0) return false;
    kv = K::Kv{static_cast<uint8_t>(kind), 0, 0};
    switch (kind) {
    case kNest:  kv.flags = K::GetBool(prop, L"active") ? kOn : 0; return true;
    case kCrate: kv.flags = K::GetBool(prop, L"alarm") ? kOn : 0; return true;
    case kLamp:  kv.flags = K::GetBool(prop, L"opened") ? kOn : 0; return true;
    case kRune:  kv.flags = K::GetBool(prop, L"active") ? kOn : 0; return true;
    case kDodec: kv.flags = K::GetBool(prop, L"isactive") ? kOn : 0; return true;
    case kObelisk:
        kv.flags = static_cast<uint8_t>((K::CompActive(prop, L"obelisk_loop") ? kAwake : 0) | (g_loose.count(EidOf(prop)) ? kLoose : 0));
        return true;
    case kSky: {
        const auto it = g_captures.find(EidOf(prop));
        kv.flags = it == g_captures.end() ? 0 : it->second;
        return true;
    }
    case kToy: {
        // The host's flight is its zero-g component; a client's copy flies none (its flight is the host's motion): its whirr is
        // the flag the host told it.
        const auto it = g_toyTold.find(EidOf(prop));
        kv.flags = K::IsHost() ? (K::Comp(prop, L"a") ? kOn : 0) : (it != g_toyTold.end() && it->second ? kOn : 0);
        return true;
    }
    case kSauce: {
        // Each drop is told as it goes: the count's low byte is the change, the count itself the value.
        const int32_t* const d = K::IntAt(prop, L"drops");
        kv.value = d ? *d : 0;
        kv.flags = static_cast<uint8_t>(kv.value & 0xFF);
        return true;
    }
    case kVarg:  kv.flags = K::PropNameIs(prop, L"coal") ? kOn : 0; return true;
    case kKnife: kv.flags = K::GetBool(prop, L"bloody") ? kOn : 0; return true;
    case kFur:
        kv.flags = static_cast<uint8_t>((K::GetBool(prop, L"has_1") ? kFurHas1 : 0) | (K::GetBool(prop, L"has_2") ? kFurHas2 : 0) |
                                        (K::GetBool(prop, L"activated") ? kFurActive : 0));
        return true;
    default: return false;
    }
}

bool Read(void* prop, uint8_t* buf, uint8_t& len) {
    K::Kv kv;
    if (!ReadKv(prop, kv)) return false;
    K::Pack(kv, buf, len);
    return true;
}

bool Valid(const uint8_t* buf, uint8_t len) {
    K::Kv kv;
    if (!K::Unpack(buf, len, kv) || kv.kind >= kKinds) return false;
    switch (kv.kind) {
    case kObelisk: return kv.flags <= (kAwake | kLoose) && kv.value == 0;
    case kSky:     return kv.value == 0;   // its captures, as a byte counts them
    case kSauce:   return kv.value >= 0 && kv.value <= kMaxDrops && kv.flags == static_cast<uint8_t>(kv.value & 0xFF);
    case kFur:     return kv.flags <= (kFurHas1 | kFurHas2 | kFurActive) && kv.value == 0;
    default:       return kv.flags <= kOn && kv.value == 0;
    }
}

uint64_t Signature(const uint8_t* buf, uint8_t len) { return K::Signature(buf, len, true); }

// An obelisk freed: a loose prop, its hum and its glow put out.
void Loosen(void* o) {
    K::Run0(o, L"setPropProps");
    K::Sound(o, L"obelisk_loop", false);
    K::Sound(o, L"obelisk_on", false);
    K::SetVisible(o, L"billboard", false);
}

void WriteSlots(void* prop, uint8_t flags, bool join) {
    // The host's slots, each shut to its piece once taken (the pieces' places cross as props), and its waking.
    const bool was = K::GetBool(prop, L"activated");
    for (int k = 0; k < 2; ++k) {
        const wchar_t* const has = k ? L"has_2" : L"has_1";
        const bool on = (flags & (1 << k)) != 0;
        if (!K::HasBool(prop, has) || K::GetBool(prop, has) == on) continue;
        K::SetBool(prop, has, on);
        if (void* const slot = K::Comp(prop, k ? L"2" : L"1")) {
            ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(slot), L"SetCollisionEnabled"));
            if (f.valid() && f.Set<uint8_t>(L"NewType", 1)) ue_wrap::Call(slot, f);
        }
    }
    K::SetBool(prop, L"activated", (flags & kFurActive) != 0);
    if ((flags & kFurActive) && !was && !join) {
        K::SetVisible(prop, L"pointlight", true);
        g_flashes.push_back({ue_wrap::CachedObjRef{}, coop::net::NowMs() + kFlashMs});
        g_flashes.back().prop.Set(prop);
        K::Play2D(prop, L"halloweenAmb_8", 2.f, 0.9f);
    }
}

// CLIENT: the host's state onto this copy, its own presentation run. `join`: a joiner's snapshot, which plays no transition.
bool Write(void* prop, const uint8_t* buf, uint8_t len, bool join) {
    K::Kv kv;
    if (!K::Unpack(buf, len, kv) || static_cast<int>(kv.kind) != KindOf(prop)) return false;
    const bool on = (kv.flags & kOn) != 0;
    const uint32_t eid = EidOf(prop);
    g_applying = prop;
    switch (kv.kind) {
    case kNest:
        K::SetBool(prop, L"active", on);
        K::Sound(prop, L"particlesystem", on);
        K::Sound(prop, L"wasps_cue", on);
        break;
    case kCrate: {
        const bool was = K::GetBool(prop, L"alarm");
        K::SetBool(prop, L"alarm", on);
        K::Sound(prop, L"arircratealarm", on);
        if (was && !on && !join) K::Sound(prop, L"arircratealarm_s", true);
        break;
    }
    case kLamp:
        // The lamp slides open or shut: its own `open` plays its timeline toward `opened`.
        if (K::GetBool(prop, L"opened") != on) {
            K::SetBool(prop, L"opened", on);
            K::Run0(prop, L"open");
        }
        break;
    case kRune: {
        ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(prop), L"SetActive"));
        if (f.valid() && f.Set<bool>(L"active", on)) ue_wrap::Call(prop, f);
        break;
    }
    case kDodec: {
        // The host's woken dodecahedron's glow; its lift and its shots are the host's.
        K::SetBool(prop, L"isactive", on);
        void* const c = K::Comp(prop, L"eff_doohickey");
        ue_wrap::ParamFrame f(c ? R::FindDispatchFunctionCached(R::ClassOf(c), L"SetActive") : nullptr);
        if (f.valid() && f.Set<bool>(L"bNewActive", on)) ue_wrap::Call(c, f);
        break;
    }
    case kObelisk:
        if ((kv.flags & kLoose) && g_loose.insert(eid).second) {
            Loosen(prop);
        } else if ((kv.flags & kAwake) && !(kv.flags & kLoose) && !K::CompActive(prop, L"obelisk_loop")) {
            void* const w = K::Comp(prop, L"walk");
            ue_wrap::ParamFrame f(w ? R::FindDispatchFunctionCached(R::ClassOf(w), L"SetCollisionEnabled") : nullptr);
            if (f.valid() && f.Set<uint8_t>(L"NewType", 0)) ue_wrap::Call(w, f);
            K::Sound(prop, L"obelisk_loop", true);
            K::Sound(prop, L"obelisk_on", true);
            K::SetVisible(prop, L"billboard", true);
        }
        break;
    case kSky: {
        // A capture of the host's count; a joiner's snapshot only takes the count.
        const auto it = g_captures.find(eid);
        const bool fresh = !join && (it == g_captures.end() ? kv.flags != 0 : it->second != kv.flags);
        g_captures[eid] = kv.flags;
        if (fresh) K::Run0(prop, L"Capture");
        break;
    }
    case kToy: {
        // The host's toy flies: its whirr here (its flight is the prop's motion).
        g_toyTold[eid] = on;
        void* const a = K::Comp(prop, L"audio");
        ue_wrap::ParamFrame f(a ? R::FindDispatchFunctionCached(R::ClassOf(a), on ? L"SetActive" : L"Deactivate") : nullptr);
        if (f.valid()) {
            if (on) {
                f.Set<bool>(L"bNewActive", true);
                f.Set<bool>(L"bReset", true);
            }
            ue_wrap::Call(a, f);
        }
        break;
    }
    case kSauce: {
        // The host's pour: its count, and its pour's sound for each drop gone. Drops only go: a count above this copy's is older.
        int32_t* const d = K::IntAt(prop, L"drops");
        if (!d || kv.value > *d) break;
        const bool poured = kv.value < *d;
        *d = kv.value;
        if (poured && !join) K::Run0(K::Comp(prop, L"audio"), L"Play");
        break;
    }
    case kVarg:
        // The host's name on this copy, and its init for the look that follows it.
        if (K::PropNameIs(prop, L"coal") != on) {
            static R::InstanceOffset s_name(L"name");
            const int32_t off = s_name.Of(prop);
            if (off >= 0) {
                *reinterpret_cast<R::FName*>(static_cast<char*>(prop) + off) =
                    ue_wrap::fname_utils::StringToFName(on ? L"coal" : L"varg");
                K::Run0(prop, L"init");
            }
        }
        break;
    case kKnife:
        if (K::HasBool(prop, L"bloody") && K::GetBool(prop, L"bloody") != on) {
            K::SetBool(prop, L"bloody", on);
            g_bloodAsked.insert(eid);   // the host's word: its upd here asks nothing back
            K::Run0(prop, L"upd");
        }
        break;
    case kFur: WriteSlots(prop, kv.flags, join); break;
    default: break;
    }
    g_applying = nullptr;
    return true;
}

// ---- the client's half ----

// CLIENT: the verb is asked of the host and cancelled here; the red lets it run on this copy, unasked.
sg::Verdict AskHost(void* prop, uint8_t op) {
    if (AskOff()) return sg::Verdict::Run;
    const bool ok = K::Ask(prop, EL::ElementType::Prop, N::PropActFamily::Curio, op);
    UE_LOGI("prop_act_curio: CLIENT %s of eid %u asked of the host (ok=%d)", kOpName[op], EidOf(prop), ok ? 1 : 0);
    return ok ? sg::Verdict::Cancel : sg::Verdict::Run;
}

// Whether a call is a client's own on a shared copy (not the host's state being written, not a replay of ours).
bool ClientOwn(const sg::Call& c) {
    EL::ElementId eid = EL::kInvalidId;
    return K::IsClient() && c.object && c.object != g_applying && PF::SharedTarget(c.object, EL::ElementType::Prop, eid);
}

// An arir crate's first use wakes its alarm, whose Ariral and sound are the host's: the copy is marked alarmed so its own use runs
// only its sparks, its jerk of this player's view and its punch (this player's own), and the alarm is asked.
sg::Verdict PreCrate(const sg::Call& c) {
    if (!ClientOwn(c) || K::GetBool(c.object, L"alarm") || AskOff()) return sg::Verdict::Run;
    K::SetBool(c.object, L"alarm", true);
    AskHost(c.object, kOpAlarm);
    return sg::Verdict::Run;
}

// The host's own sky piece capture is counted; a client's lamp, rune, sky piece and toy are asked.
sg::Verdict PreUse(const sg::Call& c) {
    const int kind = KindOf(c.object);
    if (K::IsHost() && kind == kSky && K::ActionOf(c) == kActUse) {
        if (const uint32_t eid = EidOf(c.object)) ++g_captures[eid];
        return sg::Verdict::Run;
    }
    if (!ClientOwn(c)) return sg::Verdict::Run;
    if (kind == kRune) return AskHost(c.object, kOpRune);   // any use of a rune is its grab
    if (K::ActionOf(c) != kActUse) return sg::Verdict::Run;
    return kind == kLamp ? AskHost(c.object, kOpLamp) : kind == kSky ? AskHost(c.object, kOpSky)
         : kind == kToy  ? AskHost(c.object, kOpToy)  : sg::Verdict::Run;
}

// An obelisk's waking is the host's: this machine's own player's step into its box is asked, as that player's body.
sg::Verdict PreObeliskWalk(const sg::Call& c) {
    if (!ClientOwn(c) || GateOff()) return sg::Verdict::Run;
    void* const other = K::ObjectParam(c, L"OtherActor");
    if (other && other == coop::players::Registry::Get().Local() && !K::CompActive(c.object, L"obelisk_loop")) AskHost(c.object, kOpWake);
    return sg::Verdict::Cancel;
}

float TensionOf(const sg::Call& c) {
    void* const hook = K::ObjectParam(c, L"hook");
    const float* const t = hook && R::IsLive(hook) ? K::FloatAt(hook, L"tensionLinear") : nullptr;
    return t ? *t : 0.f;
}
// A hook's pull past 350 frees an obelisk: the host's own is noted (its state), a client's is asked once.
sg::Verdict PreObeliskHook(const sg::Call& c) {
    if (!c.object) return sg::Verdict::Run;
    const uint32_t eid = EidOf(c.object);
    if (K::IsHost()) {
        if (eid && TensionOf(c) > kPullTension) g_loose.insert(eid);
        return sg::Verdict::Run;
    }
    if (!ClientOwn(c) || GateOff()) return sg::Verdict::Run;
    if (eid && TensionOf(c) > kPullTension && g_pullAsked.insert(eid).second) AskHost(c.object, kOpPull);
    return sg::Verdict::Cancel;
}

// CLIENT: the host's bodies alone: a sauce's pour, a varg's coal and water, a furfur altar's slots and its waking.
sg::Verdict PreHostOnly(const sg::Call& c) { return ClientOwn(c) && !GateOff() ? sg::Verdict::Cancel : sg::Verdict::Run; }

// ---- the host's watches: a body that moved the state tells it ----

void Tell(void* prop) {
    if (K::IsHost() && prop && !TellOff()) coop::prop_act_state::Changed(prop);
}
void PostTell(const sg::Call& c) { Tell(c.object); }

// HOST: a crate's own use (the host's player's) raised the BP's alarm, which its own delay ends inside a latent resume no watch
// sees: its end is told at the same 10 s (Tick). An alarm the host raised for a client runs no BP delay and is ended there too.
void PostCrate(const sg::Call& c) {
    if (!K::IsHost() || !c.object) return;
    Tell(c.object);
    if (!K::GetBool(c.object, L"alarm")) return;
    for (const Deadline& d : g_alarms)
        if (d.prop.Get() == c.object) return;
    g_alarms.push_back({ue_wrap::CachedObjRef{}, N::NowMs() + kOwnAlarmMs, false});
    g_alarms.back().prop.Set(c.object);
}

// CLIENT: a knife's blood is asked once a knife, after its own upd bloodied this copy (the stab is this player's own); HOST: told.
void PostKnife(const sg::Call& c) {
    if (K::IsHost()) return Tell(c.object);
    if (!ClientOwn(c) || !K::GetBool(c.object, L"bloody")) return;
    if (const uint32_t eid = EidOf(c.object); eid && g_bloodAsked.insert(eid).second) AskHost(c.object, kOpBlood);
}

// ---- the host's half ----

Op OpOf(const N::PropActRequestPayload& req) { return static_cast<Op>(static_cast<uint8_t>(req.verb[0])); }

std::optional<Tally> Judge(N::Session&, uint8_t slot, const N::PropActRequestPayload& req, void* prop) {
    const Op op = OpOf(req);
    if (op == 0 || op >= kOpEnd || !K::ZeroFrom(req.verb, 1) || KindOf(prop) != kOpKind[op]) return Tally::FitFamilyArg;
    const uint32_t eid = EidOf(prop);
    const bool now = op == kOpAlarm  ? !K::GetBool(prop, L"alarm")                // alarmed already
                   : op == kOpWake   ? !K::CompActive(prop, L"obelisk_loop") && !g_loose.count(eid)
                   : op == kOpPull   ? !g_loose.count(eid)                        // loose already
                   : op == kOpToy    ? !K::Comp(prop, L"a")                       // flying already
                   : op == kOpBlood  ? !K::GetBool(prop, L"bloody")
                                     : true;
    if (!now) return Tally::FitFamilyRule;
    if (!coop::prop_act_judge::TakeBudget(static_cast<uint8_t>(N::PropActFamily::Curio), slot)) return Tally::FitFamilyBudget;
    return std::nullopt;
}

// HOST: a client's crate alarm, as the crate's own first use runs it without its player's parts (they jerk player 0's view, the
// host's): the treehouse's tank shooter, else an Ariral slapper 100 m off (both cross as NPCs), then its alarm for 10 s.
void HostAlarm(void* o) {
    K::SetBool(o, L"alarm", true);
    const int32_t os = R::FindPropertyOffset(R::ClassOf(o), L"slapper");
    void** const slapper = os >= 0 ? reinterpret_cast<void**>(static_cast<char*>(o) + os) : nullptr;
    if (slapper && !(*slapper && R::IsLive(*slapper))) {
        void* shooter = nullptr;
        if (void* const gm = K::Comp(o, L"gamemode")) {
            ue_wrap::ParamFrame k(R::FindDispatchFunctionCached(R::ClassOf(gm), L"getObjectFromKey"));
            void* tree = nullptr;
            if (k.valid() && k.Set<R::FName>(L"itemToFind", ue_wrap::fname_utils::StringToFName(L"treehouse")) && ue_wrap::Call(gm, k))
                tree = k.Get<void*>(L"output");
            if (tree && R::IsLive(tree) && K::IsKind(tree, L"treehouse_C")) {
                ue_wrap::ParamFrame t(R::FindDispatchFunctionCached(R::ClassOf(tree), L"tryspawntankshooter"));
                if (t.valid() && ue_wrap::Call(tree, t)) shooter = t.Get<void*>(L"output_get");
            }
        }
        if (!(shooter && R::IsLive(shooter))) {
            ue_wrap::FVector at{};
            E::TryGetActorLocation(o, at);
            const float a = static_cast<float>(N::NowMs() % 360) * 3.14159265f / 180.f;
            const ue_wrap::FVector to{at.X + 10000.f * std::cos(a), at.Y + 10000.f * std::sin(a), at.Z + 2500.f};
            const CR::Resolved r = CR::ResolveClass(L"arirSlapper_C", CR::AnyFamily(), CR::Load::Immediate);
            if (r.state == CR::ClassState::Found && r.cls) *slapper = E::SpawnActor(r.cls, to);
        }
    }
    g_alarms.push_back({ue_wrap::CachedObjRef{}, N::NowMs() + kAlarmMs, true});
    g_alarms.back().prop.Set(o);
    K::Sound(o, L"arircratealarm", true);
}

bool RunAction(void* o, uint8_t action, void* player) {
    ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(o), L"actionOptionIndex"));
    return f.valid() && f.Set<void*>(L"player", player) && f.Set<uint8_t>(L"action", action) && ue_wrap::Call(o, f);
}

// The verb on the host's copy, as the asker's press would have run it, inside its feedback scope (the engine holds it).
bool ApplyHostRun(N::Session&, uint8_t slot, const N::PropActRequestPayload& req, void* prop) {
    const K::HostRunScope running;
    const Op op = OpOf(req);
    const uint32_t eid = EidOf(prop);
    switch (op) {
    case kOpAlarm: HostAlarm(prop); break;
    case kOpLamp:
    case kOpRune:
    case kOpToy:
        if (!RunAction(prop, kActUse, K::BodyOf(slot))) return false;
        break;
    case kOpWake: {
        // Its walk box's touch, as that player's body: the box shuts and the 10 s wake runs here.
        ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(prop), kRowObeliskWalk.Name()));
        if (!f.valid() || !f.Set<void*>(L"OtherActor", K::BodyOf(slot)) || !ue_wrap::Call(prop, f)) return false;
        break;
    }
    case kOpPull:
        g_loose.insert(eid);
        Loosen(prop);
        break;
    case kOpSky:
        K::Run0(prop, L"Capture");
        ++g_captures[eid];
        break;
    case kOpBlood:
        K::SetBool(prop, L"bloody", true);
        K::Run0(prop, L"upd");
        break;
    default: return false;
    }
    UE_LOGI("prop_act_curio: HOST slot %u's %s of eid %u ran", static_cast<unsigned>(slot), kOpName[op], eid);
    coop::prop_act_state::Changed(prop);
    return true;
}

void OnDisconnect() {
    g_loose.clear();
    g_pullAsked.clear();
    g_bloodAsked.clear();
    g_captures.clear();
    g_toyTold.clear();
    g_alarms.clear();
    g_flashes.clear();
    g_applying = nullptr;
}

// ---- the registry's entry ----

const PF::WatchDef kWatches[] = {
    {kRowNestHit, kTagBase + 0, nullptr, "wasp nest woken", kTellDead, &PostTell},
    {kRowNestWater, kTagBase + 1, nullptr, "wasp nest in water", kTellDead, &PostTell},
    {kRowCrateUse, kTagBase + 2, &PreCrate, "arir crate alarm", kDead, &PostCrate},
    {kRowLampUse, kTagBase + 3, &PreUse, "arir lamp switch", kDead, &PostTell},
    {kRowRuneUse, kTagBase + 4, &PreUse, "rune grab", kDead, &PostTell},
    {kRowRuneActive, kTagBase + 5, nullptr, "rune lights", kTellDead, &PostTell},
    {kRowDodecWake, kTagBase + 6, nullptr, "dodecahedron waking", kTellDead, &PostTell},
    {kRowObeliskWalk, kTagBase + 7, &PreObeliskWalk, "obelisk waking", kDead, &PostTell},
    {kRowObeliskHook, kTagBase + 8, &PreObeliskHook, "obelisk pull", kDead, &PostTell},
    {kRowSkyUse, kTagBase + 9, &PreUse, "sky piece capture", kDead, &PostTell},
    {kRowToyUse, kTagBase + 10, &PreUse, "water toy start", kDead, nullptr},
    {kRowToyStart, kTagBase + 11, nullptr, "water toy flight", kTellDead, &PostTell},
    {kRowToyTick, kTagBase + 12, nullptr, "water toy flight's end", kTellDead, &PostTell},
    {kRowSauceTick, kTagBase + 13, &PreHostOnly, "sauce pour", kGateDead, &PostTell},
    {kRowVargCoal, kTagBase + 14, &PreHostOnly, "varg to coal", kGateDead, &PostTell},
    {kRowVargWater, kTagBase + 15, &PreHostOnly, "varg in water", kGateDead, &PostTell},
    {kRowKnifeUpd, kTagBase + 16, nullptr, "ritual knife blood", kDead, &PostKnife},
    {kRowFurSlot1, kTagBase + 17, &PreHostOnly, "furfur altar slot", kGateDead, &PostTell},
    {kRowFurSlot2, kTagBase + 18, &PreHostOnly, "furfur altar slot", kGateDead, &PostTell},
    {kRowFurTick, kTagBase + 19, &PreHostOnly, "furfur altar waking", kGateDead, &PostTell},
};

const PF::Family kFamily = {
    .id = static_cast<uint8_t>(N::PropActFamily::Curio),
    .name = "curio",
    .target = EL::ElementType::Prop,
    .apply = PF::Apply::HostRun,
    .watches = kWatches,
    .watchCount = sizeof(kWatches) / sizeof(kWatches[0]),
    .judge = &Judge,
    .onDisconnect = &OnDisconnect,
    .budget = {4.0f, 2.0f},
    .applyHostRun = &ApplyHostRun,
    // An obelisk's walk box is wide and a hook's line long (the fork's lane allowed 15 m); the curios' other verbs are presses at
    // the use trace's length, which bounds the asker's own call.
    .reachUU = 1500.0f,
    .ignoresHold = true,   // a verb on a curio does not move it, which the host may carry
    .onReply = &K::OnReply,
    .stateKind = kStateKind,
    .stateClasses = kClasses,
    .read = &Read,
    .write = &Write,
    .valid = &Valid,
    .signature = &Signature,
};
const PF::Registrar kRegister(kFamily);

}  // namespace

// HOST: an alarm the host raised for a client ends at its deadline: nothing announces it, since no BP delay runs for it (HostAlarm
// writes the BP's alarm itself). CLIENT: a furfur altar's flash ends. Each list holds the few raised, read only at their deadlines.
void Tick() {
    if (g_alarms.empty() && g_flashes.empty()) return;
    const uint64_t now = N::NowMs();
    for (size_t i = 0; i < g_alarms.size();) {
        if (now < g_alarms[i].at) {
            ++i;
            continue;
        }
        void* const crate = g_alarms[i].prop.Get();
        const bool ours = g_alarms[i].ours;
        g_alarms.erase(g_alarms.begin() + static_cast<std::ptrdiff_t>(i));
        if (!crate || !K::IsHost()) continue;
        if (ours) {
            K::Sound(crate, L"arircratealarm", false);
            K::Sound(crate, L"arircratealarm_s", true);
            K::SetBool(crate, L"alarm", false);
        }
        Tell(crate);
    }
    for (size_t i = 0; i < g_flashes.size();) {
        if (now < g_flashes[i].at) {
            ++i;
            continue;
        }
        if (void* const altar = g_flashes[i].prop.Get()) K::SetVisible(altar, L"pointlight", false);
        g_flashes.erase(g_flashes.begin() + static_cast<std::ptrdiff_t>(i));
    }
}

}  // namespace coop::prop_act_curio
