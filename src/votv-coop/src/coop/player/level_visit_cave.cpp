// coop/player/level_visit_cave.cpp -- see coop/player/level_visit_cave.h.

#include "coop/player/level_visit_cave.h"

#include "coop/player/cave_visit.h"
#include "coop/player/cave_stream.h"
#include "ue_wrap/core/asset_load.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/actors/sleep.h"
#include "ue_wrap/world/world_singleton.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/facts/function_row.h"

namespace coop::level_visit_cave {
namespace {

namespace R  = ue_wrap::reflection;
namespace E  = ue_wrap::engine;
namespace sg = ue_wrap::script_gate;

UE_FACT_FN(kRowSleeped, "level_visit_cave", L"sl_caves_C", L"sleeped", Declared);
constexpr int kTagSleeped = 0x4C564353;  // 'LVCS'

bool g_watching = false;
Sleep g_pending = Sleep::None;

// The sleep in this machine's own cave visit: the body is refused (it would destroy the visitor's pawn and load the menu
// or the world), and its outcome, read as the body reads it, is left for the visit's tick.
sg::Verdict OnSleepedPre(const sg::Call& call) {
    if (!call.object || call.object != cave_stream::Script()) return sg::Verdict::Run;
    if (cave_visit::Local() == cave_visit::Admission::In) cave_visit::Sleep(0);
    return sg::Verdict::Cancel;
}

}  // namespace

bool Install() {
    if (!g_watching && sg::IsInstalled() && sg::WatchName(kRowSleeped, kTagSleeped, &OnSleepedPre, nullptr)) {
        g_watching = true;
        UE_LOGI("level_visit_cave: watching sl_caves_C::sleeped -- a sleep in a visited cave is the visit's end");
    }
    return g_watching;
}

Sleep TakeSleep(bool leaving) {
    const Sleep s = g_pending;
    g_pending = Sleep::None;
    // The shared level did not replace the world. Finish the game's rest before moving
    // the capsule, so the sleeping controller and the dilation do not follow it home.
    if ((s != Sleep::None || (leaving && !cave_stream::Red("wake"))) && ue_wrap::sleep::IsSleeping()) {
        void* gm = ue_wrap::world_singleton::Gamemode();
        ue_wrap::ParamFrame frame(gm ? R::FindDispatchFunctionCached(R::ClassOf(gm), L"wakeup") : nullptr);
        if (!frame.valid() || !ue_wrap::Call(gm, frame)) UE_LOGW("level_visit_cave: wakeup failed");
    }
    return s;
}

bool Eaten(void* script, float z) {
    const int32_t off = script ? R::FindPropertyOffset(R::ClassOf(script), L"lvl") : -1;
    if (off < 0) {
        UE_LOGW("level_visit_cave: no sleep threshold");
        return false;
    }
    return z <= *reinterpret_cast<const float*>(static_cast<uint8_t*>(script) + off);
}

void Wake(bool eaten) { g_pending = eaten ? Sleep::Eaten : Sleep::Kicked; }

// The entrance is the visitor's own return spot, even while the host is underground.
void SpawnBehind(ue_wrap::FVector at) {
    void* cls = ue_wrap::asset_load::LoadObjectByPath(L"/Game/objects/antibreather.antibreather_C");
    void* a = cls ? E::SpawnActor(cls, at) : nullptr;
    // The NPC lanes show the host's spawn on every peer.
    if (!a || !E::SetActorLifeSpan(a, 60.f)) UE_LOGW("level_visit_cave: could not spawn or time the antibreather");
    else UE_LOGI("level_visit_cave: kicked out at %.0f %.0f %.0f, antibreather for 60 seconds", at.X, at.Y, at.Z);
}
}  // namespace coop::level_visit_cave
