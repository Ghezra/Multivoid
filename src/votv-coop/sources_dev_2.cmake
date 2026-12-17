# votv-coop/sources_dev_2.cmake -- the developer drills and probes (src/coop/dev/) that follow sources_dev.cmake, one
# per line. Split when that list passed the 800-line cap; it is included at its end and appends to the same
# VOTVCOOP_DEV_SOURCES.
list(APPEND VOTVCOOP_DEV_SOURCES
    src/coop/dev/photo_tape_drill_client.cpp
    src/coop/dev/photo_tape_drill_host.cpp
    src/coop/dev/add_component_probe.cpp
    src/coop/dev/argy_drill.cpp
    src/coop/dev/laser_drill.cpp
    src/coop/dev/break_birth_drill.cpp
    src/coop/dev/break_birth_drill_modes.cpp
    src/coop/dev/ghost_birth_drill.cpp
    src/coop/dev/held_blast_drill.cpp
    src/coop/dev/broom_drill.cpp
    src/coop/dev/open_container_drill.cpp
    src/coop/dev/food_tick_drill.cpp
    src/coop/dev/sibling_drill.cpp
    src/coop/dev/ping_drill.cpp
    src/coop/dev/ping_key_drill.cpp
    src/coop/dev/ping_perf.cpp
    src/coop/dev/holder_drill.cpp
    src/coop/dev/copy_drill.cpp
    src/coop/dev/entity_probe_35.cpp
    src/coop/dev/tool_drill.cpp
    src/coop/dev/quit_drill.cpp
    src/coop/dev/event_replay_drill.cpp
    src/coop/dev/blink_drill.cpp
    src/coop/dev/evil_drill.cpp
    src/coop/dev/unwise_drill.cpp
    src/coop/dev/doll_drill.cpp
    src/coop/dev/sibling_drill_more.cpp
    src/coop/dev/entity_probe_36.cpp
    src/coop/dev/entity_probe_37.cpp
    src/coop/dev/entity_probe_38.cpp
    src/coop/dev/entity_probe_39.cpp
    src/coop/dev/entity_probe_40.cpp
)
