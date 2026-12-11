// src/coop/dev/entity_probe_25.cpp -- part 25 of entity_probe (see coop/dev/entity_probe.h); its arms are told where each is
// defined. TEST-ONLY.

#include "entity_probe_detail.h"   // co-located private header

#include "coop/dev/drill_chat.h"
#include "coop/player/puppet_drive.h"
#include "coop/props/prop_rest_park.h"
#include "coop/world/sound_relay.h"
#include "ue_wrap/core/asset_load.h"
#include "ue_wrap/world/explosion.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <memory>
#include <unordered_set>
#include <vector>

namespace coop::dev::entity_probe::detail {

// VOTVCOOP_ENTITY_PROBE=pilefall: phase 2's measure of the host physics model (a moving prop's motion is the host's). HOST, once
// slot 1 lives and t >= 60 s: twenty boxes spawned in five layers of four, 1.5 m to 4 m up, 2.5 m before slot 1's puppet, so
// they fall and tumble onto each other on the host's physics. Both peers track the new boxes (a client: the boxes it did not
// have at t = 30 s) and, from the first sight of twenty, log each one's pose and whether its body simulates every frame for
// 1.5 s and every 100 ms after, for 12 s in all, stamped with the machine's tick count (the rig's peers share one machine, so the stamps compare). Both count the
// impact events the game's comp_physicsImpact_C::hitcpp receives on those boxes, and those over the 10-unit impulse its body
// needs before it plays the impact sound. The verdict is offline: each client sample is paired with the host's sample
// nearest in time, at the lag that fits best. Red: client_park_rest off.
// VOTVCOOP_PILE_BLAST=<s> (every peer): s seconds after the drop the host sets off the game's explosion_C at the pile's foot,
// its class defaults with no damage, fire or shake: phase 7's measure, more boxes moving at once than the host coasts. Both
// peers sample every frame from 0.5 s before it to 2 s after and go on 10 s past it; the host logs the blast's stamp.
// VOTVCOOP_PILE_HOST_AWAY=<m>: from t = 45 s the host stands that far from slot 1, 5 m up, held there to the end, so the
// pile lands beyond its camera's impact range (red for that: impact_far_off).
bool PileFallMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "pilefall";
    return v;
}

namespace {

constexpr const wchar_t* kBoxPath = L"/Game/objects/prop_box.prop_box_C";
UE_FACT_FN(kRowHitCpp, "entity_probe", L"comp_physicsImpact_C", L"hitcpp", Declared);
constexpr int kTagHit = 0x50464831;   // 'PFH1'
int Layers() {
    static const int v = [] {
        const int n = std::atoi(coop::config::ReadEnv("VOTVCOOP_PILE_LAYERS").c_str());
        return n >= 1 && n <= 20 ? n : 5;
    }();
    return v;
}
constexpr uint64_t kSampleEveryMs = 100;
constexpr uint64_t kSampleForMs = 12000;
constexpr uint64_t kEveryFrameMs = 1500;
uint64_t BlastMs() {
    static const uint64_t v = [] {
        const int s = std::atoi(coop::config::ReadEnv("VOTVCOOP_PILE_BLAST").c_str());
        return s > 0 && s <= 60 ? static_cast<uint64_t>(s) * 1000u : 0u;
    }();
    return v;
}
ue_wrap::FVector g_pileFoot{};   // HOST: the pile's foot, where the blast goes off

std::unordered_set<void*> g_known;     // boxes this peer had before the drop
std::vector<void*> g_tracked;          // the dropped boxes
std::unordered_set<void*> g_impacts;   // their physicsImpact components
uint32_t g_hits = 0, g_hitsLoud = 0, g_hitsAll = 0;
coop::sound_relay::Counts g_soundsAtDrop{};   // the relay's counts when the pile dropped

ue_wrap::script_gate::Verdict HitPre(const ue_wrap::script_gate::Call& c) {
    ++g_hitsAll;
    if (!c.object || !g_impacts.count(c.object)) return ue_wrap::script_gate::Verdict::Run;
    ++g_hits;
    const int32_t off = c.function && c.locals ? R::FindPropertyOffset(c.function, L"normalImpulse") : -1;
    if (off >= 0) {
        const auto* v = reinterpret_cast<const float*>(c.locals + off);
        if (std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]) > 10.f) ++g_hitsLoud;
    }
    return ue_wrap::script_gate::Verdict::Run;
}

bool BasketArm() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "basketgrab";
    return v;
}

constexpr const wchar_t* kBasketPath = L"/Game/objects/prop_container_pbasket.prop_container_pbasket_C";
constexpr const wchar_t* kDiscPath   = L"/Game/objects/prop_floppyDisc.prop_floppyDisc_C";
constexpr const wchar_t* kChipperPath = L"/Game/objects/woodchipper.woodchipper_C";

// The drill's props this peer has: boxes, or the basket arm's basket and discs.
std::vector<void*> LiveOf(const wchar_t* cls) {
    std::vector<void*> out;
    for (void* o : R::FindObjectsByClass(cls))
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) out.push_back(o);
    return out;
}

void* ImpactOf(void* box) {
    static R::InstanceOffset s_impact(L"physicsImpact");
    const int32_t off = box ? s_impact.Of(box) : -1;
    void* const comp = off >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(box) + off) : nullptr;
    return comp && R::IsLive(comp) ? comp : nullptr;
}

std::vector<void*> LiveBoxes() {
    std::vector<void*> out;
    for (void* o : R::FindObjectsByClass(L"prop_box_C"))
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) out.push_back(o);
    return out;
}

void Track(void* box) {
    g_tracked.push_back(box);
    if (void* comp = ImpactOf(box)) g_impacts.insert(comp);
}

// Microseconds on the performance counter: one clock for every process on the machine, fine enough for a frame's step
// (the tick count moves in 10 to 16 ms steps, a frame's length).
uint64_t NowUs() {
    static const uint64_t f = [] { LARGE_INTEGER q; ::QueryPerformanceFrequency(&q); return static_cast<uint64_t>(q.QuadPart); }();
    LARGE_INTEGER c;
    ::QueryPerformanceCounter(&c);
    return static_cast<uint64_t>(c.QuadPart) / f * 1000000ull + static_cast<uint64_t>(c.QuadPart) % f * 1000000ull / f;
}

void Sample(const char* who) {
    const uint64_t us = NowUs();
    // The world's clock too: a frame is drawn by the game's time, so a frame's step is judged against it (smoothness).
    float gt = 0.f;
    E::TryGetWorldTimeSeconds(gt);
    for (void* o : g_tracked) {
        ue_wrap::FVector at{};
        ue_wrap::FRotator rot{};
        if (!R::IsLive(o) || !E::TryGetActorLocation(o, at) || !E::TryGetActorRotation(o, rot)) continue;
        void* const mesh = ue_wrap::prop::GetStaticMesh(o);
        UE_LOGI("[PILE] %s us=%llu gt=%.5f eid=%u at %.2f %.2f %.2f rot %.2f %.2f %.2f sim=%d", who,
                static_cast<unsigned long long>(us), gt, coop::element::Registry::Get().EidForActor(o), at.X, at.Y, at.Z,
                rot.Pitch, rot.Yaw, rot.Roll, mesh && E::IsComponentSimulatingPhysics(mesh) ? 1 : 0);
    }
}

// Five layers of four boxes (VOTVCOOP_PILE_LAYERS of them), from 1.5 m up, 60 cm apart, 2.5 m before slot 1's puppet; each tracked. False when the puppet
// or the box class is not there yet.
bool DropPile() {
    void* const puppet = coop::puppet_drive::Puppet(1).GetActor();
    void* const cls = ue_wrap::asset_load::LoadObjectByPath(kBoxPath);
    ue_wrap::FVector at{};
    if (!puppet || !cls || !E::TryGetActorLocation(puppet, at)) return false;
    const ue_wrap::FVector f = E::GetActorForwardVector(puppet);
    const ue_wrap::FVector side{-f.Y, f.X, 0.f};
    const ue_wrap::FVector c{at.X + f.X * 250.f, at.Y + f.Y * 250.f, at.Z};
    g_pileFoot = c;
    for (int layer = 0; layer < Layers(); ++layer)
        for (int k = 0; k < 4; ++k) {
            // Each layer turned a little and pushed off the one below, so the pile topples.
            const float fo = (k / 2 - 0.5f) * 45.f + layer * 9.f, so = (k % 2 - 0.5f) * 45.f - layer * 6.f;
            const ue_wrap::FVector p{c.X + f.X * fo + side.X * so, c.Y + f.Y * fo + side.Y * so, c.Z + 150.f + layer * 60.f};
            if (void* box = E::SpawnActor(cls, p)) Track(box);
        }
    return true;
}

// HOST: the game's own explosion at the pile's foot, from its class defaults, harmless: no damage, no fire, no shake.
bool Blast() {
    namespace X = ue_wrap::explosion;
    X::Resolve();
    void* const cdo = R::FindClassDefaultObject(L"explosion_C");
    X::Params p{};
    if (!X::Resolved(X::Cls::Explosion) || !cdo || !X::ReadParams(cdo, p)) return false;
    p.damage = 0.f;
    p.fireStrength = 0.f;
    p.fireFuel = 0.f;
    p.innerShake = 0.f;
    p.outerShake = 0.f;
    const float loc[3] = {g_pileFoot.X, g_pileFoot.Y, g_pileFoot.Z + 20.f}, rot[3] = {0.f, 0.f, 0.f}, scale[3] = {1.f, 1.f, 1.f};
    const bool ok = X::SpawnDeferred(X::Cls::Explosion, loc, rot, scale, p, nullptr) != nullptr;
    UE_LOGI("[PILE] host: blast us=%llu radius %.0f force %.0f (%s)", static_cast<unsigned long long>(NowUs()), p.radius, p.force,
            ok ? "made" : "REFUSED");
    return ok;
}

float HostAwayCm() {
    static const float v = [] {
        const float m = static_cast<float>(std::atof(coop::config::ReadEnv("VOTVCOOP_PILE_HOST_AWAY").c_str()));
        return m > 0.f && m <= 1000.f ? m * 100.f : 0.f;
    }();
    return v;
}

// The host's stand for HostAwayCm: the first spot the engine's teleport takes, tried along the line from slot 1's puppet to
// the host and then around it, 5 m, 20 m and 50 m up (a spot inside a hill or a tree is refused). Held there each step.
void HoldHostAway() {
    static int s_state = 0;   // 0 looking, 1 held, 2 gave up
    static ue_wrap::FVector s_at{};
    if (s_state == 2) return;
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    if (s_state == 1) {
        E::TeleportTo(me, s_at, {});
        return;
    }
    void* const puppet = coop::puppet_drive::Puppet(1).GetActor();
    ue_wrap::FVector p{}, h{};
    if (!puppet || !E::TryGetActorLocation(puppet, p) || !E::TryGetActorLocation(me, h)) return;
    float dx = h.X - p.X, dy = h.Y - p.Y;
    const float len = std::sqrt(dx * dx + dy * dy);
    if (len > 1.f) { dx /= len; dy /= len; } else { dx = 1.f; dy = 0.f; }
    const float base = std::atan2(dy, dx);
    for (float up : {500.f, 2000.f, 5000.f})
        for (int k = 0; k < 8; ++k) {
            const float ang = base + k * 0.785398f;
            const ue_wrap::FVector at{p.X + std::cos(ang) * HostAwayCm(), p.Y + std::sin(ang) * HostAwayCm(), p.Z + up};
            ue_wrap::FVector got{};
            if (!E::TeleportTo(me, at, {}) || !E::TryGetActorLocation(me, got)) continue;
            const float gx = got.X - p.X, gy = got.Y - p.Y;
            if (std::sqrt(gx * gx + gy * gy) < HostAwayCm() * 0.9f) continue;
            s_at = got;
            s_state = 1;
            UE_LOGI("[PILE] host: held %.0f m from slot 1 at %.0f %.0f %.0f (try %d, %.0f m up)", HostAwayCm() / 100.f, got.X,
                    got.Y, got.Z, k, up / 100.f);
            return;
        }
    s_state = 2;
    UE_LOGI("[PILE] host: NO stand %.0f m from slot 1 took the teleport -- the drill is void", HostAwayCm() / 100.f);
}

float Dist3(const ue_wrap::FVector& a, const ue_wrap::FVector& b) {
    const float x = a.X - b.X, y = a.Y - b.Y, z = a.Z - b.Z;
    return std::sqrt(x * x + y * y + z * z);
}

}  // namespace

// VOTVCOOP_ENTITY_PROBE=pilewatch: pilefall's drop for a person to watch through slot 1's window. HOST only, from t >= 60 s:
// every 20 s the last pile is destroyed and a new one dropped, eight times, each announced in chat 3 s before it falls.
bool PileWatchMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "pilewatch";
    return v;
}

void PileWatchStep(coop::net::Session& session, bool host, uint64_t t) {
    if (!host || !session.IsSlotWorldReady(1) || t < 60000u) return;
    constexpr int kDrops = 8;
    constexpr uint64_t kEveryMs = 20000, kWarnMs = 3000;
    static int s_drop = 0;
    static bool s_warned = false;
    if (s_drop >= kDrops) return;
    const uint64_t due = 60000u + kWarnMs + static_cast<uint64_t>(s_drop) * kEveryMs;
    if (!s_warned && t >= due - kWarnMs) {
        s_warned = true;
        char line[96];
        std::snprintf(line, sizeof line, "pile %d of %d in 3 s (park %s, projection %s)", s_drop + 1, kDrops,
                      coop::prop_rest_park::FlagSet() ? "on" : "off",
                      coop::config::ReadEnv("VOTVCOOP_DRIVE_PROJECT_OFF") == "1" ? "off" : "on");
        coop::dev::drill_chat::Say(line);
    }
    if (t < due) return;
    for (void* o : g_tracked)
        if (R::IsLive(o)) E::DestroyActor(o);
    g_tracked.clear();
    g_impacts.clear();
    if (!DropPile()) return;
    UE_LOGI("[PILE] watch: pile %d of %d dropped", s_drop + 1, kDrops);
    ++s_drop;
    s_warned = false;
    if (s_drop == kDrops) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=stackgrab: a client's grab of a box another box rests on. HOST, once slot 1 lives and t >= 60 s: box A
// 1.2 m before slot 1's puppet and box B 80 cm above it, so B falls and rests on A. Slot 1, once it sees two new boxes and 8 s
// more: the director's aimed grab of the lower one (the use key's chain), then 1.5 s held, each box's move logged, and a let-go.
// Five rounds, 18 s apart (all before the rig save's own explosion, about 3 min 11 s into the host's run), each its own pair. The verdict per round: A moved 20 cm or more in the hand. Red: client_park_rest
// off. VOTVCOOP_ENTITY_PROBE=basketgrab: the same with an open basket for A and three floppy discs dropped into it for B
// (issue #86: a basket with items inside that a client could not pick up).
bool StackGrabMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "stackgrab" || BasketArm();
    return v;
}

void StackGrabStep(coop::net::Session& session, bool host, uint64_t t) {
    constexpr int kRounds = 5;
    constexpr uint64_t kFirstMs = 50000, kEveryMs = 18000;   // the fifth before the save's explosion
    auto& reg = coop::players::Registry::Get();
    void* const me = reg.Local();
    if (!me) return;
    if (host) {
        static int s_round = 0;
        static std::vector<void*> s_made;
        static bool s_done = false;
        if (s_round >= kRounds) {   // the client's last round ends inside 20 s of its pair
            if (!s_done && t >= kFirstMs + kRounds * kEveryMs) {
                s_done = true;
                UE_LOGI("[ENTITY] done");
            }
            return;
        }
        if (!session.IsSlotWorldReady(1)) return;
        if (t < kFirstMs + static_cast<uint64_t>(s_round) * kEveryMs) return;
        for (void* o : s_made)
            if (R::IsLive(o)) E::DestroyActor(o);
        s_made.clear();
        void* const puppet = coop::puppet_drive::Puppet(1).GetActor();
        void* const baseCls = ue_wrap::asset_load::LoadObjectByPath(BasketArm() ? kBasketPath : kBoxPath);
        void* const topCls = ue_wrap::asset_load::LoadObjectByPath(BasketArm() ? kDiscPath : kBoxPath);
        ue_wrap::FVector at{};
        if (!puppet || !baseCls || !topCls || !E::TryGetActorLocation(puppet, at)) return;
        const ue_wrap::FVector f = E::GetActorForwardVector(puppet);
        const ue_wrap::FVector a{at.X + f.X * 120.f, at.Y + f.Y * 120.f, at.Z - 60.f};
        if (void* box = E::SpawnActor(baseCls, a)) s_made.push_back(box);
        for (int k = 0; k < (BasketArm() ? 3 : 1); ++k)
            if (void* top = E::SpawnActor(topCls, ue_wrap::FVector{a.X + (k - 1) * 8.f, a.Y, a.Z + 50.f + k * 15.f}))
                s_made.push_back(top);
        ++s_round;
        UE_LOGI("[STACK] host: round %d, %zu box(es) stacked before slot 1 (switch %d)", s_round, s_made.size(),
                coop::prop_rest_park::FlagSet() ? 1 : 0);
        return;
    }
    if (reg.LocalPeerId() != 1) return;
    static int s_step = 0, s_round = 0, s_pass = 0;
    static uint64_t s_at = 0;
    static std::unordered_set<void*> s_known;
    static void* s_a = nullptr;
    static void* s_b = nullptr;
    static ue_wrap::FVector s_a0{}, s_b0{};
    static std::unique_ptr<coop::director::AimedGrab> s_grab;
    if (s_round >= kRounds) return;
    const wchar_t* const baseCls = BasketArm() ? L"prop_container_pbasket_C" : L"prop_box_C";
    const wchar_t* const topCls = BasketArm() ? L"prop_floppyDisc_C" : L"prop_box_C";
    if (s_step == 0) {   // the drill's props there before this round's
        if (t < 30000u) return;
        s_known.clear();
        for (void* o : LiveOf(baseCls)) s_known.insert(o);
        for (void* o : LiveOf(topCls)) s_known.insert(o);
        s_step = 1;
        return;
    }
    if (s_step == 1) {   // this round's base and what rests on or in it, then 8 s for them to rest
        std::vector<void*> fresh;
        for (void* o : LiveOf(baseCls))
            if (!s_known.count(o)) fresh.push_back(o);
        if (BasketArm())
            for (void* o : LiveOf(topCls))
                if (!s_known.count(o)) fresh.push_back(o);
        if (fresh.size() < (BasketArm() ? 4u : 2u)) return;
        if (!s_at) { s_at = t; return; }
        if (t < s_at + 8000u) return;
        // A is the base (the basket, or the lower box); B the first thing on or in it.
        if (BasketArm()) {
            s_a = fresh[0];
            s_b = fresh[1];
        } else {
            ue_wrap::FVector p0{}, p1{};
            E::TryGetActorLocation(fresh[0], p0);
            E::TryGetActorLocation(fresh[1], p1);
            s_a = p0.Z <= p1.Z ? fresh[0] : fresh[1];
            s_b = s_a == fresh[0] ? fresh[1] : fresh[0];
        }
        E::TryGetActorLocation(s_a, s_a0);
        E::TryGetActorLocation(s_b, s_b0);
        void* const mesh = ue_wrap::prop::GetStaticMesh(s_a);
        UE_LOGI("[STACK] client round %d: A eid=%u at z %.1f (sim=%d, parked=%d), B eid=%u %.1f cm above", s_round + 1,
                coop::element::Registry::Get().EidForActor(s_a), s_a0.Z, mesh && E::IsComponentSimulatingPhysics(mesh) ? 1 : 0,
                coop::prop_rest_park::IsParked(s_a) ? 1 : 0, coop::element::Registry::Get().EidForActor(s_b), s_b0.Z - s_a0.Z);
        s_grab = std::make_unique<coop::director::AimedGrab>(me, s_a);
        s_step = 2;
        return;
    }
    if (s_step == 2) {   // the grab, as the use key takes it
        const coop::director::GrabState gs = s_grab->Tick();
        if (gs == coop::director::GrabState::Working) return;
        UE_LOGI("[STACK] client round %d: the grab %s%s%s", s_round + 1, gs == coop::director::GrabState::Grabbed ? "took A" : "FAILED: ",
                gs == coop::director::GrabState::Grabbed ? "" : s_grab->Why(), s_grab->NoAim() ? " (no aim)" : "");
        s_at = t;
        s_step = gs == coop::director::GrabState::Grabbed ? 3 : 4;
        return;
    }
    if (s_step == 3 && t >= s_at + 1500u) {   // held 1.5 s: where A and B went
        ue_wrap::FVector a{}, bb{};
        E::TryGetActorLocation(s_a, a);
        E::TryGetActorLocation(s_b, bb);
        const float rise = a.Z - s_a0.Z;
        const bool pass = Dist3(a, s_a0) >= 20.f;
        if (pass) ++s_pass;
        UE_LOGI("[STACK] client round %d %s: A rose %.1f cm and moved %.1f cm; B moved %.1f cm; in the hand %d", s_round + 1,
                pass ? "PASS" : "FAIL", rise, Dist3(a, s_a0), Dist3(bb, s_b0), coop::director::Grabbing(me) == s_a ? 1 : 0);
        coop::director::CallOnPlayer(me, L"dropGrabObject");
        s_step = 4;
        return;
    }
    if (s_step == 4) {   // the next round's pair
        s_grab.reset();
        ++s_round;
        s_at = 0;
        s_step = 0;
        if (s_round == kRounds)
            UE_LOGI("[STACK] client verdict %s -- %d of %d grabs lifted the lower box (switch %d)", s_pass == kRounds ? "PASS" : "FAIL",
                    s_pass, kRounds, coop::prop_rest_park::FlagSet() ? 1 : 0);
        // The host's end comes from its clock; nothing more here.
        return;
    }
}

// VOTVCOOP_ENTITY_PROBE=walkpush: a player walks into a row of boxes. VOTVCOOP_WALKPUSH_WHO=host walks the host's own player
// (the game's own push, the baseline; both peers set it), else slot 1. HOST, once slot 1 lives and t >= 60 s: a woodchipper
// 2.5 m before the walker and 80 cm up, so it falls and rests (taller than the 45 cm a character steps onto: a box is
// stepped over, never pushed). 10 s after (the host from its spawn, slot 1 from its first sight of it) each peer logs its
// pose (`pre`); the walker then walks 6 m straight on into it; 30 s after the spawn or the sight (a push row on a 200 ms link
// ends about 10 s after the walk) each peer logs it again (`post`), and the host is done 5 s later. Offline: how far it moved on each peer, and how far apart the copies rest.
// VOTVCOOP_WALKPUSH_HOSTGRAB=1 (slot 1 walks): the host stands beside the push's path; once its copy follows the client's
// push it grabs it as the use key does, holds it 1 s and drops it; after the post pose it grabs it again at rest (the
// control: the woodchipper can be taken). Red: VOTVCOOP_HOST_LOOK_YIELD=1.
bool WalkPushMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "walkpush";
    return v;
}

namespace {

bool WalkPushHostGrab() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_WALKPUSH_HOSTGRAB") == "1";
    return v;
}

// The host's grab of the pushed woodchipper: started, ticked, held 1 s, dropped; its verdict logged once.
struct HostGrabTry {
    std::unique_ptr<coop::director::AimedGrab> grab;
    uint64_t heldAt = 0;
    bool done = false;
    bool parkedAtStart = false;
};

// True once the try is over.
bool TickHostGrab(HostGrabTry& g, void* me, void* prop, const char* when, uint64_t t) {
    if (g.done) return true;
    if (!g.grab) {
        g.parkedAtStart = coop::prop_drive_stream::IsParked(prop);
        g.grab = std::make_unique<coop::director::AimedGrab>(me, prop);
    }
    if (!g.heldAt) {
        const coop::director::GrabState gs = g.grab->Tick();
        if (gs == coop::director::GrabState::Working) return false;
        const bool took = gs == coop::director::GrabState::Grabbed;
        UE_LOGI("[WPUSH] host grab %s: %s%s%s (following the client's push at the start %d, still %d; chain pre %d use %d "
                "post %d, aim poses %d)", when, took ? "TOOK it" : "FAILED: ", took ? "" : g.grab->Why(),
                g.grab->NoAim() ? " (no aim)" : "", g.parkedAtStart ? 1 : 0, coop::prop_drive_stream::IsParked(prop) ? 1 : 0,
                g.grab->ChainPre() ? 1 : 0, g.grab->ChainUse() ? 1 : 0, g.grab->ChainPost() ? 1 : 0, g.grab->AimPoses());
        if (!took) {
            g.done = true;
            return true;
        }
        g.heldAt = t;
        return false;
    }
    if (t < g.heldAt + 1000u) return false;
    UE_LOGI("[WPUSH] host grab %s: still in the hand after 1 s %d", when, coop::director::Grabbing(me) == prop ? 1 : 0);
    coop::director::CallOnPlayer(me, L"dropGrabObject");
    g.done = true;
    return true;
}

bool WalkPushByHost() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_WALKPUSH_WHO") == "host";
    return v;
}

void LogRow(const char* who, const char* when, const std::vector<void*>& boxes) {
    for (void* o : boxes) {
        ue_wrap::FVector at{};
        ue_wrap::FRotator rot{};
        if (!R::IsLive(o) || !E::TryGetActorLocation(o, at) || !E::TryGetActorRotation(o, rot)) continue;
        void* const mesh = ue_wrap::prop::GetStaticMesh(o);
        UE_LOGI("[WPUSH] %s %s eid=%u at %.2f %.2f %.2f rot %.2f %.2f %.2f sim=%d", who, when,
                coop::element::Registry::Get().EidForActor(o), at.X, at.Y, at.Z, rot.Pitch, rot.Yaw, rot.Roll,
                mesh && E::IsComponentSimulatingPhysics(mesh) ? 1 : 0);
    }
}

std::shared_ptr<coop::director::BackgroundWalk> WalkOn(void* walker) {
    ue_wrap::FVector at{};
    if (!E::TryGetActorLocation(walker, at)) return nullptr;
    const ue_wrap::FVector f = E::GetActorForwardVector(walker);
    return coop::director::StartBackgroundWalk(ue_wrap::FVector{at.X + f.X * 600.f, at.Y + f.Y * 600.f, at.Z}, 40.f, 30,
                                               /*carry=*/false, nullptr, /*straight=*/true);
}

}  // namespace

void WalkPushStep(coop::net::Session& session, bool host, uint64_t t) {
    auto& reg = coop::players::Registry::Get();
    void* const me = reg.Local();
    if (!me) return;
    const char* const who = host ? "host" : "client";
    static int s_step = 0;
    static uint64_t s_at = 0;
    static std::vector<void*> s_boxes;
    static std::unordered_set<void*> s_known;
    static std::shared_ptr<coop::director::BackgroundWalk> s_walk;
    static ue_wrap::FVector s_dir{};
    static bool s_placed = false;
    static uint64_t s_parkedAt = 0;
    static HostGrabTry s_midPush, s_atRest;
    const bool iWalk = host == WalkPushByHost();
    const bool hostGrab = host && WalkPushHostGrab() && !WalkPushByHost() && !s_boxes.empty();
    if (host) {
        if (s_step == 0) {
            if (t < 60000u || !session.IsSlotWorldReady(1)) return;
            void* const walker = WalkPushByHost() ? me : coop::puppet_drive::Puppet(1).GetActor();
            void* const cls = ue_wrap::asset_load::LoadObjectByPath(kChipperPath);
            ue_wrap::FVector at{};
            if (!walker || !cls || !E::TryGetActorLocation(walker, at)) return;
            const ue_wrap::FVector f = E::GetActorForwardVector(walker);
            s_dir = f;
            if (void* chipper = E::SpawnActor(cls, ue_wrap::FVector{at.X + f.X * 250.f, at.Y + f.Y * 250.f, at.Z + 80.f}))
                s_boxes.push_back(chipper);
            s_at = t;
            s_step = 1;
            UE_LOGI("[WPUSH] host: %zu woodchipper(s) before the %s's player (switch %d)", s_boxes.size(),
                    WalkPushByHost() ? "host" : "client", coop::prop_rest_park::FlagSet() ? 1 : 0);
            return;
        }
    } else {
        if (reg.LocalPeerId() != 1) return;
        if (s_step == 0) {
            if (t < 30000u) return;
            for (void* o : LiveOf(L"woodchipper_C")) s_known.insert(o);
            s_step = 5;
            return;
        }
        if (s_step == 5) {
            std::vector<void*> fresh;
            for (void* o : LiveOf(L"woodchipper_C"))
                if (!s_known.count(o)) fresh.push_back(o);
            if (fresh.empty()) return;
            s_boxes = fresh;
            s_at = t;
            s_step = 1;
            UE_LOGI("[WPUSH] client: %zu new woodchipper(s) here", s_boxes.size());
            return;
        }
    }
    if (hostGrab && s_step == 1 && !s_placed && t >= s_at + 7000u) {
        // Beside the path, 1.5 m on and 1.8 m to the side, facing it: the push brings the woodchipper within reach.
        s_placed = true;
        ue_wrap::FVector c{};
        if (E::TryGetActorLocation(s_boxes[0], c)) {
            const ue_wrap::FVector side{-s_dir.Y, s_dir.X, 0.f};
            const ue_wrap::FVector stand{c.X + s_dir.X * 150.f + side.X * 180.f, c.Y + s_dir.Y * 150.f + side.Y * 180.f,
                                         c.Z + 60.f};
            const float yaw = std::atan2(-side.Y, -side.X) * 57.29578f;
            UE_LOGI("[WPUSH] host: stands beside the path (%s)", E::TeleportTo(me, stand, {0.f, yaw, 0.f}) ? "moved" : "MOVE REFUSED");
        }
    }
    if (hostGrab && s_step == 2 && !s_midPush.done) {
        void* const chipper = s_boxes[0];
        if (!s_parkedAt && coop::prop_drive_stream::IsParked(chipper)) {
            s_parkedAt = t;
            UE_LOGI("[WPUSH] host: its copy follows the client's push (%llu ms into the walk)",
                    static_cast<unsigned long long>(t - s_at - 10000u));
        }
        if (s_parkedAt && t >= s_parkedAt + 500u) TickHostGrab(s_midPush, me, chipper, "mid-push", t);
        else if (!s_parkedAt && t >= s_at + 22000u) {
            s_midPush.done = true;
            UE_LOGI("[WPUSH] host grab mid-push: VOID -- its copy never followed a push from the client");
        }
    }
    if (hostGrab && s_step == 3 && !s_atRest.done) TickHostGrab(s_atRest, me, s_boxes[0], "at rest", t);
    if (s_step == 1 && t >= s_at + 10000u) {
        s_step = 2;
        LogRow(who, "pre", s_boxes);
        if (iWalk) {
            s_walk = WalkOn(me);
            UE_LOGI("[WPUSH] %s: walks 6 m on into it (walk %s)", who, s_walk ? "started" : "REFUSED");
        }
    } else if (s_step == 2 && t >= s_at + 30000u) {
        s_step = 3;
        if (s_walk) coop::director::CancelBackgroundWalk(*s_walk);
        LogRow(who, "post", s_boxes);
    } else if (s_step == 3 && host && t >= s_at + 35000u && (!hostGrab || s_atRest.done || t >= s_at + 50000u)) {
        s_step = 4;
        UE_LOGI("[ENTITY] done");
    }
}

void PileFallStep(coop::net::Session& session, bool host, uint64_t t) {
    namespace sg = ue_wrap::script_gate;
    auto& reg = coop::players::Registry::Get();
    if (!reg.Local()) return;
    if (!host && reg.LocalPeerId() != 1) return;
    const char* const who = host ? "host" : "client";
    static bool s_watched = false;
    if (!s_watched) {
        s_watched = true;
        UE_LOGI("[PILE] %s: the hitcpp watch %s (switch %d)", who,
                sg::WatchName(kRowHitCpp, kTagHit, &HitPre, nullptr) ? "taken" : "REFUSED",
                coop::prop_rest_park::FlagSet() ? 1 : 0);
    }
    sg::ResolvePendingNames();
    static int s_step = 0;
    static uint64_t s_from = 0, s_next = 0;
    static bool s_blasted = false;
    const uint64_t now = ::GetTickCount64();
    if (host && HostAwayCm() > 0.f && t >= 45000u && s_step < 4 && session.IsSlotWorldReady(1)) HoldHostAway();
    if (s_step == 0) {
        if (t < 30000u) return;
        for (void* o : LiveBoxes()) g_known.insert(o);
        s_step = 1;
        UE_LOGI("[PILE] %s: %zu box(es) here before the drop", who, g_known.size());
        return;
    }
    if (s_step == 1) {
        if (host) {
            if (t < 60000u || !session.IsSlotWorldReady(1)) return;
            if (!DropPile()) return;
            UE_LOGI("[PILE] host: %zu boxes dropped before slot 1", g_tracked.size());
        } else {
            for (void* o : LiveBoxes())
                if (!g_known.count(o) && std::find(g_tracked.begin(), g_tracked.end(), o) == g_tracked.end()) Track(o);
            if (g_tracked.size() < static_cast<size_t>(Layers() * 4)) return;
            UE_LOGI("[PILE] client: %zu new boxes here", g_tracked.size());
        }
        s_step = 2;
        s_from = s_next = now;
        g_hits = g_hitsLoud = 0;
        g_soundsAtDrop = coop::sound_relay::GetCounts();
    }
    if (s_step == 2) {
        // Every frame for the first kEveryFrameMs (the fall, where a frame's step shows a stutter), then every 100 ms; with a
        // blast, every frame around it too.
        const uint64_t blast = BlastMs();
        if (host && blast && !s_blasted && now >= s_from + blast) {
            s_blasted = true;
            Blast();
        }
        const bool around = blast && now + 500u >= s_from + blast && now < s_from + blast + 2000u;
        if (now < s_from + kEveryFrameMs || around || now >= s_next) {
            if (now >= s_next) s_next += kSampleEveryMs;
            Sample(who);
        }
        if (now < s_from + (blast ? blast + 10000u : kSampleForMs)) return;
        s_step = 3;
        UE_LOGI("[PILE] %s hits: %u impact event(s) on the dropped boxes, %u over the sound's impulse (%u on anything)", who,
                g_hits, g_hitsLoud, g_hitsAll);
        const coop::sound_relay::Counts c = coop::sound_relay::GetCounts();
        UE_LOGI("[PILE] %s sounds: %u relayed sound(s) played here by the game, %u sent, %u played from another peer; "
                "impacts of its own copies %u, the host's skipped as its own %u, in a burst %u, with the park off %u, "
                "range tests passed for a client only %u", who,
                c.playedHere - g_soundsAtDrop.playedHere, c.sent - g_soundsAtDrop.sent, c.played - g_soundsAtDrop.played,
                c.ownImpacts - g_soundsAtDrop.ownImpacts, c.impactsSkippedOwn - g_soundsAtDrop.impactsSkippedOwn,
                c.impactsSkippedBurst - g_soundsAtDrop.impactsSkippedBurst, c.impactsSkippedOff - g_soundsAtDrop.impactsSkippedOff,
                c.impactTestsForClient - g_soundsAtDrop.impactTestsForClient);
    }
    // The client's last sample and its count land a little after the host's: the host is done 5 s later.
    if (s_step == 3 && host && now >= s_from + (BlastMs() ? BlastMs() + 10000u : kSampleForMs) + 5000u) {
        s_step = 4;
        UE_LOGI("[ENTITY] done");
    }
}

}  // namespace coop::dev::entity_probe::detail
