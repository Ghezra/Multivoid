// coop/world/boar_war_sync.cpp -- see coop/world/boar_war_sync.h.
//
// 0.9.0n. event_fossilBoarWar_C's event graph: ReceiveBeginPlay's entry runs Delay(1) and returns; the delay's resume
// spawns the hounds and boars (32 rounds of spawnLoc), then PlaySound2D(piramid_step_far-01, volume 10, pitch 0, UI),
// PlaySound2D(chamberAppear, volume 1, pitch 0.5, UI) and PlayWorldCameraShake(piramidPingShake_C, at the event, 10000
// inner and outer, falloff 1), then Delay(120), whose resume destroys it. The graph is entered three times per event, and
// the host's PRE of each event's second entry (the first delay's resume) sends the cue.

#include "coop/world/boar_war_sync.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/core/sdk_profile.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_audio.h"
#include "ue_wrap/facts/function_row.h"

#include <atomic>
#include <unordered_map>

namespace coop::boar_war_sync {
namespace {

namespace N  = coop::net;
namespace R  = ue_wrap::reflection;
namespace E  = ue_wrap::engine;
namespace P  = ue_wrap::profile;
namespace sg = ue_wrap::script_gate;

UE_FACT_FN(kRowGraph, "boar_war_sync", L"event_fossilBoarWar_C", L"ExecuteUbergraph_event_fossilBoarWar", Declared);
constexpr int kTagGraph = 0x42575231;   // "BWR1"
constexpr float kShakeRadius = 10000.f;

std::atomic<N::Session*> g_session{nullptr};
bool g_watched = false;
bool g_liveSaid = false;
std::unordered_map<void*, int> g_entries;   // HOST: each live event's graph entries so far
std::atomic<uint32_t> g_rumbles{0};

bool Off() {
    static const bool s = coop::config::ResolveFlag(coop::config_registry::rows::boar_war_rumble_off);
    return s;
}

// HOST: the graph's resumed entry is the spawn and the rumble after it; its place goes to every client.
sg::Verdict OnGraphPre(const sg::Call& c) {
    const int n = ++g_entries[c.object];
    if (n >= 3) g_entries.erase(c.object);   // the second delay's resume: the event's end
    if (n != 2) return sg::Verdict::Run;
    N::Session* const s = g_session.load(std::memory_order_acquire);
    if (!s || !s->connected() || s->role() != N::Role::Host) return sg::Verdict::Run;
    ue_wrap::FVector at{};
    if (!E::TryGetActorLocation(c.object, at)) return sg::Verdict::Run;
    N::EventCuePayload p{};
    p.cueId = kCueBoarWar;
    p.x = at.X;
    p.y = at.Y;
    p.z = at.Z;
    s->SendReliable(N::ReliableKind::EventCue, &p, sizeof(p));
    UE_LOGI("boar_war: the host's boar war rumble at (%.0f, %.0f, %.0f) sent (%u)", at.X, at.Y, at.Z, ++g_rumbles);
    return sg::Verdict::Run;
}

void* Sound(const wchar_t* name) {
    void* s = R::FindObject(name, L"SoundWave");
    return s ? s : R::FindObject(name, L"SoundCue");
}

bool Shake(void* ctx, void* shakeClass, const ue_wrap::FVector& at) {
    static void* sCdo = nullptr;
    static void* sFn = nullptr;
    if (!sCdo) sCdo = R::FindClassDefaultObject(P::name::GameplayStaticsClass);
    if (!sFn && sCdo) sFn = R::FindFunction(R::ClassOf(sCdo), L"PlayWorldCameraShake");
    ue_wrap::ParamFrame f(sCdo ? sFn : nullptr);
    return f.valid() && f.Set<void*>(L"WorldContextObject", ctx) && f.Set<void*>(L"Shake", shakeClass) &&
           f.SetRaw(L"Epicenter", &at, sizeof(at)) && f.Set<float>(L"InnerRadius", kShakeRadius) &&
           f.Set<float>(L"OuterRadius", kShakeRadius) && f.Set<float>(L"Falloff", 1.f) &&
           f.Set<bool>(L"bOrientShakeTowardsEpicenter", false) && ue_wrap::Call(sCdo, f);
}

}  // namespace

void Install(N::Session* session) {
    g_session.store(session, std::memory_order_release);
    if (!g_watched && !Off() && !(g_watched = sg::WatchName(kRowGraph, kTagGraph, &OnGraphPre, nullptr)))
        UE_LOGE("boar_war: the gate took no watch on the war's graph");
}

void Tick() {
    if (Off()) return;
    if (!g_watched) return;
    if (!g_liveSaid) {
        sg::ResolvePendingNames();
        if (sg::NameWatchLive(kRowGraph, kTagGraph)) {
            g_liveSaid = true;
            UE_LOGI("boar_war: the boar war's graph is watched (its rumble crosses)");
        }
    }
}

bool OnCue(const N::EventCuePayload& p) {
    if (p.cueId != kCueBoarWar) return false;
    if (Off()) return true;
    void* const ctx = coop::players::Registry::Get().Local();
    if (!ctx) return true;
    const ue_wrap::FVector at{p.x, p.y, p.z};
    void* const step = Sound(L"piramid_step_far-01");
    void* const appear = Sound(L"chamberAppear");
    void* const shake = ue_wrap::object_index::ClassByName(L"piramidPingShake_C");
    E::PlaySound2D(ctx, step, 10.f, 0.f, 0.f, true);
    E::PlaySound2D(ctx, appear, 1.f, 0.5f, 0.f, true);
    const bool shook = shake && Shake(ctx, shake, at);
    UE_LOGI("boar_war: the host's boar war rumble played (sounds %d %d, shake %d) (%u)", step ? 1 : 0, appear ? 1 : 0,
            shook ? 1 : 0, ++g_rumbles);
    return true;
}

void OnDisconnect() {
    g_entries.clear();
    g_session.store(nullptr, std::memory_order_release);
}

}  // namespace coop::boar_war_sync
