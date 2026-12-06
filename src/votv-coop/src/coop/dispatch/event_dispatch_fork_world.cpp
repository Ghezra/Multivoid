// coop/dispatch/event_dispatch_fork_world.cpp -- the fork's world, creature and device kinds, a family of event_feed's dispatch: each case checks its way, its
// exact length and its fields, then hands the message to its lane. The kinds and their lanes are Ghezra/Multivoid's;
// upstream's prop kinds are event_dispatch_prop_drive's. A kind this family does not name returns false, so event_feed
// tries the next family.

#include "event_dispatch.h"  // co-located private header

#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/net/wire_key_util.h"
#include "coop/building/building_ask.h"
#include "coop/creatures/kerfur_hold_sync.h"
#include "coop/creatures/erie_sync.h"
#include "coop/creatures/zombie_sync.h"
#include "coop/world/halloween_sync.h"
#include "coop/world/easter_sync.h"
#include "coop/world/arir_rep_sync.h"
#include "coop/interactables/window_dirt_sync.h"
#include "coop/interactables/window_stroke_sync.h"
#include "coop/interactables/camera_screen_sync.h"  // a camera's name and a TV's camera, the host's
#include "coop/interactables/camera_aim_sync.h"  // a camera turned by any player, the host's
#include "coop/interactables/camera_watch_sync.h"  // a camera watched by any player, the host's  // the bay window's grime picture, the host's  // a frame's or poster's custom picture name, the host's
#include "coop/props/rdrone_sync.h"  // a remote drone's flight, switch and energy, the host's
#include "coop/items/wall_preview_sync.h"  // a wall builder's aiming preview
#include "coop/creatures/kerfur_color_sync.h"
#include "coop/world/cave_rock_sync.h"
#include "coop/player/chair_seat.h"
#include "coop/interactables/battery_charger_sync.h"
#include "coop/interactables/car_charger_sync.h"
#include "coop/world/agrav_sync.h"
#include "coop/world/anomaly_ask.h"
#include "coop/creatures/npc_montage_relay.h"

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
    case net::ReliableKind::EasterEggGive: {
        if (!ToHost(session, msg)) { DropWay(msg); break; }
        // CLIENT->HOST an egg for the ominous bunny (coop/world/easter_sync); the handler takes the host's.
        if (msg.payloadLen != sizeof(net::EasterEggGivePayload)) break;
        net::EasterEggGivePayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        ::coop::easter_sync::OnGive(p, msg.senderPeerSlot);
        break;
    }
    case net::ReliableKind::ZombieState: {
        if (!ToClient(session, msg)) { DropWay(msg); break; }
        // HOST->ALL a zombie's skin and rise (coop/creatures/zombie_sync); the handler takes a client's.
        if (msg.payloadLen != sizeof(net::ZombieStatePayload)) break;
        net::ZombieStatePayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        ::coop::zombie_sync::OnState(p);
        break;
    }
    case net::ReliableKind::HalloweenPumpkins: {
        if (!ToClient(session, msg)) { DropWay(msg); break; }
        // HOST->ALL the Halloween mode's pumpkins (coop/world/halloween_sync); chunked.
        if (msg.payloadLen != sizeof(net::BlobChunkPayload)) break;
        net::BlobChunkPayload chunk{};
        std::memcpy(&chunk, msg.payload, sizeof(chunk));
        ::coop::halloween_sync::OnPumpkinsChunk(chunk);
        break;
    }
    case net::ReliableKind::KerfurHoldState: {
        if (!ToClient(session, msg)) { DropWay(msg); break; }
        // HOST->ALL an Omega's held prop and murder mode (coop/creatures/kerfur_hold_sync); the handler takes a client's.
        if (msg.payloadLen != sizeof(net::KerfurHoldStatePayload)) break;
        net::KerfurHoldStatePayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        ::coop::kerfur_hold_sync::OnState(p);
        break;
    }
    case net::ReliableKind::KerfurHoldAsk:
    case net::ReliableKind::KerfurHoldAnswer: {
        if (msg.kind == net::ReliableKind::KerfurHoldAsk ? !ToHost(session, msg) : !ToClient(session, msg)) {
            DropWay(msg);
            break;
        }
        // CLIENT->HOST a take_object, HOST->CLIENT its answer; chunked. Each handler takes its own role's.
        if (msg.payloadLen != sizeof(net::BlobChunkPayload)) break;
        net::BlobChunkPayload chunk{};
        std::memcpy(&chunk, msg.payload, sizeof(chunk));
        if (msg.kind == net::ReliableKind::KerfurHoldAsk) ::coop::kerfur_hold_sync::OnAskChunk(chunk, msg.senderPeerSlot);
        else ::coop::kerfur_hold_sync::OnAnswerChunk(chunk);
        break;
    }
    case net::ReliableKind::EriePlushAsk:
    case net::ReliableKind::EriePlushAnswer: {
        if (msg.kind == net::ReliableKind::EriePlushAsk ? !ToHost(session, msg) : !ToClient(session, msg)) {
            DropWay(msg);
            break;
        }
        // CLIENT->HOST an act on the living Erie, HOST->CLIENT its answer (coop/creatures/erie_sync); chunked.
        if (msg.payloadLen != sizeof(net::BlobChunkPayload)) break;
        net::BlobChunkPayload chunk{};
        std::memcpy(&chunk, msg.payload, sizeof(chunk));
        if (msg.kind == net::ReliableKind::EriePlushAsk) ::coop::erie_sync::OnAskChunk(chunk, msg.senderPeerSlot);
        else ::coop::erie_sync::OnAnswerChunk(chunk);
        break;
    }
    case net::ReliableKind::BuildingAsk: {
        if (!ToHost(session, msg)) { DropWay(msg); break; }
        // CLIENT->HOST a client's building act (coop/building/building_ask). Chunked; the handler takes the host's alone.
        if (msg.payloadLen != sizeof(net::BlobChunkPayload)) break;
        net::BlobChunkPayload chunk{};
        std::memcpy(&chunk, msg.payload, sizeof(chunk));
        ::coop::building_ask::OnChunk(chunk, msg.senderPeerSlot);
        break;
    }
    case net::ReliableKind::WindowImage: {
        if (!ToClient(session, msg)) { DropWay(msg); break; }
        // HOST->ALL, chunked (coop/interactables/window_dirt_sync); the handler takes the host's alone.
        if (session.role() == net::Role::Host || msg.payloadLen != sizeof(net::BlobChunkPayload)) {
            UE_LOGW("event_feed: a window picture part the wrong way or of %zu bytes from slot %d -- dropping",
                    static_cast<size_t>(msg.payloadLen), msg.senderPeerSlot);
            break;
        }
        net::BlobChunkPayload chunk{};
        std::memcpy(&chunk, msg.payload, sizeof(chunk));
        ::coop::window_dirt_sync::OnChunk(chunk, msg.senderPeerSlot);
        break;
    }
    case net::ReliableKind::WindowTile: {
        if (!ToClient(session, msg)) { DropWay(msg); break; }
        // HOST->ALL, chunked: one tile of the window's picture (coop/interactables/window_dirt_sync), the host's alone.
        if (session.role() == net::Role::Host || msg.payloadLen != sizeof(net::BlobChunkPayload)) {
            UE_LOGW("event_feed: a window tile part the wrong way or of %zu bytes from slot %d -- dropping",
                    static_cast<size_t>(msg.payloadLen), msg.senderPeerSlot);
            break;
        }
        net::BlobChunkPayload chunk{};
        std::memcpy(&chunk, msg.payload, sizeof(chunk));
        ::coop::window_dirt_sync::OnTileChunk(chunk, msg.senderPeerSlot);
        break;
    }
    case net::ReliableKind::WindowSplotch: {
        // HOST->ALL: a dirt splotch the host's window drew (coop/interactables/window_stroke_sync). Its values land in
        // a canvas draw, so each is bounded here, as a dab's is.
        if (session.role() == net::Role::Host || msg.senderPeerSlot != 0 ||
            msg.payloadLen != sizeof(net::WindowSplotchPayload)) {
            UE_LOGW("event_feed: a window splotch the wrong way or of %zu bytes from slot %d -- dropping",
                    static_cast<size_t>(msg.payloadLen), msg.senderPeerSlot);
            break;
        }
        net::WindowSplotchPayload sp{};
        std::memcpy(&sp, msg.payload, sizeof(sp));
        if (!std::isfinite(sp.x) || !std::isfinite(sp.y) || !std::isfinite(sp.size) || !std::isfinite(sp.rot) ||
            sp.size <= 0.f || sp.size > 512.f || sp.x < -512.f || sp.x > 2157.f || sp.y < -512.f || sp.y > 1024.f ||
            sp.rot < -720.f || sp.rot > 720.f) {
            UE_LOGW("event_feed: a window splotch out of range (x=%.1f y=%.1f size=%.1f rot=%.1f) -- dropping", sp.x,
                    sp.y, sp.size, sp.rot);
            break;
        }
        ::coop::window_stroke_sync::OnSplotch(sp);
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
        if (p.eid == 0 || p.active > 1 || !std::isfinite(p.energy)) {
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
        if (p.eid == 0 || p.op < 1 || p.op > 2) {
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
    case net::ReliableKind::ChairSeatState:
    case net::ReliableKind::ChairSeatIntent: {
        // ChairSeatState HOST->ALL, ChairSeatIntent CLIENT->HOST (coop/player/chair_seat). Exact length.
        const bool intent = msg.kind == net::ReliableKind::ChairSeatIntent;
        if (intent != (session.role() == net::Role::Host) || msg.payloadLen != sizeof(net::ChairSeatPayload)) {
            UE_LOGW("event_feed: a chair seat message the wrong way or the wrong length from slot %d -- dropping",
                    msg.senderPeerSlot);
            break;
        }
        net::ChairSeatPayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        if (p.op > net::kChairSeatGetUp) break;
        if (intent) ::coop::chair_seat::OnIntent(msg.senderPeerSlot, p);
        else ::coop::chair_seat::OnState(p);
        break;
    }
    case net::ReliableKind::ChargerState:
    case net::ReliableKind::ChargerIntent:
    case net::ReliableKind::ChargerGive: {
        // ChargerState HOST->ALL, ChargerIntent CLIENT->HOST, ChargerGive HOST->ONE (coop/interactables/
        // battery_charger_sync). Exact length, counts, ops and slots bounded, every charge finite and within -1..100.
        const net::ReliableKind k = msg.kind;
        const bool intent = k == net::ReliableKind::ChargerIntent;
        const size_t want = intent ? sizeof(net::ChargerIntentPayload)
                          : k == net::ReliableKind::ChargerGive ? sizeof(net::ChargerGivePayload)
                                                                 : sizeof(net::ChargerStatePayload);
        if (intent != (session.role() == net::Role::Host) || msg.payloadLen != want) {
            UE_LOGW("event_feed: a battery charger message the wrong way or the wrong length from slot %d -- dropping",
                    msg.senderPeerSlot);
            break;
        }
        auto chargeOk = [](float v) { return std::isfinite(v) && v >= -1.f && v <= 100.f; };
        if (intent) {
            net::ChargerIntentPayload p{};
            std::memcpy(&p, msg.payload, sizeof(p));
            if (p.op > net::kChargerTake || p.slot >= net::kChargerSlots || !chargeOk(p.charge)) break;
            ::coop::battery_charger_sync::OnIntent(msg.senderPeerSlot, p);
        } else if (k == net::ReliableKind::ChargerGive) {
            net::ChargerGivePayload p{};
            std::memcpy(&p, msg.payload, sizeof(p));
            if (p.slot >= net::kChargerSlots || !chargeOk(p.charge)) break;
            ::coop::battery_charger_sync::OnGive(p);
        } else {
            net::ChargerStatePayload p{};
            std::memcpy(&p, msg.payload, sizeof(p));
            if (p.count == 0 || p.count > net::kChargerRowsMax) break;
            bool ok = true;
            for (int i = 0; i < p.count; ++i)
                for (const float v : p.rows[i].slot) ok = ok && chargeOk(v);
            if (!ok) {
                UE_LOGW("event_feed: ChargerState with a charge non-finite or out of range -- dropping");
                break;
            }
            ::coop::battery_charger_sync::OnState(p);
        }
        break;
    }
    case net::ReliableKind::AgravState: {
        // HOST->ALL (coop/world/agrav_sync). Exact length, a count within the rows.
        net::AgravStatePayload p{};
        if (session.role() == net::Role::Host || msg.payloadLen != sizeof(p)) {
            UE_LOGW("event_feed: an AgravState the wrong way or the wrong length from slot %d -- dropping",
                    msg.senderPeerSlot);
            break;
        }
        std::memcpy(&p, msg.payload, sizeof(p));
        if (p.count == 0 || p.count > net::kAgravRowsMax || p.lifted > 1) break;
        ::coop::agrav_sync::OnState(p);
        break;
    }
    case net::ReliableKind::CarChargerState:
    case net::ReliableKind::CarChargerIntent: {
        // CarChargerState HOST->ALL, CarChargerIntent CLIENT->HOST (coop/interactables/car_charger_sync). Exact length,
        // counts bounded, every charge finite and within 0..100.
        const bool intent = msg.kind == net::ReliableKind::CarChargerIntent;
        const size_t want = intent ? sizeof(net::CarChargerIntentPayload) : sizeof(net::CarChargerStatePayload);
        if (intent != (session.role() == net::Role::Host) || msg.payloadLen != want) {
            UE_LOGW("event_feed: a car charger message the wrong way or the wrong length from slot %d -- dropping",
                    msg.senderPeerSlot);
            break;
        }
        if (intent) {
            net::CarChargerIntentPayload p{};
            std::memcpy(&p, msg.payload, sizeof(p));
            ::coop::car_charger_sync::OnIntent(msg.senderPeerSlot, p);
            break;
        }
        net::CarChargerStatePayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        if (p.chargers > net::kCarChargerRowsMax || p.batteries > net::kCarBatteryRowsMax ||
            (p.chargers == 0 && p.batteries == 0))
            break;
        bool ok = true;
        for (int i = 0; i < p.batteries; ++i)
            ok = ok && std::isfinite(p.battery[i].charge) && p.battery[i].charge >= 0.f && p.battery[i].charge <= 100.f;
        if (!ok) {
            UE_LOGW("event_feed: CarChargerState with a charge non-finite or out of range -- dropping");
            break;
        }
        ::coop::car_charger_sync::OnState(p);
        break;
    }
    case net::ReliableKind::KerfurColorState:
    case net::ReliableKind::KerfurColorIntent: {
        // KerfurColorState HOST->ALL, KerfurColorIntent CLIENT->HOST (coop/creatures/kerfur_color_sync). Exact length,
        // every float finite and in the range the game's colours take.
        const bool intent = msg.kind == net::ReliableKind::KerfurColorIntent;
        const size_t want = intent ? sizeof(net::KerfurColorIntentPayload) : sizeof(net::KerfurColorPayload);
        if (intent != (session.role() == net::Role::Host) || msg.payloadLen != want) {
            UE_LOGW("event_feed: a kerfur colour message the wrong way or the wrong length from slot %d -- dropping",
                    msg.senderPeerSlot);
            break;
        }
        auto inRange = [](float v, float hi) { return std::isfinite(v) && v >= 0.f && v <= hi; };
        if (intent) {
            net::KerfurColorIntentPayload p{};
            std::memcpy(&p, msg.payload, sizeof(p));
            if (!p.eid || !inRange(p.color[0], 64.f) || !inRange(p.color[1], 64.f) || !inRange(p.color[2], 64.f) ||
                !inRange(p.color[3], 64.f))
                break;
            ::coop::kerfur_color_sync::OnIntent(msg.senderPeerSlot, p);
        } else {
            net::KerfurColorPayload p{};
            std::memcpy(&p, msg.payload, sizeof(p));
            if (!p.eid || !inRange(p.hsv[0], 360.f) || !inRange(p.hsv[1], 1.f) || !inRange(p.hsv[2], 64.f)) break;
            ::coop::kerfur_color_sync::OnState(p);
        }
        break;
    }
    case net::ReliableKind::NpcMontage: {
        // HOST->ALL a creature's montage start (coop/creatures/npc_montage_relay).
        if (session.role() == net::Role::Host || msg.payloadLen != sizeof(net::NpcMontagePayload)) {
            UE_LOGW("event_feed: a creature montage the wrong way or of %zu bytes from slot %d -- dropping",
                    static_cast<size_t>(msg.payloadLen), msg.senderPeerSlot);
            break;
        }
        net::NpcMontagePayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        p.component[sizeof(p.component) - 1] = p.montage[sizeof(p.montage) - 1] = p.section[sizeof(p.section) - 1] = 0;
        ::coop::npc_montage_relay::OnReliable(p);
        break;
    }
    case net::ReliableKind::ArirRepIntent: {
        // CLIENT->HOST. The cause, the amount and the sender's standing are the lane's to judge.
        if (session.role() != net::Role::Host || msg.payloadLen != sizeof(net::ArirRepIntentPayload)) {
            UE_LOGW("event_feed: a malformed or misdirected ArirRepIntent from slot %d -- dropping", msg.senderPeerSlot);
            break;
        }
        net::ArirRepIntentPayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        ::coop::arir_rep_sync::OnIntent(session, msg.senderPeerSlot, p);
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
