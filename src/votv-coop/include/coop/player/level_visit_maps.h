// coop/player/level_visit_maps.h -- the maps coop/player/level_visit loads in place below the world, and what each needs.
//
// Three kinds. A clip map (sl_backroomsObsolete, untitled_untitled, untitled_219) is where the game's clip drops a player;
// its End is the player's death there, and the usual revive brings it back. A dimension (sl_place, sl_woid, sl_poopDim,
// sl_goop, sl_alexpdim) is where a world object sends a player through lib_C::loadLevel; in the game the trip ends with
// the game closing itself (lib_C::End, QuitGame) or the player quitting, and the next launch continues from the save the
// trip made before it left. In a session a dimension's end puts the player back where it set off,
// as do the pause menu's quit and a death there. sl_goop and sl_poopDim have no way out in the game (the player quits or
// dies, and continues from the trip's save), so a visit there ends by itself after five minutes, as the backrooms' own
// clock ends a visit there. The caves (sl_caves, a Cave) are entered through lib_C::Load Level as Sub Area, which sets
// the sub-area and then calls loadLevel: one shared cave, its sleep handled by coop/player/level_visit_cave.

#pragma once
#include "ue_wrap/core/types.h"

#include <cstdint>
#include <string>
#include <vector>

namespace ue_wrap::script_gate { struct Call; }

namespace coop::level_visit_maps {

bool Teleport(void* player, const ue_wrap::FVector& at);
bool Possess(void* pc, void* pawn);
ue_wrap::FVector TakePlacedPlayer(void* me, void* level);
bool AnswerNo(const ue_wrap::script_gate::Call& call);

enum class Kind : uint8_t { Clip, Dimension, Cave };

// Where a visited map is put: far below the world, where nothing of the world reaches.
inline constexpr float kOriginZ = -60000.f;

struct Spec {
    const wchar_t* name;
    Kind kind;
    const wchar_t* pass;  // the string the clip writes to the game instance's NewVar_6 for this map, which it checks; or null
    uint32_t limitSec;    // a visit there ends by itself after this long (0: the map's own end)
};

// The map's entry, by its level name (case-insensitive), or null for a map level_visit does not take.
const Spec* Find(const std::wstring& level);

// The copies of the world's own systems a map carries, in the loaded `level`: its day-night cycle stops ticking (its tick
// runs the world's time and scheduled events, which would run twice), and its ATV family and map board are removed (the
// ATV lane counts one ATV).
void HoldCycleTick(void* level);
void RemoveWorldDuplicates(void* level);

// A grappling hook down in the visited map (below `floorZ`), for untitled_untitled's hook check: the world's own hooks
// are found by that check too once the map is loaded in place, and only one in the map is the player's.
bool HookInMap(float floorZ);

// Every live actor whose outer is `level` (the actor classes only). Game thread.
std::vector<void*> LevelActors(void* level);

// The game instance's sub-area and objects flag as the main world holds them (None, false): the cave's entrance sets
// them for the travel it no longer makes. Game thread.
void ClearSubArea();

// The events the visited `level` raised (its script calls lib_C::setEvent(true) on itself), ended as the game ends one.
void EndLevelEvents(void* level);

// The player's own fall rescue: its tick wakes a ragdoll below Z -5000 and sends it to its spawn unless its
// deactivateHeightRagdoll is set. Every visited map lies below that, so the flag is set on this machine's player `me`
// for the visit (Hold) and its old value put back after (Release). Game thread.
void HoldFallRescue(void* me);
void ReleaseFallRescue(void* me);

}  // namespace coop::level_visit_maps
