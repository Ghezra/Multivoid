// coop/dev/dev_lanes_fork.cpp -- see coop/dev/dev_lanes.h. The ticks of the drills and probes this fork adds, out of
// dev_lanes.cpp's file: each reads its own config row or environment word once and returns at once while it is off.

#include "coop/dev/dev_lanes.h"

#include "coop/dev/argy_drill.h"
#include "coop/dev/atvspawn_probe.h"
#include "coop/dev/battery_probe.h"
#include "coop/dev/beer_probe.h"
#include "coop/dev/binput_probe.h"
#include "coop/dev/blink_drill.h"
#include "coop/dev/blood_probe.h"
#include "coop/dev/break_birth_drill.h"
#include "coop/dev/broom_drill.h"
#include "coop/dev/carry_probe.h"
#include "coop/dev/cleansound_drill.h"
#include "coop/dev/cookpad_probe.h"
#include "coop/dev/copy_drill.h"
#include "coop/dev/cover_probe.h"
#include "coop/dev/cremdoor_probe.h"
#include "coop/dev/deathhand_probe.h"
#include "coop/dev/deskneedle_probe.h"
#include "coop/dev/dial_probe.h"
#include "coop/dev/dingus_probe.h"
#include "coop/dev/disceject_probe.h"
#include "coop/dev/doll_drill.h"
#include "coop/dev/door_census.h"
#include "coop/dev/droneunhook_probe.h"
#include "coop/dev/entity_probe.h"
#include "coop/dev/event_probe.h"
#include "coop/dev/event_replay_drill.h"
#include "coop/dev/evil_drill.h"
#include "coop/dev/firedmg_probe.h"
#include "coop/dev/fix1220_drill.h"
#include "coop/dev/flood_probe.h"
#include "coop/dev/foam_probe.h"
#include "coop/dev/food_tick_drill.h"
#include "coop/dev/genp_probe.h"
#include "coop/dev/ghost_birth_drill.h"
#include "coop/dev/gravgun_drill.h"
#include "coop/dev/grime_census.h"
#include "coop/dev/hallfood_probe.h"
#include "coop/dev/halluc_probe.h"
#include "coop/dev/held_blast_drill.h"
#include "coop/dev/hit_probe.h"
#include "coop/dev/holder_drill.h"
#include "coop/dev/hostmove_probe.h"
#include "coop/dev/hunger_sleep_probe.h"
#include "coop/dev/issue42_probe.h"
#include "coop/dev/item_trip_probe.h"
#include "coop/dev/kdisc_watch.h"
#include "coop/dev/kdress_probe.h"
#include "coop/dev/kfollow_probe.h"
#include "coop/dev/kgamer_probe.h"
#include "coop/dev/kprint_probe.h"
#include "coop/dev/kwheel_probe.h"
#include "coop/dev/laser_drill.h"
#include "coop/dev/lift_probe.h"
#include "coop/dev/lightsave_probe.h"
#include "coop/dev/miner_probe.h"
#include "coop/dev/perf_sweep.h"
#include "coop/dev/ping_drill.h"
#include "coop/dev/ping_perf.h"
#include "coop/dev/poster_probe.h"
#include "coop/dev/progress_probe.h"
#include "coop/dev/prop_accuracy_drill.h"
#include "coop/dev/prop_census_drift.h"
#include "coop/dev/prop_sweep_verify.h"
#include "coop/dev/puppet_blast_probe.h"
#include "coop/dev/quit_drill.h"
#include "coop/dev/rack_record_probe.h"
#include "coop/dev/radar_blip_drill.h"
#include "coop/dev/radar_probe.h"
#include "coop/dev/rdrone_light_drill.h"
#include "coop/dev/reelspam_probe.h"
#include "coop/dev/rejoininv_probe.h"
#include "coop/dev/roomba_probe.h"
#include "coop/dev/satlog_probe.h"
#include "coop/dev/satpanels_drill.h"
#include "coop/dev/sibling_drill.h"
#include "coop/dev/sit_probe.h"
#include "coop/dev/sky_tp_probe.h"
#include "coop/dev/slip_probe.h"
#include "coop/dev/spent_prop_drill.h"
#include "coop/dev/subclass_probe.h"
#include "coop/dev/tool_drill.h"
#include "coop/dev/tower_poof_probe.h"
#include "coop/dev/ufo_probe.h"
#include "coop/dev/unwise_drill.h"
#include "coop/dev/wall_fill_probe.h"
#include "coop/dev/wall_preview_probe.h"
#include "coop/dev/week2_drill.h"
#include "coop/dev/week3_drill.h"
#include "coop/dev/week4_drill.h"
#include "coop/dev/week5_drill.h"
#include "coop/dev/week6_drill.h"

namespace coop::dev::dev_lanes {

void TickForkDrills(coop::net::Session& session) {
    coop::dev::argy_drill::Tick(&session);
    coop::dev::laser_drill::Tick(&session);
    coop::dev::break_birth_drill::Tick(&session);
    coop::dev::ghost_birth_drill::Tick(&session);
    coop::dev::held_blast_drill::Tick(&session);
    coop::dev::broom_drill::Tick(&session);
    coop::dev::food_tick_drill::Tick(&session);
    coop::dev::sibling_drill::Tick(&session);
    coop::dev::ping_drill::Tick(&session);
    coop::dev::fix1220_drill::Tick(&session);
    coop::dev::ping_perf::Tick(&session);
    coop::dev::holder_drill::Tick(&session);
    coop::dev::copy_drill::Tick(&session);
    coop::dev::tool_drill::Tick(&session);
    coop::dev::unwise_drill::Tick(&session);
    coop::dev::evil_drill::Tick(&session);
    coop::dev::blink_drill::Tick(&session);
    coop::dev::quit_drill::Tick(&session);
    coop::dev::event_replay_drill::Tick(&session);
    coop::dev::doll_drill::Tick(&session);
    coop::dev::prop_accuracy_drill::Tick(&session);
    coop::dev::prop_census_drift::Tick(&session);
    coop::dev::hunger_sleep_probe::Tick(&session);
    coop::dev::beer_probe::Tick(&session);
    coop::dev::progress_probe::Tick(&session);
    coop::dev::satlog_probe::Tick();
    coop::dev::hallfood_probe::Tick(&session);
    coop::dev::lightsave_probe::Tick(&session);
    coop::dev::cremdoor_probe::Tick(&session);
    coop::dev::deskneedle_probe::Tick(&session);
    coop::dev::satpanels_drill::Tick(&session);
    coop::dev::halluc_probe::Tick(&session);
    coop::dev::week2_drill::Tick(&session);
    coop::dev::week3_drill::Tick(&session);
    coop::dev::week4_drill::Tick(&session);
    coop::dev::week5_drill::Tick(&session);
    coop::dev::week6_drill::Tick(&session);
    coop::dev::gravgun_drill::Tick(&session);
    coop::dev::radar_probe::Tick(&session);
    coop::dev::radar_blip_drill::Tick(&session);
    coop::dev::rdrone_light_drill::Tick(&session);
    coop::dev::spent_prop_drill::Tick(&session);
    coop::dev::entity_probe::Tick(&session);
    coop::dev::prop_sweep_verify::Tick(&session);
    coop::dev::perf_sweep::Tick(&session);
    coop::dev::cleansound_drill::Tick(&session);
    coop::dev::sit_probe::Tick(&session);
    coop::dev::kdisc_watch::Tick(&session);
    coop::dev::kfollow_probe::Tick(&session);
    coop::dev::blood_probe::Tick(&session);
    coop::dev::lift_probe::Tick(&session);
    coop::dev::event_probe::Tick(&session);
    coop::dev::kdress_probe::Tick(&session);
    coop::dev::hit_probe::Tick(&session);
    coop::dev::flood_probe::Tick(&session);
    coop::dev::disceject_probe::Tick(&session);
    coop::dev::ufo_probe::Tick(&session);
    coop::dev::roomba_probe::Tick(&session);
    coop::dev::sky_tp_probe::Tick(&session);
    coop::dev::poster_probe::Tick(&session);
    coop::dev::miner_probe::Tick(&session);
    coop::dev::foam_probe::Tick(&session);
    coop::dev::cover_probe::Tick(&session);
    coop::dev::item_trip_probe::Tick(&session);
    coop::dev::cookpad_probe::Tick(&session);
    coop::dev::binput_probe::Tick(&session);
    coop::dev::dial_probe::Tick(&session);
    coop::dev::grime_census::Tick();
    coop::dev::droneunhook_probe::Tick(&session);
    coop::dev::deathhand_probe::Tick(&session);
    coop::dev::genp_probe::Tick(&session);
    coop::dev::carry_probe::Tick(&session);
    coop::dev::door_census::Tick(&session);
    coop::dev::firedmg_probe::Tick(&session);
    coop::dev::reelspam_probe::Tick(&session);
    coop::dev::slip_probe::Tick(&session);
    coop::dev::dingus_probe::Tick(&session);
    coop::dev::kgamer_probe::Tick(&session);
    coop::dev::kprint_probe::Tick(&session);
    coop::dev::kwheel_probe::Tick(&session);
    coop::dev::rack_record_probe::Tick(&session);
    coop::dev::subclass_probe::Tick(&session);
    coop::dev::issue42_probe::Tick(&session);
    coop::dev::battery_probe::Tick(&session);
    coop::dev::hostmove_probe::Tick(&session);
    coop::dev::rejoininv_probe::Tick(&session);
    coop::dev::atvspawn_probe::Tick(&session);
    coop::dev::wall_fill_probe::Tick(&session);
    coop::dev::wall_preview_probe::Tick(&session);
    coop::dev::tower_poof_probe::Tick(&session);
    coop::dev::puppet_blast_probe::Tick(&session);
}

}  // namespace coop::dev::dev_lanes
