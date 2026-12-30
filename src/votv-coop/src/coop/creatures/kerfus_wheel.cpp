// coop/creatures/kerfus_wheel.cpp -- see coop/creatures/kerfus_wheel.h.

#include "coop/creatures/kerfus_wheel.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/player/players_registry.h"

#include "ue_wrap/actors/kerfus.h"
#include "ue_wrap/actors/prop.h"
#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_attach.h"
#include "ue_wrap/engine/engine_component.h"
#include "ue_wrap/engine/engine_mainplayer.h"
#include "ue_wrap/engine/engine_physics.h"

#include <string>
#include <unordered_map>

namespace coop::kerfus_wheel {
namespace {

namespace E  = ue_wrap::engine;
namespace UK = ue_wrap::kerfus;

// A free wheel farther than this from its slot was left behind by a body set into place while it simulated. The brain's
// jump moves the constraint's own reference by less.
constexpr float kLeftBehindCm = 60.f;

// The wheels attached here, by Kerfus.
struct Seated {
    ue_wrap::CachedObjRef kerfus;
    ue_wrap::CachedObjRef wheel;
    ue_wrap::CachedObjRef body;
};
std::unordered_map<void*, Seated> g_seated;
unsigned g_seats = 0, g_putBack = 0;

void Free(const Seated& s) {
    void* const wheel = s.wheel.Get();
    void* const body = s.body.Get();
    if (wheel) E::DetachActorFromParent(wheel);
    if (body) E::SetComponentSimulatePhysics(body, true);
}

void* MyPlayer() { return coop::players::Registry::Get().Local(); }

}  // namespace

bool Red(const char* arm) {
    static const std::string s_arm = coop::config::ResolveEnum(coop::config_registry::rows::kerfus_wheel_red);
    return s_arm == arm;
}

void Tick(void* k) {
    static const bool s_off = Red("seat");
    void* const mesh = k ? ue_wrap::prop::GetStaticMesh(k) : nullptr;
    if (!mesh || s_off) return;
    const bool simulates = E::IsComponentSimulatingPhysics(mesh);
    const auto it = g_seated.find(k);
    const bool seated = it != g_seated.end() && it->second.kerfus.Get() == k && it->second.wheel.Alive();
    if (seated) {
        if (!simulates) return;
        Free(it->second);
        g_seated.erase(it);
        return;
    }
    UK::Wheel w;
    if (!UK::ReadWheel(k, w)) return;  // not spawned yet: the next tick asks again
    ue_wrap::FVector at{}, slot{};
    if (!E::TryGetActorLocation(w.actor, at) || !E::TryGetComponentLocation(w.slot, slot)) return;
    const float dx = at.X - slot.X, dy = at.Y - slot.Y, dz = at.Z - slot.Z;
    const float gap2 = dx * dx + dy * dy + dz * dz;
    if (simulates && gap2 <= kLeftBehindCm * kLeftBehindCm) return;
    void* const me = MyPlayer();
    if (me && E::IsMainPlayerGrabbing(me, w.actor)) return;  // this player's hand drags it
    if (simulates) {
        E::SetActorLocation(w.actor, slot);
        if (++g_putBack <= 3 || g_putBack % 100 == 0)
            UE_LOGI("kerfus_wheel: a free wheel left behind was put back on its Kerfus %p (#%u)", k, g_putBack);
        return;
    }
    E::SetComponentSimulatePhysics(w.body, false);
    const bool attached = E::AttachActorToComponentSocket(w.actor, w.slot, nullptr);
    Seated& s = g_seated[k];
    s.kerfus.Set(k);
    s.wheel.Set(w.actor);
    s.body.Set(w.body);
    if (++g_seats <= 3 || g_seats % 100 == 0)
        UE_LOGI("kerfus_wheel: the Kerfus %p's wheel is attached to its slot, its physics off (attached=%d, #%u)", k,
                attached ? 1 : 0, g_seats);
}

void WakeWith(void* actor) {
    if (g_seated.find(actor) != g_seated.end()) Tick(actor);
}

void* BodyOr(void* actor) {
    static const bool s_off = Red("hold");
    void* const body = s_off ? nullptr : UK::BodyOfWheel(actor);
    return body ? body : actor;
}

bool InHand(void* player, void* actor) {
    if (!player || !actor) return false;
    if (E::IsMainPlayerGrabbing(player, actor)) return true;
    E::MainPlayerGrabState hand{};
    return E::ReadMainPlayerGrabState(player, hand) && hand.grabbingActor && BodyOr(hand.grabbingActor) == actor;
}

bool LetGo(void* player, void* actor) {
    if (E::ReleaseMainPlayerGrabIfHolding(player, actor)) return true;
    E::MainPlayerGrabState hand{};
    if (!player || !actor || !E::ReadMainPlayerGrabState(player, hand) || !hand.grabbingActor) return false;
    return BodyOr(hand.grabbingActor) == actor && E::ReleaseMainPlayerGrabIfHolding(player, hand.grabbingActor);
}

void OnDisconnect() {
    for (const auto& entry : g_seated) Free(entry.second);
    g_seated.clear();
    g_seats = g_putBack = 0;
}

}  // namespace coop::kerfus_wheel
