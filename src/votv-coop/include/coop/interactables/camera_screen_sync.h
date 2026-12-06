// coop/interactables/camera_screen_sync.h -- a security camera's name, and the camera a TV shows, are the host's.
//
// A camera's name (`cameraName`) is written by the laptop's camera slot when its name box is committed, and a TV
// shows a camera through its interface's search box: bindCamera(name) finds the camera of that name and setAsSecurity
// turns the TV to it. Each ran on its own machine alone, so a renamed camera kept its old name on the others and a TV
// showed its camera on its own machine alone (Ghezra/Multivoid issue 54). Both are the host's, on CameraNameAsk/State
// and TvCameraAsk/State:

//   CLIENT -- its own rename is cancelled at the name box's commit, and its TV pick at bindCamera and the setAsSecurity
//             after it; the name, or the TV's camera, is asked of the host.
//   HOST   -- serves each sender's asks from its own queues at a bounded rate, judges a rename's reach from the screen
//             device the camera slots are on (camera_toggle_intent::JudgeAtScreen) and a pick's from the TV (a sender
//             with no body yet waits), writes the name or binds its TV, and sends it to every player; a refusal is
//             counted and answered with the host's name or TV, to the asker alone. After its own change it sends it,
//             and every name and TV changed this session to a joiner. Each second it names to every client any camera
//             whose name they were not told, its game-given default `CAM_<n>` too (numbered by each machine's own
//             list, so a camera made after a join, an Omega turned on, was apart).
//   CLIENT -- writes the host's name, or binds its own TV to its own copy of the camera by that copy's name.
// Game thread.

#pragma once

#include <cstdint>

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

void OnDisconnect();

}  // namespace coop::camera_screen_sync
