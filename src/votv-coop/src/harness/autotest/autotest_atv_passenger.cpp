// harness/autotest/autotest_atv_passenger.cpp -- TEST-ONLY: a player in the ATV's passenger spot, on two peers.
//
// Over the world's ATV at midday, with a kerfur beside it: the host drives and the client takes the spot behind it (the
// passenger lane's own ask, as the use key makes it); the host drives 2 m/s for 2 s; the client's copy is cut 1 m on, as
// the corrector cuts; the host gets off and the passenger stays; the client gets off by its own unsit. Then the client
// drives, its kerfur rides, and the host takes the spot over the kerfur; the client drives on; the host's copy is cut;
// the client gets off and the host keeps the spot; the host gets off. After each step each peer logs
// `atv-passenger: STATE <step>` (the table, its own seat, the other peer's body against the passenger and driver places,
// the riding kerfur) and judges it in `atv-passenger: CHECK` lines; `atv-passenger: VERDICT` closes each peer's run. A
// driver who gets off shoots the passenger from beside the ATV. VOTVCOOP_ATV_PASSENGER_HOLD=1 stops after the client
// boards and leaves both riders on for a watcher, the host taking `forward <seconds>` from the folder's `cmd` file; a
// third peer with VOTVCOOP_ATV_PASSENGER_WATCH=1 logs how far each rider's body stands off its seat. MODE=view is the
// host's sweep of passenger seat places. Gated by VOTVCOOP_RUN_ATV_PASSENGER; the folder is VOTVCOOP_CAN_DIR.

#include "harness/autotest.h"
#include "autotest_atv_passenger_detail.h"   // co-located private header: the arms (autotest_atv_passenger_01.cpp .. autotest_atv_passenger_03.cpp)

namespace harness::autotest {
using namespace detail;


DWORD WINAPI AtvPassengerThread(LPVOID /*arg*/) {
    g_dir = coop::config::ReadEnv("VOTVCOOP_CAN_DIR");
    if (g_dir.empty()) {
        UE_LOGW("atv-passenger: VERDICT ABORT -- VOTVCOOP_CAN_DIR is unset");
        return 0;
    }
    if (coop::config::ReadEnv("VOTVCOOP_ATV_PASSENGER_MODE") == "view") { if (!IsClientRole()) RunViewSweep(); }
    else if (coop::config::ReadEnv("VOTVCOOP_ATV_PASSENGER_WATCH") == "1") RunWatcher();
    else if (IsClientRole()) RunClient();
    else                     RunHost();
    return 0;
}

}  // namespace harness::autotest
