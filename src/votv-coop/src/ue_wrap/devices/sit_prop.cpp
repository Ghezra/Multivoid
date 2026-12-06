// ue_wrap/devices/sit_prop.cpp -- see ue_wrap/devices/sit_prop.h.

#include "ue_wrap/devices/sit_prop.h"

#include "ue_wrap/core/reflection.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/world/world_instances.h"

#include <algorithm>
#include <cmath>
#include <mutex>
#include <vector>

namespace ue_wrap::sit_prop {
namespace {

namespace R = reflection;
namespace E = engine;

constexpr const wchar_t* kBoxClass = L"sitBox_C";

std::mutex g_mx;
std::vector<void*> g_world;   // the world's sit boxes, reused: Find walks the object array

bool IsBox(void* obj) { return obj && R::IsLive(obj) && R::ClassNameOf(obj) == kBoxClass; }

// The boxes attached to `prop`, unsorted.
void Collect(void* prop, std::vector<void*>& out) {
    out.clear();
    if (!prop || !R::IsLive(prop)) return;
    std::lock_guard<std::mutex> lk(g_mx);
    g_world.clear();
    g_world.resize(1024);
    const int n = world_instances::Find(kBoxClass, g_world.data(), static_cast<int>(g_world.size()));
    for (int i = 0; i < n; ++i) {
        void* const box = g_world[i];
        if (!IsBox(box)) continue;
        void* parent = nullptr;
        if (E::GetAttachParentActor(box, parent) && parent == prop) out.push_back(box);
    }
}

// Order along the prop's long horizontal axis. The axis is read from the boxes themselves, in WORLD axes, never from
// the prop's yaw: a mirrored copy can differ by 180 degrees, and a yaw-relative order would then number the cushions
// the other way round on that peer -- two peers disagreeing about which seat is "seat 0".
void OrderAlong(void* prop, std::vector<void*>& boxes) {
    if (boxes.size() < 2) return;
    std::vector<FVector> at(boxes.size());
    for (size_t i = 0; i < boxes.size(); ++i)
        if (!E::TryGetActorLocation(boxes[i], at[i])) return;
    float minX = at[0].X, maxX = at[0].X, minY = at[0].Y, maxY = at[0].Y;
    for (const FVector& p : at) {
        minX = p.X < minX ? p.X : minX;
        maxX = p.X > maxX ? p.X : maxX;
        minY = p.Y < minY ? p.Y : minY;
        maxY = p.Y > maxY ? p.Y : maxY;
    }
    const bool byX = (maxX - minX) >= (maxY - minY);
    std::vector<size_t> order(boxes.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::sort(order.begin(), order.end(), [&](size_t a, size_t b) {
        return byX ? at[a].X < at[b].X : at[a].Y < at[b].Y;
    });
    std::vector<void*> sorted(boxes.size());
    for (size_t i = 0; i < order.size(); ++i) sorted[i] = boxes[order[i]];
    boxes.swap(sorted);
}

}  // namespace

int BoxCount(void* prop) {
    std::vector<void*> boxes;
    Collect(prop, boxes);
    return static_cast<int>(std::min<size_t>(boxes.size(), static_cast<size_t>(kMaxSeats)));
}

void* BoxAt(void* prop, int index) {
    std::vector<void*> boxes;
    Collect(prop, boxes);
    if (boxes.size() < 2) return index == 0 && !boxes.empty() ? boxes[0] : nullptr;
    OrderAlong(prop, boxes);
    if (index < 0 || index >= static_cast<int>(boxes.size())) return nullptr;
    return boxes[static_cast<size_t>(index)];
}

int BoxIndexAt(void* prop, const FVector& where) {
    std::vector<void*> boxes;
    Collect(prop, boxes);
    if (boxes.size() < 2) return 0;
    OrderAlong(prop, boxes);
    int best = 0;
    float bestD2 = 0.f;
    for (size_t i = 0; i < boxes.size(); ++i) {
        FVector p{};
        if (!E::TryGetActorLocation(boxes[i], p)) continue;
        const float dx = where.X - p.X, dy = where.Y - p.Y, dz = where.Z - p.Z;
        const float d2 = dx * dx + dy * dy + dz * dz;
        if (i == 0 || d2 < bestD2) { best = static_cast<int>(i); bestD2 = d2; }
    }
    return best;
}

bool IsSitBox(void* actor) { return IsBox(actor); }

void* PropOfBox(void* box) {
    if (!IsBox(box)) return nullptr;
    void* parent = nullptr;
    return E::GetAttachParentActor(box, parent) ? parent : nullptr;
}

}  // namespace ue_wrap::sit_prop
