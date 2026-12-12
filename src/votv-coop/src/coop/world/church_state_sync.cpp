// coop/world/church_state_sync.cpp -- see coop/world/church_state_sync.h.

#include "coop/world/church_state_sync.h"

#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "ue_wrap/actors/church.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/facts/function_row.h"

#include <chrono>

namespace coop::church_state_sync {
namespace {

namespace N  = coop::net;
namespace SG = ue_wrap::script_gate;
using Clock = std::chrono::steady_clock;

UE_FACT_FN(kRowUpdEyes, "church_state_sync", L"outsideChurch_C", L"updEyes", Declared);
constexpr int kTag = 0x43485331;   // 'CHS1'

N::Session* g_session = nullptr;
bool g_installed = false;
int g_sentAngry = -1;
int32_t g_sentHarvests = 0;
bool g_readySent[N::kMaxPeers] = {};
Clock::time_point g_nextPoll{};

bool IsHost() { return g_session && g_session->role() == N::Role::Host; }

void Send(bool angry, int32_t harvests, int toSlot) {
    N::ChurchStatePayload p{};
    p.angry = angry ? 1 : 0;
    p.harvests = harvests;
    if (toSlot < 0) g_session->SendReliable(N::ReliableKind::ChurchState, &p, sizeof(p));
    else g_session->SendReliableToSlot(toSlot, N::ReliableKind::ChurchState, &p, sizeof(p));
}

void OnUpdEyesPost(const SG::Call& c) {
    if (!IsHost()) return;
    bool angry = false;
    int32_t harvests = 0;
    if (!ue_wrap::church::Read(c.object, angry, harvests)) return;
    if (g_sentAngry == (angry ? 1 : 0) && g_sentHarvests == harvests) return;
    g_sentAngry = angry ? 1 : 0;
    g_sentHarvests = harvests;
    Send(angry, harvests, -1);
    UE_LOGI("[CHURCH] host: angry=%d harvests=%d -- the clients told", angry ? 1 : 0, static_cast<int>(harvests));
}

}  // namespace

void Install(N::Session* session) {
    g_session = session;
    if (g_installed) return;
    g_installed = SG::WatchName(kRowUpdEyes, kTag, nullptr, &OnUpdEyesPost);
    if (!g_installed) UE_LOGW("church_state_sync: the watch did not register; a client's church keeps the eyes it loaded");
}

void Tick() {
    if (!g_session || !g_session->connected() || !IsHost()) return;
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
        bool angry = false;
        int32_t harvests = 0;
        if (ue_wrap::church::Read(ue_wrap::church::Find(), angry, harvests)) Send(angry, harvests, slot);
    }
}

void OnState(bool angry, int32_t harvests) {
    void* const church = ue_wrap::church::Find();
    if (!church) return;
    const bool ok = ue_wrap::church::WriteAndShow(church, angry, harvests);
    UE_LOGI("[CHURCH] client: the host's church, angry=%d harvests=%d (%s)", angry ? 1 : 0, static_cast<int>(harvests),
            ok ? "shown" : "NOT written");
}

void OnDisconnect() {
    g_sentAngry = -1;
    g_sentHarvests = 0;
    for (bool& r : g_readySent) r = false;
}

}  // namespace coop::church_state_sync
