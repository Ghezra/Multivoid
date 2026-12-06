// ue_wrap/actors/build_piece.h -- buried loot: what lies under the ground that is no prop and not upstream's building
// family (walls, nails, posters and the laid pieces -- a rug, a sticker, a string of lights, a faucet, a candle -- are
// coop/building's). Each is an actor_save_C whose loadData rebuilds it. Game thread.

#pragma once

#include "ue_wrap/actors/save_record.h"

#include <string>
#include <vector>

namespace ue_wrap::build_piece {

// A buried item (dirthole_item_C and its two variants) is loot under the ground: its record carries its item's name and
// class, its life (`time`, `s`) and its grab and show flags; a dirt hole dug over it reveals the item (coop/world/dig_sync).
enum class Kind { None, Buried };

// The kind of a class this file names, by its leaf name ("dirthole_item_C"). None for any other.
Kind KindOfClass(const std::wstring& className);

// The kind of a live actor.
Kind KindOf(void* actor);

// Every live buried item of this world.
void List(std::vector<void*>& out);

// The piece's Aactor_save_C::Key as it stands, without minting one. "" or "None" when it has none.
std::wstring KeyOf(void* piece);

// The piece's own record (getData).
bool Capture(void* piece, save_record::SaveRecord& out);

// A piece of the record's class at its transform and scale, loading the class if nothing has. Null on failure.
void* Spawn(const save_record::SaveRecord& r);

// Hand `r` to the piece (loadData), its key written as the save's own load gives it. `load` governs how the record's
// classes resolve (see save_record::ClassLoad).
bool Apply(void* piece, const save_record::SaveRecord& r, save_record::ClassLoad load);

// A copy that runs nothing of its own: a buried item does not run out its life (the host's ends it). Called on every poll.
void Park(void* piece);

// Destroy the piece.
void DestroyQuiet(void* piece);

}  // namespace ue_wrap::build_piece
