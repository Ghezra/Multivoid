// ue_wrap/actors/sleep_event_actors.cpp -- see ue_wrap/actors/sleep_event_actors.h.

#include "ue_wrap/core/object_index.h"
#include "ue_wrap/actors/sleep_event_actors.h"

#include "ue_wrap/core/call.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/world/world_singleton.h"

#include <cstdint>

namespace ue_wrap::sleep_event_actors {
namespace {

namespace R = reflection;

void* FirstLive(const wchar_t* cls) {
    for (void* o : ue_wrap::object_index::InstancesOf(cls))
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) return o;
    return nullptr;
}

void* ObjectAt(void* obj, const wchar_t* prop) {
    const int32_t off = obj ? R::FindPropertyOffset(R::ClassOf(obj), prop) : -1;
    void* const v = off >= 0 ? *reinterpret_cast<void* const*>(static_cast<const char*>(obj) + off) : nullptr;
    return v && R::IsLive(v) ? v : nullptr;
}

struct FArrayRaw { void* Data; int32_t Num; int32_t Max; };

const FArrayRaw* Dreamers() {
    void* const gm = world_singleton::Gamemode();
    const int32_t off = gm ? R::FindPropertyOffset(R::ClassOf(gm), L"dreamers") : -1;
    return off >= 0 ? reinterpret_cast<const FArrayRaw*>(static_cast<const char*>(gm) + off) : nullptr;
}

}  // namespace

void* FirstBedEvent() { return FirstLive(L"bedEvent_C"); }
void* FirstTreehouseSleep() { return FirstLive(L"event_arirTreehouseSleep_C"); }

bool TreehousePillowAt(FVector& out) {
    void* const th = FirstLive(L"treehouse_C");
    void* const pillow = ObjectAt(th, L"spawnPillow4_5");
    if (!pillow || !engine::TryGetComponentLocation(pillow, out)) return false;
    out.Z += 100.f;
    return true;
}

bool MoveBed(void* bed, const FVector& at, const FRotator& rot) {
    if (!bed || !R::IsLive(bed)) return false;
    if (!engine::SetActorLocation(bed, at) || !engine::SetActorRotation(bed, rot)) return false;
    ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(bed), L"setPropProps"));
    if (!f.valid() || !f.Set<bool>(L"static", false) || !f.Set<bool>(L"frozen", false) || !f.Set<bool>(L"active", false) ||
        !f.Set<bool>(L"sleeping", false))
        return false;
    return Call(bed, f);
}

int DreamerCount() {
    const FArrayRaw* const a = Dreamers();
    if (!a || !a->Data || a->Num <= 0) return 0;
    int n = 0;
    for (int32_t i = 0; i < a->Num; ++i) {
        void* const d = static_cast<void* const*>(a->Data)[i];
        n += d && R::IsLive(d);
    }
    return n;
}

void* FirstDreamer() {
    const FArrayRaw* const a = Dreamers();
    if (!a || !a->Data) return nullptr;
    for (int32_t i = 0; i < a->Num; ++i) {
        void* const d = static_cast<void* const*>(a->Data)[i];
        if (d && R::IsLive(d)) return d;
    }
    return nullptr;
}

}  // namespace ue_wrap::sleep_event_actors
