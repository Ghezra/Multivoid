// coop/interactables/camera_screen_sync.cpp -- see coop/interactables/camera_screen_sync.h.
//
// 0.9.0n. uicomp_camSlot_C's name box commit writes its `cam`'s `cameraName` (an empty box keeps the old name) and
// shows it. ui_tvInterface_C's search box commit runs its TV's (`radio`) bindCamera(FName of the text), which walks
// gamemode.allSecurityCameras (every camera adds itself at its begin play) for that `cameraName`, sets `bindedCamera`
// and points the camera's captures at a new render target the TV's security material shows, then setAsSecurity(found):
// it says "no update" and returns when `isSecurity` is that already, else sets it, the material, and the surveillance
// ticker's list. The TV saves neither.

#include "coop/interactables/camera_screen_sync.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/element/element.h"
#include "coop/element/intent_authority.h"
#include "coop/element/registry.h"
#include "coop/interactables/camera_toggle_intent.h"   // JudgeAtScreen: the camera slots are on a screen device
#include "coop/interactables/interactable_sync.h"
#include "coop/net/intent_bucket.h"
#include "coop/net/intent_queue.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/net/wire_key_util.h"
#include "coop/player/roster_ledger.h"   // PerSlotState
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/field_io.h"
#include "ue_wrap/core/fname_utils.h"
#include "ue_wrap/core/ftext_utils.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/facts/function_row.h"
#include "ue_wrap/world/world_instances.h"

#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>

namespace coop::camera_screen_sync {
namespace {

namespace N  = coop::net;
namespace R  = ue_wrap::reflection;
namespace EL = coop::element;
namespace sg = ue_wrap::script_gate;
namespace FI = ue_wrap::field_io;

UE_FACT_FN(kRowSlotCommit, "camera_screen_sync", L"uicomp_camSlot_C",
           L"BndEvt__umg_camSlot_EditableTextBox_342_K2Node_ComponentBoundEvent_2_OnEditableTextBoxCommittedEvent__DelegateSignature",
           Declared);
UE_FACT_FN(kRowSetAsSecurity, "camera_screen_sync", L"prop_tv2_C", L"setAsSecurity", Declared);
UE_FACT_FN(kRowBindCamera, "camera_screen_sync", L"prop_tv2_C", L"bindCamera", Declared);
UE_FACT_FN(kRowSaveInit, "camera_screen_sync", L"prop_camera_bad_C", L"saveInit", Declared);
constexpr int kTagName = 0x43535301, kTagTv = 0x43535302, kTagBind = 0x43535303, kTagSaveInit = 0x43535304;  // 'CSS'

constexpr float kReachUU = 400.f;                // a screen device's camera slots, a TV's interface
constexpr N::IntentBudget kBudget{4.0f, 4.0f};   // a rename or a pick is a press, not a held control
constexpr size_t kMaxPending = 8;
constexpr uint64_t kSayMs = 10000;

N::Session* g_session = nullptr;
bool g_watched = false;
bool g_applying = false;
std::unordered_map<std::wstring, std::wstring> g_names;   // HOST: camera key -> name, renamed this session
std::unordered_map<uint32_t, std::wstring> g_tvs;         // HOST: TV eid -> camera key ("" none), changed this session
// HOST: camera key -> the name every client was last told, its default `CAM_<n>` too: a camera that comes after a
// join (an Omega turned on, a camera built) is numbered apart on each machine unless the host names it.
std::unordered_map<std::wstring, std::wstring> g_told;
std::vector<ue_wrap::CachedObjRef> g_toName;   // HOST: the cameras that named themselves, not told yet
// CLIENT: a host's name for a camera this client cannot name yet (a joiner's Kerfur camera before its Omega's element
// id), tried again each half second for up to a minute.
struct PendingName {
    std::wstring name;
    uint64_t until;
};
std::unordered_map<std::wstring, PendingName> g_pendingNames;
uint64_t g_nextRetry = 0;
uint32_t g_asks = 0, g_states = 0, g_applied = 0, g_defaultsTold = 0, g_denied = 0, g_full = 0;

constexpr const wchar_t* kCameraClasses[] = {L"prop_camera_bad_C", L"prop_camera_C", L"prop_camera_good_C",
                                             L"prop_camera_ultra_C", L"prop_camera_s_C", L"prop_camera_cursed_C"};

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

void* ObjField(void* o, const wchar_t* name) {
    const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), name) : -1;
    void* const v = off >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(o) + off) : nullptr;
    return v && R::IsLive(v) ? v : nullptr;
}

bool ReadName(void* cam, std::wstring& out) {
    const int32_t off = cam ? R::FindPropertyOffset(R::ClassOf(cam), L"cameraName") : -1;
    if (off < 0) return false;
    out = FI::ReadFStringAt(cam, off);
    return true;
}

bool WriteName(void* cam, const std::wstring& name) {
    const int32_t off = cam ? R::FindPropertyOffset(R::ClassOf(cam), L"cameraName") : -1;
    return off >= 0 && FI::WriteFStringField(cam, off, name);
}

bool ReadSecurity(void* tv) {
    int32_t off = -1;
    uint8_t mask = 0;
    return tv && R::FindBoolProperty(R::ClassOf(tv), L"isSecurity", off, mask) &&
           (static_cast<const uint8_t*>(tv)[off] & mask) != 0;
}

uint32_t EidOf(void* obj) {
    const EL::ElementId eid = EL::Registry::Get().EidForActor(obj);
    return eid == EL::kInvalidId ? 0u : static_cast<uint32_t>(eid);
}

void* TvOf(uint32_t eid) {
    return eid ? EL::LiveActorOfType(static_cast<EL::ElementId>(eid), EL::ElementType::Prop) : nullptr;
}

// The camera the TV shows ("" none): its bound camera while it is a security screen.
std::wstring TvCamKey(void* tv) {
    void* const cam = ReadSecurity(tv) ? ObjField(tv, L"bindedCamera") : nullptr;
    return cam ? coop::interactable_sync::CameraKeyOf(cam) : std::wstring();
}

N::CameraNamePayload NamePayload(const std::wstring& key, const std::wstring& name) {
    N::CameraNamePayload p{};
    N::WireKeyFromString(key, p.key);
    const size_t n = name.size() < N::kCameraNameMax ? name.size() : N::kCameraNameMax;
    p.len = static_cast<uint16_t>(n);
    for (size_t i = 0; i < n; ++i) p.name[i] = static_cast<uint16_t>(name[i]);
    return p;
}

std::wstring NameOfPayload(const N::CameraNamePayload& p) {
    std::wstring s;
    for (uint16_t i = 0; i < p.len && i < N::kCameraNameMax; ++i) s.push_back(static_cast<wchar_t>(p.name[i]));
    return s;
}

N::TvCameraPayload TvPayload(uint32_t eid, const std::wstring& camKey) {
    N::TvCameraPayload p{};
    p.tvEid = eid;
    N::WireKeyFromString(camKey, p.camKey);
    return p;
}

bool Send(N::ReliableKind kind, const void* p, int len, int skip) {
    const bool ok = g_session->SendReliable(kind, p, len, skip);
    if (ok) ++(IsHost() ? g_states : g_asks);
    return ok;
}

// The TV turned to the camera `camKey` ("" off) here, by this machine's own copy of the camera's name.
bool BindTv(void* tv, const std::wstring& camKey) {
    if (TvCamKey(tv) == camKey) return true;
    bool valid = false;
    g_applying = true;
    if (!camKey.empty()) {
        void* const cam = coop::interactable_sync::FindCamera(camKey);
        std::wstring name;
        if (cam && ReadName(cam, name)) {
            ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(tv), L"bindCamera"));
            const R::FName fname = ue_wrap::fname_utils::StringToFName(name);
            if (f.valid() && f.SetRaw(L"name", &fname, sizeof(fname)) && ue_wrap::Call(tv, f)) valid = f.Get<bool>(L"validCamera");
        }
    }
    if (valid != ReadSecurity(tv)) {
        ue_wrap::ParamFrame s(R::FindDispatchFunctionCached(R::ClassOf(tv), L"setAsSecurity"));
        if (s.valid() && s.Set<bool>(L"isSecurity", valid)) ue_wrap::Call(tv, s);
    }
    g_applying = false;
    return camKey.empty() ? !ReadSecurity(tv) : valid;
}

// The camera of this machine whose name is `name`, as bindCamera finds it; "" when none.
std::wstring CameraKeyByName(const std::wstring& name) {
    for (const wchar_t* cls : kCameraClasses) {
        static void* found[128];
        const int n = ue_wrap::world_instances::Find(cls, found, 128);
        for (int i = 0; i < n; ++i) {
            std::wstring has;
            if (ReadName(found[i], has) && has == name) return coop::interactable_sync::CameraKeyOf(found[i]);
        }
    }
    return {};
}

bool Pressable(const sg::Call& c) { return IsClient() && !g_applying && c.object && !AskOff(); }

// ---- CLIENT: a rename or a TV pick is cancelled on its copy and asked of the host ---------------------------------

// The name box's commit: the text it committed is the name asked for its camera (an empty box keeps the old name).
sg::Verdict OnCommitPre(const sg::Call& call) {
    if (!Pressable(call)) return sg::Verdict::Run;
    void* const cam = ObjField(call.object, L"cam");
    const std::wstring key = cam ? coop::interactable_sync::CameraKeyOf(cam) : std::wstring();
    const int32_t off = call.function && call.locals ? R::FindPropertyOffset(call.function, L"Text") : -1;
    if (key.empty() || off < 0) return sg::Verdict::Run;
    const std::wstring name = ue_wrap::ftext_utils::FTextToString(call.locals + off);
    if (name.empty()) return sg::Verdict::Run;
    const N::CameraNamePayload p = NamePayload(key, name);
    Send(N::ReliableKind::CameraNameAsk, &p, sizeof(p), -1);
    UE_LOGI("camera_screen_sync: CLIENT camera '%ls' named '%ls' -- asked of the host", key.c_str(), name.c_str());
    return sg::Verdict::Cancel;
}

// A TV's search box: bindCamera(name), then setAsSecurity(found). The bind is cancelled and the camera it names kept;
// the setAsSecurity that follows asks the host for the TV to show it (or none, a switch-off with no bind before it).
struct Pick {
    std::wstring camKey;
    uint64_t at = 0;
};
std::unordered_map<void*, Pick> g_picks;
constexpr uint64_t kPickMs = 1000;

sg::Verdict OnBindPre(const sg::Call& call) {
    if (!Pressable(call) || !EidOf(call.object)) return sg::Verdict::Run;
    const int32_t off = call.function && call.locals ? R::FindPropertyOffset(call.function, L"name") : -1;
    if (off < 0) return sg::Verdict::Run;
    R::FName fname{};
    std::memcpy(&fname, call.locals + off, sizeof(fname));
    g_picks[call.object] = Pick{CameraKeyByName(R::ToString(fname)), ::GetTickCount64()};
    return sg::Verdict::Cancel;
}

sg::Verdict OnSecurityPre(const sg::Call& call) {
    if (!Pressable(call)) return sg::Verdict::Run;
    const uint32_t eid = EidOf(call.object);
    if (!eid) return sg::Verdict::Run;
    std::wstring camKey;
    const auto it = g_picks.find(call.object);
    if (it != g_picks.end() && ::GetTickCount64() - it->second.at <= kPickMs) {
        camKey = it->second.camKey;
    } else {
        const int32_t off = call.function && call.locals ? R::FindPropertyOffset(call.function, L"isSecurity") : -1;
        const bool on = off >= 0 && call.locals[off] != 0;
        camKey = on ? TvCamKey(call.object) : std::wstring();
    }
    if (it != g_picks.end()) g_picks.erase(it);
    const N::TvCameraPayload p = TvPayload(eid, camKey);
    Send(N::ReliableKind::TvCameraAsk, &p, sizeof(p), -1);
    UE_LOGI("camera_screen_sync: CLIENT TV eid %u to %ls%ls -- asked of the host", eid, camKey.empty() ? L"no camera" : L"camera ",
            camKey.c_str());
    return sg::Verdict::Cancel;
}

// ---- HOST ---------------------------------------------------------------------------------------------------------

// HOST: its own rename or TV pick ended: every client is told.
void OnCommitPost(const sg::Call& call) {
    if (g_applying || !IsHost()) return;
    void* const cam = ObjField(call.object, L"cam");
    std::wstring name;
    const std::wstring key = cam ? coop::interactable_sync::CameraKeyOf(cam) : std::wstring();
    if (key.empty() || !ReadName(cam, name)) return;
    const N::CameraNamePayload p = NamePayload(key, name);
    g_names[key] = name;
    g_told[key] = name;
    Send(N::ReliableKind::CameraNameState, &p, sizeof(p), -1);
    UE_LOGI("camera_screen_sync: HOST camera '%ls' named '%ls' -- sent", key.c_str(), name.c_str());
}

void OnSecurityPost(const sg::Call& call) {
    if (g_applying || !IsHost() || !call.object) return;
    const uint32_t eid = EidOf(call.object);
    if (!eid) return;
    const std::wstring camKey = TvCamKey(call.object);
    const N::TvCameraPayload p = TvPayload(eid, camKey);
    g_tvs[eid] = camKey;
    Send(N::ReliableKind::TvCameraState, &p, sizeof(p), -1);
    UE_LOGI("camera_screen_sync: HOST TV eid %u shows %ls%ls -- sent", eid, camKey.empty() ? L"no camera" : L"camera ",
            camKey.c_str());
}

// One sender: its queued renames and TV picks with their buckets, and the latches that clear with its occupant.
struct Slot {
    N::IntentQueue<N::CameraNamePayload> names;
    N::IntentQueue<N::TvCameraPayload> tvs;
    uint64_t nextSayMs = 0;
    bool waitSaid = false;
};
coop::roster_ledger::PerSlotState<Slot> g_slots;

void Deny(uint8_t slot, const char* what, const std::wstring& key, const char* why) {
    ++g_denied;
    if (g_denied <= 3 || g_denied % 20 == 0)
        UE_LOGI("camera_screen_sync: HOST DENY slot=%u %s '%ls' -- %s (#%u)", static_cast<unsigned>(slot), what, key.c_str(),
                why, g_denied);
}

// The verdict's words, for a refusal line.
void WhyOf(const EL::IntentSubject& s, const char* at, char (&out)[96]) {
    std::snprintf(out, sizeof out, "%s (%.0f uu of %.0f, %s)", EL::OutcomeName(s.outcome), s.distUU, s.reachUU, at);
}

// HOST: one rename. False when the sender has no body here yet: it waits, spending no token.
bool ExecuteName(N::Session& s, const N::CameraNamePayload& p, uint8_t slot) {
    const std::wstring key = N::StringFromWireKey(p.key), name = NameOfPayload(p);
    void* const cam = key.empty() ? nullptr : coop::interactable_sync::FindCamera(key);
    std::wstring now;
    if (!cam || !ReadName(cam, now)) {
        Deny(slot, "rename of camera", key, "this world holds no camera by that key");
        return true;
    }
    int screens = 0;
    const EL::IntentSubject sub = coop::camera_toggle_intent::JudgeAtScreen(s, slot, kReachUU, screens);
    if (sub.outcome == EL::IntentOutcome::NoBody) return false;
    char why[96] = "";
    if (screens == 0) std::snprintf(why, sizeof why, "no device in this world shows the camera slots");
    else if (!sub && !JudgeOff()) WhyOf(sub, "the nearest screen device", why);
    else if (name.empty() || !WriteName(cam, name)) std::snprintf(why, sizeof why, "the name did not take");
    if (why[0]) {
        Deny(slot, "rename of camera", key, why);
        const N::CameraNamePayload back = NamePayload(key, now);   // the host's name answers the asker
        s.SendReliableToSlot(slot, N::ReliableKind::CameraNameState, &back, sizeof(back));
        return true;
    }
    g_names[key] = name;
    g_told[key] = name;
    ++g_applied;
    Send(N::ReliableKind::CameraNameState, &p, sizeof(p), -1);
    UE_LOGI("camera_screen_sync: HOST slot %u named camera '%ls' '%ls'", static_cast<unsigned>(slot), key.c_str(), name.c_str());
    return true;
}

// HOST: one TV pick, judged at the TV, whose interface the search box is on.
bool ExecuteTv(N::Session& s, const N::TvCameraPayload& p, uint8_t slot) {
    void* const tv = TvOf(p.tvEid);
    const std::wstring camKey = N::StringFromWireKey(p.camKey);
    if (!tv) {
        Deny(slot, "TV pick of", camKey, "this world holds no TV by that element id");
        return true;
    }
    const EL::IntentSubject sub = EL::IntentTarget::ForClientIntent(s, slot, kReachUU).Authorize(tv);
    if (sub.outcome == EL::IntentOutcome::NoBody) return false;
    char why[96] = "";
    if (!sub && !JudgeOff()) WhyOf(sub, "the TV", why);
    else if (!camKey.empty() && !coop::interactable_sync::FindCamera(camKey))
        std::snprintf(why, sizeof why, "this world holds no camera by that key");
    else if (!BindTv(tv, camKey)) std::snprintf(why, sizeof why, "the TV did not bind to it");
    if (why[0]) {
        Deny(slot, "TV pick of", camKey, why);
        const N::TvCameraPayload back = TvPayload(p.tvEid, TvCamKey(tv));   // the host's TV answers the asker
        s.SendReliableToSlot(slot, N::ReliableKind::TvCameraState, &back, sizeof(back));
        return true;
    }
    g_tvs[p.tvEid] = camKey;
    ++g_applied;
    Send(N::ReliableKind::TvCameraState, &p, sizeof(p), -1);
    UE_LOGI("camera_screen_sync: HOST slot %u's TV eid %u shows camera '%ls'", static_cast<unsigned>(slot), p.tvEid,
            camKey.c_str());
    return true;
}

template <class P>
void Queue(N::IntentQueue<P>& q, Slot& sl, const P& p, int senderSlot) {
    P copy = p;
    if (q.Push(std::move(copy), kMaxPending)) return;
    ++g_full;
    const uint64_t now = ::GetTickCount64();
    if (now >= sl.nextSayMs) {
        sl.nextSayMs = now + kSayMs;
        UE_LOGW("camera_screen_sync: HOST slot %d's queue is full -- its renames and TV picks are refused until it drains",
                senderSlot);
    }
}

// HOST: a camera's saveInit gave it its place in the list of cameras and, unnamed, its default name: it is named to the
// clients at the next tick (its key may be written after). With nobody here nothing is kept: a joiner is told every name.
// The cursed camera's own scramble of its name, each tick of an hour, is each machine's and is not told.
void OnSaveInitPost(const sg::Call& call) {
    static const bool off = coop::config::ReadEnv("VOTVCOOP_CAMERA_NAMES_OFF") == "1";   // the camname probe's red
    if (off || !IsHost() || !g_session->connected() || !call.object) return;
    ue_wrap::CachedObjRef ref;
    ref.Set(call.object);
    g_toName.push_back(ref);
}

// HOST: the cameras that named themselves, each to every client. One with no key yet (an Omega's camera before the host has
// given the Omega its element id) waits for it.
void TellNames() {
    size_t keep = 0;
    for (size_t i = 0; i < g_toName.size(); ++i) {
        void* const cam = g_toName[i].Get();
        std::wstring name;
        if (!cam || !ReadName(cam, name) || name.empty()) continue;
        const std::wstring key = coop::interactable_sync::CameraKeyOf(cam);
        if (key.empty()) {
            g_toName[keep++] = g_toName[i];
            continue;
        }
        auto it = g_told.find(key);
        if (it != g_told.end() && it->second == name) continue;
        const N::CameraNamePayload p = NamePayload(key, name);
        if (!Send(N::ReliableKind::CameraNameState, &p, sizeof(p), -1)) {
            g_toName[keep++] = g_toName[i];
            continue;
        }
        g_told[key] = name;
        if (++g_defaultsTold <= 8)
            UE_LOGI("camera_screen_sync: HOST camera '%ls' is '%ls' -- named to every client", key.c_str(), name.c_str());
    }
    g_toName.resize(keep);
}

}  // namespace

void Install(N::Session* session) {
    g_session = session;
    if (g_watched) return;
    g_watched = true;
    const bool a = sg::WatchName(kRowSlotCommit, kTagName, &OnCommitPre, &OnCommitPost);
    const bool b = sg::WatchName(kRowSetAsSecurity, kTagTv, &OnSecurityPre, &OnSecurityPost);
    const bool c = sg::WatchName(kRowBindCamera, kTagBind, &OnBindPre, nullptr);
    const bool d = sg::WatchName(kRowSaveInit, kTagSaveInit, nullptr, &OnSaveInitPost);
    if (!a || !b || !c || !d)
        UE_LOGE("camera_screen_sync: a watch on the camera slot's name, a camera's saveInit or the TV's bindCamera or "
                "setAsSecurity was refused");
}

void Tick() {
    const uint64_t now = ::GetTickCount64();
    if (IsHost() && g_session->connected()) {
        if (!g_toName.empty()) TellNames();
        N::Session& s = *g_session;
        for (uint8_t slot = 1; slot < N::kMaxPeers; ++slot) {
            Slot& sl = g_slots[slot];
            sl.names.Serve(kBudget, ::GetTickCount64, [&](const N::CameraNamePayload& p) {
                return ExecuteName(s, p, slot) ? N::Served::Done : N::Served::Wait;
            });
            sl.tvs.Serve(kBudget, ::GetTickCount64, [&](const N::TvCameraPayload& p) {
                return ExecuteTv(s, p, slot) ? N::Served::Done : N::Served::Wait;
            });
        }
    }
    if (IsClient() && !g_pendingNames.empty() && now >= g_nextRetry) {
        g_nextRetry = now + 500;
        for (auto it = g_pendingNames.begin(); it != g_pendingNames.end();) {
            void* const cam = coop::interactable_sync::FindCamera(it->first);
            if (cam && WriteName(cam, it->second.name)) {
                ++g_applied;
                UE_LOGI("camera_screen_sync: CLIENT camera '%ls' named the host's '%ls' once it could be named",
                        it->first.c_str(), it->second.name.c_str());
                it = g_pendingNames.erase(it);
            } else if (now > it->second.until) {
                it = g_pendingNames.erase(it);
            } else {
                ++it;
            }
        }
    }
}

void OnNameAsk(int senderSlot, const N::CameraNamePayload& p) {
    if (!IsHost() || senderSlot <= 0 || senderSlot >= static_cast<int>(N::kMaxPeers)) return;
    Queue(g_slots[static_cast<uint8_t>(senderSlot)].names, g_slots[static_cast<uint8_t>(senderSlot)], p, senderSlot);
}

void OnNameState(const N::CameraNamePayload& p) {
    if (!IsClient()) return;
    const std::wstring key = N::StringFromWireKey(p.key), name = NameOfPayload(p);
    void* const cam = key.empty() ? nullptr : coop::interactable_sync::FindCamera(key);
    if (key.empty() || name.empty()) return;
    if (!cam || !WriteName(cam, name)) {
        g_pendingNames[key] = PendingName{name, ::GetTickCount64() + 60000};
        return;
    }
    g_pendingNames.erase(key);
    ++g_applied;
    UE_LOGI("camera_screen_sync: CLIENT camera '%ls' named the host's '%ls'", key.c_str(), name.c_str());
}

void OnTvAsk(int senderSlot, const N::TvCameraPayload& p) {
    if (!IsHost() || senderSlot <= 0 || senderSlot >= static_cast<int>(N::kMaxPeers)) return;
    Queue(g_slots[static_cast<uint8_t>(senderSlot)].tvs, g_slots[static_cast<uint8_t>(senderSlot)], p, senderSlot);
}

void OnTvState(const N::TvCameraPayload& p) {
    if (!IsClient()) return;
    void* const tv = TvOf(p.tvEid);
    const std::wstring camKey = N::StringFromWireKey(p.camKey);
    const bool ok = tv && BindTv(tv, camKey);
    if (ok) ++g_applied;
    UE_LOGI("camera_screen_sync: CLIENT TV eid %u to the host's camera '%ls' (bound=%d)", p.tvEid, camKey.c_str(),
            ok ? 1 : 0);
}

void SendJoinSnapshotForSlot(int slot) {
    if (!IsHost() || slot <= 0 || JoinOff()) return;
    // Every camera's name, not only those renamed: an unnamed camera takes CAM_<n> by its place in each machine's own
    // list of cameras, so the same camera is numbered apart on each peer, and a TV is found by that name.
    std::unordered_map<std::wstring, std::wstring> all = g_names;
    for (const wchar_t* cls : kCameraClasses) {
        static void* found[128];
        const int n = ue_wrap::world_instances::Find(cls, found, 128);
        for (int i = 0; i < n; ++i) {
            const std::wstring key = coop::interactable_sync::CameraKeyOf(found[i]);
            std::wstring name;
            if (!key.empty() && !all.count(key) && ReadName(found[i], name) && !name.empty()) all[key] = name;
        }
    }
    for (const auto& kv : all) {
        const N::CameraNamePayload p = NamePayload(kv.first, kv.second);
        if (g_session->SendReliableToSlot(static_cast<uint8_t>(slot), N::ReliableKind::CameraNameState, &p, sizeof(p)))
            ++g_states;
    }
    for (const auto& kv : g_tvs) {
        const N::TvCameraPayload p = TvPayload(kv.first, kv.second);
        if (g_session->SendReliableToSlot(static_cast<uint8_t>(slot), N::ReliableKind::TvCameraState, &p, sizeof(p)))
            ++g_states;
    }
}

void OnDisconnect() {
    if (g_asks || g_states || g_applied || g_denied || g_full)
        UE_LOGI("camera_screen_sync: session end -- client asks %u, host states %u (defaults named %u), applied %u, "
                "refused %u, queue full %u", g_asks, g_states, g_defaultsTold, g_applied, g_denied, g_full);
    g_names.clear();
    g_told.clear();
    g_toName.clear();
    g_defaultsTold = 0;
    g_tvs.clear();
    g_pendingNames.clear();
    g_picks.clear();
    g_asks = g_states = g_applied = g_denied = g_full = 0;
}

}  // namespace coop::camera_screen_sync
