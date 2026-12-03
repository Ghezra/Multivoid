// coop/dispatch/event_dispatch_prop_drive.cpp -- the reliable kinds of world props and world state that no family file
// of its own carries: a driven prop's stream and its syncer, a second hold refused, containers and pries, hand records,
// covers, dingus finds, plants, floods, sounds, the ATV, spills, buckets and sus holes. The machines a player runs are
// event_dispatch_prop_device.cpp's, a world food's event_dispatch_food.cpp's, the ambient creatures' and fixtures'
// event_dispatch_ambient.cpp's and the developer reports' event_dispatch_dev.cpp's. Each case validates at the trust
// boundary and hands off to its module. The switch below is the family's membership declaration; nothing re-lists it.
// Family contract per coop/dispatch/event_dispatch.h: true iff msg.kind is in it.

#include "event_dispatch.h"  // co-located private header (src tree, not include/)

#include "coop/props/open_container_sync.h"
#include "coop/props/doll_sync.h"
#include "coop/props/paper_draw_sync.h"
#include "coop/building/building_ask.h"
#include "coop/creatures/kerfur_hold_sync.h"
#include "coop/creatures/erie_sync.h"
#include "coop/creatures/zombie_sync.h"
#include "coop/world/halloween_sync.h"
#include "coop/world/easter_sync.h"
#include "coop/creatures/ambient_creature_sync.h"
#include "coop/creatures/walker_gaze_host.h"
#include "coop/creatures/walker_state_client.h"
#include "coop/world/ambient_fixture_sync.h"
#include "coop/world/arir_rep_sync.h"
#include "coop/dev/container_parity.h"     // the container join drill's report receiver
#include "coop/dev/prop_syncer_drill.h"    // the drill's filler receiver
#include "coop/dev/pile_defer_report.h"    // the pile deferral drill's report receiver
#include "coop/element/registry.h"
#include "coop/interactables/kitchen_sync.h"  // a microwave's and a mini oven's controls
#include "coop/props/prop_fire_sync.h"
#include "coop/props/fishing_sync.h"  // a fishing rod's line, bait and catch, every player's
#include "coop/props/wire_sync.h"  // a wire, its circuit and its parts, the host's
#include "coop/props/joint_sync.h"  // a weld, a strut and a glue point, the host's
#include "coop/props/arir_gun_sync.h"  // an arir gun's beam, every player's
#include "coop/props/prop_switch_sync.h"  // a light's or the hot plate's switch, the host's
#include "coop/props/photo_sync.h"  // a printed photo's picture, the host's save's
#include "coop/props/tape_sync.h"
#include "coop/props/custom_picture_sync.h"
#include "coop/interactables/window_dirt_sync.h"
#include "coop/interactables/window_stroke_sync.h"
#include "coop/props/photo_flash_sync.h"  // a camera's shutter and flash, every player's
#include "coop/props/soap_sync.h"         // a soap bar's uses, the host's
#include "coop/interactables/camera_screen_sync.h"  // a camera's name and a TV's camera, the host's
#include "coop/interactables/camera_aim_sync.h"  // a camera turned by any player, the host's
#include "coop/interactables/door_dent_sync.h"  // a hit door's leaves, the host's
#include "coop/interactables/camera_watch_sync.h"  // a camera watched by any player, the host's  // the bay window's grime picture, the host's  // a frame's or poster's custom picture name, the host's
#include "coop/props/bucket_pour.h"
#include "coop/interactables/gasoline_sync.h"  // the cremator's fuel and a gas can's, the host's  // a client's tipped bucket's pour, the host's to spawn   // a tape's repair, the host's
#include "coop/props/rdrone_sync.h"  // a remote drone's flight, switch and energy, the host's
#include "coop/props/butter_churn_sync.h"  // a butter churn's milk, speed and butter, the host's
#include "coop/player/hand_record_sync.h"  // a held item's own record on its hand mirrors
#include "coop/items/wall_preview_sync.h"  // a wall builder's aiming preview
#include "coop/world/build_sync.h"
#include "coop/world/ground_hose_sync.h"
#include "coop/interactables/garbage_bin_sync.h"
#include "coop/props/container_break.h"
#include "coop/world/spill_sync.h"
#include "coop/world/plant_edit_gate.h"
#include "coop/world/plant_sync.h"
#include "coop/world/media_device_sync.h"            // a placed radio's track and play state
#include "coop/interactables/generator_sync.h"

#include "coop/props/printer_sync.h"
#include "coop/world/flood_sync.h"
#include "coop/creatures/kerfur_color_sync.h"
#include "coop/creatures/kerfur_dress_sync.h"
#include "coop/world/cave_rock_sync.h"
#include "coop/player/chair_seat.h"
#include "coop/interactables/battery_charger_sync.h"
#include "coop/interactables/car_charger_sync.h"
#include "coop/world/agrav_sync.h"
#include "coop/props/prop_rest_sync.h"
#include "coop/world/sound_relay.h"
#include "coop/interactables/atv_host_judge.h"
#include "coop/interactables/atv_host_sync.h"
#include "coop/props/prop_drive_stream.h"  // the driven-prop end edge
#include "coop/props/prop_hold_claim.h"    // the client's receiver of a refused hold
#include "coop/props/dingus_sync.h"  // a found dingus: a client's report, the host's word
#include "coop/props/prop_pry_host.h"      // a client's pry ask, judged by the host
#include "coop/props/prop_pry_sync.h"      // the host's pried-prop state, applied by a client
#include "coop/world/cover_sync.h"  // the desk's back plates and the stations' doors
#include "coop/props/prop_syncer.h"        // the client's answer receiver
#include "coop/props/bucket_sync.h"        // a bucket's water and concrete: the host's rows, a client's asks
#include "coop/props/prop_syncer_host.h"   // the host's claim judge and a client's End

#include "coop/world/anomaly_ask.h"
#include "coop/world/whiteboard_sync.h"

#include "coop/props/craft_sync.h"
#include "coop/props/detector_sync.h"
#include "coop/props/vending_sync.h"
#include "coop/props/prop_verb_sync.h"
#include "coop/props/flame_sync.h"
#include "coop/voice/repeater_voice.h"
#include "coop/props/gun_sync.h"
#include "coop/world/dig_sync.h"
#include "coop/props/chip_scrap_sync.h"
#include "coop/world/sus_hole_intent.h"
#include "coop/creatures/npc_montage_relay.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/devices/atv.h"   // ClampCharge: a host state's battery

#include <cmath>
#include <cstring>

namespace coop::event_feed {

namespace {

// Every basement flood message the dispatcher drops (the wrong way, the wrong length or malformed) is counted on one
// counter, logged at the first and each power of two.
void DropFlood(const net::Session::ReliableMessage& msg) {
    static uint64_t s_dropped = 0;
    const uint64_t n = ++s_dropped;
    if ((n & (n - 1)) == 0)
        UE_LOGW("event_feed: a flood message dropped (the wrong way, of %zu bytes or malformed), from slot %d: %llu so far",
                static_cast<size_t>(msg.payloadLen), msg.senderPeerSlot, static_cast<unsigned long long>(n));
}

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
bool PrintBoundsSane(const int16_t half[3], const int16_t centre[3]) {
    constexpr int kMaxCm = 4000;
    for (int i = 0; i < 3; ++i)
        if (half[i] < 0 || half[i] > kMaxCm || centre[i] < -kMaxCm || centre[i] > kMaxCm) return false;
    return true;
}

}  // namespace

bool HandlePropDriveEvent(net::Session& session,
                          const net::Session::ReliableMessage& msg) {
    switch (msg.kind) {
    case net::ReliableKind::PropDriveEnd: {
        // A driven prop's stream closed: the host's to all, or a syncing client's to the host. Never
        // relayed; validated here and applied by the stream's receiver on the game thread.
        if (msg.payloadLen < sizeof(net::PropDriveEndPayload)) {
            UE_LOGW("event_feed: PropDriveEnd payload too short (%zu < %zu)",
                    static_cast<size_t>(msg.payloadLen), sizeof(net::PropDriveEndPayload));
            break;
        }
        net::PropDriveEndPayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        const float vals[12] = { p.x, p.y, p.z, p.pitch, p.yaw, p.roll,
                                 p.linVelX, p.linVelY, p.linVelZ, p.angVelX, p.angVelY, p.angVelZ };
        bool finite = true;
        for (float v : vals) { if (!std::isfinite(v)) { finite = false; break; } }
        if (!finite) { UE_LOGW("event_feed: PropDriveEnd floats non-finite -- dropping"); break; }
        if (std::fabs(p.x) > net::kMaxCoord || std::fabs(p.y) > net::kMaxCoord ||
            std::fabs(p.z) > net::kMaxCoord) {
            UE_LOGW("event_feed: PropDriveEnd location out of bounds (%.1f,%.1f,%.1f) -- dropping",
                    p.x, p.y, p.z);
            break;
        }
        if (p.eid == 0u || p.eid == coop::element::kInvalidId ||
            !coop::element::Registry::IsAllowedHostAllocatedEid(p.eid)) {
            UE_LOGW("event_feed: PropDriveEnd eid=0x%08x not a valid host-allocated id -- dropping", p.eid);
            break;
        }
        if (session.role() == net::Role::Host) {
            // A client's End for a prop it syncs: the host judges it against the row's syncer and
            // generation, and re-publishes it; the stream's receiver is the client side.
            if (msg.senderPeerSlot < 1 || msg.senderPeerSlot >= net::kMaxPeers) {
                UE_LOGW("event_feed: PropDriveEnd from invalid senderPeerSlot=%d -- dropping", msg.senderPeerSlot);
                break;
            }
            ::coop::prop_syncer_host::OnClientEnd(session, p, static_cast<uint8_t>(msg.senderPeerSlot));
            break;
        }
        ::coop::prop_syncer::OnHostEnd(p.eid, p.gen);   // the entry of the generation the host ended goes
        ::coop::prop_drive_stream::OnEnd(p);   // the router is on the game thread; PropRelease's shape
        break;
    }
    case net::ReliableKind::PropSyncClaim: {
        // CLIENT->HOST: this client's interaction moves a prop and it asks to be its syncer. The host
        // judges the claim and answers it (coop::prop_syncer_host::OnClaim). Never relayed.
        if (session.role() != net::Role::Host) {
            UE_LOGW("event_feed: PropSyncClaim received on a client -- dropping");
            break;
        }
        if (msg.senderPeerSlot < 1 || msg.senderPeerSlot >= net::kMaxPeers) {
            UE_LOGW("event_feed: PropSyncClaim from invalid senderPeerSlot=%d -- dropping", msg.senderPeerSlot);
            break;
        }
        if (msg.payloadLen < sizeof(net::PropSyncClaimPayload)) {
            UE_LOGW("event_feed: PropSyncClaim payload too short (%zu < %zu)",
                    static_cast<size_t>(msg.payloadLen), sizeof(net::PropSyncClaimPayload));
            break;
        }
        net::PropSyncClaimPayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        if (p.key.len > sizeof(p.key.data) || p.eid == 0u ||
            !coop::element::Registry::IsAllowedHostAllocatedEid(p.eid)) {
            UE_LOGW("event_feed: PropSyncClaim eid=0x%08x key.len=%u malformed -- dropping", p.eid,
                    static_cast<unsigned>(p.key.len));
            break;
        }
        ::coop::prop_syncer_host::OnClaim(session, p, static_cast<uint8_t>(msg.senderPeerSlot));
        break;
    }
    case net::ReliableKind::PropSyncAnswer: {
        // HOST->CLIENT: the host's verdict on a claim, or the end of a row it granted. Host-authored: a
        // client's copy is refused at the host's receive edge (client_authorship.h).
        if (msg.payloadLen < sizeof(net::PropSyncAnswerPayload)) {
            UE_LOGW("event_feed: PropSyncAnswer payload too short (%zu < %zu)",
                    static_cast<size_t>(msg.payloadLen), sizeof(net::PropSyncAnswerPayload));
            break;
        }
        net::PropSyncAnswerPayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        if (p.eid == 0u || p.result < static_cast<uint8_t>(net::PropSyncResult::Granted) ||
            p.result > static_cast<uint8_t>(net::PropSyncResult::Refused) ||
            p.refusal > static_cast<uint8_t>(net::PropSyncRefusal::Paced)) {
            UE_LOGW("event_feed: PropSyncAnswer eid=0x%08x result=%u refusal=%u malformed -- dropping", p.eid,
                    static_cast<unsigned>(p.result), static_cast<unsigned>(p.refusal));
            break;
        }
        ::coop::prop_syncer::OnAnswer(p);
        break;
    }
    case net::ReliableKind::PropHoldRefused: {
        // HOST->CLIENTS: the host kept another hold of a prop and refused this one. Host-authored: a client's copy
        // is refused at the host's receive edge (client_authorship.h).
        if (session.role() == net::Role::Host) {
            UE_LOGW("event_feed: PropHoldRefused received on the host -- dropping");
            break;
        }
        if (msg.payloadLen < sizeof(net::PropHoldRefusedPayload)) {
            UE_LOGW("event_feed: PropHoldRefused payload too short (%zu < %zu)",
                    static_cast<size_t>(msg.payloadLen), sizeof(net::PropHoldRefusedPayload));
            break;
        }
        net::PropHoldRefusedPayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        if (p.key.len > sizeof(p.key.data) || p.holdGen == 0 || p.slot < 1 || p.slot >= net::kMaxPeers ||
            p.holder >= net::kMaxPeers || p.holder == p.slot) {
            UE_LOGW("event_feed: PropHoldRefused slot=%u holder=%u hold=%u key.len=%u malformed -- dropping",
                    static_cast<unsigned>(p.slot), static_cast<unsigned>(p.holder),
                    static_cast<unsigned>(p.holdGen), static_cast<unsigned>(p.key.len));
            break;
        }
        ::coop::prop_hold_claim::OnRefused(p);
        break;
    }
    case net::ReliableKind::KitchenState: {
        // ANY->ALL: a client's copy is relayed at the host's receive edge (session_lanes.h).
        if (msg.senderPeerSlot < 0 || msg.senderPeerSlot >= net::kMaxPeers) {
            UE_LOGW("event_feed: KitchenState from invalid senderPeerSlot=%d -- dropping", msg.senderPeerSlot);
            break;
        }
        if (msg.payloadLen < sizeof(net::KitchenStatePayload)) {
            UE_LOGW("event_feed: KitchenState payload too short (%zu < %zu)",
                    static_cast<size_t>(msg.payloadLen), sizeof(net::KitchenStatePayload));
            break;
        }
        net::KitchenStatePayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        if (p.key.len == 0 || p.key.len > sizeof(p.key.data) || p.mode < 0 || p.mode > 16 ||
            !std::isfinite(p.remaining) || p.remaining < 0.f || p.remaining > 60.f) {
            UE_LOGW("event_feed: KitchenState malformed -- dropping");
            break;
        }
        ::coop::kitchen_sync::OnState(msg.senderPeerSlot, p);
        break;
    }
    case net::ReliableKind::HandRecord: {
        // Any peer to the host, the host to all (coop/player/hand_record_sync); chunked.
        if (msg.senderPeerSlot < 0 || msg.senderPeerSlot >= net::kMaxPeers) {
            UE_LOGW("event_feed: HandRecord from invalid senderPeerSlot=%d -- dropping", msg.senderPeerSlot);
            break;
        }
        if (msg.payloadLen < sizeof(net::BlobChunkPayload)) break;
        net::BlobChunkPayload c{};
        std::memcpy(&c, msg.payload, sizeof(c));
        ::coop::hand_record_sync::OnChunk(c, static_cast<uint8_t>(msg.senderPeerSlot));
        break;
    }
    case net::ReliableKind::CoverState:
    case net::ReliableKind::CoverIntent: {
        // CoverState HOST->ALL (op 5 to one asker), CoverIntent CLIENT->HOST (coop/world/cover_sync). Exact length.
        const bool intent = msg.kind == net::ReliableKind::CoverIntent;
        if (intent != (session.role() == net::Role::Host) || msg.payloadLen != sizeof(net::CoverPayload)) {
            UE_LOGW("event_feed: a cover message the wrong way or of %zu bytes from slot %d -- dropping",
                    static_cast<size_t>(msg.payloadLen), msg.senderPeerSlot);
            break;
        }
        net::CoverPayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        if (intent) ::coop::cover_sync::OnIntent(msg.senderPeerSlot, p);
        else ::coop::cover_sync::OnState(p);
        break;
    }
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
    case net::ReliableKind::DingusFound:
    case net::ReliableKind::DingusReport: {
        // DingusFound HOST->ALL, DingusReport CLIENT->HOST (coop/props/dingus_sync). Exact length, then a well-formed key.
        const bool report = msg.kind == net::ReliableKind::DingusReport;
        static_assert(sizeof(net::DingusFoundPayload) == sizeof(net::DingusReportPayload));
        if (report != (session.role() == net::Role::Host) || msg.payloadLen != sizeof(net::DingusReportPayload)) {
            ::coop::dingus_sync::CountDropped(msg.senderPeerSlot, msg.payloadLen);
            break;
        }
        net::WireKey key{};
        std::memcpy(&key, msg.payload, sizeof(key));
        if (!::coop::dingus_sync::WireKeyWellFormed(key)) {
            ::coop::dingus_sync::CountDropped(msg.senderPeerSlot, msg.payloadLen);
            break;
        }
        if (report) {
            net::DingusReportPayload p{};
            p.key = key;
            ::coop::dingus_sync::OnReport(msg.senderPeerSlot, p);
        } else {
            net::DingusFoundPayload p{};
            p.key = key;
            ::coop::dingus_sync::OnFound(p);
        }
        break;
    }
    case net::ReliableKind::PlantState:
    case net::ReliableKind::PlantEdit: {
        // PlantState HOST->ALL, PlantEdit CLIENT->HOST.
        const bool edit = msg.kind == net::ReliableKind::PlantEdit;
        if (edit != (session.role() == net::Role::Host)) {
            UE_LOGW("event_feed: a plant message the wrong way from slot %d -- dropping", msg.senderPeerSlot);
            break;
        }
        if (msg.payloadLen < sizeof(net::PlantStatePayload)) {
            UE_LOGW("event_feed: plant payload too short (%zu < %zu)",
                    static_cast<size_t>(msg.payloadLen), sizeof(net::PlantStatePayload));
            break;
        }
        net::PlantStatePayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        if (p.alive > 1 || p.hideDirt > 1 || !std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z) || !std::isfinite(p.pitch) ||
            !std::isfinite(p.yaw) || !std::isfinite(p.roll) || !std::isfinite(p.grow) || !std::isfinite(p.fertilizer) ||
            !std::isfinite(p.water) || !std::isfinite(p.fruitGrow) || !std::isfinite(p.dryness)) {
            UE_LOGW("event_feed: plant message malformed -- dropping");
            break;
        }
        if (edit) ::coop::plant_edit_gate::OnEdit(static_cast<uint8_t>(msg.senderPeerSlot), p);
        else ::coop::plant_sync::OnState(p);
        break;
    }
    case net::ReliableKind::PhotoImage: {
        // Both ways, chunked (coop/props/photo_sync); the handler checks each op's direction.
        if (msg.payloadLen < sizeof(net::BlobChunkPayload)) {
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
        // CLIENT->HOST (coop/props/tape_sync). Exact length.
        net::TapeAskPayload p{};
        if (session.role() != net::Role::Host || msg.payloadLen != sizeof(p)) {
            UE_LOGW("event_feed: a tape ask the wrong way or of %zu bytes from slot %d -- dropping",
                    static_cast<size_t>(msg.payloadLen), msg.senderPeerSlot);
            break;
        }
        std::memcpy(&p, msg.payload, sizeof(p));
        if (p.tape == 0 || p.prop == 0) {
            UE_LOGW("event_feed: a tape ask malformed -- dropping");
            break;
        }
        ::coop::tape_sync::OnAsk(msg.senderPeerSlot, p);
        break;
    }
    case net::ReliableKind::CrematorFuel: {
        // HOST->ALL (coop/interactables/gasoline_sync). Exact length.
        net::CrematorFuelPayload p{};
        if (session.role() == net::Role::Host || msg.payloadLen != sizeof(p)) {
            UE_LOGW("event_feed: a cremator fuel row the wrong way or of %zu bytes -- dropping",
                    static_cast<size_t>(msg.payloadLen));
            break;
        }
        std::memcpy(&p, msg.payload, sizeof(p));
        if (p.key.len > sizeof(p.key.data) || p.pouring > 1 || !std::isfinite(p.gas)) {
            UE_LOGW("event_feed: a cremator fuel row malformed -- dropping");
            break;
        }
        ::coop::gasoline_sync::OnCrematorFuel(p);
        break;
    }
    case net::ReliableKind::GasCanState:
    case net::ReliableKind::GasCanSpend: {
        // HOST->ALL a can's fuel; CLIENT->HOST a client's spend of it (coop/interactables/gasoline_sync). Exact length.
        net::GasCanPayload p{};
        const bool state = msg.kind == net::ReliableKind::GasCanState;
        if ((session.role() == net::Role::Host) == state || msg.payloadLen != sizeof(p)) {
            UE_LOGW("event_feed: a gas can row the wrong way or of %zu bytes from slot %d -- dropping",
                    static_cast<size_t>(msg.payloadLen), msg.senderPeerSlot);
            break;
        }
        std::memcpy(&p, msg.payload, sizeof(p));
        if (p.eid == 0 || !std::isfinite(p.amount)) {
            UE_LOGW("event_feed: a gas can row malformed -- dropping");
            break;
        }
        if (state) ::coop::gasoline_sync::OnCanState(p);
        else ::coop::gasoline_sync::OnCanSpend(msg.senderPeerSlot, p);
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
    case net::ReliableKind::PhotoFlashAsk: {
        // CLIENT->HOST a photo its player took (coop/props/photo_flash_sync).
        if (session.role() != net::Role::Host || msg.payloadLen != sizeof(net::PhotoFlashAskPayload)) {
            UE_LOGW("event_feed: a photo flash row the wrong way or of %zu bytes from slot %d -- dropping",
                    static_cast<size_t>(msg.payloadLen), msg.senderPeerSlot);
            break;
        }
        net::PhotoFlashAskPayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        ::coop::photo_flash_sync::OnAsk(msg.senderPeerSlot, p);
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
    case net::ReliableKind::VendingAsk: {
        // CLIENT->HOST a vending machine's coin, buy or change (coop/props/vending_sync).
        if (session.role() != net::Role::Host || msg.payloadLen != sizeof(net::VendingAskPayload)) {
            UE_LOGW("event_feed: a vending ask the wrong way or of %zu bytes from slot %d -- dropping",
                    static_cast<size_t>(msg.payloadLen), msg.senderPeerSlot);
            break;
        }
        net::VendingAskPayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        p.name[sizeof(p.name) - 1] = 0;
        ::coop::vending_sync::OnAsk(msg.senderPeerSlot, p);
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
        ::coop::wire_sync::OnBorn(p);
        break;
    }
    case net::ReliableKind::WireCut: {
        // CLIENT->HOST a cut, HOST->ALL a wire lost (coop/props/wire_sync).
        if (msg.payloadLen != sizeof(net::WireCutPayload)) break;
        net::WireCutPayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        ::coop::wire_sync::OnCut(msg.senderPeerSlot, p);
        break;
    }
    case net::ReliableKind::WirePulse: {
        // CLIENT->HOST a spark or a button press (coop/props/wire_sync).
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
        ::coop::wire_sync::OnPower(p);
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
        ::coop::joint_sync::OnWeldBorn(p);
        break;
    }
    case net::ReliableKind::GstAsk: {
        // CLIENT->HOST a strut its player set (coop/props/joint_sync).
        if (session.role() != net::Role::Host || msg.payloadLen != sizeof(net::GstAskPayload)) break;
        net::GstAskPayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        bool ok = true;
        for (int i = 0; i < 3; ++i)
            ok = ok && std::isfinite(p.loc[i]) && std::isfinite(p.rot[i]) && std::isfinite(p.scale[i]) &&
                 std::isfinite(p.locB[i]) && std::fabs(p.loc[i]) <= net::kMaxCoord && std::fabs(p.locB[i]) <= net::kMaxCoord &&
                 std::fabs(p.scale[i]) <= 1000.f;
        if (ok) ::coop::joint_sync::OnGstAsk(msg.senderPeerSlot, p);
        break;
    }
    case net::ReliableKind::GstTie: {
        // HOST->ALL a strut's ends (coop/props/joint_sync).
        if (session.role() != net::Role::Client || msg.payloadLen != sizeof(net::GstTiePayload)) break;
        net::GstTiePayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        ::coop::joint_sync::OnGstTie(p);
        break;
    }
    case net::ReliableKind::GlueAsk: {
        // CLIENT->HOST a glue point its player's bottle left on a prop (coop/props/joint_sync).
        if (session.role() != net::Role::Host || msg.payloadLen != sizeof(net::GlueBornPayload)) break;
        net::GlueBornPayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        if (std::isfinite(p.rel[0]) && std::isfinite(p.rel[1]) && std::isfinite(p.rel[2]) && std::fabs(p.rel[0]) <= 10000.f &&
            std::fabs(p.rel[1]) <= 10000.f && std::fabs(p.rel[2]) <= 10000.f)
            ::coop::joint_sync::OnGlueAsk(msg.senderPeerSlot, p);
        break;
    }
    case net::ReliableKind::GlueBorn: {
        // HOST->ALL a glue point on a prop (coop/props/joint_sync).
        if (session.role() != net::Role::Client || msg.payloadLen != sizeof(net::GlueBornPayload)) break;
        net::GlueBornPayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        ::coop::joint_sync::OnGlueBorn(p);
        break;
    }
    case net::ReliableKind::ArirGun: {
        // CLIENT->HOST its arir gun, HOST->ALL a player's (coop/props/arir_gun_sync).
        if (msg.payloadLen != sizeof(net::ArirGunPayload)) break;
        net::ArirGunPayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        ::coop::arir_gun_sync::OnState(msg.senderPeerSlot, p);
        break;
    }
    case net::ReliableKind::BoltShot: {
        // CLIENT->HOST its bolt, HOST->ALL a player's (coop/props/gun_sync).
        if (msg.payloadLen != sizeof(net::BoltShotPayload)) break;
        net::BoltShotPayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        bool ok = true;
        for (int i = 0; i < 3; ++i)
            ok = ok && std::isfinite(p.loc[i]) && std::isfinite(p.vel[i]) && std::fabs(p.loc[i]) <= net::kMaxCoord &&
                 std::fabs(p.vel[i]) <= 100000.f;
        if (ok) ::coop::gun_sync::OnBolt(msg.senderPeerSlot, p);
        break;
    }
    case net::ReliableKind::GunShot: {
        // CLIENT->HOST its shot, HOST->ALL a player's (coop/props/gun_sync).
        if (msg.payloadLen != sizeof(net::GunShotPayload)) break;
        net::GunShotPayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z) || !std::isfinite(p.pitch) ||
            !std::isfinite(p.yaw) || !std::isfinite(p.spread) || std::fabs(p.x) > net::kMaxCoord ||
            std::fabs(p.y) > net::kMaxCoord || std::fabs(p.z) > net::kMaxCoord)
            break;
        ::coop::gun_sync::OnShot(msg.senderPeerSlot, p);
        break;
    }
    case net::ReliableKind::FlameState: {
        // CLIENT->HOST its flame, HOST->ALL a player's (coop/props/flame_sync).
        if (msg.payloadLen != sizeof(net::FlameStatePayload)) break;
        net::FlameStatePayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        ::coop::flame_sync::OnState(msg.senderPeerSlot, p);
        break;
    }
    case net::ReliableKind::RepeaterCue: {
        // CLIENT->HOST its use of a mic repeater, HOST->ALL a player's (coop/voice/repeater_voice).
        if (msg.payloadLen != sizeof(net::RepeaterCuePayload)) break;
        net::RepeaterCuePayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        ::coop::voice::repeater_voice::OnCue(msg.senderPeerSlot, p);
        break;
    }
    case net::ReliableKind::RepeaterFrame: {
        // CLIENT->HOST its recording's frames, HOST->ALL the recorder's (coop/voice/repeater_voice).
        if (msg.payloadLen != sizeof(net::RepeaterFramePayload)) break;
        net::RepeaterFramePayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        ::coop::voice::repeater_voice::OnFrame(msg.senderPeerSlot, p);
        break;
    }
    case net::ReliableKind::CrankCue: {
        // CLIENT->HOST its crank, HOST->ALL a player's (coop/props/flame_sync).
        if (msg.payloadLen != sizeof(net::CrankCuePayload)) break;
        net::CrankCuePayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        ::coop::flame_sync::OnCrank(msg.senderPeerSlot, p);
        break;
    }
    case net::ReliableKind::PropVerbAsk: {
        // CLIENT->HOST a chest's or hive's verb (coop/props/prop_verb_sync).
        if (session.role() != net::Role::Host || msg.payloadLen != sizeof(net::PropVerbAskPayload)) break;
        net::PropVerbAskPayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        ::coop::prop_verb_sync::OnAsk(msg.senderPeerSlot, p);
        break;
    }
    case net::ReliableKind::PropVerbState: {
        // HOST->ALL a chest's or hive's state (coop/props/prop_verb_sync).
        if (session.role() != net::Role::Client || msg.payloadLen != sizeof(net::PropVerbStatePayload)) break;
        net::PropVerbStatePayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        ::coop::prop_verb_sync::OnState(p);
        break;
    }
    case net::ReliableKind::VendingState: {
        // HOST->ALL a vending machine's balance and stock (coop/props/vending_sync).
        if (session.role() != net::Role::Client || msg.payloadLen != sizeof(net::VendingStatePayload)) break;
        net::VendingStatePayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        if (p.count > net::kVendingMaxItems) break;
        ::coop::vending_sync::OnState(p);
        break;
    }
    case net::ReliableKind::DigHole: {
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
    case net::ReliableKind::CraftRecipe: {
        // HOST->ALL a recipe the host's save learned (coop/props/craft_sync).
        if (session.role() == net::Role::Host || msg.senderPeerSlot != 0 ||
            msg.payloadLen != sizeof(net::CraftRecipePayload)) {
            UE_LOGW("event_feed: a learned recipe the wrong way or of %zu bytes from slot %d -- dropping",
                    static_cast<size_t>(msg.payloadLen), msg.senderPeerSlot);
            break;
        }
        net::CraftRecipePayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        p.name[sizeof(p.name) - 1] = 0;
        ::coop::craft_sync::OnRecipe(p);
        break;
    }
    case net::ReliableKind::CraftAsk: {
        // CLIENT->HOST a craft its player picked at a workbench (coop/props/craft_sync).
        if (session.role() != net::Role::Host || msg.payloadLen != sizeof(net::CraftAskPayload)) {
            UE_LOGW("event_feed: a craft ask the wrong way or of %zu bytes from slot %d -- dropping",
                    static_cast<size_t>(msg.payloadLen), msg.senderPeerSlot);
            break;
        }
        net::CraftAskPayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        p.result[sizeof(p.result) - 1] = 0;
        ::coop::craft_sync::OnAsk(msg.senderPeerSlot, p);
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
    case net::ReliableKind::DoorDentState: {
        // HOST->ALL a hit door's leaves (coop/interactables/door_dent_sync).
        if (session.role() == net::Role::Host || msg.payloadLen != sizeof(net::DoorDentStatePayload)) {
            UE_LOGW("event_feed: a door dent row the wrong way or of %zu bytes from slot %d -- dropping",
                    static_cast<size_t>(msg.payloadLen), msg.senderPeerSlot);
            break;
        }
        net::DoorDentStatePayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        if (p.key.len > sizeof(p.key.data)) break;
        ::coop::door_dent_sync::OnState(p);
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
        // HOST->ALL a bunny doll's place, CLIENT->HOST a drag (coop/props/doll_sync). Exact length.
        if (msg.payloadLen != sizeof(net::DollPosePayload)) break;
        net::DollPosePayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        ::coop::doll_sync::OnPose(p, msg.senderPeerSlot);
        break;
    }
    case net::ReliableKind::EasterEggGive: {
        // CLIENT->HOST an egg for the ominous bunny (coop/world/easter_sync); the handler takes the host's.
        if (msg.payloadLen != sizeof(net::EasterEggGivePayload)) break;
        net::EasterEggGivePayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        ::coop::easter_sync::OnGive(p, msg.senderPeerSlot);
        break;
    }
    case net::ReliableKind::ZombieState: {
        // HOST->ALL a zombie's skin and rise (coop/creatures/zombie_sync); the handler takes a client's.
        if (msg.payloadLen != sizeof(net::ZombieStatePayload)) break;
        net::ZombieStatePayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        ::coop::zombie_sync::OnState(p);
        break;
    }
    case net::ReliableKind::HalloweenPumpkins: {
        // HOST->ALL the Halloween mode's pumpkins (coop/world/halloween_sync); chunked.
        if (msg.payloadLen != sizeof(net::BlobChunkPayload)) break;
        net::BlobChunkPayload chunk{};
        std::memcpy(&chunk, msg.payload, sizeof(chunk));
        ::coop::halloween_sync::OnPumpkinsChunk(chunk);
        break;
    }
    case net::ReliableKind::KerfurHoldState: {
        // HOST->ALL an Omega's held prop and murder mode (coop/creatures/kerfur_hold_sync); the handler takes a client's.
        if (msg.payloadLen != sizeof(net::KerfurHoldStatePayload)) break;
        net::KerfurHoldStatePayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        ::coop::kerfur_hold_sync::OnState(p);
        break;
    }
    case net::ReliableKind::KerfurHoldAsk:
    case net::ReliableKind::KerfurHoldAnswer: {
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
        // CLIENT->HOST an act on the living Erie, HOST->CLIENT its answer (coop/creatures/erie_sync); chunked.
        if (msg.payloadLen != sizeof(net::BlobChunkPayload)) break;
        net::BlobChunkPayload chunk{};
        std::memcpy(&chunk, msg.payload, sizeof(chunk));
        if (msg.kind == net::ReliableKind::EriePlushAsk) ::coop::erie_sync::OnAskChunk(chunk, msg.senderPeerSlot);
        else ::coop::erie_sync::OnAnswerChunk(chunk);
        break;
    }
    case net::ReliableKind::BuildingAsk: {
        // CLIENT->HOST a client's building act (coop/building/building_ask). Chunked; the handler takes the host's alone.
        if (msg.payloadLen != sizeof(net::BlobChunkPayload)) break;
        net::BlobChunkPayload chunk{};
        std::memcpy(&chunk, msg.payload, sizeof(chunk));
        ::coop::building_ask::OnChunk(chunk, msg.senderPeerSlot);
        break;
    }
    case net::ReliableKind::PaperImage: {
        // CLIENT->HOST a paper's finished drawing, HOST->ALL the world's (coop/props/paper_draw_sync). Chunked.
        if (msg.payloadLen != sizeof(net::BlobChunkPayload)) break;
        net::BlobChunkPayload chunk{};
        std::memcpy(&chunk, msg.payload, sizeof(chunk));
        ::coop::paper_draw_sync::OnChunk(chunk, msg.senderPeerSlot);
        break;
    }
    case net::ReliableKind::WindowImage: {
        // HOST->ALL, chunked (coop/interactables/window_dirt_sync); the handler takes the host's alone.
        if (session.role() == net::Role::Host || msg.payloadLen < sizeof(net::BlobChunkPayload)) {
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
        // HOST->ALL, chunked: one tile of the window's picture (coop/interactables/window_dirt_sync), the host's alone.
        if (session.role() == net::Role::Host || msg.payloadLen < sizeof(net::BlobChunkPayload)) {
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
            msg.payloadLen < sizeof(net::WindowSplotchPayload)) {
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
    case net::ReliableKind::PictureAsk:
    case net::ReliableKind::PictureState: {
        // CLIENT->HOST a pick; HOST->ALL a piece's name (coop/props/custom_picture_sync). Exact length.
        net::CustomPicturePayload p{};
        const bool state = msg.kind == net::ReliableKind::PictureState;
        if ((session.role() == net::Role::Host) == state || msg.payloadLen != sizeof(p)) {
            UE_LOGW("event_feed: a custom picture row the wrong way or of %zu bytes from slot %d -- dropping",
                    static_cast<size_t>(msg.payloadLen), msg.senderPeerSlot);
            break;
        }
        std::memcpy(&p, msg.payload, sizeof(p));
        bool sane = p.len <= 94 && p.key.len <= sizeof(p.key.data) && (p.eid != 0) != (p.key.len != 0);
        for (uint8_t i = 0; sane && i < p.len; ++i) sane = p.name[i] >= 32 && p.name[i] != 127;
        if (!sane) {
            UE_LOGW("event_feed: a custom picture row malformed -- dropping");
            break;
        }
        if (state) ::coop::custom_picture_sync::OnState(p);
        else ::coop::custom_picture_sync::OnAsk(msg.senderPeerSlot, p);
        break;
    }
    case net::ReliableKind::TapeState: {
        // HOST->the asker (coop/props/tape_sync). Exact length.
        net::TapeStatePayload p{};
        if (session.role() == net::Role::Host || msg.payloadLen != sizeof(p)) {
            UE_LOGW("event_feed: a tape answer the wrong way or of %zu bytes from slot %d -- dropping",
                    static_cast<size_t>(msg.payloadLen), msg.senderPeerSlot);
            break;
        }
        std::memcpy(&p, msg.payload, sizeof(p));
        if (p.tape == 0 || p.result < net::kTapeMended || p.result > net::kTapeUses) {
            UE_LOGW("event_feed: a tape answer malformed -- dropping");
            break;
        }
        ::coop::tape_sync::OnState(p);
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
        // Any peer to the host, the host to all (coop/items/wall_preview_sync). Exact length.
        if (msg.payloadLen != sizeof(net::WallPreviewPayload)) break;
        net::WallPreviewPayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        ::coop::wall_preview_sync::OnPreview(msg.senderPeerSlot, p);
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
        if (msg.payloadLen < sizeof(net::PropFirePayload)) {
            UE_LOGW("event_feed: prop fire payload too short (%zu < %zu)",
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
    case net::ReliableKind::GroundHoseState:
    case net::ReliableKind::GroundHoseIntent: {
        // GroundHoseState HOST->ALL, GroundHoseIntent CLIENT->HOST; both chunked blobs.
        const bool intent = msg.kind == net::ReliableKind::GroundHoseIntent;
        if (intent != (session.role() == net::Role::Host)) {
            UE_LOGW("event_feed: a garden hose message the wrong way from slot %d -- dropping", msg.senderPeerSlot);
            break;
        }
        if (msg.payloadLen < sizeof(net::BlobChunkPayload)) break;
        net::BlobChunkPayload c{};
        std::memcpy(&c, msg.payload, sizeof(c));
        if (intent) ::coop::ground_hose_sync::OnIntentChunk(c, msg.senderPeerSlot);
        else ::coop::ground_hose_sync::OnStateChunk(c, msg.senderPeerSlot);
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
        if (msg.payloadLen < sizeof(net::BlobChunkPayload)) break;
        net::BlobChunkPayload c{};
        std::memcpy(&c, msg.payload, sizeof(c));
        if (intent) ::coop::build_sync::OnIntentChunk(c, msg.senderPeerSlot);
        else ::coop::build_sync::OnStateChunk(c, msg.senderPeerSlot);
        break;
    }
    case net::ReliableKind::CaveRockState: {
        // HOST->ALL.
        if (session.role() == net::Role::Host || msg.payloadLen < sizeof(net::CaveRockPayload)) {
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
    case net::ReliableKind::OpenContainerState: {
        // HOST->ALL an open container's glued props (coop/props/open_container_sync). Exact length, a count it can hold.
        if (session.role() != net::Role::Client || msg.payloadLen != sizeof(net::OpenContainerStatePayload)) break;
        net::OpenContainerStatePayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        if (!p.containerEid || p.count > net::kOpenContainerItems) break;
        ::coop::open_container_sync::OnState(p);
        break;
    }
    case net::ReliableKind::FloodState:
    case net::ReliableKind::FloodIntent: {
        // FloodState HOST->ALL, FloodIntent CLIENT->HOST.
        const bool intent = msg.kind == net::ReliableKind::FloodIntent;
        if (intent != (session.role() == net::Role::Host) || msg.payloadLen != sizeof(net::FloodPayload)) {
            DropFlood(msg);
            break;
        }
        net::FloodPayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        if (p.damaged > 1 || p.op > net::kFloodOpFix || !std::isfinite(p.level)) {
            DropFlood(msg);
            break;
        }
        if (intent) ::coop::flood_sync::OnIntent(msg.senderPeerSlot, p);
        else ::coop::flood_sync::OnState(p);
        break;
    }
    case net::ReliableKind::PrintAsk:
    case net::ReliableKind::PrintReply:
    case net::ReliableKind::PrintedState:
    case net::ReliableKind::PrintedIntent: {
        // The 3D printer's lane (coop/props/printer_sync): each kind its exact length, the right way, and its text
        // lengths inside their fields.
        const auto k = msg.kind;
        const bool toHost = k == net::ReliableKind::PrintAsk || k == net::ReliableKind::PrintedIntent;
        const size_t want = k == net::ReliableKind::PrintAsk        ? sizeof(net::PrintAskPayload)
                            : k == net::ReliableKind::PrintReply    ? sizeof(net::PrintReplyPayload)
                            : k == net::ReliableKind::PrintedState ? sizeof(net::PrintedStatePayload)
                                                                   : sizeof(net::PrintedIntentPayload);
        if (toHost != (session.role() == net::Role::Host) || msg.payloadLen != want) {
            UE_LOGW("event_feed: a printer message the wrong way or the wrong length from slot %d -- dropping",
                    msg.senderPeerSlot);
            break;
        }
        if (k == net::ReliableKind::PrintAsk) {
            net::PrintAskPayload p{};
            std::memcpy(&p, msg.payload, sizeof(p));
            if (!p.printerEid || !p.nameLen || p.nameLen > net::kPrintNameMax) break;
            bool tailZero = true;  // the name's bytes past its length are zero, as a sender's own struct leaves them
            for (int i = p.nameLen; i < net::kPrintNameMax; ++i) tailZero = tailZero && p.name[i] == 0;
            if (!tailZero) break;
            ::coop::printer_sync::OnAsk(msg.senderPeerSlot, p);
        } else if (k == net::ReliableKind::PrintReply) {
            net::PrintReplyPayload p{};
            std::memcpy(&p, msg.payload, sizeof(p));
            if (!p.printerEid || p.reason > net::kPrintReplyNoPrinter || p.pad[0] || p.pad[1] || p.pad[2]) break;
            ::coop::printer_sync::OnReply(p);
        } else if (k == net::ReliableKind::PrintedState) {
            net::PrintedStatePayload p{};
            std::memcpy(&p, msg.payload, sizeof(p));
            if (!p.eid || p.op > net::kPrintedGone || p.keyLen > net::kPrintKeyMax || p.nameLen > net::kPrintNameMax ||
                p.pad2)
                break;
            if (p.op == net::kPrintedBorn &&
                (!p.nameLen || !PrintBoundsSane(p.half, p.centre) || !std::isfinite(p.loc[0]) || !std::isfinite(p.loc[1]) || !std::isfinite(p.loc[2]) ||
                 !std::isfinite(p.rot[0]) || !std::isfinite(p.rot[1]) || !std::isfinite(p.rot[2])))
                break;
            ::coop::printer_sync::OnState(p);
        } else {
            net::PrintedIntentPayload p{};
            std::memcpy(&p, msg.payload, sizeof(p));
            if (!p.eid || p.op > net::kPrintedBite || p.value > 1 || p.pad) break;
            ::coop::printer_sync::OnIntent(msg.senderPeerSlot, p);
        }
        break;
    }
    case net::ReliableKind::PrinterJob:
    case net::ReliableKind::PrinterJobEnd: {
        // HOST->ALL (coop/props/printer_sync): the exact length, the right way, every float finite and a model name
        // that fits its field.
        const bool begin = msg.kind == net::ReliableKind::PrinterJob;
        const size_t want = begin ? sizeof(net::PrinterJobPayload) : sizeof(net::PrinterJobEndPayload);
        if (session.role() == net::Role::Host || msg.payloadLen != want) {
            UE_LOGW("event_feed: a printer job message the wrong way or the wrong length from slot %d -- dropping",
                    msg.senderPeerSlot);
            break;
        }
        if (begin) {
            net::PrinterJobPayload p{};
            std::memcpy(&p, msg.payload, sizeof(p));
            const float v[] = {p.meshLoc[0], p.meshLoc[1], p.meshLoc[2], p.offset[0], p.offset[1], p.offset[2],
                               p.s,          p.hz,         p.headX,      p.headY,     p.moverY};
            bool sane = p.printerEid && p.job && p.nameLen && p.nameLen <= net::kPrintNameMax &&
                        p.flags <= net::kPrinterJobResumed;
            for (const uint8_t b : p.pad2) sane = sane && b == 0;
            sane = sane && PrintBoundsSane(p.half, p.centre);
            for (const float f : v) sane = sane && std::isfinite(f) && std::fabs(f) <= 1.0e6f;
            if (!sane) break;
            ::coop::printer_sync::OnJob(p);
        } else {
            net::PrinterJobEndPayload p{};
            std::memcpy(&p, msg.payload, sizeof(p));
            if (!p.printerEid || !p.job || p.reason > net::kPrinterJobGone || p.pad) break;
            ::coop::printer_sync::OnJobEnd(p);
        }
        break;
    }
    case net::ReliableKind::SoundAt: {
        // Exact length, and the layout's zero pad. The direction is OnSoundAt's: the host hears clients, a client the host.
        if (msg.payloadLen != sizeof(net::SoundAtPayload)) {
            UE_LOGW("event_feed: a SoundAt of %zu bytes from slot %d -- dropping", static_cast<size_t>(msg.payloadLen),
                    msg.senderPeerSlot);
            break;
        }
        net::SoundAtPayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        if (p.pad != 0) {
            UE_LOGW("event_feed: a SoundAt with a nonzero pad from slot %d -- dropping", msg.senderPeerSlot);
            break;
        }
        ::coop::sound_relay::OnSoundAt(msg.senderPeerSlot, p);
        break;
    }
    case net::ReliableKind::AtvHostState:
    case net::ReliableKind::AtvRequest: {
        // AtvHostState HOST->ALL, AtvRequest CLIENT->HOST.
        const bool request = msg.kind == net::ReliableKind::AtvRequest;
        if (request != (session.role() == net::Role::Host)) {
            UE_LOGW("event_feed: an ATV host message the wrong way from slot %d -- dropping", msg.senderPeerSlot);
            break;
        }
        if (msg.payloadLen < sizeof(net::AtvHostPayload)) {
            UE_LOGW("event_feed: ATV host payload too short (%zu < %zu)",
                    static_cast<size_t>(msg.payloadLen), sizeof(net::AtvHostPayload));
            break;
        }
        net::AtvHostPayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        // A request's body is the judge's to refuse: a malformed one that still names its ATV is answered.
        if (request) {
            ::coop::atv_host_judge::OnRequest(msg.senderPeerSlot, p);
            break;
        }
        if (!std::isfinite(p.fuel) || !std::isfinite(p.health) || p.moduleCount > sizeof(p.modules)) {
            UE_LOGW("event_feed: ATV host state malformed -- dropping");
            break;
        }
        // The battery is -1 (none fitted) or a finite charge of 0 or more, brought into the field's range (the game's solar
        // charge leaves it a fraction past 100); any other value is not read, the state's other fields are.
        if (p.flags & net::kAtvHostBattery) {
            if (std::isfinite(p.battery) && (p.battery == -1.f || p.battery >= 0.f)) {
                if (p.battery >= 0.f) p.battery = ue_wrap::atv::ClampCharge(p.battery);
            } else {
                UE_LOGW("event_feed: ATV host state carries a battery that is neither -1 nor a charge -- its battery is not read");
                p.flags = static_cast<uint8_t>(p.flags & ~net::kAtvHostBattery);
            }
        }
        ::coop::atv_host_sync::OnState(p);
        break;
    }
    case net::ReliableKind::SpillState:
    case net::ReliableKind::SpillIntent: {
        // SpillState HOST->ALL, SpillIntent CLIENT->HOST.
        const bool intent = msg.kind == net::ReliableKind::SpillIntent;
        if (intent != (session.role() == net::Role::Host)) {
            UE_LOGW("event_feed: a spill message the wrong way from slot %d -- dropping", msg.senderPeerSlot);
            break;
        }
        if (msg.payloadLen < sizeof(net::SpillPayload)) {
            UE_LOGW("event_feed: spill payload too short (%zu < %zu)", static_cast<size_t>(msg.payloadLen),
                    sizeof(net::SpillPayload));
            break;
        }
        net::SpillPayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        if (intent) ::coop::spill_sync::OnIntent(msg.senderPeerSlot, p);
        else ::coop::spill_sync::OnState(p);
        break;
    }
    case net::ReliableKind::SpillPour:
    case net::ReliableKind::SpillPourIntent: {
        // SpillPour HOST->ALL, SpillPourIntent CLIENT->HOST.
        const bool intent = msg.kind == net::ReliableKind::SpillPourIntent;
        if (intent != (session.role() == net::Role::Host) || msg.payloadLen < sizeof(net::SpillPourPayload)) {
            UE_LOGW("event_feed: a malformed or misdirected pour from slot %d -- dropping", msg.senderPeerSlot);
            break;
        }
        net::SpillPourPayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        if (intent) ::coop::spill_sync::OnPourIntent(msg.senderPeerSlot, p);
        else ::coop::spill_sync::OnPour(p);
        break;
    }
    case net::ReliableKind::SusHoleIntent: {
        // CLIENT->HOST. The place's finiteness, the ring and the slot's range are the lane's to judge (as the spill case).
        if (session.role() != net::Role::Host || msg.payloadLen < sizeof(net::SusHoleIntentPayload)) {
            UE_LOGW("event_feed: a malformed or misdirected SusHoleIntent from slot %d -- dropping", msg.senderPeerSlot);
            break;
        }
        net::SusHoleIntentPayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        ::coop::sus_hole_intent::OnIntent(session, msg.senderPeerSlot, p);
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
    case net::ReliableKind::ChipScrapAsk: {
        // CLIENT->HOST. The pile, the place and the sender's reach are the lane's to judge (coop::chip_scrap_sync).
        if (session.role() != net::Role::Host || msg.senderPeerSlot < 1 || msg.senderPeerSlot >= net::kMaxPeers ||
            msg.payloadLen != sizeof(net::ChipScrapAskPayload)) {
            UE_LOGW("event_feed: a malformed or misdirected ChipScrapAsk from slot %d -- dropping", msg.senderPeerSlot);
            break;
        }
        net::ChipScrapAskPayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        ::coop::chip_scrap_sync::OnAsk(static_cast<uint8_t>(msg.senderPeerSlot), p);
        break;
    }
    case net::ReliableKind::GarbageBinState: {
        // HOST->ALL, a chunked blob. The payload's size, the side of the link, the body's every length and its version
        // are the module's to judge, counted there.
        ::coop::garbage_bin_sync::OnChunk(session, msg.payload, msg.payloadLen, msg.senderPeerSlot);
        break;
    }
    case net::ReliableKind::ContainerBreakRequest: {
        // CLIENT->HOST op 1, HOST->the requester op 2 or 3. The payload's exact size, the direction, the op and every
        // field are the module's to judge, counted there.
        ::coop::props::container_break::OnMessage(session, msg.senderPeerSlot, msg.payload, msg.payloadLen);
        break;
    }
    case net::ReliableKind::PryAsk: {
        // CLIENT->HOST: a client's crowbar pry of a plank, a radiator or a security TV, asked instead of run. Never
        // relayed. The host's judge (reach, the crowbar last held, class, still stuck) is coop::prop_pry_host.
        if (session.role() != net::Role::Host || msg.senderPeerSlot < 1 || msg.senderPeerSlot >= net::kMaxPeers) {
            UE_LOGW("event_feed: PryAsk dropped (role or sender slot %d)", msg.senderPeerSlot);
            break;
        }
        if (msg.payloadLen != sizeof(net::PryAskPayload)) {
            UE_LOGW("event_feed: PryAsk from slot %d dropped (length %zu)", msg.senderPeerSlot,
                    static_cast<size_t>(msg.payloadLen));
            break;
        }
        net::PryAskPayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        if (p.key.len == 0 || p.key.len > sizeof(p.key.data) || !std::isfinite(p.kickX) || !std::isfinite(p.kickY) ||
            !std::isfinite(p.kickZ)) {
            UE_LOGW("event_feed: PryAsk from slot %d dropped (key length %u or a kick that is not a number)",
                    msg.senderPeerSlot, static_cast<unsigned>(p.key.len));
            break;
        }
        coop::prop_pry_host::OnAsk(session, p, static_cast<uint8_t>(msg.senderPeerSlot));
        break;
    }
    case net::ReliableKind::PryState: {
        // HOST->CLIENT: a pried prop's state. Never relayed; a host has no one to take it from. The receiver is
        // coop::prop_pry_sync::OnState, which counts a key that resolves to no prop here.
        if (session.role() != net::Role::Client) {
            UE_LOGW("event_feed: PryState received on the host -- dropping");
            break;
        }
        if (msg.payloadLen != sizeof(net::PryStatePayload)) {
            UE_LOGW("event_feed: PryState dropped (length %zu)", static_cast<size_t>(msg.payloadLen));
            break;
        }
        net::PryStatePayload p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        if (p.key.len == 0 || p.key.len > sizeof(p.key.data) || (p.brokenMask & ~0x0Fu) != 0) {
            UE_LOGW("event_feed: PryState dropped (key length %u or a joint mask %02x past four joints)",
                    static_cast<unsigned>(p.key.len), static_cast<unsigned>(p.brokenMask));
            break;
        }
        coop::prop_pry_sync::OnState(p);
        break;
    }
    case net::ReliableKind::BucketState:
        ::coop::bucket_sync::OnStateWire(msg.payload, msg.payloadLen, msg.senderPeerSlot);   // HOST->ALL: checked there
        break;
    default:
        return false;  // not a driven-prop kind -> event_feed tries the next family
    }
    return true;  // a driven-prop kind was matched (processed or validation-dropped)
}

}  // namespace coop::event_feed
