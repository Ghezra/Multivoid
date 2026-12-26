// coop/props/prop_act_car_charger.cpp -- the car battery charger's clips and a loose ATV battery's charge, on the prop-verb lane.
//
// 0.9.0n. The car battery charger (prop_carBatteryCharger_C) charges an ATV battery (prop_atvcarbattery_C) in its own tick, a
// sixtieth of a point a second, while its cord is in and both clips sit on the battery, red on red and blue on blue. A clip goes on
// in its used event and off at the drag's start, on the machine of the player who moved it. The host owns both: a client's clip move
// is made on its copy by the drag, then asked as the clips it left; the host sets them on its own. The clips, the cord and the done
// flag are the charger's state, a battery's charge and pins the battery's. A client's own tick is refused, and its own cord event is
// put back to the host's. A charger's state waits for the batteries it names. Game thread.

#include "prop_act_kit.h"  // co-located private header

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/element/element.h"
#include "coop/element/registry.h"
#include "coop/net/net_clock.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/props/prop_act_families.h"
#include "coop/props/prop_act_judge.h"
#include "coop/props/prop_act_state.h"

#include "ue_wrap/core/component_calls.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/facts/function_row.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>
#include <unordered_map>
#include <vector>

namespace coop::prop_act_car_charger {
namespace {

namespace N  = coop::net;
namespace R  = ue_wrap::reflection;
namespace EL = coop::element;
namespace OI = ue_wrap::object_index;
namespace sg = ue_wrap::script_gate;
namespace PF = coop::prop_act_families;
namespace PS = coop::prop_act_state;
namespace K  = coop::prop_act_kit;
using coop::prop_act_host::Tally;

UE_FACT_FN(kRowTick, "prop_act_car_charger", L"prop_carBatteryCharger_C", L"ReceiveTick", Declared);
// setBulb runs after a clip's release (used, through Setup), each cord in or out and a done that flips in its tick; a drag's start
// (actionOptionIndex) takes a clip off without it.
UE_FACT_FN(kRowSetBulb, "prop_act_car_charger", L"prop_carBatteryCharger_C", L"setBulb", Declared);
UE_FACT_FN(kRowDrag, "prop_act_car_charger", L"prop_carBatteryCharger_C", L"actionOptionIndex", Declared);
constexpr int kTag = 0x43434847;   // 'CCHG'

constexpr const wchar_t* kCharger = L"prop_carBatteryCharger_C";
constexpr const wchar_t* kBattery = L"prop_atvcarbattery_C";
constexpr const wchar_t* kChargerClasses[] = {kCharger, nullptr};
constexpr const wchar_t* kBatteryClasses[] = {kBattery, nullptr};
constexpr uint8_t kChargerKind = static_cast<uint8_t>(N::PropActFamily::CarCharger);
constexpr uint8_t kBatteryKind = static_cast<uint8_t>(N::PropActFamily::CarBattery);
constexpr uint8_t kOpClips = 1;
constexpr uint8_t kRedToRed = 1, kBlueToRed = 2, kDone = 4, kCord = 8, kClips = kRedToRed | kBlueToRed;
constexpr uint8_t kPinRed = 1, kPinBlue = 2;

// A charger's state, and the clips a client asks for: the battery each clip is on (0 none), then the flags.
#pragma pack(push, 1)
struct Row {
    uint32_t red;
    uint32_t blue;
    uint8_t flags;
};
#pragma pack(pop)
static_assert(sizeof(Row) == 9, "the car charger's state is 9 bytes");

R::InstanceOffset s_red(L"carBatteryRed"), s_blue(L"carBatteryBlue");
void** Clip(void* ch, R::InstanceOffset& at) {
    const int32_t off = ch ? at.Of(ch) : -1;
    return off >= 0 ? reinterpret_cast<void**>(static_cast<char*>(ch) + off) : nullptr;
}

uint32_t EidOf(void* actor) {
    if (!actor || !R::IsLive(actor)) return 0u;
    const EL::ElementId eid = EL::Registry::Get().EidForActor(actor);
    return eid == EL::kInvalidId ? 0u : static_cast<uint32_t>(eid);
}
void* BatteryOf(uint32_t eid) {
    void* const a = eid ? EL::LiveActorOfType(static_cast<EL::ElementId>(eid), EL::ElementType::Prop) : nullptr;
    return K::IsKind(a, kBattery) ? a : nullptr;
}

std::vector<void*> All(const wchar_t* cls) {
    std::vector<void*> out;
    if (void* const c = OI::ClassByName(cls))
        OI::ForEachInstance(c, [](void* ctx, void* obj, int32_t) {
            if (obj && R::IsLive(obj) && !R::NameStartsWith(R::NameOf(obj), L"Default__"))
                static_cast<std::vector<void*>*>(ctx)->push_back(obj);
        }, &out);
    return out;
}

bool ReadRow(void* ch, Row& r) {
    void** const red = Clip(ch, s_red);
    void** const blue = Clip(ch, s_blue);
    if (!red || !blue) return false;
    r = Row{EidOf(*red), EidOf(*blue),
            static_cast<uint8_t>((K::GetBool(ch, L"pluggedRedToRed") ? kRedToRed : 0) | (K::GetBool(ch, L"pluggedBlueToRed") ? kBlueToRed : 0) |
                                 (K::GetBool(ch, L"doneCharging") ? kDone : 0) | (K::GetBool(ch, L"plugged") ? kCord : 0))};
    return true;
}

bool g_applying = false;   // this file writes a charger: its setBulb is no player's move

bool WriteRow(void* ch, const Row& r) {
    void** const red = Clip(ch, s_red);
    void** const blue = Clip(ch, s_blue);
    void* const redOn = BatteryOf(r.red);
    void* const blueOn = BatteryOf(r.blue);
    if (!red || !blue || (r.red && !redOn) || (r.blue && !blueOn)) return false;
    *red = redOn;
    *blue = blueOn;
    K::SetBool(ch, L"pluggedRedToRed", (r.flags & kRedToRed) != 0);
    K::SetBool(ch, L"pluggedBlueToRed", (r.flags & kBlueToRed) != 0);
    K::SetBool(ch, L"doneCharging", (r.flags & kDone) != 0);
    K::SetBool(ch, L"plugged", (r.flags & kCord) != 0);
    g_applying = true;
    ue_wrap::component_calls::CallParamlessNamed(ch, L"setBulb");
    g_applying = false;
    return true;
}

bool SameClips(const Row& a, const Row& b) {
    return a.red == b.red && a.blue == b.blue && (a.flags & kClips) == (b.flags & kClips);
}

// ---- the host's half ----

// Each battery's pins as the host's chargers' clips leave them: a clip names the pin it is on by its polarity.
void SetPins(const std::vector<void*>& batteries) {
    std::unordered_map<void*, uint8_t> pins;
    for (void* ch : All(kCharger)) {
        void** const red = Clip(ch, s_red);
        void** const blue = Clip(ch, s_blue);
        if (red && *red) pins[*red] |= K::GetBool(ch, L"pluggedRedToRed") ? kPinRed : kPinBlue;
        if (blue && *blue) pins[*blue] |= K::GetBool(ch, L"pluggedBlueToRed") ? kPinRed : kPinBlue;
    }
    for (void* bat : batteries) {
        const auto it = pins.find(bat);
        const uint8_t p = it == pins.end() ? 0 : it->second;
        K::SetBool(bat, L"plugged_red", (p & kPinRed) != 0);
        K::SetBool(bat, L"plugged_blue", (p & kPinBlue) != 0);
    }
}

std::optional<Tally> Judge(N::Session&, uint8_t slot, const N::PropActRequestPayload& req, void*) {
    Row r{};
    std::memcpy(&r, req.verb + 1, sizeof(r));
    if (req.verb[0] != kOpClips || !K::ZeroFrom(req.verb, 1 + sizeof(r))) return Tally::FitFamilyArg;
    if ((r.red && !BatteryOf(r.red)) || (r.blue && !BatteryOf(r.blue))) return Tally::FitFamilyRule;
    if (!coop::prop_act_judge::TakeBudget(kChargerKind, slot)) return Tally::FitFamilyBudget;
    return std::nullopt;
}

// The asker's clips on the host's copy; the cord and the done flag stay the host's.
bool ApplyHostRun(N::Session&, uint8_t slot, const N::PropActRequestPayload& req, void* target) {
    const K::HostRunScope running;
    Row r{}, now{};
    std::memcpy(&r, req.verb + 1, sizeof(r));
    if (!ReadRow(target, now)) return false;
    r.flags = static_cast<uint8_t>((r.flags & kClips) | (now.flags & ~kClips));
    if (!WriteRow(target, r)) return false;
    const std::vector<void*> batteries = All(kBattery);
    SetPins(batteries);
    PS::Changed(target);
    for (void* bat : batteries) PS::Changed(bat);
    UE_LOGI("prop_act_car_charger: HOST slot %u's clips on car charger eid %u (red on %u, blue on %u, flags %u)",
            static_cast<unsigned>(slot), EidOf(target), r.red, r.blue, static_cast<unsigned>(r.flags));
    return true;
}

// ---- the client's half ----

std::unordered_map<uint32_t, Row> g_told;   // the host's last word on each charger, by eid: this copy differing is this player's move
// The cord put-backs of a charger since the host's last word or the last one that held, and the earliest the next may run: past
// kFreeReplugs the wait doubles from 2 s to a minute, so a cord something else keeps flipping is not fought at every look.
struct Replug {
    uint8_t tries = 0;
    uint64_t after = 0;
};
std::unordered_map<uint32_t, Replug> g_replug;
constexpr uint8_t kFreeReplugs = 3;
uint32_t g_replugs = 0;

void PutCordBack(void* ch, uint32_t eid, const Row& told, bool in) {
    Replug& rp = g_replug[eid];
    const uint64_t t = N::NowMs();
    if (t < rp.after) return;
    if (rp.tries < 0xFF) ++rp.tries;
    if (rp.tries > kFreeReplugs) {
        rp.after = t + std::min<uint64_t>(2000ull << std::min<int>(rp.tries - kFreeReplugs - 1, 5), 60000ull);
        if (rp.tries == kFreeReplugs + 1)
            UE_LOGW("prop_act_car_charger: car charger eid %u's cord was put back %u times here and something flips it again -- put "
                    "back less often", eid, static_cast<unsigned>(kFreeReplugs));
    }
    K::SetBool(ch, L"plugged", (told.flags & kCord) != 0);
    g_applying = true;
    ue_wrap::component_calls::CallParamlessNamed(ch, L"setBulb");
    g_applying = false;
    if (++g_replugs == 1 || g_replugs % 100 == 0)
        UE_LOGI("prop_act_car_charger: car charger eid %u's cord read %s here -- the host's %s put back (#%u)", eid, in ? "in" : "out",
                (told.flags & kCord) ? "in" : "out", g_replugs);
}

// This player's clip move, as its used event or drag left it here, against the host's last word.
void ClientLook(void* ch) {
    const uint32_t eid = EidOf(ch);
    const auto told = g_told.find(eid);
    if (g_applying || !eid || told == g_told.end()) return;
    // [dev] the red: another writer of this client's cord reads it the other way at every look.
    static unsigned s_flipped = 0;
    static const bool s_cordOff = coop::config::ResolveFlag(coop::config_registry::rows::car_charger_cord_off);
    if (s_cordOff) {
        UE_LOGI("[REFUSE] cord refused (#%u)", ++s_flipped);
        K::SetBool(ch, L"plugged", (told->second.flags & kCord) == 0);
    }
    Row now{};
    if (!ReadRow(ch, now)) return;
    if ((now.flags ^ told->second.flags) & kCord) PutCordBack(ch, eid, told->second, (now.flags & kCord) != 0);
    else g_replug.erase(eid);   // the last put-back held
    if (SameClips(told->second, now)) return;
    const bool ok = K::Ask(ch, EL::ElementType::Prop, N::PropActFamily::CarCharger, kOpClips, &now, sizeof(now));
    now.flags = static_cast<uint8_t>((now.flags & kClips) | (told->second.flags & ~kClips));
    told->second = now;   // asked once; the host's word answers
    UE_LOGI("prop_act_car_charger: CLIENT moved a clip of car charger eid %u (red on %u, blue on %u, flags %u) -- asked (ok=%d)", eid,
            now.red, now.blue, static_cast<unsigned>(now.flags), ok ? 1 : 0);
}

// ---- the watches ----

sg::Verdict PreTick(const sg::Call& c) { return c.object && K::IsClient() ? sg::Verdict::Cancel : sg::Verdict::Run; }

// The host's charger ticks only while its cord is in, and that tick charges its clips' battery.
void PostTick(const sg::Call& c) {
    if (!c.object || !K::IsHost()) return;
    PS::Changed(c.object);
    void** const red = Clip(c.object, s_red);
    void** const blue = Clip(c.object, s_blue);
    if (red && *red) PS::Changed(*red);
    if (blue && *blue && (!red || *blue != *red)) PS::Changed(*blue);
}

void PostChange(const sg::Call& c) {
    if (!c.object) return;
    if (K::IsClient()) return ClientLook(c.object);
    if (!K::IsHost() || g_applying) return;
    PS::Changed(c.object);
    for (void* bat : All(kBattery)) PS::Changed(bat);
}

void OnDisconnect() {
    g_told.clear();
    g_replug.clear();
    g_replugs = 0;
}

// ---- the states ----

bool ReadCharger(void* ch, uint8_t* buf, uint8_t& len) {
    Row r{};
    if (!ReadRow(ch, r)) return false;
    std::memcpy(buf, &r, sizeof(r));
    len = sizeof(r);
    return true;
}

bool WriteCharger(void* ch, const uint8_t* buf, uint8_t, bool) {
    Row r{};
    std::memcpy(&r, buf, sizeof(r));
    if (!WriteRow(ch, r)) return false;   // a battery it names is not here yet: held, and tried again as one comes
    const uint32_t eid = EidOf(ch);
    g_told[eid] = r;
    g_replug.erase(eid);
    return true;
}

bool ValidCharger(const uint8_t* buf, uint8_t len) { return len == sizeof(Row) && buf[sizeof(Row) - 1] <= (kClips | kDone | kCord); }

bool ReadBattery(void* bat, uint8_t* buf, uint8_t& len) {
    const float* const charge = K::FloatAt(bat, L"battery");
    if (!charge) return false;
    const float v = std::clamp(*charge, 0.f, 100.f);
    std::memcpy(buf, &v, sizeof(v));
    buf[4] = static_cast<uint8_t>((K::GetBool(bat, L"plugged_red") ? kPinRed : 0) | (K::GetBool(bat, L"plugged_blue") ? kPinBlue : 0));
    len = 5;
    return true;
}

bool WriteBattery(void* bat, const uint8_t* buf, uint8_t, bool) {
    float* const charge = K::FloatAt(bat, L"battery");
    if (!charge) return false;
    std::memcpy(charge, buf, sizeof(*charge));
    K::SetBool(bat, L"plugged_red", (buf[4] & kPinRed) != 0);
    K::SetBool(bat, L"plugged_blue", (buf[4] & kPinBlue) != 0);
    // Every battery's state is told to a joiner, so its first landing is where a charger held for it can take its clips.
    if (PS::HeldOf(kChargerKind))
        for (void* ch : All(kCharger)) PS::Retry(ch);
    return true;
}

bool ValidBattery(const uint8_t* buf, uint8_t len) {
    float v = -1.f;
    if (len != 5 || buf[4] > (kPinRed | kPinBlue)) return false;
    std::memcpy(&v, buf, sizeof(v));
    return std::isfinite(v) && v >= 0.f && v <= 100.f;
}

// Told at each half point of the charge, and when a pin moves.
uint64_t BatterySignature(const uint8_t* buf, uint8_t) {
    float v = 0.f;
    std::memcpy(&v, buf, sizeof(v));
    return static_cast<uint64_t>(v * 2.f) << 2 | buf[4];
}

constexpr const char* kDead = "a client's car battery charger clips and charges on its own copy alone";
const PF::WatchDef kWatches[] = {{kRowTick, kTag, &PreTick, "a car battery charger's charge", kDead, &PostTick},
                                 {kRowSetBulb, kTag, nullptr, "a car battery charger's clip", kDead, &PostChange},
                                 {kRowDrag, kTag, nullptr, "a car battery charger's drag", kDead, &PostChange}};

const PF::Family kFamily = {
    .id = kChargerKind,
    .name = "car charger",
    .target = EL::ElementType::Prop,
    .apply = PF::Apply::HostRun,
    .watches = kWatches,
    .watchCount = sizeof(kWatches) / sizeof(kWatches[0]),
    .judge = &Judge,
    .onDisconnect = &OnDisconnect,
    .budget = {8.0f, 4.0f},
    .queueDepth = 4,
    .applyHostRun = &ApplyHostRun,
    .reachUU = 400.0f,
    .wanted = true,   // the clips as they are now, whatever an earlier ask said
    .ignoresHold = true,
    .onReply = &K::OnReply,
    .stateKind = kChargerKind,
    .stateClasses = kChargerClasses,
    .read = &ReadCharger,
    .write = &WriteCharger,
    .valid = &ValidCharger,
};
const PF::Registrar kRegister(kFamily);

const PF::Family kBatteryFamily = {
    .id = kBatteryKind,
    .name = "ATV battery",
    .target = EL::ElementType::Prop,
    .apply = PF::Apply::None,
    .stateKind = kBatteryKind,
    .stateClasses = kBatteryClasses,
    .read = &ReadBattery,
    .write = &WriteBattery,
    .valid = &ValidBattery,
    .signature = &BatterySignature,
};
const PF::Registrar kRegisterBattery(kBatteryFamily);

}  // namespace
}  // namespace coop::prop_act_car_charger
