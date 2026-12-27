> ⚠️ **Experimental fork build**
>
> This is an **experimental** build of Multivoid from the [Ghezra/Multivoid](https://github.com/Ghezra/Multivoid) fork. It carries features and fixes that are not in the official Multivoid releases yet. Expect rough edges, and back up your saves.
>
> - **Bugs and issues with this build:** report them at <https://github.com/Ghezra/Multivoid/issues>, not on the upstream Multivoid tracker.
> - **Support:** pelmentor runs the connect servers (the server browser and the master server), so go to them for connection and server help.
> - **Where this is going:** every feature in this build is meant to be merged into upstream Multivoid eventually. Once it lands there, you can switch back to the official releases.
>
> Every player in a game needs this same build: a fork build and an official build can't share a game.
>
> **Master server and relay starts on** in this build, so the server list, join codes and the relay work at once. To keep Multivoid from contacting any server, turn off **Settings > Multiplayer: Connection > Master server and relay**.
>
> ### Moving over from the official build
>
> This build lives in a mod folder of its own, so it starts with a new player identity and no stored players. To keep yours, copy them across from your official install **with the game closed**.
>
> **Finding the folders.** The *official folder* is the official Multivoid install's mod folder, and the *fork folder* is this build's. Each is the `Multivoid` folder that holds `dlls\main.dll`:
> - Under r2modman, use **Settings → Browse profile folder** and look in the profile's mods.
> - For a manual install, it is `WindowsNoEditor\VotV\Binaries\Win64\Mods\Multivoid`.
>
> Launch this build once first so its folder exists, then close the game.
>
> **Every player: your player key**
> 1. In the official folder, copy `multivoid_identity.key`. If you also have one named `multivoid_identity_<code>.key`, copy that too.
> 2. Paste it into the fork folder, replacing the one this build made.
>
> Your key is what hosts know you by: it is how they hand your inventory, vitals and spot back when you join. It only works on the same PC and Windows account. A copy taken to another PC is set aside there, and that PC gets a new identity.
>
> **Hosts: your players' saved profiles**
> 1. In the official folder, copy the whole `coop_players` folder. It holds every player's inventory, vitals and spot for each of your saves, stored under their player keys.
> 2. Paste it into the fork folder.
>
> Players who copied their key will then get their things back when they join your game. A player who didn't will join as a new player.
>
> **Going back.** Copy the same files the other way: the fork folder's `coop_players` (hosts) and your key go back into the official folder. Otherwise the official build picks up where you left it, without anything gained in fork games.

