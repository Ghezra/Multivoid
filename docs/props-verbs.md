# Prop verbs

A verb a client does to a prop whose state lives in the prop itself (a flag, a count, a fill) is the host's, family by
family: the host judges the client's ask, runs the verb or has the asker's copy replay it, and tells every client the
prop's state. The first two families are the treasure chest and the bee box. They are two entries of prop_act's family
registry (`coop/props/prop_act_families`), the front end every client-asked verb on a prop shares. The identity, birth and
drop of the props themselves are on [props.md](props.md); the light, hot plate, beacon and smoke detector switches, a third
entry of the registry that runs on the host the same way the chest does, and the butter churn, whose crank, pour and take are two more entries, are
on [props-switches.md](props-switches.md). A vending machine's coin, buy and change are one more entry that runs on the host, with the machine's
balance and stock as its state ([props-buckets.md](props-buckets.md)).

## What the game does

The treasure chest (`prop_treasureChest_C`) takes its key when a `prop_treasureKey_C` touches its sphere (the key
destroyed, `hasKey` set), opens on action 4 when it has the key and is shut (`opened`, its sound and lid timeline; the
timeline's end sets `hasGold`), and on action 7 clears `hasGold` and adds 5000 points to the balance with a hint. The bee
box (`prop_beebox_C`) takes bees from a held `bhive` on `playerUsedOn` (`hasBees`); while it has bees its tick runs
`pollinate`, which half the time adds one to `honey` and past 100 sets `full`; with an empty jar (`cleanjar`) held and
`full` set, `playerUsedOn` destroys the jar, puts a jar of honey in the player's inventory, empties `full` and `honey` and
spawns a wasp swarm. Each ran on the machine that did it: every player's chest and hive stood apart, and a client's gold
added points to a balance the host overwrites.

## How it works

A client's verb is refused where it enters (the chest's `actionOptionIndex`, the hive's `playerUsedOn`) and asked of the
host as a prop_act request (`PropActRequest`, family 12 for the chest, 13 for the hive, the op in the first byte of the
verb word), so nothing of it runs on the copy until the host answers. The key's touch and the hive's rolls are refused on a
client outright. The host judges the request as every prop_act verb is judged: the sender's world, its life (a dead asker is
answered `Dead`), the prop by element id and its class, nobody else holding or reserving it, the sender's reach, and then the
family's own conditions on the prop's state and, for a verb that takes an item, the item in the sender's hand.

The chest's open and gold are run by the host (`Apply::HostRun`): the open with the sender's puppet as the player, the
gold by clearing it and adding the points to the shared balance, the hint raised inside the asker's requester-feedback
scope so it shows for the asker alone. The verb waits at the head of the sender's queue until that feedback is ready (up
to five seconds), and the reservation ends with the run. The hive's bees and honey read and fill the asker's own hand, which
on the host is a puppet's, so the host cannot run them: they are `Apply::AtCommit`. The host judges, reserves the hive for
the asker and grants; the asker's copy replays its own `playerUsedOn`, the bees or the jar leaving its hand (the jar of honey
into its own inventory), and commits whether the item went; the host then re-reads the hive, spends the item through the hand
lane's record (`coop/player/hand_spend`), changes its hive and tells every client. A second ask on a reserved hive and the
host player's own use of a reserved hive are refused; a peer that leaves holding a grant spends nothing.

Both props carry a state kind (`coop/props/prop_act_state`): the chest's key, open and gold bits, the hive's bees and full
bits and its honey. Every change of such a prop (a verb, the key's touch, the host's own play, a roll that moves the honey by
ten) is sent to every client when it differs from what they were last told (`PropActState`, the family's own bytes), and a client writes
it through the family's own `write`: a live open runs the chest's own `open()`, a joiner's open chest is written open. The
fields the state owns of each class's save record are declared owned on every peer (`coop/props/prop_record_claims`), so no
record writes them. A refusal the host decides reaches the asker as a hint with the line and the game's refusal cue, sent ahead of the reply; the asker's own chat line shows only when that hint did not come.

## The prop verb lane's families

The families below are the fork's prop verb lane (`coop/props/prop_verb_sync` and its `prop_verb_*` files), a lane of its
own beside prop_act's registry, which owns the chest and the hive.

### What a wasp nest, the wend skull and a bomb bottle mint

A wasp nest's `hitted` wakes it (its swarm cloud and buzz) and loops minting `waspSwarm_C` swarms while player 0 is
near; the wend skull's `ignite` (and a 10% roll in the microwave) mints a `wendigoDreamer_C` and ten `wendussy_C`;
a bomb bottle's `broken` mints two ground fires (`fire_C`). Each was minted on the machine that did it. Now the host's
are the only ones: a client refuses the nest's `hitted`, the skull's `microwave` and the bottle's `broken`
(`coop/world/spawn_authority`; the skull's `ignite` is already the fire lane's), the three classes are sources of the
EX spawn catch narrowed to these outputs, so the host's cross as world-actor mirrors, and a woken nest is named to
every client on the prop verb lane (`coop/props/prop_verb_sync`), which shows its cloud and buzz. Not yet carried: a
nest still mints only while the host's player is near, and the swarms and the wendigo chase the host's player (left
for the Entity sync audit); a mirrored ground fire has its default size.

`[V]` (`coop/dev/entity_probe`, `spawns`, three peers): the host woke a nest, lit the skull and broke the bottle. Both
clients showed the nest woken and its swarms, the wendigo and its ten, and the four ground fires, which went out with
the host's; slot 1's own `hitted` on its copy was refused.

### The arir gun and the arir crate

An arir gun (`prop_arirGun_C`) opens and closes with a montage and fires an `arirGun_shoot_C` beam, whose begin play
traces, damages and pushes what it hits; it all ran on the holder's machine alone. Now (`coop/props/arir_gun_sync`) the
holder's own shot (as the shot begins) and its gun's opening and closing go out (`ArirGun`, a client's through the host),
and every other peer fires, opens or closes its copy of the holder's hand item. The host's copy of a client's gun fires
the beam whose hits count; a client's copy of another player's gun never fires a beam of its own from a hard hit.

An arir crate (`prop_arirContainer_v2_C`) sparks, jerks player 0's view, drops what its user holds and punches them at
every use, and at its first use (`alarm`) sends the treehouse's tank shooter or mints an Ariral slapper 100 m off and
sounds its alarm for 10 s. A client's first use now marks its copy alarmed, so its own use runs only its sparks, its jerk
of its own player's view and its punch, and asks the host (`PropVerbAsk`); the host runs the alarm's part of the use
without its player's parts, its slapper crosses as an NPC (the crate is also a source row of the EX spawn catch, for
the host's own use), and the alarm is named on the prop verb lane, which sounds it on every client.

`[V]` (`coop/dev/entity_probe`, `arir`, three peers): slot 1 took an arir gun, opened it and fired three times; the host
showed the opening and fired its copy each time. Slot 1's first use of a crate made the host mint a slapper, which
reached slot 1, and the alarm sounded on all three and ended 10 s later.

### An arir lamp, a rune, a dodecahedron and a mature puffball

Each of these changed on the machine that worked it alone. Now:

- **An arir lamp** (`prop_arirLamp_C`): a client's switch (action 4) is an ask the host switches on its own copy, and
  its `opened` is named on the prop verb lane, which slides every client's copy open or shut.
- **A rune** (`prop_rune_C`): a client's grab is an ask the host runs on its copy, so the host's rune (and the altar
  that listens to its `grabbed`) is the only one that answers, and its `active` is named to every client, which puts its
  lights out.
- **A dodecahedron** (`prop_dodec_C`): its anger is fire damage, which only the host decides, so the host's wakes; its
  `isactive` is named to every client, which shows its glow (its lift and shots stay the host's).
- **A mature puffball** (`prop_puffballMature_C`): a client refuses its own timed burst (`attemptExplode`) and its
  burst's begin play; the host's burst (`puffballExplosion_C`) and the spores it throws (`mushroomSpore_C`) cross on the
  world-actor lane, as source rows of the EX spawn catch.

`[V]` (`coop/dev/entity_probe`, `batch3`, three peers): slot 1 switched the lamp, which opened on all three, and grabbed
the rune, which the host took; the host's angered dodecahedron woke on both clients, and its puffball's burst and two
spores reached both, whose own burst begin play was refused.

### An obelisk, a vaccine, a sky piece, a water toy, a sauce and a fossil crystal

Each of these ran on the machine that touched it, or rolled on every copy. Now:

- **An obelisk** (`prop_obelisk_C`): a client refuses its walk box's touch and its `hookTension`. Its own player's step
  into the box is told to the host, whose copy wakes as that player's body; a hook's pull past 350 asks the host to free
  it. Its hum (`obelisk_loop`) and its freeing are named on the prop verb lane, and every client hums, glows and lets
  it go with the host.
- **A vaccine** (`prop_vaccine_C`): the shot is its user's (its effect and its hurt run on the user's machine), but its
  `used` is told to the host and named to every client, so its copies are empty everywhere and cannot be shot again.
- **A sky piece** (`prop_skypiece_C`): a client's capture is an ask the host runs; the host counts its captures and
  every peer takes its picture again when the count moves.
- **A water toy** (`prop_watoy_C`): a client's start is an ask the host runs, so its zero-g flight is the host's and
  crosses as the prop's motion; its being in flight is named, and every client plays its whirr.
- **A sauce** (`prop_sauce_C`): a client refuses its tick, so only the host's copy pours (and lights what is under
  it); its `drops` are named as they go, and a client plays the pour's sound for each (not its pour effect). A count
  above a copy's own is an older word and is dropped.
- **A fossil crystal** (`prop_fossCrys_C`): a client refuses its `timerJump`, so its hop and its burial are the host's
  rolls; the hop crosses as the prop's motion, the buried item on the build lane and its going as a prop destroy.

`[V]` (`coop/dev/entity_probe`, `batch4`, three peers): slot 1's vaccine shot left the syringe used on all three, its
sky piece's capture was the host's and both clients captured, its toy flew on the host with its whirr on both clients,
and its step into the obelisk's box woke the host's, which hummed on all three until slot 1's hook freed it. The host's
upside-down sauce poured 64 drops, which both clients counted down without pouring; slot 2 refused its copy's crystal
timer (slot 1's mirrored copy started none). Not seen: the crystal's burial (its roll did not come up).

### A duck, a llama, a dream plush and a motion light

- **A duck** (`prop_duc_C`): its begin play loops a 60-300 s delay that hops it, unseen, to a random point and quacks,
  and its tick does the same when it falls out of the world. A client refuses the loop's comebacks (its graph run with
  no Blueprint frame calling: the latent resume) and its tick, so only the host's copy hops, and the hop crosses as the
  prop's motion. A client's use is an ask the host quacks; the host counts each quack its copy plays and every client
  quacks as the count moves (a joiner's catch-up takes the count without a quack).
- **A llama** (`prop_llama_C`): a client refuses its scare timer (`checkJump`); the host's scare launches it (the
  prop's motion) and its `h` is named, every client playing its cry and showing its light while it is set.
- **A dream plush** (`prop_dreamplush_C`): its sphere sets the dream odds of the machine it runs on for any main
  player entering; every peer now runs it for its own player alone. Its `isevil` (fire, water) is the host's and is
  named, every client running `upd`.
- **A motion light** (`prop_motionLight_C`): a client refuses its sensor (`Overlap`); the host's sensor sees every
  player's body and its light is named, every client showing it (its own timer clicks as it turns).

`[V]` (`coop/dev/entity_probe`, `batch5`, three peers): slot 1's use of the duck was quacked by the host and counted
on both clients; the host's duck, dropped below its fall line, hopped some 600 m and both clients had it within a few
units of the host's place, its quack counted. The host's llama scare showed its light on both clients for its 3 s;
the host's fire made the plush evil on both, and slot 1's plush touched by the host's body left slot 1's dream odds
alone. Slot 1 sent beside the motion light lit it on the host and both clients, and it went out on all three when slot
1 left. Not seen: the duck's 60-300 s hidden hop (its delay is longer than the run).

### An argm, a radiant argem, an unwise arir and a fillable pot

- **An argm** (`prop_argm_C`): a client's use is an ask; the host sets its saved `taken`, which is named.
- **A radiant argem** (`prop_radArgem_C`): a client refuses its hit; only the host's copy eats a shrimp (the shrimp's
  going crosses as a prop destroy), and its `i` is named, every client pulsing its light and playing its eat once.
- **An unwise arir** (`prop_unwiseArir_C`): a client refuses its hit; the host counts each shrimp it eats and each slap
  (its `i` back to none) and names them with its `i`, every client playing its eat, and on a slap its sound and a
  punch of its own player when within 2 m, as the host's copy punches the host's. A varg's hit still ends the host's
  game, and with it the session.
- **A fillable pot** (`prop_emptyFillablePot_C` and its two smaller kinds): a client refuses its dirt touch and its
  breaks; the host's `dirtlevel` is named, every client running `updateDirt`, and its turn into a full pot crosses on the
  prop lanes.

A state the host names to a joiner as it comes ready carries `catchUp`, so a count kind (a sky piece, a duck, the
arir) takes its count without playing it.

`[V]` (`coop/dev/entity_probe`, `batch6`, three peers): slot 1's use of the argm was the host's, on all three; the
host's argem's shrimp and the arir's five showed on both clients (its `i` 5 on all three); the host's first dirt clump
filled the pot to 3 on all three and its second turned it on all three, a late joiner included. Not seen: a slap (its
odds did not come up in five shrimps).

## Who owns what

| State | Owner |
|---|---|
| a chest's `hasKey`, `opened`, `hasGold` and a hive's `hasBees`, `full`, `honey` | the host; the state kind is their only writer on every peer |
| a hive reserved for a grant | the host, until its holder commits, aborts or leaves |
| the item a grant takes (the bees, the jar) | its holder's hand, spent on the host at the commit |

## Wire messages

| Kind | Direction | Carries |
|---|---|---|
| `PropActRequest` | a client to the host | family 12 or 13, the prop's element id, the op in the first byte of the verb word (1 open, 2 gold, 3 bees, 4 honey) |
| `PropActReply`, `PropActCommit` | the host to the asker, the asker to the host | prop_act's own: granted or a reason (one is `Dead`), and the hive's commit |
| `PropActState` | the host to all, or to one asker | the prop's element id, its family's kind, its own bytes of state (at most 200: the chest's one byte of flags, the hive's flags and honey), and whether it is a joiner's snapshot |

## Late join

At a joiner's world-ready edge the host sends every live chest and hive (`join` set), and the joiner's copies write them
with no transition played; a state for a copy not bound yet is held, the newest per prop, and written at its bind, and
dropped at a world change. A prop the host expresses after the world is ready with a state past its class's default is
told once. A joiner that arrives while a client holds a hive grant receives the state before the commit; the commit's
change then reaches it live.

## Known limits

- The swarm a honey take spawns is the collecting client's own copy's: no lane carries a wasp swarm yet `[?]`.
- A hive's `full` is not in its save record; a loaded hive is full again only by its rolls.
- The chest sets `hasGold` when its lid timeline ends (`op__FinishedFunc`); the chest family watches that end on the host, so
  the gold reaches every copy as a state and not only by the copy running the same timeline `[?]`.
- Not yet measured on the rig `[?]`: the chest and hive drill (`coop/dev/prop_act_verb_drill`) is the proof.

## Code map

| What | Where |
|---|---|
| the front end: queue, judge, reservations, HostRun and AtCommit applies | `coop/props/prop_act_host`, `prop_act_judge`, `prop_act_families` |
| the state engine: told states, snapshot, held states, births | `coop/props/prop_act_state` |
| the chest family | `coop/props/prop_act_chest.cpp` |
| the hive family | `coop/props/prop_act_hive.cpp` |
| the drill | `coop/dev/prop_act_verb_drill*.cpp` and its reds |
