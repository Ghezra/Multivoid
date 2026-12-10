// coop/props/prop_rest_park.cpp -- see coop/props/prop_rest_park.h.

#include "coop/props/prop_rest_park.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/net/session.h"
#include "coop/player/local_streams.h"
#include "coop/player/players_registry.h"
#include "coop/props/prop_drive_stream.h"
#include "coop/props/prop_park.h"
#include "coop/props/prop_syncer.h"
#include "ue_wrap/actors/prop.h"
#include "ue_wrap/actors/prop_flags.h"
#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_mainplayer.h"
#include "ue_wrap/engine/engine_physics.h"

#include <windows.h>

#include <cstdint>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

namespace coop::prop_rest_park {
namespace {

namespace E = ue_wrap::engine;
namespace PR = ue_wrap::prop;
namespace R = ue_wrap::reflection;
using ue_wrap::FRotator;
using ue_wrap::FVector;

constexpr uint64_t kAwayMs = 1500;         // a yielded copy looked away from this long is parked again (coast_grab's)
constexpr uint64_t kGuardEveryMs = 250;    // the guard's sweep
constexpr size_t kGuardPerSweep = 256;     // parked copies checked per sweep, round robin

struct Entry {
    ue_wrap::CachedObjRef ref;
    FVector loc{};
    FRotator rot{};
    bool yielded = false;
    uint64_t lookedAt = 0;   // when this player last looked at the yielded copy
};
std::unordered_map<void*, Entry> g_parked;
bool g_client = false;
uint64_t g_nextGuard = 0;
size_t g_cursor = 0;
unsigned g_yields = 0, g_reparks = 0;
std::map<std::wstring, unsigned> g_reparkByClass;   // what the game set simulating again, said at teardown

bool Flag() {
    static const bool v = coop::config::ResolveFlag(coop::config_registry::rows::client_park_rest);
    return v;
}

bool StaysOff(void* actor) { return PR::IsFrozen(actor) || PR::IsStatic(actor); }

// This player's own hand holds it, or this client syncs it: its motion is this peer's, so it is not parked.
bool OwnMotion(void* actor) {
    void* const me = coop::players::Registry::Get().Local();
    return actor == coop::local_streams::LastHeldActor() || (me && E::IsMainPlayerGrabbing(me, actor)) ||
           coop::prop_syncer::AuthorsActorHere(actor);
}

void ParkBody(void* actor) { coop::prop_park::Park(actor, PR::GetStaticMesh(actor)); }

// Back at the host's pose, parked: after a look that ended without a grab, and for the guard.
void Repark(void* actor, Entry& e) {
    E::SetActorLocation(actor, e.loc);
    E::SetActorRotation(actor, e.rot);
    ParkBody(actor);
    e.yielded = false;
}

void Guard(uint64_t now) {
    if (now < g_nextGuard || g_parked.empty()) return;
    g_nextGuard = now + kGuardEveryMs;
    std::vector<void*> keys;
    keys.reserve(g_parked.size());
    for (const auto& [k, e] : g_parked) keys.push_back(k);
    for (size_t i = 0; i < kGuardPerSweep && i < keys.size(); ++i) {
        void* const k = keys[(g_cursor + i) % keys.size()];
        Entry& e = g_parked[k];
        void* const actor = e.ref.Get();
        if (!actor || actor != k) { g_parked.erase(k); continue; }
        if (e.yielded || OwnMotion(actor) || coop::prop_drive_stream::IsParked(actor) || StaysOff(actor)) continue;
        void* const mesh = PR::GetStaticMesh(actor);
        if (!mesh || !E::IsComponentSimulatingPhysics(mesh)) continue;
        Repark(actor, e);
        ++g_reparks;
        const unsigned n = ++g_reparkByClass[R::ClassNameOf(actor)];
        if (n == 1)
            UE_LOGI("prop_rest_park: a parked '%ls' was simulating again here -- parked at the host's pose (#%u)",
                    R::ClassNameOf(actor).c_str(), g_reparks);
    }
    g_cursor = keys.empty() ? 0 : (g_cursor + kGuardPerSweep) % keys.size();
}

void TickYielded(uint64_t now) {
    void* const me = coop::players::Registry::Get().Local();
    void* const at = me ? E::ReadMainPlayerLookAtActor(me) : nullptr;
    for (auto it = g_parked.begin(); it != g_parked.end();) {
        Entry& e = it->second;
        void* const actor = e.ref.Get();
        if (!actor || actor != it->first) { it = g_parked.erase(it); continue; }
        if (!e.yielded) { ++it; continue; }
        if (OwnMotion(actor)) { it = g_parked.erase(it); continue; }   // taken: the hand owns it now
        if (at == actor) e.lookedAt = now;
        else if (now - e.lookedAt >= kAwayMs) Repark(actor, e);
        ++it;
    }
}

}  // namespace

bool On() { return g_client && Flag(); }
bool FlagSet() { return Flag(); }

void ParkAtRest(void* actor) {
    if (!On() || !actor || !R::IsLive(actor) || !PR::IsDescendantOfProp(actor) || OwnMotion(actor)) return;
    Entry& e = g_parked[actor];
    e.ref.Set(actor);
    E::TryGetActorLocation(actor, e.loc);
    E::TryGetActorRotation(actor, e.rot);
    e.yielded = false;
    ParkBody(actor);
}

bool IsParked(void* actor) {
    const auto it = g_parked.find(actor);
    return it != g_parked.end() && !it->second.yielded && it->second.ref.Get() == actor;
}

bool YieldToLook(void* actor) {
    const auto it = g_parked.find(actor);
    if (!On() || it == g_parked.end() || it->second.yielded || it->second.ref.Get() != actor) return false;
    coop::prop_park::Unpark(actor, PR::GetStaticMesh(actor), !StaysOff(actor));
    if (void* mesh = PR::GetStaticMesh(actor); mesh && E::IsComponentSimulatingPhysics(mesh)) E::PutComponentToSleep(mesh);
    it->second.yielded = true;
    it->second.lookedAt = ::GetTickCount64();
    ++g_yields;
    return true;
}

void Forget(void* actor) { g_parked.erase(actor); }

void Tick(coop::net::Session& session) {
    g_client = session.running() && session.connected() && session.role() == coop::net::Role::Client;
    if (!On()) return;
    const uint64_t now = ::GetTickCount64();
    TickYielded(now);
    Guard(now);
}

void OnDisconnect() {
    for (auto& [k, e] : g_parked) {
        void* const actor = e.ref.Get();
        if (actor && actor == k && !e.yielded) coop::prop_park::Unpark(actor, PR::GetStaticMesh(actor), !StaysOff(actor));
    }
    if (!g_parked.empty() || g_reparks)
        UE_LOGI("prop_rest_park: session end -- %zu copies parked at rest, %u given to the look or grab, %u re-parked by the guard",
                g_parked.size(), g_yields, g_reparks);
    for (const auto& [cls, n] : g_reparkByClass)
        UE_LOGI("prop_rest_park:   re-parked %u time(s): '%ls'", n, cls.c_str());
    g_parked.clear();
    g_reparkByClass.clear();
    g_client = false;
    g_nextGuard = 0;
    g_cursor = 0;
    g_yields = g_reparks = 0;
}

Stats StatsNow() {
    Stats s;
    for (const auto& [k, e] : g_parked)
        if (!e.yielded) ++s.parked;
    s.yields = g_yields;
    s.reparks = g_reparks;
    return s;
}

}  // namespace coop::prop_rest_park
