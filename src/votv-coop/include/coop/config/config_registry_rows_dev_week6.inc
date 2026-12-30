// coop/config/config_registry_rows_dev_week6.inc -- the [dev] row of the story's sixth week's drill: its red arm.
// Included by config_registry_rows_dev.inc after _dev_week5.inc, so each row keeps its place in every expansion of the
// list. The entry forms are config_registry_rows.inc's.

CFG_ENUM(week6_red, "week6_red", "dev", "off", "off|flyover_host|gravgun_local", "VOTVCOOP_WEEK6_RED",
    "Developer red arm of the week six drill: never set; set on EVERY peer. flyover_host: the peeping UFO, the "
    "Rozital mothership and the drop saucers stay the host's alone, so a client must FAIL to see them. "
    "gravgun_local: every player's gravity gun component shoots for this machine's player, as before.")
CFG_FLAG(krampus_owner_off, "krampus_owner_off", "dev", false, "VOTVCOOP_KRAMPUS_OWNER_OFF",
    "Developer red of the entity probe's krampustree (a client): its copy of the Krampus gets no owner, so nobody there sees "
    "it, as before (coop/creatures/npc_mirror_families).")
CFG_FLAG(atv_wash_off, "atv_wash_off", "dev", false, "VOTVCOOP_ATV_WASH_OFF",
    "Developer red of the entity probe's atvwash (every peer): a wash of an ATV another machine syncs stays on the copy it was "
    "made on, so the syncer's next block puts the dirt back, as before (coop/interactables/atv_wash).")
CFG_FLAG(surface_wash_off, "surface_wash_off", "dev", false, "VOTVCOOP_SURFACE_WASH_OFF",
    "Developer red of the entity probe's surfwash (every peer): a wash of a sink, a toilet, a shower or a loose ATV wheel, and "
    "a toilet's use, stay on the copy they were made on, as before (coop/interactables/surface_wash, coop/props/prop_act_wheel).")
CFG_FLAG(wheel_fix_off, "wheel_fix_off", "dev", false, "VOTVCOOP_WHEEL_FIX_OFF",
    "Developer red of the entity probe's wheelfix (every peer): a toolbox's repair of a loose ATV wheel stays on the copy it "
    "was made on, as before (coop/props/prop_act_wheel).")
