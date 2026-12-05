// coop/dev/prop_act_port_drill.cpp -- see coop/dev/prop_act_port_drill.h. The arm, its steps, the words, the verdict and the tick;
// the halves are prop_act_port_drill_host.cpp and prop_act_port_drill_peers.cpp.
//
// Every verdict is decided by an event: the host's own run of a step's verb (prop_act_host's dev hook) or its commit, a word the
// asker sent behind its ask's answer on the one ordered stream, or the witness's read of its copy behind the host's state. A bound
// only says INVALID.

#include "coop/dev/prop_act_port_drill.h"

#include "prop_act_port_drill_detail.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/dev/drill_marker.h"
#include "coop/element/registry.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/props/prop_act_families.h"
#include "coop/props/prop_act_state.h"

#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"

#include <windows.h>

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace coop::dev::prop_act_port_drill::detail {

namespace RV = coop::rig_verdict;
namespace DM = coop::dev::drill_marker;
namespace PF = coop::prop_act_families;
using coop::net::PropActFamily;

namespace {

coop::net::Session* g_session = nullptr;
bool g_ended = false, g_started = false;
uint32_t g_markBase = 0, g_read = 0;
// A batch: the arms of the row's comma list, the one running, and the sync between them. After an arm's verdict every peer moves
// on: a client says it is ready (kArmReady), and the host starts the next arm (kArmStart) once its clients are; the words of the
// old arm that cross are dropped (a client's before its ready word, the host's before its start word).
std::vector<Arm> g_arms;
size_t g_armIdx = 0;
bool g_syncing = false;              // between an arm's verdict and the next arm's start
bool g_readyFrom[3] = {};            // HOST: the clients ready for the arm g_armIdx names
bool g_batchDone = false;
uint64_t g_armAt = 0;                // when the running arm started

constexpr uint8_t F(PropActFamily f) { return static_cast<uint8_t>(f); }
constexpr Press kAct = Press::Action, kCall = Press::Call;

// The steps of each arm. A verb the host runs (HostRun) is judged at its run; a client's own use (Consume) at its commit.
const Step kCurio[] = {
    {"arir lamp switch", L"prop_arirLamp_C", F(PropActFamily::Curio), false, kAct, 4, nullptr, nullptr, nullptr, true},
    {"sky piece capture", L"prop_skypiece_C", F(PropActFamily::Curio), false, kAct, 4, nullptr, nullptr, nullptr, true},
    {"water toy start", L"prop_watoy_C", F(PropActFamily::Curio), false, kAct, 4, nullptr, nullptr, nullptr, true},
    {"arir crate alarm", L"prop_arirContainer_v2_C", F(PropActFamily::Curio), false, kAct, 4, nullptr, nullptr, nullptr, true},
};
const Step kCritter[] = {
    {"duck quack", L"prop_duc_C", F(PropActFamily::Critter), false, kAct, 4, nullptr, nullptr, nullptr, true},
    {"argm take", L"prop_argm_C", F(PropActFamily::Critter), false, kAct, 4, nullptr, nullptr, nullptr, true},
};
const Step kStock[] = {
    {"pizza lid", L"prop_pizza_C", F(PropActFamily::Stock), false, kAct, 10, nullptr, nullptr, nullptr, true},
    {"librarian light", L"prop_librarian_C", F(PropActFamily::Stock), false, kCall, 0, L"attemptIgnite", nullptr, nullptr, true},
};
const Step kConsume[] = {
    {"pumpkin pie slice", L"prop_pumpkinpie_C", F(PropActFamily::Consume), true, kAct, 4, nullptr, nullptr, nullptr, true},
    {"gamer yogurt open", L"prop_arirGamerYogur_C", F(PropActFamily::Consume), true, kAct, 4, nullptr, nullptr, nullptr, true},
    {"disc box take", L"prop_discBox_C", F(PropActFamily::Consume), true, kAct, 7, nullptr, nullptr, nullptr, true},
    {"grill lid take", L"prop_bbq_C", F(PropActFamily::Consume), true, kAct, 7, nullptr, nullptr, nullptr, true},
    {"pizza bite", L"prop_pizza_C", F(PropActFamily::Consume), true, kAct, 4, nullptr, nullptr, nullptr, true},
};
const Step kGadget[] = {
    {"tripod turn", L"prop_vidcamTripod_C", F(PropActFamily::Gadget), false, Press::Turn, 0, nullptr, nullptr, nullptr, true},
    {"clock alarm switch", L"prop_tableclock_C", F(PropActFamily::Gadget), false, kAct, 5, nullptr, nullptr, nullptr, true},
};
// The kitchen: the microwave's timer and its start (its copy powered, as a cord would), the mini oven's switch and dial (the
// knob looked at). The grill, an arm of its own (a row of six props runs past the walk's reach): its fire put out (the host seeds
// it burning, with coals) and lit (another, seeded out).
const Step kKitchen[] = {
    {"microwave timer", L"prop_microwave_C", F(PropActFamily::Kitchen), false, kAct, 4, nullptr, nullptr, nullptr, true},
    {"microwave start", L"prop_microwave_C", F(PropActFamily::Kitchen), false, kAct, 8, L"powered", nullptr, nullptr, true},
    {"mini oven switch", L"prop_minioven_C", F(PropActFamily::Kitchen), false, kAct, 4, L"input_switch", nullptr, nullptr, true},
    {"mini oven dial", L"prop_minioven_C", F(PropActFamily::Kitchen), false, kAct, 4, L"input_temp", nullptr, nullptr, true},
};
const Step kGrill[] = {
    {"grill put out", L"prop_bbq_C", F(PropActFamily::Kitchen), false, kAct, 4, nullptr, nullptr, nullptr, true},
    {"grill ignite", L"prop_bbq_C", F(PropActFamily::Kitchen), false, kCall, 0, L"attemptIgnite", nullptr, nullptr, true},
};
const Step kTouch[] = {
    {"carrot slice", L"prop_carrot_C", F(PropActFamily::Touch), false, kCall, 0, L"slice", nullptr, nullptr, false},
    {"spooky pumpkin take", L"prop_spookyPumpkin_C", F(PropActFamily::Touch), false, kAct, 4, nullptr, nullptr, nullptr, false},
    {"safe opening", L"prop_safe_C", F(PropActFamily::Touch), false, kCall, 0, L"opened", nullptr, nullptr, false},
};
const Step kShot[] = {
    {"cookinator shot", L"prop_cookingFood_rawSteak_C", F(PropActFamily::Shot), false, Press::Fired, 0, L"prop_cookinator_C",
     nullptr, nullptr, false},
};
const Step kSelf[] = {
    {"car keys", nullptr, F(PropActFamily::Self), false, Press::CarKeys, 0, nullptr, nullptr, nullptr, false},
    {"eaten banana's husk", nullptr, F(PropActFamily::Self), false, Press::HandEat, 0, L"eaten", L"banana", L"prop_food_banana_C",
     false},
};
// The forged arm's one step: the asker's Self ask names the witness's player (the peers' file builds it).
const Step kForged[] = {
    {"forged leftover", nullptr, F(PropActFamily::Self), false, Press::HandEat, 0, nullptr, L"banana", L"prop_food_banana_C", false},
};
// The tell arm's: the host's own player switches the lamp. The gate arm's: the asker's copy of a coal varg takes a water entry.
// The join arm's: the props whose state the host seeds before the joiner's cut.
const Step kTell[] = {
    {"host's own lamp switch", L"prop_arirLamp_C", F(PropActFamily::Curio), false, kAct, 4, nullptr, nullptr, nullptr, true},
};
const Step kGate[] = {
    {"varg in water", L"prop_varg_C", F(PropActFamily::Curio), false, kCall, 0, L"enteredTheWater", nullptr, nullptr, false},
};
const Step kJoin[] = {
    {"arir lamp", L"prop_arirLamp_C", F(PropActFamily::Curio), false, kAct, 0, nullptr, nullptr, nullptr, true},
    {"argm", L"prop_argm_C", F(PropActFamily::Critter), false, kAct, 0, nullptr, nullptr, nullptr, true},
    {"pizza", L"prop_pizza_C", F(PropActFamily::Stock), false, kAct, 0, nullptr, nullptr, nullptr, true},
    {"table clock", L"prop_tableclock_C", F(PropActFamily::Gadget), false, kAct, 0, nullptr, nullptr, nullptr, true},
    {"microwave", L"prop_microwave_C", F(PropActFamily::Kitchen), false, kAct, 0, nullptr, nullptr, nullptr, true},
};

template <size_t N>
const Step* Of(const Step (&a)[N], size_t& n) {
    n = N;
    return a;
}

char Mark() {
    switch (WhoAmI()) {
    case Who::Host:  return 'H';
    case Who::Asker: return 'A';
    default:         return 'W';
    }
}

const char* TagOf(Arm arm) {
    static const char* const kTags[] = {"actport",         "actport-curio", "actport-critter", "actport-stock", "actport-consume",
                                        "actport-gadget",  "actport-touch", "actport-shot",    "actport-self",  "actport-forged",
                                        "actport-tell",    "actport-gate",  "actport-join",  "actport-kitchen", "actport-grill"};
    static_assert(sizeof(kTags) / sizeof(kTags[0]) == static_cast<size_t>(Arm::Grill) + 1, "a tag for every arm");
    return kTags[static_cast<size_t>(arm)];
}

}  // namespace

// The row's arms, in order; an unknown name is no arm. Read once.
const std::vector<Arm>& Arms() {
    static const std::vector<Arm> arms = [] {
        std::vector<Arm> out;
        const std::string v = coop::config::ResolveString(::coop::config_registry::rows::prop_act_port_drill);
        static const char* const kNames[] = {"off", "curio", "critter", "stock", "consume", "gadget", "touch", "shot", "self",
                                             "forged", "tell", "gate", "join", "kitchen", "grill"};
        size_t at = 0;
        while (at <= v.size() && out.size() < 31) {   // a batch index rides five bits of the ready word
            const size_t comma = v.find(',', at);
            const std::string name = v.substr(at, comma == std::string::npos ? std::string::npos : comma - at);
            for (size_t i = 1; i < sizeof(kNames) / sizeof(kNames[0]); ++i)
                if (name == kNames[i]) out.push_back(static_cast<Arm>(i));
            if (comma == std::string::npos) break;
            at = comma + 1;
        }
        return out;
    }();
    return arms;
}

Arm CurrentArm() {
    const std::vector<Arm>& arms = Arms();
    return g_armIdx < arms.size() ? arms[g_armIdx] : Arm::Off;
}

size_t ArmIndex() { return g_armIdx; }

const Step* Steps(size_t& n) {
    switch (CurrentArm()) {
    case Arm::Curio:   return Of(kCurio, n);
    case Arm::Critter: return Of(kCritter, n);
    case Arm::Stock:   return Of(kStock, n);
    case Arm::Consume: return Of(kConsume, n);
    case Arm::Gadget:  return Of(kGadget, n);
    case Arm::Touch:   return Of(kTouch, n);
    case Arm::Shot:    return Of(kShot, n);
    case Arm::Self:    return Of(kSelf, n);
    case Arm::Forged:  return Of(kForged, n);
    case Arm::Tell:    return Of(kTell, n);
    case Arm::Gate:    return Of(kGate, n);
    case Arm::Join:    return Of(kJoin, n);
    case Arm::Kitchen: return Of(kKitchen, n);
    case Arm::Grill:   return Of(kGrill, n);
    default:           n = 0; return nullptr;
    }
}

// The role is the SESSION's; a client's slot tells the asker (slot 1) from the witness (slot 2).
Who WhoAmI() {
    if (g_session && g_session->role() == coop::net::Role::Host) return Who::Host;
    return coop::players::Registry::Get().LocalPeerId() == kWitnessSlot ? Who::Witness : Who::Asker;
}

uint64_t Now() { return ::GetTickCount64(); }

void Fact(const char* fmt, ...) {
    char buf[500];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    UE_LOGI("[ACTPORT-DRILL] [%c] %s", Mark(), buf);
}

void Finish(RV::Outcome outcome, const char* fmt, ...) {
    char buf[500];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (g_ended) return;
    RV::Say(TagOf(CurrentArm()), outcome, "%s", buf);
    if (g_session) DM::Send(*g_session, DM::Tag::kPropActPort, kEnded | static_cast<uint32_t>(g_armIdx));
    g_ended = true;
}

bool Ended() { return g_ended || g_syncing; }

namespace {

// The arm's verdict is said (here or by another peer): every peer moves on to the next arm, or the batch is done.
void NextArm() {
    if (g_syncing) return;
    ++g_armIdx;
    g_syncing = true;
    for (bool& r : g_readyFrom) r = false;
    const bool host = WhoAmI() == Who::Host;
    if (g_armIdx >= Arms().size()) {
        g_batchDone = true;
        if (host) UE_LOGI("rig: VERDICT actport-batch DONE n=%zu", Arms().size());
        return;
    }
    if (host) {
        HostArmReset();
    } else {
        PeerArmReset();
        // The ready word names the arm (low five bits) and the client's slot (the three above them).
        const uint32_t slot = coop::players::Registry::Get().LocalPeerId() == kWitnessSlot ? kWitnessSlot : kAskerSlot;
        if (g_session) DM::Send(*g_session, DM::Tag::kPropActPort, kArmReady | static_cast<uint32_t>(g_armIdx) | (slot << 5));
    }
    Fact("the batch moves on to arm %zu of %zu", g_armIdx + 1, Arms().size());
}

// The arm g_armIdx starts: its words count from here, its peers' steps from the start.
void StartArm() {
    g_syncing = false;
    g_ended = false;
    g_armAt = Now();
}

}  // namespace

// The next word of the running arm, the batch's own words taken here: an arm's end (kEnded), a client's ready word and the
// host's start word. While the peers move between arms every other word is the old arm's and is dropped.
bool NextWord(uint32_t& word) {
    for (;;) {
        const uint32_t n = DM::Count(DM::Tag::kPropActPort) - g_markBase;
        if (g_read >= n) return false;
        word = DM::TokenAt(DM::Tag::kPropActPort, g_markBase + g_read);
        ++g_read;
        const bool host = WhoAmI() == Who::Host;
        const uint32_t c = IsData(word) ? 0u : ControlOf(word), arm = word & 0xFFu;
        if (c == kEnded) {
            if (arm != g_armIdx || g_syncing) continue;   // an end already taken (the asker's own, the host's relay)
            Fact("another peer said its verdict -- this one stops");
            // A client's verdict reaches the host alone: the host tells every client, so no step runs after a FAIL anywhere.
            if (host && g_session) DM::Send(*g_session, DM::Tag::kPropActPort, word);
            g_ended = true;
            NextArm();
            continue;
        }
        if (c == kArmReady && host) {
            const uint32_t slot = (word >> 5) & 0x7u;
            if (g_syncing && (word & 0x1Fu) == g_armIdx && slot < 3) g_readyFrom[slot] = true;
            continue;
        }
        if (c == kArmStart && !host) {
            if (g_syncing && arm == g_armIdx) StartArm();
            continue;
        }
        if (g_syncing || g_ended) continue;   // the old arm's word
        return true;
    }
}

void SendWord(coop::net::Session& s, uint32_t word) { DM::Send(s, DM::Tag::kPropActPort, word); }
void SendWordTo(coop::net::Session& s, int slot, uint32_t word) { DM::SendToSlot(s, slot, DM::Tag::kPropActPort, word); }

uint32_t EidOf(void* prop) {
    const coop::element::ElementId eid = coop::element::Registry::Get().EidForActor(prop);
    return eid == coop::element::kInvalidId ? 0u : static_cast<uint32_t>(eid);
}

bool ReadState(void* prop, uint8_t& flags, int32_t& value) {
    const PF::Family* const fam = prop ? PF::StateFamilyOf(prop) : nullptr;
    uint8_t bytes[PF::kMaxStateBytes] = {}, len = 0;
    if (!fam || !fam->read(prop, bytes, len)) return false;
    flags = len >= 2 ? bytes[1] : len >= 1 ? bytes[0] : 0;
    value = 0;
    if (len == 6) std::memcpy(&value, bytes + 2, sizeof(value));
    return true;
}

bool SeedState(void* prop, uint8_t flags, int32_t value) {
    const PF::Family* const fam = prop ? PF::StateFamilyOf(prop) : nullptr;
    uint8_t bytes[PF::kMaxStateBytes] = {}, len = 0;
    if (fam && fam->read(prop, bytes, len) && len == 6) {
        bytes[1] = flags;
        std::memcpy(bytes + 2, &value, sizeof(value));
        if (coop::prop_act_state::dev::Seed(prop, bytes, len)) return true;
    }
    // A seed that did not land leaves the drill measuring the class default: its verdict is Invalid, said at once.
    Finish(RV::Outcome::Invalid, "the host could not seed the state of a prop (flags %u value %d)", static_cast<unsigned>(flags), value);
    return false;
}

bool SetBoolField(void* o, const wchar_t* name, bool v) {
    namespace R = ue_wrap::reflection;
    int32_t off = -1;
    uint8_t mask = 0;
    if (!o || !R::IsLive(o) || !R::FindBoolProperty(R::ClassOf(o), name, off, mask) || off < 0 || !mask) return false;
    uint8_t* const b = static_cast<uint8_t*>(o) + off;
    *b = v ? static_cast<uint8_t>(*b | mask) : static_cast<uint8_t>(*b & ~mask);
    return true;
}

}  // namespace coop::dev::prop_act_port_drill::detail

namespace coop::dev::prop_act_port_drill {

void Tick(coop::net::Session* session) {
    namespace D = detail;
    if (!session || D::CurrentArm() == D::Arm::Off) return;
    D::g_session = session;
    if (!D::g_started) {
        D::g_started = true;
        D::DM::Enable();
        D::g_markBase = D::DM::Count(D::DM::Tag::kPropActPort);
        D::g_read = 0;
    }
    const D::Who who = D::WhoAmI();
    if (D::g_batchDone) return;
    if (D::g_ended && !D::g_syncing) D::NextArm();   // this peer's own verdict: the batch moves on
    if (D::g_syncing) {
        uint32_t w = 0;
        while (D::NextWord(w)) {}   // the sync words; the old arm's are dropped
        // HOST: the next arm starts once its clients moved on: both, or the asker alone where no witness runs.
        if (who == D::Who::Host && !D::g_batchDone && D::g_syncing) {
            const bool two = session->IsSlotWorldReady(D::kWitnessSlot);
            const int ready = (D::g_readyFrom[1] ? 1 : 0) + (D::g_readyFrom[2] ? 1 : 0);
            if (ready >= (two ? 2 : 1)) {
                D::StartArm();
                D::DM::Send(*session, D::DM::Tag::kPropActPort, D::kArmStart | static_cast<uint32_t>(D::g_armIdx));
            }
        }
        return;
    }
    if (D::g_armAt == 0) D::g_armAt = D::Now();
    // An arm of a batch that runs past its limit says INVALID; the next arm starts (the host decides it, its clients follow).
    if (who == D::Who::Host && D::Arms().size() > 1 && D::Now() - D::g_armAt > D::kArmLimitMs)
        return D::Finish(D::RV::Outcome::Invalid, "the arm ran past its %llu s limit in the batch",
                         static_cast<unsigned long long>(D::kArmLimitMs / 1000));
    if (who == D::Who::Host) D::HostTick(*session);
    else D::PeerTick(*session, who);
}

void OnDisconnect() {
    namespace D = detail;
    if (D::CurrentArm() == D::Arm::Off) return;
    if (D::WhoAmI() == D::Who::Host) D::HostReset();
    else D::PeerReset();
    D::g_ended = false;
    D::g_syncing = false;
    D::g_markBase = D::DM::Count(D::DM::Tag::kPropActPort);
    D::g_read = 0;
}

}  // namespace coop::dev::prop_act_port_drill
