// coop/dispatch/event_dispatch_fork_world.cpp -- the fork's world, creature and device kinds, a family of event_feed's dispatch: each case checks its way, its
// exact length and its fields, then hands the message to its lane. The kinds and their lanes are Ghezra/Multivoid's;
// upstream's prop kinds are event_dispatch_prop_drive's. A kind this family does not name returns false, so event_feed
// tries the next family.

#include "event_dispatch.h"  // co-located private header

#include "coop/element/registry.h"
#include "coop/player/cave_visit.h"
#include "coop/player/cave_contents.h"
#include "coop/player/players_registry.h"
#include "coop/player/level_visit.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/net/wire_key_util.h"
#include "coop/world/arir_ship_photo.h"
#include "coop/interactables/camera_screen_sync.h"  // a camera's name and a TV's camera, the host's
#include "coop/interactables/camera_aim_sync.h"  // a camera turned by any player, the host's
#include "coop/interactables/camera_watch_sync.h"  // a camera watched by any player, the host's  // the bay window's grime picture, the host's  // a frame's or poster's custom picture name, the host's
#include "coop/props/rdrone_sync.h"  // a remote drone's flight, switch and energy, the host's
#include "coop/items/wall_preview_sync.h"  // a wall builder's aiming preview
#include "coop/world/cave_rock_sync.h"
#include "coop/world/anomaly_ask.h"

#include "ue_wrap/core/log.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <unordered_set>

namespace coop::event_feed {

namespace {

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

bool HandleForkWorldEvent(net::Session& session, const net::Session::ReliableMessage& msg) {
    switch (msg.kind) {
    case net::ReliableKind::CaveIntent:
        if (!ToHost(session, msg)) { DropWay(msg); break; }
        coop::cave_visit::Receive(session, msg);
        break;
    case net::ReliableKind::CaveMember:
    case net::ReliableKind::CaveLayout:
        if (!ToClient(session, msg)) { DropWay(msg); break; }
        coop::cave_visit::Receive(session, msg);
        break;
    case net::ReliableKind::CaveObject: {
        if (!ToClient(session, msg)) { DropWay(msg); break; }
        if (!cave_visit::Receiving()) break;  // the visitor left during a drain
        if (msg.payloadLen != sizeof(net::PropSpawnPayload)) {
            cave_visit::Receive(session, msg);
            break;
        }
        // Use the ordinary spawn validation, identity binding and deferred-destroy retirement.
        net::PropSpawnPayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        const bool deliver = cave_contents::dev::Deliver(p);
        const char* rejected = nullptr;
        if (!element::Registry::IsAllowedHostAllocatedEid(p.elementId)) rejected = "invalid host id";
        else if (!(p.locZ < level_visit::kVisitFloorZ)) rejected = "position outside cave";
        else if (!p.className.len || p.className.len > sizeof(p.className.data) ||
                 p.propName.len > sizeof(p.propName.data) || !p.key.len || p.key.len > sizeof(p.key.data))
            rejected = "invalid class, name or key";
        if (!rejected && deliver) {
            auto birth = msg;
            birth.kind = net::ReliableKind::PropSpawn;
            HandleEntityEvent(session, birth, players::Registry::Get().Local());
        }
        cave_contents::BindBirth(p, rejected);
        break;
    }
    case net::ReliableKind::CameraNameAsk:
    case net::ReliableKind::CameraNameState:
    case net::ReliableKind::TvCameraAsk:
    case net::ReliableKind::TvCameraState: {
        // CLIENT->HOST a rename or a TV's camera; HOST->ALL the same (coop/interactables/camera_screen_sync).
        const bool name = msg.kind == net::ReliableKind::CameraNameAsk || msg.kind == net::ReliableKind::CameraNameState;
        const bool state = msg.kind == net::ReliableKind::CameraNameState || msg.kind == net::ReliableKind::TvCameraState;
        const size_t want = name ? sizeof(net::CameraNamePayload) : sizeof(net::TvCameraPayload);
        if ((session.role() == net::Role::Host) == state || msg.payloadLen != want) {
            UE_LOGW("event_feed: a camera name or TV row the wrong way or of %zu bytes from slot %d -- dropping",
                    static_cast<size_t>(msg.payloadLen), msg.senderPeerSlot);
            break;
        }
        if (name) {
            net::CameraNamePayload p{};
            std::memcpy(&p, msg.payload, sizeof(p));
            if (p.key.len > sizeof(p.key.data) || p.len > net::kCameraNameMax) break;
            if (state) ::coop::camera_screen_sync::OnNameState(p);
            else ::coop::camera_screen_sync::OnNameAsk(msg.senderPeerSlot, p);
        } else {
            net::TvCameraPayload p{};
            std::memcpy(&p, msg.payload, sizeof(p));
            if (p.camKey.len > sizeof(p.camKey.data)) break;
            if (state) ::coop::camera_screen_sync::OnTvState(p);
            else ::coop::camera_screen_sync::OnTvAsk(msg.senderPeerSlot, p);
        }
        break;
    }
    case net::ReliableKind::CameraAimAsk:
    case net::ReliableKind::CameraAimState: {
        // CLIENT->HOST a camera it turned; HOST->ALL a camera's aim (coop/interactables/camera_aim_sync).
        const bool state = msg.kind == net::ReliableKind::CameraAimState;
        if ((session.role() == net::Role::Host) == state || msg.payloadLen != sizeof(net::CameraAimPayload)) {
            UE_LOGW("event_feed: a camera aim row the wrong way or of %zu bytes from slot %d -- dropping",
                    static_cast<size_t>(msg.payloadLen), msg.senderPeerSlot);
            break;
        }
        net::CameraAimPayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        if (p.key.len > sizeof(p.key.data)) break;
        if (state) ::coop::camera_aim_sync::OnState(p);
        else ::coop::camera_aim_sync::OnAsk(msg.senderPeerSlot, p);
        break;
    }
    case net::ReliableKind::CameraWatchAsk:
    case net::ReliableKind::CameraWatchState: {
        // CLIENT->HOST what its player watches; HOST->ALL a camera's watched bit (coop/interactables/camera_watch_sync).
        const bool state = msg.kind == net::ReliableKind::CameraWatchState;
        const size_t want = state ? sizeof(net::CameraWatchStatePayload) : sizeof(net::CameraWatchAskPayload);
        if ((session.role() == net::Role::Host) == state || msg.payloadLen != want) {
            UE_LOGW("event_feed: a camera watch row the wrong way or of %zu bytes from slot %d -- dropping",
                    static_cast<size_t>(msg.payloadLen), msg.senderPeerSlot);
            break;
        }
        if (state) {
            net::CameraWatchStatePayload p{};
            std::memcpy(&p, msg.payload, sizeof(p));
            if (p.key.len > sizeof(p.key.data) || p.watched > 1) break;
            ::coop::camera_watch_sync::OnState(p);
        } else {
            net::CameraWatchAskPayload p{};
            std::memcpy(&p, msg.payload, sizeof(p));
            if (p.key.len > sizeof(p.key.data)) break;
            ::coop::camera_watch_sync::OnAsk(msg.senderPeerSlot, p);
        }
        break;
    }
    case net::ReliableKind::RdroneState: {
        // HOST->ALL (coop/props/rdrone_sync). Exact length.
        net::RdroneStatePayload p{};
        if (session.role() == net::Role::Host || msg.payloadLen != sizeof(p)) {
            UE_LOGW("event_feed: a remote drone state the wrong way or of %zu bytes from slot %d -- dropping",
                    static_cast<size_t>(msg.payloadLen), msg.senderPeerSlot);
            break;
        }
        std::memcpy(&p, msg.payload, sizeof(p));
        if (p.eid == 0 || p.active > 1 || p.light > 1 || !std::isfinite(p.energy)) {
            UE_LOGW("event_feed: a remote drone state malformed -- dropping");
            break;
        }
        ::coop::rdrone_sync::OnState(p);
        break;
    }
    case net::ReliableKind::RdroneAsk: {
        // CLIENT->HOST (coop/props/rdrone_sync). Exact length.
        net::RdroneAskPayload p{};
        if (session.role() != net::Role::Host || msg.payloadLen != sizeof(p)) {
            UE_LOGW("event_feed: a remote drone ask the wrong way or of %zu bytes from slot %d -- dropping",
                    static_cast<size_t>(msg.payloadLen), msg.senderPeerSlot);
            break;
        }
        std::memcpy(&p, msg.payload, sizeof(p));
        if (p.eid == 0 || p.op < 1 || p.op > 3 || p.light > 1) {
            UE_LOGW("event_feed: a remote drone ask malformed -- dropping");
            break;
        }
        ::coop::rdrone_sync::OnAsk(msg.senderPeerSlot, p);
        break;
    }
    case net::ReliableKind::WallPreview: {
        if (!EitherWay(session, msg)) { DropWay(msg); break; }
        // Any peer to the host, the host to all (coop/items/wall_preview_sync). Exact length.
        if (msg.payloadLen != sizeof(net::WallPreviewPayload)) break;
        net::WallPreviewPayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        ::coop::wall_preview_sync::OnPreview(msg.senderPeerSlot, p);
        break;
    }
    case net::ReliableKind::CaveRockState: {
        if (!ToClient(session, msg)) { DropWay(msg); break; }
        // HOST->ALL.
        if (session.role() == net::Role::Host || msg.payloadLen != sizeof(net::CaveRockPayload)) {
            UE_LOGW("event_feed: a cave rock state the wrong way or too short from slot %d -- dropping", msg.senderPeerSlot);
            break;
        }
        net::CaveRockPayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        if (p.closed > 1) break;
        ::coop::cave_rock_sync::OnState(p);
        break;
    }
    case net::ReliableKind::ShipPhotoAsk: {
        // CLIENT->HOST. The ship, the sender's reach and the once are the lane's to judge (coop::arir_ship_photo).
        if (session.role() != net::Role::Host || msg.senderPeerSlot < 1 || msg.senderPeerSlot >= net::kMaxPeers ||
            msg.payloadLen != sizeof(net::ShipPhotoAskPayload)) {
            UE_LOGW("event_feed: a malformed or misdirected ShipPhotoAsk from slot %d -- dropping", msg.senderPeerSlot);
            break;
        }
        ::coop::arir_ship_photo::OnAsk(msg.senderPeerSlot);
        break;
    }
    case net::ReliableKind::AnomalyAsk: {
        // CLIENT->HOST. The op, the place and the sender's reach are the lane's to judge (coop::anomaly_ask).
        if (session.role() != net::Role::Host || msg.senderPeerSlot < 1 || msg.senderPeerSlot >= net::kMaxPeers ||
            msg.payloadLen != sizeof(net::AnomalyAskPayload)) {
            UE_LOGW("event_feed: a malformed or misdirected AnomalyAsk from slot %d -- dropping", msg.senderPeerSlot);
            break;
        }
        net::AnomalyAskPayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        ::coop::anomaly_ask::OnAsk(session, static_cast<uint8_t>(msg.senderPeerSlot), p);
        break;
    }
    default:
        return false;  // not one of this family's kinds -> event_feed tries the next family
    }
    return true;  // a kind of this family was matched (processed or validation-dropped)
}

}  // namespace coop::event_feed
