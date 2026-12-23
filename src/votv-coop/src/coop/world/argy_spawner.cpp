// coop/world/argy_spawner.cpp -- see coop/world/argy_spawner.h.

#include "coop/world/argy_spawner.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/creatures/served_player.h"
#include "coop/net/session.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"

namespace coop::argy_spawner {
namespace {

namespace N = coop::net;
namespace R = ue_wrap::reflection;
namespace SP = coop::served_player;

N::Session* g_session = nullptr;

}  // namespace

void Install(N::Session* session) { g_session = session; }

const ue_wrap::FVector& MiddleShrimp() {
    // NewBlueprint11_C's tick @26: SphereOverlapActors at (-1100, 2300, 5753), radius 50, for prop_food_shrimp_C; its
    // GetPlayerCharacter(0) is then measured from that shrimp (@33-@37, within 1000).
    static const ue_wrap::FVector kAt{-1100.f, 2300.f, 5753.f};
    return kAt;
}

// A nearest record names no slot, so it outlives the joiner that made it and goes with the spawner or the session
// (served_player's OnDisconnect): a later joiner finds it in place.
void OnPeerWorldReady(uint8_t slot) {
    if (!g_session || g_session->role() != N::Role::Host) return;
    // [dev] the argy drill's red: the spawner keeps reading the host.
    static const bool red = coop::config::ResolveEnum(::coop::config_registry::rows::argy_drill) == "red";
    if (red) {
        UE_LOGI("[ARGY] host: red arm -- the argy spawner is not recorded");
        return;
    }
    for (void* sp : ue_wrap::object_index::InstancesOf(L"NewBlueprint11_C")) {
        if (!sp || !R::IsLive(sp) || R::NameStartsWith(R::NameOf(sp), L"Default__")) continue;
        if (SP::ServedSlot(sp) == SP::kNearestSlot) continue;
        if (!SP::ServeNearest(sp, MiddleShrimp(), SP::kPlayerCharacter)) {
            UE_LOGW("[ARGY] host: the argy spawner could not be served (its seam is not ready); it reads the host");
            continue;
        }
        UE_LOGI("[ARGY] host: the argy spawner reads the player nearest its middle shrimp (slot %u's world ready)",
                static_cast<unsigned>(slot));
    }
}

}  // namespace coop::argy_spawner
