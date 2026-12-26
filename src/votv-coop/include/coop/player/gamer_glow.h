// coop/player/gamer_glow.h -- the Gamer kerfur's colours (kerfurOmega_col_gamer): its body, its lit parts and its face sweep
// the hue circle once a second, as the class's own graph paints them. One tinted picture is shared by every Gamer body.
// Owned by coop/player/skin_effects, a rig's layer. Game thread.

#pragma once

#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/core/types.h"

#include <chrono>
#include <memory>

namespace coop::gamer_glow {

ue_wrap::FLinearColor ColorAt(std::chrono::steady_clock::time_point now);

struct Glow;

struct Layer {
    ue_wrap::CachedObjRef mid;      // the body's material, on both of its meshes
    ue_wrap::CachedObjRef faceMid;  // the face screen's; null until the face stands
    std::shared_ptr<Glow> glow;

    // The material onto the body's two meshes. False when a call or an asset is missing.
    bool Start(void* visible, void* body);
    // This moment's colour onto both materials. False when one is gone: the body is dressed again.
    bool Paint(void* actor, std::chrono::steady_clock::time_point now);
};

}  // namespace coop::gamer_glow
