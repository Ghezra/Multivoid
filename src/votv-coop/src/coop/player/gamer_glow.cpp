// coop/player/gamer_glow.cpp -- see coop/player/gamer_glow.h.

#include "coop/player/gamer_glow.h"

#include "ue_wrap/actors/whiteboard.h"
#include "ue_wrap/core/asset_load.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/world_identity.h"

#include <cmath>

namespace coop::gamer_glow {
namespace E = ue_wrap::engine;
namespace Canvas = ue_wrap::whiteboard_draw;
using Clock = std::chrono::steady_clock;

ue_wrap::FLinearColor ColorAt(std::chrono::steady_clock::time_point now) {
    // The Gamer graph sweeps HSV once per second with saturation 1 and value 2.
    const double seconds = std::chrono::duration<double>(now.time_since_epoch()).count();
    const double h = std::fmod(seconds * 6.0, 6.0);
    const float x = static_cast<float>(2.0 * (1.0 - std::fabs(std::fmod(h, 2.0) - 1.0)));
    switch (static_cast<int>(h)) {
    case 0: return {2, x, 0};
    case 1: return {x, 2, 0};
    case 2: return {0, 2, x};
    case 3: return {0, x, 2};
    case 4: return {x, 0, 2};
    default: return {2, 0, x};
    }
}

// The body shader samples ag independently of color. Share one tinted copy of the
// two luminous regions across all Gamer meshes. The last layer releases the mask.
struct GlowMask {
    ue_wrap::CachedObjRef texture;
    ue_wrap::GcPin pin;
};

struct Glow {
    static constexpr int32_t kSize = 256;
    ue_wrap::CachedObjRef target;
    std::shared_ptr<GlowMask> mask;
    Clock::time_point next{};
    ue_wrap::FLinearColor color{};
    bool failed = false;

    bool Draw(void* context, Clock::time_point now) {
        if (failed) return false;
        if (!target.Alive() || !mask->texture.Alive()) {
            failed = true;
            return false;
        }
        if (now < next) return true;
        const auto hue = ColorAt(now);
        const float rgba[] = {hue.R, hue.G, hue.B, 1.f};
        if (!Canvas::DrawTintedTexture(context, target.Get(), mask->texture.Get(), kSize, kSize, rgba)) {
            failed = true;
            return false;
        }
        color = hue;
        constexpr auto period = std::chrono::microseconds(33333);
        if (next + period <= now) next = now;
        next += period;
        return true;
    }
};

static std::shared_ptr<Glow> AcquireGlow(void* context) {
    static std::weak_ptr<Glow> shared;
    static std::weak_ptr<GlowMask> sharedMask;
    auto glow = shared.lock();
    if (glow && !glow->failed && glow->target.Alive() && glow->mask->texture.Alive()) return glow;
    auto mask = sharedMask.lock();
    if (!mask || !mask->texture.Alive()) {
        auto* texture = ue_wrap::asset_load::LoadObjectByPath(
            L"/Game/meshes/kerfurAnthro/tex_kerfurOmega256_glow1.tex_kerfurOmega256_glow1");
        mask = std::make_shared<GlowMask>();
        if (!texture || !mask->pin.Pin(texture)) return {};
        mask->texture.Set(texture);
        sharedMask = mask;
    }
    glow = std::make_shared<Glow>();
    glow->mask = mask;
    // Each body MID holds its target through ag, including while the flash pins the MID.
    void* world = ue_wrap::world_identity::WorldOf(context);
    glow->target.Set(Canvas::CreateTarget(world, Glow::kSize, Glow::kSize));
    if (!glow->target.Alive() || !glow->Draw(context, Clock::now())) return {};
    shared = glow;
    return glow;
}

bool Layer::Start(void* visible, void* body) {
    void* source = ue_wrap::asset_load::LoadObjectByPath(
        L"/Game/meshes/kerfurAnthro/inst_kerfurOmega_sk_col.inst_kerfurOmega_sk_col");
    if (!source || !visible || !body) return false;
    glow = AcquireGlow(visible);
    if (!glow) return false;
    void* material = E::CreateDynamicMaterialInstance(visible, 0, source);
    if (!material || !E::SetTextureParameterValue(material, L"ag", glow->target.Get()) ||
        !E::SetComponentMaterial(body, 0, material) ||
        !E::SetMaterialColor(material, glow->color)) return false;
    mid.Set(material);
    return true;
}

bool Layer::Paint(void* actor, Clock::time_point now) {
    if (!glow || !glow->Draw(actor, now)) return false;
    for (auto* ref : {&mid, &faceMid}) {
        void* material = ref->Get();
        if (ref->Raw() && (!material || !E::SetMaterialColor(material, glow->color))) return false;
    }
    return true;
}

}  // namespace coop::gamer_glow
