// coop/dispatch/event_dispatch_fork_props.cpp -- the fork's prop and item kinds, a family of event_feed's dispatch: each case checks its way, its
// exact length and its fields, then hands the message to its lane. The kinds and their lanes are Ghezra/Multivoid's;
// upstream's prop kinds are event_dispatch_prop_drive's. A kind this family does not name returns false, so event_feed
// tries the next family.

#include "event_dispatch.h"  // co-located private header

#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/net/wire_key_util.h"
#include "coop/props/bucket_sync.h"   // a bucket's fill and pour asks, the host's
#include "coop/props/open_container_sync.h"
#include "coop/props/doll_sync.h"
#include "coop/props/paper_draw_sync.h"
#include "coop/props/prop_fire_sync.h"
#include "coop/props/fishing_sync.h"  // a fishing rod's line, bait and catch, every player's
#include "coop/props/arir_gun_sync.h"  // an arir gun's beam, every player's
#include "coop/props/soap_sync.h"         // a soap bar's uses, the host's
#include "coop/props/bucket_pour.h"
#include "coop/world/build_sync.h"
#include "coop/props/wire_sync.h"  // a wire, its circuit and its parts, the host's
#include "coop/props/joint_sync.h"  // a weld, a strut and a glue point, the host's
#include "coop/props/photo_sync.h"  // a printed photo's picture, the host's save's
#include "coop/props/tape_sync.h"   // a tape's repair, the host's
#include "coop/props/prop_rest_sync.h"
#include "coop/world/whiteboard_sync.h"
#include "coop/props/flame_sync.h"
#include "coop/voice/repeater_voice.h"
#include "coop/world/dig_sync.h"

#include "ue_wrap/core/log.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <unordered_set>

namespace coop::event_feed {

namespace {

// Every fishing message the dispatcher drops (the wrong way, the wrong length or out of range), one counter.
void DropFish(const net::Session::ReliableMessage& msg) {
    static uint64_t s_dropped = 0;
    const uint64_t n = ++s_dropped;
    if ((n & (n - 1)) == 0)
        UE_LOGW("event_feed: a fishing message dropped (the wrong way, of %zu bytes or out of range), from slot %d: %llu so far",
                static_cast<size_t>(msg.payloadLen), msg.senderPeerSlot, static_cast<unsigned long long>(n));
}

// A printed model's bounds in whole centimetres, as a stand-in box is built from them: a half extent from 0 to 40 m and a
// centre within 40 m either side of the mesh's origin. A box past that would be a physics body of a size no print has.
// The way a fork lane's kind may come (none is in the host relay's list, so a client hears it from the host alone): a
// client's ask to the host, from a client's slot; the host's word to a client, from slot 0; or either. A message the
// other way, or from a slot the way does not name, is dropped and said once a kind.
bool ToHost(const net::Session& s, const net::Session::ReliableMessage& m) {
    return s.role() == net::Role::Host && m.senderPeerSlot > 0 && m.senderPeerSlot < static_cast<int>(net::kMaxPeers);
}
bool ToClient(const net::Session& s, const net::Session::ReliableMessage& m) {
    return s.role() == net::Role::Client && m.senderPeerSlot == 0;
}
bool EitherWay(const net::Session& s, const net::Session::ReliableMessage& m) { return ToHost(s, m) || ToClient(s, m); }
void DropWay(const net::Session::ReliableMessage& m) {
    static std::unordered_set<uint16_t> s_said;
    if (s_said.insert(static_cast<uint16_t>(m.kind)).second)
        UE_LOGW("event_feed: kind %u the wrong way or from slot %d -- dropping (said once a kind)",
                static_cast<unsigned>(m.kind), m.senderPeerSlot);
}

}  // namespace

bool HandleForkPropEvent(net::Session& session, const net::Session::ReliableMessage& msg) {
    switch (msg.kind) {
    case net::ReliableKind::FishAsk:
    case net::ReliableKind::FishState: {
        // FishAsk CLIENT->HOST, FishState HOST->ALL (coop/props/fishing_sync). Exact length, fields checked by the lane.
        const bool ask = msg.kind == net::ReliableKind::FishAsk;
        net::FishPayload p{};
        if (ask != (session.role() == net::Role::Host) || msg.payloadLen != sizeof(net::FishPayload)) {
            DropFish(msg);
            break;
        }
        std::memcpy(&p, msg.payload, sizeof(p));
        if (!::coop::fishing_sync::WellFormed(ask, p)) {
            DropFish(msg);
            break;
        }
        if (ask) ::coop::fishing_sync::OnAsk(msg.senderPeerSlot, p);
        else ::coop::fishing_sync::OnState(p);
        break;
    }
    case net::ReliableKind::BucketPourAsk: {
        // CLIENT->HOST (coop/props/bucket_pour). Exact length.
        net::BucketPourAskPayload p{};
        if (session.role() != net::Role::Host || msg.payloadLen != sizeof(p)) {
            UE_LOGW("event_feed: a bucket pour the wrong way or of %zu bytes from slot %d -- dropping",
                    static_cast<size_t>(msg.payloadLen), msg.senderPeerSlot);
            break;
        }
        std::memcpy(&p, msg.payload, sizeof(p));
        if (p.eid == 0 || p.count == 0 || p.count > net::kBucketPourMaxBlobs) {
            UE_LOGW("event_feed: a bucket pour malformed -- dropping");
            break;
        }
        ::coop::bucket_pour::OnAsk(msg.senderPeerSlot, p);
        break;
    }
    case net::ReliableKind::DigAsk: {
        // CLIENT->HOST a dirt hole its player dug (coop/world/dig_sync).
        if (session.role() != net::Role::Host || msg.payloadLen != sizeof(net::DigAskPayload)) {
            UE_LOGW("event_feed: a dig ask the wrong way or of %zu bytes from slot %d -- dropping",
                    static_cast<size_t>(msg.payloadLen), msg.senderPeerSlot);
            break;
        }
        net::DigAskPayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z) || !std::isfinite(p.pitch) ||
            !std::isfinite(p.yaw) || !std::isfinite(p.roll) || std::fabs(p.x) > net::kMaxCoord ||
            std::fabs(p.y) > net::kMaxCoord || std::fabs(p.z) > net::kMaxCoord) {
            UE_LOGW("event_feed: a dig ask out of range from slot %d -- dropping", msg.senderPeerSlot);
            break;
        }
        ::coop::dig_sync::OnAsk(msg.senderPeerSlot, p);
        break;
    }
    case net::ReliableKind::ArirGun: {
        if (!EitherWay(session, msg)) { DropWay(msg); break; }
        // CLIENT->HOST its arir gun, HOST->ALL a player's (coop/props/arir_gun_sync).
        if (msg.payloadLen != sizeof(net::ArirGunPayload)) break;
        net::ArirGunPayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        ::coop::arir_gun_sync::OnState(msg.senderPeerSlot, p);
        break;
    }
    case net::ReliableKind::FlameState: {
        if (!EitherWay(session, msg)) { DropWay(msg); break; }
        // CLIENT->HOST its flame, HOST->ALL a player's (coop/props/flame_sync).
        if (msg.payloadLen != sizeof(net::FlameStatePayload)) break;
        net::FlameStatePayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        ::coop::flame_sync::OnState(msg.senderPeerSlot, p);
        break;
    }
    case net::ReliableKind::RepeaterCue: {
        if (!EitherWay(session, msg)) { DropWay(msg); break; }
        // CLIENT->HOST its use of a mic repeater, HOST->ALL a player's (coop/voice/repeater_voice).
        if (msg.payloadLen != sizeof(net::RepeaterCuePayload)) break;
        net::RepeaterCuePayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        ::coop::voice::repeater_voice::OnCue(msg.senderPeerSlot, p);
        break;
    }
    case net::ReliableKind::RepeaterFrame: {
        if (!EitherWay(session, msg)) { DropWay(msg); break; }
        // CLIENT->HOST its recording's frames, HOST->ALL the recorder's (coop/voice/repeater_voice).
        if (msg.payloadLen != sizeof(net::RepeaterFramePayload)) break;
        net::RepeaterFramePayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        ::coop::voice::repeater_voice::OnFrame(msg.senderPeerSlot, p);
        break;
    }
    case net::ReliableKind::CrankCue: {
        if (!EitherWay(session, msg)) { DropWay(msg); break; }
        // CLIENT->HOST its crank, HOST->ALL a player's (coop/props/flame_sync).
        if (msg.payloadLen != sizeof(net::CrankCuePayload)) break;
        net::CrankCuePayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        ::coop::flame_sync::OnCrank(msg.senderPeerSlot, p);
        break;
    }
    case net::ReliableKind::DigHole: {
        if (!EitherWay(session, msg)) { DropWay(msg); break; }
        // HOST->ALL a dirt hole there or gone; CLIENT->HOST a hole's copy it filled (coop/world/dig_sync).
        if (msg.payloadLen != sizeof(net::DigHolePayload)) {
            UE_LOGW("event_feed: a dirt hole of %zu bytes from slot %d -- dropping",
                    static_cast<size_t>(msg.payloadLen), msg.senderPeerSlot);
            break;
        }
        net::DigHolePayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z) || !std::isfinite(p.pitch) ||
            !std::isfinite(p.yaw) || !std::isfinite(p.roll) || std::fabs(p.x) > net::kMaxCoord ||
            std::fabs(p.y) > net::kMaxCoord || std::fabs(p.z) > net::kMaxCoord)
            break;
        ::coop::dig_sync::OnHole(msg.senderPeerSlot, p);
        break;
    }
    case net::ReliableKind::SoapUseAsk:
    case net::ReliableKind::SoapCount: {
        // CLIENT->HOST a use of a soap bar; HOST->ALL its count (coop/props/soap_sync).
        const bool ask = msg.kind == net::ReliableKind::SoapUseAsk;
        if ((session.role() == net::Role::Host) != ask || msg.payloadLen != sizeof(net::SoapCountPayload)) {
            UE_LOGW("event_feed: a soap bar row the wrong way or of %zu bytes from slot %d -- dropping",
                    static_cast<size_t>(msg.payloadLen), msg.senderPeerSlot);
            break;
        }
        net::SoapCountPayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        if (ask) ::coop::soap_sync::OnAsk(msg.senderPeerSlot, p);
        else ::coop::soap_sync::OnCount(p);
        break;
    }
    case net::ReliableKind::BucketFillAsk: {
        // CLIENT->HOST (coop/props/bucket_sync). Exact length.
        net::BucketFillAskPayload p{};
        if (session.role() != net::Role::Host || msg.payloadLen != sizeof(p)) {
            UE_LOGW("event_feed: a bucket fill the wrong way or of %zu bytes from slot %d -- dropping",
                    static_cast<size_t>(msg.payloadLen), msg.senderPeerSlot);
            break;
        }
        std::memcpy(&p, msg.payload, sizeof(p));
        if (p.eid == 0 || !std::isfinite(p.level) || p.level < 0.f || p.level > 1000.f) {
            UE_LOGW("event_feed: a bucket fill malformed -- dropping");
            break;
        }
        ::coop::bucket_sync::OnFillAsk(msg.senderPeerSlot, p.eid, p.level);
        break;
    }
    case net::ReliableKind::BoardImage: {
        if (!EitherWay(session, msg)) { DropWay(msg); break; }
        // CLIENT->HOST a board's finished picture, HOST->ALL the world's (coop/world/whiteboard_sync); the host also
        // relays its own. Chunked, exact part fields; the lane reassembles.
        if (msg.payloadLen != sizeof(net::BlobChunkPayload)) {
            UE_LOGW("event_feed: a board picture part of %zu bytes from slot %d -- dropping",
                    static_cast<size_t>(msg.payloadLen), msg.senderPeerSlot);
            break;
        }
        net::BlobChunkPayload chunk{};
        std::memcpy(&chunk, msg.payload, sizeof(chunk));
        ::coop::whiteboard_sync::OnChunk(chunk, msg.senderPeerSlot);
        break;
    }
    case net::ReliableKind::DollPose: {
        if (!EitherWay(session, msg)) { DropWay(msg); break; }
        // HOST->ALL a bunny doll's place, CLIENT->HOST a drag (coop/props/doll_sync). Exact length.
        if (msg.payloadLen != sizeof(net::DollPosePayload)) break;
        net::DollPosePayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        ::coop::doll_sync::OnPose(p, msg.senderPeerSlot);
        break;
    }
    case net::ReliableKind::PaperImage: {
        if (!EitherWay(session, msg)) { DropWay(msg); break; }
        // CLIENT->HOST a paper's finished drawing, HOST->ALL the world's (coop/props/paper_draw_sync). Chunked.
        if (msg.payloadLen != sizeof(net::BlobChunkPayload)) break;
        net::BlobChunkPayload chunk{};
        std::memcpy(&chunk, msg.payload, sizeof(chunk));
        ::coop::paper_draw_sync::OnChunk(chunk, msg.senderPeerSlot);
        break;
    }
    case net::ReliableKind::PropFireState:
    case net::ReliableKind::PropFireRequest: {
        // PropFireState HOST->ALL, PropFireRequest CLIENT->HOST.
        const bool request = msg.kind == net::ReliableKind::PropFireRequest;
        if (request != (session.role() == net::Role::Host)) {
            UE_LOGW("event_feed: a prop fire message the wrong way from slot %d -- dropping", msg.senderPeerSlot);
            break;
        }
        if (msg.payloadLen != sizeof(net::PropFirePayload)) {
            UE_LOGW("event_feed: prop fire payload of %zu bytes, not %zu",
                    static_cast<size_t>(msg.payloadLen), sizeof(net::PropFirePayload));
            break;
        }
        net::PropFirePayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        if (p.burning > 1 || !std::isfinite(p.fuel) || !std::isfinite(p.fuelSpeed)) {
            UE_LOGW("event_feed: prop fire message malformed -- dropping");
            break;
        }
        if (request) ::coop::prop_fire_sync::OnRequest(msg.senderPeerSlot, p);
        else ::coop::prop_fire_sync::OnState(p);
        break;
    }
    case net::ReliableKind::BuildState:
    case net::ReliableKind::BuildIntent: {
        // BuildState HOST->ALL, BuildIntent CLIENT->HOST; both chunked blobs.
        const bool intent = msg.kind == net::ReliableKind::BuildIntent;
        if (intent != (session.role() == net::Role::Host)) {
            UE_LOGW("event_feed: a built piece's message the wrong way from slot %d -- dropping", msg.senderPeerSlot);
            break;
        }
        if (msg.payloadLen != sizeof(net::BlobChunkPayload)) break;
        net::BlobChunkPayload c{};
        std::memcpy(&c, msg.payload, sizeof(c));
        if (intent) ::coop::build_sync::OnIntentChunk(c, msg.senderPeerSlot);
        else ::coop::build_sync::OnStateChunk(c, msg.senderPeerSlot);
        break;
    }
    case net::ReliableKind::PropRestQuery:
    case net::ReliableKind::PropRestPose: {
        // PropRestQuery CLIENT->HOST, PropRestPose HOST->CLIENT (coop/props/prop_rest_sync). Exact length, counts bounded,
        // every float finite and in bounds.
        const bool query = msg.kind == net::ReliableKind::PropRestQuery;
        const size_t want = query ? sizeof(net::PropRestQueryPayload) : sizeof(net::PropRestPosePayload);
        if (query != (session.role() == net::Role::Host) || msg.payloadLen != want) {
            UE_LOGW("event_feed: a prop rest message the wrong way or the wrong length from slot %d -- dropping",
                    msg.senderPeerSlot);
            break;
        }
        if (query) {
            net::PropRestQueryPayload p{};
            std::memcpy(&p, msg.payload, sizeof(p));
            if (p.count == 0 || p.count > net::kPropRestQueryMax) break;
            ::coop::prop_rest_sync::OnQuery(msg.senderPeerSlot, p);
        } else {
            net::PropRestPosePayload p{};
            std::memcpy(&p, msg.payload, sizeof(p));
            if (p.count == 0 || p.count > net::kPropRestPoseMax) break;
            bool ok = true;
            for (int i = 0; i < p.count; ++i)
                for (const float v : p.rows[i].loc) ok = ok && std::isfinite(v) && std::fabs(v) <= net::kMaxCoord;
            if (!ok) {
                UE_LOGW("event_feed: PropRestPose with a place non-finite or out of bounds -- dropping");
                break;
            }
            ::coop::prop_rest_sync::OnPose(p);
        }
        break;
    }
    case net::ReliableKind::OpenContainerState: {
        // HOST->ALL an open container's glued props (coop/props/open_container_sync). Exact length, a count it can hold.
        if (session.role() != net::Role::Client || msg.payloadLen != sizeof(net::OpenContainerStatePayload)) break;
        net::OpenContainerStatePayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        if (!p.containerEid || p.count > net::kOpenContainerItems) break;
        ::coop::open_container_sync::OnState(p);
        break;
    }
    case net::ReliableKind::WireAsk: {
        // CLIENT->HOST a wire its player drew (coop/props/wire_sync).
        if (session.role() != net::Role::Host || msg.payloadLen != sizeof(net::WireAskPayload)) break;
        net::WireAskPayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        ::coop::wire_sync::OnAsk(msg.senderPeerSlot, p);
        break;
    }
    case net::ReliableKind::WireBorn: {
        // HOST->ALL a wire the host's world has (coop/props/wire_sync).
        if (session.role() != net::Role::Client || msg.payloadLen != sizeof(net::WireBornPayload)) break;
        net::WireBornPayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        ::coop::wire_sync::OnBorn(msg.senderPeerSlot, p);
        break;
    }
    case net::ReliableKind::WireCut: {
        if (!EitherWay(session, msg)) { DropWay(msg); break; }
        // CLIENT->HOST a cut, HOST->ALL a wire lost (coop/props/wire_sync).
        if (msg.payloadLen != sizeof(net::WireCutPayload)) break;
        net::WireCutPayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        ::coop::wire_sync::OnCut(msg.senderPeerSlot, p);
        break;
    }
    case net::ReliableKind::WirePulse: {
        // CLIENT->HOST a spark, a held spark, a button press or a switch flip (coop/props/wire_sync).
        if (session.role() != net::Role::Host || msg.payloadLen != sizeof(net::WirePulsePayload)) break;
        net::WirePulsePayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        ::coop::wire_sync::OnPulse(msg.senderPeerSlot, p);
        break;
    }
    case net::ReliableKind::WirePower: {
        // HOST->ALL wire parts on or off (coop/props/wire_sync).
        if (session.role() != net::Role::Client || msg.payloadLen != sizeof(net::WirePowerPayload)) break;
        net::WirePowerPayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        ::coop::wire_sync::OnPower(msg.senderPeerSlot, p);
        break;
    }
    case net::ReliableKind::WireSwitchState: {
        // HOST->ALL a wire switch's `active` (coop/props/wire_sync).
        if (session.role() != net::Role::Client || msg.payloadLen != sizeof(net::PropSwitchPayload)) break;
        net::PropSwitchPayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        ::coop::wire_sync::OnSwitchState(msg.senderPeerSlot, p);
        break;
    }
    case net::ReliableKind::WeldAsk: {
        // CLIENT->HOST a weld its player made (coop/props/joint_sync).
        if (session.role() != net::Role::Host || msg.payloadLen != sizeof(net::WeldAskPayload)) break;
        net::WeldAskPayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        ::coop::joint_sync::OnWeldAsk(msg.senderPeerSlot, p);
        break;
    }
    case net::ReliableKind::WeldBorn: {
        // HOST->ALL a weld the host's world made (coop/props/joint_sync).
        if (session.role() != net::Role::Client || msg.payloadLen != sizeof(net::WeldBornPayload)) break;
        net::WeldBornPayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        ::coop::joint_sync::OnWeldBorn(msg.senderPeerSlot, p);
        break;
    }
    case net::ReliableKind::GstAsk: {
        // CLIENT->HOST a strut its player set (coop/props/joint_sync).
        if (session.role() != net::Role::Host || msg.payloadLen != sizeof(net::GstAskPayload)) break;
        net::GstAskPayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        ::coop::joint_sync::OnGstAsk(msg.senderPeerSlot, p);
        break;
    }
    case net::ReliableKind::GstTie: {
        // HOST->ALL a strut's ends (coop/props/joint_sync).
        if (session.role() != net::Role::Client || msg.payloadLen != sizeof(net::GstTiePayload)) break;
        net::GstTiePayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        ::coop::joint_sync::OnGstTie(msg.senderPeerSlot, p);
        break;
    }
    case net::ReliableKind::GlueAsk: {
        // CLIENT->HOST a glue point its player's bottle left on a prop (coop/props/joint_sync).
        if (session.role() != net::Role::Host || msg.payloadLen != sizeof(net::GlueBornPayload)) break;
        net::GlueBornPayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        ::coop::joint_sync::OnGlueAsk(msg.senderPeerSlot, p);
        break;
    }
    case net::ReliableKind::GlueBorn: {
        // HOST->ALL a glue point on a prop (coop/props/joint_sync).
        if (session.role() != net::Role::Client || msg.payloadLen != sizeof(net::GlueBornPayload)) break;
        net::GlueBornPayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        ::coop::joint_sync::OnGlueBorn(msg.senderPeerSlot, p);
        break;
    }
    case net::ReliableKind::PhotoImage: {
        if (!EitherWay(session, msg)) { DropWay(msg); break; }
        // Both ways, chunked (coop/props/photo_sync); the handler checks each op's direction.
        if (msg.payloadLen != sizeof(net::BlobChunkPayload)) {
            UE_LOGW("event_feed: PhotoImage payload too short (%zu < %zu)", static_cast<size_t>(msg.payloadLen),
                    sizeof(net::BlobChunkPayload));
            break;
        }
        net::BlobChunkPayload chunk{};
        std::memcpy(&chunk, msg.payload, sizeof(chunk));
        ::coop::photo_sync::OnChunk(session, chunk, msg.senderPeerSlot);
        break;
    }
    case net::ReliableKind::TapeAsk: {
        // CLIENT->HOST (coop/props/tape_sync): exact length, a client's slot, the prop and the ask's number named.
        net::TapeAskPayload p{};
        if (session.role() != net::Role::Host || msg.payloadLen != sizeof(p) || msg.senderPeerSlot <= 0 ||
            msg.senderPeerSlot >= static_cast<int>(net::kMaxPeers)) {
            UE_LOGW("event_feed: a tape ask the wrong way or of %zu bytes from slot %d -- dropping",
                    static_cast<size_t>(msg.payloadLen), msg.senderPeerSlot);
            break;
        }
        std::memcpy(&p, msg.payload, sizeof(p));
        if (p.prop == 0 || p.seq == 0) {
            UE_LOGW("event_feed: a tape ask malformed from slot %d -- dropping", msg.senderPeerSlot);
            break;
        }
        ::coop::tape_sync::OnAsk(msg.senderPeerSlot, p);
        break;
    }
    case net::ReliableKind::TapeState: {
        // HOST->a client (coop/props/tape_sync): exact length, from the host, every field in its range.
        net::TapeStatePayload p{};
        if (session.role() != net::Role::Client || msg.payloadLen != sizeof(p) || msg.senderPeerSlot != 0) {
            UE_LOGW("event_feed: a tape answer the wrong way or of %zu bytes from slot %d -- dropping",
                    static_cast<size_t>(msg.payloadLen), msg.senderPeerSlot);
            break;
        }
        std::memcpy(&p, msg.payload, sizeof(p));
        if (p.prop == 0 || p.result < net::kTapeMended || p.result > net::kTapeRefused || p.slot >= net::kMaxPeers ||
            !std::isfinite(p.health) || p.health < 0.f || p.health > 1.0e7f || (p.seq == 0 && p.result != net::kTapeMended) ||
            p.pad[0] != 0 || p.pad[1] != 0) {
            UE_LOGW("event_feed: a tape answer malformed -- dropping");
            break;
        }
        ::coop::tape_sync::OnState(p);
        break;
    }
    case net::ReliableKind::PhotoAsk: {
        // CLIENT->HOST (coop/props/photo_sync): exact length, a client's slot, the ask's number named.
        net::PhotoAskPayload p{};
        if (session.role() != net::Role::Host || msg.payloadLen != sizeof(p) || msg.senderPeerSlot <= 0 ||
            msg.senderPeerSlot >= static_cast<int>(net::kMaxPeers)) {
            UE_LOGW("event_feed: a print ask the wrong way or of %zu bytes from slot %d -- dropping",
                    static_cast<size_t>(msg.payloadLen), msg.senderPeerSlot);
            break;
        }
        std::memcpy(&p, msg.payload, sizeof(p));
        if (p.seq == 0) {
            UE_LOGW("event_feed: a print ask malformed from slot %d -- dropping", msg.senderPeerSlot);
            break;
        }
        ::coop::photo_sync::OnAsk(msg.senderPeerSlot, p);
        break;
    }
    case net::ReliableKind::PhotoGrant: {
        // HOST->the asker (coop/props/photo_sync): exact length, from the host, a known result.
        net::PhotoGrantPayload p{};
        if (session.role() != net::Role::Client || msg.payloadLen != sizeof(p) || msg.senderPeerSlot != 0) {
            UE_LOGW("event_feed: a print answer the wrong way or of %zu bytes from slot %d -- dropping",
                    static_cast<size_t>(msg.payloadLen), msg.senderPeerSlot);
            break;
        }
        std::memcpy(&p, msg.payload, sizeof(p));
        if (p.seq == 0 || (p.result != net::kPhotoGranted && p.result != net::kPhotoRefused) || p.pad[0] != 0 ||
            p.pad[1] != 0 || p.pad[2] != 0) {
            UE_LOGW("event_feed: a print answer malformed -- dropping");
            break;
        }
        ::coop::photo_sync::OnGrant(p);
        break;
    }
    default:
        return false;  // not one of this family's kinds -> event_feed tries the next family
    }
    return true;  // a kind of this family was matched (processed or validation-dropped)
}

}  // namespace coop::event_feed
