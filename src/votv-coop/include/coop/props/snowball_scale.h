// coop/props/snowball_scale.h -- a rolling snowball's size, the host's on every copy.
//
// A prop_snowballRoll_C grows by its own hit, rolling on snow, and shrinks by its action 4 off the ground; a prop's
// scale reaches a client only with its birth, a join or a drop, so a client's copy kept the size it was born with.
// Here the host sends the size (SnowballScale) after each run of either that changed it, at most every 200 ms per
// snowball and always its last; a client sets it on its copy. A client's own hit (its copy rolls only as the host's
// stream moves it, or under its own drive) leaves the size where it was: the hit's spin still runs. Game thread.
#pragma once

#include <cstdint>

namespace coop::net { class Session; struct SnowballScalePayload; }

namespace coop::snowball_scale {

void Install(coop::net::Session* session);

// HOST: the sizes that changed, out to every client.
void Tick();

// CLIENT: the host's size for one snowball.
void OnScale(const coop::net::SnowballScalePayload& p);

void OnDisconnect();

}  // namespace coop::snowball_scale
