// coop/world/act_sounds.h -- the sounds a player's own act makes that the game plays to that player alone.
//
// A tool's use, a hurt or burning body, a mined vein, an ATV's repair and a safe's dial are GameplayStatics::PlaySound2D
// calls: the game is made for one player, so they have no place and nobody else hears them. Each row names one: the class
// that plays it, the sound, and the volume and pitch its script passes. The sound relay (coop/world/sound_relay) sends a
// row's sound from the machine whose player made it, placed at the device or the body, and the sound table
// (coop/world/sound_catalog) carries every row. The maker keeps the game's own 2D sound. A sound every copy of a device
// plays (a replayed press) is no row's: its lane places it with sound_relay::ScopedSuppress2D. Game thread.

#pragma once

#include <cstddef>

namespace coop::act_sounds {

struct Row {
    const wchar_t* cls;    // the class whose script plays it, a subclass's too; nullptr: any item in the player's hand
    const wchar_t* path;   // the sound's object path
    float          volumeMin, volumeMax;
    float          pitchMin, pitchMax;
};

const Row* Rows(size_t& count);

// The row of `sound` as `source` plays it; nullptr for none. `held`: `source` is the item in this player's hand, whose
// rows are asked first. mainPlayer_C's rows are the player's own body's: a puppet is that class too, so the caller checks.
const Row* Match(void* source, void* sound, bool held);

// The body's rows, told from a device's.
bool IsBody(const Row& row);

// [dev] The drill's red arm (act_sound_off): no act is sent, and a press the host runs for a client sounds 2D on the host.
bool Off();

}  // namespace coop::act_sounds
