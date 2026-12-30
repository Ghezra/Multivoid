// coop/player/chair_aim.cpp -- see coop/player/chair_aim.h.

#include "coop/player/chair_aim.h"

#include "coop/comms/chat_feed.h"
#include "coop/player/chair_seat.h"
#include "coop/props/ride_claim.h"

#include "ue_wrap/actors/prop.h"
#include "ue_wrap/actors/prop_flags.h"
#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/devices/atv.h"
#include "ue_wrap/devices/sit_box.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_mainplayer.h"

#include "l10n/l10n.h"

#include <cstring>
#include <string>

namespace coop::chair_aim {
namespace {

namespace E  = ue_wrap::engine;
namespace R  = ue_wrap::reflection;
namespace SB = ue_wrap::sit_box;

ue_wrap::CachedObjRef g_frozen;   // the prop this player sits on, frozen here, and whether it was static before
bool g_wasStatic = false;

void Unfreeze() {
    if (void* const prop = g_frozen.Get()) ue_wrap::prop::CallSetPropProps(prop, g_wasStatic, false, false, false);
    g_frozen.Reset();
}

// The prop `box` is a cushion of, when it is one of several; null for a one-seat chair, an ATV and anything else.
void* SofaOf(void* box) {
    void* prop = nullptr;
    if (!box || !R::IsLive(box) || !E::GetAttachParentActor(box, prop) || !prop) return nullptr;
    return !ue_wrap::atv::IsAtv(prop) && SB::IndexOf(prop, box) >= 0 && SB::At(prop, 1) ? prop : nullptr;
}

}  // namespace

bool PressTaken(void* player, void* aimed) {
    void* const sofa = SofaOf(aimed);
    if (!sofa || SB::PlaceOf(player) == aimed || !coop::chair_seat::TakenByOther(sofa, aimed)) return false;
    coop::chat_feed::Push(std::string(l10n::T("That seat is taken.")), coop::chat_feed::Keep::Transient);
    UE_LOGI("chair_aim: a press at cushion %d, another player's, is swallowed", SB::IndexOf(sofa, aimed));
    return true;
}

void SeatAimed(const ue_wrap::script_gate::Call& sit) {
    static R::ParamOffset sActor{L"actor"}, sComponent{L"component"}, sPlace{L"place"};
    static R::InstanceOffset sSitting{L"sitting"};
    const int32_t a = sActor.Of(sit.function), c = sComponent.Of(sit.function), p = sPlace.Of(sit.function);
    if (!sit.locals || a < 0 || c < 0 || p < 0) return;
    void* actor = nullptr;
    void* place = nullptr;
    std::memcpy(&actor, sit.locals + a, sizeof(actor));
    std::memcpy(&place, sit.locals + p, sizeof(place));
    void* const aimed = E::ReadMainPlayerLookAtActor(sit.object);
    if (!aimed || aimed == place || !actor || SofaOf(aimed) != actor) return;
    const int32_t off = sSitting.Of(aimed);
    void* const component = off >= 0 ? *reinterpret_cast<void**>(static_cast<uint8_t*>(aimed) + off) : nullptr;
    if (!component || !R::IsLive(component)) return;
    std::memcpy(sit.locals + p, &aimed, sizeof(aimed));
    std::memcpy(sit.locals + c, &component, sizeof(component));
    UE_LOGI("chair_aim: this player sits on cushion %d it aims at, not %d", SB::IndexOf(actor, aimed), SB::IndexOf(actor, place));
}

void HoldStill(void* player) {
    void* on = nullptr;
    if (!E::ReadMainPlayerSittingOn(player, on) || (on && ue_wrap::atv::IsAtv(on))) on = nullptr;
    if (on && coop::ride_claim::DrivenSeat(player) == on) on = nullptr;   // a frozen sled goes nowhere
    if (on && g_frozen.Get() == on) return;
    Unfreeze();
    if (!on || ue_wrap::prop::IsFrozen(on)) return;
    g_wasStatic = ue_wrap::prop::IsStatic(on);
    if (ue_wrap::prop::CallSetPropProps(on, g_wasStatic, true, false, false)) g_frozen.Set(on);
}

void LetMove(void* prop) {
    if (prop && g_frozen.Get() == prop) Unfreeze();
}

void OnDisconnect() {
    Unfreeze();
}

}  // namespace coop::chair_aim
