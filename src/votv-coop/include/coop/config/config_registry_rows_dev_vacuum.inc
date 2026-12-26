// coop/config/config_registry_rows_dev_vacuum.inc -- the [dev] rows of a client's vacuum (coop/props/prop_act_host): the red
// arms of the judge's row term, and the drill. Included by config_registry_rows_dev_siblings.inc at its end, so each row
// keeps its place in every expansion of the list. The entry forms are config_registry_rows.inc's.

CFG_FLAG(prop_act_parked_off, "prop_act_parked_off", "dev", false, "VOTVCOOP_PROP_ACT_PARKED_OFF",
    "Developer red arm of the vacuum drill (the HOST): never set. A client's own row on a prop does not count as driving "
    "it, so that client's take of what its vacuum pulls is refused and the drill must say FAIL (coop/props/prop_act_host).")
CFG_FLAG(prop_act_any_row, "prop_act_any_row", "dev", false, "VOTVCOOP_PROP_ACT_ANY_ROW",
    "Developer red arm of the vacuum drill (the HOST): never set. Any client's row on a prop counts as driving it, so a "
    "second client takes what the first one pulls and the drill must say FAIL (coop/props/prop_act_host).")
CFG_ENUM(vacuum_drill, "vacuum_drill", "dev", "off", "off|run|alone", "VOTVCOOP_VACUUM_DRILL",
    "Drill of a guest's vacuum. run is one launch of a host and two guests (the rig's --clients 2, with --rejoin): a second "
    "guest's take of what the first one pulls is refused, the first takes it, and what a leaver pulled is left for another. "
    "alone is a host with no guest vacuuming a thing in. The host says 'rig: VERDICT vacuum PASS|FAIL|INVALID'. Reds (the "
    "host): prop_act_parked_off, prop_act_any_row. Lines tagged [VACUUM-DRILL].")
CFG_FLAG(vacuum_pull_off, "vacuum_pull_off", "dev", false, "VOTVCOOP_VACUUM_PULL_OFF",
    "Developer red arm of the vacuum drill (the CLIENT): never set. A guest's vacuum does not free the resting copies it pulls "
    "(coop/props/vacuum_pull), so nothing it aims at moves and the drill never sees one pulled.")
