// coop/interactables/camera_aim_sync.cpp -- see coop/interactables/camera_aim_sync.h.
//
// 0.9.0n. prop_camera_bad_C (and its children): setAngle(rot_x, rot_y, zoom) writes the three targets (only `zoom` while
// `ignoreMove`) and runs move; addAngle adds to each and runs move. move turns `head` toward (rot_y, rot_x) and both
// lenses' FOV toward `zoom` a step a frame, clamping the targets to clamp_x, clamp_y and clamp_z, and plays its motor
// sounds while turning. loadData reads rot_x and rot_y from the save and runs setRot. The laptop interface's camera
// controls, on the base laptop or a portable PC, call setAngle and addAngle.

#include "coop/interactables/camera_aim_sync.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/element/intent_authority.h"
#include "coop/interactables/camera_toggle_intent.h"   // JudgeAtScreen: the controls are on a screen device
#include "coop/interactables/interactable_sync.h"
#include "coop/net/intent_bucket.h"
#include "coop/net/intent_queue.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/net/wire_key_util.h"
#include "coop/player/roster_ledger.h"   // PerSlotState

#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/facts/function_row.h"

#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>

namespace coop::camera_aim_sync {
namespace {

namespace N  = coop::net;
namespace EL = coop::element;
namespace R  = ue_wrap::reflection;
namespace sg = ue_wrap::script_gate;

UE_FACT_FN(kRowSetAngle, "camera_aim_sync", L"prop_camera_bad_C", L"setAngle", Declared);
UE_FACT_FN(kRowAddAngle, "camera_aim_sync", L"prop_camera_bad_C", L"addAngle", Declared);
constexpr int kTagSet = 0x43414D01, kTagAdd = 0x43414D02;  // 'CAM'

constexpr uint64_t kSendMs = 100;                 // a held turn is asked, and told, at most ten times a second
constexpr float kReachUU = 400.f;                 // the screen device the controls are on, as the toggle lane's light button
constexpr N::IntentBudget kBudget{12.0f, 12.0f};  // a held turn's ten asks a second, and a little over
constexpr size_t kMaxPending = 8;
constexpr uint64_t kSayMs = 10000;
constexpr uint64_t kPendingMs = 60000;
constexpr float kMaxTarget = 1e5f;

N::Session* g_session = nullptr;
bool g_watched = false, g_settled = false;
bool g_applying = false;
uint32_t g_asks = 0, g_states = 0, g_applied = 0, g_denied = 0, g_full = 0;

uint64_t NowMs() {
    return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());
}
// [dev] the camera lanes' drill's reds, read once (coop/config/config_registry_rows_dev_camera_lane.inc).
bool AskOff() {
    static const bool v = coop::config::ResolveFlag(coop::config_registry::rows::camera_lane_ask_off);
    return v;
}
bool JudgeOff() {
    static const bool v = coop::config::ResolveFlag(coop::config_registry::rows::camera_lane_judge_off);
    return v;
}
bool JoinOff() {
    static const bool v = coop::config::ResolveFlag(coop::config_registry::rows::camera_lane_join_off);
    return v;
}
bool IsHost() { return g_session && g_session->running() && g_session->role() == N::Role::Host; }
bool IsClient() { return g_session && g_session->running() && g_session->role() == N::Role::Client; }

struct Aim {
    float x = 0.f, y = 0.f, zoom = 0.f;
};

float* FloatField(void* cam, const wchar_t* name) {
    const int32_t off = cam ? R::FindPropertyOffset(R::ClassOf(cam), name) : -1;
    return off >= 0 ? reinterpret_cast<float*>(static_cast<char*>(cam) + off) : nullptr;
}
bool Read(void* cam, Aim& out) {
    const float* x = FloatField(cam, L"rot_x");
    const float* y = FloatField(cam, L"rot_y");
    const float* z = FloatField(cam, L"zoom");
    if (!x || !y || !z) return false;
    out = {*x, *y, *z};
    return true;
}
// The targets written and the camera's own move run, which clamps them and turns the head and the lens.
bool Apply(void* cam, const Aim& a) {
    float* x = FloatField(cam, L"rot_x");
    float* y = FloatField(cam, L"rot_y");
    float* z = FloatField(cam, L"zoom");
    if (!x || !y || !z) return false;
    *x = a.x;
    *y = a.y;
    *z = a.zoom;
    ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(cam), L"move"));
    g_applying = true;
    const bool ok = f.valid() && ue_wrap::Call(cam, f);
    g_applying = false;
    return ok;
}
bool Finite(const N::CameraAimPayload& p) {
    return std::isfinite(p.rotX) && std::isfinite(p.rotY) && std::isfinite(p.zoom) && std::fabs(p.rotX) < kMaxTarget &&
           std::fabs(p.rotY) < kMaxTarget && std::fabs(p.zoom) < kMaxTarget;
}
N::CameraAimPayload PayloadOf(const std::wstring& key, const Aim& a) {
    N::CameraAimPayload p{};
    N::WireKeyFromString(key, p.key);
    p.rotX = a.x;
    p.rotY = a.y;
    p.zoom = a.zoom;
    return p;
}

// ---- CLIENT -------------------------------------------------------------------------------------------------------

// Each camera's wanted aim: this player's turns since the host last answered, the base of the next turn, asked at most
// every kSendMs. The copy is turned by the host's state alone.
struct Want {
    Aim aim;
    bool dirty = false;
    uint64_t lastSent = 0;
};
std::unordered_map<std::wstring, Want> g_want;

float ParamFloat(const sg::Call& c, const wchar_t* name) {
    const int32_t off = c.function && c.locals ? R::FindPropertyOffset(c.function, name) : -1;
    float v = 0.f;
    if (off >= 0) std::memcpy(&v, c.locals + off, sizeof(v));
    return v;
}
bool ReadBool(void* o, const wchar_t* name) {
    int32_t off = -1;
    uint8_t mask = 0;
    return o && R::FindBoolProperty(R::ClassOf(o), name, off, mask) && off >= 0 && (static_cast<uint8_t*>(o)[off] & mask);
}

// CLIENT: a turn of a camera the lane can name is cancelled on its copy and its result is the aim wanted.
sg::Verdict OnAnglePre(const sg::Call& call) {
    if (g_applying || !call.object || !IsClient() || AskOff()) return sg::Verdict::Run;
    const std::wstring key = coop::interactable_sync::CameraKeyOf(call.object);
    if (key.empty()) return sg::Verdict::Run;
    Aim base{};
    const auto it = g_want.find(key);
    if (it != g_want.end()) base = it->second.aim;
    else if (!Read(call.object, base)) return sg::Verdict::Run;
    const float x = ParamFloat(call, L"rot_x"), y = ParamFloat(call, L"rot_y"), z = ParamFloat(call, L"zoom");
    if (call.tag == kTagSet) {
        if (!ReadBool(call.object, L"ignoreMove")) base.x = x, base.y = y;
        base.zoom = z;
    } else {
        base.x += x, base.y += y, base.zoom += z;
    }
    Want& w = g_want[key];
    w.aim = base;
    w.dirty = true;
    return sg::Verdict::Cancel;
}

void ClientFlush(N::Session& s, uint64_t now) {
    for (auto& kv : g_want) {
        Want& w = kv.second;
        if (!w.dirty || now - w.lastSent < kSendMs) continue;
        const N::CameraAimPayload p = PayloadOf(kv.first, w.aim);
        if (!Finite(p) || !s.SendReliable(N::ReliableKind::CameraAimAsk, &p, sizeof(p))) continue;
        w.dirty = false;
        w.lastSent = now;
        ++g_asks;
    }
}

// CLIENT: a host's aim for a camera this client cannot name yet (a joiner's Kerfur camera before its Omega's element
// id), tried again each half second until it can, for up to kPendingMs.
struct PendingAim {
    N::CameraAimPayload p;
    uint64_t until;
};
std::unordered_map<std::wstring, PendingAim> g_pending;
uint64_t g_nextRetry = 0;

// ---- HOST ---------------------------------------------------------------------------------------------------------

// One sender: its queued aims with their bucket, and the latches that clear with its occupant.
struct Slot {
    N::IntentQueue<N::CameraAimPayload> queue;
    uint64_t nextSayMs = 0;
    bool waitSaid = false;
};
coop::roster_ledger::PerSlotState<Slot> g_slots;

// HOST: the cameras turned and not yet told, the last time each was told, and every camera turned this session.
std::unordered_map<std::wstring, bool> g_dirty;
std::unordered_map<std::wstring, uint64_t> g_told;
std::unordered_map<std::wstring, bool> g_turned;

void SendStateTo(N::Session& s, uint8_t slot, const std::wstring& key, void* cam) {
    Aim a{};
    if (!cam || !Read(cam, a)) return;
    const N::CameraAimPayload p = PayloadOf(key, a);
    if (s.SendReliableToSlot(slot, N::ReliableKind::CameraAimState, &p, sizeof(p))) ++g_states;
}

void Deny(N::Session& s, uint8_t slot, const std::wstring& key, void* cam, const char* why) {
    ++g_denied;
    if (g_denied <= 3 || g_denied % 20 == 0)
        UE_LOGI("camera_aim_sync: HOST DENY slot=%u turn of camera '%ls' -- %s (#%u)", static_cast<unsigned>(slot),
                key.c_str(), why, g_denied);
    SendStateTo(s, slot, key, cam);   // the host's aim answers: the asker's wanted aim gives way to it
}

// HOST: one queued aim. False when the sender has no body here yet: the aim waits, spending no token.
bool Execute(N::Session& s, const N::CameraAimPayload& p, uint8_t slot) {
    const std::wstring key = N::StringFromWireKey(p.key);
    void* const cam = key.empty() ? nullptr : coop::interactable_sync::FindCamera(key);
    if (!cam) {
        Deny(s, slot, key, nullptr, "this world holds no camera by that key");
        return true;
    }
    int screens = 0;
    const EL::IntentSubject subject = coop::camera_toggle_intent::JudgeAtScreen(s, slot, kReachUU, screens);
    if (subject.outcome == EL::IntentOutcome::NoBody) {
        if (!g_slots[slot].waitSaid) {
            g_slots[slot].waitSaid = true;
            UE_LOGI("camera_aim_sync: HOST slot %u's turns wait: the host has no body for it yet", static_cast<unsigned>(slot));
        }
        return false;
    }
    if (screens == 0) {
        Deny(s, slot, key, cam, "no device in this world shows the camera controls");
        return true;
    }
    if (!subject && !JudgeOff()) {
        char why[96];
        std::snprintf(why, sizeof why, "%s (%.0f uu of %.0f, the nearest screen device)", EL::OutcomeName(subject.outcome),
                      subject.distUU, subject.reachUU);
        Deny(s, slot, key, cam, why);
        return true;
    }
    if (!Apply(cam, {p.rotX, p.rotY, p.zoom})) {
        Deny(s, slot, key, cam, "the camera's targets did not resolve");
        return true;
    }
    g_dirty[key] = true;
    if (g_applied == 0)
        UE_LOGI("camera_aim_sync: HOST slot %u turned camera '%ls' to (%.1f, %.1f) zoom %.1f", static_cast<unsigned>(slot),
                key.c_str(), p.rotX, p.rotY, p.zoom);
    ++g_applied;
    return true;
}

// HOST: its own turn (its player's controls) ended: the camera is told.
void OnAnglePost(const sg::Call& call) {
    if (g_applying || !call.object || !IsHost()) return;
    const std::wstring key = coop::interactable_sync::CameraKeyOf(call.object);
    if (!key.empty()) g_dirty[key] = true;
}

// HOST: every camera turned, to every client, each at most every kSendMs.
void HostFlush(N::Session& s, uint64_t now) {
    for (auto it = g_dirty.begin(); it != g_dirty.end();) {
        uint64_t& last = g_told[it->first];
        if (now - last < kSendMs) {
            ++it;
            continue;
        }
        void* const cam = coop::interactable_sync::FindCamera(it->first);
        Aim a{};
        if (cam && Read(cam, a)) {
            const N::CameraAimPayload p = PayloadOf(it->first, a);
            if (s.SendReliable(N::ReliableKind::CameraAimState, &p, sizeof(p))) ++g_states;
            g_turned[it->first] = true;
            last = now;
        }
        it = g_dirty.erase(it);
    }
}

}  // namespace

void Install(N::Session* session) {
    g_session = session;
    if (g_watched) return;
    g_watched = true;
    const bool a = sg::WatchName(kRowSetAngle, kTagSet, &OnAnglePre, &OnAnglePost);
    const bool b = sg::WatchName(kRowAddAngle, kTagAdd, &OnAnglePre, &OnAnglePost);
    if (!a || !b) UE_LOGE("camera_aim_sync: a watch on the camera's setAngle or addAngle was refused");
}

void Tick() {
    if (g_watched && !g_settled) {
        sg::ResolvePendingNames();
        if (sg::NameWatchSettled(kRowSetAngle, kTagSet) && sg::NameWatchSettled(kRowAddAngle, kTagAdd)) {
            g_settled = true;
            if (sg::NameWatchLive(kRowSetAngle, kTagSet) && sg::NameWatchLive(kRowAddAngle, kTagAdd))
                UE_LOGI("camera_aim_sync: the watches on the camera's setAngle and addAngle are live");
            else
                UE_LOGE("camera_aim_sync: a camera angle watch is not live -- a turn shows on its own machine alone");
        }
    }
    if (!g_session || !g_session->connected()) return;
    N::Session& s = *g_session;
    const uint64_t now = NowMs();
    if (IsHost()) {
        for (uint8_t slot = 1; slot < N::kMaxPeers; ++slot) {
            Slot& sl = g_slots[slot];
            sl.queue.Serve(kBudget, NowMs, [&](const N::CameraAimPayload& p) {
                if (!Execute(s, p, slot)) return N::Served::Wait;
                sl.waitSaid = false;
                return N::Served::Done;
            });
        }
        if (!g_dirty.empty()) HostFlush(s, now);
        return;
    }
    if (!g_pending.empty() && now >= g_nextRetry) {
        g_nextRetry = now + 500;
        for (auto it = g_pending.begin(); it != g_pending.end();) {
            void* const cam = coop::interactable_sync::FindCamera(it->first);
            if (cam && Apply(cam, {it->second.p.rotX, it->second.p.rotY, it->second.p.zoom})) {
                UE_LOGI("camera_aim_sync: CLIENT camera '%ls' turned to the host's once it could be named", it->first.c_str());
                ++g_applied;
                it = g_pending.erase(it);
            } else if (now > it->second.until) {
                UE_LOGW("camera_aim_sync: CLIENT camera '%ls' never came to be named -- the host's aim dropped",
                        it->first.c_str());
                it = g_pending.erase(it);
            } else {
                ++it;
            }
        }
    }
    if (!g_want.empty()) ClientFlush(s, now);
}

void OnAsk(int senderSlot, const N::CameraAimPayload& p) {
    if (!IsHost() || senderSlot <= 0 || senderSlot >= static_cast<int>(N::kMaxPeers)) return;
    Slot& sl = g_slots[static_cast<uint8_t>(senderSlot)];
    if (!Finite(p)) {
        ++g_denied;
        return;
    }
    N::CameraAimPayload copy = p;
    if (!sl.queue.Push(std::move(copy), kMaxPending)) {
        ++g_full;
        const uint64_t now = NowMs();
        if (now >= sl.nextSayMs) {
            sl.nextSayMs = now + kSayMs;
            UE_LOGW("camera_aim_sync: HOST slot %d's turn queue is full -- its turns are refused until it drains", senderSlot);
        }
    }
}

void OnState(const N::CameraAimPayload& p) {
    if (!IsClient() || !Finite(p)) return;
    const std::wstring key = N::StringFromWireKey(p.key);
    // The host's answer is the base again, unless this player turned on since its last ask.
    const auto w = g_want.find(key);
    if (w != g_want.end() && !w->second.dirty && NowMs() - w->second.lastSent >= kSendMs) g_want.erase(w);
    void* const cam = key.empty() ? nullptr : coop::interactable_sync::FindCamera(key);
    if (!cam) {
        if (!g_pending.count(key))
            UE_LOGI("camera_aim_sync: CLIENT camera '%ls' is not here yet -- the host's aim waits for it", key.c_str());
        g_pending[key] = PendingAim{p, NowMs() + kPendingMs};
        return;
    }
    g_pending.erase(key);
    if (!Apply(cam, {p.rotX, p.rotY, p.zoom})) return;
    if (g_applied == 0)
        UE_LOGI("camera_aim_sync: CLIENT camera '%ls' turned to the host's (%.1f, %.1f) zoom %.1f", key.c_str(), p.rotX,
                p.rotY, p.zoom);
    ++g_applied;
}

void SendJoinSnapshotForSlot(int slot) {
    if (!IsHost() || slot <= 0 || JoinOff()) return;
    for (const auto& kv : g_turned)
        SendStateTo(*g_session, static_cast<uint8_t>(slot), kv.first, coop::interactable_sync::FindCamera(kv.first));
}

void OnDisconnect() {
    if (g_asks || g_states || g_applied || g_denied || g_full)
        UE_LOGI("camera_aim_sync: session end -- client asks %u, host states %u, turns applied %u, refused %u, queue full %u",
                g_asks, g_states, g_applied, g_denied, g_full);
    g_want.clear();
    g_pending.clear();
    g_dirty.clear();
    g_told.clear();
    g_turned.clear();
    g_asks = g_states = g_applied = g_denied = g_full = 0;
}

}  // namespace coop::camera_aim_sync
