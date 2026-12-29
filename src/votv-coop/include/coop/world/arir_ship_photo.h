// coop/world/arir_ship_photo.h -- a client's photo of the Ariral visit ship pays, once for everybody.
//
// A photo of the visit ship (arirShipAppear_C) gives 15 of the Arirals' reputation, once a visit. The reputation is the host's
// (coop/world/arir_rep_sync), so a client's own addAriralRep is refused; when the refused call is the ship's, the client asks
// (ShipPhotoAsk). The host judges it: a visit ship in the reach of the sender's living body, not paid yet, by the host's own
// photo or another client's. It then pays by the game's own call. Game thread.

#pragma once

namespace coop::net {
class Session;
}
namespace ue_wrap::script_gate {
struct Call;
}

namespace coop::arir_ship_photo {

void Install(coop::net::Session* session);

// An addAriralRep on this machine (coop/world/arir_rep_sync's watch). CLIENT, before it is refused: the ship's own is asked of
// the host. HOST, after it ran: the ship's own has paid.
void OnRepCall(const ue_wrap::script_gate::Call& call);

// HOST: a client photographed the ship. The dispatch has checked the role, the slot and the size.
void OnAsk(int senderSlot);

void OnDisconnect();

}  // namespace coop::arir_ship_photo
