// ue_wrap/devices/sit_prop.cpp -- see ue_wrap/devices/sit_prop.h.

#include "ue_wrap/devices/sit_prop.h"

#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/core/object_map.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/world/world_instances.h"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace ue_wrap::sit_prop {
namespace {

namespace R = reflection;
namespace E = engine;

constexpr const wchar_t* kBoxClass = L"sitBox_C";
constexpr size_t kMaxCached = 64;   // props remembered at once; past it the table starts over

bool IsBox(void* obj) { return obj && R::IsLive(obj) && R::ClassNameOf(obj) == kBoxClass; }

// A prop's boxes, found once and kept in their order along it: the index is asked only on a prop's first use.
struct Seats {
    std::vector<CachedObjRef> boxes;
};
ObjectMap<Seats> g_seats;

// Order along the sofa: each box's place projected on the right of the first box's facing. Every peer's copy faces
// the same way, so the cushions are numbered alike everywhere, with no world-axis choice that could flip between peers.
void OrderAlong(std::vector<void*>& boxes) {
    if (boxes.size() < 2) return;
    FRotator facing{};
    if (!E::TryGetActorRotation(boxes[0], facing)) return;
    const float yaw = facing.Yaw * 0.01745329252f;
    const float rx = -std::sin(yaw), ry = std::cos(yaw);
    std::vector<std::pair<float, void*>> keyed;
    for (void* b : boxes) {
        FVector p{};
        if (!E::TryGetActorLocation(b, p)) return;
        keyed.emplace_back(p.X * rx + p.Y * ry, b);
    }
    std::sort(keyed.begin(), keyed.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (size_t i = 0; i < keyed.size(); ++i) boxes[i] = keyed[i].second;
}

const Seats* SeatsOf(void* prop) {
    if (!prop || !R::IsLive(prop)) return nullptr;
    if (const Seats* const held = g_seats.Find(prop)) {
        bool live = true;
        for (const CachedObjRef& b : held->boxes) live = live && b.Alive();
        if (live) return held;
        g_seats.Erase(prop);   // one of its boxes went: found again
    }
    if (g_seats.Size() >= kMaxCached) g_seats.Clear();
    std::vector<void*> boxes;
    static std::vector<void*> world(1024);
    const int n = world_instances::Find(kBoxClass, world.data(), static_cast<int32_t>(world.size()));
    for (int i = 0; i < n; ++i) {
        void* parent = nullptr;
        if (E::GetAttachParentActor(world[i], parent) && parent == prop) boxes.push_back(world[i]);
    }
    if (boxes.size() > static_cast<size_t>(kMaxSeats)) boxes.resize(kMaxSeats);
    OrderAlong(boxes);
    Seats s;
    for (void* b : boxes) s.boxes.emplace_back().Set(b);
    return g_seats.Emplace(prop, std::move(s)).first;
}

}  // namespace

int BoxCount(void* prop) {
    const Seats* s = SeatsOf(prop);
    return s ? static_cast<int>(s->boxes.size()) : 0;
}

void* BoxAt(void* prop, int index) {
    const Seats* s = SeatsOf(prop);
    if (!s || index < 0 || index >= static_cast<int>(s->boxes.size())) return nullptr;
    return s->boxes[static_cast<size_t>(index)].Get();
}

int BoxIndexAt(void* prop, const FVector& where) {
    const Seats* s = SeatsOf(prop);
    if (!s || s->boxes.size() < 2) return 0;
    int best = 0;
    float bestD2 = -1.f;
    for (size_t i = 0; i < s->boxes.size(); ++i) {
        FVector p{};
        if (!E::TryGetActorLocation(s->boxes[i].Raw(), p)) continue;
        const float dx = where.X - p.X, dy = where.Y - p.Y, dz = where.Z - p.Z;
        const float d2 = dx * dx + dy * dy + dz * dz;
        if (bestD2 < 0.f || d2 < bestD2) { best = static_cast<int>(i); bestD2 = d2; }
    }
    return best;
}

bool IsSitBox(void* actor) { return IsBox(actor); }

void* PropOfBox(void* box) {
    if (!IsBox(box)) return nullptr;
    void* parent = nullptr;
    return E::GetAttachParentActor(box, parent) ? parent : nullptr;
}

void Forget() { g_seats.Clear(); }

}  // namespace ue_wrap::sit_prop
