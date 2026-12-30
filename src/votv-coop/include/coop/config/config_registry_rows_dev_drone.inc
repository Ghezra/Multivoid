// coop/config/config_registry_rows_dev_drone.inc -- the [dev] rows of the drones: the hover drill's bump arm and its
// reds, and the remote drone's light drill and its red.
// Included by config_registry_rows_dev.inc after the disc rows. The entry forms are config_registry_rows.inc's.

CFG_FLAG(drone_hover_kick, "drone_hover_kick", "dev", false, "VOTVCOOP_DRONE_HOVER_KICK",
    "Drill arm (the client, with VOTVCOOP_RUN_DRONE_HOVER=1): the client spins its hovering drone copy at 720 deg/s "
    "and pushes it at 300 cm/s twice, as a touch would. A copy out of the physics simulation holds still and the "
    "drill passes; a copy still in it flickers and the drill must say FAIL. Off = no bump.")
CFG_FLAG(drone_hover_body_red, "drone_hover_body_red", "dev", false, "VOTVCOOP_DRONE_HOVER_BODY_RED",
    "Drill red (the client, with VOTVCOOP_RUN_DRONE_HOVER=1 and drone_hover_kick): the client puts its drone copy's "
    "root back into the physics simulation before it samples, the behaviour before the copy left it. The bumped "
    "copy then sits off its path and the host's verdict must be FAIL. Off = the copy stays out of the simulation, "
    "as designed.")
CFG_INT(drone_playback_delay_red_ms, "drone_playback_delay_red_ms", "dev", 0, 0, 400,
    "VOTVCOOP_DRONE_PLAYBACK_DELAY_RED_MS",
    "Drill red (the client, with VOTVCOOP_RUN_DRONE_HOVER=1): when above 0, the drone copy's playback runs this many "
    "milliseconds behind the host's clock whatever the link does, the delay that follows the poses' lateness "
    "switched off. Run with net.fakelag_ms and net.fakejitter_ms on the host (60 and 40): the playback then runs "
    "past the newest pose often, and the drill must say FAIL. 0 = the delay follows the link, as designed.")
CFG_FLAG(rdrone_light_drill, "rdrone_light_drill", "dev", false, "VOTVCOOP_RDRONE_LIGHT_DRILL",
    "Drill (BOTH peers; one client): a remote drone's light is one light for every player. The client turns the host's drone's "
    "light on as the laptop's button does and the host's must show it; the host turns it off and the client's copy must show "
    "that. rig: VERDICT rdrone_light PASS on both, else FAIL. Red: rdrone_light_red (client).")
CFG_FLAG(rdrone_light_red, "rdrone_light_red", "dev", false, "VOTVCOOP_RDRONE_LIGHT_RED",
    "Developer red arm of the remote drone's light drill (the CLIENT): never set. A press of the light is not asked of the host, "
    "so it stays on the client's copy and the drill must say FAIL.")
