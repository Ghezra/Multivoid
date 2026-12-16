// coop/dev/doll_drill.cpp -- see coop/dev/doll_drill.h.

#include "coop/dev/doll_drill.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/dev/drill_chat.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"
#include "coop/session/host_world_settle.h"
#include "coop/session/net_pump.h"
#include "coop/session/rig_verdict.h"
#include "coop/session/world_load_episode.h"

#include "ue_wrap/core/call.h"
#include "ue_wrap/core/class_resolve.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_component.h"
#include "ue_wrap/engine/engine_skel_physics.h"
#include "ue_wrap/engine/hit_result.h"

#include <windows.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

namespace coop::dev::doll_drill {
namespace {

namespace R  = ue_wrap::reflection;
namespace E  = ue_wrap::engine;
namespace DC = coop::dev::drill_chat;
namespace RV = coop::rig_verdict;
using ue_wrap::FVector;

constexpr const char* kHead      = "[DOLL] ";
constexpr uint64_t    kBoundMs   = 90000;  // any step to its event; past it the run says INVALID
constexpr uint32_t    kRestTicks = 300;    // a fall, a move or a let-go to its rest, and the host's place across
constexpr uint32_t    kHoldTicks = 120;    // the client's grab held, its place going to the host
constexpr float       kAgreeCm   = 50.f;
constexpr const wchar_t* kDollCls = L"ragdoll_bunnydoll_C";

bool Enabled() {
    static const bool on = coop::config::ResolveFlag(::coop::config_registry::rows::doll_drill);
    return on;
}

void* Mesh(void* doll) {
    const int32_t off = doll ? R::FindPropertyOffset(R::ClassOf(doll), L"skeletalMesh") : -1;
    void* const m = off >= 0 ? *reinterpret_cast<void* const*>(static_cast<const char*>(doll) + off) : nullptr;
    return m && R::IsLive(m) ? m : nullptr;
}
bool Place(void* doll, FVector& at) {
    void* const m = doll && R::IsLive(doll) ? Mesh(doll) : nullptr;
    return m && E::TryGetComponentLocation(m, at);
}
std::wstring KeyOf(void* doll) {
    const int32_t off = doll ? R::FindPropertyOffset(R::ClassOf(doll), L"key") : -1;
    if (off < 0) return {};
    const std::wstring k = R::ToString(*reinterpret_cast<const R::FName*>(static_cast<const char*>(doll) + off));
    return k == L"None" ? std::wstring{} : k;
}
// This peer's doll of that key: the host's own, or the client's copy.
void* ByKey(const std::wstring& key) {
    struct Ctx { const std::wstring* key; void* found; } c{&key, nullptr};
    void* const base = ue_wrap::object_index::ClassByName(L"ragdoll_C");
    if (base)
        ue_wrap::object_index::ForEachInstanceOfKind(
            base,
            [](void* ctx, void* o, int32_t) {
                auto* x = static_cast<Ctx*>(ctx);
                if (!x->found && o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") && KeyOf(o) == *x->key) x->found = o;
            },
            &c);
    return c.found;
}
float Dist(const FVector& a, const FVector& b) {
    return std::sqrt((a.X - b.X) * (a.X - b.X) + (a.Y - b.Y) * (a.Y - b.Y) + (a.Z - b.Z) * (a.Z - b.Z));
}
std::string Fmt(const FVector& v) {
    char b[64];
    std::snprintf(b, sizeof(b), "%.0f,%.0f,%.0f", v.X, v.Y, v.Z);
    return b;
}
bool Scan(const std::string& s, FVector& v) { return std::sscanf(s.c_str(), "%f,%f,%f", &v.X, &v.Y, &v.Z) == 3; }
// A function of the doll's or the player's with a hit on the doll's body in `hitName`, and `player` when it has one.
bool CallWithHit(void* on, const wchar_t* fn, const wchar_t* hitName, void* doll, void* player) {
    FVector at{};
    if (!Place(doll, at)) return false;
    ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(on), fn));
    if (!f.valid() || !ue_wrap::hit_result::Write(f, hitName, doll, Mesh(doll), at)) return false;
    if (player && !f.Set<void*>(L"player", player)) return false;
    return ue_wrap::Call(on, f);
}

// ---- the steps -----------------------------------------------------------------------------------
enum class Step : uint8_t { Arm, Born, Seen, Moved, MovedSeen, Drag, End, Done };
Step         g_step = Step::Arm;
uint64_t     g_stepMs = 0;
uint32_t     g_ticks = 0;
void*        g_doll = nullptr;
std::wstring g_key;
FVector      g_mark{};   // HOST: the doll's place before the client's drag

void Next(Step s) {
    g_step = s;
    g_stepMs = ::GetTickCount64();
    g_ticks = 0;
}
bool Expired() { return ::GetTickCount64() - g_stepMs > kBoundMs; }
void HostEnds(RV::Outcome o, const std::string& why) {
    UE_LOGI("%shost %s: %s", kHead, o == RV::Outcome::Pass ? "PASS" : o == RV::Outcome::Fail ? "FAIL" : "INVALID", why.c_str());
    RV::Say("doll", o, "%s", why.c_str());
    Next(Step::Done);
}
void ClientSays(const std::string& what) {
    UE_LOGI("%sclient: %s", kHead, what.c_str());
    DC::Say(std::string(kHead) + "c1 " + what);
}
// The client's word for a step: where its copy stands, or that it has none (a FAIL: the doll did not cross).
bool Agrees(const char* step, const std::string& rest, std::string& why) {
    FVector host{}, copy{};
    if (!Place(g_doll, host)) { why = std::string(step) + ": the host's doll is gone"; return false; }
    if (!Scan(rest, copy)) { why = std::string(step) + ": client " + rest + ", host " + Fmt(host); return false; }
    const float d = Dist(host, copy);
    char b[96];
    std::snprintf(b, sizeof(b), "%s %.0f cm apart", step, d);
    why += std::string(why.empty() ? "" : "; ") + b;
    return d <= kAgreeCm;
}

std::string g_why;
void HostTick(coop::net::Session* s) {
    std::string rest;
    switch (g_step) {
    case Step::Arm: {
        if (!coop::host_world_settle::Settled() || !s->IsSlotWorldReady(1)) return;
        if (!DC::SeenHas(std::string(kHead) + "c1 ready")) return;
        if (g_stepMs == 0) g_stepMs = ::GetTickCount64();
        coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(1);
        FVector at{};
        if (!rp || !rp->valid() || !rp->HasPose() || !E::TryGetActorLocation(rp->GetActor(), at)) {
            if (Expired()) HostEnds(RV::Outcome::Invalid, "the host's puppet of slot 1 never took a pose");
            return;
        }
        const FVector f = E::GetActorForwardVector(rp->GetActor());
        namespace CR = ue_wrap::class_resolve;
        const CR::Resolved r = CR::ResolveClass(kDollCls, CR::AnyFamily(), CR::Load::Immediate);
        const FVector p{at.X + f.X * 200.f, at.Y + f.Y * 200.f, at.Z + 40.f};
        g_doll = r.state == CR::ClassState::Found && r.cls ? E::BeginDeferredSpawn(r.cls, p, {}) : nullptr;
        if (!g_doll || !E::FinishDeferredSpawn(g_doll, p, {})) { HostEnds(RV::Outcome::Invalid, "the bunny doll was not made"); return; }
        UE_LOGI("%shost: made a bunny doll before slot 1 at %s", kHead, Fmt(p).c_str());
        Next(Step::Born);
        return;
    }
    case Step::Born: {
        if (++g_ticks < kRestTicks) return;
        g_key = KeyOf(g_doll);
        FVector at{};
        if (g_key.empty() || !Place(g_doll, at)) { HostEnds(RV::Outcome::Invalid, "the host's doll took no key or is gone"); return; }
        DC::Say(std::string(kHead) + "host born key=" + std::string(g_key.begin(), g_key.end()));
        Next(Step::Seen);
        return;
    }
    case Step::Seen: {
        if (!DC::SeenRestOf(std::string(kHead) + "c1 born at=", &rest)) {
            if (Expired()) HostEnds(RV::Outcome::Invalid, "the client never read its copy after the birth");
            return;
        }
        if (!Agrees("birth", rest, g_why)) { HostEnds(RV::Outcome::Fail, g_why); return; }
        // A move with no hand on it, as a body set going would be, and the step the lane hears.
        FVector at{};
        Place(g_doll, at);
        const FVector to{at.X + 300.f, at.Y, at.Z + 30.f};
        E::SetActorLocation(g_doll, to);
        if (void* const m = Mesh(g_doll)) E::SetComponentWorldLocation(m, to);
        const bool stepped = CallWithHit(g_doll, L"steppedOn", L"hit", g_doll, coop::players::Registry::Get().Local());
        UE_LOGI("%shost: moved the doll 3 m and stepped on it (ran=%d)", kHead, stepped ? 1 : 0);
        Next(Step::Moved);
        return;
    }
    case Step::Moved:
        if (++g_ticks < kRestTicks) return;
        DC::Say(std::string(kHead) + "host moved");
        Next(Step::MovedSeen);
        return;
    case Step::MovedSeen:
        if (!DC::SeenRestOf(std::string(kHead) + "c1 moved at=", &rest)) {
            if (Expired()) HostEnds(RV::Outcome::Invalid, "the client never read its copy after the move");
            return;
        }
        if (!Agrees("move", rest, g_why)) { HostEnds(RV::Outcome::Fail, g_why); return; }
        Place(g_doll, g_mark);
        DC::Say(std::string(kHead) + "host drag");
        Next(Step::Drag);
        return;
    case Step::Drag: {
        if (!DC::SeenRestOf(std::string(kHead) + "c1 dragged at=", &rest)) {
            if (DC::SeenRestOf(std::string(kHead) + "c1 done ", &rest)) HostEnds(RV::Outcome::Invalid, "client: " + rest);
            else if (Expired()) HostEnds(RV::Outcome::Invalid, "the client never dragged its copy");
            return;
        }
        FVector now{};
        Place(g_doll, now);
        char b[64];
        std::snprintf(b, sizeof(b), "; the drag moved the host's %.0f cm", Dist(g_mark, now));
        if (!Agrees("drag", rest, g_why) || Dist(g_mark, now) < 30.f) { HostEnds(RV::Outcome::Fail, g_why + b); return; }
        g_why += b;
        E::DestroyActor(g_doll);
        DC::Say(std::string(kHead) + "host ended");
        Next(Step::End);
        return;
    }
    case Step::End:
        if (DC::SeenRestOf(std::string(kHead) + "c1 end gone=", &rest)) {
            HostEnds(rest == "1" ? RV::Outcome::Pass : RV::Outcome::Fail, g_why + "; the client's copy gone=" + rest);
        } else if (Expired()) {
            HostEnds(RV::Outcome::Invalid, "the client never read its copy after the end");
        }
        return;
    default:
        return;
    }
}

// The client's read of its copy after a host step: where it stands, or "none" (no copy crossed).
void SayWhere(const char* step) {
    FVector at{};
    void* const d = ByKey(g_key);
    ClientSays(std::string(step) + " at=" + (Place(d, at) ? Fmt(at) : std::string("none")));
}

void ClientTick() {
    void* const me = coop::players::Registry::Get().Local();
    std::string rest;
    switch (g_step) {
    case Step::Arm:
        if (!coop::net_pump::HasAnnouncedWorldReady() || !me || coop::world_load_episode::InReconcileWindow()) return;
        ClientSays("ready");
        Next(Step::Born);
        return;
    case Step::Born:
        if (!DC::SeenRestOf(std::string(kHead) + "host born key=", &rest)) return;
        g_key.assign(rest.begin(), rest.end());
        if (++g_ticks < kRestTicks / 3) return;
        SayWhere("born");
        Next(Step::Moved);
        return;
    case Step::Moved:
        if (!DC::SeenHas(std::string(kHead) + "host moved")) return;
        if (++g_ticks < kRestTicks / 3) return;
        SayWhere("moved");
        Next(Step::Drag);
        return;
    case Step::Drag: {
        if (!DC::SeenHas(std::string(kHead) + "host drag")) return;
        g_doll = ByKey(g_key);
        if (g_ticks == 0) {
            const bool ran = g_doll && CallWithHit(me, L"pickupObject", L"hitResult", g_doll, nullptr);
            UE_LOGI("%sclient: grabbed its copy ran=%d", kHead, ran ? 1 : 0);
            if (!ran) { ClientSays("done invalid the grab did not run"); Next(Step::Done); return; }
        }
        if (++g_ticks == kHoldTicks) {
            ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(me), L"dropGrabObject"));
            const bool ran = f.valid() && ue_wrap::Call(me, f);
            UE_LOGI("%sclient: let go ran=%d", kHead, ran ? 1 : 0);
        }
        if (g_ticks < kHoldTicks + kRestTicks) return;
        SayWhere("dragged");
        Next(Step::End);
        return;
    }
    case Step::End:
        if (!DC::SeenHas(std::string(kHead) + "host ended")) return;
        if (++g_ticks < kRestTicks / 3) return;
        ClientSays(std::string("end gone=") + (ByKey(g_key) ? "0" : "1"));
        Next(Step::Done);
        return;
    default:
        return;
    }
}

}  // namespace

void Tick(coop::net::Session* s) {
    if (!Enabled() || !s || !s->running() || !s->connected() || g_step == Step::Done) return;
    if (s->role() == coop::net::Role::Host) HostTick(s);
    else if (coop::players::Registry::Get().LocalPeerId() == 1) ClientTick();
}

void OnDisconnect() {
    if (g_step == Step::Done) return;
    g_step = Step::Arm;
    g_stepMs = 0;
    g_ticks = 0;
    g_doll = nullptr;
    g_key.clear();
    g_why.clear();
}

}  // namespace coop::dev::doll_drill
