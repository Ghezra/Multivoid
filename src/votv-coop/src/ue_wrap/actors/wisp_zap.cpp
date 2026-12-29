// ue_wrap/actors/wisp_zap.cpp -- see ue_wrap/actors/wisp_zap.h.

#include "ue_wrap/actors/wisp_zap.h"

#include "ue_wrap/core/log.h"
#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/engine/engine.h"

#include <cstring>

namespace ue_wrap::wisp_zap {
namespace {

namespace R = reflection;

CachedObjRef g_cls;   // a level reload can make the class anew
void* g_pointCls = nullptr;
int32_t g_offTarget = -1;
bool g_failSaid = false;

bool Resolve() {
    if (g_cls.Alive()) return true;
    void* const cls = object_index::ClassByName(kZapClass);
    void* const point = object_index::ClassByName(L"TargetPoint");
    if (!cls || !point) return false;
    g_offTarget = R::FindPropertyOffset(cls, L"target");
    if (g_offTarget < 0) {
        if (!g_failSaid) {
            g_failSaid = true;
            UE_LOGE("wisp_zap: hoelUfoAttack_C's target did not resolve");
        }
        return false;
    }
    g_pointCls = point;
    g_cls.Set(cls);
    return true;
}

}  // namespace

bool IsZap(void* obj) {
    if (!obj || !Resolve()) return false;
    void* const cls = R::ClassOf(obj);
    void* const kind = g_cls.Raw();
    return cls && R::IsDescendantOfAny(cls, &kind, 1);
}

void* SpawnShow(const FVector& from, const FVector& to) {
    if (!Resolve()) return nullptr;
    void* const point = engine::SpawnActor(g_pointCls, to);
    if (!point) return nullptr;
    engine::SetActorLifeSpan(point, 3.f);
    void* const zap = engine::BeginDeferredSpawn(g_cls.Raw(), from, FRotator{});
    if (!zap) return nullptr;
    std::memcpy(static_cast<char*>(zap) + g_offTarget, &point, sizeof(point));
    return engine::FinishDeferredSpawn(zap, from, FRotator{}) ? zap : nullptr;
}

}  // namespace ue_wrap::wisp_zap
