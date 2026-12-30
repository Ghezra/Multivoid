# More events

The basement fridge's knocks, the Arirals' bomb box, an Ariral's punch on a door, the Ariral float's show, the skeleton in the centre chair and the Arirals' reputation with the hunting Ariral's grab. The other story events, the weather and the sounds played at a
place are on [events-and-weather.md](events-and-weather.md).

## What the game does

The basement fridge (`fridgeGlow_C`, placed in the level) knocks two ways, each from a timer of its own. Past day 14,
`timer_3knock` rolls each second: a 1% roll arms it while player 0 can see the fridge, and a second 1% roll runs
`startKnocking`, once a session (`knocked`). That plays three loud knocks, each with a world camera shake at the fridge
(`TentacBallStepShake_C`, 100 inner, 5000 outer), then shows the figure behind the door. Past day 7,
`timer_removeObscurity` runs `knockObscurity` when props pushed against the door have added to `knockamount` (or on a
10% roll): a quieter knock whose volume and pitch follow `knockamount`, pushing and damaging the props in front.

The Arirals' bomb box (`prop_bombbox_C`, a `trigger_eventer` gift) spawns an explosion at its `exp` point on action 4
and destroys itself.

The lantern prank's notepad spawns `arirSlapper_C`, an Ariral follower (`npc_arirFollower_C`) sent to a closed door. Its
ubergraph punches every door in reach: the door's `addDamage` (5), the struck material's impact sound and its laugh
(`outsideAlien_Cue`), both through `SpawnSoundAtLocation`; it also eats, swings, screams and slaps through
`PlaySoundAtLocation`. `door_C::addDamage` pushes the door's two leaves (`door_r_root`, `door_l_root`) part of the way
open by the damage, and opens the door once the right leaf is more than 90 cm from its open place.

The same prank leaves three radar blips (`fakeRadarWalker_C`), which only the radar shows. Each hops to a random point within
20 m of its birth every 2 to 5 s, and at its birth and each hop ends itself once `GetPlayerCameraManager(0)` is within 100 m.
They are the host's, mirrored as world actors: a client's own birth is refused, and so is a mirror's begin play, which would
arm that timer on the copy (`coop/world/spawn_authority`). The host's near check is served the nearest player
(`coop/creatures/hunt_target`), so a blip ends for whoever comes.

The Ariral's float (`trigger_agrav_C`, one in the level) copies its gather, `comps`, to `buf` and takes each body off `buf` as it
switches that body's gravity. Its show is on the trigger: `cloak(true)` plays a timeline that fades its shimmer in
(`dynmat_0`, `dynmat_1`, `pointlight1`), its `pointlight` is attached to player 0's camera and shown, and its
`arirhover_cue` hums; at the end the hum stops, the light is destroyed and `cloak(false)` fades the shimmer out.

The skeleton in the centre chair comes from a level box, `trigger_box_N_skeleChair` (one touch, no class list), which runs
`triggerBase_skeleChair_C`: it turns the centre chair (the seat keyed `centerChair`, else the first seat) to its own
rotation, makes it static and spawns a `skeletonChair_C` at its own place, a plain actor the game does not save.

## How it works

The fridge (`coop/world/fridge_knock_sync`): each player's fridge rolled its own dice against its own player, so a
client never heard the host's knocks nor felt the shake (Ghezra/Multivoid issue 61). A client's two timers are now
refused, and the host looks at its fridge every frame: `knocked` newly set is the big knock, sent as EventCue
133; `knockamount` spent to 0 is the quiet knock, sent as EventCue 134 with its sound's volume and pitch. A client runs
its own `startKnocking` for the big knock (the knocks, the shake on its own player, the figure) and plays its quiet
knock sound at the host's volume and pitch. The props the quiet knock pushes are the host's, on their own lane.

The bomb box (`coop/props/prop_act_request`, `prop_act_host`): a client's blast was its own world's, which the
explosion lane removes there, and no request reached the host, so it never exploded (issue 64). A client's action 4
on the box is now asked of the host as a conversion is: the host runs the box's own `actionOptionIndex`, its explosion
reaches every peer through the explosion lane, and its destroy removes the box everywhere.

The Ariral's punch (Ghezra/Multivoid issue 63): the follower stands on every peer through the npc lane, and a client's
copy ran its own ubergraph, whose sounds came from its own copy's moves, while the host's door was hit and a client's
was not, so its leaves stood shut there. Now the punched door's impact sound is the sound relay's (`coop/world/
sound_relay`, bit `kArir` in `coop/world/sound_catalog`, sent as `SoundAt`), and the follower's own sounds cross with its
shows (`docs/npcs-and-kerfur.md`), its copy being parked. `SpawnSoundAtLocation` returns the AudioComponent it plays through, so it is watched after the
call: the host reads the sound, the place, the volume and the pitch off that component, and a client stops its own.
After every `addDamage` on a door the door lane indexes, the host sends the two leaves' places when they moved
(`coop/interactables/door_dent_sync`, `DoorDentState`); a client writes them unless its copy is swinging, where the
door's own open state ends the swing where the host's does.

The skeleton chair (`coop/world/skele_chair_sync`): each machine ran its own box for whoever touched it there, and no
lane carried the skeleton, so it sat in one player's chair alone. The host's box sees a client's puppet as it sees its
own player, so the host's run is the one: a client's own run of the trigger is refused, the host sends its run as
EventCue 141 at the trigger, and every client runs its own trigger once, unless a skeleton already sits there.

## Who owns what

| State | Owner | How it crosses |
|---|---|---|
| the fridge's knocks | the host | EventCue 133 and 134 as each starts |
| the bomb box's blast | the host | a client's open asked; the host's explosion and destroy |
| the Ariral's sounds | the host | `SoundAt`, the follower's ubergraph a host-world caller |
| a hit door's leaves | the host | `DoorDentState` after each `addDamage` |
| the float's show | the host | EventCue 135 and 136 at its `cloak` |
| the skeleton in the centre chair | the host | EventCue 141 at its trigger's run; a client's own run refused |
| the Easter zone and the ominous bunny | the host | its bunnies mirrored, its steps sent; a client's talk and egg asked |
| the Halloween pumpkins | the host | world actors; a client's take asked, each count sent |
| the horde's saucer | the host | its steps sent; each player's own hints, heal and cure |
| the church's place, its storm, the green fires | the host | the place sent; a client's roll, storm and fire acts refused; the fires mirrored |
| the salt pile, the oil stains, the jumping alien | the host | mirrored; the alien's show sent, its begin play, box and throw refused on a client |

## Wire messages

| Kind | Direction | Carries |
|---|---|---|
| `EventCue` 133 | the host to all | the fridge's big knock starts |
| `EventCue` 134 | the host to all | the fridge's quiet knock, its volume and pitch |
| `PropActRequest` (convert) | a client to the host | the bomb box's open |
| `SoundAt` | the host to all | an Ariral's sound, by its index in the sound table |
| `DoorDentState` (356) | the host to all | a hit door's two leaves, by the door lane's key |
| `EventCue` 135, 136 | the host to all | the float's show begins at the trigger; it ends |
| `EventCue` 141 | the host to all; the host to one joiner | the skeleton chair's trigger ran, at its place |

## Late join

The big knock happens once a session and is not replayed to a joiner; its figure behind the door is the host's to have
shown. A bomb box a client opened is gone from the host's world, which a joiner loads. A joiner gets every door the
host sent a dent for, as it stands then. A joiner while the float's show is on gets its begin. A joiner while the
host's skeleton sits in the chair gets its run at its world-ready, since the save does not keep the skeleton.

## Measured

`[V]` (`coop/dev/entity_probe`, three peers, build 363): `fridge` mode -- the host's `startKnocking` reached slot 1
within the same second and ran there; the host's quiet knock (volume 1.00, pitch 1.00) played on slot 1. `bombbox`
mode -- slot 1's open was granted and converted on the host; the host's explosion was captured, applied on slot 1, and
the box was gone on both.

`[V]` (`coop/dev/week3_drill`, arm `lantern`, three peers, build 365): the notepad's Ariral punched two doors; the
door's metal impact, its laugh and its swing played on the host and on both clients at the host's places, and each
door's leaves were set on both clients to the host's. Before it, a client heard none of them and its doors stood shut.
`[V]` (`coop/dev/entity_probe`, `skelechair`, three peers, build 368): before, the host's run of the trigger left both
clients without a skeleton. After, slot 1 moved into the box: its own run was refused, the host's box ran for its
puppet, and slot 1 and slot 2, which joined later, each had the one skeleton at the trigger.

## The Arirals' reputation

The reputation is one float in the save slot, `arirReputation`, and lib_C's `addAriralRep` (clamped) is its only writer.
Its callers are the world's: the treehouse's anti-steal box and its surroundings check, a graffiti's end, a fire tank's, a
gray boar's and theEvil's deaths, the follower's pickups, the ship and float photos, the player's wake. Every peer ran
them against its own copy, so each machine drifted to its own value, and what a client read from it (a brownie trail's
note, the eaters' tier) was its own. The value is the host's (`coop/world/arir_rep_sync`): the host sends it (`EventCue`
105, the value in `x`) when an `addAriralRep` moves it, and to a joiner; a client's own `addAriralRep` is refused, and the
host's value is written in. What a client's own player does the host makes as its own. Its wake (the gamemode's `wakeup`,
five either way at the scale's ends) is read from its rest reports. Its swing beside the follower (two off) is asked by the
Ariral's id (`AriralSwingAsk`), judged, and answered by that Ariral's own `playerSwing`. Its photo of the visit ship
(fifteen), which a client's copy binds by raising the ship through the ship's own `runTrigger`, is asked
(`ShipPhotoAsk`, `coop/world/arir_ship_photo`) and paid once, whoever took it first, as the game's do-once does. `[V]`
(`coop/dev/arir_rep_drill`, reds `arir_rep_red`; the photo and a refused change of a client's own by `coop/dev/week2_drill`,
arm `rep`, red `arir_rep_red=own`.)

The food a player gives the hunting Ariral (`npc_arirFollower_C`, the `arirFollower` event's) is its own route. Every
half second the follower takes the held item of the first player within 1 m (`forceDrop`, then its `pickup`: a shrimp
pack +20, another food +3) and punches an empty hand. On the host a client's puppet never holds anything, so the
host's follower punched a client holding food, the punch was refused on the puppet, and the client kept its food; on
the client its copy ran the same loop on its own. The host decides the grab for a guest (`coop/creatures/follower_host`,
[npcs-and-kerfur.md](npcs-and-kerfur.md)): one that holds a thing is asked to let go of it, the dropped thing goes to the
follower's own `pickup`, and only an empty hand is punched, which reaches its owner as a `PlayerHit`. A feed does not slap,
so the follower stays by a client that fed it as in single player; as there, an empty hand still within 1 m is slapped
next. (`coop/dev/entity_probe`, `feedstay`; red `follower_red` `request`.) A puppet's `forceDrop` (the killer wisp's grab),
which would drop the machine's own hand, is refused on every machine (`coop/props/prop_food_sync`). The event's follower did not reach a client at all: its trigger
(`trigger_spawnFollowingArir_C`) is now a spawn source of the npc lane (`coop/creatures/npc_world_enum`). `[V]`
(`coop/dev/entity_probe`, mode `feed`, three peers: before, slot 1 had no copy of the follower, its shrimp pack beside
the host's follower stayed in its hand and every peer stayed at 0; after, on this build's earlier lane, slot 1's empty hand
took the host's slap as a `PlayerHit`, its shrimp pack was eaten by the host's follower, its hand emptied and every peer went to 20.00, and the
host's own feed reached every peer.) In the game picnic food earns nothing: no script of the picnic or its basket calls
`addAriralRep` on this build.

## The eventer's pranks and the Easter bunny

The Cookier (`cookier_C`, the eventer's `cookier` row) stands placed in the map, hidden, and when run shows itself and
walks its path, dropping cookies and notes. The eventer runs on the host alone, so a client saw only the cookies fall.
The host's Cookier is on the world-actor lane while it walks (`coop/world/cookier_sync`): a client's copy, a joiner's too,
is shown on the host's path with its steps heard, and ends with the walk. The save keeps a walk in progress and its load
runs it on, so a mid-walk joiner's own Cookier walked too, its cookies its own; a client's own run is refused. `[V]`
(`coop/dev/cookier_drill`; red `cookier_walk_off`: no Cookier on a client).

The eventer's salt pile (`saltpile_C`, the `salt` row) and its jumping alien (`alienJump_C`, the `alienJump` prank) are
catch outputs on the world-actor lane, so each crosses as the host's. The oil prank's stains (`oilStainSpawn_C` leaves a
`grime_oil_C`) ride the spill lane as blood does ([devices.md](devices.md); `oil_drill`). A client's
alien runs none of its own begin play, box or throw (`coop/world/spawn_authority`): the host sends its show (EventCue 145,
`coop/world/prank_sync`) and only the host's throws, at the host's camera. The Ariral that fuels and mends the ATV is
caught at its spawn. `[V]` (`coop/dev/entity_probe`, `pranks`, three peers: the salt pile and the six oil stains on both
clients, the alien mirrored with its begin play refused and shown and humming on both when the host's showed).

Seven carrots in the old well launch the ominous bunny out of it (`easterZone_C`). After its first talk it has an egg laid at
each egg place, takes them back one by one, and goes after its goodbye; an eaten egg brings the angry bunny instead. All of it
is the host's: the bunnies and the red lasers are listed world actors, the eggs and gifts are the host's props, and a client's
own zone, egg places and bunnies lay nothing (`coop/world/spawn_authority`). A talk heard out on a client and an egg given
there are asked of the host (`PropActFamily::EasterBunny`, `coop/props/prop_act_easter`), which runs the bunny's own body for
them: it judges what the client's hand held as the ask arrived, and the egg leaves the hand when the host answers that it was
taken. Each step goes to every player (`EventCue` 180, `coop/world/easter_sync`) and a joiner is told where the bunny stands.
A reply to an egg is spoken to a player within 15 m, and every player gets the achievement at the goodbye. `[V]`
(`easter_drill`: run, join, rocket). The angry bunny goes for the nearest player (`coop/creatures/hunt_target`).

## The Halloween pumpkins and the horde's saucer

In game mode 5 the gamemode's `halloweenMaster_C` puts a pumpkin at every pumpkin place as the game begins; a take counts it
and the thirteenth starts the zombie horde. The pumpkins and the count are the host's (`coop/world/halloween_sync`): each
pumpkin is a world actor, so a joiner gets those that are left; a client's own end as they are minted; a client's take is asked
of the host (`PumpkinTakeAsk`), which runs it; and each count goes to every player (`EventCue` 179), whose own master says it.
`[V]` (`halloween_drill`: run, join) on a master made in a story world.

The horde's alien summoner lands and mints a saucer (`ufoAlienDropper_C`): three hints, a blackout, then a power that heals and
a cure for bleeding, all of them player 0's in the game's own graph. It is a world actor of the host's
(`coop/world/alien_dropper_sync`): its graph runs on the host alone, each step goes to every player (`EventCue` 181), and a
guest's copy shows the step and helps that guest's player. A joiner is told whether it is down and whether its power is on, and
its own save load of a saucer is refused. The alien zombies it drops are host-owned characters like any other. `[V]`
(`coop/dev/dropper_drill`: run, join; reds `dropper_red`, and `births_red=brings`). Its missiles and lightning still aim at the
host's player `[RD]`.

## The basement fridge and the skeleton chair

The basement fridge (`fridgeGlow_C`) rolls its own knocks on each machine: past day 14 its `timer_3knock` may run
`startKnocking` once a session (three knocks with a world camera shake each, then the figure), and its
`timer_removeObscurity` may run `knockObscurity` (a quieter knock). A client refuses both timers; the host's fridge is the
one, and `coop/world/fridge_knock_sync` sends a knock that started (`knocked` set: EventCue 133; `knockamount` spent: 134,
its volume and pitch), which the client plays on its own fridge. A joiner whose world-ready finds the host's fridge
mid-knock (`knocking` set) is sent 133 and runs the knock from its start; the quiet knock is one sound with no state
that stands, so a joiner is sent none `[?]`. The centre chair's skeleton (`triggerBase_skeleChair_C::runTrigger`, a level
box touched once) is the host's too (`coop/world/skele_chair_sync`, EventCue 141): a client's own run is refused, the host's
run is sent at the trigger's place and run once on each client unless a skeleton already sits there, and a joiner is sent
it while the host's skeleton stands. The skeleton is a plain actor the game does not save, so the cue is its only carrier
`[?]`. The drill is `coop/dev/event_cue_drill` (arms `fridge`, `fridge_quiet`, `skeleton`, `join_fridge`, `join_skeleton`;
red: the client's `event_cue_send_off`); its rig proof is owed `[?]`.

## The church and the fires

The wandering church's roll to a new place runs on the host alone (a client's tick and `tp` are refused,
`coop/world/spawn_authority`), and the host sends its place and turn at each move and to a joiner (EventCue 147 and 148,
`coop/world/prank_sync`), which a client's church takes. The angry church's
anger and harvests are told at each run of the host's `updEyes` and to a joiner (EventCue 204,
`coop/world/church_state_sync`; `church_drill`, red `church_sync_off`), so its eyes show the host's; its storm, anger, truck and player strikes and
its herb's harvest, the protection volume's strikes on the pawns in it and the meat eater's carcass roll run on the host
alone too. A green fire's spawner rolls on the host, a catch source whose fire is a world actor on every client; a
client's fire neither ignites nor goes out on its own, and the host's end crosses. `[V]` (`coop/dev/entity_probe`,
`church`, three peers: the church's place on both clients, the green fire mirrored with every client ignite refused and
ended with the host's). Whether a strike a lightning probe's bytecode makes reaches a client is not measured: the drill's
probe made none on the host.

## The world's movers and each player's scares

The wandering graffiti (`rorGraf_C`) moves to a new spot while unseen, as the church does: a client's `move` is refused and
the host's place and turn cross (EventCue 149 and 150, `coop/world/prank_sync`). The mannequin mover (`mannequinTp_C`)
and the spooker (`spooker_C`), which move and throw shared props while their machine's camera does not see them, run
on the host alone; the props they move cross as props. The falling sky (`triggerFallingSky_C`) stays each player's own,
but a puppet's touch of a machine's trigger is refused there, so a client's body no longer drops the sky on the host.
The other apparitions are each player's by design (Figura, the boneman, the symbol apparition, the lake glow's pull,
the wake-up gears, the flesh rain): each shows to, or acts on, its own viewer. The lamp blinker and the low-power
flicker roll on the host alone and each flick or blink that took is sent (`EventCue` 198, 199,
`coop/world/shared_scare_sync`; `[V]`, `shared`: the host's flicker flicked all 42 light roots on the client).
The lake glow itself is the host's: the gamemode's roll of it runs on the host alone and its on or off crosses as
`EventCue` 183, while each machine's glow pulls only its own player, a puppet's touch of its pull box refused
(`coop/world/lake_glow_sync`, `coop/player/puppet_identity`, `coop/dev/lake_glow_drill`). The locker head is the host's roll too: the
locker it picks crosses as `LockerHeadState`, so the player who opens that locker gets the scare on their own machine,
and a copy of that opening on another machine clears the head first. `[V]` (`coop/dev/entity_probe`,
`lockerhead`).
`[V]` (`coop/dev/entity_probe`, `apparitions`: the graffiti's move put on the client, the client's mannequin mover,
spooker and graffiti move refused, and slot 1's puppet's touch of the host's sky trigger refused).

The flesh room's 30 s spit (`fleshroom_C`, which sets every prop in its sphere high above the map) and the ghost car
spawner (`ghostcarSpawner_C`, whose box mints a car on any overlap in its hour) run on the host alone: a client's spit
and box are refused (`coop/world/spawn_authority`), and the host's car crosses as a prop. The signal screen's save mints
two visitors on the host: the TARDIS, whose appear and leave are sent (`EventCue` 180, 181) so each client's own copy
comes and goes with the host's, its own sphere refused; and a Duende on the base toilet (182), made on each client's
toilet; the first player to see one fades every copy (197, a client's sight asked as `AnomalyAsk` op 10,
`coop/world/shared_scare_sync`); a joiner gets those that stand. `[V]`
(`gaps`: one ghost car on every peer, the flesh room's spit refused on both clients, the TARDIS shown and gone and the
Duende made on both; red `entity_gaps_off`: two cars on each client, no visitor on a client).

The world acts that ran on one machine alone are the host's and shown on every peer (`coop/world/world_relay_sync`).
The blood skeleton (which the signal screen's save calls), the steppers and the Rozital ship's run and attack are relayed
triggers: the host's run is sent (`EventCue` 184 to 187) and each client runs its own copy; a client's own run, a stepper
its level wiring fired or the ship's sphere its player entered, is cancelled and asked of the host (`AnomalyAsk` ops 6
to 9). The hill roller's rumble (188) sounds on a copy that spawns nothing. A client's sky UFOs no longer jump on their
own: each host jump is sent as the place before and after (192, 193), and a joiner is sent each UFO's past places and
where it stands now, so its copies stand where the host's do (`[V]`, `auditleft`: client2 joined after four jumps and
followed every later one to the host's four places). The green-fire puddle is the host's alone, mirrored by the NPC
lane and chasing the player nearest its birth; when it catches a client, that client gets a puddle of its own at its
feet that sinks it (201) and the host's ends (`coop/world/shared_scare_sync`; `[V]`, `shared`: slot 1 caught in 9 s,
sunk, its goop trip refused). The flickering figure and the major error are rolled by the host alone and made on each
client (190, 189), flickering for or ending the game of that player as the host's does its own. `[V]` (`open`: the decal, the stepper slot 1 triggered, the
ship's vanish, the rumble, the puddle and the figure on the clients, slot 1's four UFOs at the host's places after the
jumps; red `entity_gaps_off`: none, the UFOs apart). A joiner's UFOs start where the host's save capture put them.

The level's own triggers were counted on a running world (79, `partials`): most are the eventer's boxes and their chains,
the host's. Three walk-in boxes ran their chains on each machine (`trigger_box_fakeGrays`, its props and stepper;
`trigger_box_arirRun`, its stepper; `trigger_box_N_2`, a moan sound): a client's own copy of each is refused, and the
host's box, which sees the client's puppet as a player, runs the chain for everyone (`coop/world/event_box_authority`).
A level sound trigger (`trigger_sound_C`) is relayed as the blood skeleton's is (`EventCue` 194), a client's own run only
cancelled. Achievements, notifications, the river teleport and the gear gift's box stay each player's own. `[V]`
(`partials`: slot 1's walk-in of the fake Grays' box refused, the host's `trigger_sound2` run on both clients; red, both
ran on the client alone).

## The Evil's ending

The refiner's decode of the "evil" signal spawns `theEvil_C` on the host. When its time runs out, its `checkForEvil` asks
whether any drive, drive box or saved signal still holds "evil"; if one does (or its `force` is set), the run ends: the
ending's achievement, the meta save, the evil screen, white noise and the CONVERTED game over. In a session the ending is
every player's and closes no run (`coop/world/evil_ending_sync`): the host's yes tells every client whose world is up to
play it (`EvilEnding`), a client's own Evil never judges, and each player is revived at the KPP gate after its game over
and says so (`EvilEndDone`). Once every player has finished (a leaver is no longer waited for), each peer erases the
evil: the "evil" rows of its drives, drive boxes, racks and saved signals are blanked, as the drive eraser blanks a
drive, and the Evil is destroyed, so a later evil signal can begin the event again `[V]` (`evil_drill`: the client
played and finished it, then neither peer held an evil row or an Evil; red `evil_erase_off`, both still did; with
`evil_three` the erase waited for both clients, the last one third, and none of the three held any evil after).

## Endings run on the host's copy

A run-ending is the player's it caught. Most catchers already end only their own machine's player: the wisps' red
sphere and timeline (`wisp_bl_C`, `wisp_w_C`) test `GetPlayerPawn(0)`, the Omega's pant is refused on the putting
player's own copy (`coop/props/prop_act_omega`), and the key-guarded enders (the screaming corpse, bigEat, the Dry
Throngler, `prop_physgun_s_C`) are no peer's mirror. The unwise Ariral's varg feed is judged by the host alone
(`coop/props/prop_act_critter`), so its End and QuitGame revived the host whoever threw the varg. The host now notes the
varg's thrower (the slot driving it, else the client whose throw it carries); a client's ending is refused on the host
with no revive, its sting kept off the host, and sent to that client (`RunEndDeliver`), which plays the sting and runs
its own End, revived at the KPP gate (`coop/player/run_end_deliver`). Its ending sprays vargs in a loop only a quit
ends, and each varg's hit begins it again: the host destroys the Ariral at the ending's first End and the vargs stay
`[V]` (`unwise_drill`, the throw counted as slot 1's by `VOTVCOOP_UNWISE_FEEDER`: diverted once, the host not revived,
the Ariral gone, the client revived once; red `run_end_deliver_off`, the host revived); a real throw is found by the
host itself `[V]` (`unwise_throw`: the client picked up the host's varg and threw it, the host named slot 1).

## Known limits

A client's fridge knocks start one network trip after the host's: the host looks at its fridge every frame and sends a
knock the frame it starts. The fridge's quiet knock plays its sound alone on a client; its pushes come with the props.

## Code map

| Concept | Files |
|---|---|
| the fridge's knocks | `coop/world/fridge_knock_sync` |
| the bomb box | `coop/props/prop_act_request`, `coop/props/prop_act_host` |
| the Ariral's sounds | `coop/world/sound_relay`, `coop/world/sound_catalog` |
| a hit door's leaves | `coop/interactables/door_dent_sync` |
| the float | `coop/world/ariral_float_sync` |
| the skeleton chair | `coop/world/skele_chair_sync` |
| the Arirals' reputation | `coop/world/arir_rep_sync`; `coop/dev/week2_drill` (`rep`) |
| the hunting Ariral's grab and feed | `coop/creatures/follower_host`, `coop/creatures/creature_hit`, `coop/player/player_damage`; `coop/dev/entity_probe` (mode `feed`) |
| the lantern prank's radar blips | `coop/creatures/npc_world_enum`, `coop/world/spawn_authority`, `coop/creatures/hunt_target`; `coop/dev/radar_blip_drill` |
| the drills | `coop/dev/entity_probe` (`fridge`, `bombbox`, `sndpath`, `skelechair`), `coop/dev/week3_drill` (`lantern`) |
| the Easter zone and the ominous bunny | `coop/world/easter_sync`, `coop/props/prop_act_easter`, `ue_wrap/actors/ominous_bunny`, `coop/world/spawn_authority`; `coop/dev/easter_drill` |
| the Halloween pumpkins | `coop/world/halloween_sync`, `ue_wrap/world/halloween`; `coop/dev/halloween_drill` |
| the horde's saucer | `coop/world/alien_dropper_sync`, `ue_wrap/actors/alien_dropper`; `coop/dev/dropper_drill`, `coop/dev/dropper_red` |
| the salt pile, the oil stains, the jumping alien | `coop/world/prank_sync`, `coop/creatures/npc_world_enum`, `coop/world/spawn_authority`; `coop/dev/entity_probe` (`pranks`) |
| the Cookier | `coop/world/cookier_sync`; `coop/dev/cookier_drill` |
| the church and the fires | `coop/world/prank_sync`, `coop/world/spawn_authority`, `coop/creatures/npc_world_enum`; `coop/dev/entity_probe` (`church`) |
| the blood skeleton, the steppers, the Rozital ship, the hill roller's rumble, the sky UFOs, the puddle, the easter eggs | `coop/world/world_relay_sync`, `coop/world/spawn_authority`; `coop/dev/entity_probe` (`open`) |
| the flesh room, the ghost car, the TARDIS, the toilet Duende | `coop/world/screen_visit_sync`, `coop/world/spawn_authority`; `coop/dev/entity_probe` (`gaps`), `coop/dev/screen_visit_drill` |
| the world's movers, the falling sky | `coop/world/prank_sync`, `coop/world/spawn_authority`; `coop/dev/entity_probe` (`apparitions`) |

## The Arirals' reputation

The reputation is the host's, sent to every player as it moves, and what a client's own player does to it is asked of
the host; that and the hunting Ariral's grab at a client's hand are on [events-more.md](events-more.md#the-arirals-reputation).

## The Arirals' shrimp

From day 11 the Arirals eat a shrimp pack left out: `shrimpEaterMaster_C`'s `eat`, every 15 s, takes the shrimp nearest
the last one it ate and, unless player 0 is within 100 m of that spot or the shrimp was rendered in the last 5 s, plays
the eat sound, leaves an empty pack and destroys the shrimp (a loyal reputation stops it). Every peer ran its own against
its own player: a client's eat destroyed the shrimp for everyone through the prop destroy seam, its empty pack stayed on
that client, and a shrimp beside a client was eaten by the host's. The eater is the host's
(`coop/props/shrimp_eater_authority`): a client's `eat` is refused, and the host's is refused as well for a shrimp a client's player is
within 100 m of the spot, or had in view in the last 5 s (its streamed eye and aim, read twice a second); the host's own
player stays the game's check. `[V]` (`coop/dev/week2_drill`, arm `shrimp`, red `week2_red=shrimp_open`: a shrimp beside
slot 1 was eaten within 15 s before and kept after; one 150 m from every player was eaten once, by the host, and all three
peers ended on the same 2 shrimps and 9 empty packs, where before they ended on 10 and 11).

## The skull ritual and the boar war

The skull ritual (`skullzone_C`, its zone counting the `prop_sskull` in its sphere) is the host's
(`coop/world/skullzone_sync`): a client's zone tick, `Activate` and `bhole` are cancelled, the host's activation and portal
(EventCue 202 and 203) run the zone's own on each client, and a joiner is sent the ones the host's zone has reached. `[V]`
(`coop/dev/skullzone_drill`: `host`, `client`, `join`; reds `skullzone_off`, `skullzone_join_off`).

The fossil boar war (`event_fossilBoarWar_C`) runs on the host. Past its one-second delay it spawns the hounds and boars and
plays two 2D sounds and a 100 m camera shake; EventCue 156 carries its place (`coop/world/boar_war_sync`) and each client
plays the same there. A joiner after it is sent none. `[V]` (`boar_war_drill`, red `boar_war_rumble_off`).

## The Ariral's float

The Ariral's float (`trigger_agrav_C`, the `agrav` event) runs on the host alone: five seconds in, the trigger gathers
the physics bodies within 100 m of the host's camera into `comps`, turns each one's gravity off and sets it rising at
10 cm/s with a random spin, and after its time turns each back on, one a tick. The host takes each body at the step of
the trigger's graph that lifted it and holds its prop under the prop drive stream (`coop/props/prop_drive_host`), so
every copy, a joiner's too, is where the host's is. Once the last has dropped they coast there, and each rests when it
has been still for 5 s, asleep or not: one that sleeps may yet be knocked on by the next that falls.

The show is on the level's own trigger, which every machine has and only the host's runs: the host sends its begin
(`EventCue` 135) and its end (136), the begin again to a player who joins during it, and a client runs `cloak`, hangs
the light on its own camera and starts the hum, and undoes them at the end (`coop/world/ariral_float_sync`). `[V]`
(`coop/dev/float_drill`: live, join).

## Known limits

| Limit | Evidence |
|---|---|
| A joiner's UFO copy starts its flight from the beginning, so it trails the host's by the time the UFO had flown | `[?]` `coop/world/ufo_sync` |
| Trigger-volume fires (a bed event, a scare a player walks into) run per peer, as the single-player design intends | `[V]` by design, not a gap |
| Only the pyramid and the alarm have had the one-event-at-a-time pass; every other event rides the generic lanes on the per-row replay policy | `[V]` `coop/world/event_fire_sync`, the replay allowlist |
