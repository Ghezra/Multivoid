// coop/dev/prop_sweep_verify.h -- [dev] every prop class's copies checked on every player.
//
// VOTVCOOP_PROP_VERIFY names a file of prop classes, one a line (lines starting `#` or `*` skipped);
// VOTVCOOP_PROP_VERIFY_FIRST and VOTVCOOP_PROP_VERIFY_COUNT take a stretch of it, VOTVCOOP_PROP_VERIFY_GROUP the group
// size (20). With slots 1 and 2 in, the host spawns a group on a grid in front of slot 1's puppet and names its element
// ids in chat; 10 s on every peer logs each copy (its class, place and physics flags, or that it is missing); slot 1
// takes the group's turn class into its hand and throws it, and every peer logs it again once it rests; then the host
// destroys the group and moves on. The rig's sweep reader compares the peers. Game thread.
#pragma once

namespace coop::net { class Session; }

namespace coop::dev::prop_sweep_verify {

// Every pump tick; a latched read when the env is unset.
void Tick(coop::net::Session* session);

}  // namespace coop::dev::prop_sweep_verify
