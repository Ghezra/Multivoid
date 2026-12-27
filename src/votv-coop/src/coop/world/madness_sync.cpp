// coop/world/madness_sync.cpp -- see coop/world/madness_sync.h.
//
// 0.9.0n. madnessCombatMaster_C's begin play waits 3 s, makes its ui_madnessCombat_C count (`killcount`), then spawns
// its five fun guns at GetPlayerPawn(0)'s transform; its tick rolls spawnGrunt at a rate rising over ten minutes; a
// grunt's ReceiveDestroyed runs its count's addcount (count + 1, "KILLS: n", the master's `killed`, whose fourth kill
// rolls one more grunt); the track's OnAudioFinished shows the score, breaks every grunt and ends the master. A grunt
// rolls at GetPlayerCameraManager(0); spawnGrunt places it within 50 m of GetPlayerPawn(0).

#include "coop/world/madness_sync.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/creatures/served_player.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/puppet_drive.h"
#include "coop/player/remote_player.h"
#include "coop/world/spawn_authority.h"
#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/class_resolve.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_component.h"
#include "ue_wrap/engine/engine_pawn.h"
#include "ue_wrap/facts/function_row.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <string>
#include <vector>

namespace coop::madness_sync {
namespace {

namespace N  = coop::net;
namespace R  = ue_wrap::reflection;
namespace SP = coop::served_player;
namespace CR = ue_wrap::class_resolve;
namespace sg = ue_wrap::script_gate;
namespace E  = ue_wrap::engine;

constexpr const wchar_t* kMasterClass = L"madnessCombatMaster_C";
constexpr const wchar_t* kTrackEnd =
    L"BndEvt__madnessCombatMaster_MC_music_K2Node_ComponentBoundEvent_0_OnAudioFinished__DelegateSignature";

UE_FACT_FN(kRowBeginPlay, "madness_sync", L"madnessCombatMaster_C", L"ReceiveBeginPlay", Declared);
UE_FACT_FN(kRowTick, "madness_sync", L"madnessCombatMaster_C", L"ReceiveTick", Declared);
UE_FACT_FN(kRowSpawnGrunt, "madness_sync", L"madnessCombatMaster_C", L"spawnGrunt", Declared);
UE_FACT_FN(kRowKilled, "madness_sync", L"madnessCombatMaster_C", L"killed", Declared);
UE_FACT_FN(kRowTrackEnd, "madness_sync", L"madnessCombatMaster_C",
           L"BndEvt__madnessCombatMaster_MC_music_K2Node_ComponentBoundEvent_0_OnAudioFinished__DelegateSignature",
           Declared);
UE_FACT_FN(kRowAddCount, "madness_sync", L"ui_madnessCombat_C", L"addcount", Declared);
UE_FACT_FN(kRowGruntBeginPlay, "madness_sync", L"prop_grunt_C", L"ReceiveBeginPlay", Declared);

constexpr int kTagBeginPlay = 0x4D444E42;   // 'MDNB'
constexpr int kTagTick = 0x4D444E54;        // 'MDNT'
constexpr int kTagSpawnGrunt = 0x4D444E47;  // 'MDNG'
constexpr int kTagKilled = 0x4D444E4B;      // 'MDNK'
constexpr int kTagTrackEnd = 0x4D444E45;    // 'MDNE'
constexpr int kTagAddCount = 0x4D444E43;    // 'MDNC'
constexpr int kTagGrunt = 0x4D444E52;       // 'MDNR'

// Two players' 50 m grunt circles overlap within 100 m: one zone.
constexpr float kZoneReach = 10000.f;

std::atomic<N::Session*> g_session{nullptr};
bool g_watched = false;
void* g_spawning = nullptr;   // CLIENT: the copy this module is spawning, whose begin play runs as it is
ue_wrap::CachedObjRef g_copy;  // CLIENT: the copy of the host's master
bool g_endOk = false;         // CLIENT: the copy's track end is the host's, being run
bool g_inRoll = false;        // HOST: this module's own grunt rolls, run as they are
int g_target = -1;            // HOST: the slot the grunt being rolled chases, -1 when none
uint32_t g_rr = 0;            // HOST: which player of a shared zone the next grunt goes to
ue_wrap::CachedObjRef g_hostMaster;  // HOST: the running master, for a joiner
uint64_t g_hostStartMs = 0;       // HOST: when it began
int32_t g_lastScore = 0;          // CLIENT: the host's newest count, for a copy whose count comes later
std::vector<ue_wrap::CachedObjRef> g_hostGuns;    // HOST: the master's guns, to be made at each client's feet
std::vector<ue_wrap::CachedObjRef> g_clientGuns;  // CLIENT: the copy's own guns, to end
uint32_t g_zones = 0, g_gruntsServed = 0, g_gunCopies = 0, g_scores = 0;

bool Off() {
    // [dev] madness_off, the entity probe madness mode's red arm.
    static const bool s = coop::config::ResolveFlag(coop::config_registry::rows::madness_off);
    return s;
}

N::Session* Hosting() {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    return s && s->connected() && s->role() == N::Role::Host ? s : nullptr;
}

bool IsClient() { return coop::spawn_authority::IsActiveClientSession(); }

// To every client, or to `slot` alone.
void Send(uint32_t cue, float x, float y = 0.f, int slot = -1) {
    N::Session* const s = Hosting();
    if (!s) return;
    N::EventCuePayload p{};
    p.cueId = cue;
    p.x = x;
    p.y = y;
    if (slot > 0) s->SendReliableToSlot(slot, N::ReliableKind::EventCue, &p, sizeof(p));
    else s->SendReliable(N::ReliableKind::EventCue, &p, sizeof(p));
}

void* ObjectField(void* obj, const wchar_t* name) {
    const int32_t off = obj ? R::FindPropertyOffset(R::ClassOf(obj), name) : -1;
    return off >= 0 ? *reinterpret_cast<void**>(static_cast<uint8_t*>(obj) + off) : nullptr;
}

int32_t* CountOf(void* widget) {
    const int32_t off = widget ? R::FindPropertyOffset(R::ClassOf(widget), L"count") : -1;
    return off >= 0 ? reinterpret_cast<int32_t*>(static_cast<uint8_t*>(widget) + off) : nullptr;
}

bool RunFn(void* obj, const wchar_t* fn) {
    ue_wrap::ParamFrame pf(R::FindDispatchFunction(R::ClassOf(obj), fn, nullptr));
    return pf.valid() && ue_wrap::Call(obj, pf);
}

// CLIENT: count the copy up to the host's count with the copy's own addcount (its text and its "KILLS: n"). Before
// its count exists (its first 3 s) nothing is counted; the next score, or the end, counts it up.
void ApplyScore(int32_t score) {
    void* const widget = ObjectField(g_copy.Get(), L"killcount");
    int32_t* const count = CountOf(widget);
    if (!count) return;
    for (int i = 0; *count < score && i < 4096; ++i)
        if (!RunFn(widget, L"addcount")) break;
    ++g_scores;
}

// HOST: every ready living player's place, the host's first: a grunt chases no dead one.
struct Player { int slot; ue_wrap::FVector at; };
int Players(N::Session& s, Player* out) {
    int n = 0;
    auto& reg = coop::players::Registry::Get();
    if (void* const me = reg.Local(); me && reg.SlotAlive(0) && E::TryGetActorLocation(me, out[0].at)) out[n++].slot = 0;
    for (int slot = 1; slot < coop::players::kMaxPeers; ++slot) {
        void* const pup = coop::puppet_drive::Puppet(slot).GetActor();
        if (!s.IsSlotWorldReady(slot) || !pup || !reg.SlotAlive(static_cast<uint8_t>(slot)) || !E::TryGetActorLocation(pup, out[n].at))
            continue;
        out[n++].slot = slot;
    }
    return n;
}

// HOST: one grunt for each zone, about one of its players (in turn) and chasing that player.
void RollZones(N::Session& s, void* master) {
    Player p[coop::players::kMaxPeers];
    const int n = Players(s, p);
    int zone[coop::players::kMaxPeers];
    for (int i = 0; i < n; ++i) zone[i] = i;
    for (int i = 0; i < n; ++i)
        for (int j = i + 1; j < n; ++j) {
            const float dx = p[i].at.X - p[j].at.X, dy = p[i].at.Y - p[j].at.Y;
            if (dx * dx + dy * dy >= kZoneReach * kZoneReach) continue;
            const int from = zone[j], to = zone[i];
            for (int k = 0; k < n; ++k) if (zone[k] == from) zone[k] = to;
        }
    uint32_t zones = 0;
    ++g_rr;
    for (int z = 0; z < n; ++z) {
        int members[coop::players::kMaxPeers], m = 0;
        for (int i = 0; i < n; ++i) if (zone[i] == z) members[m++] = i;
        if (m == 0) continue;
        ++zones;
        const Player& who = p[members[g_rr % static_cast<uint32_t>(m)]];
        const bool served = who.slot == 0 || SP::Serve(master, static_cast<uint8_t>(who.slot), SP::kPlayerPawn);
        g_target = served ? who.slot : 0;
        g_inRoll = true;
        RunFn(master, L"spawnGrunt");
        g_inRoll = false;
        g_target = -1;
        if (who.slot != 0) SP::Unserve(master);
    }
    g_zones = zones;
}

sg::Verdict OnBeginPlayPre(const sg::Call& c) {
    if (!c.object || c.object == g_spawning) return sg::Verdict::Run;
    if (IsClient()) {
        // A master this client's own game began: the event is the host's.
        E::DestroyActor(c.object);
        UE_LOGI("madness_sync: this client's own madness combat refused");
        return sg::Verdict::Cancel;
    }
    if (!IsClient()) {
        g_hostMaster.Set(c.object);
        g_hostStartMs = ::GetTickCount64();
    }
    if (Hosting()) {
        Send(kCueMadnessStart, 0.f);
        UE_LOGI("madness_sync: the host's madness combat began; sent");
    }
    return sg::Verdict::Run;
}

// CLIENT: the copy rolls nothing; its kill bonus and its own track end are the host's.
sg::Verdict OnClientOnlyRefused(const sg::Call& c) {
    if (!IsClient()) return sg::Verdict::Run;
    if (c.tag == kTagTrackEnd && g_endOk) return sg::Verdict::Run;
    return sg::Verdict::Cancel;
}

sg::Verdict OnSpawnGruntPre(const sg::Call& c) {
    if (IsClient()) return sg::Verdict::Cancel;
    N::Session* const s = Hosting();
    if (!s || g_inRoll || !c.object) return sg::Verdict::Run;
    if (!SP::SeamsReady(SP::kPlayerPawn | SP::kPlayerCamera)) {
        UE_LOGW("madness_sync: the pawn and camera seams are not ready; this grunt is the host's alone");
        return sg::Verdict::Run;
    }
    RollZones(*s, c.object);
    return sg::Verdict::Cancel;
}

sg::Verdict OnGruntBeginPlayPre(const sg::Call& c) {
    if (g_target > 0 && c.object && SP::Serve(c.object, static_cast<uint8_t>(g_target), SP::kPlayerCamera))
        ++g_gruntsServed;
    return sg::Verdict::Run;
}

sg::Verdict OnTrackEndPre(const sg::Call& c) {
    if (IsClient()) return OnClientOnlyRefused(c);
    if (Hosting()) {
        int32_t* const count = CountOf(ObjectField(c.object, L"killcount"));
        Send(kCueMadnessEnd, count ? static_cast<float>(*count) : 0.f);
        g_hostMaster.Reset();
        UE_LOGI("madness_sync: the host's madness combat ends, score %d; sent", count ? *count : -1);
    }
    return sg::Verdict::Run;
}

void OnAddCountPost(const sg::Call& c) {
    if (!Hosting()) return;
    if (int32_t* const count = CountOf(c.object)) Send(kCueMadnessScore, static_cast<float>(*count));
}

void* ClassOfName(const wchar_t* name) {
    const CR::Resolved r = CR::ResolveClass(name, CR::AnyFamily(), CR::Load::Immediate);
    return r.state == CR::ClassState::Found ? r.cls : nullptr;
}

// HOST: each of the master's guns again at every ready client's feet.
void DrainHostGuns(N::Session& s) {
    std::vector<ue_wrap::CachedObjRef> guns;
    guns.swap(g_hostGuns);
    for (const ue_wrap::CachedObjRef& ref : guns) {
        void* const gun = ref.Get();
        if (!gun) continue;
        void* const cls = R::ClassOf(gun);
        for (int slot = 1; slot < coop::players::kMaxPeers; ++slot) {
            void* const pup = coop::puppet_drive::Puppet(slot).GetActor();
            ue_wrap::FVector at{};
            if (!s.IsSlotWorldReady(slot) || !pup || !E::TryGetActorLocation(pup, at)) continue;
            void* const a = E::BeginDeferredSpawn(cls, at, ue_wrap::FRotator{}, 0);
            if (a && E::FinishDeferredSpawn(a, at, ue_wrap::FRotator{})) ++g_gunCopies;
        }
        UE_LOGI("madness_sync: the master's '%ls' made at the clients' feet (%u so far)", R::ClassNameOf(gun).c_str(),
                g_gunCopies);
    }
}

}  // namespace

void Install(N::Session* session) {
    g_session.store(session, std::memory_order_release);
    if (!g_watched && !Off()) {
        g_watched = sg::WatchName(kRowBeginPlay, kTagBeginPlay, &OnBeginPlayPre, nullptr) &&
                    sg::WatchName(kRowTick, kTagTick, &OnClientOnlyRefused, nullptr) &&
                    sg::WatchName(kRowSpawnGrunt, kTagSpawnGrunt, &OnSpawnGruntPre, nullptr) &&
                    sg::WatchName(kRowKilled, kTagKilled, &OnClientOnlyRefused, nullptr) &&
                    sg::WatchName(kRowTrackEnd, kTagTrackEnd, &OnTrackEndPre, nullptr) &&
                    sg::WatchName(kRowAddCount, kTagAddCount, nullptr, &OnAddCountPost) &&
                    sg::WatchName(kRowGruntBeginPlay, kTagGrunt, &OnGruntBeginPlayPre, nullptr);
        if (!g_watched) UE_LOGE("madness: the gate took no watch on the madness event's functions");
    }
}

void Tick() {
    if (Off()) return;
    if (!g_watched) return;
    if (N::Session* const s = Hosting(); s && !g_hostGuns.empty()) DrainHostGuns(*s);
    if (!g_clientGuns.empty()) {
        // The copy's guns come just after its count: the host's newest score is counted on it now.
        if (g_lastScore > 0) ApplyScore(g_lastScore);
        std::vector<ue_wrap::CachedObjRef> guns;
        guns.swap(g_clientGuns);
        for (const ue_wrap::CachedObjRef& ref : guns)
            if (void* const gun = ref.Get()) E::DestroyActor(gun);
        UE_LOGI("madness_sync: this client's copy's own %zu gun(s) ended at their births -- the host's cross", guns.size());
    }
}

void NoteSpawn(void* source, void* spawned, bool host) {
    if (Off() || !source || !spawned) return;
    if (_wcsicmp(R::ClassNameOf(source).c_str(), kMasterClass) != 0) return;
    if (_wcsnicmp(R::ClassNameOf(spawned).c_str(), L"prop_funGun", 11) != 0) return;
    if (host && !Hosting()) return;
    std::vector<ue_wrap::CachedObjRef>& guns = host ? g_hostGuns : g_clientGuns;
    if (guns.size() < 16) guns.emplace_back().Set(spawned);
}

bool OnCue(const N::EventCuePayload& p) {
    if (p.cueId != kCueMadnessStart && p.cueId != kCueMadnessScore && p.cueId != kCueMadnessEnd) return false;
    if (Off()) return true;
    if (p.cueId == kCueMadnessStart) {
        if (g_copy.Alive()) return true;
        void* const me = coop::players::Registry::Get().Local();
        ue_wrap::FVector at{};
        void* const cls = ClassOfName(kMasterClass);
        if (!me || !E::TryGetActorLocation(me, at) || !cls) return true;
        void* const a = E::BeginDeferredSpawn(cls, at, ue_wrap::FRotator{}, 0);
        g_spawning = a;
        const bool ok = a && E::FinishDeferredSpawn(a, at, ue_wrap::FRotator{});
        g_spawning = nullptr;
        g_copy.Set(ok ? a : nullptr);
        g_lastScore = 0;
        // A joiner's copy: its track from where the host's is.
        const bool seek = ok && p.y > 0.f && E::PlayAudioComponentAt(ObjectField(a, L"MC_music"), p.y);
        if (p.y > 0.f) UE_LOGI("madness_sync: joined the host's madness combat %.0f s in (track seek=%d)", p.y, seek ? 1 : 0);
        UE_LOGI("madness_sync: the host's madness combat plays here (ok=%d)", ok ? 1 : 0);
        return true;
    }
    const int32_t score = static_cast<int32_t>(std::lround(p.x));
    g_lastScore = score;
    ApplyScore(score);
    if (void* const copy = p.cueId == kCueMadnessEnd ? g_copy.Get() : nullptr) {
        g_endOk = true;
        const bool ran = RunFn(copy, kTrackEnd);
        g_endOk = false;
        UE_LOGI("madness_sync: the host's madness combat ended here, score %d (ran=%d)", score, ran ? 1 : 0);
        g_copy.Reset();
    }
    return true;
}

void OnPeerWorldReady(int slot) {
    void* const master = g_hostMaster.Get();
    if (Off() || !Hosting() || !master) return;
    const float played = static_cast<float>(::GetTickCount64() - g_hostStartMs) / 1000.f;
    int32_t* const count = CountOf(ObjectField(master, L"killcount"));
    Send(kCueMadnessStart, 0.f, played > 0.f ? played : 0.001f, slot);
    Send(kCueMadnessScore, count ? static_cast<float>(*count) : 0.f, 0.f, slot);
    UE_LOGI("madness_sync: slot %d joined during the madness combat, %.0f s in; sent", slot, played);
}

void OnDisconnect() {
    g_session.store(nullptr, std::memory_order_release);
    g_hostMaster.Reset();
    g_lastScore = 0;
    g_copy.Reset();
    g_hostGuns.clear();
    g_clientGuns.clear();
}

uint32_t DevZones() { return g_zones; }
uint32_t DevGruntsServed() { return g_gruntsServed; }
uint32_t DevGunCopies() { return g_gunCopies; }
uint32_t DevScoresApplied() { return g_scores; }

uint64_t DevTargets() {
    N::Session* const s = Hosting();
    Player p[coop::players::kMaxPeers];
    uint64_t mask = 0;
    for (int i = 0, n = s ? Players(*s, p) : 0; i < n; ++i) mask |= uint64_t{1} << p[i].slot;
    return mask;
}

}  // namespace coop::madness_sync
