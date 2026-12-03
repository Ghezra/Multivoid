# Fuel machines

## Purpose

The machines a gas can fuels and a button starts: the woodchipper and the portable generator. Each keeps its fuel and its
on/off in its own record and burns fuel in its own tick, so each ran on every copy for itself; the host's copy is now the
machine, and a client's pour and press are asked of it. The base's own generator (`generator_C`, no fuel) is the power
grid's, in [devices.md](devices.md).

## The woodchipper

A woodchipper keeps its fuel (0 to 100) and whether it is on. A gas can fills it through its `gascanFuel`, its button
flips it on or off, its own tick burns fuel while it runs and switches it off at 0, and a prop that enters its intake
box is destroyed and chipped into a garbage clump. Each of those ran only on the copy it happened on, so a client's pour
or press never reached the host, whose copy the save keeps, and a host's never reached a client `[V]`. The host's copy is
now the machine (`coop/interactables/woodchipper_sync`, `coop/interactables/woodchipper_gate`):

- A client's copy is refused its tick and its intake at the script gate, as the foods' and the plants' ticks are; the
  host's copy eats, destroys the prop through the prop destroy path and drops the clump `[?]`. A client's held or thrown
  prop is a host copy its drive keeps unsimulated, which `canChip` refuses; at the overlap's resume the host sets it
  simulating while the chipper is on, idle and fuelled, and the chipper takes it `[V]`; a refused copy is set back `[?]`.
- Every change of the host's chipper is announced by the game's own `checkActive`, and by the button's body for a press
  at fuel 0, so a watch on each sends the chipper's fuel and on/off at once, one message per changed chipper per tick. The
  burn is the one thing nothing announces: while a chipper's fuel moves it is read and sent once a second. A client
  writes both onto its copy and, when the on/off changed, runs the game's own `checkActive` on it, so the copy's motor and
  its sounds start as in single player `[?]`; a state for a chipper it has not resolved yet is held, the newest per key,
  and the held keys are retried when the prop index moves.
- A client's pour runs on its copy as the game wrote it (its can drains and sounds), and the fuel the copy gained is
  sent to the host; its press of the button is refused on the copy and sent as the state it wanted. The host judges each
  (the sender's world, the chipper by key and class, a living sender, its reach, a bounded queue and rate, the gas can
  in the sender's hand and the room in the tank for a pour, the state wanted for a press), adds the fuel it has room for
  and runs `checkActive`, or runs the game's own press with the sender's puppet as the player, inside the requester
  feedback scope, and answers a refused intent with the state, to the sender alone, whenever it can name the chipper (a
  key that names none has no state to send). A client can refill a chipper to full on demand, at the intent budget of
  four a second; it cannot overfill it, and no gas can drains but the one in the client's own hand `[?]`. A gas can is
  any class of the plain can's line (big, full, mini, funny), in the hand or carried by the grab; a can whose class
  the host has never loaded (one in no world it holds) is refused, since a host never loads a class a client names
  `[?]`.
- At a joiner's ready edge the host sends which chippers are on; their fuel comes with the prop records, and the prop a
  chipper took or left is the ordinary prop state, no flip pending. A mid-chip chipper shows no chip animation or sound `[?]`.

`[?]` until the drills run (`autotest_woodchipper.cpp`, the `woodchipper_drill` row; `autotest_chipper_feed.cpp`, the flip).

## The portable generator

`prop_generatorP_C` keeps its fuel and `isActive` in its record; a can fills it (`gascanFuel`, or one lying in its fuel box;
both end in `fuelup`), action 8 runs `tryActivate`, `activateOutlets` powers its two sockets and runs at every on/off
change, and its tick burns `fuel` by the frame's seconds over 40 while it runs. Each copy ran its own, so a client's pour or
start never reached the host (Trello #50) `[V]`.

Now (`coop/interactables/generator_sync`, the client's gate `generator_gate`, the engine access `ue_wrap/actors/generator_portable`):

- **The client** pours as the game wrote it, on its copy, and asks the host for what its copy gained (`GeneratorIntent`); its
  press and a can lying in the fuel box are refused at the script gate, and the press is asked as the state wanted. Its copy
  keeps its own tick: every copy burns from the same fuel and the same switch on its own world's time step, so no stream
  of fuel is owed it, and each event below restores it.
- **The host** queues a sender's intents at a bounded rate and judges them: the key and class, a living sender in reach (it
  waits while the host has no body for the sender), and for a pour the can in the hand or carried, and the room in the tank.
  What bounds the pour is what the host holds of the can. A can carried by the grab is a prop the host has its own copy of,
  and a pour is bounded by that copy's `amount`, which trails a drain or a refill the client's own game made until the prop
  record follows. A can in the hand is the holder's own: the host holds no number of a held item's own (the held-item
  problem), so a held can's pour is bounded by the tank's room alone, as MTA takes a client's reported
  ammo as sent after a weapon-type match (`CPlayerPuresyncPacket.cpp:268-276`). A refusal is answered to its sender with the
  host's state, which sets its copy back (MTA answers every failed vehicle request, `CGame.cpp:3042`).
- **The host's changes are announced, not read**: `activateOutlets` (a press, the burn's switch-off at fuel 0, the
  begin-play) and `fuelup` (a player's pour, a can in the fuel box) are watched at the script gate and send the generator's
  state to every client when they run (`GeneratorState`). A running generator's state is sent again at each edge of the host's
  world time step (its sleep speeding the world up, and its end), because the burn runs on the world's own step and a
  client's world stays at 1. Nothing is read or resent on a timer. The class's own save record is not carried by the generic
  prop record (`DeclareClassOwnedElsewhere`): this lane judges the fuel and the switch.
- **A joiner** is sent every generator's state at its ready edge, which carries what changed after its world was cut.
- **A state for a generator the copy has not bound yet** is held, the newest per key, and applied when the prop lane resolves
  the key.

`[?]` The drill `generator_drill=1` (`coop/dev/generator_drill`; the host's own count of each intent done or refused,
`generator_sync::ReadForDrill`, decides each leg): a client's pour of a plain can in its hand rises the host's fuel once by the
pour (g1), its press is refused on its copy and the host's generator runs (g2), a pour from a big can it carries by the grab is
taken (g3), and a joiner reads the host's switch, changed after its world was cut, from the join's state (g4); `rig: VERDICT
generator`. Its reds are the host's `generator_judge_off` (g1), `generator_carried_bound_off` (g3b, a pour from a carried can the host has drained), `gascan_exact_class` (g3b) and `generator_join_off` (g4).

A gas can is any class of the can's line (`prop_gascan_C` and its big, full, mini and funny cans, which the game's own
fuelling casts take), in the hotbar hand or carried by the grab, as a big can is: the generator's, the woodchipper's and the
ATV's judges ask both through one check (`hand_item::SenderHasGasCan`: `HeldClassIsA` or `remote_prop::CarriesClassA`); the row
`gascan_exact_class` turns all three back to the plain can in the hand alone. Before it a client's pour from a carried big can
was refused as "no gas can in the hand".
