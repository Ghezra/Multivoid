// coop/props/prop_rest_park.cpp -- see coop/props/prop_rest_park.h.

#include "coop/props/prop_rest_park.h"

#include "coop/props/named_child.h"
#include "coop/props/coast_grab.h"   // IsNailEnd
#include "coop/props/copy_lock.h"
#include "coop/props/phys_cost.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/net/session.h"
#include "coop/player/local_streams.h"
#include "coop/player/players_registry.h"
#include "coop/props/prop_drive_stream.h"
#include "coop/props/prop_park.h"
#include "coop/props/prop_rest_sync.h"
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
#include <unordered_set>
#include <vector>

namespace coop::prop_rest_park {
namespace {

namespace E = ue_wrap::engine;
namespace PR = ue_wrap::prop;
namespace R = ue_wrap::reflection;
using ue_wrap::FRotator;
using ue_wrap::FVector;

constexpr uint64_t kAwayMs = 1500;         // a yielded copy looked away from this long is parked again (coast_grab's)
// The guard checks this many parked copies a frame, round robin over an order rebuilt every kGuardOrderMs: about 2,000
// in 4 s at 60 fps (it only catches a copy the game woke), spread so no frame pays for a burst (a sweep of 256 engine reads cost up to
// 1.2 ms in one frame, and copying 2,000 keys for it each time cost more).
constexpr size_t kGuardPerFrame = 8;
constexpr uint64_t kGuardOrderMs = 2000;

struct Entry {
    ue_wrap::CachedObjRef ref;
    FVector loc{};
    FRotator rot{};
    bool yielded = false;
    bool locked = false;     // held by its lock (copy_lock), its physics on; else parked, its simulation off
    uint64_t lookedAt = 0;   // when this player last looked at the yielded copy
};
std::unordered_map<void*, Entry> g_parked;
bool g_client = false;
uint64_t g_nextGuard = 0;   // when the guard's order is rebuilt
size_t g_cursor = 0;
std::vector<void*> g_order;          // the guard's round-robin order of parked copies
std::unordered_set<void*> g_yielded; // the copies given to this player's look: the look pass walks these alone
unsigned g_yields = 0, g_reparks = 0, g_stackFreed = 0, g_touchFreed = 0, g_pullFreed = 0;
ue_wrap::FVector g_bodyAt{};   // this player's body on the last tick
// The prop this player last held, and where it was on the last tick: one that still moves after the let-go knocks copies too.
void* g_lastMover = nullptr;
ue_wrap::FVector g_lastMoverAt{};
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

// Holds `actor` where it stands: by its lock, asleep, when it can take one, else parked. True for the lock. The physics is on
// before the lock (a copy a stream or a birth left without gets it), its speed gone, so nothing is left to move it.
bool HoldBody(void* actor) {
    void* const mesh = PR::GetStaticMesh(actor);
    if (mesh && coop::copy_lock::On() && !StaysOff(actor) && !coop::coast_grab::IsNailEnd(actor)) {
        if (!E::IsComponentSimulatingPhysics(mesh)) {
            coop::copy_lock::ReleaseProp(actor);   // by its own word, ahead of the unpark's: no loss is told back here
            coop::prop_park::Unpark(actor, mesh, /*rootSimulates=*/true);
        }
        if (E::IsComponentSimulatingPhysics(mesh)) {
            E::SetComponentLinearVelocity(mesh, 0.f, 0.f, 0.f);
            E::SetComponentAngularVelocity(mesh, 0.f, 0.f, 0.f);
        }
        if (coop::copy_lock::HoldProp(actor, mesh)) {
            E::PutComponentToSleep(mesh);
            return true;
        }
    }
    coop::copy_lock::ReleaseProp(actor);
    coop::prop_park::Park(actor, mesh);
    return false;
}

// A parked copy's physics back, at rest: no speed left over from the moves that placed it while parked, which the body would
// otherwise carry into its first contact as an impact (a basket broke on the grab that unparked it).
void GiveBody(void* actor) {
    coop::copy_lock::ReleaseProp(actor);
    void* const mesh = PR::GetStaticMesh(actor);
    coop::prop_park::Unpark(actor, mesh, !StaysOff(actor));
    if (mesh && E::IsComponentSimulatingPhysics(mesh)) {
        E::SetComponentLinearVelocity(mesh, 0.f, 0.f, 0.f);
        E::SetComponentAngularVelocity(mesh, 0.f, 0.f, 0.f);
    }
}

// Back at the host's pose, parked: after a look that ended without a grab, and for the guard.
void Repark(void* actor, Entry& e) {
    E::SetActorLocation(actor, e.loc);
    E::SetActorRotation(actor, e.rot);
    e.locked = HoldBody(actor);
    e.yielded = false;
}

// The lock of a resting copy went by another lane's word, or a row or a hand has the copy now: it is held at rest here no
// longer. One left free is asked of the host once it is still (prop_rest_sync), whose answer holds it again.
void OnLockLost(void* actor, bool owned) {
    g_parked.erase(actor);
    g_yielded.erase(actor);
    if (!owned && !coop::prop_drive_stream::IsParked(actor)) coop::prop_rest_sync::NoteLocalMove(actor);
}

// What this player's hand holds is its own from the first frame, whichever way the game took it.
void FreeInHand() {
    void* const me = coop::players::Registry::Get().Local();
    E::MainPlayerGrabState grab{};
    void* const grabbed = me && E::ReadMainPlayerGrabState(me, grab) ? grab.grabbingActor : nullptr;
    for (void* const held : {grabbed, coop::local_streams::LastHeldActor()}) {
        const auto it = held ? g_parked.find(held) : g_parked.end();
        if (it == g_parked.end() || !it->second.locked || it->second.yielded) continue;
        coop::copy_lock::ReleaseProp(held);
        g_parked.erase(it);
    }
}

void Guard(uint64_t now) {
    if (g_parked.empty()) return;
    if (now >= g_nextGuard || g_order.empty()) {
        g_nextGuard = now + kGuardOrderMs;
        g_order.clear();
        g_order.reserve(g_parked.size());
        for (const auto& [k, e] : g_parked)
            if (!e.locked) g_order.push_back(k);   // a locked copy simulates by design; copy_lock tells its end
        if (g_cursor >= g_order.size()) g_cursor = 0;
    }
    for (size_t i = 0; i < kGuardPerFrame && !g_order.empty(); ++i) {
        void* const k = g_order[g_cursor];
        g_cursor = (g_cursor + 1) % g_order.size();
        const auto found = g_parked.find(k);
        if (found == g_parked.end()) continue;   // gone since the order was built
        Entry& e = found->second;
        void* const actor = e.ref.Get();
        if (!actor || actor != k) { g_parked.erase(found); g_yielded.erase(k); continue; }
        if (e.yielded || e.locked) continue;
        // The one read most copies stop at (a parked copy does not simulate) comes first; the dearer tests after it.
        void* const mesh = PR::GetStaticMesh(actor);
        if (!mesh || !E::IsComponentSimulatingPhysics(mesh)) continue;
        if (OwnMotion(actor) || coop::prop_drive_stream::IsParked(actor) || StaysOff(actor)) continue;
        Repark(actor, e);
        ++g_reparks;
        const unsigned n = ++g_reparkByClass[R::ClassNameOf(actor)];
        if (n == 1)
            UE_LOGI("prop_rest_park: a parked '%ls' was simulating again here -- parked at the host's pose (#%u)",
                    R::ClassNameOf(actor).c_str(), g_reparks);
    }
}

void TickYielded(uint64_t now) {
    if (g_yielded.empty()) return;
    void* const me = coop::players::Registry::Get().Local();
    void* const at = me ? E::ReadMainPlayerLookAtActor(me) : nullptr;
    for (auto y = g_yielded.begin(); y != g_yielded.end();) {
        const auto it = g_parked.find(*y);
        if (it == g_parked.end() || !it->second.yielded) { y = g_yielded.erase(y); continue; }
        Entry& e = it->second;
        void* const actor = e.ref.Get();
        if (!actor || actor != it->first) { g_parked.erase(it); y = g_yielded.erase(y); continue; }
        if (OwnMotion(actor)) { g_parked.erase(it); y = g_yielded.erase(y); continue; }   // taken: the hand owns it now
        if (at == actor) e.lookedAt = now;
        else if (now - e.lookedAt >= kAwayMs) {
            Repark(actor, e);
            y = g_yielded.erase(y);
            continue;
        }
        ++y;
    }
}

}  // namespace

bool On() { return g_client && Flag(); }
bool FlagSet() { return Flag(); }

void ParkAtRest(void* actor) {
    if (!On() || !actor || !R::IsLive(actor) || !PR::IsDescendantOfProp(actor) || OwnMotion(actor)) return;
    if (coop::named_child::IsNamedKey(PR::GetInteractableKeyString(actor))) {   // a part of the base computer keeps its body
        coop::copy_lock::HoldAtRest(actor);
        return;
    }
    Entry& e = g_parked[actor];
    e.ref.Set(actor);
    E::TryGetActorLocation(actor, e.loc);
    E::TryGetActorRotation(actor, e.rot);
    e.yielded = false;
    e.locked = HoldBody(actor);
}

bool IsParked(void* actor) {
    const auto it = g_parked.find(actor);
    return it != g_parked.end() && !it->second.yielded && it->second.ref.Get() == actor;
}

bool IsLocked(void* actor) {
    const auto it = g_parked.find(actor);
    return it != g_parked.end() && it->second.locked && !it->second.yielded && it->second.ref.Get() == actor;
}

bool YieldToLook(void* actor) {
    const auto it = g_parked.find(actor);
    if (!On() || it == g_parked.end() || it->second.yielded || it->second.ref.Get() != actor) return false;
    GiveBody(actor);
    if (void* mesh = PR::GetStaticMesh(actor); mesh && E::IsComponentSimulatingPhysics(mesh)) E::PutComponentToSleep(mesh);
    it->second.yielded = true;
    g_yielded.insert(actor);
    it->second.lookedAt = ::GetTickCount64();
    ++g_yields;
    return true;
}

void Forget(void* actor) {
    coop::copy_lock::ReleaseProp(actor);
    g_parked.erase(actor);
}

namespace {

// Gives physics to every parked copy `mover`'s bounds come within kTouchCm of, and to what rests on or in each. For this
// player's own body (`body`), not what it stands on: a copy whose top is at or under the body's feet.
void FreeTouching(void* mover, bool body = false) {
    constexpr float kTouchCm = 4.f;
    constexpr float kNearCm = 200.f;   // the coarse cut on a copy's stored pose, before its bounds are read
    ue_wrap::FVector mo{}, mx{};
    if (!mover || !R::IsLive(mover) || !E::GetActorBounds(mover, true, mo, mx)) return;
    const float reach = std::sqrt(mx.X * mx.X + mx.Y * mx.Y + mx.Z * mx.Z) + kNearCm;
    const float feet = mo.Z - mx.Z;
    std::vector<void*> hit;
    for (auto it = g_parked.begin(); it != g_parked.end();) {
        Entry& e = it->second;
        const float dx = e.loc.X - mo.X, dy = e.loc.Y - mo.Y, dz = e.loc.Z - mo.Z;
        void* const other = e.ref.Get();
        ue_wrap::FVector oo{}, ox{};
        if (e.yielded || dx * dx + dy * dy + dz * dz > reach * reach || !other || other != it->first || other == mover ||
            !E::GetActorBounds(other, true, oo, ox) || std::fabs(oo.X - mo.X) > ox.X + mx.X + kTouchCm ||
            std::fabs(oo.Y - mo.Y) > ox.Y + mx.Y + kTouchCm || std::fabs(oo.Z - mo.Z) > ox.Z + mx.Z + kTouchCm ||
            (body && oo.Z + ox.Z <= feet + 6.f)) {
            ++it;
            continue;
        }
        GiveBody(other);
        it = g_parked.erase(it);
        coop::prop_rest_sync::NoteLocalMove(other);   // held again at the host's rest once it is still
        hit.push_back(other);
        if (++g_touchFreed <= 3 || (g_touchFreed % 50) == 0)
            UE_LOGI("prop_rest_park: a parked '%ls' touched by %s -- given its physics (#%u)", R::ClassNameOf(other).c_str(),
                    body ? "this player's body" : "what this player's hand moves", g_touchFreed);
    }
    for (void* o : hit) FreeStackOn(o);
}

void TickTouch() {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    // This player's body, while it moves: what it walks into gets its physics, so the body pushes it here as the game does and
    // body_push's claim streams the push to the host (a parked copy would stand as a wall, and the host's puppet never
    // reaches its own copy to push it).
    ue_wrap::FVector bodyAt{};
    if (E::TryGetActorLocation(me, bodyAt)) {
        const float bx = bodyAt.X - g_bodyAt.X, by = bodyAt.Y - g_bodyAt.Y;
        g_bodyAt = bodyAt;
        if (bx * bx + by * by >= 0.25f) FreeTouching(me, /*body=*/true);
    }
    E::MainPlayerGrabState grab{};
    void* const grabbed = E::ReadMainPlayerGrabState(me, grab) ? grab.grabbingActor : nullptr;
    if (grabbed) FreeTouching(grabbed);
    // The prop last held, while it still moves (a drop or a throw in flight): a move of a cm or more since the last tick.
    void* const last = coop::local_streams::LastHeldActor();
    if (last != g_lastMover) {
        g_lastMover = last;
        if (last) E::TryGetActorLocation(last, g_lastMoverAt);
        return;
    }
    if (!last || last == grabbed || !R::IsLive(last)) return;
    ue_wrap::FVector at{};
    if (!E::TryGetActorLocation(last, at)) return;
    const float dx = at.X - g_lastMoverAt.X, dy = at.Y - g_lastMoverAt.Y, dz = at.Z - g_lastMoverAt.Z;
    g_lastMoverAt = at;
    if (dx * dx + dy * dy + dz * dz >= 1.f) FreeTouching(last);
}

}  // namespace

void FreeStackOn(void* actor) {
    if (!On() || !actor) return;
    // At the grab, every parked copy within kTouchCm of what the hand takes gets its physics, but what it stands on (a copy
    // whose top is at or under its bottom): an item lying in a basket is as much in the way as one on its rim. Then, up to
    // 8 deep, what rests on or in each freed copy: footprints overlapping, its bottom between the freed one's bottom and a
    // few cm above its top.
    constexpr float kTouchCm = 4.f;
    constexpr float kSlackCm = 6.f;
    constexpr int kMaxDepth = 8;
    constexpr size_t kMaxFreed = 32;
    std::vector<void*> frontier{actor};
    size_t freed = 0;
    for (int depth = 0; depth < kMaxDepth && !frontier.empty() && freed < kMaxFreed; ++depth) {
        std::vector<void*> next;
        for (void* under : frontier) {
            ue_wrap::FVector uo{}, ux{};
            if (!E::GetActorBounds(under, true, uo, ux)) continue;
            const float top = uo.Z + ux.Z, bottom = uo.Z - ux.Z;
            const float reach2 = (ux.X + ux.Y + ux.Z + 200.f) * (ux.X + ux.Y + ux.Z + 200.f);
            for (auto it = g_parked.begin(); it != g_parked.end() && freed < kMaxFreed;) {
                Entry& e = it->second;
                const float dx = e.loc.X - uo.X, dy = e.loc.Y - uo.Y, dz = e.loc.Z - uo.Z;
                void* const other = e.ref.Get();
                ue_wrap::FVector oo{}, ox{};
                if (e.yielded || dx * dx + dy * dy + dz * dz > reach2 || !other || other != it->first || other == under ||
                    !E::GetActorBounds(other, true, oo, ox)) {
                    ++it;
                    continue;
                }
                const float oBottom = oo.Z - ox.Z, oTop = oo.Z + ox.Z;
                const bool touching = std::fabs(oo.X - uo.X) <= ox.X + ux.X + kTouchCm &&
                                  std::fabs(oo.Y - uo.Y) <= ox.Y + ux.Y + kTouchCm &&
                                  std::fabs(oo.Z - uo.Z) <= ox.Z + ux.Z + kTouchCm;
                const bool overlaps = std::fabs(oo.X - uo.X) <= ox.X + ux.X && std::fabs(oo.Y - uo.Y) <= ox.Y + ux.Y;
                const bool takes = depth == 0 ? touching && oTop > bottom + kSlackCm
                                              : overlaps && oBottom >= bottom - kSlackCm && oBottom <= top + kSlackCm;
                if (!takes) {
                    ++it;
                    continue;
                }
                GiveBody(other);
                it = g_parked.erase(it);
                coop::prop_rest_sync::NoteLocalMove(other);
                next.push_back(other);
                ++freed;
                if (++g_stackFreed <= 3 || (g_stackFreed % 50) == 0)
                    UE_LOGI("prop_rest_park: a parked '%ls' touches or rests on what this player's hand takes -- given its physics (#%u)",
                            R::ClassNameOf(other).c_str(), g_stackFreed);
            }
        }
        frontier.swap(next);
    }
}

void FreePulled(const FVector& at, float radius, const FVector* aim, float aimCm) {
    if (!On()) return;
    std::vector<void*> freed;
    for (auto it = g_parked.begin(); it != g_parked.end();) {
        Entry& e = it->second;
        const FVector d{e.loc.X - at.X, e.loc.Y - at.Y, e.loc.Z - at.Z};
        const float d2 = d.X * d.X + d.Y * d.Y + d.Z * d.Z;
        const float along = aim ? d.X * aim->X + d.Y * aim->Y + d.Z * aim->Z : 0.f;
        void* const actor = e.ref.Get();
        if (e.yielded || d2 > radius * radius || (aim && (along <= 0.f || d2 - along * along > aimCm * aimCm)) || !actor ||
            actor != it->first || StaysOff(actor)) {
            ++it;
            continue;
        }
        GiveBody(actor);
        it = g_parked.erase(it);
        coop::prop_rest_sync::NoteLocalMove(actor);   // held again at the host's rest once it is still
        freed.push_back(actor);
        if (++g_pullFreed <= 3 || (g_pullFreed % 50) == 0)
            UE_LOGI("prop_rest_park: a parked '%ls' in a vacuum's pull -- given its physics (#%u)", R::ClassNameOf(actor).c_str(),
                    g_pullFreed);
    }
    for (void* a : freed) FreeStackOn(a);
}

void Tick(coop::net::Session& session) {
    coop::phys_cost::Tick();
    g_client = session.running() && session.connected() && session.role() == coop::net::Role::Client;
    if (!On()) return;
    coop::copy_lock::SetPropLost(&OnLockLost);
    FreeInHand();
    const uint64_t now = ::GetTickCount64();
    {
        coop::phys_cost::Scope cost(coop::phys_cost::Pass::Look);
        TickYielded(now);
    }
    {
        coop::phys_cost::Scope cost(coop::phys_cost::Pass::Touch);
        TickTouch();
    }
    coop::phys_cost::Scope cost(coop::phys_cost::Pass::Guard);
    Guard(now);
}

void OnDisconnect() {
    for (auto& [k, e] : g_parked) {
        void* const actor = e.ref.Get();
        if (actor && actor == k && !e.yielded && !e.locked) coop::prop_park::Unpark(actor, PR::GetStaticMesh(actor), !StaysOff(actor));
    }
    if (!g_parked.empty() || g_reparks)
        UE_LOGI("prop_rest_park: session end -- %zu copies parked at rest, %u given to the look or grab, %u re-parked by the guard",
                g_parked.size(), g_yields, g_reparks);
    for (const auto& [cls, n] : g_reparkByClass)
        UE_LOGI("prop_rest_park:   re-parked %u time(s): '%ls'", n, cls.c_str());
    if (g_stackFreed || g_touchFreed)
        UE_LOGI("prop_rest_park:   given physics under this player's hand: %u resting on or in what it took, %u by touch",
                g_stackFreed, g_touchFreed);
    g_parked.clear();
    g_reparkByClass.clear();
    g_lastMover = nullptr;
    g_client = false;
    g_nextGuard = 0;
    g_cursor = 0;
    g_order.clear();
    g_yielded.clear();
    g_yields = g_reparks = 0;
}

Stats StatsNow() {
    Stats s;
    for (const auto& [k, e] : g_parked)
        if (!e.yielded) {
            ++s.parked;
            s.locked += e.locked ? 1 : 0;
        }
    s.yields = g_yields;
    s.reparks = g_reparks;
    return s;
}

}  // namespace coop::prop_rest_park
