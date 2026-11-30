// coop/creatures/arir_feed.h -- the hunting Ariral's grab at a client's hand is the host's.
//
// npc_arirFollower_C (the arirFollower event's, and the lantern prank's arirSlapper_C under it) mugs the first
// mainPlayer_C within 1 m of it every half second: a held item is forceDrop'd out of that player's hand and handed to
// its `pickup` (a food +3 reputation, a shrimp pack +20, through lib_C's addAriralRep), and an empty hand is punched.
// On the host a client's puppet never holds anything (its hand is a display mirror, coop/player/hand_item), so the
// host's follower punched a client holding food and the punch was refused there; on a client its copy, a mirror whose
// ubergraph still runs, punched and robbed the bodies beside it on its own. HOST: the punch on a puppet whose owner
// holds a food (its hand lane's last announce, spent through coop/player/hand_spend) is the feed instead: the food is
// spawned at the puppet and given to the follower's own pickup and eat animation, and the owner is told to empty its
// hand (EventCue kCueArirAte); any other punch is delivered to its owner (coop/creatures/creature_hit). CLIENT: a
// follower copy's pickup, forceDrop and punch on this machine's player are refused (the last in coop/player/
// player_damage). A puppet's forceDrop is refused on every machine: its body is the machine's own save slot's hand.
#pragma once

#include <cstdint>

namespace coop::net {
class Session;
struct EventCuePayload;
}  // namespace coop::net

namespace coop::arir_feed {

// HOST to the fed client: the follower ate the food this player held, at x, y, z. Empty the hand.
inline constexpr uint32_t kCueArirAte = 143;

void Install(coop::net::Session* session);
void Tick();
void OnDisconnect();

// Whether `actor` is an npc_arirFollower_C or a class under it. Game thread.
bool IsFollower(void* actor);

// HOST: `follower` punched slot `slot`'s puppet (its empty-hand branch). True when that client's hand held a food: the
// food went to the follower's own pickup here and the client was told to empty its hand, so the punch is not
// delivered. Game thread (a script-gate watch).
bool HostFeed(void* follower, uint8_t slot);

// CLIENT: an EventCue; true when it was this lane's. Game thread.
bool OnCue(const coop::net::EventCuePayload& p);

}  // namespace coop::arir_feed
