// coop/world/arir_ship_photo.cpp -- see coop/world/arir_ship_photo.h.

#include "coop/world/arir_ship_photo.h"

#include "coop/element/intent_authority.h"
#include "coop/net/protocol.h"
#include "coop/net/refusal_tally.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/world/arir_rep_sync.h"

#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/world/world_instances.h"

#include <cmath>
#include <cstring>

namespace coop::arir_ship_photo {
namespace {

namespace EL = coop::element;
namespace N  = coop::net;
namespace R  = ue_wrap::reflection;

constexpr float kPhotoRep = 15.f;        // the ship's own amount
constexpr float kPhotoReachCm = 100000.f;  // it hangs in the sky: 322 m from the base's own door, and a photo has no reach of its own

N::Session* g_session = nullptr;
ue_wrap::CachedObjRef g_paid;   // HOST: the ship whose photo has paid
N::RefusalTally g_tally{"ship_photo"};

bool Is(N::Role role) { return g_session && g_session->running() && g_session->role() == role; }

// The visit ship when `call` is its own reward, else null.
void* ShipOf(const ue_wrap::script_gate::Call& call) {
    static R::ParamOffset s_rep{L"rep"}, s_context{L"__WorldContext"};
    const int32_t r = s_rep.Of(call.function), c = s_context.Of(call.function);
    if (!call.locals || r < 0 || c < 0) return nullptr;
    float rep = 0.f;
    void* context = nullptr;
    std::memcpy(&rep, call.locals + r, sizeof(rep));
    std::memcpy(&context, call.locals + c, sizeof(context));
    if (std::fabs(rep - kPhotoRep) > 0.01f || !context || !R::IsLive(context)) return nullptr;
    return R::NameEquals(R::NameOf(R::ClassOf(context)), L"arirShipAppear_C") ? context : nullptr;
}

void Refuse(int slot, const char* why) {
    UE_LOGI("ship_photo: HOST slot %d's photo of the visit ship pays nothing -- %s", slot, why);
    g_tally.Note(static_cast<uint8_t>(slot), why, N::RefusalTally::Clock::now());
}

}  // namespace

void Install(N::Session* session) { g_session = session; }

void OnRepCall(const ue_wrap::script_gate::Call& call) {
    void* const ship = ShipOf(call);
    if (!ship) return;
    if (Is(N::Role::Host)) {
        g_paid.Set(ship);
        return;
    }
    if (!Is(N::Role::Client) || !g_session->connected()) return;
    const N::ShipPhotoAskPayload p{};
    const bool sent = g_session->SendReliable(N::ReliableKind::ShipPhotoAsk, &p, sizeof(p));
    UE_LOGI("ship_photo: CLIENT photographed the visit ship -- the host is %s", sent ? "asked to pay it" : "NOT reached");
}

void OnAsk(int slot) {
    if (!Is(N::Role::Host)) return;
    if (!g_session->IsSlotWorldReady(slot)) return Refuse(slot, "the sender's world is not ready");
    if (!coop::players::Registry::Get().SlotAlive(static_cast<uint8_t>(slot))) return Refuse(slot, "the sender is dead");
    void* ships[8];
    const int32_t n = ue_wrap::world_instances::Find(L"arirShipAppear_C", ships, 8);
    const auto reach = EL::IntentTarget::ForClientIntent(*g_session, static_cast<uint8_t>(slot), kPhotoReachCm);
    bool paid = false;
    for (int32_t i = 0; i < n; ++i) {
        if (!ships[i] || !R::IsLive(ships[i]) || !reach.Authorize(ships[i])) continue;
        if (g_paid.Get() == ships[i]) {
            paid = true;
            continue;
        }
        if (!coop::arir_rep_sync::AddOnHost(kPhotoRep)) return Refuse(slot, "the reputation did not move");
        g_paid.Set(ships[i]);
        UE_LOGI("ship_photo: HOST slot %d's photo of the visit ship pays %+.0f", slot, kPhotoRep);
        return;
    }
    Refuse(slot, paid ? "it has paid" : "no visit ship in range");
}

void OnDisconnect() {
    g_paid.Reset();
    g_tally.Clear();
}

}  // namespace coop::arir_ship_photo
