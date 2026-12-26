// coop/props/copy_lock.cpp -- see coop/props/copy_lock.h.

#include "coop/props/copy_lock.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/props/named_child.h"  // IsNamedKey: a part of the base computer

#include "ue_wrap/actors/prop.h"
#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/core/hot_path_guard.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/engine/body_lock.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_attach.h"
#include "ue_wrap/engine/engine_physics.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <utility>
#include <vector>

namespace coop::copy_lock {
namespace {

namespace E  = ue_wrap::engine;
namespace PR = ue_wrap::prop;

constexpr uint64_t kSayFromLocks = 1024;   // the counts are said at each doubling of the locks made, from here on

struct Held {
    ue_wrap::CachedObjRef actor;
    ue_wrap::CachedObjRef mesh;
    E::BodyLockSaved saved;
    ue_wrap::FVector at{};       // the pose the lock was made at
    ue_wrap::FRotator turn{};
    bool atRest = false;         // held after a resting End or a snapshot, not by a row
    bool prop = false;           // at rest for prop_rest_park, not a part of the computer
};
std::vector<Held> g_held;        // the copies under a row, the parts at rest, and a client's resting props: thousands
std::unordered_map<void*, size_t> g_at;   // where each actor's record stands in it
size_t g_propCursor = 0;         // the next record of a resting prop to look at
constexpr size_t kPropsPerTick = 8;
// A resting prop pushed farther than this from its lock (a body the host moves can shove one) is let go and asked of the host.
constexpr float kPropSlipCm = 1.f, kPropSlipDeg = 5.f;
PropLost g_propLost = nullptr;

// The farthest a body stood from its lock, and the most it was turned from it.
struct Slip { float cm = 0.f, deg = 0.f; };

// The session's counts, said at its end and on the way there.
uint64_t g_locks = 0;            // every lock made, a renewal too
uint64_t g_lockNs = 0;           // the time they took
uint64_t g_worstNs = 0;
size_t   g_mostHeld = 0;
std::chrono::steady_clock::time_point g_secondFrom{};   // the second the locks are being counted in
size_t   g_inSecond = 0;
size_t   g_mostInSecond = 0;
Slip     g_rowSlip;              // of the copies under a row
Slip     g_restSlip;             // of the parts held at rest
Slip     g_propSlip;             // of the other props held at rest
uint64_t g_propSlipped = 0;      // of them, let go for it

// The developer red arm: no copy takes a lock. Resolved once.
bool Off() {
    static const bool off = coop::config::ResolveFlag(::coop::config_registry::rows::copy_lock_off);
    return off;
}

void Say(const char* when) {
    size_t atRest = 0, props = 0;
    for (const Held& h : g_held) {
        props += h.prop ? 1 : 0;
        atRest += h.atRest && !h.prop ? 1 : 0;
    }
    UE_LOGI("copy_lock: %s -- %llu locks made, mean %.1f us, worst %.1f us, most %zu held at once, most %zu in one second, "
            "worst slip under a row %.2f cm %.2f deg, at rest %.2f cm %.2f deg, %zu held at rest; props at rest %zu, worst slip "
            "%.2f cm %.2f deg, %llu let go for it", when,
            static_cast<unsigned long long>(g_locks), static_cast<double>(g_lockNs) / 1000.0 / static_cast<double>(g_locks),
            static_cast<double>(g_worstNs) / 1000.0, g_mostHeld, g_mostInSecond, static_cast<double>(g_rowSlip.cm),
            static_cast<double>(g_rowSlip.deg), static_cast<double>(g_restSlip.cm), static_cast<double>(g_restSlip.deg), atRest, props,
            static_cast<double>(g_propSlip.cm), static_cast<double>(g_propSlip.deg),
            static_cast<unsigned long long>(g_propSlipped));
}

bool Make(void* mesh) {
    const auto from = std::chrono::steady_clock::now();
    const bool ok = E::LockBody(mesh);
    const auto ns = static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - from).count());
    ++g_locks;
    g_lockNs += ns;
    g_worstNs = std::max(g_worstNs, ns);
    if (from - g_secondFrom >= std::chrono::seconds(1)) {
        g_secondFrom = from;
        g_inSecond = 0;
    }
    g_mostInSecond = std::max(g_mostInSecond, ++g_inSecond);
    if (g_locks >= kSayFromLocks && (g_locks & (g_locks - 1)) == 0) Say("so far");
    return ok;
}

// The body gets its settings back. A body that is gone is not called.
void Release(const Held& h, const char* why) {
    void* const mesh = h.mesh.Get();
    if (mesh) E::UnlockBody(mesh, h.saved);
    if (h.atRest && !h.prop) UE_LOGI("copy_lock: %p is held at rest no longer (%s)", h.actor.Raw(), why);
}

void Erase(size_t i, const char* why) {
    Release(g_held[i], why);
    g_at.erase(g_held[i].actor.Raw());
    if (i + 1 < g_held.size()) {
        g_held[i] = std::move(g_held.back());
        g_at[g_held[i].actor.Raw()] = i;
    }
    g_held.pop_back();
}

// The record of `actor`, or null. One whose actor died and whose address another took goes.
Held* Find(void* actor) {
    const auto it = g_at.find(actor);
    if (it == g_at.end()) return nullptr;
    if (g_held[it->second].actor.Is(actor)) return &g_held[it->second];
    Erase(it->second, "it is gone");
    return nullptr;
}

void Measure(const Held& h, void* actor, Slip& worst) {
    ue_wrap::FVector at{};
    ue_wrap::FRotator turn{};
    if (!E::TryGetRootPoseRaw(actor, at, turn)) return;
    worst.cm = std::max(worst.cm, std::hypot(std::hypot(at.X - h.at.X, at.Y - h.at.Y), at.Z - h.at.Z));
    worst.deg = std::max(worst.deg, E::RotatorAngleDeg(turn, h.turn));
}

// The lock where `actor` stands now, for a row or for a hold at rest.
bool Take(void* actor, void* mesh) {
    ue_wrap::FVector at{};
    ue_wrap::FRotator turn{};
    if (!actor || !mesh || !E::TryGetRootPoseRaw(actor, at, turn)) return false;
    if (Held* h = Find(actor)) {
        const bool same = at.X == h->at.X && at.Y == h->at.Y && at.Z == h->at.Z &&
                          turn.Pitch == h->turn.Pitch && turn.Yaw == h->turn.Yaw && turn.Roll == h->turn.Roll;
        h->atRest = false;
        h->at = at;
        h->turn = turn;
        return same || Make(mesh);
    }
    Held h;
    if (!E::ReadBodyLock(mesh, h.saved)) return false;
    if (!Make(mesh)) {
        E::UnlockBody(mesh, h.saved);   // the six flags were written ahead of the call that did not run
        return false;
    }
    h.actor.Set(actor);
    h.mesh.Set(mesh);
    h.at = at;
    h.turn = turn;
    g_at[actor] = g_held.size();
    g_held.push_back(std::move(h));
    g_mostHeld = std::max(g_mostHeld, g_held.size());
    return true;
}

}  // namespace

bool On() { return !Off(); }
void SetPropLost(PropLost lost) { g_propLost = lost; }

bool Holdable(void* actor, void* mesh) {
    UE_ASSERT_GAME_THREAD("copy_lock::Holdable");
    if (Off() || !actor || !mesh) return false;
    if (E::RootComponentOf(actor) != mesh || !E::IsComponentSimulatingPhysics(mesh)) return false;
    void* parent = nullptr;
    if (!E::GetAttachParentActor(actor, parent) || parent) return false;
    E::AttachedCharacter rider{};
    return E::AttachedCharactersOf(actor, &rider, 1) == 0;
}

bool Lock(void* actor, void* mesh) {
    UE_ASSERT_GAME_THREAD("copy_lock::Lock");
    Held* const h = Find(actor);
    const bool wasProp = h && h->prop;
    if (h) h->prop = false;
    const bool ok = Take(actor, mesh);
    if (wasProp && g_propLost) g_propLost(actor, /*owned=*/true);
    return ok;
}

bool HoldProp(void* actor, void* mesh) {
    UE_ASSERT_GAME_THREAD("copy_lock::HoldProp");
    if (!Holdable(actor, mesh) || !Take(actor, mesh)) return false;
    Held* const h = Find(actor);
    h->atRest = h->prop = true;
    return true;
}

void ReleaseProp(void* actor) {
    UE_ASSERT_GAME_THREAD("copy_lock::ReleaseProp");
    const Held* const h = Find(actor);
    if (h && h->prop) Erase(g_at[actor], "its rest is over");
}

void Unlock(void* actor, const char* why) {
    if (g_held.empty()) return;
    UE_ASSERT_GAME_THREAD("copy_lock::Unlock");
    const Held* const h = Find(actor);
    if (!h) return;
    const bool prop = h->prop;
    Erase(g_at[actor], why);
    if (prop && g_propLost) g_propLost(actor, /*owned=*/false);
}

void HoldAtRest(void* actor) {
    UE_ASSERT_GAME_THREAD("copy_lock::HoldAtRest");
    if (!actor || !PR::IsDescendantOfProp(actor) || !coop::named_child::IsNamedKey(PR::GetInteractableKeyString(actor)))
        return;
    void* const mesh = PR::GetStaticMesh(actor);
    if (!Holdable(actor, mesh)) {
        Unlock(actor, "it takes no lock at rest");
        return;
    }
    const Held* const before = Find(actor);
    const bool wasAtRest = before && before->atRest;
    if (!Take(actor, mesh)) return;
    Held* const h = Find(actor);
    h->atRest = true;
    if (!wasAtRest)
        UE_LOGI("copy_lock: %p '%ls' is held at rest at (%.1f,%.1f,%.1f)", actor,
                PR::GetInteractableKeyString(actor).c_str(), h->at.X, h->at.Y, h->at.Z);
}

bool HeldAtRest(void* actor) {
    UE_ASSERT_GAME_THREAD("copy_lock::HeldAtRest");
    const Held* const h = Find(actor);
    return h && h->atRest && h->actor.Get() == actor;
}

size_t HeldAtRestCount() {
    UE_ASSERT_GAME_THREAD("copy_lock::HeldAtRestCount");
    size_t n = 0;
    for (const Held& h : g_held) n += h.atRest && !h.prop && h.actor.Get() ? 1 : 0;
    return n;
}

void MeasureSlip(void* actor) {
    if (g_held.empty()) return;
    UE_ASSERT_GAME_THREAD("copy_lock::MeasureSlip");
    const Held* const h = Find(actor);
    if (h) Measure(*h, actor, g_rowSlip);
}

void Tick(bool (*inAHand)(void* actor)) {
    if (g_held.empty()) return;
    UE_ASSERT_GAME_THREAD("copy_lock::Tick");
    // The resting props, a few a tick: one gone, in a hand or pushed off its place is let go.
    for (size_t n = 0; n < kPropsPerTick && !g_held.empty(); ++n) {
        g_propCursor = (g_propCursor + 1) % g_held.size();
        const Held& h = g_held[g_propCursor];
        if (!h.prop) continue;
        void* const raw = h.actor.Raw();
        void* const actor = h.actor.Get();
        const bool taken = !actor || inAHand(actor);
        if (!taken) {
            Slip s;
            Measure(h, actor, s);
            g_propSlip.cm = std::max(g_propSlip.cm, s.cm);
            g_propSlip.deg = std::max(g_propSlip.deg, s.deg);
            if (s.cm <= kPropSlipCm && s.deg <= kPropSlipDeg) continue;
            // Said for the first 8 and at each doubling.
            if (const uint64_t n = ++g_propSlipped; n <= 8 || (n & (n - 1)) == 0)
                UE_LOGI("copy_lock: %p was pushed %.1f cm %.1f deg off its rest -- let go, the host asked (#%llu)", raw,
                        static_cast<double>(s.cm), static_cast<double>(s.deg), static_cast<unsigned long long>(n));
        }
        Erase(g_propCursor, !actor ? "it is gone" : taken ? "a hand took it" : "it was pushed off its place");
        if (g_propLost) g_propLost(raw, /*owned=*/taken);
    }
    for (size_t i = 0; i < g_held.size();) {
        const Held& h = g_held[i];
        if (h.prop) {
            ++i;
            continue;
        }
        void* const actor = h.actor.Get();
        if (!actor || inAHand(actor)) {
            Erase(i, actor ? "a hand took it" : "it is gone");
            continue;
        }
        // A copy under a row is measured by its drive, ahead of the drive's write (MeasureSlip).
        if (h.atRest) Measure(h, actor, g_restSlip);
        ++i;
    }
}

void OnDisconnect() {
    if (g_locks) Say("session end");
    for (const Held& h : g_held) Release(h, "the session ended");
    g_held.clear();
    g_at.clear();
    g_propCursor = 0;
    g_propSlipped = 0;
    g_locks = g_lockNs = g_worstNs = 0;
    g_mostHeld = g_inSecond = g_mostInSecond = 0;
    g_secondFrom = {};
    g_rowSlip = g_restSlip = g_propSlip = Slip{};
}

}  // namespace coop::copy_lock
