// src/harness/autotest/autotest_atv_passenger_detail.h -- IMPLEMENTATION-PRIVATE (src tree, not include/): what the autotest_atv_passenger files share -- the
// includes, the types and the state every arm reads, and each function another file calls. Game thread.

#pragma once

#include "harness/autotest.h"
#include "coop/config/config.h"
#include "coop/dev/set_clock.h"
#include "coop/dev/spawn_npc.h"
#include "coop/interactables/atv_passenger.h"
#include "ue_wrap/core/asset_load.h"
#include "coop/interactables/atv_sync.h"
#include "coop/player/level_visit.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"
#include "ue_wrap/core/fname_utils.h"
#include "coop/session/net_pump.h"
#include "harness/screenshot.h"
#include "ue_wrap/actors/puppet.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/game_thread.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/sdk_profile.h"
#include "ue_wrap/devices/atv.h"
#include "ue_wrap/devices/atv_passenger_seat.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_attach.h"
#include "ue_wrap/engine/engine_component.h"
#include "ue_wrap/engine/engine_mainplayer.h"
#include "ue_wrap/engine/engine_pawn.h"
#include "ue_wrap/engine/screen_state.h"
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <cstring>
#include <fstream>
#include <string>

namespace harness::autotest::detail {

namespace R = ue_wrap::reflection;
namespace E = ue_wrap::engine;
namespace A = ue_wrap::atv;
namespace P = ue_wrap::profile;
namespace PS = ue_wrap::atv_passenger_seat;
inline std::string g_dir;
inline void* g_atv = nullptr;   // game thread only
inline std::wstring g_key;
inline int g_checks = 0, g_failed = 0;
template <class Fn>
void OnGameThread(Fn&& fn) {
    ue_wrap::game_thread::RunAndWait([&fn](std::atomic<int>& d) { fn(); d.store(1); });
}
const char* Who();
void Write(const std::string& name, const std::string& text);
bool Await(const std::string& name, std::string* text = nullptr, int seconds = 240);
void* Me();
void PlaceMe(const ue_wrap::FVector& at, float yaw);
float Dist(const ue_wrap::FVector& a, const ue_wrap::FVector& b);
const wchar_t* KerfurCls();
void* FirstKerfur();
// What one peer sees after a step.
struct Seen {
    uint8_t occupant = 0xFF, passenger = 0xFF;
    bool sittingOnAtv = false, attached = false, rider = false;
    float bodyFromPassenger = -1.f, bodyFromDriver = -1.f;
    int bodyIsOnAtv = -1;
    float eyeOverAtv = 0.f;
    ue_wrap::FVector atvAt{};
};
Seen Look(const std::string& step);
void Check(const std::string& step, bool ok, const char* what);
void CheckBodyRides(const std::string& step, const Seen& v);
void PlaceMe(const ue_wrap::FVector& at, float yaw);
void Settle();
void Drive();
void DriverOff();
void Board();
void Unsit();
void Cut();
void HoldCommands();
void HostDrives();
void ClientBoards();
void HostPushes();
void HostOff();
void ClientUnsits();
void ClientDrives();
void HostBoards();
void ClientPushes();
void HostUnsits();
void ClientOffAndLook();
// One step: the actor does it, both look and judge, the watcher shoots when named.
using Judge = void (*)(const std::string& step, const Seen& v, bool actor);
void Step(bool hostActs, const char* name, void (*act)(), int waitMs, Judge judge, const wchar_t* shot = nullptr);
void J1(const std::string& st, const Seen& v, bool actor);
void J2(const std::string& st, const Seen& v, bool);
void J3(const std::string& st, const Seen& v, bool actor);
void CheckStands(const std::string& st);
void J4(const std::string& st, const Seen& v, bool actor);
void J5(const std::string& st, const Seen& v, bool);
// ---- the visit cases (VOTVCOOP_ATV_PASSENGER_VISIT=passenger|driver|map): a clip's visit while the ATV is in use ----

namespace LV = coop::level_visit;
void RunSteps();
void FirstAtv(void* ctx, void* actor, int32_t);
void RunHost();
struct Find {
    std::wstring key;
    void* actor = nullptr;
};
void ByKey(void* ctx, void* actor, int32_t);
void RunClient();
void RunViewSweep();
void RunWatcher();

}  // namespace harness::autotest::detail
