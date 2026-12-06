# The bay window and whiteboards

The base's bay window keeps its grime as a picture. The dabs that clean it and the dirt splotches that soil it reach
every peer as they land, as a few bytes each, and the host's picture goes out only for what those cannot carry. A whiteboard's drawing is a picture too, the object-content
lane's ([Whiteboards](#whiteboards), below). The other windows' single dirt value is on [devices.md](devices.md).

## What the game does

The bay window (`d_window_C`, one in the world, with no save key) draws its grime into a 1645x512 render target. Its
begin play sets a looping 120 s timer on `dirtify`, which runs `dirty`: a splotch of `mat_cleanbrush_glassdirt` at a
random place, size and angle, refused while a stroke session is open or a signal plays. A sponge or mop that touches
the glass (`cleanPhys`, through a thrown sponge's `cleanball_C` too) or a `cleanAtPoint` draws a dab of the sponge's
brush: it stores the dab's corner in `A`, opens the window's canvas session through its `Canvas` event (`cv`; the
session closes itself 0.25 s after the last dab) and draws with `UCanvas::K2_DrawMaterial`. `getCode` encodes the
target (format 2, quality 90; about 260 KB); the gamemode saves it as the save slot's `windowShitBytes`, and its load
hands it to `setCode`. Each peer's timer drew its own random splotches, so every peer had its own grime to clean.

## How it works

The dabs (`coop/interactables/window_stroke_sync`): a stroke reaches `cleanPhys` through a script call no hook here
carries arguments for, so the dab is observed at its native draw instead: a `K2_DrawMaterial` whose calling frame is
the window with its session open, which the splotch cannot be, since it refuses to run then. The stroking peer sends
the dab's pixel, its edge and the brush's opacity and colour (`WindowStroke`); every other peer draws the same dab
through the window's own `Canvas` event with a brush material the mod owns, and the host relays a client's dab. A dab
with no sponge in its player's hand (a thrown sponge's) is not sent; on the host its place goes to the grime lane.

The splotches (the same lane): a client's `dirtify` is refused, so only the host's timer draws them. A splotch is one
draw of the window's own material `mat_cleanbrush_glassdirt`, square (10 to 200 px), at a random place and rotation,
and nothing else about it is random. A native pre-hook on the same `K2_DrawMaterial` reads the draw's own parameters
when the window's `dirty` issues it, and the host sends its place, size and rotation (`WindowSplotch`, 16 bytes); every
client draws the same splotch through the window's `Canvas` session, in order with the dabs it replays.

The picture (`coop/interactables/window_dirt_sync`): a joiner gets the host's whole picture, its own `getCode`, at its
connect (`WindowImage`, in parts). After that the picture goes out only for a dab no message carried. Such a dab marks
its square on the host; once they stop for 1.5 s (at most once a second), the host sends the 128 px tiles those squares
touch (`WindowTile`): each tile is copied out of the window's target into one of the tile's own size and encoded as
`getCode` encodes the whole (`TextureRenderTarget2DToBytes`, JPEG, quality 90). When the tiles are more than half the
window, the whole picture goes instead. A client draws a picture or a tile over its part of the target inside the
window's own `Canvas` session, as a dab is drawn, in arrival order, once its own player's dabs have stopped for 0.6 s
and no session is open.

Never `setDraw`, `endDraw`, `setCode` or `dirty` from outside: the session belongs to the window, and an outside
`endDraw` (`setCode` runs one of its own) deletes the world canvas the game's own next dab draws into
(`ue_wrap/devices/window_canvas`).

## Who owns what

| State | Owner | How it crosses |
|---|---|---|
| a dab | the peer whose sponge drew it | `WindowStroke`, the host relaying a client's |
| a splotch | the host | `WindowSplotch`: its place, size and rotation |
| a dab no message carries | the host's window | `WindowTile`: the tiles it touched |
| the window's picture | the host | `WindowImage` to a joiner, or when most of it changed at once |

## Wire messages

| Kind | Direction | Carries |
|---|---|---|
| `WindowStroke` | any peer to the host, the host to all | a dab: its corner, its edge, the brush's opacity and colour |
| `WindowSplotch` (367) | the host to all | a splotch: its top-left pixel, its edge and its rotation |
| `WindowTile` (368) | the host to all (chunked) | one 128 px tile of the picture: `[u16 x][u16 y][u16 w][u16 h][JPEG]` |
| `WindowImage` | the host to all, or to a joiner (chunked) | the window's whole picture, in parts of 50 KB |

## Late join

A joiner's save carries the window as the host last saved it; the host's connect replay sends the picture as it is.

## Measured

`[V]` (`coop/dev/entity_probe`, `VOTVCOOP_ENTITY_PROBE=grime`, three peers on build 361): the host's six splotches
went out as one picture (259 KB) at once; slot 1's own `dirtify` and every later timer call on both clients were
refused; slot 1 drew the host's picture within 2 s, and slot 2, joining later, drew the picture at its connect. A
client's target does not hash as the host's sent bytes (its `getCode` encodes the drawn picture again), but slot 1 and
slot 2 read the same bytes once they had drawn the same picture. Five `cleanAtPoint` dabs of a sponge no one held, which
the stroke lane cannot send, went out in the host's picture 1.5 s after the last, and slot 1 drew it a second later.
The three peers' pictures, written to files at the end, show the same grime. Each send cost the host's tick 7 to 12 ms (the
target's read back).

`[V]` (the same probe, three peers on build 371, splotches and tiles): the host's six splotches went out as six
`WindowSplotch` messages and slot 1 drew each at the host's place, size and rotation, with no picture sent; a later
splotch of the host's timer reached slot 2 the same way. The five `cleanAtPoint` dabs of the unheld sponge went out as
6 tiles, 29 KB in all (4 to 5 KB each), where the whole picture is 259 KB, and slot 1 drew them. Every peer's final
picture, decoded and compared pixel by pixel with the host's, differed by 0.5 on average and 11 at most on a 0 to 255
scale (none by more than 24): JPEG's own noise between two copies.

## Known limits

A thrown sponge's dab on a client's window stays on that client: no message carries it to the host. A client's own dabs
drawn within 0.6 s before a picture or tile arrives are redrawn by it once the host has them. A joiner's picture costs
it about 260 KB; a tile about 5 KB; a splotch 16 bytes. A client's splotch and a dab it replays land in the host's order,
but a dab of its own drawn meanwhile may land on the other side of a splotch from where the host drew it.

## Code map

| Concept | Files |
|---|---|
| the dabs and the splotches | `coop/interactables/window_stroke_sync` |
| the picture and its tiles | `coop/interactables/window_dirt_sync` |
| the window's canvas, its picture | `ue_wrap/devices/window_canvas` |
| the drill | `coop/dev/entity_probe` (`grime`) |

## Whiteboards

A whiteboard's picture is the same on every peer and the host judges it: upstream's object-content lane carries it, one
writer holding a board at a time (`coop/object_content/kinds/whiteboard*`, the lane in `coop/object_content/`; the board's
reads and writes in `ue_wrap/actors/whiteboard`). Its mechanism and measures are in those files' headers and
[code-map.md](code-map.md); the content drill (`coop/dev/content_proof*`) proves it.

## The battery charger

The battery charger holds four rechargeable batteries as charges (`b1`..`b4`, -1 empty) and raises them in its own
tick while powered. Its slots are the host's (`coop/interactables/battery_charger_sync`): the host sends a charger's
row when a slot fills or empties, its battery count or power changes, every 2 s while a charge moves, and to a joiner,
and a client writes it and refuses its own tick. A client's put runs on its copy, as the game's does, and is told with
the battery's charge; one the host refuses comes back as a battery beside the sender. A client's take is cancelled and
asked, and the host's answer puts the battery into its inventory at the host's charge. `[V]` (`coop/dev/entity_probe`,
`VOTVCOOP_ENTITY_PROBE=charge`, three peers): slot 1's take of a slot at 20 ran on the host and the battery reached
slot 1 at 20, the slot empty on all three.

The car battery charger charges an ATV battery while its cord is in and both clips sit on it the right way round. Its
clips and every loose ATV battery's charge are the host's (`coop/interactables/car_charger_sync`): the host sends a
charger's clips when they change and a battery's charge when it moves (every 2 s, or at once past 5 points), and a
client writes them and refuses its charger's tick, so the charge and the spark are the host's. A client's clip move is
seen against the host's last row and asked; the host sets it and each battery's pins from its clips. `[V]` (the same
probe): slot 1's clips, red on red and blue on blue, reached the host and both clients, and the battery charged on the
host at a sixtieth of a point a second, from 10 to 11, with both clients following.

## The woodchipper and the portable generator

The two machines a gas can fuels and a button starts are the host's, each a small lane of its own:
[fuel-machines.md](fuel-machines.md).

## The signal servers

A base runs dozens of signal boxes, and the game breaks them on its own timer and on world events: lightning, damage,
triggers, the desk's virus. Three verbs write a box's state -- its break, the virus's typed break and its fix -- and
the script-body gate watches all three by name. A client refuses every one of them through its whole connected
session, since each break is a world event the host's own game makes, and its player's own repair -- the fix the
gamemode's repair widget calls when the minigame succeeds -- goes to the host as an intent, which the host runs on its
box when it is broken and within the player's reach, answering a refusal with its state to that player alone. The
widget's points are the shared balance's, so a client's own credit from the widget is refused and the intent carries
what the reward reads (the lol mode and the solve time): the host pays the repair (15, or 50 in lol mode, nothing for
a box broken by damage) and a record under its own best time (30, or 100) in the same step as the fix, and a repair it
refuses pays nothing. The lol mode and the solve time are the client's report, which the host cannot check: a time
under a second settles no record, and the host's best rides the server row to every peer, so each widget judges a
record against the best the host pays from. The repair count stays the player's; the points total is the host's, its
payment counting it. The host polls each box's broken and damaged flags, the repair type its break rolled, and the
three totals the gamemode keeps for the farm, broadcasts a change at once after a repair and within a second
otherwise, and a client writes the flags and the type and calls the box's own re-skin, which is notify-free and so
repaints without firing the notice a real break fires. The box list, the verbs, the label, the break state and the
repair widget resolve in one engine wrapper (`ue_wrap/devices/serverbox`); the lane beside it owns the wire half --
the row, its width, the poll, the repair intent and who may author any of it (`coop/interactables/serverbox_sync`).

A box also takes up to three physical upgrades, a count of its own that its break dice weigh. A player
installs one by using a held upgrade on the box, which destroys the upgrade, and takes one out with E at
the box's upgrade bay, which hands a new upgrade over; both run on the machine of the player who acted.
The two verbs are watched on the box's class at the script-body gate, and each sends what its body
changed: a client sends the host an install or a take-out, naming the box by its place in the
gamemode's list; the host applies it within the game's own limits, re-meshes the box and sends every
box's count, which every peer adopts. An op that lost a race goes back to its author with the counts --
a refused install is refunded by an upgrade the host spawns at the box, a refused take-out's upgrade is
removed from its author's hand -- and a joiner gets every box's count at its world-ready
(`coop/interactables/server_upgrade_sync`).
