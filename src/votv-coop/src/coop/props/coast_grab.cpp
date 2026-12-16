// coop/props/coast_grab.cpp -- see coop/props/coast_grab.h.
//
// 0.9.0n. mainPlayer_C's use runs the looked-at prop's playerGrabbed_pre(player, hitResult), then its own grab
// (a physics handle on the prop's body, which takes only a body that simulates), then the prop's playerGrabbed. The
// mod's own runs of the prelude (a remote hold's first pose, remote_prop) name a puppet, never the local player. Its
// tick's LookAtFunction asks the looked-at prop's lookAt only when the actor, component or number it looks at changed
// from its cached lookAtActor and the rest; otherwise the last answer (isLookingAt) stands.

#include "coop/props/coast_grab.h"

#include "coop/config/config.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/props/prop_drive_stream.h"
#include "coop/props/prop_rest_park.h"
#include "ue_wrap/actors/nail.h"
#include "ue_wrap/engine/engine_mainplayer.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/facts/function_row.h"

#include <windows.h>

#include <cstdint>

namespace coop::coast_grab {
namespace {

namespace R  = ue_wrap::reflection;
namespace sg = ue_wrap::script_gate;

UE_FACT_FN(kRowGrabPrelude, "coast_grab", L"prop_C", L"playerGrabbed_pre", Declared);
constexpr int kTag = 0x43474201;  // 'CGB'

bool g_watched = false, g_settled = false;
uint32_t g_yields = 0, g_retakes = 0;
void* g_looked = nullptr;   // the copy this player's look took from the coast, until it is taken or looked away from
uint64_t g_awaySince = 0;   // when the look last left it (0: on it)
// A look that leaves the copy this long, the hand empty of it, gives it back: an aim that wavers off it and back keeps it.
constexpr uint64_t kAwayMs = 1500;
// When this player's hand last let a prop go. What it just threw or dropped, and what that drags, is still under its
// look as it leaves the hand: no look takes a copy from the host's coast for this long, or the copy ran on this machine's
// physics apart from the host's until the look left it (a box thrown 2 m/s stood 32 cm off the host's rest). A press of
// use still takes one at once (the grab prelude).
bool g_holding = false;
uint64_t g_releasedAt = 0;
constexpr uint64_t kAfterReleaseMs = 1000;
// A look takes a coasting copy only while it is all but still: the host's rows move it slower than this, its copy drawn up
// to its newest row (prop_drive_stream::DrivenSpeed). A bag bobbing in water, a prop settling. One still moving stays on
// the host's stream under an onlooker's look, which otherwise ran it on this machine's physics and landed it apart from
// the host's until the end pose snapped it (a watched throw: 26-48 cm). A press of use still takes one at any speed (the
// grab prelude). Nor does a look take a copy another player moves (a relayed client row, prop_drive_stream::RelayedRows):
// a woodchipper a client pushed slowly was taken by an onlooker's look and stood 7-26 cm off the host's (contend).
constexpr float kLookMaxCmS = 40.f;

// Whether `actor` is an end of a nail here. A nailed prop moves with its partner as the host's constraint drags it
// (coop/props/prop_drive_join): a look gives it no physics of its own, or the pair parted on this machine.
struct NailEndAsk {
    void* actor;
    bool found;
};
bool IsNailEnd(void* actor) {
    NailEndAsk ask{actor, false};
    ue_wrap::nail::ForEachLiveNail(
        [](void* ctx, void* nail) {
            auto* q = static_cast<NailEndAsk*>(ctx);
            void* a = nullptr;
            void* b = nullptr;
            if (!q->found && ue_wrap::nail::EndActors(nail, a, b) && (a == q->actor || b == q->actor)) q->found = true;
        },
        &ask);
    return ask.found;
}

bool Off() {
    // The drill's red arm: no yield, so a coasting copy stays parked under the look and the grab.
    static const bool s = coop::config::ReadEnv("VOTVCOOP_COAST_GRAB_OFF") == "1";
    return s;
}

// The drill's red for the host: its look takes a parked copy too, as before (a client's push or throw then runs on the
// host's physics while it looks).
bool HostLookYield() {
    static const bool s = coop::config::ReadEnv("VOTVCOOP_HOST_LOOK_YIELD") == "1";
    return s;
}

void Look() {
    void* const me = coop::players::Registry::Get().Local();
    if (!me || Off()) return;
    void* const at = ue_wrap::engine::ReadMainPlayerLookAtActor(me);
    const uint64_t now = ::GetTickCount64();
    ue_wrap::engine::MainPlayerGrabState grab{};
    const bool holding = ue_wrap::engine::ReadMainPlayerGrabState(me, grab) && (grab.grabbingActor || grab.holdingActor);
    if (g_holding && !holding) g_releasedAt = now;
    g_holding = holding;
    const bool justLetGo = g_releasedAt && now - g_releasedAt < kAfterReleaseMs;
    if (g_looked) {
        if (ue_wrap::engine::IsMainPlayerGrabbing(me, g_looked)) {
            g_looked = nullptr;   // taken into this player's hand: the hold owns it
        } else if (at == g_looked) {
            g_awaySince = 0;
        } else if (!g_awaySince) {
            g_awaySince = now;
        } else if (now - g_awaySince >= kAwayMs) {
            coop::prop_drive_stream::RetakeFromLocalGrab(g_looked);
            ++g_retakes;
            g_looked = nullptr;
        }
    }
    if (at && at != g_looked && !justLetGo && coop::prop_drive_stream::IsParked(at) &&
        coop::prop_drive_stream::DrivenSpeed(at) < kLookMaxCmS && !coop::prop_drive_stream::RelayedRows(at) &&
        !IsNailEnd(at) &&
        coop::prop_drive_stream::YieldToLocalGrab(at)) {
        if (g_looked) {   // a second copy looked at while the first waits: the first goes back now
            coop::prop_drive_stream::RetakeFromLocalGrab(g_looked);
            ++g_retakes;
        }
        g_looked = at;
        g_awaySince = 0;
        ++g_yields;
        // The game asks a prop's lookAt again only when what the player looks at changes, so the answer it took while
        // the copy was parked (no) would stand: its cached look-at is cleared, and its next look asks again.
        ue_wrap::engine::WriteMainPlayerLookAtActor(me, nullptr);
    } else if (at && !justLetGo && coop::prop_rest_park::IsParked(at) && !IsNailEnd(at) && coop::prop_rest_park::YieldToLook(at)) {
        // client_park_rest: a copy parked at the host's rest is given its physics, asleep, while it is looked at; the rest park
        // takes it back once the look leaves without a grab (prop_rest_park).
        ++g_yields;
        ue_wrap::engine::WriteMainPlayerLookAtActor(me, nullptr);
    }
}

sg::Verdict OnPreludePre(const sg::Call& call) {
    if (!call.object || !call.locals || !call.function) return sg::Verdict::Run;
    void* const me = coop::players::Registry::Get().Local();
    const int32_t off = R::FindPropertyOffset(call.function, L"player");
    void* const player = off >= 0 ? *reinterpret_cast<void* const*>(call.locals + off) : nullptr;
    if (!me || player != me) return sg::Verdict::Run;
    if (Off()) return sg::Verdict::Run;
    if (coop::prop_drive_stream::YieldToLocalGrab(call.object) || coop::prop_rest_park::YieldToLook(call.object)) ++g_yields;
    coop::prop_rest_park::FreeStackOn(call.object);   // a parked copy resting on it would pin it under the hand
    return sg::Verdict::Run;
}

}  // namespace

bool LookWouldTake(void* actor) {
    return actor && coop::prop_drive_stream::IsParked(actor) && coop::prop_drive_stream::DrivenSpeed(actor) < kLookMaxCmS &&
           !coop::prop_drive_stream::RelayedRows(actor);
}

void Install() {
    if (!g_watched && !(g_watched = sg::WatchName(kRowGrabPrelude, kTag, &OnPreludePre, nullptr)))
        UE_LOGE("coast_grab: the gate took no watch on a prop's grab prelude");
}

void Tick(const coop::net::Session& session) {
    if (session.role() == coop::net::Role::Client || HostLookYield()) Look();
    if (!g_watched || g_settled) return;
    sg::ResolvePendingNames();
    if (!sg::NameWatchSettled(kRowGrabPrelude, kTag)) return;
    g_settled = true;
    if (sg::NameWatchLive(kRowGrabPrelude, kTag)) UE_LOGI("coast_grab: the watch on a prop's grab prelude is live");
    else UE_LOGE("coast_grab: the grab prelude watch is not live -- a coasting prop cannot be taken until it rests");
}

void OnDisconnect() {
    if (g_yields || g_retakes)
        UE_LOGI("coast_grab: session end -- %u coasting copies given to this player's look or grab, %u given back", g_yields,
                g_retakes);
    g_yields = g_retakes = 0;
    g_looked = nullptr;
    g_holding = false;
    g_releasedAt = 0;
}

}  // namespace coop::coast_grab
