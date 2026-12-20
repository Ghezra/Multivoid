// coop/world/event_box_authority.cpp -- see coop/world/event_box_authority.h.

#include "coop/world/event_box_authority.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/net/session.h"
#include "coop/world/event_cue_sync.h"   // RefusalsOff: the drill's red arm
#include "coop/world/spawn_authority.h"

#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/facts/function_row.h"

#include <atomic>

namespace coop::event_box_authority {
namespace {

namespace R  = ue_wrap::reflection;
namespace sg = ue_wrap::script_gate;

UE_FACT_FN(kRowOverlap, "event_box_authority", L"trigger_box_N_C",
           L"BndEvt__Box_K2Node_ComponentBoundEvent_0_ComponentBeginOverlapSignature__DelegateSignature", Declared);
constexpr int kTag = 0x45564258;   // 'EVBX'
// Any class's runTrigger, filtered to the chamber trigger at the call: the reference keys the any-class row.
UE_FACT_FN(kRowRunTrigger, "event_box_authority", nullptr, L"runTrigger", AnyClass);
constexpr int kTagChamber = 0x45564243;   // 'EVBC'
constexpr const wchar_t* kChamberTrigger = L"trigger_tpChamberSpawn_C";

// The boxes whose walk-in makes props every peer shares, by the name the level gives each.
constexpr const wchar_t* kShared[] = {
    L"TB_event_arirToe",   // the dropped Ariral gun (toeStab, day 24)
    // The level's own boxes whose chains act on the shared world (a census of the level's triggers): the
    // fake Grays' field (its props and its stepper), the Ariral run (its stepper) and the hill's moan box (a sound the
    // host's run sends every peer, coop/world/world_relay_sync). The host's box sees a client's puppet as its own player.
    L"trigger_box_fakeGrays",
    L"trigger_box_arirRun",
    L"trigger_box_N_2",
};

std::atomic<coop::net::Session*> g_session{nullptr};
bool g_watchTried = false;
unsigned long long g_chamberRefusals = 0;

// The ghost-birth drill's red arm leaves the chamber's refusal out.
bool ChamberRedArm() {
    static const bool red =
        coop::config::ResolveString(::coop::config_registry::rows::ghost_birth_drill) == "tpchamber_red";
    return red;
}

sg::Verdict OnRunTriggerPre(const sg::Call& call) {
    if (call.tag != kTagChamber || !call.object || !coop::spawn_authority::IsActiveClientSession() ||
        coop::event_cue_sync::RefusalsOff() || ChamberRedArm())
        return sg::Verdict::Run;
    void* const cls = R::ClassOf(call.object);
    if (!cls || !R::NameStartsWith(R::NameOf(cls), kChamberTrigger)) return sg::Verdict::Run;
    if (g_chamberRefusals++ == 0) UE_LOGI("event_box: this client's teleport chamber trigger refused -- the host's runs");
    return sg::Verdict::Cancel;
}

sg::Verdict OnOverlapPre(const sg::Call& call) {
    if (call.tag != kTag || !call.object || !coop::spawn_authority::IsActiveClientSession() || coop::event_cue_sync::RefusalsOff())
        return sg::Verdict::Run;
    for (const wchar_t* name : kShared) {
        if (!R::NameStartsWith(R::NameOf(call.object), name)) continue;
        static bool s_said = false;
        if (!s_said) {
            s_said = true;
            UE_LOGI("event_box: this client's %ls refused -- the host's box runs for this player's puppet", name);
        }
        return sg::Verdict::Cancel;
    }
    return sg::Verdict::Run;
}

}  // namespace

void Install(coop::net::Session* session) {
    g_session.store(session, std::memory_order_release);
    if (g_watchTried) return;
    g_watchTried = true;
    // A refusal is final for this game build: one attempt, the outcome said once.
    if (sg::WatchName(kRowOverlap, kTag, &OnOverlapPre, nullptr))
        UE_LOGI("event_box: the watch on the event boxes' walk-in is registered");
    else
        UE_LOGE("event_box: the watch on the event boxes' walk-in was refused -- a client's puppet fires the host's box");
    // [fork] The teleport chamber's trigger: a client's own run is refused, the host's runs.
    if (sg::WatchName(kRowRunTrigger, kTagChamber, &OnRunTriggerPre, nullptr))
        UE_LOGI("event_box: the teleport chamber trigger's runs are watched");
    else
        UE_LOGE("event_box: the watch on the teleport chamber trigger was refused -- a client's chamber runs its own");
}

void OnDisconnect() { g_session.store(nullptr, std::memory_order_release); }

unsigned long long ChamberRefusals() { return g_chamberRefusals; }

}  // namespace coop::event_box_authority
