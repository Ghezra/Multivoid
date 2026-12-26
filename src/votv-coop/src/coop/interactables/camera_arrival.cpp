// coop/interactables/camera_arrival.cpp -- see coop/interactables/camera_arrival.h.

#include "coop/interactables/camera_arrival.h"

#include "coop/element/registry.h"
#include "coop/interactables/camera_aim_sync.h"
#include "coop/interactables/camera_screen_sync.h"
#include "coop/interactables/camera_watch_sync.h"
#include "coop/interactables/interactable_sync.h"
#include "coop/net/session.h"
#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/devices/security_camera.h"

#include <cstring>
#include <unordered_map>
#include <utility>
#include <vector>

namespace coop::camera_arrival {
namespace {

namespace EL = coop::element;
namespace N  = coop::net;
namespace R  = ue_wrap::reflection;
namespace SC = ue_wrap::security_camera;

N::Session* g_session = nullptr;
std::vector<ue_wrap::CachedObjRef> g_told;                        // cameras told since the last tick
std::unordered_map<std::wstring, ue_wrap::CachedObjRef> g_named;  // the last camera that came under each name

bool IsClient() { return g_session && g_session->running() && g_session->role() == N::Role::Client; }

void Note(void* camera) {
    if (!camera || !IsClient() || !SC::EnsureResolved() || !SC::IsCameraClass(camera)) return;
    ue_wrap::CachedObjRef ref;
    ref.Set(camera);
    g_told.push_back(ref);
}

}  // namespace

void Install(N::Session* session) { g_session = session; }

void OnPropBound(void* actor) { Note(actor); }

void OnCreatureBound(uint32_t eid) {
    if (!IsClient()) return;
    void* const body = EL::LiveActorOfType(static_cast<EL::ElementId>(eid), EL::ElementType::Npc);
    static R::InstanceOffset sCamera{L"camera"};
    const int32_t off = body ? sCamera.Of(body) : -1;
    if (off < 0) return;
    void* camera = nullptr;
    std::memcpy(&camera, static_cast<const uint8_t*>(body) + off, sizeof(camera));
    if (camera && R::IsLive(camera)) Note(camera);
}

void OnSaveInit(void* camera) { Note(camera); }

void Tick() {
    if (g_told.empty()) return;
    std::vector<ue_wrap::CachedObjRef> told;
    told.swap(g_told);   // an apply may run a camera's own body
    if (!IsClient()) return;
    for (ue_wrap::CachedObjRef& ref : told) {
        void* const camera = ref.Get();
        const std::wstring key = camera ? coop::interactable_sync::CameraKeyOf(camera) : std::wstring{};
        if (key.empty()) continue;   // not named yet: the bind that names it is told too
        g_named[key] = ref;
        coop::camera_aim_sync::OnCameraNamed(key, camera);
        coop::camera_screen_sync::OnCameraNamed(key, camera);
        coop::camera_watch_sync::OnCameraNamed(key);
    }
}

void* Find(const std::wstring& key) {
    const auto it = g_named.find(key);
    if (it == g_named.end()) return nullptr;
    void* const camera = it->second.Get();
    return camera && coop::interactable_sync::CameraKeyOf(camera) == key ? camera : nullptr;
}

void OnDisconnect() {
    g_told.clear();
    g_named.clear();
    g_session = nullptr;
}

}  // namespace coop::camera_arrival
