# Buckets and cement bags

A world bucket's water, a concrete bucket's concrete and a cement bag's units are the host's on every peer, and a client's verbs
on them are asked of the host. The identity, birth and drop of the props themselves are on [props.md](props.md).

## What the game does

A water bucket (`prop_bucket_C`, and the base's mop bucket `prop_bucket_mop_C`, a bucket with nothing of its own) holds
`height` of water up to `maxHeight`, with `soap` and a brewing `alcoholP` that turns `alcohol` on at 1. Its tick eases
`height_interp` toward `height` and redraws the water; tipped, it pours; upright and in the water float list (`waterFloatMaster`'s `actorsInWater`, which a `waterVolume_C` overlap fills), it rises to the water's surface (`depth_w`) less its bottom point (`calcPoints`), inside `maxHeight`. A held soap adds its amount
to `soap`, a sponge or mop dipped takes 2 cm of water or one soap (a mop's dip names no tool), a clean jar takes a part of a brewed bucket's water. A cement bag
on a bucket with water makes it (`lib.replaceProp`) a concrete bucket (`prop_concreteBucket_C`) of
round(`height` / `maxHeight` * 20) `units`; a trowel takes one unit, the last turns the bucket back into a water bucket, and 600 s
dry it. A bag gives or takes one unit of another bag. Before the lane, each peer ran all of it on its own copies.

## Who owns what

- The host owns a world water bucket's `height`, `soap`, `alcohol`, `alcoholP` and `alcReady`, a concrete bucket's `units`,
  `dry` and `dryTimer`, and a world bag's `units`. A held item is its holder's own and reaches the host in its drop's record.
- A client's water bucket copy runs its own tick, for the water's look. At the tick's entry the host's last row is written
  into it (`coop/props/bucket_pin`), so what the copy's own code changed since lasts at most one tick and the water drawn is
  the host's. A client's concrete bucket copy never runs its tick, and no peer's copy runs `deleteAlc`, which destroys the bread
  and sugar of a brew: the host's own brew destroys them and the destroy lane relays it.
- A copy is a peer's by one rule (`coop/props/mirror_gate`): on a client every world copy but the one in the local hand, on
  the host the copy shown in a client's hand.

## The rows

`BucketState` carries up to ten rows of 20 bytes: the element id, the type (plain, concrete, bag), flags (`alcohol`,
`alcReady`, `dry`), a count (soap or units), a level (the water), a progress (the brew or the drying clock) and a per-element
`seq`. The host reads an element after its own tick (a water or concrete bucket), after a bag's transfer, and when it applies a
family; it sends a row when a field moved past a row's worth (bools, counts and the water exactly, the brew by 0.01, the
drying clock by 5 s), at most ten rows a second for one element, carrying the latest values. A row for a copy not yet bound waits
for its bind and is applied at the bind, unless a newer row has been applied since; it and every other per-element record
end with the element, at the engine's announcement of its end `[?]`. A joiner is sent every element at its world-ready, each row
numbered with the element's next `seq` like any other, bar one whose drop record is still in flight. A client keeps a row only when every number is finite and in its class's range, and
refuses a message whose length, row count or padding is wrong.

## A client's verbs

Six families of `PropActRequest` (`coop/props/prop_act_bucket*`; the registry is `coop/props/prop_act_families`):

| Byte | Verb | The host's judge | The host's apply at the commit |
|---|---|---|---|
| 6 | a held soap on a bucket without alcohol | the held class, the amount 0 to 10 | `soap` plus the amount, the soap's use spent |
| 7 | a clean jar on a brewed bucket | the held jar, alcohol and more than a third of the water | the water down by `maxHeight` / 2.4, the jar's use spent |
| 8 | a held sponge or mop dipped | water above 10 cm, the branch (soap or water) equals the host's | one soap, or 2 cm of water |
| 9 | a held cement bag on a bucket | `canConcrete`, the units the water makes equal the client's | a concrete bucket of that many units replaces the bucket |
| 10 | a held trowel in a concrete bucket | the concrete is not dry | `takeConcrete` on the host's copy |
| 11 | a unit between the held bag and a world bag | the world bag can give or take | the world bag's units, one more or less |

A client's watch lets the game refuse where the Blueprint would refuse or do nothing; otherwise it announces the hold, asks and
cancels. A grant reserves the target for the sender until its commit; the client replays its half (the game's own verb, or for
9, 10 and 11 a spend of the held item) and commits 0 or 1. A dip's replay is the item's own click, which traces from the player's view at that moment: a player who looked
away from the bucket in the round trip misses it, so the replay then runs the granted bucket's `dipped` itself (a mop's
names no tool) and, when it dips, the item's own tail: wet, and the wade sound, without the click's arm swing. At 1 the host reads the judge's condition again and writes the
recorded value; when its own player or tick changed the target in the round trip the apply is counted, not written, and the
asker's copy gets the host's row, sent to the asker alone. At 0 the asker's copy gets the host's row. A verb the client cannot
form from what it reads (the copy, the hold, the amount) is cancelled and said once, never run unasked on the shared copy. The
host counts the held cement bag's units itself, by the bag's key (`coop/items/item_contents`; [fuel-machines.md](fuel-machines.md), What an
item holds): from the take of the world copy it was taken from, else from the holder's profile bounded to the bag's 50, and its
class default of 50, said once, when a hold has no entry yet but the host observed its key. The mix and transfer judges refuse what
the count cannot pay, spend it whole or not at all, and the count ends with the item's drop, not with a hold or the peer leaving. A
trowel's take is the game's own rule. A mix or a transfer asked before the host has observed the held bag's key waits at its queue
head, in the same five-second window as a held pour, and is refused at its bound; that head blocks the sender's later requests for
the while. The host's own player's verb on a target a client has reserved is
cancelled for that round trip.

## The metal detector

`comp_metalDetector_C::checkRadius` runs every 0.25 s while the detector is
on. It traces 5 m along the detector's own forward vector, finds the closest buried item within 25 m of the hit that
lies ahead of the hit along that vector, and sets the strength (`powr`, 0 to 1) and the beep interval (`maxt`, 1 s down
to 0.05 s as `powr` to the fourth rises, 2 s with nothing found). Only with an item found does it show a pulse at the
hit (`eff_metalDetectorPulse`) and beep at the pitch 1 to 1.5 (`powr` squared); with none the beep stays at 0.8. After
each of its own checks, the holder sends what the game wrote (`DetectorPulse`, `coop/props/detector_sync`, read by
`ue_wrap/devices/metal_detector`): with an item found, the hit, its normal and the strength; with none, an empty check.
The host judges a client's check by its budget (a detector checks four times a second; a burst of six, refilled five a
second) and, for a found one, its hit within 10 m of the client's body; it plays what passes and passes it on, with
the slot of the sender it saw whatever the message says. The other players show the pulse and beep at the holder's
body, on the game's own interval and pitch, while the holder's checks keep coming. A check is a transient act, so a
joiner is replayed nothing: the checks of a detector already on reach it once it is world ready. Each found check
restarts that holder's one beep on the others' machines, as the game's does on the holder's, besides the tick's. The drill
is `detector_drill` (`pulse`, `forged`).

## A tipped bucket's pour

A water bucket tipped while it simulates, in a player's grab, pours from its tick: 0.1 s after the tick cuts `height` to what
the tipped rim holds, it spawns one `prop_sponge_bucketpour_C` per 2 of the eased drop at its `pour` point, with the bucket's
velocity and a scatter. The tipped pour reads neither `soap` nor the brew, so plain, soapy and brewing water pour alike. A
blob that lands cleans the grime whose box holds its hit point (`cleanSponge`), puts out fires near it and shorts a screen.
A client's pour was its own world's (Ghezra/Multivoid issue 44): its blobs never crossed, its cleaning was a fall the host's
judge refuses for want of a sponge (`coop/interactables/grime_judge`), and the host's copy, moved by the client's grab,
never poured. Now (`coop/props/bucket_pour`, `BucketPourAsk`) a blob born near a bucket the client moves, and not a host
blob's copy (bound to an element by the next frame), is sent to the host with its place and velocity and the copy's level
after the pour, and removed on the client. The host takes it when the bucket is in the sender's grab, the blob within 3 m
of its copy and the sender within sixty blobs a second: it spawns the blob itself, so every peer sees it and its cleaning,
fire and short are the host's, and takes its water to the client's level, at least 2 and at most 6 a blob, refusing blobs
once it is empty. `[V]` (`coop/dev/entity_probe`, `VOTVCOOP_ENTITY_PROBE=pour`, three peers on build 357): slot 1 grabbed
a full bucket (36.6) and held it turned over a blood stain; the host spawned its 8 blobs and refused 3 past empty, its
water fell to 0 on every peer, and the stain fell from 100 to 56.8 on the host, on slot 1 and on a slot that joined after.

## A carried bucket's fill

A bucket a client carries into water fills from the game's tick on the client's copy, and the host's row, written at that
copy's next tick, took the water back. Now (`coop/props/bucket_sync`, `BucketFillAsk`) the pin reads the copy before it writes:
a rise past the host's last row is asked of the host with the level reached, and the copy keeps its water until the host's
answer, its row, which ends the ask; only a further rise asks again. A refused bucket waits 1 s before its next ask,
doubling to 8 s on each refusal in a row (a copy floating in water fills at every tick of its own), and an ask with no
answer in 3 s is given up. The host
judges it on its own copy, by the game's own fill rule: the sender's body within 3 m of it, the copy upright, a water volume's
box holding its bottom point, and the level no higher than that water's surface less its bottom point, nor `maxHeight`. Both
the box and the surface are widened by 40 cm, as the host's copy of a carried bucket is its holder's hand mirror, which stands
where the puppet's hand is. A fill is written, repainted (`upd`, which a copy in a client's hand does not tick) and sent as a
row; a refusal sends the host's row to the sender, which puts its copy back.

## A soap bar's uses

A soap bar (`prop_food_soap_C`) used on a held dry sponge takes one of its `soapamount`, which its record keeps, and soaps
the sponge; at none it goes. A client's use took one from its own copy alone, so the host's bar and the other copies kept
the full count. Now (`coop/props/soap_sync`) a client's use that took one asks the host (`SoapUseAsk`, the bar's element
id); the host judges it (a sponge in the sender's hand, its body within 6 m of the bar, four a second), takes one from its
own bar while more than one is left, and sends the count to every client (`SoapCount`), as it does after its own use; a
refused ask sends the host's count, which puts the asker's copy back. The last use, which destroys the bar, stays the prop
lane's ask. A sponge's own soap is not shared, as the game keeps it in the hand: a held item is a view actor the hand
respawns at every switch and its record has no soap, so the soap lasts while one player holds the sponge and every effect
of it is that player's `[V]` (`coop/dev/entity_probe`, `soap`, three peers: slot 1's copy read 10 against the host's 5 and
took the host's count at its first use, slot 1's two uses took the host's bar from 5 to 3, and the host's own use reached
slot 1 at 2; slot 2 joined after the uses and is not read).

## A workbench's craft

A workbench (`prop_workbench_C`) crafts through its own `craftItem`, which the crafting menu's pick runs on the picking
player's machine: the bench's `Update` reads the props in its box, and when the pick is one of the crafts they make, the
recipe (`list_craftrecipes`) joins the save's learned recipes, its ingredients in the box are destroyed, its results
spawned over the bench and a 2D sound played. A client's craft destroyed the ingredients for every player (a client's
destroy of a prop crosses) but spawned its results on that client alone (a client's spawn of a shared prop never reaches
the host), so the results were lost to the world `[V]` (before: slot 1's coalToSmall left its own copy four coal pieces
and the host none, and the host's coal gone). Now (`coop/props/craft_sync`) a client's `craftItem` is refused and asked of
the host (`CraftAsk`: the bench's element id and the pick). The host judges it (a workbench, the sender's body within 4 m
of it, two a second, a pick of letters, digits and underscores) and runs the bench's own `craftItem` on its copy, whose
destroys and spawns the prop lanes carry to every player. A refused craft, or one whose ingredients are not on the host's
bench, does nothing, without a word to the asker.

The learned recipes are the host's save's `crafts`, which `saveSlot_C::addRecipe` appends to (with its "New craft recipe
added" hint and the crafting book's refresh); the workbench's craft is its only caller. Each recipe the host's save
learns goes to every client (`CraftRecipe`), whose own save slot's `addRecipe` takes it, so every player's crafting book
shows it; a joiner gets the host's whole list at its world-ready, and `addRecipe` does nothing for a name already known.
The name is read from the list `addRecipe` appended to, as its parameter is a reference its frame does not hold.

The craft sound was the game's 2D `craftsound`, played on the machine that ran the craft. A pre-hook on
`GameplayStatics::PlaySound2D` refuses it on every peer when a workbench plays it; the host plays it at the bench instead,
with the game's default attenuation, and sends the bench's place (`EventCue` 142), where every client plays it too, so
every player near the bench hears every craft and no one far off does.

`[V]` (`coop/dev/entity_probe`, `craft`, three peers, build 373): before, slot 1's coalToSmall left its own copy four coal
pieces and the host none, and the host's coal gone. After, slot 1's craft ran on the host, which lost its coal and gained
four pieces, as slot 1 did; the host's save learned coalToSmall and slot 1's took it; the host's own coalToBig then made
one coal of the four on every peer and every save learned it; slot 2, joining between the two crafts, got the host's
learned list at its world-ready and coalToBig live, and found the same two coals. Each craft played its sound once at the
bench on all three peers, the host's 2D play refused each time.

## Buried loot, digging and the metal detector

The underground spawner (`undergroundGarbageSpawner_C::Timer`) buries a random item (a `dirthole_item_C`, ten minutes'
life) near the gamemode's `mainPlayer`, so each machine buried its own loot around its own player. A shovel's dig
(`mainPlayer_C`'s `dig` notify) spawns a `dirthole_C`. Its begin play is the reveal: the buried item within 40 cm gives
up its item, and the buried item goes. A hole has no save. Before, the host's buried coal never reached slot 1, and slot
1's dig revealed its own copy of an item on slot 1 alone `[V]`. Now:

- **Spawner** (`coop/world/dig_sync`). A client's timer is refused. After its own run, the host runs it once for each
  client's body, so loot still turns up around every player. Buried items cross on the build lane (`Kind::Buried`).
  Their copies don't tick (so they never run out their own life), and get their key from the record, because the
  item's own `loadData` doesn't set it.
- **Dig**. A hole's reveal is refused on a client. A hole the client's own player dug goes to the host (`DigAsk`: place,
  rotation, ground) and is taken away. The host checks it (the sender within 5 m, three a second) and digs the same
  hole, whose reveal runs there and whose item crosses on the prop lanes.
- **Holes**. The host names each of its holes to every client (`DigHole`, and to a joiner when its world is ready), and
  names its going. A client shows a copy. A dirt ball touching a copy is refused, since the host's ball fills the
  host's hole. If a client's player fills a copy by hand, the fill goes to the host, which fills its own hole when that
  player is within 10 m. Otherwise the copy comes back.
- **Detector** (`coop/props/detector_sync`). `comp_metalDetector_C::checkRadius` runs every 0.25 s while the detector is
  on. It traces 5 m along the detector's own forward vector, finds the closest buried item within 25 m of the hit that
  lies ahead of the hit along that vector, and sets the strength (`powr`) and the beep interval (`maxt`). It then shows
  a pulse at the hit and beeps (`detectbeep`). After each of its own checks, the holder sends the hit, normal, strength
  and found flag (`DetectorPulse`). The host plays a client's pulse, if its hit is within 10 m of the client's body, and
  passes it on. The other players show the pulse and beep at the holder's body, with the game's own interval and pitch.

On the rig (`VOTVCOOP_ENTITY_PROBE=dig`, three players) `[V]`:
- The host's buried coal reached both clients.
- Slot 1's dig reached the host: the host dug, revealed the coal, and its hole and coal showed on all three.
- Slot 1's detector found the coal (strength 210), and the host and slot 2 showed its pulses and played the faster beep.

Not checked on the rig: the real shovel montage (the drill's `useShovel` plays no notify there), a fill, or a bury.

## A vending machine

A vending machine (`prop_vending_C`, and the soda machine below it) keeps its balance and each item's stock in its own fields.
A coin (`pmoney_`) used on it adds to the balance, action 4 buys the item the player looks at, and action 7 drops the balance
back as coins. Each ran on the machine that did it, so every player had a different balance and stock, and a client's coins and
purchases were its own. Now the machine is one family of prop_act's registry (`coop/props/prop_act_vending`, family 17):

- **Client:** its coin, buy and change are cancelled where they enter and asked of the host (`PropActRequest`, the op in the first
  byte of the verb, a buy's item name after it). A coin stays in the asker's hand until the host answers: a grant destroys the
  asked coin wherever it is now, in hand or dropped, and a refusal leaves it, an answer that comes late included (the ask carries a
  number of its own, which the answer brings back). The same coin asked twice while its first ask is open is one ask. A buy or
  change shows the game's own hint, which the host's copy raises inside the asker's requester-feedback scope. Its restock
  timer is refused.
- **Host:** judges each ask (the prop's class, the sender's reach, a coin by the hand lane's own record of the sender's hand, a buy's
  item in the machine's list) and runs the machine's own verb on its copy. The coins and items that verb drops sync through the prop
  lanes. The balance and the stock are one state kind (`PropActState`, kind 6: the balance as an int32 and the stock of each item as
  an int16), told to every client where the game changes them (the machine's ubergraph, except its tick entry, and `loadData`) and
  to a joiner in the state snapshot; a client writes them and redraws the item boxes, and holds a state for a copy whose stock list
  is not the host's size until it is bound or its own `loadData` has run.
- **The record:** the prop record lane (`prop_save_data`) covers a vending machine, which no other lane claims. The balance
  (`ints[2][0]`) and the stock (`ints[4]`, as many items as the class's default object holds, read at the install: seven for both machines) are declared the state kind's alone, so a record
  never writes them on any peer. The prices and items stay the record's, and a client's own record of a machine is refused whole by
  a record gate (`vending_record_gate`) and answered with the host's row and the host's state, so a client cannot set a machine's
  balance, stock or prices, nor the restock fields the record also carries.

The coin is judged at the level of a prop in a player's hand (its holder's own, `mirror_gate.h`): a coin is a plain `prop_C` with
no hand record, so the host cannot know which coin a client holds, and a client that states a false hand can have a coin counted.
This family is not money-safe; exact coin authority is the money-authority work's. `[?]` until the vending drill has run on the rig.

## Wires and their circuits

A wire (`wire_C`, an actor_save keyed actor) is drawn with the wire tool between two props, a building piece or another
wire's end, and its circuit is a pulse a frame: a battery, a button, a sensor or a spark calls the wire's `pass`, which
calls `wirePass` on the part at its far end and `pass` on the wire it feeds (a switch that is off stops that feed). A
wire existed only on the machine that drew it, and every machine ran its own circuits. Now (`coop/props/wire_sync`) the
host makes every wire. A client's drawing is taken down where its second end would attach (`attach_b` is refused and
the wire destroyed; the tool forgets its wire either way) and its two ends are asked of the host (`WireAsk`); the host's
own and every granted wire go to all as `WireBorn` with the save key it gives the wire (the game's `GetKey` hands one
back without keeping it), so the asker's copy comes the way every other peer's does. A client's cut is refused on its
copy and asked (`WireCut`). Only the host's circuits run: a client refuses every wire's `pass` and every part's
`wirePass`, and asks its spark (once, held, let go), its wire button presses and its wire switch flips (`WirePulse`).

The host judges each ask per sender (`wire_sync_judge.cpp`, the shape of `prop_switch_sync`'s): one `IntentQueue` per
kind in the sender's `PerSlotState`, served one head a frame at the lane's budget; a dead sender, a target that does not
resolve or is not the kind the ask names (a press of what is no button, a flip of what is no switch), a spark from a hand
holding none, and a target out of the sender's reach (`IntentTarget::ForClientIntent`, the use trace's 200 and the pose
pad; a drawn wire's second end, the one the release aimed at) are refused. A sender with no body on the host yet waits
at its queue head. A refusal is counted by reason, said once per sender per ten seconds, and answered: a switch's with
the host's state, a cut of a wire the host no longer has with that cut, and the ones the asker could not foresee with the
game's `use_deny`. A receive checks the payload's size, the sender's slot and every ranged field (a pulse's mode and
state, an end's kind, wire end and place) before it queues anything. A held spark runs on the host each frame until its
let-go, its holder's death, its target's loss or a hand that no longer holds a spark (the hand's own announcement).

A wire switch's `active` (its action 5 flips it and its sprite) is the host's: where its own flip ends on the host the
state goes to every peer (`WireSwitchState`), and a client's copy flips by its own action to match. The switch keeps
no save record of its own, so a loaded copy starts at its class's default, on. A joiner is sent, at its world-ready, every wire made and cut
this session, the parts on and every switch; a birth whose end is not bound yet, and a switch state for a copy not bound
yet, wait for the bind. The host sends the parts its circuits turn on and off (`WirePower`), and a client shows a bulb,
pixel, polarized pane, buzzer, laser, laser sensor, teleport beam (the orb is one), piston or motor by running its
`wirePass` while it is on (a piston slides its head and a motor turns its part on each copy), and a jet's or turbine's
flame and sound. A beam's `tp` runs on the host alone (a client's copy moves nothing), and the host's beam (or orb)
moving another player's body is that player's teleport, ordered to its machine (`teleportWObackrooms` on a puppet, from
a beam, becomes a `TeleportClient` order, one a second). A wire gun's shots (`arirGun_shoot_C`, `tentacleBallShot_C`,
`kavotiaShot_C`) are host spawns that cross as world-actor mirrors (the gun is a source row of the EX spawn catch).
Still the host's alone: a magnet's pull and a gripper's grab move only the host's copies, whose props the prop lane
carries. A wire saved before this build may have no key a client shares, so a client's spark or cut of one does nothing.

`[V]` (the wire drill, `wire_drill`, three peers, client 2 joining after slot 1): each arm said PASS -- a client's draw
was taken down and made by the host with its bulb lit on the client; its cut, button press and switch flip were refused on
its copy, run on the host and followed; its spark, held spark and let-go lit, held and darkened the bulb; a joiner held the
host's wire, its lit bulb and its switch flipped off; six forged asks were refused by reason and nothing ran. Each red said
FAIL: the draw, cut, spark, button and switch asks off, the switch's state and the parts' power not sent, no join
snapshot, no judge. A 60 s idle of three peers logged no error.

`[V]` (on the fork's build, a fork-only probe, three peers): the host laid a battery, a button and two bulbs and drew a wire
from the battery to the second bulb, which lit on all three. Slot 1 drew a wire from the button to the first bulb (its
copy took the host's key), pressed the button twice (the host ran each press, and the first bulb lit on slot 1 and
slot 2) and cut the host's wire, which went from all three and put the second bulb out. Slot 2, joining after both
wires, found the first in its save and was sent the second.

A part is on for the clients while the host's circuit passed it within 300 ms or within its last four frames: a steady
circuit's passes came 110-220 ms apart on the rig (the 150 ms it had first blinked a jet's flame and a laser's beam off and
on for a client, 9 samples in 100). `[V]` (on the fork's build, a fork-only probe, host and slot 1): a battery's jet and laser
showed on, on slot 1, in all 99 half-second samples after they lit; a lit hydrogen balloon's burst, an explosive vehicle's
blast on impact and a wire dynamite's blast were three explosions on the host and three on slot 1.

`[V]` (on the fork's build, a fork-only probe, three peers): the host wired a battery to a piston, a motor and a wire gun;
the piston's head slid out and the motor's part turned on slot 1, and the gun's shots (some eighteen alive at a time)
showed on both clients, a late joiner included, and wound down with the host's. Slot 1 sent onto a powered beam was
ordered to the far beam's place and stood there; the host's own trip through the same beam (the game's own teleport)
landed beside it.

`[V]` (on the fork's build, a fork-only probe, host and slot 1): a host battery fed each of the seventeen logic parts, each
lighting a bulb of its own, and six display parts; slot 1 showed the same parts on as the host at every sample for a minute
(the flipflop's, both gates', the route's, the sequence's and the laser receiver's bulbs, and the pixel, both polarized
panes, the buzzer and the laser sensor). The parts dark on both stay dark under a steady battery with nothing set (a not,
a switch, a reader with no disc). Not seen: the laser itself, which did not stand where it was laid.

## Welds, struts and glue

Each of these ties two props, and each was made on the machine of the player who made it, so the props stood tied
there alone. Now (`coop/props/joint_sync`) they are the host's:

- **A weld:** `weld_C.weld` (the welder's release, and the toolgun's weld tools) attaches prop A to prop B. A client's
  weld is an ask (`WeldAsk`, both props and where the weld sits on each) that the host welds on its own copies; the
  host's own and every asked weld go to all as `WeldBorn` with the save key, every peer welds its copies (the asker
  its own weld actor), and a joiner is sent every weld made this session.
- **A strut:** the strut maker's release spawns a `prop_gst_C` between two ends and ties its two constraints
  (`attach`). A client's release is an ask (`GstAsk`, the ghost's place, turn and scale and both ends) that the host
  makes; the strut crosses as the host's prop, and its ends go to all (`GstTie`), a joiner every strut, so each copy
  is tied as the host's. A client's own `attach` is refused.
- **Glue:** a glue bottle's tick leaves a `gluePoint_C` where its nozzle touches, and two that meet tie their props. A
  client refuses the tick of every copy but the bottle in its own player's hand, which glues as the game does: a point
  it leaves on a prop is taken away there and asked of the host (`GlueAsk`: the prop and the point's place in its frame),
  which makes it on its copy when the sender's body is within 4 m, two a second at most. Every point the host makes on a
  prop goes to all (`GlueBorn`), a joiner every one. A point on the level stays its maker's alone.

`[V]` (on the fork's build, a fork-only probe, three peers): slot 1 welded one pair of props, the host welded another and
made a strut between a third. Both welds held on all three (slot 1's weld its own weld actor, keyed as the host's),
the strut was tied on both clients, and slot 2, joining after, was sent both welds and the strut's tie. Each client
refused its copies' glue bottle ticks; the host's one glue point landed on the level, so a point on a prop and a
client's strut maker were not run.

`[V]` (on the fork's build, a fork-only probe, three peers): slot 1, a glue bottle in its hand, pressed its nozzle to a crate;
each point its bottle left was asked of the host, which made it on its copy, and the host and slot 1 each held 16 points
on that crate at the end, slot 2 (joining after) made the host's. Asks closer than half a second apart were refused, as
the pacing holds them. Not run: the host's own bottle on a prop (its nozzle in the test met nothing).

## A dropped item

A bucket, bag or trowel a client drops reaches the host in the drop's save record. A class gate refuses a record the sender's own
drop does not await, and one with a number past its class's range (the water above `maxHeight`, soap above 10000, concrete
above 20 units, a bag above its cap, a trowel above 5). The item-contents gate holds a concrete bucket's and a bag's units to
the host's count of the dropped item (`coop/items/item_contents`). A refusal
is final for the record: the element's rows are not held back, and the host's row of the element goes to the sender, when the
host's copy has an element id `[?]`.

## A tipped bucket's pour

A water bucket tipped while it simulates, in a player's grab, pours from its tick: 0.1 s after the tick cuts `height` to what
the tipped rim holds, it spawns one `prop_sponge_bucketpour_C` per 2 of the eased drop at its `pour` point, with the bucket's
velocity and a scatter. The tipped pour reads neither `soap` nor the brew, so plain, soapy and brewing water pour alike. A
blob that lands cleans the grime whose box holds its hit point (`cleanSponge`), puts out fires near it and shorts a screen.
A client's pour was its own world's (Ghezra/Multivoid issue 44): its blobs never crossed, its cleaning was a fall the host's
judge refuses for want of a sponge (`coop/interactables/grime_judge`), and the host's copy, moved by the client's grab,
never poured. Now (`coop/props/bucket_pour`, `BucketPourAsk`) a blob born near a bucket the client moves, and not a host
blob's copy (bound to an element by the next frame), is sent to the host with its place and velocity and the copy's level
after the pour, and removed on the client. The host takes it when the bucket is in the sender's grab, the blob within 3 m
of its copy and the sender within sixty blobs a second: it spawns the blob itself, so every peer sees it and its cleaning,
fire and short are the host's, and takes its water to the client's level, at least 2 and at most 6 a blob, refusing blobs
once it is empty. `[V]` (`coop/dev/entity_probe`, `VOTVCOOP_ENTITY_PROBE=pour`, three peers on build 357): slot 1 grabbed
a full bucket (36.6) and held it turned over a blood stain; the host spawned its 8 blobs and refused 3 past empty, its
water fell to 0 on every peer, and the stain fell from 100 to 56.8 on the host, on slot 1 and on a slot that joined after.

## A carried bucket's fill

A bucket a client carries into water fills from the game's tick on the client's copy, and the host's row, written at that
copy's next tick, took the water back. Now (`coop/props/bucket_sync`, `BucketFillAsk`) the pin reads the copy before it writes:
a rise past the host's last row is asked of the host with the level reached, and the copy keeps its water until the host's
answer, its row, which ends the ask; only a further rise asks again. A refused bucket waits 1 s before its next ask,
doubling to 8 s on each refusal in a row (a copy floating in water fills at every tick of its own), and an ask with no
answer in 3 s is given up. The host
judges it on its own copy, by the game's own fill rule: the sender's body within 3 m of it, the copy upright, a water volume's
box holding its bottom point, and the level no higher than that water's surface less its bottom point, nor `maxHeight`. A
water volume is `waterVolume_C` or any loaded subclass of it (the dirty, black and blood water, the basement flood, an
aquarium's, a spawned one: the game's float list fills a bucket in any of them), not frozen. Both
the box and the surface are widened by 40 cm, as the host's copy of a carried bucket is its holder's hand mirror, which stands
where the puppet's hand is. A fill is written, repainted (`upd`, which a copy in a client's hand does not tick) and sent as a
row; a refusal sends the host's row to the sender, which puts its copy back, and says where the host's copy, the sender's
body and its hand mirror stood.

`[V]` (`coop/dev/entity_probe`, `carryfill`, three peers): a bucket the host put in the basement flood
(`waterVolume_basementFlooder_C`), its own tick off, with slot 1 beside it: slot 1's copy filled itself to 38 and asked. On
the build before, the host refused it ("it stands in no water here") and its 0.0 wiped slot 1's water, as players saw; now
the host took it to 38.0, and its row reached slot 1. A bucket filled in the hand (`getFromWater`) and set down was the
host's already: its record carried 35 (33.3 after its splash) to every copy.

## A soap bar's uses

A soap bar (`prop_food_soap_C`) used on a held dry sponge takes one of its `soapamount`, which its record keeps, and soaps
the sponge; at none it goes. A client's use took one from its own copy alone, so the host's bar and the other copies kept
the full count. Now (`coop/props/soap_sync`) a client's use that took one asks the host (`SoapUseAsk`, the bar's element
id); the host judges it (a sponge in the sender's hand, its body within 6 m of the bar, four a second), takes one from its
own bar while more than one is left, and sends the count to every client (`SoapCount`), as it does after its own use; a
refused ask sends the host's count, which puts the asker's copy back. The last use, which destroys the bar, stays the prop
lane's ask. A sponge's own soap is not shared, as the game keeps it in the hand: a held item is a view actor the hand
respawns at every switch and its record has no soap, so the soap lasts while one player holds the sponge and every effect
of it is that player's `[V]` (`coop/dev/entity_probe`, `soap`, three peers: slot 1's copy read 10 against the host's 5 and
took the host's count at its first use, slot 1's two uses took the host's bar from 5 to 3, and the host's own use reached
slot 1 at 2; slot 2 joined after the uses and is not read).

## A workbench's craft

A workbench (`prop_workbench_C`) crafts through its own `craftItem`, which the crafting menu's pick runs on the picking
player's machine: the bench's `Update` reads the props in its box, and when the pick is one of the crafts they make, the
recipe (`list_craftrecipes`) joins the save's learned recipes, its ingredients in the box are destroyed, its results
spawned over the bench and a 2D sound played. A client's craft destroyed the ingredients for every player (a client's
destroy of a prop crosses) but spawned its results on that client alone (a client's spawn of a shared prop never reaches
the host), so the results were lost to the world `[V]` (before: slot 1's coalToSmall left its own copy four coal pieces
and the host none, and the host's coal gone). Now (`coop/props/craft_sync`) a client's `craftItem` is refused and asked of
the host (`CraftAsk`: the bench's element id and the pick). The host judges it (a workbench, the sender's body within 4 m
of it, two a second, a pick of letters, digits and underscores) and runs the bench's own `craftItem` on its copy, whose
destroys and spawns the prop lanes carry to every player. The host runs it inside the asker's requester-feedback scope
(`coop/requester_feedback`), so the game's own words for the craft are the asker's, never the host's: "Cannot craft" for a
pick the bench's box cannot make (`craftItem` reads the box itself, so the host needs no check of its own) and "New craft
recipe added". A craft the host refuses (out of reach, too fast, a malformed pick) plays the game's refusal sound for the
asker alone, and a craft that arrives while those seams are not up yet is refused, counted and said once. A client whose
link is down refuses its craft, which would run on its copy alone. A workbench is `prop_workbench_C` or one of its kinds,
the portable bench and the cutting board, which declare no `craftItem` of their own and craft through the workbench's;
the lane resolves the workbench's class once and compares pointers up the bench's class chain, so a kind is judged,
asked and heard as the workbench is. The craft drill's `kind` arm crafts at a portable bench (red: `craft_bench_kinds_off`).

The learned recipes are the host's save's `crafts`, which `saveSlot_C::addRecipe` appends to (with its "New craft recipe
added" hint and the crafting book's refresh); the workbench's craft is its only caller. Each recipe the host's save
learns goes to every client (`CraftRecipe`) at that moment, whose own save slot's `addRecipe` takes it, so every player's
crafting book shows it, and `addRecipe` does nothing for a name already known. A joiner's save carries what the host
knew at the join's capture (the host's live save slot, taken through the game's own save path, `crafts` included); the
session's pre-world gate drops a live `CraftRecipe` to a slot before its world-ready, so the host sends the whole list
again at the joiner's world-ready, which covers a recipe learned since the capture and costs nothing for one the save
already carried. The name is read from the list `addRecipe` appended to, as its parameter is a reference its frame does
not hold. A client learns each received recipe quietly: its `addRecipe` runs with `addHint` refused for the span of that call
(a script-gate watch that cancels only while the flag is set), so a joiner with N recipes gets no burst of N hints. One
rule: the "new recipe" hint belongs to the player who crafted, the host's own craft showing it on the host and a client's
reaching that client through the scope. Accepted: a host's cheat-menu write to `crafts` reaches clients at their next join
only, and a recipe that is new to the asker's book but already known to the host's gives the asker no hint. A recipe sent
to a peer whose save is not loaded yet is dropped there and covered by the send at its world-ready; the craft itself is
instantaneous, and its destroys and births reach a joiner through the prop lanes' snapshot.

The craft sound was the game's 2D `craftsound`, played on the machine that ran the craft. A pre-hook on
`GameplayStatics::PlaySound2D` refuses it on every peer when a workbench plays it; the host plays it at the bench instead,
with the game's default attenuation, and sends the bench's place (`EventCue` 142), where every client plays it too, so
every player near the bench hears every craft and no one far off does.

`[V]` (`coop/dev/entity_probe`, `craft`, three peers, build 373): before, slot 1's coalToSmall left its own copy four coal
pieces and the host none, and the host's coal gone. After, slot 1's craft ran on the host, which lost its coal and gained
four pieces, as slot 1 did; the host's save learned coalToSmall and slot 1's took it; the host's own coalToBig then made
one coal of the four on every peer and every save learned it; slot 2, joining between the two crafts, got the host's
learned list at its world-ready and coalToBig live, and found the same two coals. Each craft played its sound once at the
bench on all three peers, the host's 2D play refused each time.

## Buried loot, digging and the metal detector

The underground spawner (`undergroundGarbageSpawner_C::Timer`) buries a random item (a `dirthole_item_C`, ten minutes'
life) near the gamemode's `mainPlayer`, so each machine buried its own loot around its own player. A shovel's dig
(`mainPlayer_C`'s `dig` notify) spawns a `dirthole_C`. Its begin play is the reveal: the buried item within 40 cm gives
up its item, and the buried item goes. A hole has no save. Before, the host's buried coal never reached slot 1, and slot
1's dig revealed its own copy of an item on slot 1 alone `[V]`. Now:

- **Spawner** (`coop/world/dig_sync`). A client's timer is refused. After its own run, the host runs it once for each
  client's body, so loot still turns up around every player. Buried items cross on the build lane (`Kind::Buried`).
  Their copies don't tick (so they never run out their own life), and get their key from the record, because the
  item's own `loadData` doesn't set it. Their life (the record's floats) is not a change the host sends, and pieces
  that share a key (a fresh save's 190 spawner items take one) cross as the first of them alone: before, the host
  sent every one of them twice a second, about 340 KB/s to the clients on an idle fresh save; after, the host's whole
  outflow was about 30 KB/s (the dev perf sweep, `coop/dev/perf_sweep`, mode `idle`, three peers).
- **Dig**. A hole's reveal is refused on a client. A hole the client's own player dug goes to the host (`DigAsk`: place,
  rotation, ground) and is taken away. The host checks it (the sender within 5 m, three a second) and digs the same
  hole, whose reveal runs there and whose item crosses on the prop lanes.
- **Holes**. The host names each of its holes to every client (`DigHole`, and to a joiner when its world is ready), and
  names its going. A client shows a copy. A dirt ball touching a copy is refused, since the host's ball fills the
  host's hole. If a client's player fills a copy by hand, the fill goes to the host, which fills its own hole when that
  player is within 10 m. Otherwise the copy comes back.
- **Detector** (`coop/props/detector_sync`). `comp_metalDetector_C::checkRadius` runs every 0.25 s while the detector is
  on. It traces 5 m along the detector's own forward vector, finds the closest buried item within 25 m of the hit that
  lies ahead of the hit along that vector, and sets the strength (`powr`) and the beep interval (`maxt`). It then shows
  a pulse at the hit and beeps (`detectbeep`). After each of its own checks, the holder sends the hit, normal, strength
  and found flag (`DetectorPulse`). The host plays a client's pulse, if its hit is within 10 m of the client's body, and
  passes it on. The other players show the pulse and beep at the holder's body, with the game's own interval and pitch.

On the rig (`VOTVCOOP_ENTITY_PROBE=dig`, three players) `[V]`:
- The host's buried coal reached both clients.
- Slot 1's dig reached the host: the host dug, revealed the coal, and its hole and coal showed on all three.
- Slot 1's detector found the coal (strength 210), and the host and slot 2 showed its pulses and played the faster beep.

Not checked on the rig: the real shovel montage (the drill's `useShovel` plays no notify there), a fill, or a bury.

## A vending machine

A vending machine (`prop_vending_C`, and the soda machine) keeps its balance and each item's stock in its own fields. A
coin (`pmoney_`) used on it adds to the balance, action 4 buys the item the player looks at, and action 7 drops the
balance back as coins. Each ran on the machine that did it, so every player had a different balance and stock, and a
client's coins and purchases were its own. Now (`coop/props/vending_sync`):

- **Client:** its coin, buy and change go to the host (`VendingAsk`), and its own copy runs none of them. The coin it
  put in leaves its hand at once. A buy or change that its copy says would fail runs locally, only to show the game's
  hint. Its restock timer is refused.
- **Host:** checks each ask (a vending machine, the sender within 4 m, three a second, a coin by its name, the stock
  and balance for a buy) and runs its own machine's verb. The coins and items that verb drops sync through the prop
  lanes. It sends each machine's balance and stock (`VendingState`) when either changes and to a joiner, and a client
  writes them and redraws the item boxes.

`[V]` (`coop/dev/entity_probe`, `vend`, three peers, the machine powered for the drill): slot 1 put in three 5 coins
(the host's balance went 5, 10, 15), bought chips (balance 5, stock 140 to 139) and took its change (one coin). The
chips and the coin dropped on the host and appeared on both clients. Every peer showed the same balance and stock,
including the client that joined after.

## A treasure chest and a bee box

A treasure chest (`prop_treasureChest_C`) takes its key when the key touches it, opens on action 4 once it has it, and
gives 5000 points on action 7 while it holds its gold. A bee box (`prop_beebox_C`) takes bees from a held `bhive`,
fills with honey by its own random rolls each tick while it has bees, and gives a jar of honey for an empty jar when
full. Each ran on the machine that did it, so every player's chest and hive stood apart, and a client's gold gave it no
points, since the host's balance is the shared one. Now (`coop/props/prop_verb_sync`):

- **Client:** its chest's open and gold go to the host (`PropVerbAsk`), and it shows the gold's hint itself. The key's
  touch and the hive's honey rolls are refused. Its own bees and honey run on its copy (the jar or bees leave its hand,
  the honey jar goes to its inventory) and are told to the host.
- **Host:** checks each ask (the prop, the sender within 4 m, three a second, the prop's own state) and opens its chest
  or takes its gold (adding the points to the shared balance), or puts bees in or empties its hive. It sends each one's
  state (`PropVerbState`) when it changes and to a joiner, and a client writes it, redraws and plays the lid's opening.
  A client's honey collection angers the host's hive, which sends its wasp swarm for a minute; the swarm is a world actor
  every peer mirrors, and the collector's own is refused as every client's is.

`[V]` (`coop/dev/entity_probe`, `chive`, three peers, the drill giving the host's chest its key and gold and filling
its hive): slot 1 opened the chest and took its gold, and the host's chest opened and the points went from 5200 to
10200 on the host and slot 1. Slot 1's bees and its honey reached the host's hive, and the host's filled hive showed on
slot 1. The client that joined later found the chest open without its gold and the hive emptied. One wasp swarm stood
on every peer after slot 1's collection.

## A pizza and a food's slice

A pizza (`prop_pizza_C`) flips its box's `open` on action 10 or 11 and plays the lid, and on action 4, while open, feeds
the player and takes a slice off its `health`, redrawing the slices and ending in `pizzaEaten` at none. A kitchen
knife's left use calls `slice` on the food it hits, which spawns what the food cuts into (a raw steak's four patties, a
carrot's piece and seed) and destroys the food. Both ran on the machine that did them: a client's pizza stood open and
eaten on that client alone, and a client's slice destroyed the food for everyone (its destroy crossed) while the pieces
stood on that client alone. Now, on the same lane:

- **Pizza:** a client's lid and bite run on its copy (the bite feeds its own player) and are told to the host, which
  plays the lid or takes the slice on its own copy and names the pizza (its lid and slices) to every player.
- **Slice:** a client's slice of a keyed food is refused on its copy and asked of the host, which runs `slice` on its
  own copy: the pieces are host-born and reach every player, and the food's end is the host's destroy. The watch sits on
  each class that declares its own `slice` (the cooking food, the raw steak, the carrot, the fish, the cheese wedge, both
  cooked potatoes and the blood gib); a class beneath one runs its parent's.

`[V]` (`coop/dev/entity_probe`, `tools`, three peers): slot 1 opened a pizza and ate two slices, and the host and slot 2
read it open with 4 of 6 left; slot 1's knife on a raw steak and a carrot made four patties and the carrot's piece on
the host, which slot 2 also showed.

## A spatula's flip

A spatula's (`prop_spatula_C`) right use, `playerHandUse_RMB`, traces from the player and pushes the body it hits up and
spins it along the player's facing. A client's push moved only its copy of the body; the host's stood still, and the
host's drive put the client's copy back. Now a client's flip of a keyed body is refused on its copy and asked of the
host, which gives its own body the same push (300 cm/s up, a spin about the asking player's facing): the host's drive
carries the body's flight to every player.

`[V]` (`coop/dev/entity_probe`, `tools`, three peers): slot 1 flipped a can; the host took the ask, drove the can's
flight and rested it 15 cm higher, and slot 2 was handed the new place.

## A fishing rod

A fishing rod (`prop_fishingRod_C`) in the hand casts a line on its left use: a `fishingRodString_C` actor flung from
the rod's tip, a float and a hook on a cable. The scroll wheel sets the line's length, and the right use reels it in. With
no line out, the right use loads the bait the player aims at (the bait prop is taken, its figures copied onto the rod) or
gives the loaded bait back as props. While the float and hook are under water, the line's tick rolls for a catch (a prop
born on the hook, kept unsaved for 30 to 60 s, kept for good once the line is reeled in) and for the bait being eaten.
All of it ran on the holder's machine: no other player saw a line, a client's catch and given-back bait stood on that
client alone, and its catches were never the host's. Now (`coop/props/fishing_sync`):

- **The line:** the holder's cast, length and reel-in run on its own machine as the game made them. A client tells the
  host (`FishAsk`), which does them on its mirror of that hand (the line flung from the mirror's tip at the holder's
  start velocity) and tells the others (`FishState`); the host's own are told to everyone. Each peer shows them on its
  mirror of that player's hand. A rod is named by its holder's slot: a hand item is player state, not a world prop.
- **The bait:** a client's right use with no line out is refused on its rod and asked of the host: a load names the
  aimed-at bait prop, which the host takes within reach of the asker's body, and a give-back runs the rod's own right
  use on the host's mirror with the asker's body as its player, so the given-back bait is born on the host and reaches
  everyone. The bait a rod comes into the hand with is the holder's to tell. The host names every rod's bait as it
  changes.
- **The catch:** every line's tick is refused on a client. The host's copy of each line rolls the catches and the eaten
  bait, the rod's `player` set to the holder's body for the roll's distance. A catch is a host-born prop; the host names
  it, and each peer clips its own copy of the line's hook to it as the line's tick does. A catch whose prop goes (its
  lifespan ran out on the host) frees the hook on each peer.
- **A joiner** is told every rod's bait, every line out (cast again from the rod) and every catch on one.

`[V]` (`coop/dev/entity_probe`, `fish`, three peers): slot 1 loaded a bait on the host's word, cast into a lake, shortened
the line twice and reeled in, and the host and slot 2 showed each step; the host's copy of the line caught a prop, which
slot 1's and slot 2's lines hung from, their floats within 5 cm of the host's; a give-back put the bait beside slot 1 on
every peer. The host's own rod, seen by the clients, has no drill of its own `[?]`.

## A flamethrower

A flamethrower (`prop_flamethrower_C`) held with the left button down shows its flame and sound and ticks `fireRay`, a
sphere cast along the flame that ignites what is near its hit. All of it ran on the holder's machine, and a client's
ignites were refused by the fire lane, so others never saw a player's flame and a client's flamethrower lit nothing.
Now (`coop/props/flame_sync`) the holder's start and end go out (`FlameState`; a client's through the host), and every
other peer shows the flame and its sound on its copy of the holder's hand item, a joiner the flames lit now. The host
casts `fireRay` from its copy of a client's flamethrower each tick the flame is on, and its own as the game does; every
other `fireRay` is refused, so the host's fires, which the fire lane carries, are the only ones.

`[V]` (`coop/dev/entity_probe`, `flame`, three peers): slot 1 held a flamethrower's trigger 6 s toward three coals the
host spawned. The host showed slot 1's flame, cast about 350 times from its copy and lit two of the coals, which burned
and went out on all three peers; slot 2 showed the flame and put it out with slot 1's release. A crank flashlight's crank
(`crank`, each step of its held right use) goes out the same way (`CrankCue`), and every other peer cranks its copy of the
holder's hand, whose lamp lights a moment. `[V]` (`groupd`, three peers): slot 1's four cranks showed on both others.

## A fun gun

A fun gun (`prop_funGun_C`, and the pistol, shotgun, minigun and the other guns that are its data-only children) fires
through `fireBulletPrimary`: one or more 100 m line traces from the holder's view, each hit's damage (the struck
actor's `addDamage`, the holder the damager) and push, the struck material's impact sound and particles, a bullet hole,
and the gun's own fire sound and muzzle flash. All of it ran on the shooter's machine. A client's hit on a creature
already went to the host as the hit lane's intent (`coop/player/hit_intent`), but the host's judge knew only melee
weapons from `list_weapons` and refused every shot as "no swinging item". Now:

- **Damage:** the judge takes a fun gun in the shooter's hand as a 100 m reach whose damage is capped at the `damage` of
  the host's copy of that gun (`coop/player/hit_judge`). Its facing, sight and on-target checks stand.
- **The shot** is the shots lane's (`coop/shots`): a gun's fire body is a numbered shot the host judges by the gun's
  row, and a judged shot is cued to its watchers and shown on the shooter's mirror.
- **A fired prop:** a fun gun's own bullet function is a player's spawn verb (`coop/props/prop_spawn_authoring`), so the
  prop a gun fires (the nerf gun's dart, the flare gun's flare, the prop gun's prop) crosses to the host as a player's
  birth with its velocity, and the host flies it. Not a launcher's rocket, sticky bomb or fireball: those are the
  explosion lane's shots, flown by the shooter alone, whose blast the host makes on request. Crossed as a birth, the
  host's live copy of a client's rocket blew up beside the shooter, a second blast for one shot (`[V]` the explosion
  drill's `request_rocket`, three peers: one blast on each after the fix). (`[V]` `propgun`: slot 1's prop gun, loaded with a brick, fired three;
  all three bricks stood on the host as on slot 1.)
- **The fireball gun** is a launcher row of the shots lane (row 8): a client's fireball born in its fire body is a
  judged shot, and its blast a request the host judges against the shot at the fireball's 2500 cm/s, then makes with the
  fireball class's own force, damage and radius and its fire. As for a rocket, the other peers see the blast.
- **The crossbow's bolt** is a shot actor of the shots lane, shown to watchers as an inert copy.

A story save forbids the guns: a held one is dropped with "the g*ns are prohibited!" unless the game is sandbox or
Christmas, or the gamemode's `unlockFunGunsInStory` is set. `[V]` (`coop/dev/entity_probe`, `gun`, three peers, the drill
setting that flag): before, slot 1's pistol shots at a zombie were refused by the host as "no swinging item" and it
stayed at 40 health. After, its shots killed the host's zombie, gone on every peer, and each showed on the host and
slot 2 with its sound, flash and bullet hole. A shotgun (16 pellets a shot) left 32 bullet holes and impact particles on
the host for two shots, and its 17 hits on props in 3 s ran with no full-queue refusal. Slot 1's nerf darts (7000 cm/s)
and flares (7500 cm/s) reached the host as player births, which flew them, and the flares burned there. Slot 1's
crossbow sent 12 bolts, each flown on the host and slot 2, and one that struck a zombie 3.5 m away was judged on the
host (51 damage) and killed it. Slot 1's fireball gun had both its shots and both blasts accepted by the host, whose
blasts killed the zombie.

## Wires and their circuits

A wire (`wire_C`, an actor_save keyed actor) is drawn with the wire tool between two props, a building piece or another
wire's end, and its circuit is a pulse a frame: a battery, a button, a sensor or a spark calls the wire's `pass`, which
calls `wirePass` on the part at its far end and `pass` on the wire it feeds. A wire existed only on the machine that drew
it, and every machine ran its own circuits. Now (`coop/props/wire_sync`) the host makes every wire: a client's drawing
is an ask (`WireAsk`) the host makes on its own copies, and the host's own and every asked wire go to all as `WireBorn`
with the save key it gives the wire (the game's `GetKey` hands one back without keeping it). A cut is an ask too
(`WireCut`). A joiner is told every wire made and cut this session. Only the host's circuits run: a client refuses
every wire's `pass` and every part's `wirePass`, and its spark (one, or held) and its wire button presses go to the host
(`WirePulse`). The host sends the parts its circuits turn on and off (`WirePower`), and a client shows a bulb, pixel,
polarized pane, buzzer, laser, laser sensor, teleport beam, piston or motor by running its `wirePass` while it is on
(a piston slides its head and a motor turns its part on each copy), and a jet's or turbine's flame and sound. A
beam's `tp` runs on the host alone (a client's copy moves nothing), and the host's beam moving another player's body is
that player's teleport, ordered to its machine (`teleportWObackrooms` on a puppet, from a beam, becomes a
`TeleportClient` order, one a second). A wire gun's shots (`arirGun_shoot_C`, `tentacleBallShot_C`, `kavotiaShot_C`)
are host spawns that cross as world-actor mirrors (the gun is a source row of the EX spawn catch). Still the host's
alone: a magnet's pull and a gripper's grab move only the host's copies, whose props the prop lane carries. A wire
saved before this build may have no key a client shares, so a client's spark or cut of one does nothing.

`[V]` (`coop/dev/entity_probe`, `wire`, three peers): the host laid a battery, a button and two bulbs and drew a wire
from the battery to the second bulb, which lit on all three. Slot 1 drew a wire from the button to the first bulb (its
copy took the host's key), pressed the button twice (the host ran each press, and the first bulb lit on slot 1 and
slot 2) and cut the host's wire, which went from all three and put the second bulb out. Slot 2, joining after both
wires, found the first in its save and was sent the second.

`[V]` (`coop/dev/entity_probe`, `parts`, three peers): the host wired a battery to a piston, a motor and a wire gun;
the piston's head slid out and the motor's part turned on slot 1, and the gun's shots (some eighteen alive at a time)
showed on both clients, a late joiner included, and wound down with the host's. Slot 1 sent onto a powered beam was
ordered to the far beam's place and stood there; the host's own trip through the same beam (the game's own teleport)
landed beside it.

`[V]` (`coop/dev/entity_probe`, `spark`, host and slot 1): slot 1's spark aimed at a lone bulb, its RMB held 8 s: the host
ran it once a second and the bulb showed on, on the host and slot 1, the whole hold, and went out on both at the release.
A single LMB pass lit the host's bulb for one frame, which no power sweep names, so slot 1 did not see it.

A part is on for the clients while the host's circuit passed it within 300 ms or within its last four frames: a steady
circuit's passes came 110-220 ms apart on the rig (the 150 ms it had first blinked a jet's flame and a laser's beam off and
on for a client, 9 samples in 100). `[V]` (`coop/dev/entity_probe`, `boom`, host and slot 1): a battery's jet and laser
showed on, on slot 1, in all 99 half-second samples after they lit; a lit hydrogen balloon's burst, an explosive vehicle's
blast on impact and a wire dynamite's blast were three explosions on the host and three on slot 1.

`[V]` (`coop/dev/entity_probe`, `circuit`, host and slot 1): a host battery fed each of the seventeen logic parts, each
lighting a bulb of its own, and six display parts; slot 1 showed the same parts on as the host at every sample for a minute
(the flipflop's, both gates', the route's, the sequence's and the laser receiver's bulbs, and the pixel, both polarized
panes, the buzzer and the laser sensor). The parts dark on both stay dark under a steady battery with nothing set (a not,
a switch, a reader with no disc). Not seen: the laser itself, which did not stand where it was laid.

## Welds, struts and glue

Each of these ties two props, and each was made on the machine of the player who made it, so the props stood tied
there alone. Now (`coop/props/joint_sync`) they are the host's:

- **A weld:** `weld_C.weld` (the welder's release, and the toolgun's weld tools) attaches prop A to prop B. A client's
  weld is an ask (`WeldAsk`, both props and where the weld sits on each) that the host welds on its own copies; the
  host's own and every asked weld go to all as `WeldBorn` with the save key, every peer welds its copies (the asker
  its own weld actor), and a joiner is sent every weld made this session.
- **A strut:** the strut maker's release spawns a `prop_gst_C` between two ends and ties its two constraints
  (`attach`). A client's release is an ask (`GstAsk`, the ghost's place, turn and scale and both ends) that the host
  makes; the strut crosses as the host's prop, and its ends go to all (`GstTie`), a joiner every strut, so each copy
  is tied as the host's. A client's own `attach` is refused.
- **Glue:** a glue bottle's tick leaves a `gluePoint_C` where its nozzle touches, and two that meet tie their props. A
  client refuses the tick of every copy but the bottle in its own player's hand, which glues as the game does: a point
  it leaves on a prop is taken away there and asked of the host (`GlueAsk`: the prop and the point's place in its frame),
  which makes it on its copy when the sender's body is within 4 m, two a second at most. Every point the host makes on a
  prop goes to all (`GlueBorn`), a joiner every one. A point on the level stays its maker's alone.

`[V]` (`coop/dev/entity_probe`, `joint`, three peers): slot 1 welded one pair of props, the host welded another and
made a strut between a third. Both welds held on all three (slot 1's weld its own weld actor, keyed as the host's),
the strut was tied on both clients, and slot 2, joining after, was sent both welds and the strut's tie. Each client
refused its copies' glue bottle ticks; the host's one glue point landed on the level, so a point on a prop and a
client's strut maker were not run.

`[V]` (`coop/dev/entity_probe`, `glue`, three peers): slot 1, a glue bottle in its hand, pressed its nozzle to a crate;
each point its bottle left was asked of the host, which made it on its copy, and the host and slot 1 each held 16 points
on that crate at the end, slot 2 (joining after) made the host's. Asks closer than half a second apart were refused, as
the pacing holds them. Not run: the host's own bottle on a prop (its nozzle in the test met nothing).

`[V]` (`coop/dev/entity_probe`, `strut`, three peers): slot 1, a strut maker in its hand, aimed at one crate, pressed RMB,
aimed at a second and let go; its ask reached the host, which made the strut between the two, and slot 1 tied its copy as
the host's; slot 2, joining after, was sent the strut.

## What a wasp nest, the wend skull and a bomb bottle mint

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

## The arir gun and the arir crate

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

## An arir lamp, a rune, a dodecahedron and a mature puffball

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

## An obelisk, a vaccine, a sky piece, a water toy, a sauce and a fossil crystal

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

## A duck, a llama, a dream plush and a motion light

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

## An argm, a radiant argem, an unwise arir and a fillable pot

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

