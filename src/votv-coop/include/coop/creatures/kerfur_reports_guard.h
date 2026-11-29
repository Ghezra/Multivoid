// coop/creatures/kerfur_reports_guard.h -- an Omega's get-reports walks the dishes once, on the host alone.
//
// Get-reports (`state` 4) takes the asker's disc in `move` and starts `doTask`, a chain that walks to each of the day's
// dishes and, as each dish's montage completes, adds its report to the disc and spends one of its read-writes; done,
// it walks back to its player and tosses the disc. A client's copy, whose state and disc follow the host's, ran all of
// it as well: its idle walk's failures call `move` many times a second, and each, in get-reports with a disc, cleared
// the done dishes and restarted the chain. Standing where the host's Omega stands, the copy read the dishes again and
// again, then tossed its own short disc at the client. Now:
//   HOST   -- a `move` that would restart get-reports while this Omega's chain runs is refused; the running chain goes on.
//   CLIENT -- its copy's `doTask`, get-reports `move` (which takes the held disc) and disc toss are refused: the host's
//             Omega does the task and tosses the one disc, which the prop lanes carry.
// Game thread.

#pragma once

namespace coop::net {
class Session;
}

namespace coop::kerfur_reports_guard {

void Install(coop::net::Session* session);
void Tick();
void OnDisconnect();

}  // namespace coop::kerfur_reports_guard
