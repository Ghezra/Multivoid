#pragma once

#include "coop/player/skin_registry.h"
#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/core/types.h"

#include <chrono>
#include <memory>

namespace coop::skin_outfit {

bool DrillDisables(const char* action);
enum class RepairFault { None, Send, Dress, Draw };
void SetRepairFault(RepairFault fault, void* actor = nullptr);
bool TakeRepairFault(RepairFault fault, void* actor = nullptr);

ue_wrap::FLinearColor GamerColor(std::chrono::steady_clock::time_point now);

struct GamerGlow;

struct Layer {
    ue_wrap::CachedObjRef dress;
    ue_wrap::CachedObjRef mid;
    ue_wrap::CachedObjRef faceMid;
    std::shared_ptr<GamerGlow> glow;
    bool SetDress(void* actor, void* parent, skins::Outfit choice);
    bool StartGamer(void* visible, void* body);
    bool captureOnly = false;
    void ReleaseCapture();
    bool PaintCapture(void* actor, double phase);
    bool Paint(void* actor, std::chrono::steady_clock::time_point now);
};

}  // namespace coop::skin_outfit
