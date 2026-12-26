// coop/config/config_registry_rows_dev_vacuum.inc -- the [dev] rows of a client's vacuum (coop/props/prop_act_host): the red
// arms of the judge's row term, and the drill. Included by config_registry_rows_dev_siblings.inc at its end, so each row
// keeps its place in every expansion of the list. The entry forms are config_registry_rows.inc's.

CFG_FLAG(prop_act_parked_off, "prop_act_parked_off", "dev", false, "VOTVCOOP_PROP_ACT_PARKED_OFF",
    "Developer red arm of the vacuum drill (the HOST): never set. A client's own row on a prop does not count as driving it, so "
    "that client's take of what its vacuum pulls is refused and the drill must say FAIL (coop/props/prop_act_host).")
CFG_FLAG(prop_act_any_row, "prop_act_any_row", "dev", false, "VOTVCOOP_PROP_ACT_ANY_ROW",
    "Developer red arm of the vacuum drill (the HOST): never set. Any client's row on a prop counts as driving it, so a second "
    "client takes what the first one pulls and the drill must say FAIL (coop/props/prop_act_host).")
