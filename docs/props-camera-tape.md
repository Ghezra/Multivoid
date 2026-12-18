# The printer camera and the tape

A printed photo shows the host's picture on every peer and a client's print is filed in the host's save; a tape's repair
of a prop is the host's. The identity, birth and drop of the props themselves are on [props.md](props.md).

## What the game does

A camera's click (`prop_digcam_C`'s left click, or its action 4, through its own arrow) calls the gamemode's `photo`,
which captures the view and, two frames on, appends the picture (a JPEG, 100 to 112 KB on the rig) to the save object's
`photos`, the laptop's gallery. The printer camera (`prop_digcam_print_C`, which inherits it) has `canPrint` set: its
`makePhoto`, 0.2 s on, takes a paper (`prop_notebook_paper_C`) from the pocket through `checkPaper`, copies the
gallery's last picture into `photos_phys` at the same index, and pockets a `prop_photo_C` whose `index` names it; the
photo's `loadImage` shows `photos_phys[index]`, and its record saves only the index. Without a paper it says so. The
index is a save's own: a photo that crossed showed the receiver's picture of that index, or none.

The office tape (`prop_officetape_C`), in the hand, keeps the prop its holder looks at in `prop`; its left click sets
that prop's `health` (on its `comp_physicsImpact_C`) to its full (`damageData.health`), takes one of its `uses`, plays
its `audio` and goes at none, or says the prop is fine when it is at full. The tape saves no record, so its uses live on
the hand's actor alone. A prop's health is the host's (`coop/props/prop_damage_gate`).

Both are used from the hand, and an item in a hand is no world prop: it has no element id (`coop/player/hand_item`).
The host judges the hand by the hand lane's announce of its class.

## How it works

The camera (`coop/props/photo_sync`), a two-phase grant: a client's `makePhoto` is cancelled and asked of the host
(`PhotoAsk`), its paper left in its pocket. The host judges the ask per sender, in an `IntentQueue` at one print a
second (alive, a printer camera in its hand), and answers (`PhotoGrant`): granted, it holds a filing for that ask alone;
refused, it says why once per interval and plays the refusal cue for the asker. Granted, the client's own `checkPaper`
takes the paper and its capture goes to the host (`PhotoImage` op 1, the ask's number as its id), in parts of 50 KB on
chunked blobs; with no paper the game's own `makePhoto` runs for its hint. The host files a granted capture in its own
gallery, so its later prints never take that index, writes it to `photos_phys` (`ue_wrap/actors/photo_store`) and sends
it to every client naming the printer (op 2); a capture it never granted is dropped. Every picture the host's photo
copies load while a client is connected goes to every client with its index. A client writes a picture at the host's
index and has every photo copy of it load again; the printer spawns its photo there and pockets it. The host's own
capture appends to its gallery at once and its `makePhoto` prints the gallery's last entry 0.2 s later, so a client's
print that arrives in between waits 0.6 s; filed there, it would be printed as the host's. Nothing announces the end of
the host's latent `makePhoto`, so that wait is a bound, read only while a print waits.

The office tape's repair is upstream's `PropTape` family of `prop_act` (`coop/props/prop_act_tape`, with the prop's
health as the `PropHealth` aspect, `coop/props/prop_act_health`); the fork's own tape lane gave way to it in the
2026-12-17 merge, and its drill is upstream's `prop_tape_drill`.

## Who owns what

| State | Owner | How it crosses |
|---|---|---|
| a printed photo's picture | the host's save | each picture sent once to every client, and every one to a joiner |
| a client's print | the host | asked; granted, its capture filed by the host and the photo pocketed by the printer |
| the paper a print takes | the printer | taken only after the host's grant |
| the gallery a capture appends to | each machine | a client's print is also appended to the host's |
| a prop's health under the tape | the host | a client's click asked; each repair's result sent to every client |
| the tape's uses | its holder's hand | none: the game keeps them on the hand's actor alone |

## Wire messages

| Kind | Direction | Carries |
|---|---|---|
| `PhotoAsk` | a client to the host | the ask's number |
| `PhotoGrant` | the host to the asker | granted, refused, or filed at the host's index (`kPhotoFiled`) |
| the object-content lane's photo kind (7) | a client to the host; the host to every other client, and to a joiner | a granted capture keyed by its slot and ask; a filed picture keyed by its index |

## Late join

A joiner loads the host's world as the host serialized it live, pictures included; a picture filed after that, inside
the join, would be missing, so the host's connect replay sends the joiner every printed picture in its save.

## Measured

MEASURED_PLACEHOLDER

## Known limits

The flash and the shutter sound are the taker's alone. A client's gallery keeps only its own captures, and the host's
laptop shows a client's print only after its next load. The digital camera (`prop_digcam_C`) prints nothing, so its
captures stay with the taker's laptop. Every picture of the host's save goes to each joiner, about 100 KB each. A
photo's record carries its index as the client's drop sends it.

## Code map

| Concept | Files |
|---|---|
| the camera and the photo | `coop/props/photo_sync`, `ue_wrap/actors/photo_store` |
| the tape (upstream's) | `coop/props/prop_act_tape`, `coop/props/prop_act_health` |
| the refusal cue | `coop/props/hand_verb_deny` |
| the drill | `coop/dev/photo_tape_drill*`, `config_registry_rows_dev_photo_tape.inc` |
