// coop/config/config_registry_rows_dev_pile.inc -- the [dev] rows of the pile drills.
// Included by config_registry_rows_dev.inc after the coffee rows, before the ATV rows, as _dev_octa.inc is. The entry
// forms are config_registry_rows.inc's.

CFG_ENUM(pile_take_drill, "pile_take_drill", "dev", "off", "off|alone|hand|vacuum|last|away|join|broom|brick|plate|plate_alone",
    "VOTVCOOP_PILE_TAKE_DRILL",
    "Drill (every peer, the same arm; run it on a fresh host world): a take from a trash pile is the host's. The host "
    "picks and prepares what is acted on and judges; a guest is placed beside it by the game's teleport and uses the "
    "game's own verbs. hand: a press on a pile whose shared key the host replaced gives the piece "
    "into the guest's hand, under a host id, gripped while "
    "falling, 40 cm from the hold point after 60 frames, held 60 more, dropped by one use tap, counts equal. brick, "
    "plate: the same, falling or not, for a brick off a stack and a computer cover taken off from behind its desk. "
    "vacuum: the vacuum's verb on two piles about a metre apart until both end, one ask a bit, every piece on both peers "
    "under one id (run it with net.fakelag_ms=150). last (two guests): both press a pile of one bit: one piece, one "
    "refused as gone. away: a give to a guest holding a brick: the brick stays, the piece lies. join (two guests, the "
    "second joining while the first is in): the joiner has no copy of a pile the host emptied and the host's counts of "
    "one it halved. broom: the host's stroke, the counts equal. alone (no guest): the host's own take asks and sends "
    "nothing. plate_alone (no guest): the game's own take-off of the cover, held as arm plate holds it. rig: VERDICT "
    "pile_take PASS|FAIL|INVALID. Reds: prop_act_port_ask_off (hand), prop_act_port_tell_off (broom), hand_give_off "
    "(hand).")

CFG_FLAG(hand_give_off, "hand_give_off", "dev", false, "VOTVCOOP_HAND_GIVE_OFF",
    "Drill red (CLIENT, with pile_take_drill on both peers): 1 lets the host's give arrive and says so, and the client "
    "does not take the prop into its hand, so the drill must FAIL. 0 = the prop is taken, as designed.")

CFG_ENUM(pile_defer_drill, "pile_defer_drill", "dev", "off", "off|check|giveup", "VOTVCOOP_PILE_DEFER_DRILL",
    "Drill (BOTH peers, the same value; run it on a fresh host world that rehosts, with one client): the joiner counts "
    "every pile whose bind was deferred to the quiescence sweep, reads bind_wait's tallies and, 20 s after its "
    "snapshot completes, sends the host the pose of every trash element it has bound. The host compares each with its "
    "own (a pile at rest within 2 cm and 2 deg; a moving one is listed, not judged) and names any pile the joiner "
    "lacks. check: nothing is steered; the verdict is each peer's DONE line or a FAIL line, both tagged [PILE-DEFER]. "
    "giveup: with pile_late_load=1 the joiner's kept-aside clump is destroyed once its row defers, to stand in for a "
    "native that never loaded; the sweep must give up on it, its held converts must replay unbound, and the pile must "
    "materialise at the host's pose.")

CFG_INT(pile_late_load, "pile_late_load", "dev", 0, 0, 1, "VOTVCOOP_PILE_LATE_LOAD",
    "Drill seam (the joining client, with pile_defer_drill=check|giveup on both peers): 1 keeps the first save-loaded "
    "clump the join's load catch holds 200 cm aside from its saved pose, an artificial late load, so its row defers "
    "to the sweep. Once it has deferred, check puts the clump back at its saved pose (the sweep must bind it) and "
    "giveup destroys it as a native that never loaded (the sweep must give up). One clump per session; nothing "
    "happens with pile_defer_drill=off. 0 = the join's natives load where the save put them.")

CFG_INT(trash_hold_red, "trash_hold_red", "dev", 0, 0, 1, "VOTVCOOP_TRASH_HOLD_RED",
    "Drill red (the joining client, with pile_defer_drill=check on both peers): 1 turns the join's load catch off, so "
    "a save-loaded clump in flight is no longer held at its saved pose and settles off its key again; the drill must "
    "then FAIL on orphans. 0 = the catch holds as designed.")

CFG_FLAG(sweep_bound_count_off, "sweep_bound_count_off", "dev", false, "VOTVCOOP_SWEEP_BOUND_COUNT_OFF",
    "Drill red (the joining client, with pile_orphan_drill=1 on both peers): 1 stops the join sweep counting a bound "
    "mirror native as claimed for its class and as part of the universe its >50% valve measures, so the completeness "
    "floor keeps the chip pile the host no longer has and the drill must FAIL on it. 0 = a bound native counts, as designed.")

CFG_FLAG(sweep_fresh_universe_off, "sweep_fresh_universe_off", "dev", false, "VOTVCOOP_SWEEP_FRESH_UNIVERSE_OFF",
    "Drill red (the joining client, with pile_orphan_drill=1 on both peers): 1 stops the join sweep walking the "
    "native piles and clumps no host eid owns, so nothing finds an orphan and the drill must FAIL on the pile and the "
    "clump the host no longer has. 0 = the sweep walks them, as designed.")

CFG_FLAG(pile_orphan_drill, "pile_orphan_drill", "dev", false, "VOTVCOOP_PILE_ORPHAN_DRILL",
    "Drill (BOTH peers, with VOTVCOOP_CAN_DIR set to one folder for both; run it on a fresh host world, one client): "
    "right after the capture of the joiner's world the host destroys one isolated chip pile and the garbage clump and "
    "leaves their class and position for the joiner; when its join sweep has run the joiner looks for a native of "
    "that class within 1 cm of each, and says rig: VERDICT pile-orphan FAIL the moment either survives, PASS when both "
    "are gone, INVALID when the host could not stage both or the joiner held no native there. Reds: "
    "sweep_bound_count_off and sweep_fresh_universe_off.")

CFG_ENUM(chipscrap_drill, "chipscrap_drill", "dev", "off", "off|scoop|joiner|forge_tool|forge_gone|forge_far|kind|kind_exact|kind_all", "VOTVCOOP_CHIPSCRAP_DRILL",
    "Drill (BOTH peers, with VOTVCOOP_CAN_DIR set to one folder for both; run it with --rejoin, one client): a client's "
    "shovel scoop of a trash pile is the host's. scoop: the client walks to a chip pile its director picks, takes a "
    "shovel into its hand, aims and runs the game's own shovel use; the host says rig: VERDICT chipscrap PASS when the "
    "pile is gone and the scrap is born once on both peers, the dig sound reached the asker, and both count the same "
    "piles and props round the pile, FAIL when the host refused the ask, only the client's copy lost the pile or the asker heard no dig, "
    "INVALID when a wait ended on no event. joiner: the client of the second life (--rejoin-env "
    "VOTVCOOP_CHIPSCRAP_DRILL=joiner) counts round the same place once its join has settled and the host says "
    "rig: VERDICT chipscrap-joiner PASS when the counts match its own. forge_tool, forge_gone, forge_far: the client forges a ChipScrapAsk itself (no tool in the hand; the eid of a pile the host destroyed, with the place of a live one; a live pile far beyond reach) and the host says rig: VERDICT chipscrap-tool, chipscrap-gone or chipscrap-far PASS when it refuses with the check's own counted reason, the pile stands and the asker heard use_deny, FAIL when the forged scoop runs. Reds: chip_scrap_host_refuse, chip_scrap_gate_off, chip_scrap_scope_off and, for the forged asks, chip_scrap_judge_off. kind: the host alone spawns an actorChipPile_leaves_C (a subclass that adds no behaviour) and asks the lane's place search for the pile at its spot, then does the same with an actorChipPile_erie_C (its own BeginPlay and restore); `rig: VERDICT chipscrap-kind PASS` when the leaves pile is the answer and the erie pile is not. kind_exact (the lane takes the base class alone) must say FAIL on the first check, kind_all (it takes every subclass) on the second.")

CFG_FLAG(chip_scrap_host_refuse, "chip_scrap_host_refuse", "dev", false, "VOTVCOOP_CHIP_SCRAP_HOST_REFUSE",
    "Drill red (HOST, with chipscrap_drill=scoop on both peers): 1 refuses every ChipScrapAsk, so a client's scoop is "
    "cancelled and never run: the pile stands on both peers with no scrap born and the drill must FAIL at the scoop. "
    "0 = the host judges the ask and runs it, as designed.")

CFG_FLAG(chip_scrap_gate_off, "chip_scrap_gate_off", "dev", false, "VOTVCOOP_CHIP_SCRAP_GATE_OFF",
    "Drill red (CLIENT, with chipscrap_drill=scoop on both peers): 1 lets the client's turnIntoScrap run on its own "
    "copy instead of cancelling it and asking the host, the scoop of before the lane, so the client's pile is gone "
    "and the host's stands and the drill must FAIL on the count mismatch. 0 = the scoop is cancelled and asked of "
    "the host, as designed.")

CFG_FLAG(chip_scrap_scope_off, "chip_scrap_scope_off", "dev", false, "VOTVCOOP_CHIP_SCRAP_SCOPE_OFF",
    "Drill red (HOST, with chipscrap_drill=scoop on both peers): 1 runs a client's scoop outside its requester-feedback "
    "scope, so the dig sound plays on the host's speakers and is routed to no one and the drill must FAIL with \"the "
    "asker heard no dig\". 0 = the body runs inside the asker's scope, as designed.")

CFG_ENUM(chip_scrap_judge_off, "chip_scrap_judge_off", "dev", "off", "off|tool|gone|reach", "VOTVCOOP_CHIP_SCRAP_JUDGE_OFF",
    "Drill red (HOST, with chipscrap_drill=forge_tool|forge_gone|forge_far on both peers): the named check of the scoop "
    "judge is skipped, so the forged ask it refuses runs and the drill must FAIL. tool: the shovel-or-rake hold is not "
    "asked. gone: a named pile that is gone is looked for by place, as an ask with no element is. reach: the sender's "
    "reach of the pile is not measured. off = every check stands, as designed.")
CFG_FLAG(broom_stroke_refuse_off, "broom_stroke_refuse_off", "dev", false, "VOTVCOOP_BROOM_STROKE_REFUSE_OFF",
    "Never set in a shipped run: a client's broom stroke runs on its own copies and is not sent, so the host's world never "
    "moves (the broom drill's red: it must FAIL).")
CFG_FLAG(broom_drill, "broom_drill", "dev", false, "VOTVCOOP_BROOM_DRILL",
    "Drill (BOTH peers): the host drops a rock before the client, which aims its broom at its copy and swings once. The host "
    "says `rig: VERDICT broom`: PASS when the host's rock moved and the client's copy rests where the host's does. Red: "
    "broom_stroke_refuse_off=1 on the client. Lines tagged [BROOM-DRILL].")
CFG_FLAG(open_container_apply_off, "open_container_apply_off", "dev", false, "VOTVCOOP_OPEN_CONTAINER_APPLY_OFF",
    "Never set in a shipped run: a client ignores the host's open container glue, so its copies of the glued props are "
    "never attached (the open container drill's red: it must FAIL).")
CFG_FLAG(open_container_drill, "open_container_drill", "dev", false, "VOTVCOOP_OPEN_CONTAINER_DRILL",
    "Drill (BOTH peers): the host lays one of each open container before the client with a patty in each, then moves the "
    "glued ones 1 m. The host says `rig: VERDICT open_container`: PASS when every container the host glued is glued on "
    "the client too. Red: open_container_apply_off=1 on the client. Lines tagged [OC-DRILL].")
CFG_FLAG(food_tick_gate_off, "food_tick_gate_off", "dev", false, "VOTVCOOP_FOOD_TICK_GATE_OFF",
    "Never set in a shipped run: the food tick gate refuses nothing, so a client's food copies run their own ticks (the "
    "food tick drill's red: it must FAIL).")
CFG_FLAG(food_tick_drill, "food_tick_drill", "dev", false, "VOTVCOOP_FOOD_TICK_DRILL",
    "Drill (BOTH peers): the host lays a cooking food, a fish and a coffee cup before the client, which counts the gate's "
    "refusals of each copy's tick. The host says `rig: VERDICT food-tick`: PASS when every copy's tick was refused and "
    "none ran. Red: food_tick_gate_off=1 on the client. Lines tagged [FOOD-TICK].")
CFG_FLAG(kerfur_color_ask_off, "kerfur_color_ask_off", "dev", false, "VOTVCOOP_KERFUR_COLOR_ASK_OFF",
    "Never set in a shipped run: a client's colour pick on a custom-colour kerfur runs on its own copy and is not asked "
    "of the host (the sibling drill's kerfur_col red: it must FAIL).")
CFG_FLAG(puffball_clear_off, "puffball_clear_off", "dev", false, "VOTVCOOP_PUFFBALL_CLEAR_OFF",
    "Never set in a shipped run: a client's white mushroom keeps its own puffball timer (the sibling drill's mushroom7 "
    "red: it must FAIL).")
CFG_STRING(sibling_drill, "sibling_drill", "dev", "", "VOTVCOOP_SIBLING_DRILL", false,
    "Drill (BOTH peers): one-class lanes, by arm (kerfur_col, mushroom7, coal_s, floppy, tripod, pin, canopener, timeclock, sharknife, dirtyjar, husk, jarorigin, coffee, crystal, vein, boar, stick_screwdriver, stick_saw, stick_flamingo, stick_duende, stick_torch, igp, popcorn, egg, grenade, erie, fish, gravgun, arg2b, arg2g, arg2r, fire_coal, fire_ball, fire_gascan, fire_prop, gamer, fixture, fish_die, fish_hit). The host lays the arm's prop before the "
    "client, which acts on its copy and reads its state. The host says `rig: VERDICT sibling-<arm>`. Reds: "
    "kerfur_color_ask_off=1, puffball_clear_off=1, prop_act_port_ask_off=1, floppybox_ops_off=1, prop_switch_host_refuse=1, pin_ask_off=1, can_publish_off=1, world_speed_apply_off=1, prop_act_port_gate_off=1 (dirtyjar, client), prop_act_touch_slice_off=1 (sharknife, host), step_own_off=1 (husk, host), prop_act_port_gate_off=1 (jarorigin, client), prop_act_port_ask_off=1 (coffee, client), prop_act_state_off=1 (crystal, host), prop_act_born_off=1 (vein, host), boar_serve_off=1 (boar, host), VOTVCOOP_VSTICK_OFF=1 (stick_*, both), explosion_send_off=1 (igp, popcorn, egg, grenade, host), hand_tool_author_off=1 (erie, fish, client), prop_act_port_gate_off=1 (gravgun, client), prop_act_state_off=1 (arg2*, fire_*, host), kerfur_inline_use_off=1 (gamer, client), fixture_damage_host_off=1 (fixture, fish_hit, both), prop_act_state_off=1 (fish_die, host). "
    "Lines tagged [SIBLING].")
CFG_FLAG(floppybox_ops_off, "floppybox_ops_off", "dev", false, "VOTVCOOP_FLOPPYBOX_OPS_OFF",
    "Never set in a shipped run: a client's own take from or put into a floppy box is not sent to the host (the sibling "
    "drill's floppy red: it must FAIL).")
CFG_FLAG(pin_ask_off, "pin_ask_off", "dev", false, "VOTVCOOP_PIN_ASK_OFF",
    "Never set in a shipped run: a client's pin makes its pinned nail on its own copy alone, not asked of the host (the "
    "sibling drill's pin red: it must FAIL).")
CFG_FLAG(holder_drill_red, "holder_drill_red", "dev", false, "VOTVCOOP_HOLDER_DRILL_RED",
    "The holder drill's red (HOST): the host's own player also uses the first world arm's copy, so its own view turns "
    "and the drill must FAIL.")
CFG_FLAG(holder_drill, "holder_drill", "dev", false, "VOTVCOOP_HOLDER_DRILL",
    "Drill (BOTH peers, prop_birth_key_probe=1 on the client): every own-player item in turn, used by the client in its "
    "hand or on its copy of a host's item. The host says `rig: VERDICT holder`: PASS when no use moved or turned the "
    "host's player, changed a shared prop by the client or left a ghost birth. Red: holder_drill_red=1. Lines tagged "
    "[HOLDER].")
CFG_ENUM(copy_drill, "copy_drill", "dev", "off", "off|a|b|c", "VOTVCOOP_COPY_DRILL",
    "Drill (BOTH peers): the host lays a group of prop classes before the client and moves each 1 m; the client reads "
    "each copy's class and pose. The host says `rig: VERDICT copy-<group>`: PASS when every laid class has a copy of its "
    "class where the host's moved to. Red: copy_drill_red=1 on the host. Lines tagged [COPY-DRILL].")
CFG_FLAG(copy_drill_red, "copy_drill_red", "dev", false, "VOTVCOOP_COPY_DRILL_RED",
    "The copy drill's red (HOST): the host names its props without moving them, so the drill must FAIL.")
CFG_FLAG(can_publish_off, "can_publish_off", "dev", false, "VOTVCOOP_CAN_PUBLISH_OFF",
    "Never set in a shipped run: a can opened or eaten from here keeps its change here, unpublished (the sibling drill's "
    "canopener red: it must FAIL).")
CFG_ENUM(tool_drill, "tool_drill", "dev", "off", "off|fertilizer|poog|growinator", "VOTVCOOP_TOOL_DRILL",
    "Drill (BOTH peers): the host plants a bush before the client, which uses the arm's plant tool on its copy. The host "
    "says `rig: VERDICT tool-<arm>`: PASS when the host's bush took the change and the client's copy holds it. Reds: "
    "plant_edit_send_off=1 on the client. Lines "
    "tagged [TOOL].")
CFG_FLAG(quit_drill, "quit_drill", "dev", false, "VOTVCOOP_QUIT_DRILL",
    "Drill (BOTH peers): the client runs lib_C::End and then QuitGame as a blueprint ending the run would. The host says "
    "`rig: VERDICT quit`: PASS when both were refused and slot 1 stayed in the session until it pressed the pause menu's "
    "Exit. Reds, on the client: quit_refuse_off=1, quit_exit_red=1. Lines tagged [QUIT].")
CFG_FLAG(quit_exit_red, "quit_exit_red", "dev", false, "VOTVCOOP_QUIT_EXIT_RED",
    "Never set in a shipped run: the player's own quit from a widget (the pause menu's Exit) is judged as a run-ending one, "
    "so it is refused (the quit drill's second red: it must FAIL).")
CFG_FLAG(quit_refuse_off, "quit_refuse_off", "dev", false, "VOTVCOOP_QUIT_REFUSE_OFF",
    "Never set in a shipped run: the game's own End and QuitGame close the game in a session (the quit drill's red: it "
    "must FAIL).")
CFG_FLAG(super_physgun_guard_off, "super_physgun_guard_off", "dev", false, "VOTVCOOP_SUPER_PHYSGUN_GUARD_OFF",
    "Never set in a shipped run: a super physgun the game mode refuses is judged as any run-ending quit, so its holder "
    "wakes at the KPP gate (the superphys arm's red: it must FAIL).")
CFG_FLAG(event_replay_drill, "event_replay_drill", "dev", false, "VOTVCOOP_EVENT_REPLAY_DRILL",
    "Drill (BOTH peers): the host fires arirSignal, looker_0-1, arirGraff_0 and starRain. The host says `rig: VERDICT "
    "event-replay`: PASS when the client's forced sky objects and graffiti grew as the host's and it replayed a shower. "
    "Red: event_replay_off=1 on the client. Lines tagged [REPLAY].")
CFG_FLAG(run_end_deliver_off, "run_end_deliver_off", "dev", false, "VOTVCOOP_RUN_END_DELIVER_OFF",
    "Developer red: never set. A run-ending the host's copy runs for a client (the unwise Ariral's varg) stays the host's: "
    "the host is revived and the client sees nothing, so unwise_drill must FAIL.")
CFG_FLAG(unwise_throw, "unwise_throw", "dev", false, "VOTVCOOP_UNWISE_THROW",
    "Drill arm (with unwise_drill, BOTH peers, no VOTVCOOP_UNWISE_FEEDER): the host places the Ariral before the client and "
    "a varg at its feet, and the client picks the varg up and throws it with its own hand verbs, so the host must find "
    "the thrower itself.")
CFG_FLAG(unwise_drill, "unwise_drill", "dev", false, "VOTVCOOP_UNWISE_DRILL",
    "Drill (BOTH peers): the host spawns an unwise Ariral and runs its hit with a varg it counts as slot 1's throw "
    "(VOTVCOOP_UNWISE_FEEDER=1); the client must run the ending and the host must not ('rig: VERDICT unwise'). Red: "
    "run_end_deliver_off.")
CFG_FLAG(evil_erase_off, "evil_erase_off", "dev", false, "VOTVCOOP_EVIL_ERASE_OFF",
    "Developer red: never set. Once every player has finished the Evil's ending, nothing is erased: the evil stays on "
    "the drives and the Evil stays, so evil_drill must FAIL.")
CFG_FLAG(evil_three, "evil_three", "dev", false, "VOTVCOOP_EVIL_THREE",
    "Drill arm (with evil_drill, all three peers): the host waits for slot 2 as well, and both clients must play and "
    "finish the Evil's ending before the erase.")
CFG_FLAG(evil_drill, "evil_drill", "dev", false, "VOTVCOOP_EVIL_DRILL",
    "Drill (BOTH peers): the host puts the evil signal on a drive and spawns the Evil, timed out; every player must play "
    "its ending and be revived, and then no peer may hold an evil row or an Evil ('rig: VERDICT evil'). Red: "
    "evil_erase_off.")
CFG_FLAG(wake_at_bed, "wake_at_bed", "dev", false, "VOTVCOOP_WAKE_AT_BED",
    "Developer red: never set. An ending's revive wakes beside the base's bed at all times, as before the gate, so an "
    "ending drill's landing (it wants the KPP gate when the world holds no Bad Sun) must FAIL.")
CFG_FLAG(death_wake_at_gate, "death_wake_at_gate", "dev", false, "VOTVCOOP_DEATH_WAKE_AT_GATE",
    "Developer red: never set. The player's own death wakes at the KPP gate, as an ending does, so the death test's "
    "landing (it wants beside the base's bed for a death) must FAIL.")
CFG_FLAG(blink_drill, "blink_drill", "dev", false, "VOTVCOOP_BLINK_DRILL",
    "Drill (BOTH peers): the host spawns a blinking oil lamp, lit, beside itself; once it has flickered five times the client "
    "says how often its copy went dark by the host's state and by its own roll ('rig: VERDICT blink'). Red: lamp_blink_own.")
CFG_FLAG(lamp_blink_own, "lamp_blink_own", "dev", false, "VOTVCOOP_LAMP_BLINK_OWN",
    "Developer red: never set. A client's blinking lamp rolls its own flicker (its `T` runs), so its copy goes dark out of "
    "step with the host's and blink_drill must FAIL.")
CFG_FLAG(event_replay_breaks, "event_replay_breaks", "dev", false, "VOTVCOOP_EVENT_REPLAY_BREAKS",
    "Drill (with event_replay_drill, BOTH peers): the host fires the three server-break rows (break_RomeoSierra, "
    "break_Victor, break_Victor2) instead, and every box's broken flag and repair minigame must read the same on the "
    "client as on the host. Red: server_state_apply_off.")
CFG_FLAG(server_state_apply_off, "server_state_apply_off", "dev", false, "VOTVCOOP_SERVER_STATE_APPLY_OFF",
    "Developer red: never set. A client drops the host's server state rows, so its boxes keep what they were before "
    "the host's fixes and breaks, and event_replay_breaks must FAIL.")
CFG_FLAG(event_replay_off, "event_replay_off", "dev", false, "VOTVCOOP_EVENT_REPLAY_OFF",
    "Never set in a shipped run: a client drops the host's eventer fires instead of replaying them (the event replay "
    "drill's red: it must FAIL).")
CFG_FLAG(hand_tool_author_off, "hand_tool_author_off", "dev", false, "VOTVCOOP_HAND_TOOL_AUTHOR_OFF",
    "Never set in a shipped run: an Erie gun's plush or a fish gun's fish a client fires is no player's birth, so it stays "
    "on that client alone (the sibling drill's erie and fish red: they must FAIL).")
CFG_FLAG(kerfur_inline_use_off, "kerfur_inline_use_off", "dev", false, "VOTVCOOP_KERFUR_INLINE_USE_OFF",
    "Never set in a shipped run: a gamer or colour Omega prop's own turn-on (action 8) runs the game's inline spawn on a client, "
    "so its Omega is that client's alone (the sibling drill's gamer red: it must FAIL).")
CFG_FLAG(fixture_damage_host_off, "fixture_damage_host_off", "dev", false, "VOTVCOOP_FIXTURE_DAMAGE_HOST_OFF",
    "Never set in a shipped run: a health prop's damage runs on each copy again (a client's swing breaks its own copy of the "
    "secret wall or kills its own fish, and the host's stays) (the sibling drill's fixture and fish_hit red: they must "
    "FAIL).")
CFG_FLAG(alert_terminal_off, "alert_terminal_off", "dev", false, "VOTVCOOP_ALERT_TERMINAL_OFF",
    "Never set in a shipped run: a broken-device alert's console line is the ROOT console's alone, so a player whose "
    "terminal shows no console never reads it (the server alert probe's red: its terminal reads must find no line).")
CFG_FLAG(boar_serve_off, "boar_serve_off", "dev", false, "VOTVCOOP_BOAR_SERVE_OFF",
    "Never set in a shipped run: the host's gray boar steers at the host's own camera, never at the client nearest it (the "
    "sibling drill's boar red: it must FAIL).")
CFG_FLAG(step_own_off, "step_own_off", "dev", false, "VOTVCOOP_STEP_OWN_OFF",
    "Never set in a shipped run: a remote player's puppet step on a banana husk, bego or soap runs here too, punching it "
    "and kicking this copy (the sibling drill's husk red: it must FAIL).")
CFG_FLAG(doll_drill, "doll_drill", "dev", false, "VOTVCOOP_DOLL_DRILL",
    "Drill (BOTH peers): the host makes a bunny doll before the client, moves it and steps on it, the client drags its "
    "copy, the host ends it. The host says `rig: VERDICT doll`: PASS when the copy stood with the host's doll at every "
    "step and went with its end. Red: doll_send_off=1 on both peers. Lines tagged [DOLL].")
CFG_FLAG(doll_send_off, "doll_send_off", "dev", false, "VOTVCOOP_DOLL_SEND_OFF",
    "Never set in a shipped run: no doll's place or end is sent from here (the doll drill's red: it must FAIL).")
CFG_FLAG(plant_edit_send_off, "plant_edit_send_off", "dev", false, "VOTVCOOP_PLANT_EDIT_SEND_OFF",
    "Never set in a shipped run: a client keeps its own changes to a plant here, unsent (the tool drill's red: it must "
    "FAIL).")
CFG_FLAG(prop_act_touch_slice_off, "prop_act_touch_slice_off", "dev", false, "VOTVCOOP_PROP_ACT_TOUCH_SLICE_OFF",
    "Never set in a shipped run: the host leaves a client's asked food slice unrun (the sibling drill's sharknife red: it "
    "must FAIL).")
CFG_FLAG(world_speed_apply_off, "world_speed_apply_off", "dev", false, "VOTVCOOP_WORLD_SPEED_APPLY_OFF",
    "Never set in a shipped run: a client ignores the host's world speed and keeps its own (the sibling drill's "
    "timeclock red: it must FAIL).")
CFG_STRING(fix1220_drill, "fix1220_drill", "dev", "", "VOTVCOOP_FIX1220_DRILL", false,
    "Drill (BOTH peers): the bug-report arms (Ghezra/Multivoid issues 94-101), a comma list run in order (nick, water, sat_near, sat_note). The host says "
    "`rig: VERDICT fix1220_<arm>`. Lines tagged [FIX1220]. Each arm names its red in its own row.")
CFG_FLAG(sat_note_off, "sat_note_off", "dev", false, "VOTVCOOP_SAT_NOTE_OFF",
    "Never set in a shipped run (HOST): a line a typist ran itself is not printed on its console's terminal, so its "
    "lines stay on its own screen (the SAT console drill's note arms' red: it must FAIL).")
CFG_FLAG(sat_near_off, "sat_near_off", "dev", false, "VOTVCOOP_SAT_NEAR_OFF",
    "Never set in a shipped run: another player stepping up to a SAT console renames this machine's terminal (the "
    "fix1220 sat_near arm's red: it must FAIL).")
CFG_FLAG(water_sound_off, "water_sound_off", "dev", false, "VOTVCOOP_WATER_SOUND_OFF",
    "Never set in a shipped run: a bucket's and the water devices' 2D sounds stay 2D on every machine (the fix1220 "
    "water_sound arm's red: it must FAIL).")
CFG_FLAG(dip_pin_off, "dip_pin_off", "dev", false, "VOTVCOOP_DIP_PIN_OFF",
    "Never set in a shipped run (CLIENT): a replayed dip's drop stays on the bucket copy until the host's row, so the "
    "copy's water falls twice (the bucket drill dip arm's red: it must FAIL).")
CFG_FLAG(fill_order_off, "fill_order_off", "dev", false, "VOTVCOOP_FILL_ORDER_OFF",
    "Never set in a shipped run (CLIENT): a row answering an earlier fill ask reads as a refusal of the last (the "
    "bucket drill fill arm's red).")
CFG_FLAG(nick_live_off, "nick_live_off", "dev", false, "VOTVCOOP_NICK_LIVE_OFF",
    "Never set in a shipped run: a rename in a session waits for the next join (the fix1220 nick arm's red: it must "
    "FAIL).")
