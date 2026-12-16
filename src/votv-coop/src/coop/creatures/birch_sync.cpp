// coop/creatures/birch_sync.cpp -- see coop/creatures/birch_sync.h.
//
// 0.9.0n. birch_C::ReceiveTick, angry and looked away from for 3 s: for each actor in its capsule that casts to
// mainPlayer_C, blood and the held item's drop, then that actor's punch; then, on later frames (Delay resumes), the
// stump and the birch's own look, WidgetBlueprintLibrary::Create(blackscreen_C) to the viewport, the save slot's
// player transform through lib getMainPlayer's teleportWoBackrooms, `sav` bound to the gamemode's gameSaved and its
// save(false, true, false). `sav` zeroes the slot's health, pauses and, 10 s on, loads the menu.
// Its gaze is three WasRecentlyRendered reads: the cylinder's in ReceiveTick (seen for 10 s it is angry; angry and unseen
// for 3 s it kills), the renderStep's in checkStep (it steps only there unseen), and the actor's own in begin play (it
// appears only unseen).

#include "coop/creatures/birch_sync.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/puppet_drive.h"
#include "coop/player/remote_player.h"

#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/core/game_thread.h"
#include "ue_wrap/core/trace.h"
#include "ue_wrap/core/ufunction_hook.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_component.h"
#include "ue_wrap/facts/function_row.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdint>
#include <unordered_map>

namespace coop::birch_sync {
namespace {

namespace N  = coop::net;
namespace R  = ue_wrap::reflection;
namespace sg = ue_wrap::script_gate;

UE_FACT_FN(kRowPunch, "birch_sync", L"mainPlayer_C", L"punch", Declared);
UE_FACT_FN(kRowTeleport, "birch_sync", L"mainPlayer_C", L"teleportWoBackrooms", Declared);
UE_FACT_FN(kRowSave, "birch_sync", L"mainGamemode_C", L"save", Declared);
UE_FACT_FN(kRowSav, "birch_sync", L"birch_C", L"sav", Declared);
// The birch's gaze reads: a component's (declared on a base of the mesh components, so the row names one) and the actor's.
UE_FACT_FN(kRowCompRendered, "birch_sync", L"SkeletalMeshComponent", L"WasRecentlyRendered", Dispatch);
UE_FACT_FN(kRowActorRendered, "birch_sync", L"Actor", L"WasRecentlyRendered", Declared);
// A birch's begin play names its class to the gaze hooks; its kill's black screen goes on through AddToViewport.
UE_FACT_FN(kRowBeginPlay, "birch_sync", L"birch_C", L"ReceiveBeginPlay", Declared);
UE_FACT_FN(kRowAddToViewport, "birch_sync", L"UserWidget", L"AddToViewport", Declared);

constexpr int kTagPunch = 0x42525050;   // 'BRPP'
constexpr int kTagKill = 0x4252504B;    // 'BRPK'
constexpr int kTagBegin = 0x42525042;   // 'BRPB'

std::atomic<N::Session*> g_session{nullptr};
bool g_watched = false;
std::unordered_map<void*, bool> g_hostKill;   // HOST: a birch that punched the host's own player
bool g_screenHooked = false;

bool IsHost() {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    return s && s->role() == N::Role::Host;
}

bool IsBirch(void* obj) { return obj && R::NameEquals(R::NameOf(R::ClassOf(obj)), kBirchClass); }

// HOST: whose player the birch punched. A body's punch is the delivery's (player_damage); the host's own lets the
// rest of the kill run.
sg::Verdict OnPunchPre(const sg::Call& call) {
    if (call.tag != kTagPunch || !IsHost() || !IsBirch(call.callerObject)) return sg::Verdict::Run;
    if (call.object == coop::players::Registry::Get().Local()) {
        g_hostKill[call.callerObject] = true;
        UE_LOGI("birch: the host's birch caught the host's own player -- the game's kill runs");
    } else if (coop::players::Registry::Get().IsPuppet(call.object)) {
        UE_LOGI("birch: the host's birch caught slot %u's body -- delivered to that player; the host's own kill "
                "steps are refused", coop::players::Registry::Get().PeerIdOfActor(call.object));
    }
    return sg::Verdict::Run;
}

// HOST: the teleport, the save and the menu a birch asks are the host's only when it punched the host's player.
sg::Verdict OnKillStepPre(const sg::Call& call) {
    if (call.tag != kTagKill || !IsHost()) return sg::Verdict::Run;
    void* const birch = IsBirch(call.object) ? call.object : (IsBirch(call.callerObject) ? call.callerObject : nullptr);
    if (!birch) return sg::Verdict::Run;
    auto it = g_hostKill.find(birch);
    if (it != g_hostKill.end() && it->second) return sg::Verdict::Run;
    static int s_refused = 0;
    if (++s_refused == 1 || (s_refused & (s_refused - 1)) == 0)
        UE_LOGI("birch: a kill step of a birch that caught no host player -- refused on the host (%d)", s_refused);
    return sg::Verdict::Cancel;
}

// HOST: the black screen a birch puts on the host's viewport is the host's only when it caught the host's player; a
// body's kill is that player's own, so its screen is refused at AddToViewport. The calling frame is the birch.
ue_wrap::script_gate::Verdict OnAddToViewportPre(void* widget, void* source, const uint8_t* /*parms*/) {
    if (!widget || !IsBirch(source) || !IsHost() || !R::NameEquals(R::NameOf(R::ClassOf(widget)), L"blackscreen_C"))
        return sg::Verdict::Run;
    auto it = g_hostKill.find(source);
    if (it != g_hostKill.end() && it->second) return sg::Verdict::Run;
    UE_LOGI("birch: the black screen of a body's kill kept off the host");
    return sg::Verdict::Cancel;
}

// HOST: whether a client's player sees a birch part: within 300 m, within about 53 degrees of where it aims, and with a
// clear line from its eye to the part or to a metre above it, as WasRecentlyRendered would read on that client's screen.
// Each part's answer is kept 100 ms, so a birch's every-frame reads cost a few traces a second.
namespace GT = ue_wrap::game_thread;
namespace UH = ue_wrap::ufunction_hook;
constexpr float kSightCm = 30000.f;
constexpr float kSightCos = 0.6f;
constexpr uint64_t kSightKeepMs = 100;
struct Sight {
    uint64_t at = 0;
    bool     seen = false;
};
std::unordered_map<void*, Sight> g_sight;   // HOST: a birch part (the actor or a component) and its last answer
std::atomic<void*> g_birchClass{nullptr};  // HOST: what the hooks compare the calling frame's object's class with
bool g_gazeHooked = false;
uint32_t g_clientSeen = 0;                 // [dev] reads a client's sight turned true

bool GazeOff() {
    static const bool s = coop::config::ResolveFlag(coop::config_registry::rows::birch_gaze_off);
    return s;
}

bool ClientSees(void* birch, const ue_wrap::FVector& at) {
    coop::players::Registry& reg = coop::players::Registry::Get();
    for (int slot = 1; slot < coop::players::kMaxPeers; ++slot) {
        if (!reg.SlotAlive(static_cast<uint8_t>(slot))) continue;
        coop::RemotePlayer& rp = coop::puppet_drive::Puppet(slot);
        ue_wrap::FVector eye{};
        if (!rp.valid() || !rp.TryGetEyePosition(eye)) continue;
        const ue_wrap::FVector aim = rp.GetLatestAimDirection();
        for (float up : {0.f, 100.f}) {
            const ue_wrap::FVector p{at.X, at.Y, at.Z + up};
            const float dx = p.X - eye.X, dy = p.Y - eye.Y, dz = p.Z - eye.Z;
            const float d = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (d > kSightCm || d < 1.f) continue;
            if ((aim.X * dx + aim.Y * dy + aim.Z * dz) / d <= kSightCos) continue;
            if (ue_wrap::trace::LineBlockedStatDyn(birch, eye, p) == 0) return true;
        }
    }
    return false;
}

bool PartSeen(void* birch, void* part) {
    const uint64_t now = ::GetTickCount64();
    Sight& s = g_sight[part];
    if (now - s.at < kSightKeepMs) return s.seen;
    ue_wrap::FVector at{};
    const bool placed = part == birch ? ue_wrap::engine::TryGetActorLocation(birch, at)
                                      : ue_wrap::engine::TryGetComponentLocation(part, at);
    s.at = now;
    s.seen = placed && ClientSees(birch, at);
    return s.seen;
}

// The post hook of both reads, game thread inside the engine's call: one class compare of the calling frame's object
// (the birch, for its own reads) turns every other caller away. A read the host's screen left false is answered true
// while a client sees that part.
void OnRenderedPost(void* context, void* source, void* /*result*/) {
    void* const cls = g_birchClass.load(std::memory_order_relaxed);
    if (!cls || !source || R::ClassOf(source) != cls || !GT::IsGameThread()) return;
    uint8_t* const result = static_cast<uint8_t*>(UH::CurrentResult());
    if (!result || *result || !context) return;
    if (PartSeen(source, context)) {
        *result = 1;
        ++g_clientSeen;
    }
}

// A birch's begin play names the class the hooks compare with (a class can be a new object in every world).
void OnBeginPlayPost(const sg::Call& call) {
    if (call.tag == kTagBegin && call.object && g_gazeHooked && IsHost())
        g_birchClass.store(R::ClassOf(call.object), std::memory_order_relaxed);
}

// HOST: the hooks go on with the session's watches; the class is the loaded one's, else the next birch's begin play's.
void HookGaze() {
    if (g_gazeHooked || GazeOff()) return;
    const ue_wrap::facts::Resolved comp = ue_wrap::facts::Resolve(kRowCompRendered);
    const ue_wrap::facts::Resolved actor = ue_wrap::facts::Resolve(kRowActorRendered);
    if (!comp || !actor || !UH::InstallPostHook(comp, &OnRenderedPost) || !UH::InstallPostHook(actor, &OnRenderedPost)) {
        UE_LOGE("birch: its gaze reads could not be hooked -- a birch reads the host's view alone");
        g_gazeHooked = true;   // said once
        return;
    }
    g_birchClass.store(R::FindClass(kBirchClass), std::memory_order_relaxed);
    g_gazeHooked = true;
    UE_LOGI("birch: its gaze reads count a client's view");
}

}  // namespace

uint32_t DevClientSeenReads() { return g_clientSeen; }

bool HostKillsBodies() {
    static const bool off = coop::config::ResolveFlag(coop::config_registry::rows::birch_kill_off);
    return !off && IsHost();
}

void Install(N::Session* session) {
    g_session.store(session, std::memory_order_release);
    if (!g_watched) {
        bool all = sg::WatchName(kRowPunch, kTagPunch, &OnPunchPre, nullptr);
        all = sg::WatchName(kRowTeleport, kTagKill, &OnKillStepPre, nullptr) && all;
        all = sg::WatchName(kRowSave, kTagKill, &OnKillStepPre, nullptr) && all;
        all = sg::WatchName(kRowSav, kTagKill, &OnKillStepPre, nullptr) && all;
        all = sg::WatchName(kRowBeginPlay, kTagBegin, nullptr, &OnBeginPlayPost) && all;
        if ((g_watched = all)) UE_LOGI("birch: the birch's punch and kill steps are watched");
        else UE_LOGE("birch: the gate took no watch on the birch's punch or kill steps");
    }
}

void Tick() {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    if (!s || !s->running()) return;
    if (s->role() != N::Role::Host) return;
    HookGaze();
    if (!g_screenHooked) {
        const ue_wrap::facts::Resolved fn = ue_wrap::facts::Resolve(kRowAddToViewport);
        if (!fn) return;
        g_screenHooked = true;
        if (!UH::InstallPreHook(fn, &OnAddToViewportPre, true))
            UE_LOGE("birch: AddToViewport could not be hooked -- a body's kill puts its black screen on the host");
    }
    if (g_sight.size() > 64) g_sight.clear();
}

void OnDisconnect() {
    g_hostKill.clear();
    g_sight.clear();
    g_birchClass.store(nullptr, std::memory_order_relaxed);   // the hooks stay on, answering nothing
    g_gazeHooked = false;
    g_session.store(nullptr, std::memory_order_release);
}

}  // namespace coop::birch_sync
