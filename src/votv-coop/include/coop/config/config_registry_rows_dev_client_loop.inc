// coop/config/config_registry_rows_dev_client_loop.inc -- the [dev] red arms of the client loops that put a copy back
// (the alarm's replay, the media device's open, the coordinate tower's retract, the Omega camera's put-back, the car
// charger's cord): one CFG_FLAG each, named for its lane, where one shared env list of arm names stood before. Each set
// arm skips (or undoes) the one call its loop makes, as the game itself might, and every refusal is counted on one
// refusal line naming its arm, so a run shows how often the loop asked again. Included by
// config_registry_rows_dev_siblings.inc, so each row keeps its place in every expansion of the list. The entry forms
// are config_registry_rows.inc's.

CFG_FLAG(alarm_replay_off, "alarm_replay_off", "dev", false, "VOTVCOOP_ALARM_REPLAY_OFF",
    "Developer red: a client's replay of the host's alarm (runTrigger) is not taken while its own detection is "
    "suppressed, so the alarm lane must put the copy right again (issue42_probe loops's red; set on the clients).")
CFG_FLAG(media_device_open_off, "media_device_open_off", "dev", false, "VOTVCOOP_MEDIA_DEVICE_OPEN_OFF",
    "Developer red: a client's open of the host's media link is skipped and counted, as a device whose open never "
    "takes (issue42_probe loops's red; set on the clients).")
CFG_FLAG(fuse_tower_retract_off, "fuse_tower_retract_off", "dev", false, "VOTVCOOP_FUSE_TOWER_RETRACT_OFF",
    "Developer red: a client's retract of a coordinate tower's panel to the host's state is refused, as one the game "
    "does not take (issue42_probe loops's red; set on the clients).")
CFG_FLAG(kerfur_camera_putback_off, "kerfur_camera_putback_off", "dev", false, "VOTVCOOP_KERFUR_CAMERA_PUTBACK_OFF",
    "Developer red: every Omega camera reads as off the laptop's list and its saveInit is not run, as one the game "
    "never lists (entity_probe kcam's red; set on the clients).")
CFG_FLAG(order_bad_count, "order_bad_count", "dev", false, "VOTVCOOP_ORDER_BAD_COUNT",
    "Developer fault: a client's order names more items than an order may hold, so the host must refuse it and the "
    "client get its points and its cart back (order_selftest; set on the client).")
CFG_FLAG(car_charger_cord_off, "car_charger_cord_off", "dev", false, "VOTVCOOP_CAR_CHARGER_CORD_OFF",
    "Developer red: another writer of a client's car charger cord reads it the other way at every look, as a cord "
    "sync of its own would, so the put-back must win (entity_probe charge's red; set on the clients).")
