#include "coop/player/skin_outfit.h"
#include "coop/config/config.h"
#include "coop/config/config_registry.h"

#include "ue_wrap/actors/whiteboard.h"
#include "ue_wrap/core/asset_load.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/scene_capture.h"
#include "ue_wrap/engine/world_identity.h"

#include <cmath>

namespace coop::skin_outfit {
namespace E = ue_wrap::engine;
namespace Canvas = ue_wrap::whiteboard_draw;
using Clock = std::chrono::steady_clock;

namespace {
RepairFault g_fault = RepairFault::None;
ue_wrap::CachedObjRef g_faultActor;
}

void SetRepairFault(RepairFault fault, void* actor) {
    g_fault = fault;
    g_faultActor.Set(actor);
}

bool TakeRepairFault(RepairFault fault, void* actor) {
    if (g_fault != fault || (actor ? !g_faultActor.Is(actor) : g_faultActor.Raw() != nullptr)) return false;
    SetRepairFault(RepairFault::None);
    return true;
}

bool DrillDisables(const char* action) {
    static const std::string red = config::ResolveEnum(config_registry::rows::skin_drill_red);
    return red == action;
}

static ue_wrap::FLinearColor Hue(double seconds) {
    // The Gamer graph sweeps HSV once per second with saturation 1 and value 2.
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

ue_wrap::FLinearColor GamerColor(Clock::time_point now) {
    return Hue(std::chrono::duration<double>(now.time_since_epoch()).count());
}

bool Layer::SetDress(void* actor, void* parent, skins::Outfit choice) {
    if (choice == skins::Outfit::None) {
        if (void* comp = dress.Get()) {
            if (TakeRepairFault(RepairFault::Dress, actor) || !E::DestroyComponent(comp, actor)) return false;
        }
        dress.Reset();
        return true;
    }
    if (DrillDisables("maid")) return true;
    if (void* comp = dress.Get()) return E::BindSkeletalLayer(comp, parent);
    void* mesh = ue_wrap::asset_load::LoadObjectByPath(L"/Game/meshes/kerfurAnthro/sk/KerfurO_maid.KerfurO_maid");
    void* comp = E::AddSkeletalLayer(actor, parent, mesh);
    if (!comp) {
        UE_LOGE("skin_outfit: could not attach Maid to %p", parent);
        return false;
    }
    dress.Set(comp);
    return true;
}

// The body shader samples ag independently of color. Share one tinted copy of the
// two luminous regions across all Gamer meshes. The last layer releases the mask.
struct GamerGlowMask {
    ue_wrap::CachedObjRef texture;
    ue_wrap::GcPin pin;
};

struct GamerGlow {
    static constexpr int32_t kSize = 256;
    ue_wrap::CachedObjRef target;
    std::shared_ptr<GamerGlowMask> mask;
    Clock::time_point next{};
    ue_wrap::FLinearColor color{};
    bool failed = false;

    bool Draw(void* context, Clock::time_point now) {
        if (failed) return false;
        if (TakeRepairFault(RepairFault::Draw, context) || !target.Alive() || !mask->texture.Alive()) {
            failed = true;
            return false;
        }
        if (now < next) return true;
        if (!DrawHue(context, GamerColor(now))) return false;
        constexpr auto period = std::chrono::microseconds(33333);
        if (next + period <= now) next = now;
        next += period;
        return true;
    }

    bool DrawHue(void* context, const ue_wrap::FLinearColor& hue) {
        const auto tint = DrillDisables("ears") ? ue_wrap::FLinearColor{1.f, 1.f, 1.f} : hue;
        const float rgba[] = {tint.R, tint.G, tint.B, 1.f};
        if (!Canvas::DrawTintedTexture(context, target.Get(), mask->texture.Get(), kSize, kSize, rgba)) {
            failed = true;
            return false;
        }
        color = hue;
        return true;
    }
};

static std::shared_ptr<GamerGlow> AcquireGlow(void* context) {
    static std::weak_ptr<GamerGlow> shared;
    static std::weak_ptr<GamerGlowMask> sharedMask;
    auto glow = shared.lock();
    if (glow && !glow->failed && glow->target.Alive() && glow->mask->texture.Alive()) return glow;
    auto mask = sharedMask.lock();
    if (!mask || !mask->texture.Alive()) {
        auto* texture = ue_wrap::asset_load::LoadObjectByPath(
            L"/Game/meshes/kerfurAnthro/tex_kerfurOmega256_glow1.tex_kerfurOmega256_glow1");
        mask = std::make_shared<GamerGlowMask>();
        if (!texture || !mask->pin.Pin(texture)) return {};
        mask->texture.Set(texture);
        sharedMask = mask;
    }
    glow = std::make_shared<GamerGlow>();
    glow->mask = mask;
    // Each body MID holds its target through ag, including while the flash pins the MID.
    void* world = ue_wrap::world_identity::WorldOf(context);
    glow->target.Set(Canvas::CreateTarget(world, GamerGlow::kSize, GamerGlow::kSize));
    if (!glow->target.Alive() || !glow->Draw(context, Clock::now())) return {};
    shared = glow;
    return glow;
}

bool Layer::StartGamer(void* visible, void* body) {
    void* source = ue_wrap::asset_load::LoadObjectByPath(
        L"/Game/meshes/kerfurAnthro/inst_kerfurOmega_sk_col.inst_kerfurOmega_sk_col");
    if (!source || !visible || !body) return false;
    glow = AcquireGlow(visible);
    if (!glow) return false;
    void* material = E::CreateDynamicMaterialInstance(visible, 0, source);
    if (!material || !E::SetTextureParameterValue(material, L"ag", glow->target.Get()) ||
        !E::SetComponentMaterial(body, 0, material) ||
        !E::SetMaterialColor(material, DrillDisables("gamer") ? ue_wrap::FLinearColor{} : glow->color)) return false;
    mid.Set(material);
    return true;
}

void Layer::ReleaseCapture() {
    if (!captureOnly || !glow) return;
    if (glow->target.Is(glow->target.Raw())) ue_wrap::scene_capture::ReleaseTarget(glow->target.Raw());
    glow.reset();
    captureOnly = false;
}

bool Layer::PaintCapture(void* actor, double phase) {
    if (!glow || !mid.Alive() || !faceMid.Alive() || !glow->mask->texture.Alive()) return false;
    // The studio must never recolor the live players' shared glow texture.
    if (!captureOnly) {
        auto studio = std::make_shared<GamerGlow>();
        studio->mask = glow->mask;
        void* world = ue_wrap::world_identity::WorldOf(actor);
        studio->target.Set(Canvas::CreateTarget(world, GamerGlow::kSize, GamerGlow::kSize));
        glow = std::move(studio);
        captureOnly = true;
        if (!glow->target.Alive() || !E::SetTextureParameterValue(mid.Get(), L"ag", glow->target.Get())) {
            ReleaseCapture();
            return false;
        }
    }
    const auto color = Hue(phase);
    return glow->target.Alive() && glow->DrawHue(actor, color) &&
           E::SetMaterialColor(mid.Get(), color) && E::SetMaterialColor(faceMid.Get(), color);
}

bool Layer::Paint(void* actor, Clock::time_point now) {
    if (!glow || !glow->Draw(actor, now)) return false;
    for (auto* ref : {&mid, &faceMid}) {
        void* material = ref->Get();
        if (ref->Raw() && (!material || !E::SetMaterialColor(material, glow->color))) return false;
    }
    return true;
}

}  // namespace coop::skin_outfit
