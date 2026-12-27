// coop/creatures/kerfur_reports_guard.h -- an Omega's get-reports walks the dishes once, on the host alone.
//
// Get-reports (`state` 4) takes the asker's disc in `move` and starts `doTask`, a chain that walks to each of the day's
// dishes and, as each dish's montage completes, adds its report to the disc and spends one of its read-writes; done,
// it walks back to its player and tosses the disc. Its idle walk's failures call `move` many times a second, and each, in
// get-reports with a disc, clears the done dishes and restarts the chain. HOST: a `move` that would restart it while this
// Omega's chain runs is refused, and the running chain goes on. A client's copy runs none of it: its graph is parked
// (coop/creatures/npc_mirror_omega_rows.h). Game thread.

#pragma once

namespace coop::net {
class Session;
}

namespace coop::kerfur_reports_guard {

void Install(coop::net::Session* session);
void OnDisconnect();

}  // namespace coop::kerfur_reports_guard
