// coop/world/water_sound.h -- a bucket's and the water devices' own sounds come from where they are.
//
// The game plays the splash, wade and pour sounds of a bucket, a sink, a sponge, a watering can and the other water
// items as 2D sounds (PlaySound2D), heard at one level anywhere: alone, the player making them stands beside them. In a
// session the same verb runs on every machine, so another player's spill sounded in everyone's ears wherever they were
// (Ghezra/Multivoid issue 101). Here such a call plays at the item's place with the game's own world envelope
// (att_default, the one its pickup and its other bucket sounds pass); the item in this player's own hand keeps the game's 2D
// sound.
#pragma once

#include <cstdint>

namespace coop::net { class Session; }

namespace coop::water_sound {

// Installs the pre hook on PlaySound2D, armed for the session. Game thread.
void Install(coop::net::Session* session);

// [dev] The 2D water sounds played at their item's place instead, and those left 2D in this player's hand.
struct Counts {
    uint32_t placed = 0;
    uint32_t inHand = 0;
};
Counts GetCounts();

}  // namespace coop::water_sound
