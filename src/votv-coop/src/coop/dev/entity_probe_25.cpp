// src/coop/dev/entity_probe_25.cpp -- part 25 of entity_probe (see coop/dev/entity_probe.h); its arms are told where each is
// defined. TEST-ONLY.

#include "entity_probe_detail.h"   // co-located private header

#include "coop/dev/drill_chat.h"
#include "coop/player/puppet_drive.h"
#include "coop/props/prop_rest_park.h"
#include "ue_wrap/core/asset_load.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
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
bool PileFallMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "pilefall";
    return v;
}

namespace {

constexpr const wchar_t* kBoxPath = L"/Game/objects/prop_box.prop_box_C";
UE_FACT_FN(kRowHitCpp, "entity_probe", L"comp_physicsImpact_C", L"hitcpp", Declared);
constexpr int kTagHit = 0x50464831;   // 'PFH1'
constexpr int kBoxes = 20;
constexpr uint64_t kSampleEveryMs = 100;
constexpr uint64_t kSampleForMs = 12000;
constexpr uint64_t kEveryFrameMs = 1500;

std::unordered_set<void*> g_known;     // boxes this peer had before the drop
std::vector<void*> g_tracked;          // the dropped boxes
std::unordered_set<void*> g_impacts;   // their physicsImpact components
uint32_t g_hits = 0, g_hitsLoud = 0, g_hitsAll = 0;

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

// Twenty boxes in five layers of four, 1.5 m to 4 m up, 2.5 m before slot 1's puppet; each tracked. False when the puppet
// or the box class is not there yet.
bool DropPile() {
    void* const puppet = coop::puppet_drive::Puppet(1).GetActor();
    void* const cls = ue_wrap::asset_load::LoadObjectByPath(kBoxPath);
    ue_wrap::FVector at{};
    if (!puppet || !cls || !E::TryGetActorLocation(puppet, at)) return false;
    const ue_wrap::FVector f = E::GetActorForwardVector(puppet);
    const ue_wrap::FVector side{-f.Y, f.X, 0.f};
    const ue_wrap::FVector c{at.X + f.X * 250.f, at.Y + f.Y * 250.f, at.Z};
    for (int layer = 0; layer < 5; ++layer)
        for (int k = 0; k < 4; ++k) {
            // Each layer turned a little and pushed off the one below, so the pile topples.
            const float fo = (k / 2 - 0.5f) * 45.f + layer * 9.f, so = (k % 2 - 0.5f) * 45.f - layer * 6.f;
            const ue_wrap::FVector p{c.X + f.X * fo + side.X * so, c.Y + f.Y * fo + side.Y * so, c.Z + 150.f + layer * 60.f};
            if (void* box = E::SpawnActor(cls, p)) Track(box);
        }
    return true;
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
    const uint64_t now = ::GetTickCount64();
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
            if (g_tracked.size() < kBoxes) return;
            UE_LOGI("[PILE] client: %zu new boxes here", g_tracked.size());
        }
        s_step = 2;
        s_from = s_next = now;
        g_hits = g_hitsLoud = 0;
    }
    if (s_step == 2) {
        // Every frame for the first kEveryFrameMs (the fall, where a frame's step shows a stutter), then every 100 ms.
        if (now < s_from + kEveryFrameMs || now >= s_next) {
            if (now >= s_next) s_next += kSampleEveryMs;
            Sample(who);
        }
        if (now < s_from + kSampleForMs) return;
        s_step = 3;
        UE_LOGI("[PILE] %s hits: %u impact event(s) on the dropped boxes, %u over the sound's impulse (%u on anything)", who,
                g_hits, g_hitsLoud, g_hitsAll);
    }
    // The client's last sample and its count land a little after the host's: the host is done 5 s later.
    if (s_step == 3 && host && now >= s_from + kSampleForMs + 5000u) {
        s_step = 4;
        UE_LOGI("[ENTITY] done");
    }
}

}  // namespace coop::dev::entity_probe::detail
