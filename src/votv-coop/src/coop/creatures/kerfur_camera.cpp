// coop/creatures/kerfur_camera.cpp -- see coop/creatures/kerfur_camera.h.

#include "coop/creatures/kerfur_camera.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/interactables/camera_arrival.h"
#include "coop/net/session.h"

#include "ue_wrap/actors/kerfur.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/facts/function_row.h"
#include "ue_wrap/world/world_singleton.h"

#include <cstdint>
#include <unordered_map>
#include <unordered_set>

namespace coop::kerfur_camera {
namespace {

namespace R = ue_wrap::reflection;
namespace sg = ue_wrap::script_gate;

// The two writers of the gamemode's `cams` (every camera kind is a prop_camera_bad_C): saveInit adds a camera, or sets it
// at its saved index over whatever stood there; ReceiveDestroyed removes it. After either, the list is read once.
UE_FACT_FN(kRowSaveInit, "kerfur_camera", L"prop_camera_bad_C", L"saveInit", Declared);
UE_FACT_FN(kRowDestroyed, "kerfur_camera", L"prop_camera_bad_C", L"ReceiveDestroyed", Declared);
constexpr int kTag = 0x4B43414D;   // 'KCAM'
bool g_watched = false;
bool g_dirty = false;      // CLIENT: the list was written since its last read
int g_ownPutBack = 0;      // inside this lane's own saveInit: not a write to answer
constexpr int32_t kMaxCams = 256;   // a list longer than this is unreadable garbage
std::unordered_set<void*> g_said;   // cameras whose put-back was said once
// The put-backs of each camera: a saveInit that does not list it was run every 2 s for good. Past kMaxPutBacks it is
// left off the list, said once. A camera gone is dropped from the count.
constexpr uint8_t kMaxPutBacks = 3;
std::unordered_map<void*, uint8_t> g_putBacks;

struct Arr {
    void** data;
    int32_t num;
    int32_t max;
};

void* CameraOf(void* kerfur) {
    const int32_t off = R::FindPropertyOffset(R::ClassOf(kerfur), L"camera");
    void* const c = off >= 0 ? *reinterpret_cast<void* const*>(static_cast<const uint8_t*>(kerfur) + off) : nullptr;
    return c && R::IsLive(c) ? c : nullptr;
}

bool Listed(const Arr* cams, void* cam) {
    for (int32_t i = 0; i < cams->num && i < kMaxCams; ++i)
        if (cams->data[i] == cam) return true;
    return false;
}

void OnCamsWrittenPost(const sg::Call& c) {
    if (c.tag == kTag && !g_ownPutBack) g_dirty = true;
    if (c.function && R::NameEquals(R::NameOf(c.function), L"saveInit")) coop::camera_arrival::OnSaveInit(c.object);
}

}  // namespace

void Install() {
    if (g_watched) return;
    g_watched = sg::WatchName(kRowSaveInit, kTag, nullptr, &OnCamsWrittenPost) &&
                sg::WatchName(kRowDestroyed, kTag, nullptr, &OnCamsWrittenPost);
    if (!g_watched) UE_LOGE("kerfur_camera: the gate took no watch on a camera's saveInit or ReceiveDestroyed");
}

void Tick(coop::net::Session& session) {
    if (!session.running() || session.role() != coop::net::Role::Client || !g_dirty) return;
    g_dirty = false;
    void* const gm = ue_wrap::world_singleton::Gamemode();
    const int32_t camsOff = gm ? R::FindPropertyOffset(R::ClassOf(gm), L"cams") : -1;
    if (camsOff < 0) return;
    const auto* cams = reinterpret_cast<const Arr*>(static_cast<const uint8_t*>(gm) + camsOff);
    if (cams->num < 0 || cams->num > kMaxCams) return;
    for (auto it = g_putBacks.begin(); it != g_putBacks.end();)
        it = R::IsLive(it->first) ? std::next(it) : g_putBacks.erase(it);
    for (void* k : ue_wrap::kerfur::AllKerfurs()) {
        void* const cam = CameraOf(k);
        // [dev] the red arm: every camera read as off the list, and its saveInit not run, as one the game never lists.
        static const bool s_arm = coop::config::ResolveFlag(coop::config_registry::rows::kerfur_camera_putback_off);
        if (!cam) continue;
        if (Listed(cams, cam) && !s_arm) {
            g_putBacks.erase(cam);   // listed: a later fall off the list starts over
            continue;
        }
        uint8_t& tries = g_putBacks[cam];
        if (tries > kMaxPutBacks) continue;
        if (tries++ == kMaxPutBacks) {
            UE_LOGW("kerfur_camera: an Omega's camera was put back %u times and is still off the laptop's list -- left "
                    "off", static_cast<unsigned>(kMaxPutBacks));
            continue;
        }
        // Its saved index cleared, the camera's own saveInit adds it to the list and names it as it would a new one.
        const int32_t idxOff = R::FindPropertyOffset(R::ClassOf(cam), L"index_0");
        void* const fn = R::FindDispatchFunctionCached(R::ClassOf(cam), L"saveInit");
        if (idxOff < 0 || !fn) continue;
        *reinterpret_cast<int32_t*>(static_cast<uint8_t*>(cam) + idxOff) = -1;
        ue_wrap::ParamFrame f(fn);
        static unsigned s_refused = 0;
        if (s_arm) UE_LOGI("[REFUSE] kcam refused (#%u)", ++s_refused);
        ++g_ownPutBack;
        const bool ran = !s_arm && f.valid() && ue_wrap::Call(cam, f);
        --g_ownPutBack;
        if (g_said.insert(cam).second)
            UE_LOGI("kerfur_camera: an Omega's camera was off the laptop's list -- put back (ran=%d, listed=%d)", ran ? 1 : 0,
                    Listed(cams, cam) ? 1 : 0);
    }
}

}  // namespace coop::kerfur_camera
