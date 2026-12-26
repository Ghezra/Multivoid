// coop/creatures/erie_carry_sync.h -- a client carries the living Erie off.
//
// The living Erie is the host's (coop/creatures/erie_sync). The use-menu's pick-up drags it off as an erieDrag_C in the
// player's hand, and the drag's landing, once thrown or dropped, makes the Erie again where it lands. A client's pick-up
// (coop/props/prop_act_erie hands it here) is asked of the host, which ends its Erie, keeps its `rep` and
// answers with the drag's form; the client makes that drag here (under a mirror scope, so the birth rule lets it through)
// and holds it as the game holds one. At its end, its landing, the place is asked of the host, which makes its Erie there
// with the kept `rep`; that one crosses. While carried, the host holds a drag of the same form to the carrier's puppet,
// its tick, collision and physics off, which every client mirrors (the carrier hides its own mirror), and ends it at the
// landing. A carrier that leaves, or whose landing is refused,
// gives its Erie back where it took it. Game thread.

#pragma once

#include <cstdint>

namespace coop::net { class Session; }

namespace coop::erie_carry_sync {

void Install(coop::net::Session* session);
// The pick-up is a verb of the Erie's request family (coop/props/prop_act_erie, Op::Take), which asks, judges and answers it
// through these; the landing is a family of this module's own, naming the asker's player.
// CLIENT: whether `player` may ask one (this client's own, carrying on); whether one is asked or carried already.
bool ClientMayAsk(void* player);
bool ClientBusy();
void OnTakeAsked();
void OnTakeAnswer(bool granted, uint8_t form);
// HOST: whether `slot` may take one (it carries none), and the take: the Erie ends, `form` is its drag's.
bool HostMayTake(uint8_t slot);
bool HostTake(uint8_t slot, void* erie, uint8_t& form);

// CLIENT: whether `actor` is the drag this player carries.
bool IsCarried(const void* actor);

void OnPeerLeftSlot(int slot);
// CLIENT: a world-actor mirror was made here (coop/world/world_actor_mirror): a drag beside a player is the host's
// showing of a carried Erie, made inert, and hidden on its carrier.
void OnMirrorMaterialized(void* actor);
void OnDisconnect();

// [dev] erie_carry_off (the p5 drill's red): a client's pick-up is refused, as in upstream's lane.
bool CarryActive();

// Instruments (the p5 probe): takes and landings run (host), drags held and landings asked (client).
uint32_t DevTakes();
uint32_t DevLands();
uint32_t DevHeld();
uint32_t DevLandAsks();

}  // namespace coop::erie_carry_sync
