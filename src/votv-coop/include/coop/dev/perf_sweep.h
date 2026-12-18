// coop/dev/perf_sweep.h -- [dev] the frame rate and the traffic of a session as its world fills with props and
// creatures.
//
// VOTVCOOP_PERF_SWEEP=idle: every peer samples alone. VOTVCOOP_PERF_SWEEP=all: the host also spawns, once the session
// has its peers: a baseline, then the props of VOTVCOOP_PERF_CLASSES (a file, one class per line, a creature's line
// starting with `*`) twenty classes at a time every kGroupMs, then the creatures one class at a time every kNpcMs
// 40 m off, all kept, then a hold with everything standing. Each peer logs once a second (`[SWEEP]`): its frames that
// second, the mean and worst frame, the host and local element counts, its wire bytes out and in, and the phase it is
// in; the host also logs each group's classes (`[SWEEP] group`). Every 10 s each peer also logs the reliable kinds and
// stream types it spent the most wire bytes on, by their numbers. The second's line also carries `rtt=`: each of slots 0-3's
// round trip as this peer's link reports it (-1: none). VOTVCOOP_PERF_EVENTS (event_trigger rows by name, comma-separated)
// fires each after the creatures, one per VOTVCOOP_PERF_EVENT_MS (60 s), as the phase `ev_<name>`.
#pragma once

namespace coop::net {
class Session;
}

namespace coop::dev::perf_sweep {

// Every pump tick. A latched read when the env is unset. Game thread.
void Tick(coop::net::Session* session);

}  // namespace coop::dev::perf_sweep
