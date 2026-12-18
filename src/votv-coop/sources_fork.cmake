# votv-coop/sources_fork.cmake -- the Ghezra/Multivoid fork's own translation units that no other list
# (sources_props, _world, _dev and the rest) holds, one per line.
#
# Split from sources.cmake when the fork's lines took it past the 800-line cap: sources.cmake stays
# upstream's list, so an upstream merge meets its own lines. sources.cmake includes this and appends
# VOTVCOOP_FORK_SOURCES to VOTVCOOP_SOURCES.

set(VOTVCOOP_FORK_SOURCES
    src/coop/dispatch/event_dispatch_fork_props.cpp
    src/coop/dispatch/event_dispatch_fork_world.cpp
    src/coop/creatures/kerfur_reports_guard.cpp
    src/coop/creatures/scout_target.cpp
    src/coop/creatures/roach_glide.cpp
    src/coop/world/bed_fire.cpp
    src/coop/world/sleep_events.cpp
    src/coop/world/skullzone_sync.cpp
    src/coop/world/argy_spawner.cpp
    src/coop/world/church_state_sync.cpp
    src/coop/world/world_speed_sync.cpp
    src/coop/world/evil_ending_sync.cpp
    src/coop/creatures/furfur_haunt.cpp
    src/coop/creatures/furfur_sight.cpp
    src/coop/world/agrav_sync.cpp
    src/coop/interactables/radar_mods_sync.cpp
    src/coop/building/building_laid.cpp
    src/coop/building/building_laid_ask.cpp
    src/coop/building/building_laid_judge.cpp
    src/coop/session/fork_subsystems.cpp
    src/coop/interactables/battery_charger_sync.cpp
    src/coop/interactables/car_charger_sync.cpp
    src/coop/interactables/camera_watch_sync.cpp
    src/coop/interactables/camera_aim_sync.cpp
    src/coop/interactables/camera_screen_sync.cpp
    src/ue_wrap/actors/photo_store.cpp
    src/coop/voice/radio_fx.cpp
    src/harness/autotest/level_visit_hook.cpp
    src/harness/autotest/autotest_switch_oillamp.cpp
    src/harness/autotest/autotest_wire_drill.cpp
    src/harness/autotest/autotest_wire_drill_host.cpp
    src/harness/autotest/autotest_wire_drill_client.cpp
    src/harness/autotest/autotest_joint_drill.cpp
    src/harness/autotest/autotest_joint_drill_host.cpp
    src/harness/autotest/autotest_joint_drill_client.cpp
    src/harness/autotest/autotest_wire_parts_drill.cpp
    src/harness/autotest/autotest_wire_parts_drill_host.cpp
    src/harness/autotest/autotest_wire_parts_drill_client.cpp
    src/harness/autotest/autotest_upgrade_buy.cpp
    src/harness/autotest/autotest_info_hint.cpp
    src/harness/autotest/autotest_beam_sweep.cpp
    src/harness/autotest/autotest_class_dump.cpp
    src/harness/autotest/autotest_cook_state.cpp
    src/harness/autotest/autotest_radio_state.cpp
    src/harness/autotest/autotest_tv_state.cpp
    src/harness/autotest/autotest_level_travel.cpp
    src/harness/autotest/autotest_join_drop.cpp
    src/harness/autotest/autotest_crowbar.cpp
    src/harness/autotest/autotest_data_case.cpp
    src/harness/autotest/autotest_atv_passenger.cpp
    src/harness/autotest/autotest_atv_passenger_01.cpp
    src/harness/autotest/autotest_atv_passenger_02.cpp
    src/harness/autotest/autotest_atv_passenger_03.cpp
    src/harness/autotest/autotest_kerfus_wheels.cpp
    src/harness/autotest/autotest_vidcam_drop.cpp
    src/harness/autotest/autotest_backrooms_probe.cpp
    src/coop/creatures/kerfur_camera.cpp
    src/coop/creatures/kerfur_color_sync.cpp
    src/coop/interactables/atv_passenger.cpp
    src/coop/items/wall_preview_sync.cpp
    src/coop/player/chair_seat.cpp
    src/coop/props/shrimp_eater_authority.cpp
    src/coop/voice/repeater_voice.cpp
    src/coop/voice/jam_notice.cpp
    src/coop/world/cave_rock_sync.cpp
    src/coop/interactables/laptop_parts.cpp
    src/coop/player/skin_outfit.cpp
    src/coop/comms/ping.cpp
    src/coop/player/run_end_quit.cpp
    src/coop/player/run_end_deliver.cpp
    src/coop/creatures/hound_sync.cpp
    src/coop/creatures/murderfur_sync.cpp
    src/coop/player/level_visit_maps.cpp
    src/coop/player/level_visit_cave.cpp
    src/ui/key_name.cpp
    src/ui/ping_key_pane.cpp
    src/ui/ping_view.cpp
    src/harness/autotest/level_visit_calls.cpp
)

# The event actors' lanes, Ghezra/Multivoid's too.
include(${CMAKE_CURRENT_LIST_DIR}/sources_events.cmake)
list(APPEND VOTVCOOP_FORK_SOURCES ${VOTVCOOP_EVENTS_SOURCES})
