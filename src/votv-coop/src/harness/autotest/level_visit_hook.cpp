// harness/autotest/level_visit_hook.cpp -- see level_visit_hook.h. TEST-ONLY.

#include "level_visit_hook.h"   // co-located private header
#include "disc_drills.h"         // OnGameThread

#include "coop/config/config.h"
#include "ue_wrap/core/class_resolve.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/engine/engine.h"

#include <string>

namespace harness::autotest {

void LevelVisitSpawnHook(void* me, const char* who) {
    const std::string v = coop::config::ReadEnv("VOTVCOOP_LEVEL_VISIT_HOOK");
    if (v.empty()) return;
    const std::wstring cls(v.begin(), v.end());
    disc_drill::OnGameThread([&cls, me, who] {
        namespace E = ue_wrap::engine;
        void* const c = ue_wrap::class_resolve::ResolveClass(cls.c_str(), ue_wrap::class_resolve::AnyFamily(),
                                                           ue_wrap::class_resolve::Load::Immediate).cls;
        ue_wrap::FVector at{};
        void* const hook = c && E::TryGetActorLocation(me, at) ? E::SpawnActor(c, {at.X + 60.f, at.Y, at.Z}) : nullptr;
        UE_LOGI("level-visit: %hs spawned a %ls in the map at (%.0f,%.0f,%.0f): %p", who, cls.c_str(), at.X, at.Y, at.Z,
                hook);
    });
}

}  // namespace harness::autotest
