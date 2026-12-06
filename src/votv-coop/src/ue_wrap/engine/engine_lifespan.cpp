// ue_wrap/engine/engine_lifespan.cpp -- TryGetActorLifeSpan (see ue_wrap/engine/engine.h): an actor's own lifespan, the
// seconds AActor::GetLifeSpan says are left before the engine ends it (0: it lives on). Ghezra/Multivoid's, beside
// upstream's engine.cpp. Game thread.

#include "ue_wrap/engine/engine.h"

#include "ue_wrap/core/call.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/sdk_profile_names.h"

namespace ue_wrap::engine {

bool TryGetActorLifeSpan(void* actor, float& seconds) {
    namespace R = ue_wrap::reflection;
    namespace P = ue_wrap::profile;
    static void* s_fn = nullptr;
    if (!s_fn) {
        void* const actorClass = R::FindClass(P::name::ActorClassName);
        s_fn = actorClass ? R::FindFunction(actorClass, P::name::GetLifeSpanFn) : nullptr;
    }
    if (!actor || !s_fn) return false;
    ParamFrame f(s_fn);
    return Call(actor, f) && f.GetRaw(L"ReturnValue", &seconds, sizeof(seconds));
}

}  // namespace ue_wrap::engine
