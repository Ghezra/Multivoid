// coop/voice/jam_notice.cpp -- see coop/voice/jam_notice.h.

#include "coop/voice/jam_notice.h"

#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/player/level_visit.h"
#include "coop/player/puppet_events.h"

#include "ue_wrap/core/log.h"

#include <atomic>

namespace coop::voice::jam_notice {
namespace {

namespace N = coop::net;

std::atomic<N::Session*> g_session{nullptr};
bool g_listening = false;
bool g_selfAway = false;            // HOST: its own visit, as last applied
uint8_t g_sent[N::kMaxPeers] = {};  // HOST: each client's word as last sent
bool g_said[N::kMaxPeers] = {};     // HOST: and whether one was
uint32_t g_droppedAt[N::kMaxPeers] = {};  // HOST: the jam's drop count as each slot went away
uint8_t g_hostWord = 0;             // CLIENT: the host's last word
uint32_t g_noise = 0x9E3779B9u;     // the static's generator
float g_low = 0.f, g_high = 0.f;

N::Session* HostSession() {
    N::Session* s = g_session.load(std::memory_order_acquire);
    return s && s->running() && s->role() == N::Role::Host ? s : nullptr;
}

uint8_t WhyFor(N::Session& s, int slot) {
    uint8_t why = s.RadioRelayState().Count() > 0 ? N::kRadioJamEvent : 0;
    if (s.RadioRelayState().Away(slot)) why |= N::kRadioJamAway;
    return why;
}

// The client's word, sent when it changed (or was never sent) and the client has a world to hear it in.
void Say(N::Session& s, int slot, bool force) {
    if (slot <= 0 || slot >= N::kMaxPeers || !s.IsSlotWorldReady(slot)) return;
    const uint8_t why = WhyFor(s, slot);
    if (!force && g_said[slot] && g_sent[slot] == why) return;
    N::RadioJamPayload p{};
    p.why = why;
    if (!s.SendReliableToSlot(slot, N::ReliableKind::RadioJam, &p, sizeof(p))) return;
    g_sent[slot] = why;
    g_said[slot] = true;
}

// Every pose of a client: below the visit floor, it is in another level (the rule level_visit hides its copy by).
void OnPose(uint8_t slot, const N::PoseSnapshot& pose) {
    N::Session* s = HostSession();
    if (!s || slot == 0 || slot >= N::kMaxPeers) return;
    const bool away = pose.z < coop::level_visit::kVisitFloorZ;
    if (away == s->RadioRelayState().Away(slot)) return;
    s->RadioRelayState().SetAway(slot, away);
    const uint32_t dropped = s->RadioRelayState().Dropped();
    if (away) g_droppedAt[slot] = dropped;
    UE_LOGI("jam_notice: HOST slot %u is %s: its radio is %s (%u radio frame(s) dropped while away)", static_cast<unsigned>(slot),
            away ? "in another level" : "back in the world", away ? "JAMMED both ways" : "the event jam's again",
            away ? 0u : dropped - g_droppedAt[slot]);
    Say(*s, slot, false);
}

}  // namespace

void Install(N::Session* session) {
    g_session.store(session, std::memory_order_release);
    if (!g_listening) g_listening = coop::puppet_events::AddPoseListener(&OnPose);
}

void OnJamEdge() {
    N::Session* s = HostSession();
    if (!s) return;
    for (int slot = 1; slot < N::kMaxPeers; ++slot) Say(*s, slot, false);
}

void Tick() {
    N::Session* s = HostSession();
    if (!s) return;
    const bool away = coop::level_visit::Visiting();
    if (away == g_selfAway) return;
    g_selfAway = away;
    s->RadioRelayState().SetAway(0, away);
    UE_LOGI("jam_notice: HOST is %s: its radio is %s", away ? "in another level" : "back in the world",
            away ? "JAMMED both ways" : "the event jam's again");
}

void ReplayToSlot(int slot) {
    if (N::Session* s = HostSession()) Say(*s, slot, true);
}

void OnPeerLeft(int slot) {
    if (slot <= 0 || slot >= N::kMaxPeers) return;
    if (N::Session* s = g_session.load(std::memory_order_acquire)) s->RadioRelayState().SetAway(slot, false);
    g_said[slot] = false;
    g_sent[slot] = 0;
}

void OnDisconnect() {
    if (N::Session* s = g_session.load(std::memory_order_acquire)) s->RadioRelayState().ClearAway();
    g_session.store(nullptr, std::memory_order_release);
    g_selfAway = false;
    g_hostWord = 0;
    for (int i = 0; i < N::kMaxPeers; ++i) {
        g_said[i] = false;
        g_sent[i] = 0;
    }
}

void OnRadioJam(const N::RadioJamPayload& p) {
    const uint8_t why = p.why & (N::kRadioJamEvent | N::kRadioJamAway);
    if (why != g_hostWord)
        UE_LOGI("jam_notice: the host says this radio is %s%s%s", why ? "JAMMED" : "clear",
                (why & N::kRadioJamEvent) ? " (an event)" : "", (why & N::kRadioJamAway) ? " (another level)" : "");
    g_hostWord = why;
}

uint8_t LocalWhy() {
    N::Session* s = g_session.load(std::memory_order_acquire);
    if (!s || !s->running()) return 0;
    if (s->role() == N::Role::Host) return WhyFor(*s, 0);
    return static_cast<uint8_t>(g_hostWord | (coop::level_visit::Visiting() ? N::kRadioJamAway : 0));
}

void MakeStatic(int16_t* out, int count) {
    // White noise through a band (a fast low-pass less a slow one: the radio's hiss), and a rare crackle; about -26 dB.
    constexpr float kLevel = 0.05f * 32767.f;
    for (int i = 0; i < count; ++i) {
        g_noise ^= g_noise << 13;
        g_noise ^= g_noise >> 17;
        g_noise ^= g_noise << 5;
        const float white = static_cast<float>(static_cast<int32_t>(g_noise)) / 2147483648.0f;
        g_low += 0.45f * (white - g_low);
        g_high += 0.03f * (g_low - g_high);
        float v = (g_low - g_high) * 2.0f;
        if ((g_noise & 0x7FFu) == 0u) v += (g_noise & 0x800u) ? 0.6f : -0.6f;
        out[i] = static_cast<int16_t>(v * kLevel);
    }
}

}  // namespace coop::voice::jam_notice
