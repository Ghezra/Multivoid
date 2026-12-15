// coop/config/config_registry_rows_dev_camera_lane.inc -- the [dev] rows of the camera lanes' drill (coop/dev/camera_lane_drill)
// and its red arms, read by coop/interactables/camera_aim_sync and camera_screen_sync. Included by
// config_registry_rows_dev_siblings.inc, so each row keeps its place in every expansion of the list. The entry forms are
// config_registry_rows.inc's.

CFG_ENUM(camera_lane_drill, "camera_lane_drill", "dev", "off", "off|aim|tv|far|join", "VOTVCOOP_CAMERA_LANE_DRILL",
    "Drill (the host and BOTH clients, the same value): a camera's aim and a TV's camera are the host's. The camera is the "
    "world's camera of smallest key that turns (no Kerfur's). aim: the first client (the asker) is walked to the laptop by the "
    "director and turns the camera through its own setAngle; the host's camera must take the aim and the second client's "
    "(the witness's) copy the host's. tv: the host spawns a TV beside the laptop; the asker binds it to the camera by its "
    "name and sets it as a security screen, as the TV's search box does; the host's TV and the witness's must show the camera. "
    "far: the asker turns the camera from where it joined, out of every screen device's reach; the host must refuse it and the "
    "asker's copy keep the host's aim. join: the host turns the camera and binds a TV before the witness joins; the witness's "
    "copies must take both from the join. The host says `rig: VERDICT camlane-<arm> PASS|FAIL|INVALID`.")
CFG_FLAG(camera_lane_ask_off, "camera_lane_ask_off", "dev", false, "VOTVCOOP_CAMERA_LANE_ASK_OFF",
    "Developer red arm of the camera lanes' drill (the CLIENT): never set. A client's camera turn, rename or TV pick is not "
    "asked of the host: the game's own body runs on its copy alone, and the drill must say FAIL (the asker's copy moved on "
    "its own, the host's never did).")
CFG_FLAG(camera_lane_judge_off, "camera_lane_judge_off", "dev", false, "VOTVCOOP_CAMERA_LANE_JUDGE_OFF",
    "Developer red arm of the camera lanes' drill's far arm (the HOST): never set. A client's turn, rename or TV pick is not "
    "judged for its reach, so a turn from far from every screen device runs and the drill must say FAIL (the far turn ran).")
CFG_FLAG(camera_lane_join_off, "camera_lane_join_off", "dev", false, "VOTVCOOP_CAMERA_LANE_JOIN_OFF",
    "Developer red arm of the camera lanes' drill's join arm (the HOST): never set. A joiner is sent no camera turned and no "
    "TV bound this session, so its copies keep the save's and the drill must say FAIL (the joiner's copy did not take it).")
CFG_STRING(camera_lane_class, "camera_lane_class", "dev", "", "VOTVCOOP_CAMERA_LANE_CLASS", false,
    "Developer (the host and both clients, the same value): the camera lane drill turns only cameras of this class (for "
    "example prop_camera_good_C); a host whose world has none lays one by the laptop. Empty: any turning camera.")
