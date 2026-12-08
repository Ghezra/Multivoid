// coop/creatures/walker_gaze_host.h -- the host combines client visibility levels with its own view.

#pragma once

#include <cstdint>

namespace coop::net {
class Session;
struct WalkerSeenPayload;
}  // namespace coop::net

namespace coop::walker_gaze_host {

// Subscribe to walker lifetime and player life events. Game thread.
void Install(coop::net::Session& session);

// Validate and apply one client's level for an active walker. Game thread.
void OnSeen(const coop::net::WalkerSeenPayload& p, uint8_t senderSlot);

// The mannequin drill's read of a client's admitted level. Game thread.
bool SeenBy(void* walker, uint8_t slot);
uint32_t GazeReads(void* walker);

// Clear the departing client's level from every active walker. Game thread.
void OnPeerLeft(uint8_t slot);

// Clear all levels and disarm the gaze hooks. Game thread.
void OnDisconnect();

}  // namespace coop::walker_gaze_host
