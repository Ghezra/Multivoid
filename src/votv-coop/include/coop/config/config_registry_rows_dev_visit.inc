// coop/config/config_registry_rows_dev_visit.inc -- the [dev] row of the main desk's visitors' drill
// (coop/world/screen_visit_sync); its red arm is entity_gaps_off. Included by config_registry_rows_dev_siblings.inc at its end, so each row keeps its place in
// every expansion of the list. The entry forms are config_registry_rows.inc's.

CFG_ENUM(screen_visit_drill, "screen_visit_drill", "dev", "off", "off|run|early", "VOTVCOOP_SCREEN_VISIT_DRILL",
    "Drill (every peer, three players): the main desk's visitors reach every player. Before slot 2 joins the host mints the "
    "TARDIS at the desk's own spot and a Duende on the base toilet: both must stand on slot 1, and on slot 2 at its join. Slot 1 "
    "is then sent into the TARDIS: the host's must leave, and with it every client's. The host says `rig: VERDICT "
    "screen_visit PASS|FAIL|INVALID`; a bound passing says INVALID. "
    "early: slot 2 joins while the TARDIS is still to appear, and must have none until the host's does. Red entity_gaps_off. Lines tagged [VISIT-DRILL].")
