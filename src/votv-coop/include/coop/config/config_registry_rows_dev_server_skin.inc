// coop/config/config_registry_rows_dev_server_skin.inc -- the [dev] rows of the server skin drill
// (coop/dev/server_skin_drill.h) and of the guest skin drill (coop/dev/guest_skin_drill.h), included by config_registry_rows_dev_siblings.inc. The entry forms are
// config_registry_rows.inc's.

CFG_ENUM(server_skin_drill, "server_skin_drill", "dev", "off", "off|yes|no|folder|adult|private|join",
    "VOTVCOOP_SERVER_SKIN_DRILL",
    "Drill of the skin file the host wears, given to its guests (host and guest; own_skin_dir holds real_sci.mvskin). yes, no, "
    "folder, join: content.custom=ask, content.keep=off and drill_cursor=1 on the guest; adult, private: content.custom=all and "
    "content.keep=off. join also needs --rejoin --rejoin-marker \"server_skin: the guest is ready to rejoin\". yes ends by the "
    "host removing its guest (--sessions-end). Verdict 'rig: VERDICT server-skin PASS|FAIL|INVALID'.")
CFG_ENUM(server_skin_drill_red, "server_skin_drill_red", "dev", "off", "off|unnamed|own|mark|library|walk",
    "VOTVCOOP_SERVER_SKIN_DRILL_RED",
    "The one rule the server skin drill's arm breaks, honoured only in a process the test rig started. unnamed (yes): the "
    "guest names no file of the row, so the window lists no skin. own (no, folder): another player's body asks the viewer's "
    "own folder. mark (adult): a guest takes a file that says it is an adult one. library (private): the host answers for "
    "every file of its folder. walk (join): the host says its list is whole without judging its pick.")
CFG_ENUM(guest_skin_drill, "guest_skin_drill", "dev", "off", "off|on", "VOTVCOOP_GUEST_SKIN_DRILL",
    "Drill of a guest's own skin file, given to the others by the host (host and two guests, the second joining later). "
    "content.custom=all and content.keep=off on every guest; the host removes slot 2 at the end. Verdict "
    "'rig: VERDICT guest-skin PASS|FAIL|INVALID'.")
CFG_ENUM(guest_skin_drill_red, "guest_skin_drill_red", "dev", "off", "off|rows|record|back|rule|mark",
    "VOTVCOOP_GUEST_SKIN_DRILL_RED",
    "The one rule the guest skin drill's host breaks, honoured only in a process the test rig started. rows: a record names "
    "a file whose row was not sent. record: a held file is not named by the guest's record. back: no row is taken back. rule: "
    "content.guest_skins going off changes nothing. mark: a file that says it is an adult one is taken.")
