# Kitchen and media

## Purpose

The microwave, the mini oven and the grill, the placed radios and TVs with the ATV's radio, the GPU mining rig and the
fire extinguisher's foam, and the 3D printer and what it prints: who owns each one's state and how a peer's press or pick reaches the others.
The other keyed devices around the base are in [devices.md](devices.md).

## How it works

### The kitchen's machines

A kitchen machine is the host's (prop_act's kitchen family, 209). A client's press of a microwave's timer or start, a mini
oven's dial or switch, or a grill's put-out or light is cancelled on its copy and asked of the host as the state it wants;
the host judges it (the machine, its reach, a microwave's power and shut door, a grill's coals), runs the game's own body on
its copy, and every peer's copy takes the result, a joiner's in its snapshot. A microwave's door is its swinging door's
own sync, which stops a run on every copy alike; each copy's timer ends its run. A grill's lid and coals come and go through
a player's hand: the lid's take and return and a held coal's add are the Consume family's, two-phase, the hand's item spent
on the host. A grill burns its coals in its tick on every copy alike; the host's count goes with its next change of fire,
lid or coals. The ported families' drill's `kitchen` arm presses each machine from a client and judges a second client's
copies; its `grill` arm puts a grill's fire out and lights it, its `consume` arm takes a grill's lid, its `join` arm a microwave's setting.
## Wire messages

| Message | Direction | Carries |
|---|---|---|
| `MinerState`, `MinerIntent` | the host to all, an answer to its asker alone; a client to the host | a rig's GPUs, slots, coolers, points and heat; a client's use of an item or its claim |
| `FireExtState`, `FireExtIntent` | the host to all; a client to the host | a world extinguisher's thrust and charge, a player's spray; a client's spray on or off |
| `ButterChurnState`, `ButterChurnAsk` | the host to all, a grant or a refusal to its asker alone; a client to the host | a churn's speed, milk and butter, and a take granted; a client's crank, pour or take |
| `MediaDeviceState` | the host to all; a client to the host | a device's track (a hash of its catalog link), time, play state and mode, and a TV's channel and picture; a client's change through its interface |
| `PrintAsk`, `PrintCheck`, `PrintCheckReply`, `PrintNotice` | a client to the host; the host to each client; each client to the host; the host to a client | a client's print, by the printer's element id and the model; the host's question of a model; the client's hash of its folder, 0 for none; a chat line naming who lacks which model |
| `PrinterState` | the host to all | a printer by its element id began printing a model, or its print ended |
| `PrintedState`, `PrintedIntent` | the host to all; a client to the host | a printed object's element id, key, model and hash, light, bites and rest, or its end; a client's light toggle, its bite, or that it lacks the model |

## Late join

Every radio and TV again at the joiner's ready edge, every kitchen machine that is off its defaults, and every printed
object (a save-loaded copy adopted by its key), and every butter churn's milk, speed and butter.

## Known limits

| Limit | Evidence |
|---|---|
| A radio or TV plays only on a peer whose own catalog holds the track and whose Custom Content rule is on, and is silent elsewhere; a TV showing a security camera is not this lane's | `[V]` `coop/world/media_device_sync`: a track is a hash, so no peer can make another open an address |

## Code map

| What | Where |
|---|---|
| a microwave's, a mini oven's and a grill's controls | `coop/props/prop_act_kitchen`, `ue_wrap/devices/kitchen` |
| the butter churn | `coop/props/prop_act_churn`; `harness/autotest/autotest_churn` |
| a placed radio or TV | `coop/world/media_device_sync`, `ue_wrap/world/media_device` |
| the GPU mining rig | `coop/props/miner_sync`; `coop/dev/miner_probe` |
| the fire extinguisher's foam | `coop/props/fireext_sync`; `coop/dev/foam_probe` |
| the 3D printer and its printed objects | `coop/props/printer_sync`, `coop/props/printer_models`; `coop/dev/kprint_probe` |

## Open containers

A bowl, a plate, a fridge shelf, a basket or a waste basket (`prop_openContainer_C` and its kinds) glues what lies in it
to itself while it stands upright (its `itemsInside`, each attached and frozen) and lets go of one that wakes. On the host
the glued props ride the container; a client's copies never glued, so a moved bowl left its contents behind there. The
host sends each container's glued props by element id on a change, and every container that holds one to a joiner
(`OpenContainerState`, `coop/props/open_container_sync`); a client attaches each named copy to its container's copy where
it stands and detaches one the host let go. `[V]` (`coop/dev/entity_probe` `bowls`, three peers): a patty laid in a bowl
was glued on every peer and rode the bowl when the host moved it and when a client's physgun moved it; the joiner was sent
the save's fourteen glued containers.

## A ritual knife, a rune altar and a furfur altar

- **A ritual knife** (`prop_ritualKnife_C`): its stab out bloodies it (`bloody`, its material in `upd`); a client's is
  told to the host, which bloodies its copy, and `bloody` is named, every client's copy bloodied too. Its gib crosses on
  the prop lanes and its hurt is its user's.
- **A rune altar** (`altar_C`, the level's): its `check` (a knife's stab in beside it) mints a lambert when its four
  runes are of their kinds. A client's check is refused and asked of the host, which runs the check of its own altar
  nearest that player (within 30 m), so only the host's runes count and its lambert crosses on the prop lanes.
- **A furfur altar** (`prop_furfurPAltar_C`): a client refuses its slots' touches and its tick. The host's `has_1`,
  `has_2` and `activated` are named, every client shutting each slot to its piece (the pieces' places cross as props)
  and, as it wakes, flashing its light and playing its sound; its furfur plush crosses on the prop lanes.

A blood pipe's spray (`prop_bloodPipe_C`) falls through the blood master, whose marks the spill lane already carries
(coop/world/spill_sync): a client's drops go to the host. Its spray was run on the rig, but among the other blood falling
there it was not told apart.

`[V]` (`coop/dev/entity_probe`, `ritual`, three peers): the host's two pieces filled the furfur altar's slots on all
three, and a burning gib in its sphere woke it, whose plush and `activated` reached both clients, a late joiner
included. Slot 1's knife stab was the host's and bloodied the knife on all three; slot 1's check of the rune altar was
run by the host.

`[V]` (`coop/dev/entity_probe`, `switch`, three peers): slot 1 beside a bomb box (`prop_bombbox_C`) opened it; the host
granted the open (213 of its 834 cm reach), and its blast and the box's going showed on the host and slot 1. Slot 1's use of
a cockroach nest added a roach to its own master, which roach_sync took back to the host's count (5 to 4, 6 to 5) within a
second each time.

- The pour props a sponge's dip births (`prop_sponge_bucketpour_C`, the bucket's `getFromWater`) come from its own peer `[?]`.
- A sponge's soap is its holder's own (see a soap bar's uses); the host's bound on a client's sponge stroke stays a soapy
  sponge's.
- A watered plant from a held bucket and a trowel's wall repair belong to other lanes.
- Every behaviour above is `[?]` until the lane's drill has run on the rig.
`GameplayStatics::PlaySound2D` tells the craft sound by its `Sound` parameter (a pointer compare against the held sound,
else a compare of its name index against the name interned once at install; the sound is held once seen) and its
source's class, and refuses it on every peer while a session runs; the host plays it at the bench instead, with
the game's default attenuation, and sends the bench's place (`EventCue` 142) at once, where every client plays it too, so
every player near the bench hears every craft and no one far off does. The hook is installed once the requester
feedback's seams stand, so it is the outer of the two PlaySound2D hooks (the last installed runs first): the craft sound
of a craft run for a client is refused here before the feedback's hook, which would send it to the asker alone, sees it.
The asker's scope, the quiet books and the hook's order are `[?]` until the craft drill (`craft_drill`) has run on the rig.

`[V]` (three peers, before the lane): slot 1's coalToSmall left its own copy four coal pieces and the host none, and the
host's coal gone. `[?]` after: slot 1's craft runs on the host, which loses its coal and gains four pieces, as slot 1
does; the host's save learns coalToSmall and slot 1's takes it; a joiner's save holds the host's book, a recipe learned
between the capture and its world-ready included, and finds the same coals; each craft plays its sound once at the bench on every peer, the host's 2D play refused. The craft drill's craft
and join arms prove the craft, the book and the joiner's save on the rig.

## Props that change on their own

A joiner loads the host's save, so every keyed world prop is a real save-loaded actor with its full Blueprint brain
ticking on every peer, and no wire carries arbitrary per-prop scalars. A prop whose brain advances a local accumulator
(concrete drying, a wall curing, food rotting, a plant growing) therefore simulates on each peer independently and
drifts; a prop whose change is derived from the shared clock does not. The rule is that the host owns autonomous
progression, in one of three shapes chosen per prop: park the brain and let the host author the progression through the
existing lanes (the pile shape); a host corrector that re-snaps a deterministic, clamped accrual when the game keeps
re-enabling the tick (the tape reel, at one hertz); or an anchor, a start stamp every peer computes from, valid only
while the rate is constant ([architecture.md](architecture.md), where the authority is going). The reel corrector and
the food's tick gate and the buckets' lane are built.

A world food takes the first shape (`coop/props/prop_food_sync`), cooking progress included. Its tick rolls temperature and spoilage and, at the
ends of the range, spawns a burnt or frozen copy and destroys itself, so a client's copy is refused its tick at the
script gate (`coop/props/food_tick_gate`: `prop_food_C.ReceiveTick` and the five subclasses that declare their own, a
switch on the actor's tick being undone by the food's `init` and the coffee cup's BeginPlay) and takes the host's
temperature, ripeness and uses, sent when they move, and the two poison fields a bite reads (written only by an MRE's
`spawn`, on the content it poisons; every FoodState carries them, so a content's birth, a change and a join all deliver them
and the SP save record, which holds none, is not their carrier). A client's bite runs on its copy, for its own hunger and effects, and goes to the host as `FoodBite`; the host
judges it within 400 uu of the sender's body (the door's and the coffee's reach) and takes at most one bite per 200 ms
from a slot, and its count answers. A bite it refuses changes nothing there and is answered with the food's own
`FoodState` to that slot, once a second at most, which puts the client's count back; the client's hunger and effects
stay its own. A last bite is already the host's through the prop act lane. A joiner gets every food again at its ready
edge, and a value whose copy is not born yet waits for it with no time limit (512 at most; at the cap the oldest is dropped and logged). A copy whose tick is refused paints what the tick would, its steam and its frozen look. A food in a hand is its
holder's: it keeps its tick, its condition goes out as `FoodHand`, and the copy the others show in that hand is refused
its tick on every peer and takes it. A client that lets a food go sends `FoodRelease`, taken from the player's drop bodies (`simulateDrop`,
`forceDrop`), since the host's new copy has none of what the hand kept, and the host takes over `[V]`
(`harness/autotest/autotest_food_state.cpp`: conditions, bites from each peer, a last bite, one burnt food on both, a
burn written on a client's copy, steam and the frozen flag, a held food shown both ways, a throw from each peer, a
rejoin; the verbs by reflection and the food `prop_food_C`). The host judges a release as a bite, within reach, with
its temperature in 0 to 2000, its ripeness finite and in -1 to 1e9, and its use count no higher than the host copy's;
one whose copy is not born yet waits 30 s for it, judged against where the sender stood, and a refused release is
answered like a refused bite. A held food placed down, not thrown, is run by the same drill on both peers `[?]`.

A raw patty, a raw sausage and the burger and hotdog dough convert on action 4, and the lantern prank's notepad on any use:
the body makes another prop and destroys the one used, so a client's use is asked of the host (`coop/props/prop_act_request`)
and the host runs the body on its own copy while the client only removes its own (`coop/props/prop_act_host`). What it makes
is the host's birth and the old one's end the host's destroy, so every peer takes both through the seams, and the Ariral the
notepad mints is the host's NPC, caught at its spawn (`coop/creatures/npc_world_enum`) and mirrored on the peers in the
session. A peer that joins afterwards is sent the converted food from the host's live props and never the raw one: the act
drill's `convert` phase has a rejoined client, judged after its own snapshot is applied, hold a mirror of each of the five
made props, and it fails when they are left out of the snapshot (`coop/dev/prop_act_drill_convert`). The Ariral's join is the
NPC lane's: the host's last client leaving drops its NPC elements, and the next join registers a standing NPC under a new id.

A world bucket's water, a concrete bucket's concrete and a cement bag's units are the host's, the base's mop bucket among them,
and a client's verbs on them are asked of the host ([props-buckets.md](props-buckets.md)). A placed radio or TV, and the ATV's radio, are the host's too ([radio-and-tv.md](radio-and-tv.md)). A camera's shutter and flash play for every player: a client's photo is told to the host, which plays it and sends it on as EventCue 139 or 140, and every peer plays the shutter and spawns the game's `cameraFlash_C` at the camera (`coop/props/photo_flash_sync`; a photo is an act with no state, so a joiner is sent none; drill arms `shutter` and `shutter_ask` of `coop/dev/event_cue_drill`, red `photo_flash_ask_off`) `[?]`. A light's switch and the hot plate's, with the plate's heat level, are the host's too, and a client's press is asked of the host ([props-switches.md](props-switches.md)). A 3D print and the object it prints are on [props-printer.md](props-printer.md).

The kitchen's machines and a placed radio or TV are on [kitchen-and-media.md](kitchen-and-media.md).

A keyed prop's fire (`coop/props/prop_fire_sync`) is its `flameBase`, whose fuel burns it down through its own
`fireDamage`, which only the host decides, so the host owns it. The host polls the burning props and sends each one's
flame, its fuel and the speed it spends it, at its edge, on a refuel, every 2 s while it burns and once when it goes
out (`PropFireState`); a client's copy shows that flame, lit by `prop_C`'s own `ignite`, and burns nothing down. A
prop's `ignite` is refused on a client's copy whatever called it; inside the client's own lighter or torch it is that
player's light and goes to the host with its fuel (`PropFireRequest`), and the host, with the sender within 8 m of the
prop, lights its own copy, as single player would. A flame spreading or a burning body is the host's to roll. Salt
rockets keep their own lane, a prop in a hand is left to its holder, and a joiner gets every burning prop again at its
ready edge `[V]` (`harness/autotest/autotest_prop_fire.cpp`, three runs: a log the host lights and puts out, shown and
out on the client, and a log the client's lighter lights by its own click, its copy unlit at the click and the host's
flame back on it).

The robot cleaner (`prop_roomba_C`) drives itself by physics, its turns its own, and its overlap takes items from the
trash piles it passes into its own container. It is the host's: a client refuses the cleaner's tick and its pickup at
the script-body gate, and while the host's cleaner runs the host claims its drive, so every copy follows the host's pose
on the drive stream and a client turns the brushes itself. A client's press of the switch (action 5) is refused and
asked of the host (`RoombaIntent`), which judges the reach and presses its own cleaner; every change of its `active`
goes out (`RoombaState`), to a joiner too, and a copy takes it through the cleaner's own `use`
(`coop/props/roomba_sync`) `[V]` (`coop/dev/roomba_probe`: the host's cleaner switched on, the client's copy within 10
cm of it each second and resting 1 cm from it; the client's press switched the host's off and its own).

A mop bucket (`prop_bucket_C`) holds its water as `Height`, with `soap` and the alcohol it brews beside it. Its tick
pours the water out while it is tipped, fills it under water and brews; its left click fills it from water, waters a
plant or throws the water out, a sponge dips in it and a jar takes from it. A cement bag's left click on a bucket with
water and `canConcrete` turns it (`lib.replaceProp`) into a concrete bucket (`prop_concreteBucket_C`) of round(Height /
MaxHeight * 20) `units`, taken from the bag. The trowel's left click takes one unit, a tip spills five, a 600 s timer
dries it, and an empty one turns back into a mop bucket. All of it used to run on the peer it ran on and nowhere else: a
client's water and mix stayed on its screen, and its concrete bucket existed only there (`coop/props/bucket_sync`). The
host sends a mop bucket, a concrete bucket or a cement bag when it changes (`BucketState`): a bucket's own tick marks it
when its state moved past a row's worth since the host last told it, and a verb the host runs marks what it changed. One
bucket goes at most ten times a second, and with nothing changed the lane does no work. A joiner gets every one at its
world-ready, the lane's one walk of the buckets. A client puts each row on its copy through the bucket's own `upd` or
the concrete bucket's `updStage`. The client's concrete buckets are refused their tick at the script-body gate, so the
spill, the drying and the turn back are the host's. Its mop buckets keep their tick for the water's look while tipped,
and a change to one outside that tick, which is one of its own verbs, goes to the host as the water and soap the verb
left (`BucketIntent` op 0). Its player's cement bag on a bucket (op 1) and trowel on a concrete bucket (op 2) are
refused there and asked of the host, the trowel taking its load at once. The host judges each ask within 6 m of the
sender's body, mixes with the bag's own rule and `lib.replaceProp`, whose births reach every client as any host birth,
and runs `takeConcrete` on its own copy. A refused ask is answered with the host's row of the bucket to the sender
alone, which puts its copy back. `[V]` on the rig, three peers (`coop/dev/bucket_drill`: fill, throw out, fill, mix,
take, and the last take that turns it back, once by a client and once by the host): every step's water, units, stage and
bag on all three peers; before the lane a client's every step stayed on its own copy, and its concrete bucket had no
host element. The lane, its ReceiveTick watch included (21,000 calls a second), cost 0.56 ms a second on the host and
0.45 to 0.54 on a client, against 0.64 and 1.03 to 1.06 when the host read them on a timer. A class counts by its parent
chain: the base's mop bucket, `prop_bucket_mop_C`, a `prop_bucket_C` with nothing of its own, stood on each peer alone
under an exact match (Ghezra/Multivoid issue 42) `[V]` (`VOTVCOOP_BUCKET_CLASS`, `VOTVCOOP_BUCKET_EXACT=1` its red arm:
a client's fill read 35 there and 0 elsewhere; now every step matches on all three).

A bucket's water and concrete and a cement bag's units are the host's ([props-buckets.md](props-buckets.md)); so are a
light's switch ([props-switches.md](props-switches.md)), a photo's picture, a tape's repair and a custom picture ([props-camera-tape.md](props-camera-tape.md)).
