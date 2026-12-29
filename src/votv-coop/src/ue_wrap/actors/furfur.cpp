// ue_wrap/actors/furfur.cpp -- see ue_wrap/actors/furfur.h.

#include "ue_wrap/actors/furfur.h"

#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/actors/prop.h"
#include "ue_wrap/core/fname_utils.h"
#include "ue_wrap/engine/engine.h"

#include "ue_wrap/core/trace.h"

#include <cmath>
#include <random>

namespace ue_wrap::furfur {
namespace {

namespace R = reflection;

CachedObjRef g_cls;   // a level reload can make the class anew
int32_t g_offVis = -1;
int32_t g_offHidden = -1;
int32_t g_offMesh = -1, g_offAudio = -1, g_offRadar = -1, g_offNoRifle = -1;
uint8_t g_maskNoRifle = 0;
uint8_t g_maskHidden = 0;
bool g_failSaid = false;

bool RunNoArgs(void* obj, const wchar_t* fn) {
    void* const f = obj ? R::FindDispatchFunctionCached(R::ClassOf(obj), fn) : nullptr;
    ParamFrame frame(f);
    return frame.valid() && Call(obj, frame);
}

}  // namespace

bool EnsureResolved() {
    if (g_cls.Alive()) return true;
    void* const cls = object_index::ClassByName(L"wendussy_C");
    if (!cls) return false;
    g_offVis = R::FindPropertyOffset(cls, L"vis");
    if (!R::FindBoolProperty(cls, L"bHidden", g_offHidden, g_maskHidden)) g_offHidden = -1;
    if (g_offVis < 0 || g_offHidden < 0) {
        if (!g_failSaid) {
            g_failSaid = true;
            UE_LOGE("furfur: wendussy_C's vis timeline or bHidden did not resolve -- a client's sighting fades nothing");
        }
        return false;
    }
    g_offMesh = R::FindPropertyOffset(cls, L"skeletalMesh");
    g_offAudio = R::FindPropertyOffset(cls, L"audio");
    g_offRadar = R::FindPropertyOffset(cls, L"radarPoint");
    if (!R::FindBoolProperty(cls, L"noNeedRifle", g_offNoRifle, g_maskNoRifle)) g_offNoRifle = -1;
    g_cls.Set(cls);
    UE_LOGI("furfur: resolved wendussy_C=%p vis@0x%04X mesh@0x%04X audio@0x%04X radar@0x%04X noNeedRifle@0x%04X", cls,
            g_offVis, g_offMesh, g_offAudio, g_offRadar, g_offNoRifle);
    return true;
}

bool IsFurfur(void* obj) {
    if (!obj || !EnsureResolved()) return false;
    void* const cls = R::ClassOf(obj);
    void* const kind = g_cls.Raw();
    return cls && R::IsDescendantOfAny(cls, &kind, 1);
}

bool WasSeen(void* actor) {
    if (!IsFurfur(actor) || !R::IsLive(actor)) return false;
    ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(actor), L"WasRecentlyRendered"));
    if (!f.valid() || !f.Set<float>(L"Tolerance", 0.1f) || !Call(actor, f)) return false;
    return f.Get<bool>(L"ReturnValue");
}

bool IsHidden(void* actor) {
    if (!IsFurfur(actor)) return false;
    return (*(static_cast<const uint8_t*>(actor) + g_offHidden) & g_maskHidden) != 0;
}

bool Fade(void* actor) {
    if (!IsFurfur(actor) || !R::IsLive(actor)) return false;
    void* const vis = *reinterpret_cast<void**>(static_cast<char*>(actor) + g_offVis);
    return vis && R::IsLive(vis) && RunNoArgs(vis, L"ReverseFromEnd");
}

bool Vanish(void* actor) { return IsFurfur(actor) && R::IsLive(actor) && RunNoArgs(actor, L"disappear"); }

int DropBones(const FVector& at) {
    void* const cls = object_index::ClassByName(L"prop_C");
    if (!cls) return 0;
    static std::mt19937 rng{std::random_device{}()};
    std::uniform_real_distribution<float> deg(0.f, 360.f);
    int n = 0;
    for (const wchar_t* row : {L"g_bone_0", L"g_bone_2"}) {
        const FVector p{at.X, at.Y, at.Z + 50.f};
        const FRotator r{deg(rng), deg(rng), deg(rng)};
        void* const b = engine::BeginDeferredSpawn(cls, p, r);
        if (!b) continue;
        prop::WritePropName(b, fname_utils::StringToFName(row));
        if (!engine::FinishDeferredSpawn(b, p, r)) continue;
        engine::SetActorLifeSpan(b, 1800.f);
        ++n;
    }
    return n;
}

bool DropTotem(void* worldCtx, const FVector& at, const FVector& eye, const FVector& fwd) {
    void* const cls = object_index::ClassByName(L"prop_wtotem_1_C");
    if (!cls || !worldCtx) return false;
    static std::mt19937 rng{std::random_device{}()};
    std::uniform_real_distribution<float> turn(0.f, 6.2831853f), far(200.f, 2000.f), tilt(-15.f, 15.f),
        yaw(0.f, 360.f), sink(-25.f, 0.f);
    std::uniform_int_distribution<int> row(0, 2);
    for (int i = 0; i < 6; ++i) {
        const float a = turn(rng), d = far(rng);
        const FVector p{at.X + d * std::cos(a), at.Y + d * std::sin(a), at.Z};
        trace::Hit hit{};
        if (!trace::LineHitStatDyn(worldCtx, FVector{p.X, p.Y, p.Z + 1000.f}, FVector{p.X, p.Y, p.Z - 1000.f}, &hit) ||
            !hit.blocked)
            continue;
        const float vx = hit.point.X - eye.X, vy = hit.point.Y - eye.Y, vz = hit.point.Z - eye.Z;
        if (vx * fwd.X + vy * fwd.Y + vz * fwd.Z > 0.f) continue;  // in front of the eye: the game plants none in view
        const FVector q{hit.point.X, hit.point.Y, hit.point.Z + sink(rng)};
        const FRotator r{tilt(rng), yaw(rng), tilt(rng)};
        void* const t = engine::BeginDeferredSpawn(cls, q, r);
        if (!t) continue;
        static const wchar_t* const kRows[] = {L"wtotem_0", L"wtotem_1", L"wtotem_2"};
        prop::WritePropName(t, fname_utils::StringToFName(kRows[row(rng)]));
        if (engine::FinishDeferredSpawn(t, q, r)) return true;
    }
    return false;
}

bool IsSkullBorn(void* actor) {
    if (!IsFurfur(actor) || g_offNoRifle < 0) return false;
    return (*(static_cast<const uint8_t*>(actor) + g_offNoRifle) & g_maskNoRifle) != 0;
}

namespace {
void* Member(void* actor, int32_t off) {
    if (off < 0) return nullptr;
    void* const m = *reinterpret_cast<void**>(static_cast<char*>(actor) + off);
    return m && R::IsLive(m) ? m : nullptr;
}
}  // namespace

bool SetSeenHere(void* actor, bool seen) {
    if (!IsFurfur(actor) || !R::IsLive(actor)) return false;
    bool ok = false;
    if (void* const mesh = Member(actor, g_offMesh)) {
        ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(mesh), L"SetVisibility"));
        ok = f.valid() && f.Set<bool>(L"bNewVisibility", seen) && f.Set<bool>(L"bPropagateToChildren", true) &&
             Call(mesh, f);
    }
    if (!seen) {
        if (void* const audio = Member(actor, g_offAudio)) RunNoArgs(audio, L"Deactivate");
        if (void* const radar = Member(actor, g_offRadar)) {
            uint8_t* const base = static_cast<uint8_t*>(radar);
            int32_t off = -1;
            uint8_t mask = 0;
            if (R::FindBoolProperty(R::ClassOf(radar), L"active", off, mask) && off >= 0) base[off] &= ~mask;
        }
    }
    return ok;
}

bool AppearAt(void* actor, const FVector& at, float yaw) {
    if (!IsFurfur(actor) || !R::IsLive(actor)) return false;
    engine::SetActorLocation(actor, at);
    engine::SetActorRotation(actor, FRotator{0.f, yaw, 0.f});
    return RunNoArgs(actor, L"appear");
}

void* NearestShown(const FVector& at, float maxCm) {
    if (!EnsureResolved()) return nullptr;
    void* best = nullptr;
    float bestD2 = maxCm * maxCm;
    for (void* o : ue_wrap::object_index::InstancesOf(L"wendussy_C")) {
        FVector q{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || IsHidden(o) ||
            !engine::TryGetActorLocation(o, q))
            continue;
        const float d2 = (q.X - at.X) * (q.X - at.X) + (q.Y - at.Y) * (q.Y - at.Y) + (q.Z - at.Z) * (q.Z - at.Z);
        if (d2 <= bestD2) {
            bestD2 = d2;
            best = o;
        }
    }
    return best;
}

}  // namespace ue_wrap::furfur
