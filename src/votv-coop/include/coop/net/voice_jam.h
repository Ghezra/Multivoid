// coop/net/voice_jam.h -- the voice jam's state, one member of Session (session_voice.cpp reads it). While the host's game runs an event
// the host drops a radio frame where it can still refuse it: one a client sent, before it stores or relays it, and its own, before it is
// sent. The burst's stop marker (no voice in it) passes, so a receiver still ends the burst. `count` is the game's own activeEvents as of
// its last writer's edge (coop/voice/jam stores it on the game thread); the drops are counted on whichever thread dropped. A client never
// drops: the caller asks only on a host, since a client's own event count is not the host's. Any thread.

#pragma once

#include "coop/net/protocol.h"

#include <atomic>
#include <cstdint>

namespace coop::net {

class VoiceJam {
public:
    void SetCount(int32_t n) { count_.store(n, std::memory_order_relaxed); }
    int32_t Count() const { return count_.load(std::memory_order_relaxed); }
    uint32_t Dropped() const { return dropped_.load(std::memory_order_relaxed); }
    // The developer red voice_jam_drops_all: a jam drops every voice frame, not only radio.
    void SetDropsAll(bool all) { dropsAll_.store(all, std::memory_order_relaxed); }

    // [fork] Each slot whose player is in another level (coop/voice/jam_notice): its radio is jammed both ways.
    void SetAway(int slot, bool away) {
        if (slot < 0 || slot >= 64) return;
        const uint64_t bit = 1ull << slot;
        if (away) away_.fetch_or(bit, std::memory_order_relaxed); else away_.fetch_and(~bit, std::memory_order_relaxed);
    }
    bool Away(int slot) const { return slot >= 0 && slot < 64 && (away_.load(std::memory_order_relaxed) & (1ull << slot)) != 0; }
    void ClearAway() { away_.store(0, std::memory_order_relaxed); }
    // A radio frame with a voice in it, sent by or to an away slot: dropped (counted with the jam's drops).
    bool DropsAway(int slot, const VoiceFramePayload& frame) {
        if (frame.opusLen == 0 || (frame.flags & kVoiceFlagStop) != 0 || (frame.flags & kVoiceFlagRadio) == 0) return false;
        if (!Away(slot)) return false;
        dropped_.fetch_add(1, std::memory_order_relaxed);
        return true;
    }
    // The receivers an away slot's radio frame must not reach: the away slots, as a mask (radio frames only).
    uint64_t AwayMaskFor(const VoiceFramePayload& frame) const {
        return (frame.flags & kVoiceFlagRadio) != 0 ? away_.load(std::memory_order_relaxed) : 0ull;
    }

    // Whether the jam drops this frame (one with a voice in it, while the count is above zero); counts the drop.
    bool Drops(const VoiceFramePayload& frame) {
        if (frame.opusLen == 0 || (frame.flags & kVoiceFlagStop) != 0) return false;
        if (count_.load(std::memory_order_relaxed) <= 0) return false;
        if ((frame.flags & kVoiceFlagRadio) == 0 && !dropsAll_.load(std::memory_order_relaxed)) return false;
        dropped_.fetch_add(1, std::memory_order_relaxed);
        return true;
    }

private:
    std::atomic<int32_t> count_{0};
    std::atomic<uint32_t> dropped_{0};
    std::atomic<bool> dropsAll_{false};
    std::atomic<uint64_t> away_{0};
};

}  // namespace coop::net
