// coop/interactables/floppy_slot_swap.cpp -- two discs for one slot (Ghezra/Multivoid's, beside upstream's
// floppy_slot_sync): see floppy_slot_internal.h.

#include "floppy_slot_internal.h"   // co-located private header

#include "coop/net/session.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/devices/laptop.h"
#include "ue_wrap/devices/serverbox.h"

#include <deque>
#include <unordered_map>
#include <utility>

namespace coop::floppy_slot_sync {
namespace internal {
namespace {

namespace R = ue_wrap::reflection;

// HOST: the claims waiting for a slot another disc holds. Two players can fill one slot inside a poll, and the disc of
// whichever came second lives only in its claim, as its insert destroyed the actor. So neither is written over the
// other: the game's own eject brings the holder out, and the claim takes the slot once that eject has read the fields
// its deferred spawn needs.
struct SlotSwap {
    FS::DeviceKind kind = FS::DeviceKind::ServerBox;
    uint8_t index = 0;
    std::deque<Slot> waiting;
    uint64_t ejectedAt = 0;
};
std::unordered_map<uint32_t, SlotSwap> g_swaps;
constexpr uint64_t kEjectSettleMs = 2500;  // the box's out-timeline runs about a second before its spawn

bool EjectHolder(FS::DeviceKind kind, void* device) {
    if (kind == FS::DeviceKind::Laptop) return ue_wrap::laptop::CallEjectDisc();
    return ue_wrap::serverbox::EnsureResolved() && ue_wrap::serverbox::CallEjectFloppy(device);
}

}  // namespace

bool QueueBehindHolder(FS::DeviceKind kind, size_t index, bool held, const std::wstring& prevKey, const std::wstring& inKey,
                       Slot& in, uint8_t senderSlot) {
    const uint32_t swapKey = ShadowKey(kind, index);
    if (in.st.floppyType < 0 || !((held && prevKey != inKey) || g_swaps.count(swapKey))) return false;
    SlotSwap& w = g_swaps[swapKey];
    w.kind = kind;
    w.index = static_cast<uint8_t>(index);
    w.waiting.push_back(std::move(in));
    UE_LOGI("floppy_slot_sync: swap on device %u -- a claim from slot %u (key '%ls') names another disc than the "
            "holder (key '%ls'), which comes out", static_cast<unsigned>(index), static_cast<unsigned>(senderSlot),
            inKey.c_str(), prevKey.c_str());
    return true;
}

void TickSwaps(coop::net::Session* s) {
    if (g_swaps.empty()) return;
    const uint64_t now = NowMs();
    for (auto it = g_swaps.begin(); it != g_swaps.end();) {
        SlotSwap& w = it->second;
        std::vector<void*> devices;
        const size_t n = ReadDevices(w.kind, devices);
        void* device = w.index < n ? devices[w.index] : nullptr;
        if (!device || !R::IsLive(device)) {
            UE_LOGW("floppy_slot_sync: device %u is gone with %zu claim(s) waiting on it -- dropped",
                    static_cast<unsigned>(w.index), w.waiting.size());
            it = g_swaps.erase(it);
            continue;
        }
        if (now < w.ejectedAt + kEjectSettleMs) {
            ++it;
            continue;
        }
        FS::Scalars st{};
        const bool occupied = FS::ReadScalars(w.kind, device, st) && st.floppyType >= 0;
        if (occupied) {
            EjectHolder(w.kind, device);
            w.ejectedAt = now;
            UE_LOGI("floppy_slot_sync: swap on device %u -- ejecting the holder, %zu claim(s) waiting",
                    static_cast<unsigned>(w.index), w.waiting.size());
            ++it;
            continue;
        }
        const Slot next = std::move(w.waiting.front());
        w.waiting.pop_front();
        ApplySlot(w.kind, w.index, device, next);
        UE_LOGI("floppy_slot_sync: swap on device %u -- the claim took the slot (key '%ls')",
                static_cast<unsigned>(w.index), FS::ObjectDataKey(next.c.objectData).c_str());
        HostBroadcastOne(s, w.kind, w.index, device);
        if (w.waiting.empty()) {
            it = g_swaps.erase(it);
        } else {
            w.ejectedAt = 0;
            ++it;
        }
    }
}

bool ClaimsFirst(FS::DeviceKind kind, size_t index, void* device, const Slot& prev, const Slot& in) {
    if (FS::ObjectDataKey(prev.c.objectData) == FS::ObjectDataKey(in.c.objectData)) return false;
    uint64_t digest = 0;
    const auto shadow = g_shadow.find(ShadowKey(kind, index));
    if (shadow == g_shadow.end() || !FS::ReadDigest(kind, device, digest, ScopeOf(kind)) || digest == shadow->second)
        return false;
    UE_LOGI("floppy_slot_sync: swap on device %u -- this peer's unreported disc claims before the canonical lands",
            static_cast<unsigned>(index));
    ClientClaim(g_session.load(std::memory_order_acquire), kind, index, device);
    return true;
}

void ResetSwaps() { g_swaps.clear(); }

}  // namespace internal
}  // namespace coop::floppy_slot_sync
