// ue_wrap/actors/build_piece.h -- what a player lays that stays and is not upstream's building family (walls, nails and
// posters are coop/building's). Each is an actor_save_C whose loadData rebuilds it. Game thread.

#pragma once

#include "ue_wrap/actors/save_record.h"

#include <string>
#include <vector>

namespace ue_wrap::build_piece {

// A rug on the floor (rug_C, rug_c_C the custom one) is what a held rug's put leaves; its record carries its type, skin,
// name and custom picture file, and its action 7 takes it back into the hand. A sticker (sticker_C) is what a sticker
// sheet's press leaves on what it hit: its record carries its picture's name (strings[0]) and the key of the actor it
// is stuck to (names[0], attachto), which the save's load attaches it to. A string of Christmas lights (xmaslight_C) is
// what a held spool's clicks lay, point by point, until its right click finishes it: its record carries the points
// (vectors[0]), whose load lays them again, and its action 7 takes it back into the hand. Its colours and blink are its
// own tick's, on each machine. A faucet (faucet_C) is what a faucet kit's use leaves on the ground above water: its
// record carries its tap (`active`, bools[0]) and its hose's key (names[0]), and its action 7 takes it back up as the
// kit, with a short hose's coil.
// A buried item (dirthole_item_C and its two variants) is loot under the ground: its record carries its item's name and
// class, its life (`time`, `s`) and its grab and show flags; a dirt hole dug over it reveals the item (coop/world/dig_sync).
// A candle (candle_C) is what a held candle's put leaves standing: its record carries its colour (`type`) and what is left
// of its burn (`time`), which each copy's own tick burns down; any use takes it back into the hand as the candle item.
enum class Kind { None, Rug, Sticker, Lights, Faucet, Buried, Candle };

// The kind of a class this file names, by its leaf name ("rug_C"). None for any other.
Kind KindOfClass(const std::wstring& className);

// The kind of a live actor.
Kind KindOf(void* actor);

// Every live piece of this world, of every class a loaded class lists. A string of lights still being laid is not one
// until it is finished: its holder's clicks are adding points to it.
void List(std::vector<void*>& out);

// The piece's Aactor_save_C::Key as it stands, without minting one. "" or "None" when it has none.
std::wstring KeyOf(void* piece);

// The piece's own record (getData). A string of lights' record also carries its `nolight` (a last bools group of one),
// which the game's own save does not: a spool without lights lays a string that has none. A faucet's tap and hose key
// are left out (off, None): the appliance lane carries the tap and the hose lane the tie, so the record is its place.
bool Capture(void* piece, save_record::SaveRecord& out);

// A piece of the record's class at its transform and scale, loading the class if nothing has. Null on failure.
void* Spawn(const save_record::SaveRecord& r);

// Hand `r` to the piece (loadData). A sticker is attached to `endA`, the actor it is stuck to; a rug is painted again. A
// string of lights is laid from the record once, on the string just made: its load adds every point again, so a finished
// one is left as it is. A faucet keeps the tap and the hose key it has. `endB` is unused.
// `load` governs how the record's classes resolve (see save_record::ClassLoad).
bool Apply(void* piece, const save_record::SaveRecord& r, void* endA, void* endB, save_record::ClassLoad load);

// A sticker's one key (names[0]), the actor it is stuck to, in `a` (`b` empty); false when the record does not carry it.
bool NailKeys(const save_record::SaveRecord& r, std::wstring& a, std::wstring& b);

// A copy that runs nothing of its own: a buried item does not run out its life (the host's ends it). Called on every poll.
void Park(void* piece);

// Destroy the piece.
void DestroyQuiet(void* piece);

}  // namespace ue_wrap::build_piece
