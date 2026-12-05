// coop/config/config_registry_rows_dev_prop_verb.inc -- the [dev] rows of the prop verb lane (coop/props/prop_verb_sync):
// its red rows. The lane's chest and hive drill went with the chest and the hive to prop_act's families (their drill is
// prop_act_verb_drill); the families left here have no drill of their own yet. Included by
// config_registry_rows_dev_siblings.inc, so each row keeps its place in every expansion of the list. The entry forms are
// config_registry_rows.inc's.

CFG_FLAG(prop_verb_gate_off, "prop_verb_gate_off", "dev", false, "VOTVCOOP_PROP_VERB_GATE_OFF",
    "Developer red row of the prop verb lane; the client. 1 lets the client's own verb on a family's prop run on its copy "
    "instead of asking the host, so the host's state never moves. 0 = a verb is refused on the copy and asked, as designed.")
CFG_FLAG(prop_verb_reach_off, "prop_verb_reach_off", "dev", false, "VOTVCOOP_PROP_VERB_REACH_OFF",
    "Developer red row of the prop verb lane; the host. 1 does not measure the sender's reach of the prop, so a verb forged "
    "from far away runs. 0 = a sender out of reach is refused and answered, as designed.")
CFG_FLAG(prop_verb_grant_twice, "prop_verb_grant_twice", "dev", false, "VOTVCOOP_PROP_VERB_GRANT_TWICE",
    "Developer red row of the prop verb lane; the host. 1 keeps no reservation, so a second ask of a two-phase verb on the "
    "same prop is granted too. 0 = a grant is reserved for its asker and a second is refused, as designed.")
CFG_FLAG(prop_verb_holder_off, "prop_verb_holder_off", "dev", false, "VOTVCOOP_PROP_VERB_HOLDER_OFF",
    "Developer red row of the prop verb lane; the host. 1 does not check that an answer to a grant comes from the one the "
    "grant went to, so a forged answer lands. 0 = an answer from a peer that holds no reservation is refused, as designed.")
