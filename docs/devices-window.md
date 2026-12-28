# The bay window, whiteboards and more devices

## The bay window

The base's bay window keeps its grime as a 1645x512 picture. Every draw on it is the host's, in one numbered stream
(`coop/interactables/window_draw_stream`), and its picture is kind 3 of the object-content lane
(`coop/object_content/kinds/window_grime`): [devices.md](devices.md) says how. The other windows' single dirt value is
there too.

## Sinks, toilets and showers

Each keeps one saved value, `clean`, 0 dirty to 1 clean. A sponge's stroke or a pressure washer's drop raises it
(`cleanSponge`), and a use of a toilet lowers it by a roll of 0.1 to 0.15. The value is the host's
(`coop/interactables/surface_wash`). A client's body still runs at once on its own copy, and what it changed is asked of the
host (`SurfaceWash`), small changes summed to a hundredth: the host judges the sender's world, the tool in its hand and its
reach, changes its own copy and tells every client the value. The host's own washes and uses are told the same way. A refused
sender is told the value the host holds. A joiner loads the values in the host's save, and is told again those that changed
since the world began, for they may have moved while it loaded. The fixture is named by its save key. The entity probe's
`surfwash` arm drives it, with the red `surface_wash_off`. A loose ATV wheel's dirt is a prop's: the Wheel family,
[props-verbs.md](props-verbs.md).

## Whiteboards

A whiteboard's picture is the same on every peer and the host judges it: upstream's object-content lane carries it, one
writer holding a board at a time (`coop/object_content/kinds/whiteboard*`, the lane in `coop/object_content/`; the board's
reads and writes in `ue_wrap/actors/whiteboard`). Its mechanism and measures are in those files' headers and
[code-map.md](code-map.md); the content drill (`coop/dev/content_proof*`) proves it.

## The battery charger

The battery charger holds four rechargeable batteries as charges (`b1`..`b4`, -1 empty) and raises them in its own
tick while powered. Its slots are the host's, on the prop-verb lane (`coop/props/prop_act_charger`): the slots, the
battery count and the power are the charger's state, told when a slot fills or empties, at each whole point of a charge,
when the count or the power changes, and to a joiner; a client writes it and refuses its own tick. A client's press is
cancelled and asked, and at the grant it runs on that client's own copy, as the game's does, and on the host's at the
commit: a put leaves the hand only once the host agreed, and a take reaches the inventory at the charge the copy shows. `[V]` (`coop/dev/entity_probe`,
`VOTVCOOP_ENTITY_PROBE=charge`, three peers): slot 1's take of a slot at 20 ran on the host and the battery reached
slot 1 at 20, the slot empty on all three.

The car battery charger charges an ATV battery while its cord is in and both clips sit on it the right way round. Its
clips and every loose ATV battery's charge are the host's (`coop/props/prop_act_car_charger`): a charger's clips, cord and
done flag are its state, told as they change, and a battery's charge and pins the battery's, told at each half point. A
client writes them and refuses its charger's tick, so the charge and the spark are the host's; a charger's state waits
for the batteries it names. A client's clip move is seen against the host's last word and asked; the host sets it and
each battery's pins from its clips, and a refusal puts the clip back. `[V]` (the same
probe): slot 1's clips, red on red and blue on blue, reached the host and both clients, and the battery charged on the
host at a sixtieth of a point a second, from 10 to 11, with both clients following.

## The woodchipper and the portable generator

The two machines a gas can fuels and a button starts are the host's, each a small lane of its own:
[fuel-machines.md](fuel-machines.md).

## The signal servers

A base runs dozens of signal boxes, and the game breaks them on its own timer and on world events: lightning, damage,
triggers, the desk's virus. Three verbs write a box's state -- its break, the virus's typed break and its fix -- and the
script-body gate watches all three by name. A client refuses every one of them through its whole connected session, since
each break is a world event the host's own game makes, and its player's own repair -- the fix the gamemode's repair widget
calls when the minigame succeeds -- goes to the host as an intent, which the host runs on its box when it is broken and
within the player's reach, answering a refusal with its state to that player alone. The widget's points are the shared
balance's, so a client's own credit from the widget is refused and the intent carries what the reward reads (the lol mode
and the solve time): the host pays the repair (15, or 50 in lol mode, nothing for a box broken by damage) and a record under
its own best time (30, or 100) in the same step as the fix, and a repair it refuses pays nothing. The lol mode and the solve
time are the client's report, which the host cannot check: a time under a second settles no record, and the host's best
rides the server row to every peer, so each widget judges a record against the best the host pays from. The repair count
stays the player's; the points total is the host's, its payment counting it. A box is named on the wire by its id, a hash of
its save key, over the live farm (`coop/interactables/server_farm`). The host polls each box's broken and damaged flags, the
repair type its break rolled, and the farm's three totals on the gamemode, broadcasts a change, in pages, at once after a
repair and within a second otherwise, and a client writes the flags and the type and calls the box's own re-skin, which is
notify-free and so repaints without firing the notice a real break fires. The farm, the verbs, the label, the break state
and the repair widget resolve in one engine wrapper (`ue_wrap/devices/serverbox`); the lane beside it owns the wire half --
the pages, the poll, the repair intent and who may author any of it (`coop/interactables/serverbox_sync`).

The settings screen's three repairs of the whole world are the host's: a connected client's calls of
`dish_C::respawnServer`, `ui_settings_C::deleteErrors` and `ui_settings_C::deleteWalls` are cancelled at the script-body
gate and it is told so in one line (`coop/interactables/world_repair`), while a host alone gets the game's own work. A
respawn is not sent as such: the server row and the discs are polled and carry the new boxes under their old keys, and the
host sends the upgrades once after a press `[V]` (`coop/dev/dish_server_drill`, two players and a host alone).

A box also takes up to three physical upgrades, a count of its own that its break dice weigh. A player installs one by using
a held upgrade on the box, which destroys the upgrade, and takes one out with E at the box's upgrade bay, which hands a new
upgrade over; both run on the machine of the player who acted. The two verbs are watched on the box's class at the
script-body gate, and each sends what its body changed: a client sends the host an install or a take-out, naming the box by
its id; the host applies it within the game's own limits, re-meshes the box and sends every box's count, in pages, which
every peer adopts. An op that lost a race goes back to its author with the counts -- a refused install is refunded by an
upgrade the host spawns at the box, a refused take-out's upgrade is removed from its author's hand -- and a joiner gets
every box's count at its world-ready (`coop/interactables/server_upgrade_sync`).
