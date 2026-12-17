// coop/dev/event_replay_drill.h -- the client's replay of the host's eventer fires, read by what each changes
// (event_replay_drill=1). Dev layer: drives the game through ue_wrap and the drill chat; it changes no shipped path.
//
// CLIENT: once its world is up, reads its save's forced sky objects (saveSlot.forceObjects) and its Ariral graffiti
// decals and says ready. HOST: reads the same, fires arirSignal and looker_0-1 (each appends one forced object; the
// replay allowlist), the special arirGraff_0 (a decal) and starRain (the meteor shower, an emitter cue), reads again
// once the fires have run and names its growth. CLIENT: reads again and says its growth and the showers it replayed. The
// host says `rig: VERDICT event-replay` PASS when the client grew as the host did (two forced objects, the decals) and
// replayed a shower. Red: event_replay_off=1 on the client (a received fire is not replayed). With event_replay_breaks=1
// the host fixes every box, fires the three server-break rows instead, and the boxes' broken bits and minigames must
// read the same on the client; red server_state_apply_off=1. Lines tagged [REPLAY].

#pragma once

namespace coop::net {
class Session;
}

namespace coop::dev::event_replay_drill {

void Tick(coop::net::Session* s);
void OnDisconnect();

}  // namespace coop::dev::event_replay_drill
