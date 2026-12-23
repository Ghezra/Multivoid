// coop/config/config_registry_rows_dev_funguy.inc -- the [dev] row of the Mushroom Duende's drill (coop/creatures/funguy_sync);
// its red arm is funguy_park_off. Included by config_registry_rows_dev_siblings.inc at its end, so each row keeps its place in every
// expansion of the list. The entry forms are config_registry_rows.inc's.

CFG_ENUM(funguy_drill, "funguy_drill", "dev", "off", "off|run", "VOTVCOOP_FUNGUY_DRILL",
    "Drill (every peer, three players): the Mushroom Duende is the host's. The host drops two before slot 2 joins: both must be "
    "shown on slot 1 once landed. Slot 1 runs `awake` on its own copy of the second, which must stay in the ground; the host "
    "wakes the first, which must rise and speak on slot 1. Slot 2 must have both as they stand at its join. Slot 1, sent onto "
    "the first, must be punched. The host says `rig: VERDICT funguy PASS|FAIL|INVALID`; a bound passing says INVALID. Red "
    "funguy_park_off. Lines tagged [FUNGUY-DRILL].")
