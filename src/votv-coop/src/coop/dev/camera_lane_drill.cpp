// coop/dev/camera_lane_drill.cpp -- see coop/dev/camera_lane_drill.h.
//
// The words of the DevDrillMarker lane (tag kCameraLane): the kind in the high byte, a value in the low 24 bits (an aim's
// three targets each a signed 16-bit whole number). Host to all: kGo (the asker's part starts), kTv (the drill TV's element
// id). Asker to host: kPressed, and its copy's aim (kAsk*). Witness to host, each second after kGo (or its world, the join
// arm): its copy's aim (kWit*) and whether its TV shows the camera (kWitTv).

#include "coop/dev/camera_lane_drill.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/dev/director/director.h"
#include "coop/dev/drill_marker.h"
#include "coop/dev/drill_props.h"
#include "coop/element/element.h"
#include "coop/element/registry.h"
#include "coop/interactables/interactable_sync.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/session/rig_verdict.h"

#include "ue_wrap/core/call.h"
#include "ue_wrap/core/class_resolve.h"
#include "ue_wrap/core/field_io.h"
#include "ue_wrap/core/fname_utils.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/devices/laptop.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/world/world_instances.h"

#include <chrono>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>

namespace coop::dev::camera_lane_drill {
namespace {

namespace N  = coop::net;
namespace DM = coop::dev::drill_marker;
namespace RV = coop::rig_verdict;
namespace R  = ue_wrap::reflection;
namespace E  = ue_wrap::engine;

enum class Arm : uint8_t { Off, Aim, Tv, Far, Join };
constexpr const char* kTags[] = {"camlane", "camlane-aim", "camlane-tv", "camlane-far", "camlane-join"};
enum Word : uint32_t { kGo = 1, kTv = 2, kPressed = 3, kWitX = 0x10, kWitY, kWitZoom, kWitTv, kAskX = 0x20, kAskY, kAskZoom };
constexpr float kWantX = 30.f, kWantY = -10.f, kWantZoom = 60.f;   // the asker's (and the join arm's host's) setAngle
constexpr uint64_t kBoundMs = 240000, kJudgeMs = 10000, kFarMs = 6000, kReportMs = 1000;

N::Session* g_session = nullptr;
bool g_ended = false;
uint64_t g_t0 = 0, g_goAt = 0, g_pressedAt = 0, g_nextReport = 0, g_witReadyAt = 0;
uint32_t g_read = 0;
bool g_go = false, g_pressed = false, g_seeded = false;
uint32_t g_tvEid = 0;
void* g_tvRef = nullptr;   // HOST: the drill's TV
std::shared_ptr<coop::director::BackgroundWalk> g_walk;
// HOST: the asker's and the witness's last reported copies.
struct Report {
    int x = 0, y = 0, zoom = 0, tv = -1;
    bool aim = false;
};
Report g_wit, g_ask;
int g_x0 = 0, g_y0 = 0, g_zoom0 = 0;   // HOST: the camera's aim before the press

uint64_t Now() {
    return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());
}
Arm CurrentArm() {
    static const Arm a = [] {
        const std::string v = coop::config::ResolveEnum(::coop::config_registry::rows::camera_lane_drill);
        return v == "aim" ? Arm::Aim : v == "tv" ? Arm::Tv : v == "far" ? Arm::Far : v == "join" ? Arm::Join : Arm::Off;
    }();
    return a;
}
void Finish(RV::Outcome o, const char* why) {
    if (g_ended) return;
    g_ended = true;
    RV::Say(kTags[static_cast<int>(CurrentArm())], o, "%s", why);
    if (g_walk) coop::director::CancelBackgroundWalk(*g_walk);
}

float* FloatField(void* o, const wchar_t* name) {
    const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), name) : -1;
    return off >= 0 ? reinterpret_cast<float*>(static_cast<char*>(o) + off) : nullptr;
}
bool ReadBool(void* o, const wchar_t* name) {
    int32_t off = -1;
    uint8_t mask = 0;
    return o && R::FindBoolProperty(R::ClassOf(o), name, off, mask) && off >= 0 && (static_cast<uint8_t*>(o)[off] & mask);
}
void* ObjField(void* o, const wchar_t* name) {
    const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), name) : -1;
    void* const v = off >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(o) + off) : nullptr;
    return v && R::IsLive(v) ? v : nullptr;
}

// camera_lane_class: the one camera class the drill turns, the host laying one when its world has none; empty, any.
const std::wstring& ClassOnly() {
    static const std::wstring v = [] {
        const std::string c = coop::config::ResolveString(::coop::config_registry::rows::camera_lane_class);
        return std::wstring(c.begin(), c.end());
    }();
    return v;
}

// The drill's camera on every peer alike: the world's turning camera (no Kerfur's) of smallest key.
std::wstring CameraKey() {
    static const wchar_t* const kClasses[] = {L"prop_camera_bad_C", L"prop_camera_C", L"prop_camera_good_C",
                                              L"prop_camera_ultra_C", L"prop_camera_s_C", L"prop_camera_cursed_C"};
    std::wstring best;
    for (const wchar_t* cls : kClasses) {
        if (!ClassOnly().empty() ? ClassOnly() != cls : std::wstring(cls) == L"prop_camera_cursed_C") continue;
        void* found[128];
        const int32_t n = ue_wrap::world_instances::Find(cls, found, 128);
        for (int32_t i = 0; i < n; ++i) {
            const std::wstring k = coop::interactable_sync::CameraKeyOf(found[i]);
            if (k.empty() || k.rfind(L"kerfur:", 0) == 0 || ReadBool(found[i], L"ignoreMove")) continue;
            if (best.empty() || k < best) best = k;
        }
    }
    return best;
}
bool ReadAim(void* cam, int& x, int& y, int& zoom) {
    const float* fx = FloatField(cam, L"rot_x");
    const float* fy = FloatField(cam, L"rot_y");
    const float* fz = FloatField(cam, L"zoom");
    if (!fx || !fy || !fz) return false;
    x = static_cast<int>(std::lround(*fx)), y = static_cast<int>(std::lround(*fy)), zoom = static_cast<int>(std::lround(*fz));
    return true;
}
bool Turn(void* cam) {
    ue_wrap::ParamFrame f(cam ? R::FindDispatchFunctionCached(R::ClassOf(cam), L"setAngle") : nullptr);
    return f.valid() && f.Set<float>(L"rot_x", kWantX) && f.Set<float>(L"rot_y", kWantY) && f.Set<float>(L"zoom", kWantZoom) &&
           ue_wrap::Call(cam, f);
}
// A TV bound to the camera by the camera's name on this copy and set as a security screen, as its search box does.
bool Bind(void* tv, void* cam) {
    static bool s_said = false;
    const auto no = [](const char* why) {
        if (!s_said) UE_LOGI("[CAMLANE] the TV pick did not run: %s", why);
        s_said = true;
        return false;
    };
    const int32_t off = cam ? R::FindPropertyOffset(R::ClassOf(cam), L"cameraName") : -1;
    if (!tv) return no("no TV of the host's element id here (see the eid line above)");
    if (off < 0) return no("the camera has no cameraName");
    const R::FName name = ue_wrap::fname_utils::StringToFName(ue_wrap::field_io::ReadFStringAt(cam, off));
    ue_wrap::ParamFrame b(R::FindDispatchFunctionCached(R::ClassOf(tv), L"bindCamera"));
    if (!b.valid() || !b.SetRaw(L"name", &name, sizeof(name))) return no("bindCamera's frame did not take the name");
    ue_wrap::Call(tv, b);
    ue_wrap::ParamFrame s(R::FindDispatchFunctionCached(R::ClassOf(tv), L"setAsSecurity"));
    if (!s.valid() || !s.Set<bool>(L"isSecurity", true)) return no("setAsSecurity's frame did not take isSecurity");
    ue_wrap::Call(tv, s);
    return true;
}
// The TV shows the camera: a security screen bound to it.
int ShowsCamera(void* tv, const std::wstring& key) {
    if (!tv || !R::IsLive(tv)) return -1;
    void* const cam = ReadBool(tv, L"isSecurity") ? ObjField(tv, L"bindedCamera") : nullptr;
    return cam && coop::interactable_sync::CameraKeyOf(cam) == key ? 1 : 0;
}
uint32_t EidOf(void* actor) {
    const coop::element::ElementId e = actor ? coop::element::Registry::Get().EidForActor(actor) : coop::element::kInvalidId;
    return e == coop::element::kInvalidId ? 0u : static_cast<uint32_t>(e);
}
void* TvOf(uint32_t eid) {
    return eid ? coop::element::LiveActorOfType(static_cast<coop::element::ElementId>(eid), coop::element::ElementType::Prop)
               : nullptr;
}

uint32_t W(uint32_t kind, int v) { return (kind << 24) | (static_cast<uint32_t>(v) & 0xFFFFu); }
uint32_t WEid(uint32_t kind, uint32_t eid) { return (kind << 24) | (eid & 0xFFFFFFu); }
int V(uint32_t w) { return static_cast<int16_t>(w & 0xFFFFu); }
void Send(uint32_t w) { if (g_session) DM::Send(*g_session, DM::Tag::kCameraLane, w); }

// ---- HOST ----

void* HostTv() {
    if (g_tvRef && R::IsLive(g_tvRef)) return g_tvRef;
    void* const me = coop::players::Registry::Get().Local();
    ue_wrap::laptop::EnsureResolved();
    void* const anchor = CurrentArm() == Arm::Join ? me : ue_wrap::laptop::Instance();
    ue_wrap::FVector at{};
    void* const cls = ue_wrap::class_resolve::ResolveClass(L"prop_tv2_C", ue_wrap::class_resolve::AnyFamily(),
                                                           ue_wrap::class_resolve::Load::Immediate).cls;
    if (!me || !anchor || !cls || !E::TryGetActorLocation(anchor, at)) return nullptr;
    void* tv = nullptr;
    if (coop::dev::drill_props::DropOnFloor(me, cls, nullptr, at.X + 120.f, at.Y, at.Z + 60.f, 400.f, 30.f, 20.f, &tv) !=
        coop::dev::drill_props::Drop::Spawned)
        return nullptr;
    g_tvRef = tv;
    return tv;
}

void HostRead() {
    while (g_read < DM::Count(DM::Tag::kCameraLane)) {
        const uint32_t w = DM::TokenAt(DM::Tag::kCameraLane, g_read++);
        switch (w >> 24) {
        case kPressed: if (!g_pressed) { g_pressed = true; g_pressedAt = Now(); } break;
        case kWitX: g_wit.x = V(w), g_wit.aim = true; break;
        case kWitY: g_wit.y = V(w); break;
        case kWitZoom: g_wit.zoom = V(w); break;
        case kWitTv: g_wit.tv = V(w); break;
        case kAskX: g_ask.x = V(w), g_ask.aim = true; break;
        case kAskY: g_ask.y = V(w); break;
        case kAskZoom: g_ask.zoom = V(w); break;
        default: break;
        }
    }
}

bool Near(int a, float b) { return std::fabs(static_cast<float>(a) - b) <= 1.f; }

// HOST: one camera of the drill's class laid by the laptop, once, when the world has none.
void HostLayCamera() {
    static bool s_laid = false;
    if (s_laid || ClassOnly().empty()) return;
    void* const me = coop::players::Registry::Get().Local();
    ue_wrap::laptop::EnsureResolved();
    void* const laptop = ue_wrap::laptop::Instance();
    void* const cls = ue_wrap::class_resolve::ResolveClass(ClassOnly().c_str(), ue_wrap::class_resolve::AnyFamily(),
                                                           ue_wrap::class_resolve::Load::Immediate).cls;
    ue_wrap::FVector at{};
    if (!me || !laptop || !cls || !E::TryGetActorLocation(laptop, at)) return;
    s_laid = true;
    void* cam = nullptr;
    const auto d = coop::dev::drill_props::DropOnFloor(me, cls, nullptr, at.X - 120.f, at.Y, at.Z + 60.f, 400.f, 30.f, 20.f, &cam);
    UE_LOGI("[CAMLANE] HOST laid a %ls by the laptop (spawned=%d)", ClassOnly().c_str(),
            d == coop::dev::drill_props::Drop::Spawned ? 1 : 0);
}

void HostTick(N::Session& s) {
    const Arm arm = CurrentArm();
    if (CameraKey().empty()) HostLayCamera();
    const std::wstring key = CameraKey();
    void* const cam = key.empty() ? nullptr : coop::interactable_sync::FindCamera(key);
    if (!cam) return;
    HostRead();
    int hx = 0, hy = 0, hz = 0;
    ReadAim(cam, hx, hy, hz);
    if (arm == Arm::Join) {
        if (!g_seeded && s.IsSlotWorldReady(1)) {   // before the witness joins: the host's own turn and TV
            void* const tv = HostTv();
            g_seeded = tv && EidOf(tv) && Turn(cam) && Bind(tv, cam);
            if (g_seeded) {
                g_tvEid = EidOf(tv);
                UE_LOGI("[CAMLANE] HOST seeded: camera '%ls' turned, TV eid %u bound", key.c_str(), g_tvEid);
            }
        }
        if (g_seeded && s.IsSlotWorldReady(2)) {
            if (!g_go) { g_go = true; g_goAt = Now(); Send(WEid(kTv, g_tvEid)); Send(W(kGo, 0)); }
            if (g_wit.aim && g_wit.tv >= 0 && Now() - g_goAt > 3000) {
                const bool aim = g_wit.x == hx && g_wit.y == hy && g_wit.zoom == hz;
                if (aim && g_wit.tv == 1) return Finish(RV::Outcome::Pass, "the joiner's camera and TV took the host's from the join");
                if (Now() - g_goAt > kJudgeMs)
                    return Finish(RV::Outcome::Fail, aim ? "the joiner's TV did not take the host's camera"
                                                         : "the joiner's copy of the camera did not take the host's aim");
            }
        }
        return;
    }
    if (!g_go) {
        if (!s.IsSlotWorldReady(1) || !s.IsSlotWorldReady(2)) return;
        if (arm == Arm::Tv) {
            void* const tv = HostTv();
            if (!tv) return;
            g_tvEid = EidOf(tv);
            if (!g_tvEid) return;
            Send(WEid(kTv, g_tvEid));
        }
        g_x0 = hx, g_y0 = hy, g_zoom0 = hz;
        if (Near(hx, kWantX) && Near(hy, kWantY) && Near(hz, kWantZoom))
            return Finish(RV::Outcome::Invalid, "the camera already holds the drill's aim");
        g_go = true;
        g_goAt = Now();
        Send(W(kGo, 0));
        UE_LOGI("[CAMLANE] HOST go: camera '%ls' at (%d, %d) zoom %d", key.c_str(), hx, hy, hz);
        return;
    }
    if (!g_pressed) return;
    const uint64_t since = Now() - g_pressedAt;
    const bool hostTurned = Near(hx, kWantX) && Near(hy, kWantY) && Near(hz, kWantZoom);
    const bool askTurned = g_ask.aim && Near(g_ask.x, kWantX) && Near(g_ask.y, kWantY) && Near(g_ask.zoom, kWantZoom);
    if (arm == Arm::Far) {
        if (hostTurned) return Finish(RV::Outcome::Fail, "the turn from out of every screen device's reach ran on the host");
        if (since < kFarMs) return;
        if (askTurned) return Finish(RV::Outcome::Fail, "the asker's copy turned on its own and kept it");
        return Finish(RV::Outcome::Pass, "the far turn was refused: the host's camera and the asker's copy kept the host's aim");
    }
    if (arm == Arm::Aim) {
        if (hostTurned && g_wit.aim && g_wit.x == hx && g_wit.y == hy && g_wit.zoom == hz)
            return Finish(RV::Outcome::Pass, "the asker's turn ran on the host and the witness's copy took it");
        if (since < kJudgeMs) return;
        if (!hostTurned) return Finish(RV::Outcome::Fail, askTurned ? "the asker's copy turned on its own; the host's never did"
                                                                    : "the asker's turn never reached the host's camera");
        return Finish(RV::Outcome::Fail, "the witness's copy did not take the host's aim");
    }
    // Tv
    const int hostTv = ShowsCamera(TvOf(g_tvEid), key);
    if (hostTv == 1 && g_wit.tv == 1) return Finish(RV::Outcome::Pass, "the asker's pick bound the host's TV and the witness's took it");
    if (since < kJudgeMs) return;
    Finish(RV::Outcome::Fail, hostTv != 1 ? "the asker's pick never bound the host's TV" : "the witness's TV did not take the host's camera");
}

// ---- CLIENTS ----

void PeerTick(N::Session& s) {
    (void)s;
    const int me = coop::players::Registry::Get().LocalPeerId();
    while (g_read < DM::Count(DM::Tag::kCameraLane)) {
        const uint32_t w = DM::TokenAt(DM::Tag::kCameraLane, g_read++);
        if ((w >> 24) == kGo && !g_go) { g_go = true; g_goAt = Now(); }
        if ((w >> 24) == kTv) {
            g_tvEid = w & 0xFFFFFFu;
            UE_LOGI("[CAMLANE] the host's TV is eid %u (word 0x%08x)", g_tvEid, w);
        }
    }
    if (!g_go) return;
    const std::wstring key = CameraKey();
    void* const cam = key.empty() ? nullptr : coop::interactable_sync::FindCamera(key);
    if (!cam) return;
    const uint64_t now = Now();
    int x = 0, y = 0, z = 0;
    if (now >= g_nextReport && ReadAim(cam, x, y, z)) {
        g_nextReport = now + kReportMs;
        const bool wit = me == 2;
        Send(W(wit ? kWitX : kAskX, x)), Send(W(wit ? kWitY : kAskY, y)), Send(W(wit ? kWitZoom : kAskZoom, z));
        if (wit) Send(W(kWitTv, ShowsCamera(TvOf(g_tvEid), key)));
    }
    if (me != 1 || g_pressed || CurrentArm() == Arm::Join) return;
    if (CurrentArm() != Arm::Far) {
        ue_wrap::laptop::EnsureResolved();
        void* const laptop = ue_wrap::laptop::Instance();
        ue_wrap::FVector at{};
        if (!g_walk) {
            if (!laptop || !E::TryGetActorLocation(laptop, at)) return;
            g_walk = coop::director::StartBackgroundWalk(at, 150.f, 120);
            return;
        }
        if (g_walk->state.load() == 0) return;
        if (g_walk->state.load() == 2) return Finish(RV::Outcome::Invalid, "the asker's walk to the laptop did not arrive");
    }
    bool ok = false;
    if (CurrentArm() == Arm::Tv) ok = g_tvEid && Bind(TvOf(g_tvEid), cam);
    else ok = Turn(cam);
    if (!ok) return;
    g_pressed = true;
    Send(W(kPressed, 0));
    UE_LOGI("[CAMLANE] asker pressed (%s)", CurrentArm() == Arm::Tv ? "TV pick" : "camera turn");
}

}  // namespace

void Tick(N::Session* session) {
    if (CurrentArm() == Arm::Off || !session || !session->running() || g_ended) return;
    if (!g_session) {
        g_session = session;
        g_t0 = Now();
        DM::Enable();
    }
    if (Now() - g_t0 > kBoundMs) return Finish(RV::Outcome::Invalid, "the drill ran past its bound");
    if (session->role() == N::Role::Host) HostTick(*session);
    else PeerTick(*session);
}

void OnDisconnect() {
    if (g_walk) coop::director::CancelBackgroundWalk(*g_walk);
    g_walk.reset();
    g_session = nullptr;
    g_read = 0;
    g_go = g_pressed = g_seeded = false;
    g_tvEid = 0;
    g_tvRef = nullptr;
    g_wit = g_ask = Report{};
}

}  // namespace coop::dev::camera_lane_drill
