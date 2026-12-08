// coop/dev/hang_watch.h -- [dev] VOTVCOOP_HANG_WATCH=1: a stopped game thread's stack, said in the log.
//
// The game thread beats each pump. A watcher thread that sees no beat for 8 s suspends the game thread, unwinds its
// stack (RtlVirtualUnwind, no allocation while it is held), resumes it and logs each frame as module+offset; again at
// 20 s and 45 s of the same stop, so a loop shows as moving frames and a wait as the same ones. Its red,
// VOTVCOOP_HANG_WATCH_RED_S=N: the game thread sleeps 12 s once, N s after its first beat. TEST-ONLY.

#pragma once

namespace coop::dev::hang_watch {

// Game thread, each pump: the beat (and, the first time with the row on, the watcher's start). A bool read when off.
void Beat();

}  // namespace coop::dev::hang_watch
