// coop/dev/laser_drill.h -- [dev] a laser's damage is the host's copy's (coop/world/spawn_authority's
// laserEmitter.damaging row).
// laser_drill=run on BOTH peers: once the client says it is ready, the host spawns a wire laser (prop_wireComponent_laser_C,
// the one laser whose emitter deals damage: 5 every 0.25 s) and a big box in its beam, both pinned, and runs the laser's
// wirePass each frame as a circuit's pulse would, so wire_sync shows it on to the client, whose copy fires too. Each
// peer counts the addDamage calls its own laser emitters make (an any-class addDamage watch, by the calling object's
// class). The host's half holds at 3; the client then says `done ok` once its copy's beam has held the box for four of
// the emitter's periods with no call of its own and its emitter's damage timer refused (the row's counter moved),
// `done fail` at its own first call, `done invalid` when its copy's timer never ran. The host alone says `rig: VERDICT laser`; every verdict is an
// event, and a bound only says INVALID. The red: laser_drill=red on the client leaves the row out, so the client's copy
// damages its copy of the box and says fail.

#pragma once

namespace coop::net { class Session; }

namespace coop::dev::laser_drill {

// Advances this peer's steps; a latched read when off. Game thread.
void Tick(coop::net::Session* s);

// The session ended: the drill starts over.
void OnDisconnect();

}  // namespace coop::dev::laser_drill
