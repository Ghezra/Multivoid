// coop/creatures/wolfgang_sync.cpp -- see coop/creatures/wolfgang_sync.h.
//
// 0.9.0n. antibreatherSPawner_C's begin play loops on a 10 s delay: with a pumpkin in its sphere it runs `cencipede`,
// which mints wolfgangEggs_C (a prop) when a nest (eggyWolfgang_C) stands, else a centipedeHead_C at the spawner.
// eggyWolfgang_C's tick mints a parentWolfgang_C, a creature as centipedeHead_C is.

#include "coop/creatures/wolfgang_sync.h"

#include "coop/net/session.h"
#include "coop/world/ambient_births.h"
#include "coop/world/world_actor_sync.h"

#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/engine/engine.h"

#include <atomic>
#include <cstdint>
#include <vector>

namespace coop::wolfgang_sync {
namespace {

namespace N  = coop::net;
namespace R  = ue_wrap::reflection;
namespace E  = ue_wrap::engine;
namespace WA = coop::world_actor_sync;

std::atomic<N::Session*> g_session{nullptr};
std::vector<coop::ambient_births::Event> g_births;
int g_ended = 0;

}  // namespace

void Install(N::Session* session) {
    g_session.store(session, std::memory_order_release);
}

void Tick() {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    if (!s || !s->running()) return;
    // A nest's and a pile's birth (the save's at the hub's seed): the host enrols it, a client ends its own at once.
    const bool host = s->role() == N::Role::Host;
    g_births.clear();
    coop::ambient_births::Drain(coop::ambient_births::kWolfgang, g_births);
    for (const auto& e : g_births) {
        void* const a = e.obj;
        if (e.kind != coop::ambient_births::Kind::Birth || !R::IsLiveAt(a, e.index)) continue;
        if (host) {
            WA::HostEnroll(a);   // the save's and any the catch missed; the enrolled answer at once
        } else if (a != WA::MaterializingActor() && !WA::IsMirroredActor(a) && E::DestroyActor(a) && (++g_ended == 1 || (g_ended & (g_ended - 1)) == 0)) {
            UE_LOGI("wolfgang: this client's own %ls ended at its birth -- the host's crosses (%d so far)",
                    R::ClassNameOf(a).c_str(), g_ended);
        }
    }
}

void OnDisconnect() {
    g_births.clear();
    g_ended = 0;
    g_session.store(nullptr, std::memory_order_release);
}

}  // namespace coop::wolfgang_sync
