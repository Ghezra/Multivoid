// coop/net/packet_header.h -- writing and checking the header every datagram starts with
// (PacketHeader, protocol.h). Apart from protocol.h because both sides of the check read the build
// number. Any thread.

#pragma once

#include "coop/net/build_number.h"
#include "coop/net/protocol.h"

#include <cstdint>
#include <cstring>

namespace coop::net {

// Fill a header in place. senderEpoch is the sender's per-process epoch; senderSlot the logical
// origin (direct sends pass their own slot, the relay passes the true origin).
inline void WriteHeader(PacketHeader& h, MsgType type, uint32_t seq,
                        uint32_t senderEpoch, uint8_t senderSlot = 0) {
    h.magic = kMagic;
    h.version = kProtocolVersion;
    h.type = static_cast<uint8_t>(type);
    h.originContext = 0;
    h.seq = seq;
    h.senderEpoch = senderEpoch;
    h.senderSlot = senderSlot;
    // 0 = not stamped. Only the pose stream stamps a state time, right after this call.
    WriteStateTimeMs24(h, 0);
}

// Validate a received buffer as one of ours: enough bytes + magic + version.
// Returns the parsed header fields and true if the header is well-formed.
inline bool ParseHeader(const void* data, int len, MsgType& outType, uint32_t& outSeq,
                        uint32_t& outSenderEpoch, uint8_t& outSenderSlot) {
    if (len < static_cast<int>(sizeof(PacketHeader))) return false;
    PacketHeader h;
    std::memcpy(&h, data, sizeof(h));
    if (h.magic != kMagic || h.version != kProtocolVersion) return false;
    outType = static_cast<MsgType>(h.type);
    outSeq = h.seq;
    outSenderEpoch = h.senderEpoch;
    outSenderSlot = h.senderSlot;
    return true;
}

// Peek the protocol version field WITHOUT requiring kProtocolVersion to
// match. Returns the version (1..65535) if magic matches and the buffer
// is large enough, 0 otherwise. Lets the receiver distinguish "a peer
// talking an older/newer protocol" (recognize + close with a reason
// string) from "random garbage / spoofed packet" (silent drop).
inline uint16_t PeekProtocolVersion(const void* data, int len) {
    if (len < static_cast<int>(sizeof(PacketHeader))) return 0;
    PacketHeader h;
    std::memcpy(&h, data, sizeof(h));
    if (h.magic != kMagic) return 0;
    return h.version;
}

}  // namespace coop::net
