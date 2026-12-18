// coop/player/level_visit_maps.cpp -- see coop/player/level_visit_maps.h.

#include "coop/player/level_visit_maps.h"

#include "ue_wrap/core/call.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/world/active_events.h"
#include "ue_wrap/world/world_instances.h"
#include "ue_wrap/world/world_singleton.h"

#include <cwchar>
#include <vector>

namespace coop::level_visit_maps {
namespace {

namespace R  = ue_wrap::reflection;
namespace E  = ue_wrap::engine;
namespace OI = ue_wrap::object_index;

constexpr Spec kMaps[] = {
    {L"sl_backroomsObsolete", Kind::Clip, nullptr, 0},
    {L"untitled_untitled", Kind::Clip, nullptr, 0},
    {L"untitled_219", Kind::Clip, L"$TPzHL8tj^f@6DJ!JmqkMmhHQUPG*5rTfxWR", 0},
    {L"sl_place", Kind::Dimension, nullptr, 0},       // prop_shake_C, wellTp_C
    {L"sl_woid", Kind::Dimension, nullptr, 0},        // insomniac_C
    {L"sl_poopDim", Kind::Dimension, nullptr, 300},   // prop_biotoilet_C; no way out
    {L"sl_goop", Kind::Dimension, nullptr, 300},      // puddle_C; no way out
    {L"sl_alexpdim", Kind::Dimension, nullptr, 0},    // skullzone_C
    {L"sl_caves", Kind::Cave, nullptr, 0},            // subAreaTransition_C's Enter
};

// The live instances of `kind` (and its subclasses when `family`) whose outer is `level`.
std::vector<void*> InLevel(const wchar_t* kind, void* level, bool family) {
    std::vector<void*> found;
    void* cls = OI::ClassByName(kind);
    struct Ctx { void* level; std::vector<void*>* out; } c{level, &found};
    auto take = [](void* ctx, void* o, int32_t) {
        auto* k = static_cast<Ctx*>(ctx);
        if (R::IsLive(o) && R::OuterOf(o) == k->level) k->out->push_back(o);
    };
    if (cls && level) {
        if (family) OI::ForEachInstanceOfKind(cls, take, &c);
        else OI::ForEachInstance(cls, take, &c);
    }
    return found;
}

uint8_t g_heightRagdollWas = 0;
bool g_heightRagdollHeld = false;

uint8_t* HeightRagdollFlag(void* me) {
    const int32_t off = me ? R::FindPropertyOffset(R::ClassOf(me), L"deactivateHeightRagdoll") : -1;
    return off >= 0 ? static_cast<uint8_t*>(me) + off : nullptr;
}

}  // namespace

const Spec* Find(const std::wstring& level) {
    for (const Spec& s : kMaps)
        if (_wcsicmp(level.c_str(), s.name) == 0) return &s;
    return nullptr;
}

void HoldCycleTick(void* level) {
    for (void* cycle : InLevel(L"daynightCycle_C", level, false)) {
        void* fn = R::FindDispatchFunctionCached(R::ClassOf(cycle), L"SetActorTickEnabled");
        ue_wrap::ParamFrame pf(fn);
        if (fn && pf.valid() && pf.Set<bool>(L"bEnabled", false)) ue_wrap::Call(cycle, pf);
    }
}

void RemoveWorldDuplicates(void* level) {
    // The ATV lane counts the family (ATV_Child_C and the car1_ cars), so the map's copy may be any of them.
    for (const wchar_t* name : {L"ATV_C", L"atvMap_C"})
        for (void* a : InLevel(name, level, true)) {
            void* destroy = R::FindDispatchFunctionCached(R::ClassOf(a), L"K2_DestroyActor");
            ue_wrap::ParamFrame d(destroy);
            if (destroy && d.valid()) ue_wrap::Call(a, d);
        }
}

bool HookInMap(float floorZ) {
    void* cls = OI::ClassByName(L"prop_hook_C");
    struct Ctx { float floorZ; bool found; } c{floorZ, false};
    if (cls)   // GetActorOfClass takes the subclasses too: the erie and half hooks
        OI::ForEachInstanceOfKind(cls, [](void* ctx, void* o, int32_t) {
            auto* k = static_cast<Ctx*>(ctx);
            ue_wrap::FVector at{};
            if (R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") && E::TryGetActorLocation(o, at) &&
                at.Z < k->floorZ)
                k->found = true;
        }, &c);
    return c.found;
}

std::vector<void*> LevelActors(void* level) {
    struct Ctx { void* level; std::vector<void*> out; } c{level, {}};
    if (!level) return {};
    OI::ForEachClass([](void* ctx, void* cls, void*) {
        if (!ue_wrap::world_instances::IsActorClass(cls)) return;
        OI::ForEachInstance(cls, [](void* ctx2, void* o, int32_t) {
            auto* k = static_cast<Ctx*>(ctx2);
            if (R::OuterOf(o) == k->level && R::IsLive(o)) k->out.push_back(o);
        }, ctx);
    }, &c);
    return c.out;
}

void ClearSubArea() {
    void* gi = ue_wrap::world_singleton::GameInstance();
    if (!gi) return;
    const int32_t sub = R::FindPropertyOffset(R::ClassOf(gi), L"subArea");
    const int32_t objs = R::FindPropertyOffset(R::ClassOf(gi), L"loadObjects");
    if (sub >= 0) *reinterpret_cast<R::FName*>(static_cast<uint8_t*>(gi) + sub) = R::FName{};
    if (objs >= 0) *(static_cast<uint8_t*>(gi) + objs) = 0;
}

void HoldFallRescue(void* me) {
    uint8_t* f = HeightRagdollFlag(me);
    if (!f) return;
    if (!g_heightRagdollHeld) g_heightRagdollWas = *f;
    g_heightRagdollHeld = true;
    *f = 1;
}

void ReleaseFallRescue(void* me) {
    if (uint8_t* f = g_heightRagdollHeld ? HeightRagdollFlag(me) : nullptr) *f = g_heightRagdollWas;
    g_heightRagdollHeld = false;
}

void EndLevelEvents(void* level) {
    ue_wrap::active_events::Senders snd{};
    if (!level || !ue_wrap::active_events::ReadSenders(snd) || snd.num <= 0) return;
    std::vector<void*> ours;
    for (int32_t i = 0; i < snd.num; ++i)
        if (snd.data[i] && R::IsLive(snd.data[i]) && R::OuterOf(snd.data[i]) == level) ours.push_back(snd.data[i]);
    void* lib = R::FindClassDefaultObject(L"lib_C");
    void* fn = lib ? R::FindFunction(R::ClassOf(lib), L"setEvent") : nullptr;
    for (void* s : ours) {
        ue_wrap::ParamFrame pf(fn);
        if (fn && pf.valid() && pf.Set<bool>(L"isEventActive", false) &&
            pf.Set<bool>(L"deactivateAmbientTrack", false) && pf.Set<void*>(L"__WorldContext", s))
            ue_wrap::Call(lib, pf);
    }
}

}  // namespace coop::level_visit_maps
