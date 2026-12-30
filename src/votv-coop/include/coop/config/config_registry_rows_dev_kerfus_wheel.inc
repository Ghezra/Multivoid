// coop/config/config_registry_rows_dev_kerfus_wheel.inc -- the [dev] rows of the Kerfus wheel's drill
// (coop/dev/kerfus_wheel_drill.h) and its red arms. Included by config_registry_rows_dev_siblings.inc. The entry forms are
// config_registry_rows.inc's.

CFG_ENUM(kerfus_wheel_drill, "kerfus_wheel_drill", "dev", "off", "off|two|three", "VOTVCOOP_KERFUS_WHEEL_DRILL",
    "Drill of the plain kerfur dragged by its wheel and of its on/off (coop/dev/kerfus_wheel_drill.h; `rig: VERDICT "
    "kerfus_wheel`): the host and slot 1 (two), or slot 2 as well, joining while the host drags it (three). It MUTATES the "
    "world.")
CFG_ENUM(kerfus_wheel_red, "kerfus_wheel_red", "dev", "off", "off|hold|seat|load|flip", "VOTVCOOP_KERFUS_WHEEL_RED",
    "Developer red arms of the Kerfus wheel's drill, on every peer; each must FAIL. hold: a hold of the wheel is no hold of "
    "the Kerfus. seat: the wheel is never attached. load: a record loaded onto a client's Kerfus keeps its on/off. flip: a "
    "client's Kerfus turned on by itself stays on.")
