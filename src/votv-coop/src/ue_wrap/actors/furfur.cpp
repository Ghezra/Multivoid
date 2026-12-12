// ue_wrap/actors/furfur.cpp -- see ue_wrap/actors/furfur.h.

#include "ue_wrap/actors/furfur.h"

#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/actors/prop.h"
#include "ue_wrap/core/fname_utils.h"
#include "ue_wrap/engine/engine.h"

#include <random>

namespace ue_wrap::furfur {
namespace {

namespace R = reflection;

void* g_cls = nullptr;
int32_t g_offVis = -1;
int32_t g_offHidden = -1;
uint8_t g_maskHidden = 0;
bool g_failSaid = false;

bool RunNoArgs(void* obj, const wchar_t* fn) {
    void* const f = obj ? R::FindDispatchFunctionCached(R::ClassOf(obj), fn) : nullptr;
    ParamFrame frame(f);
    return frame.valid() && Call(obj, frame);
}

}  // namespace

bool EnsureResolved() {
    if (g_cls) return true;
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
    g_cls = cls;
    UE_LOGI("furfur: resolved wendussy_C=%p vis@0x%04X", cls, g_offVis);
    return true;
}

bool IsFurfur(void* obj) {
    if (!obj || !EnsureResolved()) return false;
    void* const cls = R::ClassOf(obj);
    return cls && R::IsDescendantOfAny(cls, &g_cls, 1);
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

void* NearestShown(const FVector& at, float maxCm) {
    if (!EnsureResolved()) return nullptr;
    void* best = nullptr;
    float bestD2 = maxCm * maxCm;
    for (void* o : R::FindObjectsByClass(L"wendussy_C")) {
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
