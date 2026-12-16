// coop/world/prank_sync.cpp -- see coop/world/prank_sync.h.
//
// 0.9.0n alienJump_C: begin play sets a 0.1 s looping `throw` timer and owns the camera of player 0; its box's overlap
// (and begin play when `debug`) shows the actor, sets `canJump` and activates its `audio`. `throw`, once it may jump and
// its trace to that camera is clear, spawns the props at it, hides, and 3 s later ends.
// bunnySpawner_C (an eaten bunny egg's) hides the ominous bunny and ends its collision as it mints the angry bunny.
// church_C: its tick, while it is not on screen, takes it to a random navmesh point (tp) turned to the ground there.
// rorGraf_C: 10 s after its begin play, and whenever its spot was not seen lately, it moves to a new random spot (move).
// triggerFallingSky_C: its sphere's overlap by any actor mints the falling sky on this machine's camera and ends it.

#include "coop/world/prank_sync.h"

#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/facts/function_row.h"


#include <cmath>
#include <cstring>
#include <unordered_map>
#include <vector>

namespace coop::prank_sync {
namespace {

namespace E = ue_wrap::engine;
namespace N = coop::net;
namespace R = ue_wrap::reflection;
namespace SG = ue_wrap::script_gate;

// The classes whose hidden flag crosses: each one's flag at its birth, and whether a show starts its `audio`.
struct Row {
    const wchar_t* cls;
    bool bornHidden;
    bool hums;
};
constexpr Row kRows[] = {
    {L"alienJump_C", true, true},        // the jumping alien: shown by its box
    {L"ominousBunny_C", false, false},   // the ominous bunny: hidden by an eaten egg's spawner
};

constexpr float kFindCm = 300.f;

// The level actors whose place is the host's: each one of its class in the level, moved by its own random roll, and its
// cues (its place, then its turn).
struct Placed {
    const wchar_t* cls;
    uint32_t placeCue, turnCue;
};
constexpr Placed kPlaced[] = {
    {L"church_C", kCuePlace, kCueTurn},
    {L"rorGraf_C", kCueGrafPlace, kCueGrafTurn},
};
constexpr float kMovedCm = 50.f, kTurnedDeg = 2.f;
struct Place {
    ue_wrap::FVector at{};
    ue_wrap::FRotator rot{};
    bool told = false;
};
Place g_placeTold[sizeof(kPlaced) / sizeof(kPlaced[0])];
ue_wrap::FVector g_placeWanted{};   // CLIENT: the place of the last place cue, for the turn cue that follows it
bool g_placeHave = false;

N::Session* g_session = nullptr;
std::unordered_map<void*, bool> g_told;   // HOST: each actor's hidden flag as last sent (its birth's until then)

bool IsHost() { return g_session && g_session->running() && g_session->role() == N::Role::Host; }
bool IsClient() { return g_session && g_session->connected() && g_session->role() == N::Role::Client; }

bool Hidden(void* a) {
    int32_t off = -1;
    uint8_t mask = 0;
    return R::FindBoolProperty(R::ClassOf(a), L"bHidden", off, mask) && off >= 0 &&
           (static_cast<const uint8_t*>(a)[off] & mask) != 0;
}

std::vector<void*>& Instances(const wchar_t* cls, std::vector<void*>& out) {
    out.clear();
    void* const base = ue_wrap::object_index::IsSeeded() ? ue_wrap::object_index::ClassByName(cls) : nullptr;
    if (base)
        ue_wrap::object_index::ForEachInstanceOfKind(
            base, [](void* ctx, void* o, int32_t) { static_cast<std::vector<void*>*>(ctx)->push_back(o); }, &out);
    return out;
}

// A cue to every client, or to one slot (a joiner's seed).
bool SendCue(uint32_t cue, float x, float y, float z, int toSlot = -1) {
    N::EventCuePayload p{};
    p.cueId = cue;
    p.x = x;
    p.y = y;
    p.z = z;
    if (!g_session->connected()) return false;
    return toSlot < 0 ? g_session->SendReliable(N::ReliableKind::EventCue, &p, sizeof(p))
                      : g_session->SendReliableToSlot(toSlot, N::ReliableKind::EventCue, &p, sizeof(p));
}

// HOST: placed actor `i` (kPlaced) at `a`'s place and turn, to every client when it moved since it was told, or to one
// joiner whatever was told.
void HostPlace(uint32_t i, void* a, int toSlot = -1) {
    ue_wrap::FVector at{};
    ue_wrap::FRotator rot{};
    if (!a || !R::IsLive(a) || !E::TryGetActorLocation(a, at) || !E::TryGetActorRotation(a, rot)) return;
    if (toSlot >= 0) {
        SendCue(kPlaced[i].placeCue, at.X, at.Y, at.Z, toSlot);
        SendCue(kPlaced[i].turnCue, rot.Pitch, rot.Yaw, rot.Roll, toSlot);
        return;
    }
    Place& t = g_placeTold[i];
    const float dx = at.X - t.at.X, dy = at.Y - t.at.Y, dz = at.Z - t.at.Z;
    const bool moved = !t.told || dx * dx + dy * dy + dz * dz > kMovedCm * kMovedCm ||
                       std::fabs(rot.Pitch - t.rot.Pitch) > kTurnedDeg || std::fabs(rot.Yaw - t.rot.Yaw) > kTurnedDeg ||
                       std::fabs(rot.Roll - t.rot.Roll) > kTurnedDeg;
    if (!moved) return;
    if (SendCue(kPlaced[i].placeCue, at.X, at.Y, at.Z) && SendCue(kPlaced[i].turnCue, rot.Pitch, rot.Yaw, rot.Roll)) {
        UE_LOGI("prank_sync: HOST %ls at (%.0f, %.0f, %.0f) -- sent to every client", kPlaced[i].cls, at.X, at.Y, at.Z);
        t = Place{at, rot, true};
    }
}

void* LiveOne(const wchar_t* cls) {
    static std::vector<void*> s_found;
    void* a = nullptr;
    for (void* o : Instances(cls, s_found))
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) a = o;
    return a;
}

// The falling sky is each player's own: a puppet's touch of a machine's trigger is refused there, so a client's body does
// not drop the sky on the host's camera, nor the host's on a client's.
UE_FACT_FN(kRowFallingSky, "prank_sync", L"triggerFallingSky_C",
           L"BndEvt__triggerFallingSky_Sphere_K2Node_ComponentBoundEvent_0_ComponentBeginOverlapSignature__DelegateSignature",
           Declared);
constexpr int kTagFallingSky = 0x50524B31;   // 'PRK1'
bool g_watched = false;
R::ParamOffset g_otherOff{L"OtherActor"};

SG::Verdict OnSkyPre(const SG::Call& c) {
    if (!g_session || !g_session->running()) return SG::Verdict::Run;
    void* other = nullptr;
    const int32_t off = g_otherOff.Of(c.function);
    if (off >= 0 && c.locals) std::memcpy(&other, c.locals + off, sizeof(other));
    if (!other || !coop::players::Registry::Get().IsPuppetBody(other)) return SG::Verdict::Run;
    static int s_said = 0;
    if (++s_said <= 4) UE_LOGI("prank_sync: a puppet's touch of the falling sky's trigger refused -- each player's own");
    return SG::Verdict::Cancel;
}

// HOST: row `row`'s actor `a` shows or hides: its cue to every client when its flag is not what was last told (its
// birth's until then).
void HostFlag(uint32_t row, void* a) {
    if (!a || !R::IsLive(a) || R::NameStartsWith(R::NameOf(a), L"Default__")) return;
    const bool hidden = Hidden(a);
    auto it = g_told.find(a);
    const bool told = it != g_told.end() ? it->second : kRows[row].bornHidden;
    if (hidden == told) return;
    ue_wrap::FVector at{};
    if (!E::TryGetActorLocation(a, at)) return;
    if (!SendCue(hidden ? kCueHide : kCueShow, at.X, at.Y, at.Z)) return;
    if (g_told.size() > 32)
        for (auto e = g_told.begin(); e != g_told.end();) e = R::IsLive(e->first) ? std::next(e) : g_told.erase(e);
    g_told[a] = hidden;
    UE_LOGI("prank_sync: HOST %ls %s at (%.0f, %.0f, %.0f) -- sent to every client", kRows[row].cls,
            hidden ? "hides" : "shows", at.X, at.Y, at.Z);
}

// The game's own changes, watched where they run: the alien's box and debug begin play show it and its throw hides it;
// the bunny spawner's graph (its begin play and each Delay's resume) hides the ominous bunny; the church's tp and the
// graffiti's move and check put them somewhere new.
UE_FACT_FN(kRowAlienBox, "prank_sync", L"alienJump_C",
           L"BndEvt__hillRollerSpawner_Box_K2Node_ComponentBoundEvent_1_ComponentBeginOverlapSignature__DelegateSignature",
           Declared);
UE_FACT_FN(kRowAlienBegin, "prank_sync", L"alienJump_C", L"ReceiveBeginPlay", Declared);
UE_FACT_FN(kRowAlienThrow, "prank_sync", L"alienJump_C", L"throw", Declared);
UE_FACT_FN(kRowBunnySpawner, "prank_sync", L"bunnySpawner_C", L"ExecuteUbergraph_bunnySpawner", Declared);
UE_FACT_FN(kRowChurchTp, "prank_sync", L"church_C", L"tp", Declared);
UE_FACT_FN(kRowGrafMove, "prank_sync", L"rorGraf_C", L"move", Declared);
UE_FACT_FN(kRowGrafCheck, "prank_sync", L"rorGraf_C", L"check", Declared);
constexpr int kTagHost = 0x50524B32;   // 'PRK2'

void OnAlienPost(const SG::Call& c) {
    if (IsHost()) HostFlag(0, c.object);
}
void OnBunnySpawnerPost(const SG::Call&) {
    if (!IsHost()) return;
    static std::vector<void*> s_found;
    for (void* a : Instances(kRows[1].cls, s_found)) HostFlag(1, a);
}
void OnChurchPost(const SG::Call& c) {
    if (IsHost()) HostPlace(0, c.object);
}
void OnGrafPost(const SG::Call& c) {
    if (IsHost()) HostPlace(1, c.object);
}

struct Watch {
    const ue_wrap::facts::Function& row;
    void (*post)(const SG::Call&);
};
const Watch kWatches[] = {
    {kRowAlienBox, &OnAlienPost},     {kRowAlienBegin, &OnAlienPost}, {kRowAlienThrow, &OnAlienPost},
    {kRowBunnySpawner, &OnBunnySpawnerPost}, {kRowChurchTp, &OnChurchPost}, {kRowGrafMove, &OnGrafPost},
    {kRowGrafCheck, &OnGrafPost},
};
bool g_hostWatched = false, g_hostSettled = false;

void SettleHostWatches() {
    if (g_hostSettled) return;
    if (!g_hostWatched) {
        g_hostWatched = true;
        bool all = true;
        for (const Watch& w : kWatches) all = SG::WatchName(w.row, kTagHost, nullptr, w.post) && all;
        if (!all) UE_LOGE("prank_sync: a watch on the pranks' own functions was refused -- that prank stays each copy's");
    }
    SG::ResolvePendingNames();
    for (const Watch& w : kWatches)
        if (!SG::NameWatchSettled(w.row, kTagHost)) return;
    g_hostSettled = true;
    for (const Watch& w : kWatches)
        if (!SG::NameWatchLive(w.row, kTagHost))
            UE_LOGW("prank_sync: the watch on %ls is not live -- its change stays the host's alone", w.row.Name());
}

}  // namespace

void Install(N::Session* session) {
    g_session = session;
    if (!g_watched && !(g_watched = SG::WatchName(kRowFallingSky, kTagFallingSky, &OnSkyPre, nullptr)))
        UE_LOGE("prank_sync: the gate took no watch on the falling sky");
}

void Tick() {
    if (g_session && g_session->running()) SettleHostWatches();
}

bool OnCue(const N::EventCuePayload& p) {
    const Placed* placed = nullptr;
    bool turn = false;
    for (const Placed& pl : kPlaced)
        if (p.cueId == pl.placeCue || p.cueId == pl.turnCue) {
            placed = &pl;
            turn = p.cueId == pl.turnCue;
        }
    if (p.cueId != kCueShow && p.cueId != kCueHide && !placed) return false;
    if (!IsClient() || !std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return true;
    if (placed && !turn) {
        if (std::fabs(p.x) > N::kMaxCoord || std::fabs(p.y) > N::kMaxCoord || std::fabs(p.z) > N::kMaxCoord) return true;
        g_placeWanted = ue_wrap::FVector{p.x, p.y, p.z};
        g_placeHave = true;
        return true;
    }
    if (placed) {
        if (!g_placeHave) return true;
        g_placeHave = false;
        static std::vector<void*> s_placed;
        const wchar_t* const cls = placed->cls;
        for (void* a : Instances(cls, s_placed)) {
            if (!a || !R::IsLive(a) || R::NameStartsWith(R::NameOf(a), L"Default__")) continue;
            const bool ok = E::SetActorLocation(a, g_placeWanted) && E::SetActorRotation(a, ue_wrap::FRotator{p.x, p.y, p.z});
            UE_LOGI("prank_sync: CLIENT %ls put at the host's (%.0f, %.0f, %.0f) (ok=%d)", cls, g_placeWanted.X,
                    g_placeWanted.Y, g_placeWanted.Z, ok ? 1 : 0);
        }
        return true;
    }
    static std::vector<void*> s_found;
    void* best = nullptr;
    const Row* bestRow = nullptr;
    float bestD = kFindCm * kFindCm;
    for (const Row& row : kRows)
        for (void* a : Instances(row.cls, s_found)) {
            ue_wrap::FVector at{};
            if (!a || !R::IsLive(a) || !E::TryGetActorLocation(a, at)) continue;
            const float dx = at.X - p.x, dy = at.Y - p.y, dz = at.Z - p.z, d = dx * dx + dy * dy + dz * dz;
            if (d < bestD) {
                bestD = d;
                best = a;
                bestRow = &row;
            }
        }
    if (!best) {
        UE_LOGW("prank_sync: CLIENT the host's actor at (%.0f, %.0f, %.0f) has no copy here", p.x, p.y, p.z);
        return true;
    }
    const bool show = p.cueId == kCueShow;
    E::SetActorHiddenInGame(best, !show);
    bool hum = false;
    if (show && bestRow->hums) {
        const int32_t off = R::FindPropertyOffset(R::ClassOf(best), L"audio");
        void* audio = nullptr;
        if (off >= 0) std::memcpy(&audio, static_cast<const uint8_t*>(best) + off, sizeof(audio));
        void* const f = audio && R::IsLive(audio) ? R::FindDispatchFunctionCached(R::ClassOf(audio), L"Activate") : nullptr;
        ue_wrap::ParamFrame pf(f);
        if (f && pf.valid()) {
            pf.Set<bool>(L"bReset", false);
            hum = ue_wrap::Call(audio, pf);
        }
    }
    UE_LOGI("prank_sync: CLIENT %ls %s here, as the host's (hum=%d)", bestRow->cls, show ? "shows" : "hides", hum ? 1 : 0);
    return true;
}

// A joiner at its world-ready: every flag that is not its birth's (a copy already there is unchanged by it), and every
// place, to that slot.
void OnPeerWorldReady(int slot) {
    if (!IsHost() || slot < 1 || slot >= static_cast<int>(N::kMaxPeers)) return;
    static std::vector<void*> s_found;
    size_t flags = 0;
    for (uint32_t row = 0; row < sizeof(kRows) / sizeof(kRows[0]); ++row)
        for (void* a : Instances(kRows[row].cls, s_found)) {
            ue_wrap::FVector at{};
            if (!a || !R::IsLive(a) || R::NameStartsWith(R::NameOf(a), L"Default__") || Hidden(a) == kRows[row].bornHidden ||
                !E::TryGetActorLocation(a, at))
                continue;
            if (SendCue(Hidden(a) ? kCueHide : kCueShow, at.X, at.Y, at.Z, slot)) ++flags;
        }
    for (uint32_t i = 0; i < sizeof(kPlaced) / sizeof(kPlaced[0]); ++i) HostPlace(i, LiveOne(kPlaced[i].cls), slot);
    UE_LOGI("prank_sync: HOST slot %d's world is ready -- %zu flag(s) and the places sent to it", slot, flags);
}

void OnDisconnect() {
    g_told.clear();
    for (Place& t : g_placeTold) t = Place{};
    g_placeHave = false;
    g_watched = false;
    g_hostWatched = g_hostSettled = false;
    g_session = nullptr;
}

}  // namespace coop::prank_sync
