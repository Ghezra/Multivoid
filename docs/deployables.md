# Deployables

## Purpose

The tools that leave a persistent actor behind (the grappling hook and rope, the garden hose, the nail
gun, the wall builder), timed explosives, the fishing rod and the physgun, each reverse-engineered with
a design. The hook, the rope, the garden hose, the nail gun's and a hand's nails and the wall builder's walls are
built; the rest are not. A prop a hook drags is the props page's
driven-prop channel ([props.md](props.md)).

## How it works

Their shared shape: the owner keeps its previews, montages and ammo local; a commit becomes an
intent to the host, either the spawn of a persistent actor the host replays through the native
entry point or an action on an existing host-owned prop; the host mirrors the actor down; a late
joiner gets it from the save; a player-attached phase (climbing a hook, a cast) is an extension of
the player's own stream.

Five rules govern a mirror of a deployable, and the first four are the ones a first attempt at
the hook lane did not have in front of it:

- **A deployed actor descends from the save-participating base, so a mirror of one is written
  into the save unless it says otherwise.** The game's save walk asks every object implementing
  the save interface whether to ignore it, and that answer is a plain field on the base class.
  Set it on every mirror, in the deferred window before the spawn finishes. This bites hardest on
  the HOST, which holds mirrors of hooks its clients fired and owns the only save in the session.
- **Transitions are polled, not caught at a spawn hook.** The player's fire path is
  Blueprint-internal, and the player already holds a pointer
  to their own deployed hook. One field read is the whole discovery channel, and it is more
  precise than a class scan: a variant of the hook class is placed by the level and attaches
  itself on every peer, so a scan that adopts by class doubles it.
- **A mirror's Blueprint tick is cancelled, not merely disabled.** The deployed hook's tick reads
  the LOCAL player, so one frame of it on the wrong machine drags the viewer toward somebody
  else's hook. The class registers its tick while it spawns, so a disable can only land after;
  the interceptor on the dispatched body needs no window at all.
- **The actor's own save record is the handover payload.** It already carries both attach keys,
  both component names and the cable length, and the game's own load path resolves them in
  whatever world it lands in. Nothing about an anchor needs a format of ours.
- **The physics constraint exists on the host and nowhere else.** The deployed hook's tie is a
  PhysX constraint the game builds on whichever machine runs its attach verbs, and a constraint
  pulling a host-owned prop on a client is that client moving shared state the host never sees.
  So a client breaks every tie a hook builds on it, in the frame that built it (a post watch on `makeAttachments`, `[V]` on the rig: `hookdrag` on `72742a09`, every role),
  and the host builds a client's hook its real tie on the mirror it holds of that hook, against
  that client's puppet, from the bite the owner's state names. The client's own hook keeps its
  pull on the client's own player, which is a velocity write in the tick and not the constraint;
  its head still rides what it bit. Two players hooking one prop is then two host constraints on
  one host body, which is what single-player physics would do (`coop/items/hook_constraint`).

An anchored hook is taken back with the use key, as the game has it: the player's look takes one of its two spheres,
which the game leaves query-only, the pop-up offers the hook's one action, and `hook_C::actionOptionIndex` drops a hook
item at the player, puts it in the inventory and destroys the hook. A client's copy of an anchored hook -- the mirror
`HookAnchored` built, or the hook a joiner's save loaded -- keeps that collision, so the look takes it (the mirror's
was switched off before, and no client got the pop-up), but its pickup is refused there and asked of the host by the
hook's save key (`HookRetrieve`). The host takes its hook away without a drop when either end is within 200 uu of the
sender's puppet, with the authority's pads, and tells every client the hook is gone, naming the taker; the taker's
copy then runs the game's own pickup, so the item lands in that player's inventory, or at its feet when the inventory
is full, and every other copy goes. The host player's own pickup runs the game's and is told the same way: a copy a
joiner's save loaded has no other word that the hook went. A refused request is answered to its sender alone and the
copy stays; a client asks once per hook until the host's word for it comes, then may press again
(`coop/items/hook_retrieve`). A joiner's save is a photograph and the word is not sent to a slot before its world-ready,
so the host keeps the keys of the anchored hooks standing when each save is cut and, in that slot's connect replay, names
gone to it alone each one it has released, as the join's removes do for props (`join_window_baseline`). `[V]` on the rig (`coop/dev/hook_retrieve_drill`): a client takes
a mirror and a save-loaded copy, and the host takes its hook while the client holds each kind of copy; the reds fail,
`nocollision` with no pose of the aim fan putting the client's look on its copy, the reported symptom, and
`clientruns` in the press's own tick, with nothing asked of the host while the copy and an item are already there.

A garden hose (`coop/world/ground_hose_sync`) is laid on one peer: the coil used on a faucet spawns a
`groundHose_C` there, and until the coil finishes it the hose's tick lays a point wherever that peer's own
player walks. So only a finished hose crosses, as its own save record: its points and the keys of its
faucet and sprinkler. The host sends each of its finished hoses when it is new or changed and its key once
when it goes; a client lays the record on its copy, makes the copy when it has none, and ties it to its own
faucet and sprinkler of those keys, so the faucet's water, which the appliance lane already shares, runs
its sprinkler there too. A hose a client lays, re-lays, cuts from its sprinkler or takes up goes to the host
as a route or a removal; the host checks it (a faucet of its world, the points in the world and no more
than 512, the sender by the hose's end or, for a removal, within 8 m of it) and lays or takes up its own,
and its state answers. A client that changed a hose drops a host state older than its change until the
answer comes. The hose's `getData` keeps the key of a sprinkler cut since, so the lane's record names an
end that is not tied now as `None` `[V]` (`harness/autotest/autotest_ground_hose.cpp`, twice: a hose
from each peer laid by its record, the host's faucet running the sprinkler on both, the client's cut and
its taking up of the host's hose, each checked on the other).

A hose's faucet is built: a faucet kit (`prop_faucet_C`) used on the ground above water leaves a `faucet_C`, a save
actor whose record carries its tap and its hose's key, and whose action 7 takes it back up as the kit (a hose of fewer
than three points back into its coil; a longer one loses its first point and is cut from the faucet). A faucet a client
built was its own: the host had none under its key, so it refused that client's hose as naming no faucet of its world,
and the others saw neither. Now a faucet is a piece of the build lane below, made on the others from its record and taken
up on all when its builder takes it; its tap is the appliance lane's and its tie the hose lane's, so the record the lane
carries leaves both out and a copy keeps its own. A client's hose that reaches the host before its faucet waits up to 5 s
for it, and a hose the host has, cut from its faucet by that take-up, is laid again without one. A peer that never held
a coil has not loaded the hose's class, and the lane did nothing there until something had: it now loads the class for a
hose another peer laid `[V]` as far as run (`coop/dev/entity_probe`, `hosefaucet`, three peers: slot 1's faucet made on
the host, slot 1's hose from it laid on the host tied to it, a slot joining later found both, and slot 1's take-up took
the faucet away on every peer and left the same two-point hose, untied, on all three; the rig's host had the hose's
class loaded already, so the load is not run).

A nail and a custom wall (`coop/world/build_sync`) are save actors the game rebuilds from their own records
(`ue_wrap/actors/build_piece`). A nail gun's projectile, or a nail pressed by hand, leaves a `nail_C` (or one of its five
kinds) that ties the actor it went into to the one behind it, or to the world, with a physics constraint; its record
carries both ends' keys and the pins. A wall builder places a `customWall_unfinished_C`; bricks of its material finish it
into a `customWall_C`, or a `customWall_wetConcrete_C` that dries into one. The host sends each piece's record when it is
new or changed and its key once when it goes. A client makes the host's piece on its copy, or applies the record to its
piece of that key, a nail tied to that peer's actors of the record's keys. A client's copy runs nothing of its own: a nail
drops no item when it goes and no force breaks its tie (so a pin, `nail_pin_C`, which destroys itself as it snaps, goes
on a client only as the host's), an unfinished wall counts no bricks, wet concrete does not dry, and a wall's health and
maximum are scaled by 10,000, so the cracks read the host's ratio and no hit there breaks it. The one tie a client's
force breaks is a host nail in the board its player holds: that tie is breakable there as the game has it, and a pull
that snaps it goes to the host as a snap (`BuildIntent` op 4, from bg286). The host's copy of a held board follows the
holder kinematically and never strains its own tie, so the host takes the client's word: when that client's hold drives
one of the nail's ends on the host and the nail is within 8 m, the host snaps its nail as force does (a pin goes and
drops its item), and its state answers either way, so a refused snap is tied again. A piece a client's player
makes keeps its key and goes to the host, which checks the class, the world and the reach (30 m) and makes its own under
that key; one the host does not answer in 10 s was refused and goes. A nail or unfinished wall that player takes away
goes to the host as a removal within 8 m, and the host destroys its own, dropping what the game drops; a piece lost on a
client otherwise is made again from its record. A wall's health on a client's copy moves only by what that peer does to
it -- its player's hit or repair, or a prop it threw -- so the client watches it every frame and sends the difference from
the host's last value to the host (within 30 m), showing it on its copy until the host answers. The host applies it as it
arrives, a loss through its wall's own `Damage`, which breaks and drops there, a gain as `fix` adds it, up to the maximum,
and sends the wall's state at once; a refused change is answered with the state as it was. A host nail whose tie is
broken outright on a client's copy is tied again from the host's record once 1.5 s have passed without the host's own snap
`[V]` (`harness/autotest/autotest_build.cpp`, each run with a rejoin: nails fired by each peer through two boards, the
held tie and a tie broken outright on the client's copy, a host pin whose board the client shoves and then grabs and
drags until the pin snaps on both, each peer's removal
with its one dropped nail item on both, an unfinished wall, its finish, a wet wall drying, a client's hit and repair shown
on its copy within 110 ms and on the host's wall, a log thrown by each peer counted once, the host's break, a client's
wall builder). Bricks fill an unfinished wall on the host alone: a brick prop whose name is the wall's material that
touches the host's wall counts there and goes, and the wall's record carries the count to every copy. A client's brick
counts when the host's copy of it, following the client's hold, touches the host's wall `[V]` (`coop/dev/wall_fill_probe`,
`VOTVCOOP_WALL_FILL_PROBE=1`: two bricks the host dropped and one a client grabbed through the use key's chain and
carried in each counted on the host, the client's copy reading the same count a second later and the brick gone on both;
with the requirement at 3, the client's brick finished the wall on both).

The wall builder's aiming preview -- `pivot_a` where its holder aims, and while the left button is held the `cube` that
is the wall to be placed and `pivot_b`, its far corner -- is moved by the tool's own tick on the holder's machine alone.
The holder sends `editing` and the three components' world transforms when they change, at most ten times a second, and
once as the preview ends (`WallPreview`): a client's to the host, which checks its mirror of that hand is a wall
builder and sends it on. Each peer shows it on its mirror of that hand every frame while it holds
(`coop/items/wall_preview_sync`) `[V]` (`coop/dev/wall_preview_probe`, `VOTVCOOP_WALL_PREVIEW_PROBE=1`, the Custom
Content rule set on in the process: the host's mirror of a client's tool showed its aim point, the cube at the
client's location and scale from the press, followed its stretch as the client turned, and hid at the cancel).

A poster on a wall rides the same lane. A poster item's put spawns a `poster_C` (the treehouse's and the custom poster's
classes too), a save actor whose record carries its picture (`type`, and `filename` for a custom one); the poster's own
action 7 takes it down into the taker's hand and destroys it, and the item is a prop the prop lanes carry. Each ran on the
one machine, so a poster put up or taken down on one peer stayed as it was on the others. The host now sends each
poster as a piece, a client's put-up goes to it as a new piece and a client's take-down as a removal within 8 m, and a
record applied to a poster already up repaints it through the poster's own `setPoster` (`coop/world/build_sync`) `[V]`
(`coop/dev/poster_probe`: before, the host's new poster never reached the client and a poster the client took down stayed
on the host's wall; after, the host's new poster was made on the client with its picture, the client's take-down took the
host's down, and the client's new poster was made on the host with its picture, both peers ending with the same six
posters). A custom poster's image is a file in each player's own posters folder, so another peer shows its own image by
that name, or none.

Rugs laid on the floor and stickers ride the same lane. A held rug's put leaves a `rug_C` (`rug_c_C` for a custom
one), whose record carries its type, skin and custom picture file and whose action 7 takes it back into the hand; a
sticker sheet's press leaves a `sticker_C` on what it hit, whose record carries its picture's name and the key of the
actor it is stuck to, and whose action 7 peels it off. Neither crossed before: a rug or sticker laid by one player was on
that player's machine alone. Now each is a piece as a poster is, a record applied to a rug repaints it through its own
`setSkin`, and a sticker is attached to the actor its key names here `[V]` (`coop/dev/entity_probe`, `rugs`, three
peers: the host's laid rug and sticker were made on slot 1, slot 1's were made on the host, and a slot joining later
found all four, every sticker's picture the same everywhere; a sticker stuck to a moving prop is not run).

Christmas lights ride it too. A held spool (`prop_xmaslights_C`, `prop_xmaslights_nolight_C`) lays an `xmaslight_C`
point by point with its clicks and finishes it with its right click (the string's `Finish`, which destroys the spool);
the string's record carries its points, whose load lays them again, and its action 7 takes it back into the hand. A
string was on its layer's machine alone. Now a finished string is a piece (one still being laid is its layer's, so the
lane neither sends it nor takes it for one the host lacks), made on the others from its record. Its colours and blink are
its own tick's on each machine, from the points. The record also carries the string's `nolight`, which the game's own save
does not: a string from a no-light spool has no lights on any peer, and a joiner whose save laid it with lights has them
taken off. A finished string is never loaded again, as its load adds every point once more. A piece this player has taken
away is not made again by a host state sent before the host's answer (a joiner's replay goes to every client) for 5 s
`[V]` (`coop/dev/entity_probe`, `xmaslights`, three peers: the host's string made on slot 1, slot 1's no-light string
made on the host without lights, slot 1's take-down of the host's string taken on the host and every client, and a slot
joining later found the one string left, without lights; the take-down at the joiner's replay was seen once before the
hold and not run since).

A candle a player stands somewhere (a held `prop_candle_C`'s put leaves a `candle_C`) is a piece of the build lane: its
record carries its colour and what is left of its burn, each lit copy burns it down on its own tick, and only its being lit
or not counts as a change. Its use takes it back into the hand, on the taker's machine, and the host ends it for the
others. Two births that are not pieces go to the host the same way: a medium TV's spawner (`prop_tvSpawner_C`) makes its
TV at random in its begin play and ends itself, which a client refuses, so the host's TV is the one; and a pencil's use on
a torn sheet (`prop_pencil_C`) makes a drawable paper (`prop_paper_drawable_C`) where the sheet was, which goes to the host
as a torn sheet does, as does a thrown plunger's: landed, its projectile leaves a frozen plunger stuck where it hit,
which the host makes for everyone. The flight itself goes out as it begins (`BoltShot`, kind 2, through the host, as a
crossbow's bolt does): every other player flies a copy with the thrower's velocity, its swing and its tick refused (the
tick's landing would stick a second plunger), and the copy ends where its flight turns. `[V]` (`coop/dev/entity_probe`, `groupa`, three peers): the host's spawner left one TV on every
peer; slot 1's drawable paper and candle were made by the host and reached the second client, and its use of the candle
ended it on all three; (`groupd`) slot 1's thrown plunger stood frozen where it landed on the host and the second client;
(`groupf`) slot 1's and the host's thrown plungers each flew on the two other players and ended there, two frozen plungers
standing on every peer.

## Who owns what

| State | Owner | Shape |
|---|---|---|
| a deployed hook, while its thrower still holds it | that peer | keyed by (slot, sequence); the others render a parked mirror |
| a deployed hook once both ends are anchored | the host | the thrower hands over the hook's own save record; it is a save actor from then on |
| a hook's tie, the physics constraint | the host | a client breaks every tie a hook builds on it; the host builds a client's tie on its mirror of that hook |
| an anchored hook taken back with the use key | the host | a client's pickup is asked of the host by the hook's save key; the taker's copy runs the game's pickup once the host has taken its hook away |
| a garden hose being laid | the peer whose player lays it | not sent until it is finished |
| a finished garden hose, its points and its two ends | the host | the hose's own save record; a client's change is a route the host checks |
| a nail, a custom wall in each stage, a poster on a wall, a laid rug, a sticker, a finished string of Christmas lights, a built faucet and a standing candle | the host | the piece's own save record; a client's new piece or removal is an intent the host checks |

## Wire messages

| Kind | Direction | Carries |
|---|---|---|
| `HookState` | the owner to all, relayed | a hook that still belongs to the player who fired it, keyed by (slot, sequence); create-or-update, re-sent on a slow keepalive |
| `HookDestroy` | the owner to all, or the host for a leaver | that hook is gone |
| `HookAnchorCommit` | a client to the host | the anchored hook's own save record, chunked |
| `HookAnchored` | the host to all | an anchored hook exists, as the same record |
| `HookRetrieve` | a client to the host (op 0); the host to all (op 1) | an anchored hook's save key: a client's pickup of it; or that it is gone, and whose pickup it was |
| `GroundHoseState` | the host to all | a finished hose's own record, or its key when it went; chunked |
| `GroundHoseIntent` | a client to the host | a hose its player finished or changed, as its record, or took up; chunked |
| `BuildState` | the host to all | a nail's, a custom wall's, a poster's, a rug's, a sticker's, a string of lights', a faucet's or a candle's own record, or its key when it went; chunked |
| `WallPreview` | a holder to the host; the host to all | a wall builder's aiming preview: editing, the cube's world transform, the two pivots |
| `BuildIntent` | a client to the host | a piece its player made, as its record, or took away, a wall it hit or repaired, or a nail its pull snapped; chunked |

## Late join

A hook its thrower still owns reaches a joiner on its keepalive. An anchored hook is a save actor
of the host's and arrives with the save, and the game's own load re-resolves both of its attach
keys in the joiner's world, and its pickup goes through the host like any other copy's. A garden hose arrives with the save and again from the host at the ready edge,
which re-ties it in the joiner's world and carries what changed after the save was taken. Nails and walls arrive
with the save and again at the ready edge, keyed, so the joiner applies the host's record to the piece its save made; a
piece of the joiner's save the host does not name within 20 s goes. The deployables that are not built reach a joiner
only through the save.

## Known limits

| Limit | Evidence |
|---|---|
| A hook whose save key the wire cannot carry (over 31 characters), or that has none, is not taken on a client: the press is refused there. The lane's hooks carry 23; the game's own keys and the level's hook were not measured | `[?]` `coop/items/hook_retrieve` |
| The timed explosives and the fishing rod are not synced | `[V]` no lane carries them |
| A client's hit or repair shows on its own copy at once; the host and the other clients see it one network trip later, and a host's own change reaches the clients on the next poll, within half a second | `[RD]` `coop/world/build_sync` |
| A client's pull snaps a host nail by its own physics, and the host takes its word within the hold and reach checks; a snap the host refuses was not run, and the drill grabs through the player's physics handle as the game's grab does rather than by a press | `[?]` `harness/autotest/autotest_build.cpp` step R |
| A real wall builder's or nail gun's press by a player was not run: the drill places walls and fires projectiles as the tools' own scripts do, and the preview probe presses the tool's LMB and RMB through their own handlers | `[?]` `harness/autotest/autotest_build.cpp`, `coop/dev/wall_preview_probe` |
| The host captures every piece's record twice a second; the cost with hundreds of nails is not measured | `[?]` `coop/world/build_sync` |
| A garden hose reaches the others only once it is finished: while one player lays it, the others see the faucet without it. A sprinkler a hose ties is made static by the coil on the laying peer only | `[V]` `coop/world/ground_hose_sync` sends no laying hose; `prop_sprinkler_C`'s `connectHose` calls `setPropProps`, which the lane does not replay |
| A faucet's take-up leaves its kit, and a short hose's coil, on its taker's machine alone: the mod keeps them there as that client's own props, so the others do not see them on the ground | `[V]` (`coop/dev/entity_probe`, `hosefaucet`: slot 1's take-up logged the kit adopted locally, and the host had none) |
| The drill lays hoses by their records and runs the cut by the hose's own `detachSprinkler`; a hose walked out with a coil, and a cut by grabbing the sprinkler, are not driven on the rig | `[?]` `harness/autotest/autotest_ground_hose.cpp` |
| A client's hook into the ATV ties the host's ATV against the client's puppet; whether the ATV lane's corrector carries that pull back to the client's copy is not measured | `[?]` `coop/items/hook_constraint` ties any keyed actor the bite resolves; `coop/interactables/atv_sync` corrects rather than parks |

## Code map

| Concept | Files |
|---|---|
| the owner's stream, the mirrors and the brain park | `coop/items/hook_sync` |
| the anchor handoff | `coop/items/hook_anchor` |
| the tie, host-only | `coop/items/hook_constraint` |
| the props a tie claims for the driven-prop channel | `coop/items/hook_prop_claim` |
| an anchored hook taken back with the use key | `coop/items/hook_retrieve` |
| the garden hose lane | `coop/world/ground_hose_sync`; the hose, its faucet and sprinkler `ue_wrap/actors/ground_hose` |
| nails, custom walls, posters, rugs, stickers, Christmas lights, faucets and candles | `coop/world/build_sync`; the pieces `ue_wrap/actors/build_piece`; `coop/dev/poster_probe`, `coop/dev/wall_fill_probe` |
| the wall builder's aiming preview | `coop/items/wall_preview_sync`; `coop/dev/wall_preview_probe` |

## What a client's verb on a shared prop makes

A prop's Blueprint verbs spawn what they make where they run: a log's break its halves, a bait box's open its baits, a
cookie tray's take its cookies and empty tray, a vein's mining its ore, a mushroom's cut its slices, an empty bottle's fill
from a gas can its gas bottle, a burger's grab its food. Run on a client, the prop's own end crossed (the destroy seam) but
what it made stood on that client alone. Now, while a client's own call of one of these verbs on a shared prop runs
(`broken`, `damageByPlayer`, `actionOptionIndex`, `playerUsedOn`, `slice`, `gascanFuel`, `playerGrabbed`; a scope mark on
the body, `coop/props/verb_birth`), a prop born in it goes to the host with its record as a torn sheet does, and the host
makes it for everyone. A granted act's replay is not one of them: its result is the act lane's. A dirty jar's wash in water
runs on every copy, so a client refuses it and the host's clean jar crosses. `[V]` (`coop/dev/entity_probe`, `groupv`, three
peers): slot 1's break of a log left its two halves, its open of a bait box four baits, and its take of a cookie tray fifteen
cookies and the empty tray, each made by the host and seen by the second client.

## Subclasses the lanes take as their parents

Several lanes named their classes exactly and missed the store's and the world's data-only kinds of them. Now they take a
class and its descendants: the prop verb lane (`coop/props/prop_verb_sync`: the store pizzas and the boxless ones, the runes,
the Arir and argem kinds, the bee nest; its host sweep walks the kinds, and a hidden argem's reveal is part of its state), the
craft lane (the portable bench and the cutting board), the gas can lane (the big can, its full kind, the mini and the funny
can), the used-on family (the mop bucket is a water bucket), the wire lane (the teleport orb is a beam), the EX spawn catch
(the bee nest's swarms) and the explosion source (the sticky pipe bomb is a pipe bomb). `[V]` (`groupk`, three peers): slot
1's lid of a store pizza, grab of a rune kind and flour on a mop bucket were the host's; a hidden argem's reveal and a big
can's fuel showed on slot 1.

## More of a client's uses that are the host's

A safe a client cracks or hacks opens on the host: its `opened`, which spawns the safe's objects, is asked of the host
(`PropVerbAsk` op 25), whose copy unlocks and opens once. An Arg2's shrimp hit, which grows it and at last lays an egg, ran
on whichever copy the shrimp struck; a client refuses it, and the sweep names its `size`. A honey jar eaten in the world
leaves its clean jar, which now goes to the host as a torn sheet does. The Erie gun's plushes, the fish gun's fish and the
comet rifle's comet are a player's births, as a fun gun's are (`coop/props/prop_spawn_authoring`). The oil lamp is a switch
like the desk lamp (`coop/props/prop_switch_sync`), and the sweep names its fuel so a client's copy lights. A wire switch's
flip goes to the host, whose circuit runs it, and the sweep names its state (`coop/props/wire_sync`, `WirePulse` mode 5). A
popcorn bag's pops in a microwave are the host's (a client refuses its `microwave`), and the time clock's slow or fast world
is refused on a client. A pumpkin pie's slice and a shrimp plate's shrimp run on the taker's machine, and the fall of the
count is asked of the host (op 26), whose sweep names `piecesLeft` and `shrimps`. `[V]` (`coop/dev/entity_probe`, `groupw`
and `groupy`, three peers): slot 1's opening of its safe was the host's; a host Arg2's size reached slot 1; slot 1's honey jar
left its clean jar on the host; slot 1's flip of a switch, slice of a pie and shrimp each moved the host's copy. Not carried:
a plank (`customPlank_C`) has no key, so planks are not synced at all, nor a saw's cut of one.
A Lambert heals the player of each machine whose own body stands at it, not every player whenever anyone does (its
`healing` read any pawn, a puppet too). A table clock's alarm (its hour, minute and switch, and a stop of its ringing) set on
a client goes to the host (op 27), whose sweep names it to every player; its ringing starts on every copy at the shared
time. `[V]` (`groupz`, three peers): slot 1's alarm at 7:30 reached the host and the second client.
An IGP and a gravity gun in a running microwave (a blast, a charge into a soft physgun) and a gray boar's drive and punch
ran on every copy; a client refuses each, and the host's blast, conversion, pose and hits cross. A spooky pumpkin's take is
asked of the host (op 28), whose copy counts it on the Halloween master. `[V]` (`groupj`, three peers): the boar stood at the
host's place on slot 1; slot 1's pumpkin take ran on the host.
A swivel seat or a swing seat a player sits on, and the prop a player paddles from, is that player's to sync while it sits
(`coop/props/rdrone_sync`, a ride claim as the sled's): the seat's turn, the swing's push and the paddle's stroke were that
player's forces on a copy the host's pose then overwrote. `[V]` (`seats`, three peers): slot 1 seated on each seat had its
claim granted by the host.
A prop a player's physgun holds is that player's to sync while it holds it (a claim of its own reason, `Tool`): the
physgun's pull was that player's force on a copy the host's pose overwrote. A soft physgun in the world is the host's to
tick and charge; one in a player's hand turns into a gravity gun there, and that gun is the player's birth (the hand-tool
frame of `coop/props/prop_spawn_authoring`). `[V]` (`physgun`, three peers): slot 1's hold of a box was granted and its
place crossed; slot 1's charge of a world soft physgun was refused; its soft physgun in hand became one gravity gun on
every peer.
A garbage gun's clump has no key, so a client's lay on its machine alone. A client's own clump is removed when its use
returns and its start and speed go to the host (GarbageShot, `coop/props/garbage_gun_sync`), which makes it within 6 m of
the shooter's body; the host's clump, and the chip pile it lands as, cross as the host's. A rolling snowball's snowman is a
conversion asked of the host (`coop/props/prop_act_request`): the host's snowman is a world actor every peer mirrors.
`[V]` (`births2`, three peers): two client shots became two host piles on every peer; slot 1's snowman stood on all three.
A Firetank's gas tank fills a held gas can from its `fuel`. A client's fill runs on its own copy and the fuel it took is
asked of the host (op 29), whose sweep names the tank's fuel to every peer (kind 36). `[V]` (`states`, three peers): slot 1
took 100 of the host's 500 and every copy held 400.
A cookinator's shot at a shared cooking food is asked of the host (op 30), whose copy cooks it, so the cooked food is the
host's birth. A server breaker's break of a server box is asked of the host on the server lane (a `ServerRepair` with its
break flag), which breaks its box within reach. A party demon's hit lights it as a player's light (`coop/props/prop_fire_sync`).
`[V]` (`tools2`, three peers): the patty cooked, the demon burned and box 23 broke on every peer.
An Ariral gamer yogurt's open (its first action 4, which rolls its cap) and its eats are asked of the host (ops 33 and 26),
whose sweep names its open, cap and uses (kind 38). A librarian candle's light is asked of the host (op 31), whose sweep
names whether it burns and its seconds (kind 37). The car keys' alarm sounds the ATV on the presser's machine and is asked
of the host (op 32), which sounds its own and has every other peer sound theirs (EventCue 144). A gas bottle's spill is
the spill lane's (`coop/world/spill_sync`). `[V]` (`misc`, three peers): each crossed to every peer.
A zero-g gun's and a disintegrator's shot add a component to the physics prop they hit (`comp_zerog_C`, ten seconds
afloat; `comp_disintegrate_C`, a dissolve along the shooter's forward and the prop's end). A client's own component on a
shared prop is removed when its shot returns and asked of the host (ops 34, 35), which adds the gun's component to its copy
within 50 m, so the float and the end cross as the host's pose and destroy. `[V]` (`guns`, three peers): the box slot 1
shot rose on the host and on slot 1's copy; the box it disintegrated ended on every peer.
A TV remote presses the prop it is linked to from anywhere: its right use runs that prop's own action, which goes to the
host through the prop's lane. The switch and verb lanes judge such an ask without their reach when the sender holds a
remote (the hand lane's word). `[V]` (`remote`, three peers): slot 1's remote switched a desk lamp on from 10 m, past the
switch lane's 6 m, on every peer.
A kavotia gun's and an Igetis gun's shot (`kavotiaShot_C`, `tentacleBallShot_C`) is a world actor the host mirrors; a
client's own was its alone. The shot a client's own fire makes is removed when the fire returns and asked of the host
(`GunShotAsk`, `coop/props/gun_sync`), which fires it within 6 m of the shooter for every peer. `[V]` (`shotguns`, three
peers): both of slot 1's shots were fired by the host and mirrored on both clients. A doohickey gun's laser
(`doohickeyLazer_C`) shoots its beam and damage in its own begin play, so a client's fire is refused before the laser is
made and asked of the host from the player's eyes; the host's laser is a world actor every peer mirrors, the shooter's
own copy included. `[V]` (`shotguns`): the laser began at slot 1's eyes on the host and both clients.
A sonic gun's blast pushes and damages the physics props around its holder's camera; a client's ran on copies the
host's pose overwrote. Its own knockback, sound and wave stay the shooter's, and its eye and aim go to the host
(`GunShotAsk` shot 3), which pushes and damages its own props the same way, level geometry shielding as the blast's own
trace does. `[V]` (`sonic`, three peers): three boxes slot 1 blasted moved 3.6 m on the host and on slot 1's copy alike.
A disc box's sticks (`discs`, a list of their kinds, at most 20) are the host's. A client's take (action 7) and put run on
its copy, the taken stick crossing as its birth, and the list's change is asked of the host (ops 36, 37), whose sweep
names the whole list (kind 39). `[V]` (`discs`, three peers): slot 1's put and take changed the host's list, and the
second client took it.
A star spawner sticks ceiling stars (`ceilingstars_C`, a save actor, not a prop) where its holder looks. A client's own
stars are removed when its use returns and asked of the host (`GunShotAsk`), which sticks them there as a world actor
every peer mirrors. `[V]` (`stars`, three peers): slot 1's stars stood on the host and both clients.
A held evil Erie hold's hits are its holder's (each throws a small fireball at the holder); its 100th drags it off as an
`erieDrag_C`. A client holder's drag is removed and asked of the host as a shot is, and a host holder's is caught as the
Erie hold's own births are (`kExSpawnSources`); the host's drag is a world actor every peer mirrors. `[V]` (`evilerie`,
three peers): slot 1's 100th hit left the host's drag, mirrored on slot 1 until the host's ended.
A bunny egg's last bite (`eaten`) starts the easter bunny's anger (a `bunnySpawner_C`, if none runs). A client's is refused
on its machine and asked of the host (op 38), whose spawner mints the angry bunny and the bunny its lasers, world actors
every peer mirrors (both in `kExSpawnSources`); the bunny hunts the host's player. `[V]` (`bunny`, three peers): slot 1's
four bites started the host's spawner, and the bunny and its lasers stood on both clients.
A custom plank (`customPlank_C`) is an Aprop_C whose construction never mints a Key, so no plank crossed, the saw's halves
included. It now takes a synthetic Key at its birth (`coop/props/prop_synth_key`), on the host and for a client's own cut,
so a plank crosses keyed with its scale, and a saw's cut ends the plank and leaves its halves on every peer. `[V]`
(`plank`, three peers): slot 1's cut of the host's plank left two half-length planks on the host and both clients.
A drawable paper's drawing (`prop_paper_drawable_C`, its 210x128 render target) lived on the drawer's machine alone. It
crosses when its drawer's screen closes (`coop/props/paper_draw_sync`, `PaperImage`): the picture as PNG, a client's to
the host, which takes it from a drawer within 8 m and sends it on, and each peer draws it over its copy; a joiner gets every
paper drawn this session. `[V]` (`paper`, three peers): slot 1's red paper hashed the same on the host and reached the
second client.
The Store's bunny doll (`ragdoll_bunnydoll_C`) is a ragdoll, not a prop, so every peer's doll lay and fell on its own.
It is known by its save key, kept in its own `key` field (a new doll takes a random one on the host), so the copies a save
loads on every peer are one doll (`coop/props/doll_sync`, `DollPose`). The host sends a doll's place (its body's, the
skeletal mesh's) when it moves and to a joiner; a client keeps its copy's ragdoll physics and puts it at the host's place
when it strays past 30 cm. A client dragging a doll drives it, its place to the host within 6 m of its body. `[V]` (`doll`,
three peers): the host's doll reached slot 1, slot 1's drag moved the host's, and the joiner's saved copy was put there.
