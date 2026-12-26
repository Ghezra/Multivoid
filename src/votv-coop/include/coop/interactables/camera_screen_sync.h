// coop/interactables/camera_screen_sync.h -- a security camera's name, and the camera a TV shows, are the host's.
//
// The laptop's camera slot writes a camera's `cameraName` at its name box's commit; a TV's search box shows a camera by
// bindCamera(name) and setAsSecurity. Each ran on its own machine alone, so a rename and a TV's camera stayed local
// (Ghezra/Multivoid issue 54). Both are the host's, on CameraNameAsk/State and TvCameraAsk/State:
//   CLIENT -- its rename is cancelled at the commit and its TV pick at bindCamera and setAsSecurity, and asked of the host.
//   HOST   -- serves each sender's queue at a bounded rate; judges a rename's reach from the camera slots' screen
//             (camera_toggle_intent::JudgeAtScreen) and a pick's from the TV (a sender with no body yet waits); writes the
//             name or binds its TV and sends it to every player. A refusal is counted and answered with the host's name or
//             TV, to the asker alone. It sends its own changes, every change of the session to a joiner, and each second any
//             camera's name a client was not told, its default `CAM_<n>` too (numbered per machine, so a camera made after a
//             join was apart).
//   CLIENT -- writes the host's name, or binds its own TV to its own copy of the camera by that copy's name.
// Game thread.

#pragma once

#include <cstdint>
#include <string>

namespace coop::net {
class Session;
struct CameraNamePayload;
struct TvCameraPayload;
}  // namespace coop::net

namespace coop::camera_screen_sync {

void Install(coop::net::Session* session);
void Tick();

void OnNameAsk(int senderSlot, const coop::net::CameraNamePayload& p);  // HOST
void OnNameState(const coop::net::CameraNamePayload& p);                // CLIENT
void OnTvAsk(int senderSlot, const coop::net::TvCameraPayload& p);      // HOST
void OnTvState(const coop::net::TvCameraPayload& p);                    // CLIENT

// HOST: slot `slot`'s connect replay: every camera renamed and every TV bound this session, to it alone.
void SendJoinSnapshotForSlot(int slot);

// CLIENT: a camera came to be named here (coop/interactables/camera_arrival): the host's word kept for it lands.
void OnCameraNamed(const std::wstring& key, void* camera);

void OnDisconnect();

}  // namespace coop::camera_screen_sync
