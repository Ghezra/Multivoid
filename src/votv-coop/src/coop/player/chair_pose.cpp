// coop/player/chair_pose.cpp -- see coop/player/chair_pose.h.

#include "coop/player/chair_pose.h"

#include "ue_wrap/actors/puppet.h"
#include "ue_wrap/core/object_map.h"

#include <cmath>

namespace coop::chair_pose {
namespace {
ue_wrap::ObjectMap<bool> g_posed;   // the puppets whose AnimBP holds the seat pose
}  // namespace

bool Apply(void* actor, bool seatOwned, bool seatedBit) {
    const bool chair = !seatOwned && seatedBit;
    if (seatOwned) g_posed.Erase(actor);
    else if (chair != (g_posed.Find(actor) != nullptr) && ue_wrap::puppet::SetOnAtv(actor, chair)) {
        if (chair) g_posed[actor] = true;
        else g_posed.Erase(actor);
    }
    return chair;
}

void Forget(void* actor) { g_posed.Erase(actor); }

ue_wrap::FVector BodyAt(ue_wrap::FVector at, float yawDeg) {
    constexpr float kDropCm = 145.f, kAheadCm = 80.f;
    const float yaw = yawDeg * 0.01745329252f;
    at.X += std::cos(yaw) * kAheadCm;
    at.Y += std::sin(yaw) * kAheadCm;
    at.Z -= kDropCm;
    return at;
}

}  // namespace coop::chair_pose
