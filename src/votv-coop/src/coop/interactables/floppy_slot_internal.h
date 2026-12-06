// coop/interactables/floppy_slot_internal.h -- IMPLEMENTATION-PRIVATE (src tree, not include/): the floppy_slot_sync
// helpers the fork's slot swap (floppy_slot_swap.cpp) shares, defined in floppy_slot_sync.cpp's internal namespace, and the
// swap's own entry points. Game thread.

#pragma once

#include "coop/net/session.h"
#include "ue_wrap/devices/floppy_slot.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace coop::floppy_slot_sync {
namespace internal {

namespace FS = ue_wrap::floppy_slot;

struct Slot {
    FS::Scalars st;
    FS::Content c;
};

extern std::atomic<coop::net::Session*> g_session;
extern std::map<uint32_t, uint64_t> g_shadow;
uint64_t NowMs();
size_t ReadDevices(FS::DeviceKind kind, std::vector<void*>& out);
FS::DigestScope ScopeOf(FS::DeviceKind kind);
uint32_t ShadowKey(FS::DeviceKind kind, size_t index);
bool ApplySlot(FS::DeviceKind kind, size_t index, void* device, const Slot& s);
void HostBroadcastOne(coop::net::Session* s, FS::DeviceKind kind, size_t index, void* device);
void ClientClaim(coop::net::Session* s, FS::DeviceKind kind, size_t index, void* device);

// ---- floppy_slot_swap.cpp ----
// HOST: a claim for a slot another disc holds, or one claims already wait on, goes behind them (never over them): the
// holder is ejected by the game's own eject and the claim takes the slot after it. True when it was queued.
bool QueueBehindHolder(FS::DeviceKind kind, size_t index, bool held, const std::wstring& prevKey, const std::wstring& inKey,
                       Slot& in, uint8_t senderSlot);
// HOST, each tick: the queued claims, each once its holder is out.
void TickSwaps(coop::net::Session* s);
// CLIENT: this peer's own insert the poll has not reported yet, under a canonical naming another disc: the disc's actor is
// gone, so written over it would be gone for good. Its claim goes first (the host's answer is what lands). True if it did.
bool ClaimsFirst(FS::DeviceKind kind, size_t index, void* device, const Slot& prev, const Slot& in);
// The session ended.
void ResetSwaps();

}  // namespace internal
}  // namespace coop::floppy_slot_sync
