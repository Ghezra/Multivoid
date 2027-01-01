// coop/player/level_visit_maps.cpp -- see coop/player/level_visit_maps.h.

#include "coop/player/level_visit_maps.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/engine/engine_pawn.h"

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

bool Teleport(void* player, const ue_wrap::FVector& at) {
    void* f = player ? R::FindDispatchFunction(R::ClassOf(player), L"teleportWObackrooms", nullptr) : nullptr;
    ue_wrap::ParamFrame pf(f);
    ue_wrap::FTransform t{};
    t.TX = at.X; t.TY = at.Y; t.TZ = at.Z;
    if (f && pf.valid() && pf.Set<ue_wrap::FTransform>(L"newTransform", t) && ue_wrap::Call(player, pf)) return true;
    UE_LOGW("level_visit: teleportWObackrooms failed");
    return false;
}

// `pc` possesses `pawn` (AController::Possess): the pawn it had is let go, and the view follows the new one.
bool Possess(void* pc, void* pawn) {
    void* fn = pc && R::IsLive(pc) ? R::FindDispatchFunctionCached(R::ClassOf(pc), L"Possess") : nullptr;
    ue_wrap::ParamFrame pf(fn);
    return fn && pf.valid() && pawn && pf.Set<void*>(L"InPawn", pawn) && ue_wrap::Call(pc, pf);
}

// The map's own placed player (each map is a world of its own and carries one): where its player starts, and then
// gone, so it is not a second player in this one. It possessed this machine's controller as its level began play
// (it is placed to be the map's player), so the controller goes back to this machine's player first.
ue_wrap::FVector TakePlacedPlayer(void* me, void* level) {
    ue_wrap::FVector at{0.f, 0.f, kOriginZ};
    void* cls = OI::ClassByName(L"mainPlayer_C");
    struct Ctx { void* level; void* found; } c{level, nullptr};
    if (cls)
        OI::ForEachInstance(cls, [](void* ctx, void* o, int32_t) {
            auto* k = static_cast<Ctx*>(ctx);
            if (!k->found && R::IsLive(o) && R::OuterOf(o) == k->level) k->found = o;
        }, &c);
    if (c.found) {
        E::TryGetActorLocation(c.found, at);
        void* pc = E::GetController(c.found);
        if (pc && me && E::GetController(me) == nullptr) {
            UE_LOGI("level_visit: the map's placed player had taken the controller -- given back (ok=%d)",
                    Possess(pc, me) ? 1 : 0);
        }
        void* destroy = R::FindDispatchFunctionCached(R::ClassOf(c.found), L"K2_DestroyActor");
        ue_wrap::ParamFrame d(destroy);
        if (destroy && d.valid()) ue_wrap::Call(c.found, d);
    }
    return at;
}

// The game's own clip check, mainGamemode_C::canBackrooms(out return): mainPlayer_C's tick asks it every tick, and its
// answer gates the whole clip chain (black screen, teleport, save, then lib_C::loadLevel). It is answered no, in the out
// parameter, for this machine's own player while the host has closed the backrooms, a visit runs, or the quiet window
// after one is open (the view's jump into the map and back out would read as a clip); otherwise the game's own logic
// runs. A player that is not this machine's own (a copy, whose tick is off, or the visited map's placed player, which
// ticks and is the view target until it is taken) is always answered no: a trip is this machine's own player's alone.
// When the out parameter cannot be written the body runs and the clip is not held: said once.
bool AnswerNo(const ue_wrap::script_gate::Call& call) {
    static void* sFn = nullptr;
    static int32_t sOff = -1;
    if (call.function != sFn) {
        sFn = call.function;
        sOff = R::FindParamOffset(call.function, L"return");
    }
    uint8_t* out = sOff >= 0 ? ue_wrap::script_gate::OutParamPtr(call, sOff) : nullptr;
    if (!out) {
        static bool s_warned = false;
        if (!s_warned) {
            s_warned = true;
            UE_LOGW("level_visit: canBackrooms's result cannot be written -- the clip is NOT held (said once)");
        }
        return false;
    }
    *out = 0;
    return true;
}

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

// Every actor of the world's own level (the level the local player is in): what the object index lists with that
// outer, over the actor classes only (the walk skips every other class's instances, most of the object array).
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
