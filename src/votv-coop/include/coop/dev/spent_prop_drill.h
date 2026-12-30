// coop/dev/spent_prop_drill.h -- [dev] a placed prop a guest spends at once leaves them no second copy (`[dev] spent_prop_drill`
// on both; VOTVCOOP_SPENT_PROP_DRILL; one client; net.fakelag_ms=150 on both, or the host's spawn is back before the spend).
//
// The CLIENT bears a disc, whose birth goes to the host, and ends it before the host's spawn of it is back, as a drive put
// straight into its slot is. The host, once it took that destroy, names the element it ended behind its own words, and the
// client says whether it holds a copy under it. `rig: VERDICT spent_prop PASS` from the host on none, FAIL on one, INVALID when
// the destroy named its element, or the host had none for it yet. Red: spent_prop_red (host).

#pragma once

namespace coop::net { class Session; }

namespace coop::dev::spent_prop_drill {

// Per frame. A latched read when the drill is off. Game thread.
void Tick(coop::net::Session* session);

// A session's end: the steps start afresh.
void OnDisconnect();

}  // namespace coop::dev::spent_prop_drill
