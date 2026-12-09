// coop/world/dig_sync.h -- the ground's buried loot and the holes dug into it are the host's.
//
// The underground spawner buried loot (a dirthole_item_C) around each machine's own player, and a shovel's dig (a
// dirthole_C, whose begin play reveals the buried item within 40 cm) dug and revealed on its own machine. Now:
//   SPAWNER -- a client's timer is refused; buried items stay in the host's world (coop/world/build_sync). A spawner that
//              buries round the player runs round each client's body too, a run's item thinned to one in the rings it lies in.
//   DIG     -- a hole's reveal is refused on a client. A hole its own player dug goes to the host (DigAsk: place,
//              rotation, ground); the host judges it (the sender within 5 m, three a second) and digs the same hole.
//   HOLES   -- the host names each of its holes (DigHole) to every client, and to a client whose world comes ready, and
//              names its going; a client shows a copy. A copy's dirt-ball touch is refused (the host's ball fills the
//              host's hole); a copy gone by hand goes to the host, which fills its own when that player is within 10 m.
//   USE     -- a copy's use with an item in hand (a dirt ball's fill, a bury) is cancelled on a client and asked of the
//              host (DigHole op 2), which runs the hole's own use with that client's hand lent to its puppet, then
//              spends the hold and tells the client to empty its hand (kCueHandUsed).
// Game thread.

#pragma once

#include <cstdint>

namespace coop::net {
class Session;
struct DigAskPayload;
struct DigHolePayload;
struct EventCuePayload;
}  // namespace coop::net

namespace ue_wrap {
struct FVector;
struct FRotator;
}  // namespace ue_wrap

namespace coop::dig_sync {

void Install(coop::net::Session* session);
void Tick();

void OnAsk(int senderSlot, const coop::net::DigAskPayload& p);  // HOST
void OnHole(int senderSlot, const coop::net::DigHolePayload& p);

// HOST to the client whose hand the host used on a hole (a fill or a bury): empty the hand. CLIENT: true when the cue was
// this lane's. Game thread.
inline constexpr uint32_t kCueHandUsed = 154;
bool OnCue(const coop::net::EventCuePayload& p);

// [dev] HOST: the spawner's new buried items kept and thinned where players' rings overlap, for the session.
void BuryCounts(uint32_t& kept, uint32_t& thinned);

// [dev] HOST: the uses it ran for a client that took (a fill or a bury), for the session. Game thread.
uint32_t HostUsesTaken();

// The drill's door: a dig at `at`, as this peer's player's shovel digs one (a client asks the host; the host digs).
void DigForDrill(const ue_wrap::FVector& at, const ue_wrap::FRotator& rot, int32_t ground);

void OnDisconnect();

}  // namespace coop::dig_sync
