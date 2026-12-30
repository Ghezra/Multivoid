// coop/config/config_registry_rows_dev_week3.inc -- the [dev] row of the story's third week's drill: its red arms.
// Included by config_registry_rows_dev.inc after its last row, as _dev_week2.inc is, so each row keeps its place in
// every expansion of the list. The entry forms are config_registry_rows.inc's.

CFG_ENUM(week3_red, "week3_red", "dev", "off", "off|tower_open|note_local|blip_local|blip_host_near", "VOTVCOOP_WEEK3_RED",
    "Developer red arm of the week three drill: never set; set on EVERY peer. tower_open: every peer's radio-tower "
    "Ariral ship is its own, so a ship at a client's player must FAIL to show on the host. note_local (the client): "
    "the lantern prank's notepad runs its use on the client, so the Ariral it sends must FAIL to show on the host. "
    "blip_local (the host): the prank's radar blips are no shared actors; blip_host_near (the host): a blip's near check reads "
    "the host's camera alone: the radar blip drill must say FAIL to either.")
CFG_FLAG(radar_blip_drill, "radar_blip_drill", "dev", false, "VOTVCOOP_RADAR_BLIP_DRILL",
    "Drill (EVERY peer): the lantern prank's radar blips are the host's and end for whoever comes near. The host fires the prank "
    "and names a blip; slot 1's copy takes its next hop, slot 1 holds none of its own, then stands by it, and it must end on "
    "both. rig: VERDICT radar_blip PASS, FAIL or INVALID. Reds: week3_red=blip_local, week3_red=blip_host_near (host).")
