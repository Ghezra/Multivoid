// coop/requester_feedback/refusal_line.h -- a refused ask told to its asker, for a lane that judges its own asks.
//
// The asker reads the line in the game's own hint, with the deny sound, said on its screen by the scope of its slot, as
// coop/props/prop_act_lines tells a refused prop act. One line each 5 s for a slot, so a tool held down is not a wall of hints.
// Host, game thread.

#pragma once

#include <cstdint>

namespace coop::net { class Session; }

namespace coop::refusal_line {

// `line` is UTF-8, in the host's language (l10n::T); null tells nothing.
void Tell(coop::net::Session& session, uint8_t slot, const char* line);

}  // namespace coop::refusal_line
