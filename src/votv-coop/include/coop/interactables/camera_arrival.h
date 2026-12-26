// coop/interactables/camera_arrival.h -- a camera came to have the name every peer shares.
//
// The host's word on a camera (its aim, its name, that someone watches it) names it by its key, or a Kerfur Omega's by the
// Omega's element id (interactable_sync::CameraKeyOf). A joiner may hold that word before the camera is here or before the Omega
// is bound, and the lanes keep it. Three moments give a camera its name, and each is told here: a prop copy bound to its element,
// an Omega's copy bound, and the camera's own saveInit, which ends its set-up. The next tick reads the name and hands it to the
// lanes that hold a word for it; with none told, a tick does nothing. CLIENT, game thread.

#pragma once

#include <cstdint>
#include <string>

namespace coop::net { class Session; }

namespace coop::camera_arrival {

void Install(coop::net::Session* session);

void OnPropBound(void* actor);       // coop::remote_prop::RegisterPropMirror
void OnCreatureBound(uint32_t eid);  // a creature's copy, spawned or adopted; one with no camera is nothing here
void OnSaveInit(void* camera);       // the camera's own saveInit ran

void Tick();

// The camera that arrived under `key`, while it lives and still has it; else null.
void* Find(const std::wstring& key);

void OnDisconnect();

}  // namespace coop::camera_arrival
