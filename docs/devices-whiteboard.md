# Whiteboards

## Purpose

A whiteboard's drawing is the world's, on every peer: a stroke drawn on one peer shows on the others, and a peer joining
later sees the picture as it stands.

## How it works

A placed whiteboard is `prop_whiteboard_C`, whose `whiteboardobj` field is its drawing surface, the native `whiteboard_C`.
The surface owns the render target the player paints into and the game's own serialization of the finished picture:
`TextureToString` renders the target as base64 text, `stringToTexture` puts one back. The prop's `getData` banks that text
in the save slot, so the text is the picture's identity on both ends.

The lane reads each board's picture once a second, and four times a second while a stroke runs. Two encodes of the same
untouched board are not byte-identical, so the comparison is the picture's **length**: a stroke, an eraser pass or a clear
moves it, and a still board does not. A board's first read is its baseline, so a peer's world as it loaded is never sent.
A picture whose length moved is sent to the host as `BoardImage`; the host judges it, applies it and forwards the same
bytes to every other peer, which apply them the same way. A picture that came in over the wire is not sent back: for 2 s
after an apply, this peer's own re-encode of the board is taken as its new baseline.

A picture that arrives while this peer is drawing on the board (the surface's `Active`), or while a finished stroke of
its own is still to be sent, waits until that stroke ends; this peer's own picture then goes out and the waiting one is
dropped. Every peer ends on the last finished picture.

A board's picture is one blob of `BlobChunkPayload` parts, reassembled by the chunked lane's own assembler, which inflates
a deflated picture, drops a half-received one after 20 s and when its sender leaves.

## Who owns what

The host owns every board's picture. Any player may draw, and a client's picture reaches the others through the host,
which takes it only from a sender whose body is within 8 m of the board, at most ten a second, and answers a refused one
with its own picture, so the sender's board goes back to the host's.

## Wire messages

| Kind | Direction | Payload | Meaning |
|---|---|---|---|
| `BoardImage` (354) | client → host, host → all | `BlobChunkPayload` | a board's picture: `[u64 board key][u32 length][base64 text]` |

The key is FNV-1a 64 over the board prop's sync key, which a mirror shares with the prop it copies; a board whose prop has
no key yet is not listed until it has one (an object path differs between peers). A part is exact length; the lane
checks the header against the blob's size, rescans its boards once for a key it does not list, and drops a picture naming
a board the world does not hold. Never relayed past the host, never sent before the world is up.

## Late join

At its world-ready a joiner is sent every board's picture, one blob each, before the props snapshot drains. A peer joining
mid-stroke sees the board as it stood at the last finished stroke.

## Known limits

- One picture per change, not a live line: the surface draws inside its own Blueprint tick (`lineTrace`, `transformPoint`,
  `makeTris`, `K2_DrawMaterialTriangle`), so replaying a stroke would re-implement that math. A stroke shows on the other
  peers within about a second `[V]`, and the whole picture is re-sent each time.
- A picture past the chunked lane's ceiling (255 parts, deflated when it fits) is refused once and named in the log.
- A board keyed by its prop's sync key: a board destroyed and placed again is a new board to this lane.
- Two players drawing on one board at once do not merge: the stroke that finishes last wins on every peer, and the other
  is lost `[V]`.

## Measured

`[V]` (`coop/dev/entity_probe`, `whiteboard`, three peers, build 369): strokes drawn through the surface's own
`initDraw` and Release. Slot 1's stroke reached the host and slot 2, the host's reached both clients, slot 2 joining
later got the board's picture at its world-ready, and all three ended on the same picture with nothing sent afterwards.
The host's stroke landing inside a 25 s stroke of slot 1's was held on slot 1 (nothing applied while it drew), and slot
1's picture on release became every peer's.

## Code map

| Where | What |
|---|---|
| `src/ue_wrap/world/whiteboard.cpp` | the props and surfaces, the picture's read and write |
| `src/coop/world/whiteboard_sync.cpp` | the stroke trigger, the blob send, the host's judge and relay, the held picture, the join replay |
| `src/coop/dev/entity_probe.cpp` (`whiteboard`) | the stroke drill |
