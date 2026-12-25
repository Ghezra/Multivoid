// coop/creatures/npc_montage_relay.h -- a creature's montage starts on every client's copy as it starts on the host's.
//
// A creature's Blueprint plays its animations through PlayMontageCallbackProxy::CreateProxyObjectForPlayMontage (the
// hunting Ariral's grab, eat and throw on its `throwhands`). That call runs where the creature's graph
// runs: on the host's creature, and on a client's copy only where its graph still runs there, from that copy's own
// decisions. HOST: a post hook on the call notes the proxy it returns, and the next tick reads the montage that proxy's
// anim instance plays on an Npc element and sends its start once (`NpcMontage`: the element, the mesh component's
// name, the montage, its section, rate and position); it is a start, not a stream, and the copy plays it out with its
// own animation. CLIENT: the copy plays that montage on the named component (Montage_Play, then its section), and a
// start the copy's own graph made is stopped, so the host's decisions are the only ones shown. Classes whose montages
// already cross on a lane of their own are left out on both sides (kOwnLane in the .cpp), and so is a class whose copy is
// parked (coop/creatures/npc_mirror_brain), whose montages cross with its shows (coop/creatures/creature_show_host).
#pragma once

namespace coop::net {
class Session;
struct NpcMontagePayload;
}  // namespace coop::net

namespace coop::npc_montage_relay {

void Install(coop::net::Session* session);

// Installs the hook once the function resolves (retried each tick until it latches), then sends (HOST) or stops
// (CLIENT) the starts noted since the last tick. Game thread.
void Tick();

// CLIENT: the host's montage start, played on the copy. Game thread (event_feed drain).
void OnReliable(const coop::net::NpcMontagePayload& p);

void OnDisconnect();

}  // namespace coop::npc_montage_relay
