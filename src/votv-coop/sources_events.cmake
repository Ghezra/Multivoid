# votv-coop/sources_events.cmake -- the lanes of the actors events bring (the Arirals' ships and reputation, the
# flyovers, the obelisk, the hole, the wanderers, the pillars, the knocks, the event boxes and the skeleton chair),
# one per line.
#
# Split from sources.cmake when that list reached the 800-line cap. sources.cmake includes this and appends
# VOTVCOOP_EVENTS_SOURCES to VOTVCOOP_SOURCES.

set(VOTVCOOP_EVENTS_SOURCES
    src/coop/world/arir_rep_sync.cpp
    src/coop/creatures/arir_feed.cpp
    src/coop/creatures/npc_montage_relay.cpp
    src/coop/world/arir_ship_sync.cpp
    src/coop/world/hole_sync.cpp
    src/coop/creatures/firetank_sync.cpp
    src/coop/creatures/wisp_zap_sync.cpp
    src/coop/world/boar_war_sync.cpp
    src/coop/world/alien_dropper_sync.cpp
    src/coop/creatures/gray_sync.cpp
    src/coop/world/anomaly_ask.cpp
    src/coop/world/hexpillar_sync.cpp
    src/coop/creatures/nisse_sync.cpp
    src/coop/creatures/wolfgang_sync.cpp
    src/coop/creatures/nest_feed.cpp
    src/coop/creatures/birch_sync.cpp
)
