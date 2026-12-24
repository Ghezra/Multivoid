// coop/props/prop_act_snowman.cpp -- the snowman family (Ghezra/Multivoid's 202 of prop_act's registry): a client's growth,
// decoration and break of the host's snowman, run by the host, and the snowman's look (203) told to every player.
//
// 0.9.0n. A snowman (snowman_C) is the host's world actor, mirrored on every peer by its transform alone. Its own state is
// `stage` (0..2, the body's mesh) and six decorations (`has_hat`, `has_nose`, `has_stickl`, `has_stickr`, `has_buttons`,
// `has_face`), shown by its `upd`. It grows when a bigger rolling snowball hits its body (stage + 1, the snowball destroyed),
// takes a held rock, stick, cucumber or tin hat by playerUsedOn once at stage 2 (its updDelete destroys the held item), and its
// `broken` throws its parts as props. On a client each of those ran on its own copy alone. Now:
//   - the host's `upd` tells the look (stage and decorations) to every peer, as the game's own redraw follows each change; a
//     joiner gets every snowman's in its snapshot. A client's copy takes it through its own `upd`.
//   - a client's hit of a shared snowball on its copy, its use of a held item on it, and its `broken` by its own blow are asked
//     (Apply::HostRun): the host checks its own copy (the stage, the snowball's size, the hand lane's record of the asker's
//     hand, a free decoration), writes the result and runs `upd`, destroys the snowball, or runs `broken` and destroys the
//     snowman. Its parts are host births every peer gets. A granted decoration ends the asker's held item, as updDelete does.
// A snowman of no element id is that client's own and runs the game's verbs. Game thread.

#include "prop_act_kit.h"  // co-located private header

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/element/element.h"
#include "coop/element/registry.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/player/hand_item.h"
#include "coop/player/hand_spend.h"
#include "coop/player/players_registry.h"
#include "coop/props/prop_act_families.h"
#include "coop/props/prop_act_judge.h"
#include "coop/props/prop_act_state.h"
#include "coop/props/remote_prop.h"  // IsOwnedHere: a prop this player holds or threw

#include "ue_wrap/actors/miner.h"
#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/core/component_calls.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/facts/function_row.h"

#include <cstring>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

#include <wchar.h>

namespace coop::prop_act_snowman {
namespace {

namespace N  = coop::net;
namespace EL = coop::element;
namespace E  = ue_wrap::engine;
namespace R  = ue_wrap::reflection;
namespace sg = ue_wrap::script_gate;
namespace PF = coop::prop_act_families;
namespace K  = coop::prop_act_kit;
namespace CC = ue_wrap::component_calls;
using coop::prop_act_host::Tally;

UE_FACT_FN(kRowUpd, "prop_act_snowman", L"snowman_C", L"upd", Declared);
UE_FACT_FN(kRowUsedOn, "prop_act_snowman", L"snowman_C", L"playerUsedOn", Declared);
UE_FACT_FN(kRowBroken, "prop_act_snowman", L"snowman_C", L"broken", Declared);
UE_FACT_FN(kRowHit, "prop_act_snowman", L"snowman_C",
           L"BndEvt__snowman_body_K2Node_ComponentBoundEvent_0_ComponentHitSignature__DelegateSignature", Declared);
UE_FACT_FN(kRowImpact, "prop_act_snowman", L"snowman_C", L"impactDamageCPP", Declared);
constexpr int kTagUpd = 0x534E4D31, kTagUsedOn = 0x534E4D32, kTagBroken = 0x534E4D33, kTagHit = 0x534E4D34;   // "SNM1".."SNM4"
constexpr int kTagImpact = 0x534E4D35;   // "SNM5"

constexpr const wchar_t* kSnowman = L"snowman_C";
constexpr const wchar_t* kRoll = L"prop_snowballRoll_C";
constexpr uint8_t kOpGrow = 1, kOpDecorate = 2, kOpBreak = 3;
constexpr uint8_t kLookKind = 202;   // the look's state kind
constexpr int32_t kTopStage = 2;
constexpr float kRollReachUU = 600.0f;   // how far the host's copy of the snowball may stand from the snowman at a growth
constexpr const char* kDead = "a client's growth, decoration or break of a shared snowman stays on its own copy";

// The decorations, by bit: the field each is, and the held item's row name that puts it on (a rock is the buttons and then
// the face, a stick the right arm and then the left, as playerUsedOn takes them).
struct Deco {
    const wchar_t* field;
    const wchar_t* item;
};
constexpr Deco kDecos[] = {{L"has_hat", L"tinhat"},    {L"has_nose", L"cucumber"}, {L"has_stickr", L"stick"},
                           {L"has_stickl", L"stick"},  {L"has_buttons", L"rock"},  {L"has_face", L"rock"}};
constexpr uint8_t kDecoCount = 6;
constexpr uint8_t kAllDecos = (1u << kDecoCount) - 1u;

bool AskOff() {
    static const bool s = coop::config::ResolveFlag(coop::config_registry::rows::snowman_ask_off);
    return s;
}

uint32_t EidOf(void* actor) {
    const EL::ElementId eid = EL::Registry::Get().EidForActor(actor);
    return eid == EL::kInvalidId ? 0u : static_cast<uint32_t>(eid);
}

int32_t StageOf(void* snowman) {
    const int32_t* const s = K::IntAt(snowman, L"stage");
    return s ? *s : -1;
}

uint8_t DecoBits(void* snowman) {
    uint8_t bits = 0;
    for (uint8_t i = 0; i < kDecoCount; ++i)
        if (K::GetBool(snowman, kDecos[i].field)) bits = static_cast<uint8_t>(bits | (1u << i));
    return bits;
}

// The decoration a held item of row `item` puts on now (playerUsedOn's order), or -1 for none: an item it does not take, or
// both of its places taken.
int FreeDeco(void* snowman, const std::wstring& item) {
    for (uint8_t i = 0; i < kDecoCount; ++i)
        if (::_wcsicmp(item.c_str(), kDecos[i].item) == 0 && !K::GetBool(snowman, kDecos[i].field)) return i;
    return -1;
}

// playerUsedOn's growth test: the snowball is at least twice the snowman's scale and the snowman not yet at its top.
bool Grows(void* snowman, void* roll) {
    if (!K::IsKind(roll, kRoll) || StageOf(snowman) < 0 || StageOf(snowman) >= kTopStage) return false;
    return E::GetActorScale3D(roll).X >= E::GetActorScale3D(snowman).X * 2.0f;
}

bool IsHostSnowman(void* actor) {
    const EL::ElementId eid = EL::Registry::Get().EidForActor(actor);
    const EL::Element* const el = eid != EL::kInvalidId ? EL::Registry::Get().Get(eid) : nullptr;
    return el && !el->IsMirror() && el->GetType() == EL::ElementType::WorldActor;
}

// ---- the client's half ----

ue_wrap::CachedObjRef g_askedHeld;          // the held item a decoration's ask carried, ended at its grant
std::unordered_set<uint32_t> g_growAsked;   // the snowmen whose growth is asked and not yet answered

bool Shared(void* snowman, EL::ElementId& eid) {
    return K::IsClient() && !AskOff() && PF::SharedTarget(snowman, EL::ElementType::WorldActor, eid);
}

// A bigger shared snowball's hit of the copy's body: asked once until answered, and the copy's own growth never runs.
sg::Verdict PreHit(const sg::Call& c) {
    EL::ElementId eid = EL::kInvalidId;
    if (!Shared(c.object, eid)) return sg::Verdict::Run;
    void* const roll = K::ObjectParam(c, L"OtherActor");
    const uint32_t rollEid = Grows(c.object, roll) ? EidOf(roll) : 0u;
    if (rollEid && g_growAsked.insert(static_cast<uint32_t>(eid)).second &&
        !K::Ask(c.object, EL::ElementType::WorldActor, N::PropActFamily::Snowman, kOpGrow, &rollEid, sizeof(rollEid)))
        g_growAsked.erase(static_cast<uint32_t>(eid));
    return sg::Verdict::Cancel;
}

// A held item used on the copy: asked with the item's row, after the hand lane's announce of the hold, on the one ordered lane.
sg::Verdict PreUsedOn(const sg::Call& c) {
    EL::ElementId eid = EL::kInvalidId;
    if (!Shared(c.object, eid)) return sg::Verdict::Run;
    N::Session* const s = K::Linked();
    void* const local = coop::players::Registry::Get().Local();
    std::wstring name;
    void* held = nullptr;
    if (!s || !local || !ue_wrap::miner::ReadHold(local, name, held) || !held || !coop::hand_item::IsLocalHandViewActor(held))
        return sg::Verdict::Run;   // nothing held: the game's own hint
    uint8_t kind = 0;
    for (uint8_t i = 0; i < kDecoCount && !kind; ++i)
        if (::_wcsicmp(name.c_str(), kDecos[i].item) == 0) kind = static_cast<uint8_t>(i + 1);
    if (!kind) return sg::Verdict::Run;   // an item it does not take: nothing happens
    coop::hand_item::AnnounceHeldNow(*s, local, held);
    if (K::Ask(c.object, EL::ElementType::WorldActor, N::PropActFamily::Snowman, kOpDecorate, &kind, 1)) g_askedHeld.Set(held);
    return sg::Verdict::Cancel;
}

// What struck the copy: the impact component's `broken` comes from its ubergraph, whose event frame keeps the striker.
void* StrikerOf(const sg::Call& c) {
    static void* sUber = nullptr;
    static int32_t sOff = -1;
    if (!c.callerFunction || !c.callerLocals) return nullptr;
    if (c.callerFunction != sUber) {
        if (!R::NameStartsWith(R::NameOf(c.callerFunction), L"ExecuteUbergraph_comp_physicsImpact")) return nullptr;
        sUber = c.callerFunction;
        sOff = R::FindPropertyOffset(sUber, L"K2Node_Event_actor");
    }
    void* a = nullptr;
    if (sOff >= 0) std::memcpy(&a, c.callerLocals + sOff, sizeof(a));
    return a;
}

// This player's own blow: its body, or a prop it holds or threw.
bool OwnBlow(void* striker) {
    return striker && (striker == coop::players::Registry::Get().Local() || coop::remote_prop::IsOwnedHere(striker));
}

// A blow on the copy that is not this player's is this machine's physics alone: it neither wears the copy down nor ends it
// (the impact component destroys its owner at a break), and the host's own snowman takes the host's.
sg::Verdict PreImpact(const sg::Call& c) {
    EL::ElementId eid = EL::kInvalidId;
    if (!Shared(c.object, eid) || OwnBlow(K::ObjectParam(c, L"actor"))) return sg::Verdict::Run;
    return sg::Verdict::Cancel;
}

// The copy broken by this player's own blow is asked; any other is not.
sg::Verdict PreBroken(const sg::Call& c) {
    EL::ElementId eid = EL::kInvalidId;
    if (!Shared(c.object, eid)) return sg::Verdict::Run;
    if (OwnBlow(StrikerOf(c))) {
        K::Ask(c.object, EL::ElementType::WorldActor, N::PropActFamily::Snowman, kOpBreak);
    } else {
        static bool s_said = false;
        if (!s_said) {
            s_said = true;
            UE_LOGI("prop_act_snowman: CLIENT a blow not of this player's broke a copy -- not asked, the host's snowman "
                    "takes its own (said once)");
        }
    }
    return sg::Verdict::Cancel;
}

void OnReply(uint32_t eid, const PF::Verb& verb, bool granted) {
    K::OnReply(eid, verb, granted);
    const uint8_t op = static_cast<uint8_t>(verb[0]);
    if (op == kOpGrow) g_growAsked.erase(eid);
    if (op != kOpDecorate) return;
    void* const held = g_askedHeld.Get();
    g_askedHeld.Set(nullptr);
    if (!granted || !held || held != coop::hand_item::LocalHandActor()) return;
    E::DestroyActor(held);   // the game's updDelete ends the held item; the host spent the hold
    if (void* const local = coop::players::Registry::Get().Local()) K::Play2D(local, L"foot_snow_cue", 1.0f, 1.5f);
}

// ---- the host's half ----

// HOST: the snowman's upd follows each change of its look (a growth, a decoration, its load): every peer is told.
void PostUpd(const sg::Call& c) {
    if (K::IsHost() && IsHostSnowman(c.object)) coop::prop_act_state::Changed(c.object, kLookKind);
}

std::unordered_set<uint32_t> g_broken;   // HOST: the snowmen a client broke, so a second ask throws no second set of parts

std::optional<Tally> Judge(N::Session& session, uint8_t slot, const N::PropActRequestPayload& req, void* target) {
    if (!K::IsKind(target, kSnowman)) return Tally::FitFamilyArg;
    const uint8_t op = static_cast<uint8_t>(req.verb[0]);
    if (op == kOpGrow) {
        uint32_t rollEid = 0;
        std::memcpy(&rollEid, req.verb + 1, sizeof(rollEid));
        if (!K::ZeroFrom(req.verb, 1 + sizeof(rollEid))) return Tally::FitFamilyArg;
        void* const roll = EL::LiveActorOfType(static_cast<EL::ElementId>(rollEid), EL::ElementType::Prop);
        if (!Grows(target, roll)) return Tally::FitFamilyRule;
        ue_wrap::FVector a{}, b{};
        if (!E::TryGetActorLocation(target, a) || !E::TryGetActorLocation(roll, b)) return Tally::FitFamilyUnread;
        const float dx = a.X - b.X, dy = a.Y - b.Y, dz = a.Z - b.Z;
        if (dx * dx + dy * dy + dz * dz > kRollReachUU * kRollReachUU) return Tally::FitFamilyRule;
    } else if (op == kOpDecorate) {
        const uint8_t kind = static_cast<uint8_t>(req.verb[1]);
        if (kind < 1 || kind > kDecoCount || !K::ZeroFrom(req.verb, 2)) return Tally::FitFamilyArg;
        if (StageOf(target) < kTopStage) return Tally::FitFamilyRule;
        coop::hand_item::ApplyOwedNow(session, slot);
        const std::wstring item = coop::hand_item::HeldItem(slot);
        if (coop::hand_item::HeldClass(slot).empty() || ::_wcsicmp(item.c_str(), kDecos[kind - 1].item) != 0)
            return Tally::FitFamilyHand;
        if (FreeDeco(target, item) < 0) return Tally::FitFamilyRule;
    } else if (op == kOpBreak) {
        if (!K::ZeroFrom(req.verb, 1)) return Tally::FitFamilyArg;
        if (g_broken.count(EidOf(target))) return Tally::FitFamilyRule;
    } else {
        return Tally::FitFamilyArg;
    }
    if (!coop::prop_act_judge::TakeBudget(static_cast<uint8_t>(N::PropActFamily::Snowman), slot)) return Tally::FitFamilyBudget;
    return std::nullopt;
}

bool ApplyHostRun(N::Session&, uint8_t slot, const N::PropActRequestPayload& req, void* target) {
    const K::HostRunScope running;
    const uint8_t op = static_cast<uint8_t>(req.verb[0]);
    const uint32_t eid = EidOf(target);
    if (op == kOpGrow) {
        uint32_t rollEid = 0;
        std::memcpy(&rollEid, req.verb + 1, sizeof(rollEid));
        void* const roll = EL::LiveActorOfType(static_cast<EL::ElementId>(rollEid), EL::ElementType::Prop);
        int32_t* const stage = K::IntAt(target, L"stage");
        if (!stage || !Grows(target, roll)) return false;
        ++*stage;
        CC::CallParamlessNamed(target, L"upd");   // its POST tells every peer
        E::DestroyActor(roll);
        UE_LOGI("prop_act_snowman: HOST slot %u's snowball grew eid %u to stage %d", static_cast<unsigned>(slot), eid, *stage);
        return true;
    }
    if (op == kOpDecorate) {
        const std::wstring item = coop::hand_item::HeldItem(slot);
        const int deco = FreeDeco(target, item);
        if (deco < 0 || !coop::hand_spend::Spend(slot, coop::hand_item::HeldClass(slot).c_str(), 1)) return false;
        K::SetBool(target, kDecos[deco].field, true);
        CC::CallParamlessNamed(target, L"upd");
        UE_LOGI("prop_act_snowman: HOST slot %u's %ls put %ls on eid %u", static_cast<unsigned>(slot), item.c_str(),
                kDecos[deco].field, eid);
        return true;
    }
    g_broken.insert(eid);
    CC::CallParamlessNamed(target, L"broken");   // its parts are host births; the snowman's end is the host's destroy
    E::DestroyActor(target);
    UE_LOGI("prop_act_snowman: HOST slot %u's break of eid %u ran", static_cast<unsigned>(slot), eid);
    return true;
}

void OnDisconnect() {
    g_broken.clear();
    g_growAsked.clear();
    g_askedHeld.Set(nullptr);
}

// ---- the look: two bytes, the stage and the decorations' bits ----

bool ReadLook(void* actor, uint8_t* buf, uint8_t& len) {
    const int32_t stage = StageOf(actor);
    if (stage < 0 || stage > kTopStage) return false;
    buf[0] = static_cast<uint8_t>(stage);
    buf[1] = DecoBits(actor);
    len = 2;
    return true;
}

// CLIENT: the host's look onto this copy, shown by its own upd.
bool WriteLook(void* actor, const uint8_t* buf, uint8_t len, bool /*join*/) {
    int32_t* const stage = K::IntAt(actor, L"stage");
    if (len != 2 || !stage || !K::IsKind(actor, kSnowman)) return false;
    *stage = buf[0];
    for (uint8_t i = 0; i < kDecoCount; ++i) K::SetBool(actor, kDecos[i].field, (buf[1] >> i) & 1u);
    const bool ok = CC::CallParamlessNamed(actor, L"upd");
    UE_LOGI("prop_act_snowman: CLIENT eid %u shows stage %u, decorations 0x%02x", EidOf(actor), buf[0], buf[1]);
    return ok;
}

bool ValidLook(const uint8_t* buf, uint8_t len) { return len == 2 && buf[0] <= kTopStage && buf[1] <= kAllDecos; }

void SnapshotLook(void (*emit)(void* ctx, void* actor), void* ctx) {
    std::vector<EL::Registry::ActorIdPair> actors;
    EL::Registry::Get().SnapshotActorsByType(EL::ElementType::WorldActor, actors);
    for (const EL::Registry::ActorIdPair& p : actors)
        if (p.actor && !p.mirror && K::IsKind(p.actor, kSnowman)) emit(ctx, p.actor);
}

// ---- the registry's entries ----

const PF::WatchDef kWatches[] = {{kRowHit, kTagHit, &PreHit, "snowball on a snowman", kDead},
                                 {kRowUsedOn, kTagUsedOn, &PreUsedOn, "an item on a snowman", kDead},
                                 {kRowBroken, kTagBroken, &PreBroken, "snowman break", kDead},
                                 {kRowImpact, kTagImpact, &PreImpact, "a blow on a snowman", kDead},
                                 {kRowUpd, kTagUpd, nullptr, "snowman look", kDead, &PostUpd}};

const PF::Family kFamily = {
    .id = static_cast<uint8_t>(N::PropActFamily::Snowman),
    .name = "snowman",
    .target = EL::ElementType::WorldActor,
    .apply = PF::Apply::HostRun,
    .watches = kWatches,
    .watchCount = sizeof(kWatches) / sizeof(kWatches[0]),
    .judge = &Judge,
    .onDisconnect = &OnDisconnect,
    .budget = {4.0f, 2.0f},
    .serveBudget = {4.0f, 2.0f},   // the judge's own pace: a faster ask waits in the queue and is not refused
    .applyHostRun = &ApplyHostRun,
    .reachUU = 5000.0f,    // a break lands where a throw or a blast reached it, near its breaker
    .ignoresHold = true,
    .onReply = &OnReply,
};
const PF::Registrar kRegister(kFamily);

const PF::Family kLookFamily = {
    .id = static_cast<uint8_t>(N::PropActFamily::SnowmanLook),
    .name = "snowman look",
    .target = EL::ElementType::WorldActor,
    .apply = PF::Apply::None,
    .stateKind = kLookKind,
    .read = &ReadLook,
    .write = &WriteLook,
    .valid = &ValidLook,
    .aspect = true,
    .snapshotVisit = &SnapshotLook,
};
const PF::Registrar kRegisterLook(kLookFamily);

}  // namespace
}  // namespace coop::prop_act_snowman
