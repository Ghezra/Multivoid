// coop/props/prop_act_color.h -- the colour a player picks for a glowstick or a wind machine, on the prop-verb lane.
//
// The game's picker calls the prop's intComs_applyColor, which repaints that copy alone. A client's pick is asked of the host,
// which runs it on its own copy; the colour is an aspect of the element (coop/props/prop_act_state), told to every peer, to a
// joiner, and held for a copy not bound yet. A kerfur's colour is coop/props/prop_act_kerfur_colour's. Game thread.

#pragma once

namespace coop::prop_act_color {

// HOST: `actor`'s colour to every peer, when it is a coloured one with an element id.
void HostAnnounce(void* actor);

}  // namespace coop::prop_act_color
