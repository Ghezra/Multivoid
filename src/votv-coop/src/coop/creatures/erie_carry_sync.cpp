// coop/creatures/erie_carry_sync.cpp -- see coop/creatures/erie_carry_sync.h.
//
// 0.9.0n eriePlushLive_C: actionOptionIndex 7 (the pick-up) spawns its `erieDrag` class with its `rep`, puts it into the
// player's hand (pickupObjectDirect) and ends itself. erieDrag_C's tick sphere-traces from its last place: a floor hit
// mints its `plushlive` class at the hit 35 cm up with `rep` and `splatanim` (getupbelly while `followvelocity`, else
// getupback) and ends the drag; a wall hit the same with `splatted`, then splat.

#include "coop/creatures/erie_carry_sync.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/element/death_seam.h"
#include "coop/props/prop_act_families.h"
#include "coop/props/prop_act_judge.h"
#include "coop/props/prop_act_request.h"
#include "coop/props/prop_echo_suppress.h"
#include "coop/world/world_actor_sync.h"
#include "coop/element/player.h"
#include "coop/element/registry.h"
#include "coop/net/net_clock.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"
#include "../props/prop_act_kit.h"

#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_attach.h"
#include "ue_wrap/engine/engine_physics.h"
#include "ue_wrap/engine/engine_pawn.h"
#include "ue_wrap/core/fname_utils.h"
#include "ue_wrap/facts/function_row.h"

#include <cmath>
#include <functional>
#include <cstring>
#include <string>
#include <optional>

namespace coop::erie_carry_sync {
namespace {

namespace E  = ue_wrap::engine;
namespace EL = coop::element;
namespace N  = coop::net;
namespace R  = ue_wrap::reflection;
namespace SG = ue_wrap::script_gate;
namespace K  = coop::prop_act_kit;
namespace PF = coop::prop_act_families;
namespace RQ = coop::prop_act_request;
using Tally = coop::prop_act_host::Tally;

constexpr uint8_t kOpLand = 1;
constexpr float kLandReachCm = 8000.f;   // a landing the host takes lies within this of the carrier's body
// The drag forms an Erie names in its `eriedrag`, by index on the wire.
constexpr const wchar_t* kDragForms[] = {L"erieDrag_C", L"erieDrag_evil_C", L"erieDrag_good_C"};
UE_FACT_FN(kRowDragTick, "erie_carry_sync", L"erieDrag_C", L"ReceiveTick", Declared);
constexpr int kTagDragTick = 0x45524943;   // 'ERIC'

// A landing's verb after its op byte.
#pragma pack(push, 1)
struct Landing {
    float x, y, z, yaw;
    uint8_t belly;   // it still followed its flight: the Erie gets up from its belly
};
#pragma pack(pop)
static_assert(1 + sizeof(Landing) <= N::kPropActVerbBytes, "a landing must fit a verb");

N::Session* g_session = nullptr;
// CLIENT: the drag this player carries, its last place and how it flew.
ue_wrap::CachedObjRef g_drag;
void* g_dragRaw = nullptr;              // the same, by address and slot: at its end the ref reads null
int32_t g_dragIdx = -1;
ue_wrap::FVector g_dragAt{};
float g_dragYaw = 0.f;
bool g_dragFollow = false;
bool g_endWatched = false;
// HOST: what each carrier took: the Erie's `rep`, its class and where it was taken.
struct Carry {
    bool on = false;
    float rep = 0.f;
    std::wstring cls;
    ue_wrap::FVector at{};
    void* shown = nullptr;     // the drag shown in its puppet's hands, which every client mirrors
    int32_t shownIdx = -1;
};
uint64_t g_takeAskedMs = 0;   // CLIENT: when this player asked a pick-up: the host's shown drag born soon after is hidden
Carry g_carry[N::kMaxPeers];
uint32_t g_refused = 0;
uint32_t g_takes = 0, g_lands = 0, g_held = 0, g_landAsks = 0;

bool IsHost() { return g_session && g_session->running() && g_session->role() == N::Role::Host; }
bool IsClient() { return g_session && g_session->connected() && g_session->role() == N::Role::Client; }

void* Me() { return coop::players::Registry::Get().Local(); }

constexpr uint64_t kTakeLatchMs = 5000;   // a pick-up asked this long ago still waits for its answer

// ---- HOST ----

void* Puppet(int slot) {
    coop::RemotePlayer* rp = coop::players::Registry::Get().Puppet(static_cast<uint8_t>(slot));
    void* body = rp && rp->valid() ? rp->GetActor() : nullptr;
    return body && R::IsLive(body) ? body : nullptr;
}

bool Run(void* obj, const wchar_t* fn, const std::function<void(ue_wrap::ParamFrame&)>& set = {}) {
    void* const f = obj ? R::FindDispatchFunctionCached(R::ClassOf(obj), fn) : nullptr;
    ue_wrap::ParamFrame pf(f);
    if (!f || !pf.valid()) return false;
    if (set) set(pf);
    return ue_wrap::Call(obj, pf);
}

float FloatOf(void* o, const wchar_t* name) {
    const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), name) : -1;
    return off >= 0 ? *reinterpret_cast<const float*>(static_cast<const uint8_t*>(o) + off) : 0.f;
}

bool SetFloat(void* o, const wchar_t* name, float v) {
    const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), name) : -1;
    if (off < 0) return false;
    *reinterpret_cast<float*>(static_cast<uint8_t*>(o) + off) = v;
    return true;
}

bool BoolOf(void* o, const wchar_t* name) {
    int32_t off = -1;
    uint8_t mask = 0;
    return o && R::FindBoolProperty(R::ClassOf(o), name, off, mask) && off >= 0 && (static_cast<const uint8_t*>(o)[off] & mask);
}

// The drag form an Erie names in its `eriedrag` (a class property), by index; 0 when it names none known.
uint8_t DragFormOf(void* erie) {
    const int32_t off = erie ? R::FindPropertyOffset(R::ClassOf(erie), L"eriedrag") : -1;
    void* const cls = off >= 0 ? *reinterpret_cast<void**>(static_cast<uint8_t*>(erie) + off) : nullptr;
    for (uint8_t i = 0; cls && i < 3; ++i)
        if (R::NameEquals(R::NameOf(cls), kDragForms[i])) return i;
    return 0;
}

// HOST: the Erie a carrier's drag made, at `at` facing `yaw`: the class it was taken as, its kept `rep`, its get-up.
bool MakeErie(int slot, const ue_wrap::FVector& at, float yaw, bool follow) {
    Carry& c = g_carry[slot];
    void* const cls = R::FindClass(c.cls.c_str());
    void* const erie = cls ? E::BeginDeferredSpawn(cls, at, ue_wrap::FRotator{0.f, yaw, 0.f}) : nullptr;
    if (!erie) return false;
    SetFloat(erie, L"rep", c.rep);
    const int32_t an = R::FindPropertyOffset(R::ClassOf(erie), L"splatanim");
    if (an >= 0) {
        const R::FName n = ue_wrap::fname_utils::StringToFName(follow ? L"getupbelly" : L"getupback");
        std::memcpy(static_cast<uint8_t*>(erie) + an, &n, sizeof(n));
    }
    if (!E::FinishDeferredSpawn(erie, at, ue_wrap::FRotator{0.f, yaw, 0.f})) return false;
    // The living Erie is a creature: the spawn catch's drain (npc_world_enum) enrols this one and tells every client.
    if (c.shown && R::IsLiveByIndex(c.shown, c.shownIdx)) E::DestroyActor(c.shown);
    c = Carry{};
    return true;
}

// HOST: the carrier's drag, shown: a drag of the taken form in front of its puppet, its tick, collision and physics off,
// held to the puppet; a world-actor class, so every client mirrors it, and the carrier hides its mirror.
void ShowCarried(int slot, uint8_t form, float rep) {
    static const bool off = coop::config::ResolveFlag(coop::config_registry::rows::entity_gaps_off);  // [dev] red
    if (off) return;
    void* const body = Puppet(slot);
    void* const cls = form < 3 ? R::FindClass(kDragForms[form]) : nullptr;
    ue_wrap::FVector at{};
    ue_wrap::FRotator rot{};
    if (!body || !cls || !E::TryGetActorLocation(body, at) || !E::TryGetActorRotation(body, rot)) return;
    const float yaw = rot.Yaw * 3.14159265f / 180.f;
    at = ue_wrap::FVector{at.X + 60.f * std::cos(yaw), at.Y + 60.f * std::sin(yaw), at.Z + 10.f};
    void* const drag = E::BeginDeferredSpawn(cls, at, ue_wrap::FRotator{0.f, rot.Yaw, 0.f});
    if (!drag) return;
    SetFloat(drag, L"rep", rep);
    if (!E::FinishDeferredSpawn(drag, at, ue_wrap::FRotator{0.f, rot.Yaw, 0.f})) return;
    E::SetActorTickEnabled(drag, false);
    E::SetActorEnableCollision(drag, false);
    const int32_t meshOff = R::FindPropertyOffset(R::ClassOf(drag), L"skeletalmesh");
    void* const mesh = meshOff >= 0 ? *reinterpret_cast<void**>(static_cast<uint8_t*>(drag) + meshOff) : nullptr;
    if (mesh && R::IsLive(mesh)) E::SetComponentSimulatePhysics(mesh, false);
    coop::world_actor_sync::HostEnroll(drag);
    const bool held = E::AttachActorToActorKeepWorld(drag, body, false);
    g_carry[slot].shown = drag;
    g_carry[slot].shownIdx = R::InternalIndexOf(drag);
    UE_LOGI("erie_carry_sync: HOST slot %d's carried Erie shown in its hands for every client (held=%d)", slot, held ? 1 : 0);
}

}  // namespace

// CLIENT: a drag mirror was made here beside a player's body: the host's showing of a carried Erie. It touches nothing
// here (its sphere's hit is a drag's landing), and the carrier, whose own drag is in its hands, hides it.
void OnMirrorMaterialized(void* actor) {
    if (!actor || !IsClient() || !R::NameStartsWith(R::NameOf(R::ClassOf(actor)), L"erieDrag")) return;
    ue_wrap::FVector at{}, b{};
    if (!E::TryGetActorLocation(actor, at)) return;
    auto near = [&](void* body) {
        return body && E::TryGetActorLocation(body, b) &&
               (b.X - at.X) * (b.X - at.X) + (b.Y - at.Y) * (b.Y - at.Y) + (b.Z - at.Z) * (b.Z - at.Z) < 300.f * 300.f;
    };
    bool byPlayer = near(Me());
    const bool mine = byPlayer;
    for (int s = 0; s < static_cast<int>(N::kMaxPeers) && !byPlayer; ++s) byPlayer = near(Puppet(s));
    if (!byPlayer) return;
    E::SetActorTickEnabled(actor, false);
    E::SetActorEnableCollision(actor, false);
    const bool carrying = mine && (g_dragRaw || (g_takeAskedMs && N::NowMs() - g_takeAskedMs < kTakeLatchMs));
    if (carrying) E::SetActorHiddenInGame(actor, true);
    UE_LOGI("erie_carry_sync: CLIENT the host's showing of a carried Erie born here -- inert%s", carrying ? ", hidden (it is this player's)" : "");
}

namespace {

// CLIENT: this player's drag ticks; its place and flight are kept for its landing.
void OnDragTickPost(const SG::Call& c) {
    if (c.tag != kTagDragTick || !c.object || c.object != g_drag.Get()) return;
    E::TryGetActorLocation(c.object, g_dragAt);
    ue_wrap::FRotator r{};
    if (E::TryGetActorRotation(c.object, r)) g_dragYaw = r.Yaw;
    g_dragFollow = BoolOf(c.object, L"followvelocity");
}

// CLIENT: the landing names this client's own player: the Erie it took ended on the host, and the drag is its own.
void AskLand() {
    const coop::players::Registry& reg = coop::players::Registry::Get();
    const EL::ElementId me = reg.LocalPlayerElementId();
    void* const body = Me();
    bool sent = false;
    if (me != EL::kInvalidId && body) {
        const Landing land{g_dragAt.X, g_dragAt.Y, g_dragAt.Z, g_dragYaw, static_cast<uint8_t>(g_dragFollow ? 1 : 0)};
        RQ::Pending p;
        p.eid = static_cast<uint32_t>(me);
        p.row = RQ::kFamily;
        p.target.Set(body);
        std::memset(p.verb, 0, sizeof(p.verb));
        p.verb[0] = static_cast<char>(kOpLand);
        std::memcpy(p.verb + 1, &land, sizeof(land));
        sent = RQ::Ask(p, N::PropActFamily::ErieLand);
    }
    g_takeAskedMs = 0;
    ++g_landAsks;
    UE_LOGI("erie_carry_sync: CLIENT this player's Erie landed at (%.0f, %.0f, %.0f) -- asked of the host (sent=%d)", g_dragAt.X,
            g_dragAt.Y, g_dragAt.Z, sent ? 1 : 0);
}

// CLIENT: this player's drag ended: it landed. The Erie it would make here is the host's to make (coop/world/shared_births
// refuses it), so the landing is asked.
void OnDragEnd(const coop::element::death_seam::ActorEnd& end) {
    if (!g_dragRaw || end.actor != g_dragRaw || end.actorIndex != g_dragIdx || end.streamedOut || !IsClient()) return;
    g_drag.Set(nullptr);
    g_dragRaw = nullptr;
    g_dragIdx = -1;
    AskLand();
}

// ---- the landing's family (coop/props/prop_act_families) ----

Landing LandingOf(const PF::Verb& v) {
    Landing l{};
    std::memcpy(&l, reinterpret_cast<const uint8_t*>(&v[0]) + 1, sizeof(l));
    return l;
}

bool LandPoint(const PF::Verb& v, ue_wrap::FVector& out) {
    const Landing l = LandingOf(v);
    out = ue_wrap::FVector{l.x, l.y, l.z};
    return true;
}

std::optional<Tally> JudgeLand(N::Session&, uint8_t slot, const N::PropActRequestPayload& req, void*) {
    const Landing l = LandingOf(req.verb);
    if (static_cast<uint8_t>(req.verb[0]) != kOpLand || !K::ZeroFrom(req.verb, 1 + sizeof(Landing)) || l.belly > 1 ||
        !std::isfinite(l.x) || !std::isfinite(l.y) || !std::isfinite(l.z) || !std::isfinite(l.yaw))
        return Tally::FitFamilyArg;
    const EL::Player* const own = coop::players::Registry::Get().GetPlayerElement(slot);
    if (!own || static_cast<uint32_t>(own->GetId()) != req.eid) return Tally::FitFamilyArg;
    if (!g_carry[slot].on) return Tally::FitFamilyRule;
    if (!coop::prop_act_judge::TakeBudget(req.family, slot)) return Tally::FitFamilyBudget;
    return std::nullopt;
}

bool RunLand(N::Session&, uint8_t slot, const N::PropActRequestPayload& req, void*) {
    const Landing l = LandingOf(req.verb);
    const bool made = MakeErie(slot, ue_wrap::FVector{l.x, l.y, l.z + 35.f}, l.yaw, l.belly != 0);
    if (made) ++g_lands;
    UE_LOGI("erie_carry_sync: HOST slot %u's Erie landed at (%.0f, %.0f, %.0f) -- %s", static_cast<unsigned>(slot), l.x, l.y, l.z,
            made ? "made here" : "not made");
    return made;
}

// HOST: the drag is gone from the carrier's hand whatever the answer, so an Erie whose landing is refused goes back.
void GiveBack(int slot, const char* why) {
    if (!g_carry[slot].on) return;
    const ue_wrap::FVector at = g_carry[slot].at;
    UE_LOGI("erie_carry_sync: HOST slot %d %s -- its Erie given back where it was taken (ok=%d)", slot, why,
            MakeErie(slot, at, 0.f, false) ? 1 : 0);
}
void OnLandRefused(uint8_t slot, const N::PropActRequestPayload&, uint8_t) {
    ++g_refused;
    if (slot < N::kMaxPeers) GiveBack(slot, "had its landing refused");
}

const PF::Family kLandFamily = {
    .id = static_cast<uint8_t>(N::PropActFamily::ErieLand),
    .name = "erie landing",
    .target = EL::ElementType::Player,
    .apply = PF::Apply::HostRun,
    .judge = &JudgeLand,
    .budget = {4.0f, 2.0f},
    .applyHostRun = &RunLand,
    .reachUU = kLandReachCm,
    .ignoresReservation = true,
    .ignoresHold = true,
    .reachPoint = &LandPoint,
    .onRefused = &OnLandRefused,
};
const PF::Registrar kRegisterLand(kLandFamily);

}  // namespace

void Install(N::Session* session) {
    g_session = session;
    if (!g_endWatched && CarryActive())
        g_endWatched = coop::element::death_seam::SubscribeClass(L"erieDrag_C", &OnDragEnd) &&
                       SG::WatchName(kRowDragTick, kTagDragTick, nullptr, &OnDragTickPost);
}

bool ClientMayAsk(void* player) { return CarryActive() && IsClient() && player && player == Me(); }

bool ClientBusy() { return g_dragRaw || (g_takeAskedMs && N::NowMs() - g_takeAskedMs < kTakeLatchMs); }

void OnTakeAsked() { g_takeAskedMs = N::NowMs(); }

bool IsCarried(const void* actor) { return actor && actor == g_dragRaw; }

bool HostMayTake(uint8_t slot) { return CarryActive() && slot < N::kMaxPeers && !g_carry[slot].on; }

bool HostTake(uint8_t slot, void* erie, uint8_t& form) {
    if (!HostMayTake(slot) || !erie) return false;
    Carry& c = g_carry[slot];
    c.rep = FloatOf(erie, L"rep");
    c.cls = R::ToString(R::NameOf(R::ClassOf(erie)));
    if (!E::TryGetActorLocation(erie, c.at)) return false;
    form = DragFormOf(erie);
    if (!E::DestroyActor(erie)) return false;
    c.on = true;
    ShowCarried(slot, form, c.rep);
    ++g_takes;
    UE_LOGI("erie_carry_sync: HOST slot %u took the Erie (rep %.2f, form %u) -- its Erie ended here", static_cast<unsigned>(slot),
            c.rep, static_cast<unsigned>(form));
    return true;
}

void OnTakeAnswer(bool granted, uint8_t form) {
    if (!IsClient()) return;
    if (!granted) {
        g_takeAskedMs = 0;
        UE_LOGI("erie_carry_sync: CLIENT the host refused this player's pick-up of the Erie");
        return;
    }
    void* const me = Me();
    void* const cls = form < 3 ? R::FindClass(kDragForms[form]) : nullptr;
    ue_wrap::FVector at{};
    ue_wrap::FRotator rot{};
    void* drag = nullptr;
    if (me && cls && E::TryGetActorLocation(me, at) && E::TryGetActorRotation(me, rot)) {
        const coop::prop_echo_suppress::ScopedMirrorSpawn scope;   // made here on purpose: not refused as a birth
        drag = E::BeginDeferredSpawn(cls, at, rot);
        if (drag && !E::FinishDeferredSpawn(drag, at, rot)) drag = nullptr;
    }
    const bool held = drag && Run(me, L"pickupObjectDirect", [&](ue_wrap::ParamFrame& f) {
        f.Set<void*>(L"actor", drag);
        f.Set<void*>(L"component", nullptr);
    });
    if (held) {
        g_drag.Set(drag);
        g_dragRaw = drag;
        g_dragIdx = R::InternalIndexOf(drag);
        E::TryGetActorLocation(drag, g_dragAt);
        ++g_held;
    } else {
        if (drag) E::DestroyActor(drag);
        g_dragAt = at;   // it could not be held: it lands where this player stands
        AskLand();
    }
    UE_LOGI("erie_carry_sync: CLIENT the host gave this player its Erie -- carried here (ok=%d)", held ? 1 : 0);
}

void OnPeerLeftSlot(int slot) {
    if (slot <= 0 || slot >= static_cast<int>(N::kMaxPeers)) return;
    if (IsHost()) GiveBack(slot, "left carrying");
}

bool CarryActive() {
    static const bool off = coop::config::ResolveFlag(coop::config_registry::rows::erie_carry_off);
    return !off;
}

uint32_t DevTakes() { return g_takes; }
uint32_t DevLands() { return g_lands; }
uint32_t DevHeld() { return g_held; }
uint32_t DevLandAsks() { return g_landAsks; }

void OnDisconnect() {
    if (g_takes || g_lands || g_held || g_landAsks || g_refused)
        UE_LOGI("erie_carry_sync: session end -- takes %u, landings %u, held %u, landings asked %u, refused %u", g_takes, g_lands,
                g_held, g_landAsks, g_refused);
    g_refused = 0;
    g_takeAskedMs = 0;
    g_drag.Set(nullptr);
    g_dragRaw = nullptr;
    g_dragIdx = -1;
    for (Carry& c : g_carry) c = Carry{};
    g_session = nullptr;
}

}  // namespace coop::erie_carry_sync
