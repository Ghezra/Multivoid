# Kitchen and media

## Purpose

The microwave, the mini oven and the grill, the placed radios and TVs with the ATV's radio, the GPU mining rig and the
fire extinguisher's foam, and the 3D printer and what it prints: who owns each one's state and how a peer's press or pick reaches the others.
The other keyed devices around the base are in [devices.md](devices.md).

## How it works

### The kitchen's machines

A microwave's and a mini oven's presses run on the presser's copy, so each peer polls them for its player's change and
sends it (`KitchenState`); the others apply it through the machine's start or repaint, so the host's machine heats the
food it authors. Each peer's timer ends its own microwave's run, so what crosses is its start, its door and a stop before
its timer's end, through the game's own `forceOpenDoor`, `openDoor` and `closeDoor`. A joiner gets every machine
off its defaults, since an oven's controls are in no save `[V]` (`harness/autotest/autotest_cook_state.cpp`: each
control from each peer, a food heated in a microwave a client started, a shrimp's progress and its one cooked food, a
rejoin; machines powered by a write and pressed by reflection). A grill burns coals in its tick on every peer, so the
host's count stands: a client sends only its player's coal, light, off press or lid, and each host message sets the client's burn, so
its copy never runs out first; the drill runs each from each peer, a food heating on it, three coals burnt on the host's
count, the lid's own press and its return from each peer, and a lit grill for a rejoin, the verbs by reflection.

### The butter churn

The butter churn (`prop_butterchurn_C`) takes a held milk carton poured on it (its `playerUsedOn`: the carton destroyed,
`milkPercent` 100), is cranked by its action 4 (`speed` raised, its tick on), turns the milk to butter in its own tick
(`hasButter`), and its action 7 puts the butter in the taker's inventory. Each peer ran that alone, so a client's churn
made butter on its machine only and two players could each take one. It is the host's (`coop/props/butter_churn_sync`):
a client's crank and take are refused at the script-body gate and asked of the host (`ButterChurnAsk`), and its pour
runs on its copy, where the carton is in its hand, and is asked too. The host judges the sender's reach (6 m), cranks
its own churn, pours, or clears the butter and grants the take to that one asker, whose copy then runs its own action 7
into its own inventory. Each change goes to every client (`ButterChurnState`), which writes the host's milk and butter
and replays a crank through its copy's own action 4, so its crank turns and its sound plays; a joiner gets every churn at
its ready edge `[V]` (`coop/dev/entity_probe`, `VOTVCOOP_ENTITY_PROBE=churn`, three peers: slot 1's ten cranks made
the host's butter, its copy and a slot that joined after showed it, and slot 1's take was granted to it alone, the
butter pocketed and every peer's churn empty after). A pour is not run on the rig: it wants a carton in a hand.

### Radios and TVs

A placed radio or TV (`coop/world/media_device_sync`) plays through each peer's own media player and picks its own next track, so the
host's state stands: a client's copy is moved to its track, time and play state, and a client with the radio's interface
open sends what its player changed. A track crosses as a hash of its catalog link and opens only from the peer's own
catalog `[V]` (`harness/autotest/autotest_radio_state.cpp`: a pick, stop, play and mode from a client, a pick from the
host and a rejoin, with silent test tracks, the rule written on and the pick by the radio's own function). A TV also
carries its channel, volume, brightness and squeeze; its openLink needs its power as well as the rule, so a track waits
for its cord `[V]` (`harness/autotest/autotest_tv_state.cpp`: the same from each peer with a channel and the picture, with
a silent audio-only `.mp4`, powered by a write, so no picture was decoded). The ATV's radio is one of them, a child actor
of the ATV named by the ATV's key (`atv:<key>`) `[?]` (a pick from each peer through the radio's own interface was read
off its media player on both, and on the code before it each pick stayed on its own peer, by the ATV host drill that
the rework of the ATV's host lane retired).

### The GPU mining rig

A mining rig (`prop_miner_C`) counts its slots, GPUs and coolers in its own fields: a held scrap metal, GPU or cooler used
on it runs its `upgrade`, which counts one more and repaints it, and the item goes. Its tick mines points while it is
powered and cools its heat, and its claim (action 4) pays the points into the balance. Each ran on the one machine, so a
rig one player filled stood empty for the other, and each copy mined its own points (VOTV-MP/Multivoid issue 43). The
rig is the host's: a client refuses its tick and its fire (`fireDamage`, which spawns its debris and loose GPUs, so
the host's burning rig is the one that throws them), and its use of an item and its claim are refused and asked of the host
(`MinerIntent`), which judges the reach (6 m) and pace and runs its own rig's `upgrade` or claim, the rig's hints going
to the asker. A granted use spends the item in the asker's hand. The host sends each rig's counts, points and heat when
they change, the points at most once a second, and to a joiner at its ready edge (`MinerState`); a client writes them and
repaints through the rig's own `upd` (`coop/props/miner_sync`) `[V]` (`coop/dev/miner_probe`, `VOTVCOOP_MINER_PROBE=1`:
before, the host's rig held 2 GPUs, 2 slots and a cooler and the client's copy none, and a client's added slot stayed on
the client; after, the client's copy took the host's counts in the same second, a client's scrap metal added a slot on
the host and on both copies, and its claim ran on the host, the host's hint shown on the client). The probe's use names
the item without one in the hand, so the spend of a real held item, and a powered rig's points, are not measured `[?]`.

### The fire extinguisher's foam

A fire extinguisher (`prop_fireExt_C`) sprays from a player's hand: its `fire`, the hand's LMB press and release, turns
its spray effect and sound on, and its tick aims the spray along that machine's camera, drains its charge and casts the
game's `extinguishRay`, which puts out what it touches. Hit hard or burnt in the world, its `shoot` sends it thrusting
with its own foam and rays until the charge is gone. Each ran on the one machine, so the other players saw no foam
(Ghezra/Multivoid issue 31). The foam is the host's: a player's spray is that player's to start and stop, and goes to
the host (`FireExtIntent`), which checks the sender's hand holds an extinguisher, shows the spray on its mirror of that
hand, casts the extinguishing ray along the sender's aim each frame while it runs, and tells every peer
(`FireExtState`), each showing it on its mirror of that hand. A client's own ray and its `shoot` are refused, so a fire
goes out, and an extinguisher thrusts, only on the host; the host sends each world extinguisher's thrust and charge when
they change and to a joiner, and a client's copy shows the thrust's foam and sound (`coop/props/fireext_sync`) `[V]`
(`coop/dev/foam_probe`, `VOTVCOOP_FOAM_PROBE=1`: a client's spray showed on the host's mirror within a second and the
host cast 364 rays along its aim; the host's spray showed on the client's mirror; a world extinguisher the host set
thrusting thrusted on the client's copy, its charge following the host's). A fire put out by a client's spray is not
measured `[?]`. The charge of an extinguisher in a client's hand is the host's count (Ghezra/Multivoid issue 34): the
spray's start and end carry the hand's charge, the host drains its own count at the game's rate (1/60 a second) while it
runs, never above the hand's word, and sends it twice a second and at the end; the sprayer's hand and every mirror of it
take it, so its drop carries the host's count `[V]` (`coop/dev/item_trip_probe`, `VOTVCOOP_ITEM_TRIP_ITEM=ext`: six
seconds' spray from 1.000 read 0.900 in the hand, on the host and on both copies after the drop, either player spraying).

### The 3D printer

The printer (`3dPrinterAnim_C`, a prop) reads a model from the player's own disc: the folder
`<asset folder>\meshes\printer\<name>`, its `<name>.obj` and what sits beside it, where the asset folder is the
gamemode's `assetFolder` or `%LOCALAPPDATA%\VotV\Assets`. At its print's end it spawns a `printedObject_C`, gives it the
model's folder name and hands it the mesh it loaded; the object's save record keeps the name, and its `load` reads the
model from that player's disc again, destroying the object with a hint when the file is missing. `printedObject_C` is
no `prop_C`, so no prop lane carried it: a print stood on its printer's machine alone, and a client saw it only after a
save brought it, never moving with the host's after that (VOTV-MP/Multivoid#49).

A print is the host's, and runs only when every connected player holds the same model (`coop/props/printer_sync`). A
model is named by a hash of its whole folder, each file's path inside it and its bytes (`coop/props/printer_models`).
A client's `print` is refused on its copy of the printer and asked of the host (`PrintAsk`), which judges the reach
(8 m), selects the model on its own printer and checks it; the host's own `print` is held for the same check while a
client is connected. The host asks every connected client for its hash (`PrintCheck`, `PrintCheckReply`) and waits up
to 5 s; it prints when every hash equals its own, and otherwise refuses: a chat line on the host, the asker and each
player lacking the model names who lacks it or holds another copy, and which (`PrintNotice`).

The host gives each printed object a keyless prop element, as the trash clump has, and mints its save key with the
object's own `GetKey`. The element lets the held-prop stream carry it while a player holds it, which needs nothing else
of a prop. The host sends the object (`PrintedState`): its element id, key, model and the model's hash, light and bites,
and where it rests, at its print, when its light or bites change, once it comes to rest moved (over 2 cm or 3
degrees), every one to a joiner, and its end. Between rests each peer's own physics carries it, as a thrown prop. A
client spawns it, or adopts the copy its save loaded by key, and builds it from its own file when its hash matches
the host's. A client without that copy keeps a placeholder, hidden, with no collision and no physics, so the object's
identity stays and nothing of another model stands in its place; it tells the host (`PrintedIntent`), which puts the
chat line on the host and that player once per model. The game's own `load` of a save-loaded printed object is refused
on a client without the model, which would otherwise destroy it. A client's light toggle is asked of the host; its bite
is its own player's food and is told to the host, which counts the bites and ends the object at the last.

The printer's run, the head tracing each layer, is its own tick, so no stream carries it: the host sends when a print
began and when it ended (`PrinterState`), and a client's copy of the printer runs the game's own `selectMesh` and
`print` from its player's file between the two. A copy whose run reaches its end spawns an object of its own; its
`loadFromPrinter`, called by the printer, is refused and the object destroyed at the next tick, as the host's arrives
as a printed object. A copy still running at the host's end is stopped as the run's own end stops it. A joiner gets
each printer printing.

`[V]` on the rig, three peers (`coop/dev/kprint_probe`): a client's print went through the host's check and printed on
the host; both clients built the object from their file at its element id; a lift on the host moved both clients'
copies to the host's rest, and its light reached both; a client joining after the print adopted its save-loaded copy
by key. With one client reading as lacking the model (`VOTVCOOP_PRINTER_MODEL_FAKE=missing`, the rig's copies sharing one
asset folder): joined before the print, the host refused it and the chat line stood on all three; joined after, the
game's load of its save-loaded copy was refused, the copy was adopted as a placeholder and the line stood on the host and
that client. A print left to its own length (45 s for a 20 cm cube): the asker's copy of the printer ran it, its height
within a step of the host's; at its end its own object was destroyed and the host's came, one object on each peer. A
client's own E-menu on the printed object (`VOTVCOOP_KPRINT_USE=1`, three peers): its light toggle turned off the light
the host had turned on, on all three; its bite of a one-bite print ended the object on the host at once, and neither
client showed it after. The desktop printer (`3dPrinter_desktop_C`, `VOTVCOOP_KPRINT_CLASS`) did the same: slot 1's
print, light toggle and bite on three peers. Not measured: a player's own hold and throw of a printed object, a copy with another hash
(`differs`), and a joiner arriving mid-print.

### A held item used on a world prop that turns it into another

A baking tray used with cookie dough in the hand becomes a tray of raw cookies (the library's `replaceProp`), a bread mold
used with a dough ball becomes a filled mold, and a meatball used with fries makes a streamer bait beside it (each the
game's `playerUsedOn`). A client's result was born on that client alone, since no player spawn verb authored it, while the
tray's and the mold's end crossed: everyone else lost the item. Now a client's use is cancelled and asked of the host as a
prop_act family (`UsedOn`, `coop/props/prop_act_usedon`): the host checks the hand holds the right item and grants; the
client's replay destroys its own held item, as the game's verb does, and commits; the host spends the hold and makes the
result on its copy (the library's replace for the tray, the gamemode's own spawn by row name for the mold and the meatball),
so the result and the old prop's end reach every player.

Two held items act the same way on what the player looks at. Flour's left click on a water bucket of 30 or more lowers the
water to 5 and makes a dough ball above it; a client's made the dough ball on that client alone while the host put the
bucket's water back. A scuba tank's left click on a scuba mask with no tank puts the tank's fuel in the mask; a client's
filled its own copy alone. Both now go through the same family: the host checks the bucket's water or that the mask has no
tank, writes the bucket (`bucket_sync` tells every player) and spawns the dough ball, or writes the mask's fuel, which
`prop_verb_sync`'s sweep names to every player with the mask's own `init`.

A torch used on a torch holder, and a camcorder on its tripod, are mounted the same way: the holder's `putTorch` and the
tripod's `putCamOn` copy the held item's record onto a new one attached to them. A client's stood on that client alone, so
for everyone else the torch or the camcorder was gone. Now the host runs them on its mirror of the asker's hand, which
carries the item's record (a new item of the class when the mirror is already gone), and the mounted item reaches every
player. A holder's take (action 7) is the reverse: the mounted torch's record into the taker's hands. A client's copy never
knew the host's torch, so its take showed "No torch"; and every client's copy of a holder made a torch of its own in its
begin play beside the host's. Now a client's copy makes none (its `spawnTorch` cleared before the body), and a client's
take is asked of the host naming the mounted torch (`prop_act` family 14, `coop/props/prop_act_torch`): once granted, its
copy of the holder runs its own take on that torch, which goes into the taker's hands, and at the commit the host empties
its holder and ends the torch for everyone. `[V]` (`coop/dev/entity_probe`, `groupf`, three peers): at a map holder, slot
1's copy held one torch, not two; its take was granted, the torch left the holder on the host and both clients, and slot 1
held it. A tripod's turns (its `ActionName` rotations and its wheel while used) step its angles and run `setAngle`; a client's
are told to the host (`PropVerbAsk` op 21, the three angles packed in its spare bytes), which turns its own, and its sweep
names the angles to every player, the camcorder on it turning with the host's.

`[V]` (`coop/dev/entity_probe`, `usedon`, three peers): slot 1's cookie dough, dough ball and fries on the host's tray, mold
and meatball made a cookie tray, a filled mold and a streamer bait on the host; slot 1 showed the same three, the originals
gone, and slot 2 was sent the cookie tray. Slot 1's flour on the host's bucket of 40 left 5 and a dough ball on the host and
slot 1, slot 2 sent the dough ball; slot 1's tank on the mask the host had emptied gave the mask its fuel on the host, slot 1
and slot 2. Slot 1's torch in the host's holder and camcorder on its tripod stood mounted on all three, and its turn of the
tripod to 20, 0, 30 reached the host and slot 2.

### A prop's own action 4, run by the host

A bandage bag's action 4 opens it (its opened bag in its place, a bandage beside it), a scuba mask's takes its tank off (the
tank beside it with its fuel, the mask empty), a toilet roll's tears a sheet off (at none, its empty roll in its place) and a
brick stack's takes a brick into the player's hands (the stack ends at none). On a client each made its props there alone
and moved its own copy's count, so a stack or a mask could give the same brick or tank twice. Now a client's action 4 on a
shared one is cancelled and asked of the host (`HostAction`, `coop/props/prop_act_hostact`, applied at the grant): the host
runs the prop's own action 4 with the asker's body as its player, or counts a brick off the stack and spawns it at the
stack's socket (the host cannot put an item in a client's hands, so the asker picks the brick up). The mask's fuel, the
roll's sheets and the stack's bricks go out on `prop_verb_sync`'s sweep. A poo striking a toilet roll is the host's strike
alone: a client's copy is refused it, and the host's explosion and both ends reach every player.

`[V]` (`coop/dev/entity_probe`, `hostact`, three peers): slot 1's action 4 opened the host's bandage bag, took the tank of 50
off the mask, tore two sheets off the roll (24 to 22) and took two bricks off the stack (48 to 46), the same on the host and
slot 1; slot 2 had the host's tank and counts.

### A leftover after eating

An eaten banana leaves its husk (a slip hazard) and an eaten food box its empty box, from the food's own `eaten`, which runs
on the eater's machine: a client's stood on that client alone. A client's `eaten` of either is now refused there and asked
of the host (`PropVerbAsk` op 22), which spawns the leftover where the world food stands, ahead of the eat's commit on the
one lane, or at the eater for a food eaten from the hand; the host's own eats leave theirs as before. `[V]`
(`coop/dev/entity_probe`, `leftover`, three peers): slot 1's world banana and food box and a banana from its hand left two
husks and an empty box on the host and slot 1.

### A compost bucket

A compost bucket (an open container) eats the foods put in it on each tick of its own (`freezed`, by their volume) and
builds a level from 0 to 5, and scrap paper used on it at 5 empties it and gives fertilizer. Each copy ate its own foods and
built its own level, and a client's harvest emptied its copy alone, so the host's stayed full and the fertilizer could be
taken again. Now its `freezed` runs on the host alone (the eaten foods' ends cross), `prop_verb_sync`'s sweep names its level
to every player (each copy's own `upd` shows it), and a client's harvest joins the used-on family: the host empties its
bucket and spawns the fertilizer at the asker. `[V]` (`coop/dev/entity_probe`, `compost`, three peers): the host's bucket at
level 5 showed 5 on slot 1; slot 1's scrap paper took it to 0 on both, and the fertilizer stood by slot 1 on all three.

### A varg plush and a Tio

A varg plush, lit, plays its song and at the song's end names itself coal (its look follows its name); water names it a
varg again. Each copy changed its own, and the host's change was never shown. Now a client refuses both, and
`prop_verb_sync`'s sweep names coal or not to every player, whose copy takes the name and its look. A Tio (`prop_shitlog_C`)
counts its hits and past 50 gives a gift, six a day. A client's own hit counted on its copy and gave its gift there alone;
now the client plays its knock and asks the host, whose copy counts the hit and gives the gift, which crosses as a host
birth. `[V]` (`coop/dev/entity_probe`, `groupc`, three peers): the host's varg turned coal and back on slot 1, and the
second client, joining after, took its last state; slot 1's 51 hits counted on the host alone, whose gift reached slot 1.

A copper wire's uses (`uses`, which the host's crafts spend) were the host's alone, so a client looking at it read its old
count; the sweep now names them. A cig pack's last cig leaves its empty pack (the `cigop` row) where the pack was, which a
client's pack left on that client alone; it now goes to the host as a torn sheet does. `[V]` (`groupe`, three peers): the
host's wire at 2 uses read 2 on slot 1; slot 1's last cig left one empty pack, made by the host and seen by the second
client.

A baguette (`prop_cookingFood_french_C`) eaten while seated with a cigarette lit turns the nearest other baguette into a
Monique plush (`prop_moniquePlush_C`): its `eaten` spawns the plush where that baguette stood and destroys it. On a client
the destroy crossed and the plush stood on that client alone; the plush now goes to the host as a torn sheet does. A
balloon pack's left use on a nail (`prop_balloonPack_C`) spawns a balloon tied to it (`setNail`, which writes `nailKey`):
a client's tied balloon goes to the host the same way, its record carrying the key, and on every peer a balloon with a key
and no nail is tied to the nail of that key by its own `setNail` (`coop/props/prop_verb_sync`; a client's copy of the
host's nail is not in its gamemode's key map, where the game's own `processKeys` looks). `[V]` (`groupg`, three peers): the
host's and slot 1's balloons stood tied to the host's nail on all three peers; slot 1's eaten baguette left one plush, made
by the host and seen by the second client, and the other baguette gone.

## Wire messages

| Message | Direction | Carries |
|---|---|---|
| `KitchenState` | the presser to all; the host's burn of a grill's coals | a microwave's or a mini oven's setting and whether it runs; a grill's coals, fire, lid and burn |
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
| a microwave's, a mini oven's and a grill's controls | `coop/interactables/kitchen_sync`, `ue_wrap/devices/kitchen` |
| the butter churn | `coop/props/butter_churn_sync`; `coop/dev/entity_probe` (`churn`) |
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
