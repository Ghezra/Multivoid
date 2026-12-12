// ue_wrap/actors/ground_fire.cpp -- see ue_wrap/actors/ground_fire.h.

#include "ue_wrap/actors/ground_fire.h"

#include "ue_wrap/core/log.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/engine/engine.h"

#include <cstring>

namespace ue_wrap::ground_fire {
namespace {

namespace R = reflection;

void* g_cls = nullptr;
int32_t g_offFuel = -1;
int32_t g_offExtent = -1;
bool g_failSaid = false;

bool Resolve() {
    if (g_cls) return true;
    void* const cls = object_index::ClassByName(L"fire_C");
    if (!cls) return false;
    g_offFuel = R::FindPropertyOffset(cls, L"fuel");
    g_offExtent = R::FindPropertyOffset(cls, L"boxExtent");
    if (g_offFuel < 0 || g_offExtent < 0) {
        if (!g_failSaid) {
            g_failSaid = true;
            UE_LOGE("ground_fire: fire_C's fuel (%d) or boxExtent (%d) did not resolve", g_offFuel, g_offExtent);
        }
        return false;
    }
    g_cls = cls;
    return true;
}

}  // namespace

bool IsGroundFire(void* obj) {
    if (!obj || !Resolve()) return false;
    void* const cls = R::ClassOf(obj);
    return cls && R::IsDescendantOfAny(cls, &g_cls, 1);
}

bool Read(void* fire, FVector& location, float& fuel, FVector& extent) {
    if (!IsGroundFire(fire) || !R::IsLive(fire) || !engine::TryGetActorLocation(fire, location)) return false;
    std::memcpy(&fuel, static_cast<const char*>(fire) + g_offFuel, sizeof(fuel));
    std::memcpy(&extent, static_cast<const char*>(fire) + g_offExtent, sizeof(extent));
    return true;
}

void* Spawn(const FVector& location, float fuel, const FVector& extent) {
    if (!Resolve()) return nullptr;
    void* const a = engine::BeginDeferredSpawn(g_cls, location, FRotator{});
    if (!a) return nullptr;
    std::memcpy(static_cast<char*>(a) + g_offFuel, &fuel, sizeof(fuel));
    std::memcpy(static_cast<char*>(a) + g_offExtent, &extent, sizeof(extent));
    return engine::FinishDeferredSpawn(a, location, FRotator{}) ? a : nullptr;
}

}  // namespace ue_wrap::ground_fire
