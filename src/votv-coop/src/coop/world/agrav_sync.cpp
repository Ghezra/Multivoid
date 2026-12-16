// coop/world/agrav_sync.cpp -- see coop/world/agrav_sync.h.

#include "coop/world/agrav_sync.h"

#include "coop/config/config.h"
#include "coop/element/registry.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/props/prop_rest_sync.h"
#include "coop/props/remote_prop.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/core/sdk_profile_names.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_attach.h"
#include "ue_wrap/engine/engine_pawn.h"
#include "ue_wrap/engine/engine_physics.h"
#include "ue_wrap/facts/function_row.h"
#include "ue_wrap/world/world_singleton.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace coop::agrav_sync {
namespace {

namespace N  = coop::net;
namespace R  = ue_wrap::reflection;
namespace E  = ue_wrap::engine;
namespace OI = ue_wrap::object_index;

// The float sets each body it lifts rising at 10 cm/s (its graph's SetPhysicsLinearVelocity); a body whose rise reads
// no faster than this when it is told is told at that 10.
constexpr float kGameRiseCmPerSec = 10.f;
// A lifted copy rising slower than this has stopped, and is set rising again at its drive's end.
constexpr float kStoppedCmPerSec = 2.f;

N::Session* g_session = nullptr;

// HOST: the bodies told lifted, by element id.
std::unordered_map<uint32_t, bool> g_lifted;
uint64_t g_rowsLifted = 0, g_rowsDropped = 0;

// CLIENT: the copies the host's float holds up, each with the host's rise in cm/s. A drive row's end (a host coast of
// a body the float knocked) leaves its copy asleep where the host's was: at that end it is set rising again
// (OnCopyDriveEnded).
std::unordered_map<uint32_t, float> g_clientLifted;
uint64_t g_applied = 0, g_missing = 0, g_relifts = 0;

// VOTVCOOP_AGRAV_TRACE=1: every lift and drop, by element id, with the body's height then, on either role (`[AGRAV]`).
bool Trace() {
    static const bool t = coop::config::ReadEnv("VOTVCOOP_AGRAV_TRACE") == "1";
    return t;
}

void TraceOne(const char* what, uint32_t eid, void* actor, float vz) {
    if (!Trace() || !actor) return;
    ue_wrap::FVector at{}, lin{}, ang{};
    E::GetActorRootPhysicsVelocity(actor, lin, ang);
    if (E::TryGetActorLocation(actor, at))
        UE_LOGI("[AGRAV] %s eid=%u z=%.1f vz=%.1f spin=(%.1f,%.1f,%.1f)", what, eid, at.Z, vz, ang.X, ang.Y, ang.Z);
}

uint32_t EidOf(void* actor) {
    if (!actor) return 0;
    const coop::element::ElementId e = coop::element::Registry::Get().EidForActor(actor);
    return e == coop::element::kInvalidId ? 0u : static_cast<uint32_t>(e);
}

void* ActorOf(uint32_t eid) {
    return eid ? coop::element::LivePropActor(static_cast<coop::element::ElementId>(eid)) : nullptr;
}

float ZOf(void* actor) {
    ue_wrap::FVector at{};
    return actor && E::TryGetActorLocation(actor, at) ? at.Z : 0.f;
}

// A live trigger's `comps`: TArray<UPrimitiveComponent*>, read in place. Its gather fills `comps`; the float copies it to
// `buf` and takes each body off `buf` as it switches that body's gravity, so `buf` is empty a moment after each body
// lifts or drops, and a scan of it saw at most the one body of that moment (Ghezra/Multivoid issue 59). `comps` holds
// the gather until the next.
struct Buf {
    void* const* data = nullptr;
    int32_t num = 0;
};

Buf BufOf(void* trigger) {
    static int32_t s_off = -2;
    if (s_off == -2) {
        s_off = R::FindPropertyOffset(R::ClassOf(trigger), L"comps");
        if (s_off < 0) UE_LOGW("agrav_sync: trigger_agrav_C has no `comps` -- the float is not followed");
    }
    Buf b;
    if (s_off < 0) return b;
    const auto* arr = reinterpret_cast<const uint8_t*>(trigger) + s_off;
    b.data = *reinterpret_cast<void* const* const*>(arr);
    b.num = *reinterpret_cast<const int32_t*>(arr + sizeof(void*));
    if (!b.data || b.num < 0 || b.num > 4096) b = Buf{};
    return b;
}

void Send(bool lifted, const std::vector<N::AgravRow>& rows) {
    if (!g_session || rows.empty()) return;
    for (size_t at = 0; at < rows.size(); at += N::kAgravRowsMax) {
        N::AgravStatePayload p{};
        p.lifted = lifted ? 1 : 0;
        const size_t n = (std::min)(rows.size() - at, static_cast<size_t>(N::kAgravRowsMax));
        p.count = static_cast<uint16_t>(n);
        for (size_t i = 0; i < n; ++i) p.row[i] = rows[at + i];
        if (!g_session->SendReliable(N::ReliableKind::AgravState, &p, sizeof(p)))
            UE_LOGW("agrav_sync: an AgravState of %zu prop(s) was not sent", n);
    }
    (lifted ? g_rowsLifted : g_rowsDropped) += rows.size();
    UE_LOGI("agrav_sync: told %zu prop(s) %s (%llu lifted, %llu dropped in all)", rows.size(),
            lifted ? "lifted" : "dropped", static_cast<unsigned long long>(g_rowsLifted),
            static_cast<unsigned long long>(g_rowsDropped));
}

// A row for `eid`: its rise, and for a lift the spin the float gave it (`actor`'s own, read when it is told).
N::AgravRow Row(uint32_t eid, float vz, void* actor = nullptr) {
    N::AgravRow r{};
    r.eid = eid;
    r.vz = static_cast<int16_t>(std::clamp(vz * 10.f, -32000.f, 32000.f));
    ue_wrap::FVector lin{}, ang{};
    if (actor && E::GetActorRootPhysicsVelocity(actor, lin, ang)) {
        const float w[3] = {ang.X, ang.Y, ang.Z};
        for (int i = 0; i < 3; ++i) r.w[i] = static_cast<int16_t>(std::clamp(w[i] * 10.f, -32000.f, 32000.f));
    }
    return r;
}

// HOST: one step of the float on `trigger`, at each run of its graph that is not its tick: the gather, each body's lift
// (gravity off, its rise and spin set, then a Delay of `time`) and each body's drop are each a run of their own, so a
// body is told in the step that switched it. A body in `comps` whose gravity is off and that simulates is told lifted,
// at the rise the float gave it; one told whose gravity is back on (the float's drop, a hand that took it) is told
// dropped, and one gone is forgotten.
void Step(void* trigger) {
    const Buf b = BufOf(trigger);
    std::vector<N::AgravRow> lift, drop;
    for (int32_t i = 0; i < b.num; ++i) {
        void* const comp = b.data[i];
        if (!comp || !R::IsLive(comp)) continue;
        void* const actor = R::OuterOf(comp);
        const uint32_t eid = EidOf(actor);
        if (!eid || g_lifted.count(eid)) continue;
        // A body that does not simulate here (a frozen prop) is not moved by the float.
        if (E::IsComponentGravityEnabled(comp) || !E::IsComponentSimulatingPhysics(comp)) continue;
        ue_wrap::FVector lin{}, ang{};
        const float vz = E::GetActorRootPhysicsVelocity(actor, lin, ang) && lin.Z > kStoppedCmPerSec ? lin.Z
                                                                                                     : kGameRiseCmPerSec;
        lift.push_back(Row(eid, vz, actor));
        TraceOne("lift", eid, actor, vz);
        g_lifted[eid] = true;
    }
    for (auto it = g_lifted.begin(); it != g_lifted.end();) {
        void* const actor = ActorOf(it->first);
        void* const root = actor ? E::RootComponentOf(actor) : nullptr;
        if (!root || E::IsComponentGravityEnabled(root)) {
            if (root) {
                drop.push_back(Row(it->first, 0.f));
                TraceOne("drop", it->first, actor, 0.f);
            }
            it = g_lifted.erase(it);
        } else {
            ++it;
        }
    }
    Send(true, lift);
    Send(false, drop);
}

// ---- The float's show (EventCue 135, 136) ----

namespace sg = ue_wrap::script_gate;
UE_FACT_FN(kRowCloak, "agrav_sync", L"trigger_agrav_C", L"cloak", Declared);
UE_FACT_FN(kRowGraph, "agrav_sync", L"trigger_agrav_C", L"ExecuteUbergraph_trigger_agrav", Declared);
UE_FACT_FN(kRowTick, "agrav_sync", L"trigger_agrav_C", L"ReceiveTick", Declared);
constexpr int kCloakTag = 0x41475601;  // 'AGV'
bool g_watched = false, g_settled = false;
// HOST: inside a trigger's ReceiveTick, whose body is a run of the graph too (its material's shimmer): not a step.
int g_inTick = 0;
bool g_floating = false;                 // HOST: the show is on
float g_floatAt[3] = {};
void* g_localTrigger = nullptr;          // CLIENT: its own copy of the trigger, which only shows
uint32_t g_cuesSent = 0, g_cuesShown = 0;

void* ObjField(void* o, const wchar_t* name) {
    const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), name) : -1;
    void* const v = off >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(o) + off) : nullptr;
    return v && R::IsLive(v) ? v : nullptr;
}

bool CallBool2(void* o, const wchar_t* fn, const wchar_t* a, bool va, const wchar_t* b, bool vb) {
    ue_wrap::ParamFrame f(o ? R::FindDispatchFunctionCached(R::ClassOf(o), fn) : nullptr);
    return f.valid() && f.Set<bool>(a, va) && (!b || f.Set<bool>(b, vb)) && ue_wrap::Call(o, f);
}

void SendFloatCue(uint32_t cue, int slot) {
    N::EventCuePayload p{};
    p.cueId = cue;
    p.x = g_floatAt[0];
    p.y = g_floatAt[1];
    p.z = g_floatAt[2];
    const bool ok = slot >= 0 ? g_session->SendReliableToSlot(static_cast<uint8_t>(slot), N::ReliableKind::EventCue, &p, sizeof(p))
                              : g_session->SendReliable(N::ReliableKind::EventCue, &p, sizeof(p));
    if (ok) ++g_cuesSent;
}

// HOST: the trigger's cloak is its show's begin (forward) and end (back).
void OnCloakPost(const sg::Call& call) {
    if (!g_session || g_session->role() != N::Role::Host || !g_session->connected() || !call.object || !call.locals)
        return;
    int32_t off = -1;
    uint8_t mask = 0;
    if (!R::FindBoolProperty(call.function, L"forward", off, mask)) return;
    const bool forward = (call.locals[off] & mask) != 0;
    if (forward == g_floating) return;
    g_floating = forward;
    ue_wrap::FVector at{};
    if (E::TryGetActorLocation(call.object, at)) g_floatAt[0] = at.X, g_floatAt[1] = at.Y, g_floatAt[2] = at.Z;
    SendFloatCue(forward ? kCueFloatBegin : kCueFloatEnd, -1);
    UE_LOGI("agrav_sync: HOST the float's show %s at (%.0f,%.0f,%.0f) -- sent", forward ? "begins" : "ends",
            g_floatAt[0], g_floatAt[1], g_floatAt[2]);
}

bool HostLive() { return g_session && g_session->role() == N::Role::Host && g_session->connected(); }

sg::Verdict OnTickPre(const sg::Call&) {
    ++g_inTick;
    return sg::Verdict::Run;
}
void OnTickPost(const sg::Call&) {
    if (g_inTick > 0) --g_inTick;
}
void OnGraphPost(const sg::Call& call) {
    if (g_inTick == 0 && call.object && HostLive()) Step(call.object);
}

// CLIENT: its own trigger at the host's, spawned on the first begin and kept for the next.
void* LocalTrigger(const float at[3]) {
    if (g_localTrigger && R::IsLive(g_localTrigger)) return g_localTrigger;
    g_localTrigger = nullptr;
    void* const cls = OI::ClassByName(L"trigger_agrav_C");
    if (cls) g_localTrigger = E::SpawnActor(cls, ue_wrap::FVector{at[0], at[1], at[2]});
    return g_localTrigger;
}

void ShowBegin(const float at[3]) {
    void* const t = LocalTrigger(at);
    if (!t) {
        UE_LOGW("agrav_sync: CLIENT no trigger of its own to show the float on");
        return;
    }
    CallBool2(t, L"cloak", L"forward", true, nullptr, false);
    void* const light = ObjField(t, L"pointlight");
    void* const cam = ue_wrap::world_singleton::Find(ue_wrap::profile::name::PlayerCameraManagerClass);
    void* const camRoot = cam ? E::RootComponentOf(cam) : nullptr;
    if (light && camRoot) {
        ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(light), L"K2_AttachToComponent"));
        const R::FName none{};
        if (f.valid() && f.Set<void*>(L"Parent", camRoot) && f.SetRaw(L"SocketName", &none, sizeof(none))) {
            f.Set<uint8_t>(L"LocationRule", 0);
            f.Set<uint8_t>(L"RotationRule", 0);
            f.Set<uint8_t>(L"ScaleRule", 0);
            f.Set<bool>(L"bWeldSimulatedBodies", false);
            ue_wrap::Call(light, f);
        }
        CallBool2(light, L"SetVisibility", L"bNewVisibility", true, L"bPropagateToChildren", false);
    }
    const bool hum = CallBool2(ObjField(t, L"arirhover_cue"), L"SetActive", L"bNewActive", true, L"bReset", false);
    ++g_cuesShown;
    UE_LOGI("agrav_sync: CLIENT the float's show begins (light=%d hum=%d)", light && camRoot ? 1 : 0, hum ? 1 : 0);
}

void ShowEnd() {
    void* const t = g_localTrigger && R::IsLive(g_localTrigger) ? g_localTrigger : nullptr;
    if (!t) return;
    CallBool2(ObjField(t, L"arirhover_cue"), L"SetActive", L"bNewActive", false, L"bReset", false);
    CallBool2(ObjField(t, L"pointlight"), L"SetVisibility", L"bNewVisibility", false, L"bPropagateToChildren", false);
    CallBool2(t, L"cloak", L"forward", false, nullptr, false);
    ++g_cuesShown;
    UE_LOGI("agrav_sync: CLIENT the float's show ends");
}

struct Watch {
    const ue_wrap::facts::Function& row;
    sg::PreFn pre;
    sg::PostFn post;
    const char* what;
};
const Watch kWatches[] = {
    {kRowCloak, nullptr, &OnCloakPost, "the float's cloak (a client sees no float's show)"},
    {kRowGraph, nullptr, &OnGraphPost, "the float's graph (no prop it lifts is told)"},
    {kRowTick, &OnTickPre, &OnTickPost, "the trigger's tick (its shimmer would be taken for steps)"},
};

// The watches, taken once and settled once (sg::NameWatchSettled), on either role: only the host's callbacks act.
void TickWatches() {
    if (!g_watched || g_settled) return;
    sg::ResolvePendingNames();
    for (const Watch& w : kWatches)
        if (!sg::NameWatchSettled(w.row, kCloakTag)) return;
    g_settled = true;
    for (const Watch& w : kWatches) {
        if (sg::NameWatchLive(w.row, kCloakTag)) UE_LOGI("agrav_sync: the watch on %s is live", w.what);
        else UE_LOGE("agrav_sync: the watch on %s is not live", w.what);
    }
}

}  // namespace

void Install(N::Session* session) {
    g_session = session;
    if (!g_watched) {
        bool all = true;
        for (const Watch& w : kWatches) all = sg::WatchName(w.row, kCloakTag, w.pre, w.post) && all;
        if (!(g_watched = all)) UE_LOGE("agrav_sync: the gate took no watch on the float's functions");
    }
}

bool OnCue(const N::EventCuePayload& p) {
    if (p.cueId != kCueFloatBegin && p.cueId != kCueFloatEnd) return false;
    if (!g_session || g_session->role() != N::Role::Client) return true;
    if (p.cueId == kCueFloatBegin) {
        const float at[3] = {p.x, p.y, p.z};
        if (std::isfinite(at[0]) && std::isfinite(at[1]) && std::isfinite(at[2])) ShowBegin(at);
    } else {
        ShowEnd();
    }
    return true;
}

void SendJoinSnapshotForSlot(int slot) {
    if (!g_session || g_session->role() != N::Role::Host || slot <= 0 || !g_floating) return;
    SendFloatCue(kCueFloatBegin, slot);
}

void Tick() {
    if (!g_session) return;
    TickWatches();
}

void OnCopyDriveEnded(uint32_t eid, void* actor) {
    if (!g_session || g_session->role() != N::Role::Client || !actor) return;
    const auto it = g_clientLifted.find(eid);
    if (it == g_clientLifted.end()) return;
    void* const root = E::RootComponentOf(actor);
    if (!root || !E::IsPrimitiveComponent(root) || coop::remote_prop::DrivingSlotOf(actor) >= 0) return;
    if (E::IsComponentGravityEnabled(root)) E::SetComponentGravity(root, false);
    // Only a copy that has stopped (the end left it asleep): one still rising keeps its own speed.
    ue_wrap::FVector lin{}, ang{};
    if (E::GetActorRootPhysicsVelocity(actor, lin, ang) && lin.Z > kStoppedCmPerSec) return;
    E::SetComponentLinearVelocity(root, 0.f, 0.f, it->second);
    ++g_relifts;
}

void OnState(const N::AgravStatePayload& p) {
    const bool lifted = p.lifted != 0;
    int done = 0, missing = 0;
    for (int i = 0; i < p.count && i < N::kAgravRowsMax; ++i) {
        const uint32_t eid = p.row[i].eid;
        const float vz = static_cast<float>(p.row[i].vz) / 10.f;
        void* const actor = ActorOf(eid);
        void* const root = actor ? E::RootComponentOf(actor) : nullptr;
        if (!root || !E::IsPrimitiveComponent(root)) { ++missing; continue; }
        E::SetComponentGravity(root, !lifted);
        if (lifted) {
            g_clientLifted[eid] = vz;
            E::SetComponentLinearVelocity(root, 0.f, 0.f, vz);
            // The host's spin, so the copy turns as the host's does (before, each copy kept its own).
            E::SetComponentAngularVelocity(root, p.row[i].w[0] / 10.f, p.row[i].w[1] / 10.f, p.row[i].w[2] / 10.f);
            TraceOne("lift", eid, actor, vz);
        } else {
            TraceOne("drop", eid, actor, vz);
            g_clientLifted.erase(eid);
            coop::prop_rest_sync::NoteLocalMove(actor);
        }
        ++done;
    }
    g_applied += done;
    g_missing += missing;
    UE_LOGI("agrav_sync: the host %s %d prop(s) here (%d with no copy here)", lifted ? "lifted" : "dropped", done,
            missing);
}

void OnDisconnect() {
    if (g_cuesSent || g_cuesShown)
        UE_LOGI("agrav_sync: session end -- float show cues sent %u, shown %u", g_cuesSent, g_cuesShown);
    g_cuesSent = g_cuesShown = 0;
    g_floating = false;
    if (g_localTrigger && R::IsLive(g_localTrigger)) E::DestroyActor(g_localTrigger);
    g_localTrigger = nullptr;
    g_lifted.clear();
    g_clientLifted.clear();
    g_inTick = 0;
    if (g_rowsLifted || g_applied)
        UE_LOGI("agrav_sync: session over -- told %llu lifted and %llu dropped; applied %llu, %llu with no copy, %llu "
                "lifts set again", static_cast<unsigned long long>(g_rowsLifted),
                static_cast<unsigned long long>(g_rowsDropped), static_cast<unsigned long long>(g_applied),
                static_cast<unsigned long long>(g_missing), static_cast<unsigned long long>(g_relifts));
    g_rowsLifted = g_rowsDropped = g_applied = g_missing = g_relifts = 0;
}

}  // namespace coop::agrav_sync
