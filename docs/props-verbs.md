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

A honey take angers the hive, and its wasp swarm (`waspSwarm_C`) is the host's. At a client's commit the host sends a swarm
from its hive for a minute; the host's own take sends the game's, caught at its spawn with the bee box as its source
(`coop/creatures/npc_world_enum`). Either crosses as a world actor every peer mirrors. The asker's replay runs the same body,
which sends a swarm on its copy too: the replay destroys any swarm born inside it, so the asker has the host's one.

Both props carry a state kind (`coop/props/prop_act_state`): the chest's key, open and gold bits, the hive's bees and full
bits and its honey. Every change of such a prop (a verb, the key's touch, the host's own play, a roll that moves the honey by
ten) is sent to every client when it differs from what they were last told (`PropActState`, the family's own bytes), and a client writes
it through the family's own `write`: a live open runs the chest's own `open()`, a joiner's open chest is written open. The
fields the state owns of each class's save record are declared owned on every peer (`coop/props/prop_record_claims`), so no
record writes them. A refusal the host decides reaches the asker as a hint with the line and the game's refusal cue, sent ahead of the reply; the asker's own chat line shows only when that hint did not come.

## The fork's ported families

Ghezra/Multivoid carried about forty more props on a lane of its own (#312-#349), with its own judge and a 250 ms host sweep
of every swept prop. They are prop_act families now, each a file of `coop/props/` with an entry in the registry, a byte from
201 on (clear of upstream's) and, where the prop keeps state, a state kind from 201 on whose six bytes (`prop_act_kit`) are
the prop's class in its family's list, a flags byte and an int32. No sweep reads them: the host's bodies that move a state
are watched and tell it, and a joiner takes it in the snapshot.

- **Curio** (`prop_act_curio`, 201, HostRun): a wasp nest woken by `hitted` and put out in water; an arir crate's first use
  (its alarm and an Ariral slapper, run by the host without the use's player parts, ended at its ten seconds, the one timed
  read, of the few crates alarmed); an arir lamp's slide, a rune's grab and lights, a dodecahedron's waking; an obelisk's
  waking at a step into its box and its freeing by a hook's pull past 350; a sky piece's capture, a water toy's flight; a
  sauce's pour, a varg's coal and water, a furfur altar's slots and waking (the host's bodies alone); a ritual knife's blood.
- **Critter** (`prop_act_critter`, 202, HostRun): a duck's hops and quacks (counted on the host, quacked on every copy), a
  llama's scare, a dream plush's evil and its sphere (each machine's own player), a motion light, an argm's take, a radiant
  argem's and an unwise arir's feeds and slaps, a fillable pot's dirt, an Arg2's size, a vaccine's `used`.
- **Stock** (`prop_act_stock`, 203, HostRun): a scuba mask's tank, a brick stack's bricks, a toilet roll's sheets (the host
  action family's verbs, `prop_act_hostact`), a compost bucket's level (eaten on the host alone; its harvest the used-on
  family's), a copper wire's uses, a Firetank gas tank's fuel, a disc box's list, a pumpkin pie's and a shrimp bowl's counts,
  a gamer yogurt, a librarian candle's light and a pizza's lid and slices.
- **Gadget** (`prop_act_gadget`, 204, HostRun, a wanted state): a camcorder tripod's angles (each turn asked as the angles
  it leaves) and a table clock's alarm (its menu's setting and its switch); and a Lambert's heal, kept to each machine's
  own player.
- **Consume** (`prop_act_consume`, 205, AtCommit): a client's own use that feeds or hands it something and spends a count:
  a vaccine's shot, a pizza's bite, a pie's slice, a shrimp, a gamer yogurt, a disc box's take and put, a gas can's fill
  from a Firetank tank. The asker's copy replays the use and commits whether the count moved; the host spends it.
- **Touch** (`prop_act_touch`, 206, HostRun): a spatula's flip, a Tio's hit, a spooky pumpkin's take, a food's slice, a
  safe's opening; and the host's bodies a client's copy never runs (a dirty jar's wash, a soft physgun's tick and charge,
  an IGP's and a gravity gun's microwave, a gray boar's drive and punch, a popcorn bag's pops, the time clock's speed).
- **Shot** (`prop_act_shot`, 207, HostRun, 50 m): a cookinator's, a zero-g gun's and a disintegrator's shot, a goose's
  break and its hundred Rufus.
- **Self** (`prop_act_self`, 208, HostRun): a verb whose target is the asker's own player (the judge reads a Player target
  as its puppet's body and refuses one naming another): a bunny egg's last bite, an eaten banana's or food box's leftover,
  the car keys' alarm (every other peer's car sounds by an event cue), a rune altar's check.

The oil lamp's fuel rides the switch family's state (`prop_act_switch`, six bytes for `prop_lamp_C`); the wire switch is
wire_sync's; a balloon tied to a nail is building_nail's.

## Who owns what

| State | Owner |
|---|---|
| a chest's `hasKey`, `opened`, `hasGold` and a hive's `hasBees`, `full`, `honey` | the host; the state kind is their only writer on every peer |
| a hive reserved for a grant | the host, until its holder commits, aborts or leaves |
| the item a grant takes (the bees, the jar) | its holder's hand, spent on the host at the commit |
| a ported family's state (a count, a flag, an angle, an alarm) | the host; the family's state kind is its writer on every client |
| a Consume prop reserved for a grant | the host, until its holder commits, aborts or leaves |

## Wire messages

| Kind | Direction | Carries |
|---|---|---|
| `PropActRequest` | a client to the host | family 12 or 13, the prop's element id, the op in the first byte of the verb word (1 open, 2 gold, 3 bees, 4 honey); a ported family's byte (201..208), its op and the op's argument bytes |
| `PropActReply`, `PropActCommit` | the host to the asker, the asker to the host | prop_act's own: granted or a reason (one is `Dead`), and the hive's commit |
| `PropActState` | the host to all, or to one asker | the prop's element id, its family's kind, its own bytes of state (at most 200: the chest's one byte of flags, the hive's flags and honey), and whether it is a joiner's snapshot |

## Late join

At a joiner's world-ready edge the host sends every live chest and hive (`join` set), and the joiner's copies write them
with no transition played; a state for a copy not bound yet is held, the newest per prop, and written at its bind, and
dropped at a world change. A prop the host expresses after the world is ready with a state past its class's default is
told once. A joiner that arrives while a client holds a hive grant receives the state before the commit; the commit's
change then reaches it live.

## Known limits

- A hive's `full` is not in its save record; a loaded hive is full again only by its rolls.
- The chest sets `hasGold` when its lid timeline ends (`op__FinishedFunc`); the chest family watches that end on the host, so
  the gold reaches every copy as a state and not only by the copy running the same timeline `[?]`.
- Not yet measured on the rig `[?]`: the chest and hive drill (`coop/dev/prop_act_verb_drill`) is the proof.
- The ported families' save-record fields are not declared owned (`prop_record_claims`): a joiner's snapshot is their
  writer, after its records `[?]`.

## Code map

| What | Where |
|---|---|
| the front end: queue, judge, reservations, HostRun and AtCommit applies | `coop/props/prop_act_host`, `prop_act_judge`, `prop_act_families` |
| the state engine: told states, snapshot, held states, births | `coop/props/prop_act_state` |
| the chest family | `coop/props/prop_act_chest.cpp` |
| the hive family | `coop/props/prop_act_hive.cpp` |
| the arir crate family (its alarm is the host's, its user leg the presser's) | `coop/props/prop_act_crate.cpp` |
| the drill | `coop/dev/prop_act_verb_drill*.cpp` and its reds |
| the ported families and what they share | `coop/props/prop_act_curio`, `_critter`, `_stock`, `_gadget`, `_consume`, `_touch`, `_shot`, `_self`, `prop_act_kit` |
| their drill | `coop/dev/prop_act_port_drill*.cpp` and its reds (`config_registry_rows_dev_prop_act_port.inc`) |
