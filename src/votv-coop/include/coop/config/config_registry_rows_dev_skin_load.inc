// coop/config/config_registry_rows_dev_skin_load.inc -- the [dev] rows of the skin load drill (coop/dev/skin_load_drill.h),
// included by config_registry_rows_dev_siblings.inc. The entry forms are config_registry_rows.inc's.

CFG_ENUM(skin_load_drill, "skin_load_drill", "dev", "off", "off|cost|look", "VOTVCOOP_SKIN_LOAD_DRILL",
    "Drill (the HOST alone in a world, no client): what custom skins cost. Every `.mvskin` of skin_load_dir is checked and built "
    "on one worker thread, then written, mounted, loaded and textured, each step timed ('[SKIN-LOAD]' lines). cost: files "
    "load00..load14.mvskin; fifteen standing bodies, windows of presented frames uncapped (none, Dr. Kel, the shipped "
    "scientists, one custom skin, fifteen), the memory as the skins are let go, and a second mount. look: real_sci.mvskin beside "
    "the shipped scientist, seen from 60 m over the landscape at 2, 10 and 30 m, two window shots each ('rig: SHOT-READY "
    "skin_look_<m>a' and 'b', the view 0.2 degrees apart). Verdict "
    "'rig: VERDICT skin-load PASS|FAIL|INVALID'; PASS means everything was measured.")
CFG_STRING(skin_load_dir, "skin_load_dir", "dev", "", "VOTVCOOP_SKIN_LOAD_DIR", false,
    "[dev] The folder of `.mvskin` files the skin load drill reads (row skin_load_drill).")
CFG_ENUM(skin_load_red, "skin_load_red", "dev", "off", "off|damaged", "VOTVCOOP_SKIN_LOAD_RED",
    "Developer red of the skin load drill: never set otherwise. damaged: one byte of the first skin's triangle list is changed, "
    "so the drill must say FAIL with the check's word.")
