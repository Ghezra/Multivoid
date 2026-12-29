// coop/world/world_relay_sync.cpp -- see coop/world/world_relay_sync.h.
//
// 0.9.0n. trigger_bloodSkeleton_C.runTrigger mints a bloodSkeletonSpawner_C (which leaves a decal_skeletonBlood_C) and ends;
// the signal screen's save calls it by its key. stepper_C.runTrigger shows the walker and walks its points. roz_anim_C's
// runTrigger starts its windup; its Sphere's overlap by a mainPlayer_C plays its attack montage and it vanishes.
// hillRollerSpawner_C's Spawn rolls its props, and its box (or, debug, its begin play) then activates `audio`, whose end
// clears the event and destroys it. skyUfo_C's timer1 (every 30-60 s) sets it at a random point 50 m to 1 km off.
// greenfireChecker_C's tick (10%, no green fire standing, no puddle of its own) mints puddle_C at itself. ticker_bp7Spawner_C
// mints NewBlueprint7_C (newvar_6 set) on the navmesh 100 m out; ticker_tick_C mints NewBlueprint17_C at the origin with
// `condition` and its key string, whose begin play ends the game.

#include "coop/world/world_relay_sync.h"
#include "coop/world/shared_scare_sync.h"  // the shared puddle

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"
#include "coop/world/anomaly_ask.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/class_resolve.h"
#include "ue_wrap/core/field_io.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/object_map.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/facts/function_row.h"

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace coop::world_relay_sync {
namespace {

namespace N  = coop::net;
namespace R  = ue_wrap::reflection;
namespace E  = ue_wrap::engine;
namespace CR = ue_wrap::class_resolve;
namespace sg = ue_wrap::script_gate;

UE_FACT_FN(kRowBlood, "world_relay_sync", L"trigger_bloodSkeleton_C", L"runTrigger", Declared);
UE_FACT_FN(kRowStepper, "world_relay_sync", L"stepper_C", L"runTrigger", Declared);
UE_FACT_FN(kRowRoz, "world_relay_sync", L"roz_anim_C", L"runTrigger", Declared);
UE_FACT_FN(kRowSound, "world_relay_sync", L"trigger_sound_C", L"runTrigger", Declared);
UE_FACT_FN(kRowRozHit, "world_relay_sync", L"roz_anim_C",
           L"BndEvt__Sphere_K2Node_ComponentBoundEvent_0_ComponentBeginOverlapSignature__DelegateSignature", Declared);
UE_FACT_FN(kRowRollerSpawn, "world_relay_sync", L"hillRollerSpawner_C", L"Spawn", Declared);
UE_FACT_FN(kRowUfoJump, "world_relay_sync", L"skyUfo_C", L"timer1", Declared);
UE_FACT_FN(kRowErrorBegin, "world_relay_sync", L"NewBlueprint17_C", L"ReceiveBeginPlay", Declared);
UE_FACT_FN(kRowFigureBegin, "world_relay_sync", L"NewBlueprint7_C", L"ReceiveBeginPlay", Declared);
UE_FACT_FN(kRowPuddleBegin, "world_relay_sync", L"puddle_C", L"ReceiveBeginPlay", Declared);
UE_FACT_FN(kRowClumpBegin, "world_relay_sync", L"prop_garbageClump_C", L"ReceiveBeginPlay", Declared);

constexpr int kTagBase = 0x57520000;    // 'WR', then the row
constexpr float kMatchCm = 500.f;
constexpr float kUfoMatchCm = 2000.f;
constexpr const wchar_t* kErrorKey = L"P3O1RMcdLLwFrtP3CMxLXg";

// The relayed triggers: who, what, its cue and its ask.
struct Trig {
    const ue_wrap::facts::Function* row;
    const wchar_t* cls;
    uint32_t cue;
    uint8_t op;    // 0: a client's own run is only cancelled (the host's box, seeing its puppet, runs it there)
    bool sphere;   // an overlap: its OtherActor is a player here
};
const Trig kTrigs[] = {
    {&kRowBlood, L"trigger_bloodSkeleton_C", kCueBlood, N::kAnomalyAskBloodSkeleton, false},
    {&kRowStepper, L"stepper_C", kCueStepper, N::kAnomalyAskStepper, false},
    {&kRowRoz, L"roz_anim_C", kCueRoz, N::kAnomalyAskRoz, false},
    {&kRowRozHit, L"roz_anim_C", kCueRozHit, N::kAnomalyAskRozHit, true},
    {&kRowSound, L"trigger_sound_C", kCueSound, 0, false},
};
constexpr int kTrigCount = static_cast<int>(sizeof(kTrigs) / sizeof(kTrigs[0]));
enum Extra { kXRoller = kTrigCount, kXUfo, kXError, kXFigure, kXPuddle, kXClump, kXCount };

std::atomic<N::Session*> g_session{nullptr};
bool g_watched = false;
bool g_applying = false;                  // CLIENT: our own replay runs
bool g_sharing = false;                   // HOST: the clumps we make for the other players are being born
uint32_t g_clumpsShared = 0;
ue_wrap::ObjectMap<ue_wrap::FVector> g_ufoFrom;   // HOST: a UFO's place before its jump
ue_wrap::ObjectMap<std::vector<ue_wrap::FVector>> g_ufoPast;  // HOST: the places each UFO jumped from
bool g_haveFrom = false;                  // CLIENT: a UFO's place before a jump, awaiting its after
bool g_fromMatched = false;               // CLIENT: that place names a UFO here (a joiner's catch-up sends several)
ue_wrap::FVector g_from{};
uint32_t g_sent = 0, g_applied = 0, g_asks = 0;

N::Session* Live(N::Role role) {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    return s && s->running() && s->connected() && s->role() == role ? s : nullptr;
}

bool Is(void* o, const wchar_t* cls) {
    return o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") && R::NameEquals(R::NameOf(R::ClassOf(o)), cls);
}

float D2(const ue_wrap::FVector& a, const ue_wrap::FVector& b) {
    return (a.X - b.X) * (a.X - b.X) + (a.Y - b.Y) * (a.Y - b.Y) + (a.Z - b.Z) * (a.Z - b.Z);
}

void* Nearest(const wchar_t* cls, const ue_wrap::FVector& at, float cm, bool subclasses = false) {
    void* best = nullptr;
    float bestD = cm * cm;
    for (void* o : ue_wrap::object_index::InstancesOf(cls)) {
        ue_wrap::FVector p{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || (!subclasses && !Is(o, cls)) ||
            !E::TryGetActorLocation(o, p))
            continue;
        const float d = D2(p, at);
        if (d < bestD) {
            bestD = d;
            best = o;
        }
    }
    return best;
}

void Send(N::Session& s, uint32_t cue, const ue_wrap::FVector& at, const char* what) {
    N::EventCuePayload p{};
    p.cueId = cue;
    p.x = at.X;
    p.y = at.Y;
    p.z = at.Z;
    const bool ok = s.SendReliable(N::ReliableKind::EventCue, &p, sizeof(p));
    ++g_sent;
    UE_LOGI("world_relay: HOST %s at (%.0f, %.0f, %.0f) -- sent (ok=%d)", what, at.X, at.Y, at.Z, ok ? 1 : 0);
}

void* OtherActor(const sg::Call& c) {
    const int32_t off = c.locals ? R::FindParamOffset(c.function, L"OtherActor") : -1;
    void* o = nullptr;
    if (off >= 0) std::memcpy(&o, c.locals + off, sizeof(o));
    return o && R::IsLive(o) ? o : nullptr;
}

// Run a relayed trigger on `actor`, its overlap's OtherActor the player here.
bool RunTrig(const Trig& t, void* actor) {
    ue_wrap::ParamFrame pf(R::FindDispatchFunction(R::ClassOf(actor), t.row->Name(), nullptr));
    if (!pf.valid()) return false;
    if (t.sphere && !pf.Set<void*>(L"OtherActor", coop::players::Registry::Get().Local())) return false;
    return ue_wrap::Call(actor, pf);
}

// A relayed trigger: the host's run is sent; a client's own run is the host's to make.
sg::Verdict OnTrigPre(const sg::Call& c) {
    const int i = c.tag - kTagBase;
    if (i < 0 || i >= kTrigCount || g_applying || !c.object) return sg::Verdict::Run;
    const Trig& t = kTrigs[i];
    void* const other = t.sphere ? OtherActor(c) : nullptr;
    if (t.sphere && !(other && R::ClassNameOf(other) == L"mainPlayer_C")) return sg::Verdict::Run;
    ue_wrap::FVector at{};
    if (!E::TryGetActorLocation(c.object, at)) return sg::Verdict::Run;
    if (N::Session* const h = Live(N::Role::Host)) {
        Send(*h, t.cue, at, "a relayed trigger runs");
        return sg::Verdict::Run;
    }
    if (!Live(N::Role::Client)) return sg::Verdict::Run;
    if ((t.sphere && other != coop::players::Registry::Get().Local()) || t.op == 0) return sg::Verdict::Cancel;
    const bool sent = coop::anomaly_ask::Send(t.op, at.X, at.Y, at.Z);
    ++g_asks;
    UE_LOGI("world_relay: CLIENT %ls's run (op %u) at (%.0f, %.0f, %.0f) -- asked of the host (sent=%d)", t.cls, t.op, at.X,
            at.Y, at.Z, sent ? 1 : 0);
    return sg::Verdict::Cancel;
}

void OnExtraPre(const sg::Call& c) {
    if (c.tag == kTagBase + kXUfo && Live(N::Role::Host) && c.object) {
        ue_wrap::FVector at{};
        if (E::TryGetActorLocation(c.object, at)) g_ufoFrom[c.object] = at;
    }
}

sg::Verdict OnExtraGate(const sg::Call& c) {
    OnExtraPre(c);
    return sg::Verdict::Run;
}

float FloatOf(void* o, const wchar_t* name) {
    const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), name) : -1;
    float v = 0.f;
    if (off >= 0) std::memcpy(&v, static_cast<uint8_t*>(o) + off, sizeof(v));
    return v;
}

int ByteOf(void* o, const wchar_t* name) {
    const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), name) : -1;
    return off >= 0 ? static_cast<uint8_t*>(o)[off] : -1;
}

void PrepClump(void* a) {
    const int32_t t = R::FindPropertyOffset(R::ClassOf(a), L"chiptype");
    const int32_t l = R::FindPropertyOffset(R::ClassOf(a), L"lifespan");
    const float life = 600.f;
    if (t >= 0) static_cast<uint8_t*>(a)[t] = 5;
    if (l >= 0) std::memcpy(static_cast<uint8_t*>(a) + l, &life, sizeof(life));
}

void* Make(const wchar_t* cls, const ue_wrap::FVector& at, void (*prep)(void*));

// HOST: the Halloween master's hourly garbage clump (chip type 5, a 600 s life: no other maker gives a clump that life)
// falls about player 0; each other player whose world is ready gets one at the same offset from its body.
void ShareClump(void* clump, const ue_wrap::FVector& at) {
    if (g_sharing || ByteOf(clump, L"chiptype") != 5 || std::fabs(FloatOf(clump, L"lifespan") - 600.f) > 0.5f) return;
    N::Session* const s = Live(N::Role::Host);
    void* const me = coop::players::Registry::Get().Local();
    ue_wrap::FVector mine{};
    if (!s || !me || !E::TryGetActorLocation(me, mine)) return;
    int made = 0;
    g_sharing = true;
    for (int slot = 1; slot < static_cast<int>(N::kMaxPeers); ++slot) {
        coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(static_cast<uint8_t>(slot));
        void* const body = rp ? rp->GetActor() : nullptr;
        ue_wrap::FVector b{};
        if (!s->IsSlotWorldReady(slot)) continue;
        if (!body || !R::IsLive(body) || !E::TryGetActorLocation(body, b)) {
            UE_LOGW("world_relay: HOST no Halloween clump for slot %d: its body is not here", slot);
            continue;
        }
        const ue_wrap::FVector put{b.X + at.X - mine.X, b.Y + at.Y - mine.Y, b.Z + at.Z - mine.Z};
        const bool ok = Make(L"prop_garbageClump_C", put, &PrepClump) != nullptr;
        made += ok ? 1 : 0;
        UE_LOGI("world_relay: HOST a Halloween clump for slot %d at (%.0f, %.0f, %.0f) (ok=%d)", slot, put.X, put.Y, put.Z,
                ok ? 1 : 0);
    }
    g_sharing = false;
    g_clumpsShared += static_cast<uint32_t>(made);
    UE_LOGI("world_relay: HOST the Halloween master's clump fell about the host -- %d more about the other players", made);
}

void OnExtraPost(const sg::Call& c) {
    N::Session* const s = Live(N::Role::Host);
    ue_wrap::FVector at{};
    if (!s || !c.object || !E::TryGetActorLocation(c.object, at)) return;
    switch (c.tag - kTagBase) {
        case kXRoller: Send(*s, kCueRumble, at, "the hill roller rumbles"); break;
        case kXUfo: {
            const ue_wrap::FVector* const held = g_ufoFrom.Find(c.object);
            if (!held) return;
            const ue_wrap::FVector from = *held;
            std::vector<ue_wrap::FVector>& past = g_ufoPast[c.object];
            if (past.size() < 32) past.push_back(from);
            Send(*s, kCueUfoFrom, from, "a sky UFO jumps from");
            Send(*s, kCueUfoTo, at, "a sky UFO jumps to");
            g_ufoFrom.Erase(c.object);
            break;
        }
        case kXError: Send(*s, kCueError, at, "the major error"); break;
        case kXFigure:
            // The game has a second class of this name, which has no `newvar_6` and flickers nothing; the watch matches both.
            if (R::FindPropertyOffset(R::ClassOf(c.object), L"newvar_6") < 0) return;
            Send(*s, kCueFigure, at, "the flickering figure");
            break;
        case kXPuddle:
            // Shared: the host's puddle is every peer's (the NPC lane), chasing the player nearest its birth.
            if (coop::shared_scare_sync::Active()) coop::shared_scare_sync::OnHostPuddle(c.object, at.X, at.Y, at.Z);
            else Send(*s, kCuePuddle, at, "a green-fire puddle");
            break;
        case kXClump: ShareClump(c.object, at); break;
        default: break;
    }
}

bool SetBool(void* o, const wchar_t* name, bool v) {
    int32_t off = -1;
    uint8_t mask = 0;
    if (!R::FindBoolProperty(R::ClassOf(o), name, off, mask) || off < 0) return false;
    uint8_t& b = static_cast<uint8_t*>(o)[off];
    b = static_cast<uint8_t>(v ? (b | mask) : (b & ~mask));
    return true;
}

void* Make(const wchar_t* cls, const ue_wrap::FVector& at, void (*prep)(void*)) {
    const CR::Resolved r = CR::ResolveClass(cls, CR::AnyFamily(), CR::Load::Immediate);
    if (r.state != CR::ClassState::Found || !r.cls) return nullptr;
    void* const a = E::BeginDeferredSpawn(r.cls, at, ue_wrap::FRotator{});
    if (!a) return nullptr;
    if (prep) prep(a);
    return E::FinishDeferredSpawn(a, at, ue_wrap::FRotator{}) ? a : nullptr;
}

void PrepError(void* a) {
    SetBool(a, L"condition", true);
    const int32_t off = R::FindPropertyOffset(R::ClassOf(a), L"newvar_0");
    if (off >= 0) ue_wrap::field_io::WriteFStringField(a, off, kErrorKey);
}
void PrepFigure(void* a) { SetBool(a, L"newvar_6", true); }

// CLIENT: the host's hill roller rumbles here: a copy at its place sounds its rumble and ends with it.
bool Rumble(const ue_wrap::FVector& at) {
    void* const copy = Make(L"hillRollerSpawner_C", at, nullptr);
    const int32_t off = copy ? R::FindPropertyOffset(R::ClassOf(copy), L"audio") : -1;
    void* const audio = off >= 0 ? *reinterpret_cast<void**>(static_cast<uint8_t*>(copy) + off) : nullptr;
    ue_wrap::ParamFrame pf(audio && R::IsLive(audio) ? R::FindDispatchFunction(R::ClassOf(audio), L"Activate", nullptr) : nullptr);
    return pf.valid() && pf.Set<bool>(L"bReset", false) && ue_wrap::Call(audio, pf);
}

}  // namespace

bool Active() {
    static const bool off = coop::config::ResolveFlag(coop::config_registry::rows::entity_gaps_off);
    return !off;
}

void Install(N::Session* session) { g_session.store(session, std::memory_order_release); }

void Tick() {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    if (g_watched || !s || !s->running() || !Active()) return;
    bool ok = true;
    for (int i = 0; i < kTrigCount && ok; ++i) ok = sg::WatchName(*kTrigs[i].row, kTagBase + i, &OnTrigPre, nullptr);
    ok = ok && sg::WatchName(kRowRollerSpawn, kTagBase + kXRoller, nullptr, &OnExtraPost) &&
         sg::WatchName(kRowUfoJump, kTagBase + kXUfo, &OnExtraGate, &OnExtraPost) &&
         sg::WatchName(kRowErrorBegin, kTagBase + kXError, nullptr, &OnExtraPost) &&
         sg::WatchName(kRowFigureBegin, kTagBase + kXFigure, nullptr, &OnExtraPost) &&
         sg::WatchName(kRowPuddleBegin, kTagBase + kXPuddle, nullptr, &OnExtraPost) &&
         sg::WatchName(kRowClumpBegin, kTagBase + kXClump, nullptr, &OnExtraPost);
    if ((g_watched = ok)) UE_LOGI("world_relay: the relayed triggers, the rumble, the sky UFOs' jumps and the rolled visitors are watched");
}

bool OnCue(const N::EventCuePayload& p) {
    if ((p.cueId < kCueBlood || p.cueId > kCueUfoTo) && p.cueId != kCueSound) return false;
    if (!Active() || !std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return true;
    const ue_wrap::FVector at{p.x, p.y, p.z};
    ++g_applied;
    for (const Trig& t : kTrigs) {
        if (t.cue != p.cueId) continue;
        void* const a = Nearest(t.cls, at, kMatchCm);
        g_applying = true;
        const bool ran = a && RunTrig(t, a);
        g_applying = false;
        UE_LOGI("world_relay: CLIENT the host's %ls ran -- the one here ran (found=%d ran=%d)", t.cls, a ? 1 : 0, ran ? 1 : 0);
        return true;
    }
    bool ok = false;
    const char* what = "";
    switch (p.cueId) {
        case kCueRumble: ok = Rumble(at); what = "the hill roller's rumble"; break;
        case kCueUfoFrom:
            // A joiner's catch-up names each place the UFO jumped from: the first that names a UFO here is kept.
            if (!g_haveFrom || !g_fromMatched) {
                g_from = at;
                g_haveFrom = true;
                g_fromMatched = Nearest(L"skyUfo_C", at, kUfoMatchCm) != nullptr;
            }
            return true;
        case kCueUfoTo: {
            void* const u = g_haveFrom ? Nearest(L"skyUfo_C", g_from, kUfoMatchCm) : nullptr;
            g_haveFrom = false;
            g_fromMatched = false;
            ok = u && E::SetActorLocation(u, at);
            what = "a sky UFO's jump";
            break;
        }
        case kCueError: ok = Make(L"NewBlueprint17_C", at, &PrepError) != nullptr; what = "the major error"; break;
        case kCueFigure: ok = Make(L"NewBlueprint7_C", at, &PrepFigure) != nullptr; what = "the flickering figure"; break;
        case kCuePuddle: ok = Make(L"puddle_C", at, nullptr) != nullptr; what = "a green-fire puddle"; break;
        default: break;
    }
    UE_LOGI("world_relay: CLIENT %s at (%.0f, %.0f, %.0f) -- made here (ok=%d)", what, at.X, at.Y, at.Z, ok ? 1 : 0);
    return true;
}

void OnTriggerAsk(uint8_t slot, uint8_t op, float x, float y, float z) {
    if (!Active() || !Live(N::Role::Host)) return;
    for (const Trig& t : kTrigs) {
        if (t.op != op) continue;
        void* const a = Nearest(t.cls, ue_wrap::FVector{x, y, z}, kMatchCm);
        const bool ran = a && RunTrig(t, a);
        UE_LOGI("world_relay: slot %u asked %ls's run (op %u) -- the host's ran=%d", slot, t.cls, op, ran ? 1 : 0);
        return;
    }
}

void OnPeerWorldReady(int slot) {
    N::Session* const s = Live(N::Role::Host);
    if (!s || !Active() || slot < 1 || slot >= static_cast<int>(N::kMaxPeers)) return;
    int sent = 0;
    for (void* u : ue_wrap::object_index::InstancesOf(L"skyUfo_C")) {
        ue_wrap::FVector now{};
        const std::vector<ue_wrap::FVector>* const past = g_ufoPast.Find(u);
        if (!Is(u, L"skyUfo_C") || !past || !E::TryGetActorLocation(u, now)) continue;
        auto send = [&](uint32_t cue, const ue_wrap::FVector& at) {
            N::EventCuePayload p{};
            p.cueId = cue;
            p.x = at.X;
            p.y = at.Y;
            p.z = at.Z;
            s->SendReliableToSlot(slot, N::ReliableKind::EventCue, &p, sizeof(p));
        };
        for (const ue_wrap::FVector& from : *past) send(kCueUfoFrom, from);
        send(kCueUfoTo, now);
        ++sent;
    }
    UE_LOGI("world_relay: HOST slot %d's world is ready -- %d sky UFOs that jumped sent with their past places", slot, sent);
}

void OnDisconnect() {
    g_session.store(nullptr, std::memory_order_release);
    g_ufoFrom.Clear();
    g_ufoPast.Clear();
    g_haveFrom = false;
    g_fromMatched = false;
    g_applying = false;
}

uint32_t DevSent() { return g_sent; }
uint32_t DevApplied() { return g_applied; }
uint32_t DevAsks() { return g_asks; }
uint32_t DevClumpsShared() { return g_clumpsShared; }

}  // namespace coop::world_relay_sync
