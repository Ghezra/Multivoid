// coop/config/config_registry_rows_dev_photo_tape.inc -- the [dev] rows of the printer camera drill
// (coop/props/photo_sync): its arms and its reds; the office tape's arms are upstream's prop_tape_drill. Included by config_registry_rows_dev_siblings.inc
// after the puppet gravity gun's rows, so each row keeps its place in every expansion of the list. The entry forms are
// config_registry_rows.inc's.

CFG_ENUM(photo_tape_drill, "photo_tape_drill", "dev", "off", "off|photo|photo-forged|photo-join",
    "VOTVCOOP_PHOTO_TAPE_DRILL",
    "Drill, a printed photo's picture is the host's; set on the host, slot 1 and slot 2 (the rig's three players, slot 2 "
    "joining after slot 1). photo: slot 1 pockets a paper and clicks a printer camera lying in the world with its hand "
    "empty: the print is asked and refused (no camera in the hand); then it takes a printer camera into its hand and "
    "clicks: granted, its paper taken, its capture filed by the host for slot 1 and pocketed as that photo, and slot 2 "
    "holds the same picture at that index. photo-forged: slot 1 sends a capture the host never granted; the host must "
    "refuse it. photo-join: slot 1 prints inside slot 2's join (after its world is taken, before its world-ready); slot "
    "2's picture at that index must be the host's. Each arm ends on rig: VERDICT photo-tape PASS|FAIL|INVALID. Reds: "
    "photo_ask_off and photo_grant_off for photo, photo_grant_off for photo-forged, photo_join_off for photo-join. It "
    "MUTATES the world (props are dropped).")
CFG_FLAG(photo_ask_off, "photo_ask_off", "dev", false, "VOTVCOOP_PHOTO_ASK_OFF",
    "Developer red arm of the photo/tape drill (photo_tape_drill=photo); a client. 1 lets the client's makePhoto run as "
    "the game's, unasked: the drill must FAIL at the first print. 0 = the print is cancelled and asked.")
CFG_FLAG(photo_grant_off, "photo_grant_off", "dev", false, "VOTVCOOP_PHOTO_GRANT_OFF",
    "Developer red arm of the photo/tape drill (photo_tape_drill=photo or photo-forged); both. 1 turns the two-phase "
    "grant off: a client takes its paper before it asks, so a refused print loses it, and the host files a capture it "
    "never granted: the drill must FAIL. 0 = the paper is taken after the grant and only a granted capture is filed.")
CFG_FLAG(photo_join_off, "photo_join_off", "dev", false, "VOTVCOOP_PHOTO_JOIN_OFF",
    "Developer red arm of the photo/tape drill (photo_tape_drill=photo-join); the host. 1 sends a joiner no printed "
    "picture: the drill must FAIL on the joiner. 0 = every printed picture goes to the joiner.")
