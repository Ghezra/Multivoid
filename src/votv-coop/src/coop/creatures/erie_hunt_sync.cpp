// coop/creatures/erie_hunt_sync.cpp -- see coop/creatures/erie_hunt_sync.h.
//
// 0.9.0n. erieZone_C's tick: GetPlayerPawn(0) within 10 m and the day right, a buried garbage bag (a dirthole_item) in
// its 10 cm sphere is eaten, its sound erqq_0 plays in 2D, and 3 s on its `erieplushrise` component is set where the bag
// was, facing GetPlayerCameraManager(0), and plays eriePlushRise's montage; the `rise` notify births a dirthole_C, the
// montage's end a frozen prop_erieplush_C and hides the component. npc_angryErieFlesh_C's tick, unless `kill`: the trail
// grows toward GetPlayerPawn(0); a SphereOverlapActors of 40 cm at its tip, lib.getMainPlayer not ragdolled, sets
// `kill`, punches getMainPlayer (1e27), plays two 2D sounds, and 0.25 s on adds a black screen, pauses, and 10 s on loads
// the menu. Its walk is an AI MoveTo to GetPlayerPawn(0), read again when a move ends or fails.

#include "coop/creatures/erie_hunt_sync.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/creatures/served_player.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"
#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/game_thread.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/core/ufunction_hook.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_audio.h"
#include "ue_wrap/engine/engine_pawn.h"
#include "ue_wrap/facts/function_row.h"

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cwctype>
#include <string>
#include <vector>

namespace coop::erie_hunt_sync {
namespace {

namespace N  = coop::net;
namespace R  = ue_wrap::reflection;
namespace E  = ue_wrap::engine;
namespace SP = coop::served_player;
namespace sg = ue_wrap::script_gate;
namespace UH = ue_wrap::ufunction_hook;
namespace GT = ue_wrap::game_thread;
namespace OI = ue_wrap::object_index;

UE_FACT_FN(kRowPunch, "erie_hunt_sync", L"mainPlayer_C", L"punch", Declared);
UE_FACT_FN(kRowPawn, "erie_hunt_sync", L"GameplayStatics", L"GetPlayerPawn", Declared);
UE_FACT_FN(kRowMontage, "erie_hunt_sync", L"PlayMontageCallbackProxy", L"CreateProxyObjectForPlayMontage", Declared);
constexpr int kTagPunch = 0x45485055;   // 'EHPU'

constexpr float kZoneMatchCm = 500.f;    // a cue's place names the zone standing within this of it
constexpr float kZoneHearCm = 3000.f;    // a client player this near a rising zone hears its sound

std::atomic<N::Session*> g_session{nullptr};
bool g_watched = false;
bool g_montageHooked = false;
bool g_montageRefused = false;
bool g_pawnHooked = false;
bool g_pawnRefused = false;
bool g_pawnArmed = false;
void* g_pawnFn = nullptr;
void* g_angerCls = nullptr;              // CLIENT: the angry flesh's class, once listed
uint8_t g_target = 0;                    // CLIENT: the slot the host's angry flesh hunts
struct Ending {
    void* flesh;
    int32_t idx;
};
std::vector<Ending> g_end;               // HOST: flesh that killed a client's body, ended next tick
uint32_t g_risesSent = 0, g_risesPlayed = 0, g_kills = 0, g_answers = 0;

N::Session* Live() {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    return s && s->running() ? s : nullptr;
}
bool IsHost() {
    N::Session* const s = Live();
    return s && s->role() == N::Role::Host;
}
bool IsClient() {
    N::Session* const s = Live();
    return s && s->connected() && s->role() == N::Role::Client;
}

bool Is(void* obj, const wchar_t* cls) { return obj && R::IsLive(obj) && R::NameEquals(R::NameOf(R::ClassOf(obj)), cls); }

void Send(uint32_t cue, const ue_wrap::FVector& at, float x = 0.f) {
    N::Session* const s = Live();
    if (!s || !s->connected() || s->role() != N::Role::Host) return;
    N::EventCuePayload p{};
    p.cueId = cue;
    p.x = cue == kCueAngerTarget ? x : at.X;
    p.y = at.Y;
    p.z = at.Z;
    s->SendReliable(N::ReliableKind::EventCue, &p, sizeof(p));
}

void* ObjectField(void* obj, const wchar_t* name) {
    const int32_t off = obj ? R::FindPropertyOffset(R::ClassOf(obj), name) : -1;
    void* const v = off >= 0 ? *reinterpret_cast<void**>(static_cast<uint8_t*>(obj) + off) : nullptr;
    return v && R::IsLive(v) ? v : nullptr;
}

// The player slot `slot`'s body on this machine: the local player for this machine's own slot, else its puppet.
void* BodyHere(uint8_t slot) {
    auto& reg = coop::players::Registry::Get();
    if (slot == reg.LocalPeerId()) return reg.Local();
    coop::RemotePlayer* const rp = reg.Puppet(slot);
    return rp && rp->valid() && rp->HasPose() ? rp->GetActor() : nullptr;
}

// HOST: the punch of a host's angry flesh on a client's body: player_damage delivers it to that client, and the flesh
// is ended here before its black screen, pause and menu run on the host.
sg::Verdict OnPunchPre(const sg::Call& c) {
    if (c.tag != kTagPunch || !IsHost() || !Is(c.callerObject, kAngerClass)) return sg::Verdict::Run;
    auto& reg = coop::players::Registry::Get();
    if (!reg.IsPuppet(c.object)) return sg::Verdict::Run;
    g_end.push_back(Ending{c.callerObject, R::InternalIndexOf(c.callerObject)});
    ++g_kills;
    UE_LOGI("erie_hunt: the host's angry flesh caught slot %u's body -- its punch delivered to that player; the flesh ends "
            "here before its black screen", static_cast<unsigned>(reg.PeerIdOfActor(c.object)));
    return sg::Verdict::Run;
}

// HOST: a zone's tick starts its plush's rise, the one montage a zone plays: sent to every client.
void OnMontagePost(void* /*context*/, void* source, void* /*proxy*/) {
    if (!GT::IsGameThread() || !Is(source, kZoneClass) || !Active() || !IsHost()) return;
    ue_wrap::FVector at{};
    if (!E::TryGetActorLocation(source, at)) return;
    Send(kCueZoneRise, at);
    ++g_risesSent;
    UE_LOGI("erie_hunt: the host's Erie zone rises -- sent (#%u)", g_risesSent);
}

// CLIENT: a copy's GetPlayerPawn(0) answers the body of the player the host's flesh hunts, so its trail grows toward it.
void OnPawnPost(void* /*context*/, void* source, void* /*result*/) {
    if (!source || !g_angerCls || !GT::IsGameThread() || R::ClassOf(source) != g_angerCls) return;
    void* const body = BodyHere(g_target);
    if (!body || body == coop::players::Registry::Get().Local()) return;
    if (void* r = UH::CurrentResult()) {
        *static_cast<void**>(r) = body;
        ++g_answers;
    }
}

void ArmPawn() {
    if (!g_pawnHooked) return;
    const bool want = IsClient() && g_angerCls && g_target != coop::players::Registry::Get().LocalPeerId();
    if (want != g_pawnArmed && UH::SetArmed(g_pawnFn, &OnPawnPost, want)) g_pawnArmed = want;
}

// CLIENT: the zone standing nearest `at`, within kZoneMatchCm.
void* ZoneAt(const ue_wrap::FVector& at) {
    void* best = nullptr;
    float bestD = kZoneMatchCm * kZoneMatchCm;
    for (void* z : ue_wrap::object_index::InstancesOf(kZoneClass)) {
        ue_wrap::FVector p{};
        if (!z || !R::IsLive(z) || R::NameStartsWith(R::NameOf(z), L"Default__") || !E::TryGetActorLocation(z, p)) continue;
        const float d = (p.X - at.X) * (p.X - at.X) + (p.Y - at.Y) * (p.Y - at.Y) + (p.Z - at.Z) * (p.Z - at.Z);
        if (d < bestD) {
            bestD = d;
            best = z;
        }
    }
    return best;
}

// The first object of `cls` whose name, lowered, holds `part`; cached by the caller.
void* FindNamed(const wchar_t* cls, const wchar_t* part) {
    for (void* o : ue_wrap::object_index::InstancesOf(cls)) {
        if (!o) continue;
        std::wstring n = R::ToString(R::NameOf(o));
        for (wchar_t& ch : n) ch = static_cast<wchar_t>(std::towlower(ch));
        if (n.find(part) != std::wstring::npos) return o;
    }
    return nullptr;
}

bool SetHidden(void* comp, bool hidden) {
    ue_wrap::ParamFrame f(comp ? R::FindDispatchFunctionCached(R::ClassOf(comp), L"SetHiddenInGame") : nullptr);
    return f.valid() && f.Set<bool>(L"NewHidden", hidden) && f.Set<bool>(L"bPropagateToChildren", false) &&
           ue_wrap::Call(comp, f);
}

// CLIENT: the host's zone rises: its component placed at the zone, facing this player's camera as the zone faces the
// host's, its montage played and shown, and its sound for a player near it.
void PlayRise(const ue_wrap::FVector& at) {
    void* const zone = ZoneAt(at);
    void* const comp = ObjectField(zone, L"erieplushrise");
    if (!comp) {
        UE_LOGW("erie_hunt: the host's Erie zone rose at (%.0f, %.0f, %.0f) and no zone stands there here", at.X, at.Y, at.Z);
        return;
    }
    const ue_wrap::FVector cam = E::GetCameraLocation();
    const float yaw = std::atan2(cam.Y - at.Y, cam.X - at.X) * 57.29578f - 90.f;
    bool placed = false;
    {
        ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(comp), L"K2_SetWorldLocationAndRotation"));
        placed = f.valid() && f.Set<ue_wrap::FVector>(L"NewLocation", at) &&
                 f.Set<ue_wrap::FRotator>(L"NewRotation", ue_wrap::FRotator{0.f, yaw, 0.f}) && f.Set<bool>(L"bSweep", false) &&
                 f.Set<bool>(L"bTeleport", true) && ue_wrap::Call(comp, f);
    }
    static ue_wrap::CachedObjRef s_montage;
    if (!s_montage.Alive()) s_montage.Set(FindNamed(L"AnimMontage", L"erieplushrise"));
    void* const montage = s_montage.Get();
    void* anim = nullptr;
    {
        ue_wrap::ParamFrame g(R::FindDispatchFunctionCached(R::ClassOf(comp), L"GetAnimInstance"));
        if (g.valid() && ue_wrap::Call(comp, g)) anim = g.Get<void*>(L"ReturnValue");
    }
    bool played = false;
    if (anim && montage) {
        ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(anim), L"Montage_Play"));
        played = f.valid() && f.Set<void*>(L"MontageToPlay", montage) && f.Set<float>(L"InPlayRate", 1.f) &&
                 ue_wrap::Call(anim, f);
    }
    const bool shown = SetHidden(comp, false);
    bool heard = false;
    const float dx = cam.X - at.X, dy = cam.Y - at.Y, dz = cam.Z - at.Z;
    if (dx * dx + dy * dy + dz * dz <= kZoneHearCm * kZoneHearCm) {
        static ue_wrap::CachedObjRef s_sound;
        if (!s_sound.Alive()) s_sound.Set(R::FindObject(L"erqq_0"));
        if (void* const sound = s_sound.Get()) {
            E::PlaySound2D(zone, sound, 2.f, 1.f, 0.f, false);
            heard = true;
        }
    }
    ++g_risesPlayed;
    UE_LOGI("erie_hunt: the host's Erie zone rises here (placed=%d montage=%d played=%d shown=%d heard=%d)", placed ? 1 : 0,
            montage ? 1 : 0, played ? 1 : 0, shown ? 1 : 0, heard ? 1 : 0);
}

void EndRise(const ue_wrap::FVector& at) {
    void* const comp = ObjectField(ZoneAt(at), L"erieplushrise");
    UE_LOGI("erie_hunt: the host's Erie zone's rise ended here (hidden=%d)", comp && SetHidden(comp, true) ? 1 : 0);
}

}  // namespace

bool Active() {
    static const bool off = coop::config::ResolveFlag(coop::config_registry::rows::erie_hunt_off);
    return !off;
}

void Install(N::Session* session) {
    g_session.store(session, std::memory_order_release);
    if (!g_watched && Active()) {
        g_watched = sg::WatchName(kRowPunch, kTagPunch, &OnPunchPre, nullptr);
        if (g_watched) UE_LOGI("erie_hunt: the angry flesh's punch is watched");
        else UE_LOGE("erie_hunt: the gate took no watch on the angry flesh's punch");
    }
}

void Tick() {
    N::Session* const s = Live();
    if (!s || !Active()) return;
    if (s->role() == N::Role::Host) {
        for (const Ending& e : g_end)
            if (R::IsLiveByIndex(e.flesh, e.idx)) {
                SP::Unserve(e.flesh);
                UE_LOGI("erie_hunt: the angry flesh that killed a client ended on the host (ok=%d)",
                        E::DestroyActor(e.flesh) ? 1 : 0);
            }
        g_end.clear();
        if (!g_montageHooked && !g_montageRefused) {
            const ue_wrap::facts::Resolved fn = ue_wrap::facts::Resolve(kRowMontage);
            if (fn) {
                g_montageHooked = UH::InstallPostHook(fn, &OnMontagePost);
                g_montageRefused = !g_montageHooked;
                if (g_montageRefused) UE_LOGE("erie_hunt: no hook on a montage's start -- a zone's rise shows on the host alone");
            }
        }
        return;
    }
    if (!g_pawnHooked && !g_pawnRefused) {
        const ue_wrap::facts::Resolved fn = ue_wrap::facts::Resolve(kRowPawn);
        if (fn) {
            g_pawnFn = fn.Fn();
            g_pawnHooked = g_pawnFn && UH::InstallPostHook(fn, &OnPawnPost, /*armed=*/false);
            g_pawnRefused = !g_pawnHooked;
            if (g_pawnRefused) UE_LOGE("erie_hunt: GetPlayerPawn could not be hooked -- a copy's trail grows toward this player");
        }
    }
    if (!g_angerCls && OI::IsSeeded()) g_angerCls = OI::ClassByName(kAngerClass);
    ArmPawn();
}

void OnDisconnect() {
    g_end.clear();
    g_target = 0;
    g_angerCls = nullptr;
    if (g_pawnHooked && g_pawnArmed) UH::SetArmed(g_pawnFn, &OnPawnPost, false);
    g_pawnArmed = false;
    g_session.store(nullptr, std::memory_order_release);
}

void* KillTarget(void* flesh) {
    if (!IsHost()) return nullptr;
    const uint8_t slot = SP::ServedSlot(flesh);
    if (slot == SP::kNearestSlot) return nullptr;
    return BodyHere(slot);
}

void OnAngerServed(void* flesh, uint8_t slot) {
    if (!Active() || !IsHost() || !flesh) return;
    ue_wrap::FVector at{};
    E::TryGetActorLocation(flesh, at);
    Send(kCueAngerTarget, at, static_cast<float>(slot));
    // Its walk goes to the pawn it read when the walk began: stopped, it fails and its fail reads the new one.
    void* const ctrl = E::GetController(flesh);
    ue_wrap::ParamFrame f(ctrl ? R::FindDispatchFunctionCached(R::ClassOf(ctrl), L"StopMovement") : nullptr);
    const bool stopped = f.valid() && ue_wrap::Call(ctrl, f);
    UE_LOGI("erie_hunt: the host's angry flesh hunts %s%u (walk restarted=%d)", slot ? "slot " : "the host ",
            static_cast<unsigned>(slot), stopped ? 1 : 0);
}

void NoteSpawn(void* src, void* spawned, bool host) {
    if (!host || !Active() || !Is(src, kZoneClass) || !Is(spawned, L"prop_erieplush_C")) return;
    ue_wrap::FVector at{};
    if (E::TryGetActorLocation(src, at)) Send(kCueZoneDone, at);
}

bool OnCue(const N::EventCuePayload& p) {
    if (p.cueId != kCueZoneRise && p.cueId != kCueZoneDone && p.cueId != kCueAngerTarget) return false;
    if (!Active() || !std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return true;
    if (p.cueId == kCueAngerTarget) {
        const long slot = std::lround(p.x);
        if (slot < 0 || slot >= static_cast<long>(N::kMaxPeers)) return true;
        g_target = static_cast<uint8_t>(slot);
        ArmPawn();
        UE_LOGI("erie_hunt: the host's angry flesh hunts slot %ld -- a copy's trail grows toward it here", slot);
        return true;
    }
    const ue_wrap::FVector at{p.x, p.y, p.z};
    if (p.cueId == kCueZoneRise) PlayRise(at);
    else EndRise(at);
    return true;
}

uint32_t DevRisesSent() { return g_risesSent; }
uint32_t DevRisesPlayed() { return g_risesPlayed; }
uint32_t DevAngerKills() { return g_kills; }
uint32_t DevTargetAnswers() { return g_answers; }

}  // namespace coop::erie_hunt_sync
