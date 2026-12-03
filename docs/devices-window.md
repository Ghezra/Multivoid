# The bay window and whiteboards

The base's bay window keeps its grime as a picture. The dabs that clean it and the dirt splotches that soil it reach
every peer as they land, as a few bytes each, and the host's picture goes out only for what those cannot carry. A whiteboard's drawing is a picture too, carried whole after each
stroke ([Whiteboards](#whiteboards), below). The other windows' single dirt value is on [devices.md](devices.md).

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

### Purpose

A whiteboard's drawing is the world's, on every peer: a stroke drawn on one peer shows on the others, and a peer joining
later sees the picture as it stands.

### How it works

A placed whiteboard is `prop_whiteboard_C`, whose `whiteboardobj` field is its drawing surface, the native `whiteboard_C`.
The surface owns the render target the player paints into and the game's own serialization of the finished picture:
`TextureToString` renders the target as base64 text, `stringToTexture` puts one back. The prop's `getData` banks that text
in the save slot, so the text is the picture's identity on both ends.

A player changes a board one way, a stroke: the surface's `initDraw(true, pen)` starts it, its tick draws while the
button is held (the wiper's pen rubs out the same way), and the board's `Release` ends it with `initDraw(false)`. The game
has no full clear: the board's sprint-use serializes the picture while the surface's `texstring` is empty, and nothing
fills it, so its `stringToTexture("")` branch never runs. The lane watches `initDraw` and sends the board's picture when
a stroke ends, once per stroke and on no timer; nothing else on the board is read or sent. Applying a picture is no
stroke, so it is never sent back. Strokes ended within 0.2 s of the last send go out together, once the gap has passed.

Each board has a revision on the host, one more for each change the host takes. A client's picture names the revision
its board showed when the stroke was drawn, and the client counts its stroke on by one, as the host will when it takes
it. The host takes the picture when the sender's body is within 8 m of the board, it is the sender's first in 0.1 s, it
was drawn on the host's current revision, and the host is not drawing on that board itself (a host stroke goes out on
the board as it stands, so a client change taken under it would be undone). A taken picture is applied on the host and
its bytes are sent to every other client with the new revision. A refused one is answered with the host's picture and
revision, which the sender's board takes: a stroke drawn on an older picture never undoes a change taken since, and the
sender's board goes back to the host's. The host's own stroke goes to every client with its next revision.

A host picture that reaches a client while it is drawing on the board (the surface's `Active`), or while a finished
stroke of its own is still to be sent, waits until that stroke ends. That stroke then goes to the host and the waiting
picture is dropped; the host's answer (the stroke taken, or the host's picture) is what the board shows next.

A board's picture is one blob of `BlobChunkPayload` parts, reassembled by the chunked lane's own assembler, which inflates
a deflated picture, drops a half-received one after 20 s and when its sender leaves.

### Who owns what

The host owns every board's picture and its revision, and decides the order of every change. Any player may draw; a
client's stroke reaches the others only when the host takes it (above), and a refused stroke is undone on its drawer's
board by the host's picture.

### Wire messages

| Kind | Direction | Payload | Meaning |
|---|---|---|---|
| `BoardImage` (366) | client → host, host → all | `BlobChunkPayload` | a board's picture: `[u64 board key][u32 revision][u32 length][base64 text]`; a client's names the revision it was drawn on, the host's the revision it is |

The key is FNV-1a 64 over the board prop's sync key, which a mirror shares with the prop it copies; a board whose prop has
no key yet is not listed until it has one (an object path differs between peers). A part is exact length; the lane
checks the header against the blob's size, rescans its boards once for a key it does not list, and drops a picture naming
a board the world does not hold. Never relayed past the host, never sent before the world is up.

### Late join

At its world-ready a joiner is sent every board's picture and revision, one blob each, before the props snapshot drains. A peer joining
mid-stroke sees the board as it stood at the last finished stroke.

### Known limits

- One picture per stroke, not a live line: the surface draws inside its own Blueprint tick (`lineTrace`, `transformPoint`,
  `makeTris`, `K2_DrawMaterialTriangle`), so replaying a stroke would re-implement that math. A stroke shows on the other
  peers when it ends, not while it is drawn, and the whole picture is re-sent each time.
- A picture past the chunked lane's ceiling (255 parts, deflated when it fits) is refused once and named in the log.
- A board keyed by its prop's sync key: a board destroyed and placed again is a new board to this lane.
- Two players drawing on one board at once do not merge: the host takes whichever stroke reaches it first on its current
  picture, and the other, drawn on the older picture, is refused, so its drawer sees the stroke vanish and draws it again
  on the host's picture `[V]`. A host stroke always stands; a client's stroke that arrives while the host is drawing on
  that board is refused.
- The host checks who drew and on which revision, not what was drawn: a picture is the whole board, so a client in reach
  and on the current revision could send any picture.

### Measured

`[V]` (`coop/dev/entity_probe`, `whiteboard`, three peers, build 369): strokes drawn through the surface's own
`initDraw` and Release. Slot 1's stroke reached the host and slot 2, the host's reached both clients, slot 2 joining
later got the board's picture at its world-ready, and all three ended on the same picture with nothing sent afterwards.
The host's stroke landing inside a 25 s stroke of slot 1's was held on slot 1 (nothing applied while it drew), and slot
1's picture on release became every peer's. Sending on the stroke's end alone (the `initDraw(false)` watch, no timer),
the same run sent one picture for each of the four strokes, at its end, and none while a stroke was drawn (a 25 s stroke
of slot 1's included); all three ended on the same picture. With revisions (build 370): slot 1's first stroke was taken
as revision 1 and the host's stroke made revision 2; the host's next stroke (revision 3) landed inside a 25 s stroke of
slot 1's, which was drawn on revision 2, so the host refused it as drawn on an older picture and sent its revision 3
back, which slot 1's board took; slot 2 joining later got revision 3, and all three ended on the host's picture.

### Code map

| Where | What |
|---|---|
| `src/ue_wrap/world/whiteboard.cpp` | the props and surfaces, the picture's read and write |
| `src/coop/world/whiteboard_sync.cpp` | the stroke trigger, the blob send, the host's judge and relay, the held picture, the join replay |
| `src/coop/dev/entity_probe.cpp` (`whiteboard`) | the stroke drill |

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
