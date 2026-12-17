// coop/session/fork_subsystems.cpp -- see coop/session/fork_subsystems.h.

#include "coop/session/fork_subsystems.h"

#include "coop/creatures/kerfur_convert.h"
#include "coop/building/building_ask.h"
#include "coop/creatures/arir_feed.h"      // the hunting Ariral's grab at a client's hand is the host's
#include "coop/creatures/birch_sync.h"    // the Killer Birch is the host's
#include "coop/creatures/erie_sync.h"
#include "coop/creatures/erie_hunt_sync.h"  // the Erie zone's rise and the angry flesh's hunt
#include "coop/creatures/funguy_sync.h"     // the Mushroom Duende's wake and voice
#include "coop/world/cookier_sync.h"        // the Cookier's walk on every machine
#include "coop/creatures/murderfur_sync.h"  // the murderfur's dig is the host's
#include "coop/world/screen_visit_sync.h"   // the signal screen's visitors on every machine
#include "coop/world/world_relay_sync.h"    // world acts the host runs, shown on every peer
#include "coop/world/shared_scare_sync.h"    // the scares and flickers made one for all
#include "coop/creatures/firetank_sync.h"  // the Firetank's flame on every machine
#include "coop/creatures/wisp_zap_sync.h"  // the Thunder Wisp's zap on every machine
#include "coop/world/alien_dropper_sync.h"  // the alien dropper's hints, power and heal on every machine
#include "coop/creatures/hound_sync.h"      // a fossilhound's hit sound on every machine
#include "coop/world/flesh_rain_sync.h"     // the host's flesh rain on every player
#include "coop/world/madness_sync.h"        // the host's madness combat, every player in it
#include "coop/world/boar_war_sync.h"      // the boar war's rumble on every machine
#include "coop/creatures/gray_sync.h"      // the Grays' touch and ATV lockout on every machine
#include "coop/creatures/hunt_target.h"
#include "coop/creatures/kerfur_camera.h"   // a client's Omega camera on its laptop list
#include "coop/creatures/kerfur_color_sync.h"   // a custom-colour kerfur's colour
#include "coop/creatures/kerfur_hold_sync.h"
#include "coop/creatures/kerfur_reports_guard.h"  // an Omega's get-reports walks the dishes once, on the host
#include "coop/creatures/nisse_sync.h"    // the Nisse are the host's
#include "coop/creatures/npc_montage_relay.h"  // a creature's montage starts on every copy
#include "coop/creatures/scout_target.h"   // the Rozital scouts hunt and pin any player
#include "coop/creatures/wolfgang_sync.h" // Wolfgang is the host's
#include "coop/creatures/zombie_sync.h"
#include "coop/interactables/atv_passenger.h"
#include "coop/interactables/battery_charger_sync.h"
#include "coop/interactables/camera_aim_sync.h"
#include "coop/interactables/camera_screen_sync.h"
#include "coop/interactables/camera_watch_sync.h"
#include "coop/interactables/car_charger_sync.h"
#include "coop/items/wall_preview_sync.h"       // a wall builder's aiming preview on every peer
#include "coop/player/chair_seat.h"      // a player sitting on a chair
#include "coop/props/arir_gun_sync.h"  // an arir gun's beam is every player's, its hits the host's
#include "coop/props/bucket_pour.h"  // a client's tipped bucket pours on the host
#include "coop/interactables/laptop_parts.h"
#include "coop/props/coast_grab.h"
#include "coop/props/prop_rest_park.h"
#include "coop/props/container_view_close.h"  // a view into a container ends where the player's reach does
#include "coop/props/doll_sync.h"
#include "coop/props/fishing_sync.h"  // a fishing rod's line, bait and catch, every player's
#include "coop/props/flame_sync.h"  // a flamethrower's flame is every player's, its fires the host's
#include "coop/props/garbage_gun_sync.h"
#include "coop/props/joint_sync.h"  // a weld, a strut and a glue point, the host's
#include "coop/props/open_container_sync.h"
#include "coop/props/photo_sync.h"  // a printed photo's picture is the host's save's on every peer
#include "coop/props/prop_act_curio.h"  // the arir crate alarms the host raised, a furfur altar's flash
#include "coop/props/prop_save_data.h"
#include "coop/props/rdrone_sync.h"  // the remote drone is the host's; a ridden sled its rider's to sync
#include "coop/props/shrimp_eater_authority.h"   // the Arirals eat a shrimp no player is near or watching
#include "coop/props/soap_sync.h"
#include "coop/props/tape_sync.h"   // a tape's repair is the host's
#include "coop/props/verb_birth.h"  // what a client's verb on a shared prop makes is the host's
#include "coop/props/wire_sync.h"  // a wire, its circuit and its parts, the host's
#include "coop/voice/repeater_voice.h"  // a mic repeater's clip and stream are every player's
#include "coop/world/agrav_sync.h"
#include "coop/world/sleep_events.h"  // the eventer's sleep events reach the first player they find
#include "coop/creatures/furfur_haunt.h"  // each Furfur haunts one player, seen by it alone
#include "coop/creatures/furfur_sight.h"  // a client's sighting of the Furfur makes it vanish
#include "coop/props/snowball_scale.h"     // a rolling snowball's size, the host's
#include "coop/props/child_prop_break.h"   // a child prop the host broke goes everywhere
#include "coop/props/velocity_stick.h"     // a thrown blade's stick, the host's
#include "coop/world/skullzone_sync.h"     // the skull ritual, the host's
#include "coop/world/argy_spawner.h"       // the argy ritual's spawner, the host's for every player
#include "coop/world/church_state_sync.h"  // the angry church's anger and harvests, the host's
#include "coop/world/world_speed_sync.h"  // a time clock's world speed, the host's
#include "coop/world/evil_ending_sync.h"  // the Evil's ending, every player's, its evil erased after
#include "coop/player/run_end_deliver.h"  // a client's run-ending run on the host's copy goes to it
#include "coop/creatures/nest_feed.h"       // a feed of Wolfgang's egg pile, the host's
#include "coop/world/anomaly_ask.h"       // a client asks the host to run an Anomalous act
#include "coop/world/arir_rep_sync.h"   // the Arirals' reputation is the host's
#include "coop/world/arir_ship_sync.h"   // the Ariral ship in the sky
#include "coop/world/arir_tower_ship_sync.h"   // the tower's Ariral ship is the host's
#include "coop/world/cave_rock_sync.h"   // the Antibreather cave's entrance
#include "coop/world/creature_event_relay.h"  // the host's creature events, carried to every client's count
#include "coop/world/easter_sync.h"
#include "coop/world/event_box_authority.h"   // a shared event box fires on the host alone
#include "coop/world/flyover_sync.h"    // the sixth week's flyovers on every machine
#include "coop/world/halloween_sync.h"
#include "coop/world/hexpillar_sync.h"    // the basalt pillars are the host's
#include "coop/world/hole_sync.h"       // the Hole Repair opens on every machine
#include "coop/world/host_event_presence.h"   // a host-only event counts on every client
#include "coop/world/obelisk_sync.h"   // the warning obelisk falls on every machine
#include "coop/world/prank_sync.h"
#include "coop/world/sirenpost_sync.h"     // the siren post in one place for every player
#include "coop/world/wanderer_sync.h"     // the ghost log, booth, sheet ghost and William in one place
#include "coop/dev/perf_probe.h"
#include "ue_wrap/core/walk_timer.h"

namespace coop::fork_subsystems {

void InstallLoadWatchers(coop::net::Session& session) {
    coop::erie_sync::Install(&session);  // a client's acts on the living Erie
    coop::zombie_sync::Install(&session);      // a zombie's skin and its rise from the ground
    coop::halloween_sync::Install(&session);   // the Halloween pumpkins, and the alien dropper's descent
    coop::prank_sync::Install(&session);       // the hidden flag of the jumping alien and the ominous bunny
    coop::easter_sync::Install(&session);      // a client's Easter egg for the ominous bunny
    coop::hunt_target::Install(&session);      // the host's hunters go for the nearest player
    coop::kerfur_hold_sync::Install(&session);  // an Omega's carried object and murder mode, a client's take_object
}

void Install(coop::net::Session& session) {
    coop::coast_grab::Install();     // a coasting prop's grab prelude
    coop::kerfur_camera::Install();  // the laptop's camera list's two writers
    coop::laptop_parts::Install();   // the laptop parts' pickupObject guard
    coop::wire_sync::Install(&session);  // a wire, its circuit and its parts, the host's
    coop::joint_sync::Install(&session);  // a weld, a strut and a glue point, the host's
    coop::photo_sync::Install(&session);  // a printed photo's picture is the host's save's on every peer
    coop::tape_sync::Install(&session);   // a tape's repair is the host's
    coop::bucket_pour::Install(&session);  // a client's tipped bucket pours on the host
    coop::rdrone_sync::Install(&session);  // the remote drone is the host's; a ridden sled its rider's to sync
    coop::kerfur_color_sync::Install(&session);  // a custom-colour kerfur's colour: the host's
    coop::arir_ship_sync::Install(&session);  // the Ariral ship in the sky
    coop::arir_rep_sync::Install(&session);  // the Arirals' reputation is the host's
    coop::arir_feed::Install(&session);  // the hunting Ariral's grab at a client's hand is the host's
    coop::npc_montage_relay::Install(&session);  // a creature's montage starts on every copy
    coop::scout_target::Install(&session);  // the Rozital scouts hunt and pin any player
    coop::hole_sync::Install(&session);      // the Hole Repair opens on every machine
    coop::firetank_sync::Install(&session);  // the Firetank's flame on every machine
    coop::wisp_zap_sync::Install(&session);  // the Thunder Wisp's zap on every machine
    coop::boar_war_sync::Install(&session);  // the boar war's rumble on every machine
    coop::alien_dropper_sync::Install(&session);  // the alien dropper's hints, power and heal on every machine
    coop::hound_sync::Install(&session);          // a fossilhound's hit sound on every machine
    coop::flesh_rain_sync::Install(&session);     // the host's flesh rain on every player
    coop::madness_sync::Install(&session);        // the host's madness combat, every player in it
    coop::erie_hunt_sync::Install(&session);      // the Erie zone's rise and the angry flesh's hunt
    coop::funguy_sync::Install(&session);         // the Mushroom Duende's wake and voice
    coop::cookier_sync::Install(&session);        // the Cookier's walk on every machine
    coop::murderfur_sync::Install(&session);      // the murderfur's dig is the host's
    coop::screen_visit_sync::Install(&session);   // the signal screen's visitors on every machine
    coop::world_relay_sync::Install(&session);    // world acts the host runs, shown on every peer
    coop::shared_scare_sync::Install(&session);   // the scares and flickers made one for all
    coop::gray_sync::Install(&session);      // the Grays' touch and ATV lockout on every machine
    coop::anomaly_ask::Install(&session);    // a client asks the host to run an Anomalous act
    coop::hexpillar_sync::Install(&session); // the basalt pillars are the host's
    coop::nisse_sync::Install(&session);     // the Nisse are the host's
    coop::sleep_events::Install(&session);   // the eventer's sleep events, the first waker's or dreamer's
    coop::furfur_sight::Install(&session);   // a client's sighting of the Furfur
    coop::velocity_stick::Install(&session);  // a thrown blade's stick, the host's
    coop::snowball_scale::Install(&session);  // a rolling snowball's size, the host's
    coop::child_prop_break::Install(&session);  // a child prop the host broke goes everywhere
    coop::skullzone_sync::Install(&session);  // the skull ritual, the host's
    coop::argy_spawner::Install(&session);    // the argy ritual's spawner, for every player
    coop::church_state_sync::Install(&session);  // the angry church's anger and harvests
    coop::world_speed_sync::Install(&session);   // a time clock's world speed
    coop::evil_ending_sync::Install(&session);   // the Evil's ending, every player's
    coop::run_end_deliver::Install(&session);    // a client's run-ending, delivered to it
    coop::nest_feed::Install(&session);       // a feed of Wolfgang's egg pile
    coop::furfur_haunt::Install(&session);   // the player each Furfur haunts
    coop::wolfgang_sync::Install(&session);  // Wolfgang is the host's
    coop::birch_sync::Install(&session);     // the Killer Birch is the host's
    coop::shrimp_eater_authority::Install(&session);  // the Arirals' shrimp eating
    coop::cave_rock_sync::Install(&session);  // the Antibreather cave's entrance
    coop::chair_seat::Install(&session);  // a player sitting on a chair
    coop::battery_charger_sync::Install(&session);  // the battery charger's slots: the host's rows, a client's put and take
    coop::agrav_sync::Install(&session);  // the Ariral's float, the props it lifts on every peer
    coop::car_charger_sync::Install(&session);  // the car charger's clips and a loose ATV battery's charge
    coop::fishing_sync::Install(&session);  // a fishing rod: every player's line, its bait and its catch, the rolls the host's
    coop::wall_preview_sync::Install(&session);  // a wall builder's preview: its holder sends it, each mirror shows it
    coop::atv_passenger::Install(&session);  // this player in an ATV's passenger spot
    coop::building_ask::Install(&session);  // a client's building acts, asked of the host
    coop::camera_watch_sync::Install(&session);  // a camera's green light: any player watches it
    coop::camera_aim_sync::Install(&session);  // a camera points where its turner pointed it
    coop::soap_sync::Install(&session);  // a soap bar's uses are the host's
    coop::flame_sync::Install(&session);  // a flamethrower's flame is every player's, its fires the host's
    coop::arir_gun_sync::Install(&session);  // an arir gun's beam is every player's, its hits the host's
    coop::camera_screen_sync::Install(&session);  // a camera's name and a TV's camera are the host's
    coop::garbage_gun_sync::Install(&session);  // a client's garbage gun clump is made by the host
    coop::open_container_sync::Install(&session);  // an open container's glued props, the host's
    coop::doll_sync::Install(&session);  // a bunny doll: the host's, by its save key, on every peer
    coop::verb_birth::Install(&session);  // a client's verb on a shared prop: what it makes is the host's
    coop::kerfur_reports_guard::Install(&session);  // one get-reports chain per Omega, on the host alone
}

void DisconnectSlot(coop::net::Session& session, int slot) {
    (void)session;
    coop::photo_sync::OnPeerGone(static_cast<uint8_t>(slot));  // a picture it had half sent
    coop::wall_preview_sync::OnPeerLeft(static_cast<uint8_t>(slot));  // the leaver's preview goes
    coop::chair_seat::OnPeerLeft(slot);  // the chair it sat on is free
    coop::building_ask::OnPeerLeftSlot(slot);  // and its half-sent asks
    coop::kerfur_hold_sync::OnPeerLeftSlot(slot);
    coop::erie_sync::OnPeerLeftSlot(slot);
    coop::camera_watch_sync::OnPeerLeftSlot(slot);  // the leaver watches nothing
    coop::evil_ending_sync::OnPeerLeftSlot(slot);  // the Evil's ending waits for it no more
}

void ConnectReplayForSlot(int slot) {
    coop::zombie_sync::OnPeerWorldReady(slot);        // every zombie's skin, hidden flag and rise
    coop::hound_sync::OnPeerWorldReady(slot);         // every hound out of the ground
    coop::cookier_sync::OnPeerWorldReady(slot);       // a walking Cookier's show
    coop::murderfur_sync::OnPeerWorldReady(slot);     // the murderfur's digs and their steps
    coop::flesh_rain_sync::OnPeerWorldReady(slot);    // a rain falling as it joins
    coop::world_relay_sync::OnPeerWorldReady(slot);   // the sky UFOs where the host's are
    coop::screen_visit_sync::OnPeerWorldReady(slot);  // a standing TARDIS and Duende
    coop::kerfur_hold_sync::OnPeerWorldReady(slot);   // every Omega's carried object, murder mode and ATV seat
    coop::halloween_sync::OnPeerWorldReady(slot);     // the pumpkins and the master's count
    coop::prank_sync::OnPeerWorldReady(slot);         // the pranks' hidden flags and places, told again
    coop::flame_sync::OnPeerWorldReady(slot);         // every flamethrower lit now
    coop::church_state_sync::OnPeerWorldReady(slot);  // the church's anger and harvests
    coop::world_speed_sync::OnPeerWorldReady(slot);   // a time clock's world speed
    coop::skullzone_sync::OnPeerWorldReady(slot);     // the skull ritual's state
    coop::sleep_events::QueueConnectBroadcastForSlot(slot);  // the host's waiting dreamer
    coop::madness_sync::OnPeerWorldReady(slot);       // the madness combat, joined
}

void Tick(coop::net::Session& session) {
    namespace PP = coop::dev::perf_probe;
    { PP::Scope _s{PP::Bucket::Interactable}; ue_wrap::ScopedWalkTimer _w{"sync:joint_sync"}; coop::joint_sync::Tick(); }
    { PP::Scope _s{PP::Bucket::Interactable}; ue_wrap::ScopedWalkTimer _w{"sync:wire_sync"}; coop::wire_sync::Tick(); }
    { PP::Scope _s{PP::Bucket::Interactable}; ue_wrap::ScopedWalkTimer _w{"sync:tape_sync"}; coop::tape_sync::Tick(); }
    { PP::Scope _s{PP::Bucket::Interactable}; ue_wrap::ScopedWalkTimer _w{"sync:photo_sync"}; coop::photo_sync::Tick(); }
    coop::kerfur_color_sync::Tick();  // the picker's watches, a client's asks and the colours it parked
    coop::kerfur_convert::PaintGamerCopies();  // a client's gamer Omega copy gets the rainbow its own tick paints
    coop::battery_charger_sync::Tick();  // the host's rows of the chargers that changed, a client's parked rows
    coop::agrav_sync::Tick();  // the host's watch of the float's bodies
    coop::car_charger_sync::Tick();  // the host's clip and charge rows, a client's clip moves
    { PP::Scope _s{PP::Bucket::Interactable}; ue_wrap::ScopedWalkTimer _w{"sync:fishing"}; coop::fishing_sync::Tick(); }  // the holder's rod told; HOST: the mirrors' bait and catches
    coop::atv_passenger::Tick();  // this player's passenger ask, its seat and the seat's end
    coop::building_ask::Tick();  // the host's queues of clients' building acts
    { PP::Scope _s{PP::Bucket::Interactable}; ue_wrap::ScopedWalkTimer _w{"sync:propsave"}; coop::prop_save_data::Drive(); }  // budgeted park applies + the 1 Hz assembler sweep
    { PP::Scope _s{PP::Bucket::Interactable}; ue_wrap::ScopedWalkTimer _w{"sync:camera_watch_sync"}; coop::camera_watch_sync::Tick(); }
    { PP::Scope _s{PP::Bucket::Interactable}; ue_wrap::ScopedWalkTimer _w{"sync:camera_aim_sync"}; coop::camera_aim_sync::Tick(); }
    { PP::Scope _s{PP::Bucket::Interactable}; ue_wrap::ScopedWalkTimer _w{"sync:camera_screen_sync"}; coop::camera_screen_sync::Tick(); }
    { PP::Scope _s{PP::Bucket::Interactable}; ue_wrap::ScopedWalkTimer _w{"sync:coast_grab"}; coop::coast_grab::Tick(session); }
    { PP::Scope _s{PP::Bucket::Interactable}; ue_wrap::ScopedWalkTimer _w{"sync:rest_park"}; coop::prop_rest_park::Tick(session); }
    { PP::Scope _s{PP::Bucket::Interactable}; ue_wrap::ScopedWalkTimer _w{"sync:soap_sync"}; coop::soap_sync::Tick(); }
    coop::prop_act_curio::Tick();  // the few arir crate alarms the host raised end at their ten seconds; a furfur altar's flash
    { PP::Scope _s{PP::Bucket::Interactable}; ue_wrap::ScopedWalkTimer _w{"sync:flame_sync"}; coop::flame_sync::Tick(); }
    { PP::Scope _s{PP::Bucket::Interactable}; ue_wrap::ScopedWalkTimer _w{"sync:arir_gun_sync"}; coop::arir_gun_sync::Tick(); }
    { PP::Scope _s{PP::Bucket::Interactable}; ue_wrap::ScopedWalkTimer _w{"sync:kerfur_reports_guard"}; coop::kerfur_reports_guard::Tick(); }
    { PP::Scope _s{PP::Bucket::Interactable}; coop::open_container_sync::Tick(session); }  // HOST: each open container's glued props; client: glue its copies
    { PP::Scope _s{PP::Bucket::Interactable}; coop::doll_sync::Tick(session); }  // HOST: each doll's place; client: its drag
    coop::creature_event_relay::Tick();  // CLIENT: the killer wisp mirrors' per-viewer event, the loop their parked tick stops
    { PP::Scope _s{PP::Bucket::Interactable}; ue_wrap::ScopedWalkTimer _w{"sync:wall_preview"}; coop::wall_preview_sync::Tick(); }  // a wall builder's preview; a custom picture's name
    // The fork-only lanes' ticks.
    coop::arir_feed::Tick();
    coop::birch_sync::Tick();
    coop::bucket_pour::Tick();
    coop::chair_seat::Tick();
    coop::erie_sync::Tick();
    coop::firetank_sync::Tick();
    coop::wisp_zap_sync::Tick();
    coop::boar_war_sync::Tick();
    coop::alien_dropper_sync::Tick();
    coop::hound_sync::Tick();
    coop::flesh_rain_sync::Tick();
    coop::madness_sync::Tick();
    coop::erie_hunt_sync::Tick();
    coop::funguy_sync::Tick();
    coop::murderfur_sync::Tick();
    coop::world_relay_sync::Tick();
    coop::gray_sync::Tick();
    coop::halloween_sync::Tick();
    coop::hexpillar_sync::Tick();
    coop::hole_sync::Tick();
    coop::hunt_target::Tick();
    coop::kerfur_camera::Tick(session);
    coop::kerfur_hold_sync::Tick();
    coop::nisse_sync::Tick();
    coop::sleep_events::Tick();
    coop::snowball_scale::Tick();
    coop::furfur_sight::Tick();
    coop::furfur_haunt::Tick();
    coop::npc_montage_relay::Tick();
    coop::prank_sync::Tick();
    coop::rdrone_sync::Tick();
    coop::scout_target::Tick();
    coop::wolfgang_sync::Tick();
    coop::zombie_sync::Tick();
}

}  // namespace coop::fork_subsystems
