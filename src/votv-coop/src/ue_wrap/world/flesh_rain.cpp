// ue_wrap/world/flesh_rain.cpp -- see ue_wrap/world/flesh_rain.h.

#include "ue_wrap/world/flesh_rain.h"

#include "ue_wrap/core/asset_load.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/types.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_pawn.h"

#include <cstdint>
#include <cstring>

namespace ue_wrap::flesh_rain {
namespace {

constexpr const wchar_t* kClass = L"event_fleshRain_C";
constexpr const wchar_t* kPath = L"/Game/objects/event_fleshRain.event_fleshRain_C";

}  // namespace

void* Begin() {
    void* cls = object_index::ClassByName(kClass);
    if (!cls) cls = asset_load::LoadObjectByPath(kPath);
    if (!cls) return nullptr;
    return engine::BeginDeferredSpawn(cls, FVector{}, FRotator{}, /*collision=*/0);
}

bool Finish(void* rain, bool clumps) {
    if (!rain) return false;
    if (!clumps) {
        static reflection::InstanceOffset s_i{L"i"};
        const int32_t off = s_i.Of(rain);
        if (off < 0) {
            engine::DestroyActor(rain);  // never begun: a rain whose counter could not be emptied would drop its clumps
            return false;
        }
        const int32_t zero = 0;
        std::memcpy(static_cast<uint8_t*>(rain) + off, &zero, sizeof(zero));
    }
    return engine::FinishDeferredSpawn(rain, FVector{}, FRotator{});
}

}  // namespace ue_wrap::flesh_rain
