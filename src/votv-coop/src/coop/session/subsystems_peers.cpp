// The client connection edge and the per-slot teardown share the session world-ready gate.
#include "coop/session/subsystems.h"

#include "coop/building/building_join.h"
#include "coop/commands/command_sync.h"
#include "coop/comms/chat_sync.h"
#include "coop/comms/ping.h"
#include "coop/content_fetch/content_fetch.h"
#include "coop/content_policy/host_list.h"
#include "coop/content_policy/policy.h"
#include "coop/creatures/creature_show_host.h"
#include "coop/creatures/erie_carry.h"
#include "coop/creatures/furfur_haunt.h"
#include "coop/creatures/kerfur_command_answer.h"
#include "coop/creatures/kerfur_command_wire.h"
#include "coop/creatures/kerfus_lanes.h"
#include "coop/creatures/let_go_request.h"
#include "coop/creatures/murderfur_hunt.h"
#include "coop/creatures/owner_entity_sync.h"
#include "coop/creatures/served_player.h"
#include "coop/creatures/walker_lanes.h"
#include "coop/creatures/wisp_attack_sync.h"
#include "coop/creatures/wisp_grab_hold.h"
#include "coop/element/bind_wait.h"
#include "coop/interactables/atv_spawn_ask.h"
#include "coop/interactables/comp_sync.h"
#include "coop/interactables/deck_play_sync.h"
#include "coop/interactables/desk_input_sync.h"
#include "coop/interactables/desk_ping_sync.h"
#include "coop/interactables/desk_snd_fx.h"
#include "coop/interactables/device_occupancy.h"
#include "coop/interactables/dish_calib_sync.h"
#include "coop/interactables/dish_hashcode_sync.h"
#include "coop/interactables/drive_payload_sync.h"
#include "coop/interactables/floppy_slot_sync.h"
#include "coop/interactables/garbage_bin_sync.h"
#include "coop/interactables/grime_decal_drain.h"
#include "coop/interactables/sat_console_sync.h"
#include "coop/interactables/signal_catch_sync.h"
#include "coop/interactables/signal_sync.h"
#include "coop/interactables/window_draw_stream.h"
#include "coop/items/broom_stroke.h"
#include "coop/items/hook_sync.h"
#include "coop/items/item_contents.h"
#include "coop/items/player_inventory_sync.h"
#include "coop/moderation/cremate.h"
#include "coop/net/session.h"
#include "coop/object_content/content.h"
#include "coop/player/cave_visit.h"
#include "coop/player/chair_seat.h"
#include "coop/player/hand_record_sync.h"
#include "coop/player/item_activate.h"
#include "coop/player/level_visit.h"
#include "coop/player/puppet_hide.h"
#include "coop/player/puppet_seat.h"
#include "coop/player/sleep_sync.h"
#include "coop/player/stat_orders.h"
#include "coop/props/detector_sync.h"
#include "coop/props/fireext_sync.h"
#include "coop/props/prop_syncer_host.h"
#include "coop/props/remote_prop.h"
#include "coop/props/self_end.h"
#include "coop/props/trash_channel.h"
#include "coop/props/trash_mirror.h"
#include "coop/save/save_transfer.h"
#include "coop/session/fork_subsystems.h"
#include "coop/session/join_beacon.h"
#include "coop/session/power_subsystems.h"
#include "coop/session/props_subsystems.h"
#include "coop/voice/voice_chat.h"
#include "coop/world/bury/bury_host.h"
#include "coop/world/daily_task_sync.h"
#include "coop/world/email_sync.h"
#include "coop/world/flesh_rain_sync.h"
#include "coop/world/ground_hose_sync.h"
#include "coop/world/media_device_sync.h"
#include "coop/world/spill_sync.h"

namespace coop::subsystems {

void ClientConnectEdge(coop::net::Session& session) {
    coop::item_activate::QueueConnectBroadcastForSlot(0);
    coop::save_transfer::ClientNoteConnected();
    coop::content_policy::OnClientConnected();  // this process is a client now: the host's proved key is read, the gates follow its answers
    // The host always has a world: open our send gate toward it immediately (the gate exists for
    // host-to-joiner traffic).
    session.MarkSlotWorldReady(0, true);
}

void DisconnectSlot(coop::net::Session& session, int slot) {
    // The props lanes' part: the snapshot drain to this slot, its half assemblies and seed brackets,
    // and what it had in flight (props_subsystems.h names the calls that stay below).
    coop::subsystems::props::OnPeerLeft(slot);
    // Drop any in-flight save stream and close the world-ready send gate for the departed slot; a
    // rejoin re-opens both fresh.
    coop::save_transfer::CancelForSlot(slot);
    // Nothing to beacon to a peer that left; a recycled slot must start silent rather than
    // inherit the departed joiner's phase.
    coop::join_beacon::CancelForSlot(slot);
    session.MarkSlotWorldReady(slot, false);
    // A slot teardown is a roster row transition: the leaver's half assemblies and seed brackets
    // must not survive into a recycled occupant.
    coop::floppy_slot_sync::OnPeerGone(static_cast<uint8_t>(slot));
    coop::dish_hashcode_sync::OnPeerGone(static_cast<uint8_t>(slot));
    coop::atv_spawn_ask::OnPeerGone(static_cast<uint8_t>(slot));  // its pace and its first-refusal word
    coop::sat_console_sync::OnPeerGone(static_cast<uint8_t>(slot));  // its chunks, owed blobs and pace; the consoles it used run on
    coop::creature_show_host::OnPeerLeft(slot);  // the states marked to go to it alone
    coop::let_go_request::OnPeerLeft(slot);  // the request made of it, and the hold it let pass
    coop::daily_task_sync::OnPeerGone(static_cast<uint8_t>(slot));  // a departed slot is owed no task
    coop::kerfur_command_wire::OnPeerGone(static_cast<uint8_t>(slot));  // a kerfur command it had half sent
    coop::building_join::ClearJoinPieces(slot);  // the piece keys kept at its save cut
    coop::garbage_bin_sync::OnPeerGone(static_cast<uint8_t>(slot));  // a replay it was still owed
    coop::media_device_sync::OnPeerLeft(slot);  // and a refused edit's answer
    coop::kerfur_command_answer::OnPeerGone(static_cast<uint8_t>(slot));  // a consumed-held answer it was owed
    coop::signal_sync::OnDisconnectSlot(slot);
    coop::email_sync::OnDisconnectSlot(slot);
    // Shut the chat lane's per-slot seed gate: the next occupant has none of the history, so it
    // must get its seed before it hears a live line.
    coop::chat_sync::OnSlotDisconnected(slot);
    coop::command_sync::OnSlotDisconnected(slot);  // the leaver's command rate bucket and notice clocks
    coop::moderation::cremate::OnDisconnectSlot(slot);  // the leaver's trip to the crematorium ends
    coop::stat_orders::OnSlotDisconnected(static_cast<uint8_t>(slot));  // every order and query still waiting on the leaver is answered Left
    // Per-slot cleanup: only subsystems with per-slot state are called here; the global-state ones
    // are handled by DisconnectAll.
    coop::trash_mirror::OnDisconnectForSlot(slot);  // phase 1: retire the leaver's trash mirrors BEFORE the generic mirror drain (else the rooted actor leaks)
    coop::trash_channel::OnGrabHolderLeft(session, static_cast<uint8_t>(slot));  // the leaver's carried clump is let go: it falls, streams, lands
    coop::erie_carry::OnPeerLeft(static_cast<uint8_t>(slot));  // and its carried Erie
    coop::broom_stroke::OnPeerLeft(static_cast<uint8_t>(slot));  // the leaver's stroke rate goes with it
    coop::ping::OnPeerLeft(slot);                                  // and its mark
    coop::hand_record_sync::OnPeerLeft(static_cast<uint8_t>(slot));  // the leaver's hand record goes
    coop::item_contents::OnPeerLeft(static_cast<uint8_t>(slot));  // its held pour is dropped; its counts stay for a rejoin
    coop::fireext_sync::OnPeerLeft(static_cast<uint8_t>(slot));  // the leaver's spray ends and its intent tallies are printed
    coop::kerfus_lanes::OnPeerLeft(static_cast<uint8_t>(slot));  // and the Kerfuses it turned on follow the host again (its verbs' queue goes with its slot)
    coop::dish_calib_sync::OnPeerLeft(static_cast<uint8_t>(slot));  // and its precision-intent budget
    coop::drive_payload_sync::OnPeerLeft(static_cast<uint8_t>(slot));  // and its drive rows in assembly, its brought drives
    coop::wisp_grab_hold::OnPeerLeft(static_cast<uint8_t>(slot));  // drop the leaver's grab-window puppet hold
    coop::wisp_attack_sync::OnPeerLeft(static_cast<uint8_t>(slot));  // and the wisps' hold and protection of its slot
    coop::remote_prop::OnDisconnectForSlot(slot);
    coop::prop_syncer_host::OnSlotLeft(static_cast<uint8_t>(slot));  // the rows the leaver synced end, with no word to it
    coop::self_end::OnSlotLeft(static_cast<uint8_t>(slot));  // and it sees no impostor it was asked about
    coop::element::bind_wait::OnSlotLeft(slot);  // and the messages it sent that wait for a prop to bind
    coop::item_activate::OnDisconnectForSlot(slot);
    coop::device_occupancy::OnDisconnectForSlot(slot);  // release a leaver's device claims
    coop::object_content::OnPeerLeft(slot);  // its send set and its snapshot
    coop::content_fetch::OnPeerLeft(slot);  // its asks for files
    coop::content_policy::host_list::OnPeerLeft(slot);  // and the word it was owed
    coop::window_draw_stream::OnPeerLeft(slot);  // and its queued window dabs and dab budget
    coop::desk_input_sync::OnPeerLeft(slot);  // clear a leaver's dangling coordIsPing (its ping would swallow every peer's desk keys)
    coop::desk_ping_sync::OnPeerLeft(static_cast<uint8_t>(slot));  // and its unrun verdict and the scan it pinged
    coop::signal_catch_sync::OnPeerLeft(static_cast<uint8_t>(slot));  // and the catch marked as its
    coop::desk_snd_fx::OnPeerLeft(slot);  // host-owned teardown of the leaver's loop sounds (broadcast OFF)
    coop::deck_play_sync::OnPeerLeft(slot);
    coop::comp_sync::OnPeerLeft(static_cast<uint8_t>(slot));  // and the refiner's decode it began is the host's
    coop::flesh_rain_sync::OnPeerLeft(slot);  // the rain begun for the leaver ends, found by its served record: before that goes
    coop::served_player::OnPeerLeft(static_cast<uint8_t>(slot));  // robots serving the leaver read the host
    coop::murderfur_hunt::OnPeerLeft(static_cast<uint8_t>(slot));  // a murder kerfur that hunted the leaver chooses again
    coop::furfur_haunt::OnPeerLeft(static_cast<uint8_t>(slot));  // a Furfur that haunted the leaver chooses again
    coop::walker_lanes::OnPeerLeft(static_cast<uint8_t>(slot));  // a walker that hunted the leaver chooses again, and the level the leaver sent is dropped
    coop::subsystems::power::OnPeerLeft(static_cast<uint8_t>(slot));  // and its panel presses, generator ops and tower ops
    coop::spill_sync::OnPeerLeft(slot);  // and its spill, mark and wipe budgets
    coop::grime_decal_drain::OnPeerLeft(slot);  // and the decal binds it held
    coop::bury_host::OnPeerLeft(slot);  // and the mound rows it was sent
    coop::voice_chat::OnDisconnectSlot(slot);  // drop the leaver's voice channel + icon state
    coop::puppet_hide::Forget(static_cast<uint8_t>(slot));  // the reasons its copy was hidden for end with it
    coop::chair_seat::OnPeerLeft(static_cast<uint8_t>(slot));  // the chair the leaver sat on is free
    coop::puppet_seat::Forget(static_cast<uint8_t>(slot));  // and the seat its body was held on
    coop::cave_visit::Disconnect(slot);
    coop::level_visit::OnPeerLeft(static_cast<uint8_t>(slot));  // and what its poses said of a visited map
    coop::sleep_sync::OnDisconnectForSlot(slot);  // the leaver's rest state back to awake, told to every client
    coop::owner_entity_sync::OnPeerLeftSlot(slot);  // destroy the leaver's owner-entity mirrors (its eyer dies with it)
    coop::ground_hose_sync::OnPeerLeftSlot(slot);  // the leaver's half-sent hoses
    coop::hook_sync::OnPeerLeftSlot(slot);  // the leaver's OWNER-PHASE hook mirrors; anchored ones are the host's and stay
    coop::player_inventory_sync::OnDisconnectForSlot(slot);  // re-arm the on-join push; the leaver's profile stays held
    coop::fork_subsystems::DisconnectSlot(session, slot);  // Ghezra/Multivoid's lanes
    coop::detector_sync::OnPeerLeft(static_cast<uint8_t>(slot));  // its detector's check budget and what was last heard of it
}

}  // namespace coop::subsystems
