// coop/world/skullzone_sync.cpp -- see coop/world/skullzone_sync.h.

#include "coop/world/skullzone_sync.h"

#include "coop/config/config.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "ue_wrap/actors/skullzone.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/facts/function_row.h"

#include <chrono>
#include <cstdint>

namespace coop::skullzone_sync {
namespace {

namespace N  = coop::net;
namespace SG = ue_wrap::script_gate;
namespace SZ = ue_wrap::skullzone;
using Clock = std::chrono::steady_clock;

UE_FACT_FN(kRowTick, "skullzone_sync", L"skullzone_C", L"ReceiveTick", Declared);
UE_FACT_FN(kRowActivate, "skullzone_sync", L"skullzone_C", L"Activate", Declared);
UE_FACT_FN(kRowBhole, "skullzone_sync", L"skullzone_C", L"bhole", Declared);
constexpr int kTag = 0x534B5A31;   // 'SKZ1'

N::Session* g_session = nullptr;
bool g_installed = false;
bool g_applying = false;
uint8_t g_hostState = 0;   // HOST: 0 idle, 1 active, 2 the portal open
uint8_t g_hereState = 0;   // CLIENT: what this lane has run on the zone
bool g_readySent[N::kMaxPeers] = {};
Clock::time_point g_nextPoll{};

bool IsClient() { return g_session && g_session->role() == N::Role::Client; }

void Send(uint8_t state, int toSlot) {
    N::SkullzoneStatePayload p{};
    p.state = state;
    if (toSlot < 0) g_session->SendReliable(N::ReliableKind::SkullzoneState, &p, sizeof(p));
    else g_session->SendReliableToSlot(toSlot, N::ReliableKind::SkullzoneState, &p, sizeof(p));
}

SG::Verdict OnClientPre(const SG::Call&) {
    return IsClient() && !g_applying ? SG::Verdict::Cancel : SG::Verdict::Run;
}

void OnHostPost(const SG::Call& c) {
    if (!g_session || g_session->role() != N::Role::Host) return;
    const uint8_t state = c.tag == kTag + 2 ? 2 : 1;
    if (state <= g_hostState) return;
    g_hostState = state;
    Send(state, -1);
    UE_LOGI("[SKULLZONE] host: %s -- the clients told", state == 2 ? "the portal opened" : "the ritual activated");
}

}  // namespace

void Install(N::Session* session) {
    g_session = session;
    if (g_installed) return;
    // [dev] VOTVCOOP_SKULLZONE_OFF=1, the red arm: every copy decides its ritual as before.
    if (coop::config::ReadEnv("VOTVCOOP_SKULLZONE_OFF") == "1") {
        g_installed = true;
        UE_LOGI("[SKULLZONE] off (VOTVCOOP_SKULLZONE_OFF): every copy decides its own ritual");
        return;
    }
    g_installed = SG::WatchName(kRowTick, kTag, &OnClientPre, nullptr) &&
                  SG::WatchName(kRowActivate, kTag + 1, &OnClientPre, &OnHostPost) &&
                  SG::WatchName(kRowBhole, kTag + 2, &OnClientPre, &OnHostPost);
    if (!g_installed) UE_LOGW("skullzone_sync: a watch did not register; the skull ritual stays each copy's own");
}

void Tick() {
    if (!g_session || !g_session->connected() || g_session->role() != N::Role::Host) return;
    const Clock::time_point now = Clock::now();
    if (now < g_nextPoll) return;
    g_nextPoll = now + std::chrono::seconds(1);
    for (int slot = 1; slot < static_cast<int>(N::kMaxPeers); ++slot) {
        if (!g_session->IsSlotWorldReady(slot)) {
            g_readySent[slot] = false;
            continue;
        }
        if (g_readySent[slot]) continue;
        g_readySent[slot] = true;
        if (g_hostState) Send(g_hostState, slot);
    }
}

void OnState(uint8_t state) {
    void* const zone = SZ::Find();
    if (!zone || state > 2) return;
    g_applying = true;
    if (state >= 1 && g_hereState < 1 && !SZ::IsActive(zone)) SZ::CallActivate(zone);
    if (state >= 2 && g_hereState < 2) SZ::CallBhole(zone);
    g_applying = false;
    if (state > g_hereState) g_hereState = state;
    UE_LOGI("[SKULLZONE] client: the host's ritual %s", state == 2 ? "opened the portal" : "activated");
}

void OnDisconnect() {
    g_hostState = 0;
    g_hereState = 0;
    for (bool& r : g_readySent) r = false;
}

}  // namespace coop::skullzone_sync
