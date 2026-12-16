// coop/world/world_speed_sync.cpp -- see coop/world/world_speed_sync.h.

#include "coop/world/world_speed_sync.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "ue_wrap/actors/sleep.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/facts/function_row.h"

#include <cmath>

namespace coop::world_speed_sync {
namespace {

namespace N  = coop::net;
namespace SG = ue_wrap::script_gate;

UE_FACT_FN(kRowUpdate, "world_speed_sync", L"prop_timeclock_C", L"a__UpdateFunc", Declared);
UE_FACT_FN(kRowFinished, "world_speed_sync", L"prop_timeclock_C", L"a__FinishedFunc", Declared);
constexpr int   kTagUpdate   = 0x57535031;  // 'WSP1'
constexpr int   kTagFinished = 0x57535032;  // 'WSP2'
constexpr float kStep        = 0.02f;       // a speed this far from the last sent is sent

N::Session* g_session = nullptr;
bool g_installed = false;
float g_sent = 1.f;  // HOST: the clock's last speed sent (1: the world's own)

bool IsHost() { return g_session && g_session->connected() && g_session->role() == N::Role::Host; }

void Send(float speed, int toSlot) {
    N::WorldSpeedPayload p{};
    p.speed = speed;
    if (toSlot < 0) g_session->SendReliable(N::ReliableKind::WorldSpeed, &p, sizeof(p));
    else g_session->SendReliableToSlot(toSlot, N::ReliableKind::WorldSpeed, &p, sizeof(p));
}

void Tell(bool last) {
    if (!IsHost()) return;
    const float v = ue_wrap::sleep::GetGlobalTimeDilation();
    if (v <= 0.f || (!last && std::fabs(v - g_sent) < kStep) || (last && v == g_sent)) return;
    g_sent = v;
    Send(v, -1);
    if (last) UE_LOGI("[WORLD-SPEED] host: the clock's timeline ended at %.3f -- the clients told", v);
}
void OnUpdatePost(const SG::Call&) { Tell(false); }
void OnFinishedPost(const SG::Call&) { Tell(true); }

}  // namespace

void Install(N::Session* session) {
    g_session = session;
    if (g_installed) return;
    g_installed = SG::WatchName(kRowUpdate, kTagUpdate, nullptr, &OnUpdatePost) &&
                  SG::WatchName(kRowFinished, kTagFinished, nullptr, &OnFinishedPost);
    if (!g_installed) UE_LOGW("world_speed_sync: the watches did not register; a client keeps its own world speed");
}

void OnPeerWorldReady(int slot) {
    if (!IsHost() || slot < 1 || slot >= static_cast<int>(N::kMaxPeers) || g_sent == 1.f) return;
    Send(g_sent, slot);
}

void OnState(float speed) {
    // [dev] world_speed_apply_off, the sibling drill's timeclock red: the client keeps its own speed.
    static const bool off = coop::config::ResolveFlag(::coop::config_registry::rows::world_speed_apply_off);
    if (off || !(speed > 0.f) || speed > 100.f) return;
    const bool ok = ue_wrap::sleep::SetGlobalTimeDilation(speed);
    UE_LOGI("[WORLD-SPEED] client: the host's world speed %.3f (%s)", speed, ok ? "set" : "NOT set");
}

void OnDisconnect() { g_sent = 1.f; }

}  // namespace coop::world_speed_sync
