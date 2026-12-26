// coop/interactables/camera_aim_sync.h -- a security camera points where the player turning it pointed it, on every peer.
//
// A camera's aim is three targets, `rot_x`, `rot_y` and `zoom`, which setAngle and addAngle (the laptop's controls)
// write and move() turns the head and the lens toward; each machine turned its own copy only (Ghezra/Multivoid issue
// 60). The aim is the host's, on CameraAimAsk and CameraAimState:
//   CLIENT -- its own turn is cancelled on its copy at setAngle or addAngle, and the aim it would have left is asked of
//             the host, at most ten times a second while it turns.
//   HOST   -- serves each sender's asks from its own queue at a bounded rate, judges its reach from the screen device the
//             controls are on (camera_toggle_intent::JudgeAtScreen; a sender with no body yet waits), writes the aim on
//             its camera and runs move(), and tells every client at most ten times a second, a joiner every camera
//             turned. A refused ask is counted and answered with the host's aim, to the asker alone.
//   CLIENT -- writes the host's aim and runs move(). Game thread.

#pragma once

#include <string>

namespace coop::net {
class Session;
struct CameraAimPayload;
}  // namespace coop::net

namespace coop::camera_aim_sync {

void Install(coop::net::Session* session);
void Tick();

void OnAsk(int senderSlot, const coop::net::CameraAimPayload& p);  // HOST
void OnState(const coop::net::CameraAimPayload& p);                // CLIENT

// HOST: slot `slot`'s connect replay: every camera turned this session, to it alone.
void SendJoinSnapshotForSlot(int slot);

// CLIENT: a camera came to be named here (coop/interactables/camera_arrival): the host's word kept for it lands.
void OnCameraNamed(const std::wstring& key, void* camera);

void OnDisconnect();

}  // namespace coop::camera_aim_sync
