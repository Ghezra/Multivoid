// coop/interactables/camera_watch_sync.cpp -- see coop/interactables/camera_watch_sync.h.
//
// 0.9.0n. prop_camera_bad_C (and its good, ultra, cursed and s children): upd picks the LED -- red while not `active`,
// blue while `active` and not `spec`, green while both -- and shows the spotlight by `isLight`. ui_laptop_C::setCam
// clears `spec` on the camera it held and sets it on the one picked, and points that camera's capture at its screen; a
// drone pick sets `cam` to nothing and clears nothing. Its switcher shows the cameras panel as `canvas_cams`.

#include "coop/interactables/camera_watch_sync.h"

#include "coop/element/intent_authority.h"
#include "coop/interactables/camera_toggle_intent.h"   // JudgeAtScreen: a camera is watched at a screen device
#include "coop/interactables/device_occupancy.h"       // the open interface's edges
#include "coop/interactables/interactable_sync.h"
#include "coop/net/intent_bucket.h"
#include "coop/net/intent_queue.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/net/wire_key_util.h"
#include "coop/player/roster_ledger.h"   // PerSlotState
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/devices/security_camera.h"
#include "ue_wrap/facts/function_row.h"

#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <iterator>
#include <set>
#include <string>
#include <unordered_map>

namespace coop::camera_watch_sync {
namespace {

namespace N  = coop::net;
namespace EL = coop::element;
namespace sg = ue_wrap::script_gate;
namespace SC = ue_wrap::security_camera;

UE_FACT_FN(kRowSetCam, "camera_watch_sync", L"ui_laptop_C", L"setCam", Declared);
UE_FACT_FN(kRowSwitched, "camera_watch_sync", L"ui_laptop_C", L"switcherSwitched", Declared);
constexpr int kTag = 0x43575301;          // 'CWS'
constexpr int kTagSwitched = 0x43575302;
constexpr uint64_t kRepaintMs = 1000;     // CLIENT: a watched camera it could not name yet, tried again
constexpr float kReachUU = 400.f;                // the screen device the cameras panel is on
constexpr N::IntentBudget kBudget{4.0f, 4.0f};   // a pick is a press; a look sends only a change
constexpr size_t kMaxPending = 8;
constexpr uint64_t kSayMs = 10000;

N::Session* g_session = nullptr;
bool g_watched = false, g_settled = false;
int g_looksDue = 0;             // looks owed on the next ticks: an interface opened and its widget is shown a frame on
uint64_t g_nextRepaint = 0;
std::set<std::wstring> g_unpainted;   // CLIENT: the host's watched cameras this client could not name yet
std::wstring g_mine;            // the camera this peer's player watches ("" none), as last sent or kept
bool g_mineKnown = false;

// HOST: each slot's watched camera, and the set of cameras sent watched.
std::wstring g_slotCam[N::kMaxPeers];
std::set<std::wstring> g_watchedSent;
// CLIENT: the host's watched cameras.
std::set<std::wstring> g_hostWatched;
uint32_t g_asks = 0, g_states = 0, g_applied = 0, g_denied = 0, g_full = 0;

// HOST: one sender's watch reports with their bucket, and the latches that clear with its occupant.
struct Slot {
    N::IntentQueue<N::CameraWatchAskPayload> queue;
    uint64_t nextSayMs = 0;
};
coop::roster_ledger::PerSlotState<Slot> g_slots;

bool IsHost() { return g_session && g_session->running() && g_session->role() == N::Role::Host; }
bool IsClient() { return g_session && g_session->running() && g_session->role() == N::Role::Client; }

// A camera's `spec` written and its light painted, when it differs.
bool Paint(const std::wstring& key, bool on) {
    void* const cam = coop::interactable_sync::FindCamera(key);
    bool cur = false;
    if (!cam || !SC::ReadWatched(cam, cur)) return false;
    if (cur == on) return true;
    SC::WriteWatched(cam, on);
    SC::CallUpd(cam);
    return true;
}

void SendState(const std::wstring& key, bool on, int slot) {
    N::CameraWatchStatePayload p{};
    N::WireKeyFromString(key, p.key);
    p.watched = on ? 1 : 0;
    const bool ok = slot >= 0 ? g_session->SendReliableToSlot(static_cast<uint8_t>(slot), N::ReliableKind::CameraWatchState,
                                                              &p, sizeof(p))
                              : g_session->SendReliable(N::ReliableKind::CameraWatchState, &p, sizeof(p));
    if (ok) ++g_states;
}

// HOST: the cameras any player watches, against those sent: each change painted here and sent.
void HostRecompute() {
    std::set<std::wstring> now;
    for (const std::wstring& k : g_slotCam)
        if (!k.empty()) now.insert(k);
    for (const std::wstring& k : now)
        if (!g_watchedSent.count(k)) {
            Paint(k, true);
            SendState(k, true, -1);
            UE_LOGI("camera_watch_sync: HOST camera '%ls' is watched", k.c_str());
        }
    for (const std::wstring& k : g_watchedSent)
        if (!now.count(k)) {
            Paint(k, false);
            SendState(k, false, -1);
            UE_LOGI("camera_watch_sync: HOST camera '%ls' is watched by nobody", k.c_str());
        }
    g_watchedSent.swap(now);
}

// The session's bits written back over what this machine's own laptop's setCam wrote: on a client the host's, on the
// host the set it sent. A camera its own pick set that the set does not name stands unwatched until the set does.
void Repaint() {
    const std::set<std::wstring>& set = IsHost() ? g_watchedSent : g_hostWatched;
    for (const std::wstring& k : set) Paint(k, true);
    if (void* const cam = SC::LocalWatchedCamera()) {
        const std::wstring k = coop::interactable_sync::CameraKeyOf(cam);
        if (!k.empty() && !set.count(k)) Paint(k, false);
    }
}

void Look(bool none = false);

// What this player watches moves only at the laptop's own events: its pick (setCam), its panel switch
// (switcherSwitched), and the open interface's rising and falling edges (device_occupancy's claim edges).
void OnSetCamPost(const sg::Call& call) {
    if (call.tag != kTag) return;
    if (IsHost() || IsClient()) Repaint();
    Look();
}

void OnSwitchedPost(const sg::Call& call) {
    if (call.tag == kTagSwitched) Look();
}

// The cameras panel is the laptop's (claim key "laptop", device_classes).
bool IsLaptop(const wchar_t* key) { return key && std::wstring(key) == L"laptop"; }

void OnClaimBegan(const wchar_t* key) {
    if (IsLaptop(key)) g_looksDue = 2;
}

// The laptop closed: this player watches nothing, whatever the outgoing widget still shows.
void OnClaimEnded(const wchar_t* key) {
    if (!IsLaptop(key)) return;
    g_looksDue = 0;
    Look(true);
}

void Look(bool none) {
    if (!g_session || !g_session->connected() || !SC::EnsureResolved()) return;
    void* const cam = none ? nullptr : SC::LocalWatchedCamera();
    const std::wstring key = cam ? coop::interactable_sync::CameraKeyOf(cam) : std::wstring();
    if (g_mineKnown && key == g_mine) return;
    g_mine = key;
    g_mineKnown = true;
    if (IsHost()) {
        g_slotCam[0] = key;
        HostRecompute();
        return;
    }
    N::CameraWatchAskPayload p{};
    N::WireKeyFromString(key, p.key);
    if (g_session->SendReliable(N::ReliableKind::CameraWatchAsk, &p, sizeof(p))) ++g_asks;
    UE_LOGI("camera_watch_sync: CLIENT watches %ls%ls%ls", key.empty() ? L"no camera" : L"camera '", key.c_str(),
            key.empty() ? L"" : L"'");
}

// HOST: one watch report. Watching nothing is always the sender's to say; a camera is watched at a screen device
// within reach (a sender with no body yet waits), and a refused one watches nothing. False: the report waits.
bool Execute(N::Session& s, const N::CameraWatchAskPayload& p, uint8_t slot) {
    const std::wstring key = N::StringFromWireKey(p.key);
    const char* why = nullptr;
    char buf[96];
    if (!key.empty()) {
        int screens = 0;
        const EL::IntentSubject sub = coop::camera_toggle_intent::JudgeAtScreen(s, slot, kReachUU, screens);
        if (sub.outcome == EL::IntentOutcome::NoBody) return false;
        if (!coop::interactable_sync::FindCamera(key)) {
            why = "this world holds no camera by that key";
        } else if (screens == 0) {
            why = "no device in this world shows the cameras panel";
        } else if (!sub) {
            std::snprintf(buf, sizeof buf, "%s (%.0f uu of %.0f, the nearest screen device)", EL::OutcomeName(sub.outcome),
                          sub.distUU, sub.reachUU);
            why = buf;
        }
    }
    if (why) {
        ++g_denied;
        if (g_denied <= 3 || g_denied % 20 == 0)
            UE_LOGI("camera_watch_sync: HOST DENY slot=%u watch of camera '%ls' -- %s (#%u)", static_cast<unsigned>(slot),
                    key.c_str(), why, g_denied);
    }
    g_slotCam[slot] = why ? std::wstring() : key;
    HostRecompute();
    // A refused watch is answered with the host's bit for that camera, to the asker alone: its own laptop's setCam lit
    // its copy, and the host's bit did not move, so no change would put it back.
    if (why && !key.empty()) SendState(key, g_watchedSent.count(key) > 0, slot);
    return true;
}

void HostServe(N::Session& s) {
    for (uint8_t slot = 1; slot < N::kMaxPeers; ++slot)
        g_slots[slot].queue.Serve(kBudget, ::GetTickCount64, [&](const N::CameraWatchAskPayload& p) {
            return Execute(s, p, slot) ? N::Served::Done : N::Served::Wait;
        });
}

}  // namespace

void Install(N::Session* session) {
    g_session = session;
    coop::device_occupancy::RegisterClaimBegan(&OnClaimBegan);
    coop::device_occupancy::RegisterClaimEnded(&OnClaimEnded);
    if (g_watched) return;
    g_watched = true;
    if (!sg::WatchName(kRowSetCam, kTag, nullptr, &OnSetCamPost))
        UE_LOGE("camera_watch_sync: the watch on the laptop's setCam was refused");
    if (!sg::WatchName(kRowSwitched, kTagSwitched, nullptr, &OnSwitchedPost))
        UE_LOGE("camera_watch_sync: the watch on the laptop's switcherSwitched was refused");
}

void Tick() {
    if (g_watched && !g_settled) {
        sg::ResolvePendingNames();
        if (sg::NameWatchSettled(kRowSetCam, kTag) && sg::NameWatchSettled(kRowSwitched, kTagSwitched)) {
            g_settled = true;
            if (sg::NameWatchLive(kRowSetCam, kTag) && sg::NameWatchLive(kRowSwitched, kTagSwitched))
                UE_LOGI("camera_watch_sync: the watches on the laptop's setCam and switcherSwitched are live");
            else UE_LOGE("camera_watch_sync: a laptop watch is not live -- a pick or panel switch is not sent until the next");
        }
    }
    if (!g_session || !g_session->connected() || !SC::EnsureResolved()) return;
    if (IsHost()) HostServe(*g_session);
    if (g_looksDue > 0) {
        --g_looksDue;
        Look();
    }
    // A watched camera this client could not name when the host's bit came (a joiner's Kerfur camera before its Omega's
    // element id) is tried again each second until it paints; with none owed nothing runs.
    if (!IsClient() || g_unpainted.empty()) return;
    const uint64_t now = ::GetTickCount64();
    if (now < g_nextRepaint) return;
    g_nextRepaint = now + kRepaintMs;
    for (auto it = g_unpainted.begin(); it != g_unpainted.end();)
        it = (!g_hostWatched.count(*it) || Paint(*it, true)) ? g_unpainted.erase(it) : std::next(it);
}

void OnAsk(int senderSlot, const N::CameraWatchAskPayload& p) {
    if (!IsHost() || senderSlot <= 0 || senderSlot >= static_cast<int>(N::kMaxPeers)) return;
    Slot& sl = g_slots[static_cast<uint8_t>(senderSlot)];
    N::CameraWatchAskPayload copy = p;
    if (sl.queue.Push(std::move(copy), kMaxPending)) return;
    ++g_full;
    const uint64_t now = ::GetTickCount64();
    if (now >= sl.nextSayMs) {
        sl.nextSayMs = now + kSayMs;
        UE_LOGW("camera_watch_sync: HOST slot %d's watch queue is full -- its reports are refused until it drains", senderSlot);
    }
}

void OnState(const N::CameraWatchStatePayload& p) {
    if (!IsClient()) return;
    const std::wstring key = N::StringFromWireKey(p.key);
    if (key.empty()) return;
    if (p.watched) g_hostWatched.insert(key);
    else g_hostWatched.erase(key);
    ++g_applied;
    const bool painted = Paint(key, p.watched != 0);
    if (painted || !p.watched) g_unpainted.erase(key);
    else g_unpainted.insert(key);
    if (!painted)
        UE_LOGW("camera_watch_sync: CLIENT camera '%ls' (%s) is not here to paint", key.c_str(),
                p.watched ? "watched" : "unwatched");
}

void SendJoinSnapshotForSlot(int slot) {
    if (!IsHost() || slot <= 0) return;
    for (const std::wstring& k : g_watchedSent) SendState(k, true, slot);
}

void OnPeerLeftSlot(int slot) {
    if (!IsHost() || slot <= 0 || slot >= static_cast<int>(N::kMaxPeers) || g_slotCam[slot].empty()) return;
    g_slotCam[slot].clear();
    HostRecompute();
}

void OnDisconnect() {
    if (g_asks || g_states || g_applied)
        UE_LOGI("camera_watch_sync: session end -- client watch reports %u, host states sent %u, client states applied %u",
                g_asks, g_states, g_applied);
    for (std::wstring& k : g_slotCam) k.clear();
    g_watchedSent.clear();
    g_hostWatched.clear();
    g_mine.clear();
    g_mineKnown = false;
    g_looksDue = 0;
    g_unpainted.clear();
    g_nextRepaint = 0;
    g_asks = g_states = g_applied = 0;
}

}  // namespace coop::camera_watch_sync
