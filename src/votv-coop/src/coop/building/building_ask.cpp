// coop/building/building_ask.cpp -- see coop/building/building_ask.h.
//
// 0.9.0n. prop_wallbuilder_C::addWall spawns `actorbuild` at the `rot` component's world transform with `shape` and
// `material` set between the begin and the finish, and a cheat builder's runs its buildWall(true). prop_poster_C::put
// spawns `posterClass` at the decal's world transform with type, filename and custom, when the holder's hitResult blocks
// on what does not simulate, and ends the item. poster_C's action 7 spawns its item, puts it into the player's hand and
// ends the poster. Every nail a player makes ends in the new nail's own nailNail(false) or attach(false), which trace
// along the nail from its transform for the ends: the nailgun's projectile (nailtype, `length` 30, nailNail), the
// hammer's swing (tryGetNail's class at the hit plus its normal, nailNail), the hand nail (its nailclass there, attach)
// and the pin (nail_pin_C at the hit facing into it, nailNail). nail_C's addDamage ends a nail with a second end, else
// nails it again; customWall_C's addDamage runs its Damage(damage, location, rotation); its fix (isFine out) adds to
// health up to the maximum.

#include "coop/building/building_ask.h"

#include "coop/building/building_inert.h"
#include "coop/building/building_laid_ask.h"  // a rug's put and take
#include "coop/building/building_join.h"  // DestroyPiece: a nail gone with no drop
#include "coop/building/building_state.h"
#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/element/intent_authority.h"
#include "coop/element/registry.h"
#include "coop/items/save_record_wire.h"
#include "coop/net/blob_chunks.h"
#include "coop/net/intent_queue.h"
#include "coop/net/net_clock.h"
#include "coop/net/protocol.h"
#include "coop/net/refusal_tally.h"
#include "coop/net/session.h"
#include "coop/player/hand_item.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"
#include "coop/props/prop_drive_host.h"       // InAHand, ClientSyncerOf: a nail's end that a hand or a row moves
#include "coop/props/prop_element_tracker.h"
#include "coop/props/remote_prop.h"           // DrivingSlotOf: a client's hold drives it

#include "ue_wrap/actors/nail.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/class_resolve.h"
#include "ue_wrap/core/component_calls.h"
#include "ue_wrap/core/fname_utils.h"
#include "ue_wrap/core/game_thread.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_component.h"
#include "ue_wrap/engine/engine_mainplayer.h"
#include "ue_wrap/engine/hit_result.h"
#include "ue_wrap/facts/function_row.h"

#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

namespace coop::building_ask {
namespace {

namespace BI = coop::building_inert;
namespace BS = coop::building_state;
namespace CR = ue_wrap::class_resolve;
namespace E  = ue_wrap::engine;
namespace EL = coop::element;
namespace HI = coop::hand_item;
namespace N  = coop::net;
namespace R  = ue_wrap::reflection;
namespace SG = ue_wrap::script_gate;
namespace W  = coop::save_record_wire;
using ue_wrap::FRotator;
using ue_wrap::FVector;

UE_FACT_FN(kRowWallHit, "building_ask", L"customWall_C", L"addDamage", Declared);
UE_FACT_FN(kRowNailNail, "building_ask", L"nail_C", L"nailNail", Declared);
UE_FACT_FN(kRowNailAttach, "building_ask", L"nail_C", L"attach", Declared);
constexpr int kTagWallHit = 0x42415348;  // 'BASH'
constexpr int kTagNailMake = 0x4241534E;  // 'BASN'

enum Op : uint8_t { kWall = 1, kPosterPut = 2, kPosterTake = 3, kNail = 4, kNailHit = 5, kWallHit = 6, kWallFix = 7 };
enum NailFn : int32_t { kNailNail = 0, kNailAttach = 1 };

// Each verb's own reach (patterns #7): a wall builder aims its wall far off, a nailgun's projectile flies until it hits; a
// poster, a hand nail, a pin, a hit and a fix are the hand's.
constexpr float kFarCm = 3000.f;
constexpr float kNearCm = 800.f;
constexpr float kMaxDamage = 100000.f;
constexpr float kMaxNailLength = 1000.f;
constexpr N::IntentBudget kBudget{8.0f, 4.0f};   // a burst of nails, then four acts a second
constexpr size_t kMaxPending = 16;

N::Session* g_session = nullptr;
coop::blob_chunks::Assembler g_asm;
uint32_t g_seq = 0;
bool g_hookSet = false, g_wallWatched = false, g_nailWatched = false;
uint32_t g_sent = 0, g_done = 0, g_refused = 0;
N::RefusalTally g_refusals{"building_ask"};

bool IsClient() { return g_session && g_session->connected() && g_session->role() == N::Role::Client; }
bool IsHost() { return g_session && g_session->running() && g_session->role() == N::Role::Host; }

// ---- fields, by upstream's per-class offset cache ----

template <class T>
bool Get(void* obj, R::InstanceOffset& f, T& out) {
    const int32_t off = obj ? f.Of(obj) : -1;
    if (off < 0) return false;
    std::memcpy(&out, static_cast<const uint8_t*>(obj) + off, sizeof(out));
    return true;
}
template <class T>
bool Put(void* obj, R::InstanceOffset& f, const T& v) {
    const int32_t off = obj ? f.Of(obj) : -1;
    if (off < 0) return false;
    std::memcpy(static_cast<uint8_t*>(obj) + off, &v, sizeof(v));
    return true;
}
bool GetFlag(void* obj, R::BoolOffset& f) {
    int32_t off = -1;
    uint8_t mask = 0;
    return obj && f.Of(obj, off, mask) && (static_cast<const uint8_t*>(obj)[off] & mask) != 0;
}
void PutFlag(void* obj, R::BoolOffset& f, bool on) {
    int32_t off = -1;
    uint8_t mask = 0;
    if (!obj || !f.Of(obj, off, mask)) return;
    uint8_t& b = static_cast<uint8_t*>(obj)[off];
    b = on ? static_cast<uint8_t>(b | mask) : static_cast<uint8_t>(b & ~mask);
}
void* LiveObj(void* obj, R::InstanceOffset& f) {
    void* v = nullptr;
    return Get(obj, f, v) && v && R::IsLive(v) ? v : nullptr;
}

R::InstanceOffset g_cube{L"cube"}, g_actorbuild{L"actorbuild"}, g_rot{L"rot"}, g_shape{L"shape"}, g_material{L"material"};
R::InstanceOffset g_holder{L"holdingPlayer"}, g_posterClass{L"posterClass"}, g_decal{L"decal"}, g_type{L"type"};
R::InstanceOffset g_filename{L"filename"}, g_health{L"health"}, g_maxHealth{L"maxHealth"}, g_length{L"length"};
R::BoolOffset g_cheat{L"cheat"}, g_custom{L"custom"};
R::ParamOffset g_damageOff{L"damage"}, g_actorOff{L"actor"}, g_isFineOff{L"isFine"}, g_failOff{L"fail"};

bool Finite(const FVector& v) { return std::isfinite(v.X) && std::isfinite(v.Y) && std::isfinite(v.Z); }

// A component's world transform.
struct Xform {
    FVector at{};
    FRotator rot{};
    FVector scale{1.f, 1.f, 1.f};
};
bool XformOf(void* comp, Xform& x) {
    return comp && E::TryGetComponentLocation(comp, x.at) && E::TryGetComponentWorldRotation(comp, x.rot) &&
           E::TryGetComponentWorldScale(comp, x.scale);
}

// ---- the wire: [u8 op][u32 eid][u32 eid2][wstr class][f32 x9][i32 a][i32 b][u8 flags][wstr name][f32 amount] ----

struct Ask {
    uint8_t op = 0;
    uint32_t eid = 0, eid2 = 0;
    std::wstring cls;
    Xform x;
    int32_t a = 0, b = 0;
    uint8_t flags = 0;
    std::wstring name;
    float amount = 0.f;
};

void AppX(std::vector<uint8_t>& b, const Xform& x) {
    for (float v : {x.at.X, x.at.Y, x.at.Z, x.rot.Pitch, x.rot.Yaw, x.rot.Roll, x.scale.X, x.scale.Y, x.scale.Z})
        W::AppF32(b, v);
}
bool RdX(const std::vector<uint8_t>& b, size_t& o, Xform& x) {
    float* const f[9] = {&x.at.X, &x.at.Y, &x.at.Z, &x.rot.Pitch, &x.rot.Yaw, &x.rot.Roll, &x.scale.X, &x.scale.Y, &x.scale.Z};
    for (float* p : f)
        if (!W::RdF32(b, o, *p) || !std::isfinite(*p)) return false;
    return std::fabs(x.at.X) <= N::kMaxCoord && std::fabs(x.at.Y) <= N::kMaxCoord && std::fabs(x.at.Z) <= N::kMaxCoord;
}

std::vector<uint8_t> Encode(const Ask& k) {
    std::vector<uint8_t> b;
    W::AppU8(b, k.op);
    W::AppU32(b, k.eid);
    W::AppU32(b, k.eid2);
    W::AppWStr(b, k.cls);
    AppX(b, k.x);
    W::AppI32(b, k.a);
    W::AppI32(b, k.b);
    W::AppU8(b, k.flags);
    W::AppWStr(b, k.name);
    W::AppF32(b, k.amount);
    return b;
}

bool Decode(const std::vector<uint8_t>& b, Ask& k) {
    size_t o = 0;
    if (!W::RdU8(b, o, k.op) || k.op < kWall || k.op > kWallFix || !W::RdU32(b, o, k.eid) || !W::RdU32(b, o, k.eid2) ||
        !W::RdWStr(b, o, k.cls) || k.cls.size() > 64 || !RdX(b, o, k.x) || !W::RdI32(b, o, k.a) || !W::RdI32(b, o, k.b) ||
        !W::RdU8(b, o, k.flags) || !W::RdWStr(b, o, k.name) || k.name.size() > 128 || !W::RdF32(b, o, k.amount) ||
        !std::isfinite(k.amount) || std::fabs(k.amount) > kMaxDamage)
        return false;
    if (k.op == kNail && (k.a < kNailNail || k.a > kNailAttach || k.amount < 0.f || k.amount > kMaxNailLength)) return false;
    return o == b.size();
}

bool Send(const Ask& k, const char* what) {
    if (!IsClient()) return false;
    if (!coop::blob_chunks::SendBlob(g_session, N::ReliableKind::BuildingAsk, ++g_seq, Encode(k))) return false;
    ++g_sent;
    UE_LOGI("building_ask: CLIENT asked the host: %s", what);
    return true;
}

uint32_t EidOf(void* actor) {
    const EL::ElementId e = actor ? EL::Registry::Get().EidForActor(actor) : EL::kInvalidId;
    return e == EL::kInvalidId ? 0u : static_cast<uint32_t>(e);
}

// ---- CLIENT: the acts ----

void* Me() { return coop::players::Registry::Get().Local(); }

BI::AskAnswer AskWall(void* tool) {
    void* const cube = LiveObj(tool, g_cube);
    FVector cs{};
    // A zero size is the tool's own refusal: its addWall says so and spawns nothing.
    if (!cube || !E::TryGetComponentWorldScale(cube, cs) || std::fmin(cs.X, std::fmin(cs.Y, cs.Z)) <= 0.f)
        return BI::AskAnswer::Run;
    void* cls = nullptr;
    Ask k;
    k.op = kWall;
    if (!Get(tool, g_actorbuild, cls) || !cls || !XformOf(LiveObj(tool, g_rot), k.x) || !Get(tool, g_shape, k.a) ||
        !Get(tool, g_material, k.b))
        return BI::AskAnswer::None;
    k.cls = R::ToString(R::NameOf(cls));
    k.flags = GetFlag(tool, g_cheat) ? 1 : 0;
    Send(k, "a wall builder's wall");
    return BI::AskAnswer::Cancel;
}

BI::AskAnswer AskPosterPut(void* item) {
    void* const player = LiveObj(item, g_holder);
    ue_wrap::hit_result::Hit hit;
    if (!player || !ue_wrap::hit_result::ReadField(player, L"hitResult", &hit)) return BI::AskAnswer::None;
    // The put's own refusals: no blocking hit, or a hit on what simulates.
    if (!hit.blocking || (hit.component && E::IsComponentSimulatingPhysics(hit.component))) return BI::AskAnswer::Cancel;
    void* cls = nullptr;
    R::FName file{};
    Ask k;
    k.op = kPosterPut;
    if (!Get(item, g_posterClass, cls) || !cls || !XformOf(LiveObj(item, g_decal), k.x) || !Get(item, g_type, k.a))
        return BI::AskAnswer::None;
    Get(item, g_filename, file);
    k.cls = R::ToString(R::NameOf(cls));
    k.name = R::ToString(file);
    k.flags = GetFlag(item, g_custom) ? 1 : 0;
    k.eid2 = EidOf(item);
    Send(k, "a poster put up");
    return BI::AskAnswer::Cancel;
}

BI::AskAnswer AskPosterTake(void* poster) {
    Ask k;
    k.op = kPosterTake;
    k.eid = EidOf(poster);
    if (!k.eid || !Send(k, "a poster taken down")) return BI::AskAnswer::None;
    return BI::AskAnswer::Run;   // the take runs here: this hand takes the item, this copy goes
}

BI::AskAnswer AskNailHit(const SG::Call& c) {
    const int32_t off = g_damageOff.Of(c.function);
    Ask k;
    k.op = kNailHit;
    k.eid = EidOf(c.object);
    if (!k.eid || off < 0 || !c.locals) return BI::AskAnswer::None;
    std::memcpy(&k.amount, c.locals + off, sizeof(float));
    Send(k, "a hit on a nail");
    return BI::AskAnswer::Cancel;
}

BI::AskAnswer AskFix(const SG::Call& c) {
    if (!c.object || !BS::IsHealthWallName(R::ToString(R::NameOf(R::ClassOf(c.object))))) return BI::AskAnswer::None;
    float h = 0.f, m = 0.f;
    if (!Get(c.object, g_health, h) || !Get(c.object, g_maxHealth, m)) return BI::AskAnswer::None;
    const bool fine = h >= m;
    const int32_t off = g_isFineOff.Of(c.function);
    if (uint8_t* out = off >= 0 ? SG::OutParamPtr(c, off) : nullptr) *out = fine ? 1 : 0;
    Ask k;
    k.op = kWallFix;
    k.eid = EidOf(c.object);
    if (!fine && k.eid) Send(k, "a wall fixed");
    return BI::AskAnswer::Cancel;
}

BI::AskAnswer OnAct(BI::AskAct act, const SG::Call& c) {
    if (!IsClient() || !c.object) return BI::AskAnswer::None;
    switch (act) {
    case BI::AskAct::BuilderAdd: return AskWall(c.object);
    case BI::AskAct::PosterPut: return AskPosterPut(c.object);
    case BI::AskAct::PosterTake: return AskPosterTake(c.object);
    case BI::AskAct::PosterPicker: return BI::AskAnswer::Run;
    // The tool runs as the game has it (a pocket nail or the held nail spent, a projectile flown); its nail is made by the
    // host from the new nail's own nailNail or attach (OnNailMakePre).
    case BI::AskAct::NailUse:
    case BI::AskAct::TryGetNail: return BI::AskAnswer::Run;
    case BI::AskAct::WallFix: return AskFix(c);
    case BI::AskAct::NailHit: return AskNailHit(c);
    case BI::AskAct::RugTake:
    case BI::AskAct::RugPut: return coop::building_laid_ask::AskRug(act == BI::AskAct::RugPut, c);
    }
    return BI::AskAnswer::None;
}

// [dev] nail_ask_old, the nailhammer drill's red: a client's own nail goes with its drop, and the host ends a nail with one end.
bool OldNailAsk() {
    static const bool s_old = coop::config::ResolveFlag(coop::config_registry::rows::nail_ask_old);
    return s_old;
}

// CLIENT: a new nail of this peer's own tool -- no element names it -- ties nothing here (patterns #4): its nailNail or
// attach is cancelled, its class, transform and length go to the host, which makes it and traces its ends itself, and it
// ends here. A host copy (it has an element) runs as upstream's lane has it.
SG::Verdict OnNailMakePre(const SG::Call& c) {
    if (c.tag != kTagNailMake || !IsClient() || !c.object || EidOf(c.object)) return SG::Verdict::Run;
    if (BI::Ask(BI::AskAct::TryGetNail, c) != BI::AskAnswer::Run) return SG::Verdict::Run;   // the drill's arms: upstream's
    Ask k;
    k.op = kNail;
    k.cls = R::ToString(R::NameOf(R::ClassOf(c.object)));
    k.a = c.function && R::NameEquals(R::NameOf(c.function), L"attach") ? kNailAttach : kNailNail;
    if (!E::TryGetActorLocation(c.object, k.x.at) || !E::TryGetActorRotation(c.object, k.x.rot)) return SG::Verdict::Run;
    k.x.scale = E::GetActorScale3D(c.object);
    Get(c.object, g_length, k.amount);
    if (const int32_t off = g_failOff.Of(c.function); off >= 0)
        if (uint8_t* out = SG::OutParamPtr(c, off)) *out = 0;
    Send(k, "a nail this player's tool made");
    // Gone with its drop suppressed: nail_C's ReceiveDestroyed spawns its naildrop, which here was a loose nail beside the
    // host's own (a hammer's nail popped off and doubled).
    void* const nail = c.object;
    ue_wrap::game_thread::Post([nail] {
        if (!R::IsLive(nail)) return;
        if (OldNailAsk() || coop::building_join::DestroyPiece(nail) == coop::building_join::Destroy::WatchDead)
            E::DestroyActor(nail);
    });
    return SG::Verdict::Cancel;
}

// CLIENT: a hit on a wall copy by this player or what it holds goes to the host. The copy's Damage, which the hit's body
// runs, is upstream's to cancel.
SG::Verdict OnWallHitPre(const SG::Call& c) {
    if (c.tag != kTagWallHit || !IsClient() || !c.object || !c.locals) return SG::Verdict::Run;
    const int32_t aOff = g_actorOff.Of(c.function), dOff = g_damageOff.Of(c.function);
    if (aOff < 0 || dOff < 0) return SG::Verdict::Run;
    void* causer = nullptr;
    std::memcpy(&causer, c.locals + aOff, sizeof(void*));
    void* const me = Me();
    E::MainPlayerGrabState grab{};
    const bool mine = causer && (causer == me || (E::ReadMainPlayerGrabState(me, grab) && causer == grab.grabbingActor));
    Ask k;
    k.op = kWallHit;
    k.eid = EidOf(c.object);
    std::memcpy(&k.amount, c.locals + dOff, sizeof(float));
    if (mine && k.eid && k.amount > 0.f && E::TryGetActorLocation(c.object, k.x.at)) Send(k, "a hit on a wall");
    return SG::Verdict::Run;
}

// ---- HOST: the judge (patterns #6: living sender, its held tool, reach, the per-slot budget, then the act) ----

struct Pending {
    Ask k;
};
struct Slot {
    N::IntentQueue<Pending> queue;
    bool waitSaid = false;
};
Slot g_slots[N::kMaxPeers];

void* ClassOf(const std::wstring& name) {
    const CR::Resolved r = CR::ResolveClass(name.c_str(), CR::AnyFamily(), CR::Load::Immediate);
    return r.state == CR::ClassState::Found ? r.cls : nullptr;
}

// The family's own spelling of a class name, matched without case as the engine's names are (a class's name prints with
// whichever spelling its name entry was first made with: poster_C reads "poster_c"). Empty when it is none of the family.
std::wstring FamilyName(const std::wstring& name) {
    for (size_t i = 0; i < BS::kFamilyCount; ++i)
        if (const wchar_t* f = BS::FamilyName(i); f && _wcsicmp(f, name.c_str()) == 0) return f;
    return {};
}
bool IsPoster(const std::wstring& family) { return family.rfind(L"poster", 0) == 0; }

// Whether the slot's hand holds, or last held (a hand nail ends as it is used), one of the tools that make a nail.
bool HoldsNailTool(uint8_t slot) {
    for (const wchar_t* t : {L"prop_nailgun_C", L"prop_nail_C", L"prop_pin_C", L"prop_hammer_C", L"prop_hammertool_C"})
        if (HI::LastHeldClassIsA(slot, t)) return true;
    return false;
}

N::Served Refuse(uint8_t slot, const char* why) {
    ++g_refused;
    g_refusals.Note(slot, why, N::RefusalTally::Clock::now());
    return N::Served::Done;
}

// A nail's end that is moving here: a hand holds it, a client's hold drives it, or a client's row syncs it. A nail tied to
// one fights the move, and the end's copy is flung (issue #88: a bench a client swung and nailed went 90 m).
bool EndMoving(void* end) {
    static const bool s_off = coop::config::ResolveFlag(coop::config_registry::rows::nail_guard_off);
    if (s_off || !end || !R::IsLive(end)) return false;
    const uint32_t eid = static_cast<uint32_t>(coop::prop_element_tracker::GetPropElementIdForActor(end));
    return coop::prop_drive_host::InAHand(end) || coop::remote_prop::DrivingSlotOf(end) >= 0 ||
           (eid != 0 && coop::prop_drive_host::ClientSyncerOf(eid) != 0);
}

// The outcome of a reach: Wait while the sender has no body yet, else whether it may act.
enum class Reach : uint8_t { Ok, No, Wait };
Reach ReachOf(const EL::IntentSubject& s) {
    if (s.outcome == EL::IntentOutcome::NoBody) return Reach::Wait;
    return s ? Reach::Ok : Reach::No;
}
Reach AtPoint(uint8_t slot, const FVector& at, float reach) {
    return ReachOf(EL::IntentTarget::ForClientIntent(*g_session, slot, reach).AuthorizeSegment(at, at));
}
Reach AtPiece(uint8_t slot, uint32_t eid, float reach, void*& actor) {
    const EL::IntentSubject s =
        EL::IntentTarget::ForClientIntent(*g_session, slot, reach).Resolve(static_cast<EL::ElementId>(eid), EL::ElementType::Building);
    actor = s ? s.actor : nullptr;
    return ReachOf(s);
}

N::Served DoWall(uint8_t slot, const Ask& k) {
    const std::wstring fam = FamilyName(k.cls);
    if (fam.empty() || BS::IsNailName(fam) || IsPoster(fam)) return Refuse(slot, "a wall ask names no wall");
    if (!HI::HeldClassIsA(slot, L"prop_wallbuilder_C")) return Refuse(slot, "a wall ask without a wall builder held");
    switch (AtPoint(slot, k.x.at, kFarCm)) {
    case Reach::Wait: return N::Served::Wait;
    case Reach::No: return Refuse(slot, "a wall out of reach");
    case Reach::Ok: break;
    }
    void* const cls = ClassOf(fam);
    void* const w = cls ? E::BeginDeferredSpawn(cls, k.x.at, k.x.rot, 1, &k.x.scale) : nullptr;
    if (!w) return Refuse(slot, "a wall's class did not spawn");
    Put(w, g_shape, k.a);
    Put(w, g_material, k.b);
    if (!E::FinishDeferredSpawn(w, k.x.at, k.x.rot, &k.x.scale)) return Refuse(slot, "a wall's spawn did not finish");
    if (k.flags & 1) {
        void* fn = R::FindDispatchFunctionCached(R::ClassOf(w), L"buildWall");
        ue_wrap::ParamFrame f(fn);
        if (fn && f.valid()) {
            f.Set<bool>(L"cheat", true);
            ue_wrap::Call(w, f);
        }
    }
    ++g_done;
    return N::Served::Done;
}

// HOST: the held posters a put spent, by element id. A put ends its poster, but the destroy lands at the frame's end, and
// every click a client makes inside one round trip asks again for the same poster: each of those finds it spent here.
std::unordered_map<uint32_t, void*> g_spentPosters;   // id -> the poster it named, so a reused id is a new poster

N::Served DoPosterPut(uint8_t slot, const Ask& k) {
    const std::wstring fam = FamilyName(k.cls);
    if (!IsPoster(fam)) return Refuse(slot, "a poster ask names no poster");
    switch (AtPoint(slot, k.x.at, kNearCm)) {
    case Reach::Wait: return N::Served::Wait;
    case Reach::No: return Refuse(slot, "a poster out of reach");
    case Reach::Ok: break;
    }
    // A put spends the held poster, as the game's does: no live poster, or one a put already spent, puts nothing up
    // (Ghezra/Multivoid issue 77: a client's clicks inside one round trip each put up a poster from one held poster).
    void* const item = k.eid2 ? EL::LiveActorOfType(static_cast<EL::ElementId>(k.eid2), EL::ElementType::Prop) : nullptr;
    const auto spent = g_spentPosters.find(k.eid2);
    if (!item) return Refuse(slot, "a poster put naming no live poster item");
    if (spent != g_spentPosters.end() && spent->second == item) return Refuse(slot, "a poster put of a poster already spent");
    if (!HI::LastHeldClassIsA(slot, L"prop_poster_C")) return Refuse(slot, "a poster put without a poster held");
    void* const cls = ClassOf(fam);
    void* const p = cls ? E::BeginDeferredSpawn(cls, k.x.at, k.x.rot, 1, &k.x.scale) : nullptr;
    if (!p) return Refuse(slot, "a poster's class did not spawn");
    Put(p, g_type, k.a);
    Put(p, g_filename, ue_wrap::fname_utils::StringToFName(k.name));
    PutFlag(p, g_custom, (k.flags & 1) != 0);
    if (!E::FinishDeferredSpawn(p, k.x.at, k.x.rot, &k.x.scale)) return Refuse(slot, "a poster's spawn did not finish");
    if (g_spentPosters.size() > 256) g_spentPosters.clear();   // ids long since ended; a live poster is never reused
    g_spentPosters[k.eid2] = item;
    E::DestroyActor(item);   // the put ends the held poster, as the game's does
    ++g_done;
    return N::Served::Done;
}

N::Served DoPosterTake(uint8_t slot, const Ask& k) {
    void* poster = nullptr;
    switch (AtPiece(slot, k.eid, kNearCm, poster)) {
    case Reach::Wait: return N::Served::Wait;
    case Reach::No: return Refuse(slot, "a poster take of no poster in reach");
    case Reach::Ok: break;
    }
    if (E::DestroyActor(poster)) ++g_done;
    return N::Served::Done;
}

// The nail made as the asker's tool made it: its class at its transform, its length, then the same nailNail or attach,
// whose traces find the ends on the host's own world (patterns #8). Upstream's lane carries it to every peer.
N::Served DoNail(uint8_t slot, const Ask& k) {
    const std::wstring fam = FamilyName(k.cls);
    if (!BS::IsNailName(fam)) return Refuse(slot, "a nail ask names no nail");
    if (!HoldsNailTool(slot)) return Refuse(slot, "a nail ask without a nail tool held");
    switch (AtPoint(slot, k.x.at, k.a == kNailAttach ? kNearCm : kFarCm)) {
    case Reach::Wait: return N::Served::Wait;
    case Reach::No: return Refuse(slot, "a nail out of reach");
    case Reach::Ok: break;
    }
    void* const cls = ClassOf(fam);
    void* const nail = cls ? E::BeginDeferredSpawn(cls, k.x.at, k.x.rot, 1, &k.x.scale) : nullptr;
    if (!nail) return Refuse(slot, "a nail's class did not spawn");
    if (k.amount > 0.f) Put(nail, g_length, k.amount);
    if (!E::FinishDeferredSpawn(nail, k.x.at, k.x.rot, &k.x.scale)) return Refuse(slot, "a nail's spawn did not finish");
    const wchar_t* const fnName = k.a == kNailAttach ? L"attach" : L"nailNail";
    void* const fn = R::FindDispatchFunctionCached(R::ClassOf(nail), fnName);
    ue_wrap::ParamFrame f(fn);
    bool fail = true;
    if (fn && f.valid()) {
        f.Set<bool>(L"a", false);
        if (ue_wrap::Call(nail, f)) fail = f.Get<bool>(L"fail");
    }
    // A nail that hit nothing destroyed itself (its drop is the game's). One that is still here is stuck in what it hit, though
    // `fail` says it found no second end (a hammer's nail into bare floor or a wall): the game keeps it so, and so does this.
    if (!R::IsLive(nail)) return Refuse(slot, "a nail that held nothing");
    if (fail && OldNailAsk()) {
        E::DestroyActor(nail);
        return Refuse(slot, "a nail that held nothing");
    }
    void* a = nullptr;
    void* b = nullptr;
    ue_wrap::nail::EndActors(nail, a, b);
    if (EndMoving(a) || EndMoving(b)) {
        E::DestroyActor(nail);
        return Refuse(slot, "a nail into an end that is held or moving");
    }
    ++g_done;
    return N::Served::Done;
}

N::Served DoNailHit(uint8_t slot, const Ask& k) {
    void* nail = nullptr;
    switch (AtPiece(slot, k.eid, kNearCm, nail)) {
    case Reach::Wait: return N::Served::Wait;
    case Reach::No: return Refuse(slot, "a hit on no nail in reach");
    case Reach::Ok: break;
    }
    FVector at{};
    E::TryGetActorLocation(nail, at);
    void* const fn = R::FindDispatchFunctionCached(R::ClassOf(nail), L"addDamage");
    ue_wrap::ParamFrame f(fn);
    if (!fn || !f.valid()) return Refuse(slot, "a nail's addDamage did not resolve");
    coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(slot);
    f.Set<void*>(L"actor", rp && rp->valid() ? rp->GetActor() : nullptr);
    f.Set<float>(L"damage", k.amount);
    ue_wrap::hit_result::Write(f, L"hit", nail, E::RootComponentOf(nail), at);
    if (ue_wrap::Call(nail, f)) ++g_done;
    return N::Served::Done;
}

N::Served DoWallHit(uint8_t slot, const Ask& k) {
    if (k.amount <= 0.f) return Refuse(slot, "a wall hit of no damage");
    void* wall = nullptr;
    switch (AtPiece(slot, k.eid, kNearCm, wall)) {
    case Reach::Wait: return N::Served::Wait;
    case Reach::No: return Refuse(slot, "a hit on no wall in reach");
    case Reach::Ok: break;
    }
    void* const fn = R::FindDispatchFunctionCached(R::ClassOf(wall), L"Damage");
    ue_wrap::ParamFrame f(fn);
    if (!fn || !f.valid()) return Refuse(slot, "a wall's Damage did not resolve");
    f.Set<float>(L"damage", k.amount);
    f.Set(L"location", k.x.at);
    if (ue_wrap::Call(wall, f)) ++g_done;
    return N::Served::Done;
}

N::Served DoWallFix(uint8_t slot, const Ask& k) {
    if (!HI::LastHeldClassIsA(slot, L"prop_wallfixer_C")) return Refuse(slot, "a fix without a wall fixer held");
    void* wall = nullptr;
    switch (AtPiece(slot, k.eid, kNearCm, wall)) {
    case Reach::Wait: return N::Served::Wait;
    case Reach::No: return Refuse(slot, "a fix of no wall in reach");
    case Reach::Ok: break;
    }
    if (ue_wrap::component_calls::CallParamlessNamed(wall, L"fix")) ++g_done;
    return N::Served::Done;
}

N::Served Execute(uint8_t slot, const Ask& k) {
    if (!g_session->IsSlotWorldReady(slot)) return N::Served::Wait;
    if (coop::players::Registry::Get().LifeOf(slot) == coop::players::PuppetLife::Dead)
        return Refuse(slot, "an ask from a dead player");
    switch (k.op) {
    case kWall: return DoWall(slot, k);
    case kPosterPut: return DoPosterPut(slot, k);
    case kPosterTake: return DoPosterTake(slot, k);
    case kNail: return DoNail(slot, k);
    case kNailHit: return DoNailHit(slot, k);
    case kWallHit: return DoWallHit(slot, k);
    case kWallFix: return DoWallFix(slot, k);
    default: return N::Served::Done;
    }
}

void HostServe() {
    for (uint8_t slot = 1; slot < N::kMaxPeers; ++slot) {
        Slot& sl = g_slots[slot];
        sl.queue.Serve(kBudget, N::NowMs, [&](const Pending& p) {
            const N::Served v = Execute(slot, p.k);
            if (v == N::Served::Wait && !sl.waitSaid) {
                sl.waitSaid = true;
                UE_LOGI("building_ask: HOST slot %u's acts wait for its body or its world", static_cast<unsigned>(slot));
            } else if (v == N::Served::Done) {
                sl.waitSaid = false;
            }
            return v;
        });
    }
}

}  // namespace

void Install(N::Session* session) {
    g_session = session;
    if (!g_hookSet) {
        BI::SetAskHook(&OnAct);
        g_hookSet = true;
    }
    if (!g_wallWatched && !(g_wallWatched = SG::WatchName(kRowWallHit, kTagWallHit, &OnWallHitPre, nullptr)))
        UE_LOGE("building_ask: the gate took no watch on a wall's hit");
    if (!g_nailWatched) {
        g_nailWatched = SG::WatchName(kRowNailNail, kTagNailMake, &OnNailMakePre, nullptr) &&
                        SG::WatchName(kRowNailAttach, kTagNailMake, &OnNailMakePre, nullptr);
        if (!g_nailWatched) UE_LOGE("building_ask: the gate took no watch on a new nail's nailNail or attach");
    }
}

void Tick() {
    if (!g_session || !g_session->running()) return;
    static auto s_lastSweep = std::chrono::steady_clock::now();
    const auto now = std::chrono::steady_clock::now();
    if (now - s_lastSweep >= std::chrono::seconds(1)) {
        s_lastSweep = now;
        g_asm.Sweep(now, std::chrono::seconds(20));
    }
    g_refusals.Flush(now);
    if (IsHost()) HostServe();
}

void OnChunk(const N::BlobChunkPayload& p, int senderSlot) {
    if (!IsHost() || senderSlot <= 0 || senderSlot >= static_cast<int>(N::kMaxPeers)) return;
    const uint8_t slot = static_cast<uint8_t>(senderSlot);
    std::vector<uint8_t> blob;
    if (!g_asm.OnChunk(p, slot, blob)) return;
    Pending pd;
    if (!Decode(blob, pd.k)) {
        Refuse(slot, "a malformed ask");
        return;
    }
    if (!g_slots[slot].queue.Push(std::move(pd), kMaxPending)) Refuse(slot, "an ask past the queue's cap");
}

void OnPeerLeftSlot(int slot) {
    if (slot <= 0 || slot >= static_cast<int>(N::kMaxPeers)) return;
    g_asm.ClearSlot(static_cast<uint8_t>(slot));
    g_slots[slot] = Slot{};
}

void OnDisconnect() {
    if (g_sent || g_done || g_refused)
        UE_LOGI("building_ask: session end -- asked %u, done %u, refused %u", g_sent, g_done, g_refused);
    g_sent = g_done = g_refused = 0;
    g_asm.Clear();
    for (Slot& s : g_slots) s = Slot{};
    g_refusals.Clear();
    g_session = nullptr;
}

}  // namespace coop::building_ask
