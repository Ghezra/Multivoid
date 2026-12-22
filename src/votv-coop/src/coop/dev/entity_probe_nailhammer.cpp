// src/coop/dev/entity_probe_nailhammer.cpp -- part of entity_probe (see coop/dev/entity_probe.h): the nailhammer arm. TEST-ONLY.

#include "entity_probe_detail.h"   // co-located private header

#include "coop/dev/drill_chat.h"
#include "coop/dev/drill_hand.h"
#include "coop/player/puppet_drive.h"
#include "ue_wrap/actors/nail.h"
#include "ue_wrap/core/asset_load.h"
#include "ue_wrap/core/trace.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace coop::dev::entity_probe::detail {
namespace DC = coop::dev::drill_chat;

// VOTVCOOP_ENTITY_PROBE=nailhammer: a hammer's nails, a client's and the host's (a report: a client's nail popped off and
// doubled). HOST at t >= 40 s: four boxes in a row 2 m before slot 1. Each peer, a hammer in its hand, runs the swing past
// its tryGetNail (Swing: the Visibility trace, nail_C at the hit plus its normal at the look's rotation, nailNail(false)) into
// the near foot of its box (slot 1 box 1, the host box 2) and into bare floor beside it; then slot 1 grabs boxes 1, 2 and 3
// and walks 2 m off with each, and the host does so with 1, 2 and 4; each step's end goes as a [NAILH] chat word, the last with
// slot 1's moves, new loose nails, floor nails and nails at boxes 1 and 2. `rig: VERDICT nailhammer` PASS when on both peers no
// loose nail was dropped, both floor nails stand, boxes 1 and 2 hold a nail and moved under 10 cm, and boxes 3 and 4 moved over
// 20 cm (the acts reached them). A client's copy holds no end actors, so there a box's nails are those within 60 cm of it.
// Red: nail_ask_old on every peer.
bool NailHammerMode() {
    return ArmIs("nailhammer");
}

namespace {

constexpr const wchar_t* kBoxPath = L"/Game/objects/prop_box.prop_box_C";
constexpr int kBoxes = 4;

float Dist(const ue_wrap::FVector& a, const ue_wrap::FVector& b) {
    return std::sqrt((a.X - b.X) * (a.X - b.X) + (a.Y - b.Y) * (a.Y - b.Y) + (a.Z - b.Z) * (a.Z - b.Z));
}

std::vector<void*> g_boxes;
ue_wrap::FVector g_at[kBoxes]{};

bool FindBoxes(const ue_wrap::FVector& around, const ue_wrap::FVector& side) {
    std::vector<std::pair<float, void*>> cand;
    for (void* o : R::FindObjectsByClass(L"prop_box_C")) {
        ue_wrap::FVector q{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
        const float dx = q.X - around.X, dy = q.Y - around.Y;
        if (dx * dx + dy * dy < 400.f * 400.f) cand.push_back({dx * side.X + dy * side.Y, o});
    }
    if (cand.size() < static_cast<size_t>(kBoxes)) return false;
    std::sort(cand.begin(), cand.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    g_boxes.clear();
    for (int k = 0; k < kBoxes; ++k) g_boxes.push_back(cand[static_cast<size_t>(k)].second);
    return true;
}

void Snap() {
    for (int k = 0; k < kBoxes; ++k) E::TryGetActorLocation(g_boxes[static_cast<size_t>(k)], g_at[k]);
}

float Moved(int k) {
    ue_wrap::FVector p{};
    void* const b = g_boxes[static_cast<size_t>(k)];
    return R::IsLive(b) && E::TryGetActorLocation(b, p) ? Dist(p, g_at[k]) : -1.f;
}

// Loose nails (prop_nail_C, the drop a nail_C's destroy spawns) in the world.
int Drops() {
    int n = 0;
    for (void* o : R::FindObjectsByClass(L"prop_nail_C"))
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) ++n;
    return n;
}

// Nails with `box` as an end and another end; and nails near the row with no box end (in the floor).
int PinsOn(void* box) {
    struct Q { void* box; int n; } q{box, 0};
    ue_wrap::nail::ForEachLiveNail(
        [](void* ctx, void* nail) {
            auto* k = static_cast<Q*>(ctx);
            void* x = nullptr;
            void* y = nullptr;
            if (ue_wrap::nail::EndActors(nail, x, y) && (x == k->box || y == k->box) && (x == k->box ? y : x)) ++k->n;
        },
        &q);
    return q.n;
}
int NailsNear(void* box) {
    struct Q { ue_wrap::FVector at; int n; } q{{}, 0};
    if (!E::TryGetActorLocation(box, q.at)) return 0;
    ue_wrap::nail::ForEachLiveNail(
        [](void* ctx, void* nail) {
            auto* k = static_cast<Q*>(ctx);
            ue_wrap::FVector p{};
            if (E::TryGetActorLocation(nail, p) && Dist(p, k->at) < 60.f) ++k->n;
        },
        &q);
    return q.n;
}
int FloorNails() {
    struct Q { int n; ue_wrap::FVector mid; } q{0, g_at[1]};
    ue_wrap::nail::ForEachLiveNail(
        [](void* ctx, void* nail) {
            auto* k = static_cast<Q*>(ctx);
            void* x = nullptr;
            void* y = nullptr;
            ue_wrap::FVector p{};
            if (!ue_wrap::nail::EndActors(nail, x, y) || !E::TryGetActorLocation(nail, p) || Dist(p, k->mid) > 400.f) return;
            for (void* b : g_boxes)
                if (x == b || y == b) return;
            UE_LOGI("[NAILH] a floor nail, its ends %ls / %ls", x ? R::ToString(R::NameOf(x)).c_str() : L"none",
                    y ? R::ToString(R::NameOf(y)).c_str() : L"none");
            ++k->n;
        },
        &q);
    return q.n;
}

// The hammer's swing past its tryGetNail (mainPlayer_C's ubergraph): the Visibility trace from `from` past `to`, the nail
// class at the hit's location plus its normal at the look's rotation, finished, then nailNail(false).
bool Swing(void* me, const ue_wrap::FVector& from, const ue_wrap::FVector& to) {
    const float dx = to.X - from.X, dy = to.Y - from.Y, dz = to.Z - from.Z, l = std::sqrt(dx * dx + dy * dy + dz * dz);
    const CR::Resolved nr = CR::ResolveClass(L"nail_C", CR::AnyFamily(), CR::Load::Immediate);
    if (l < 1.f || nr.state != CR::ClassState::Found) return false;
    const ue_wrap::FVector end{from.X + dx / l * (l + 20.f), from.Y + dy / l * (l + 20.f), from.Z + dz / l * (l + 20.f)};
    ue_wrap::trace::Hit h;
    if (!ue_wrap::trace::LineHitChannel(me, from, end, 0, nullptr, 0, &h) || !h.blocked) return false;
    constexpr float kDeg = 57.2957795f;
    const ue_wrap::FRotator rot{std::atan2(dz, std::sqrt(dx * dx + dy * dy)) * kDeg, std::atan2(dy, dx) * kDeg, 0.f};
    const ue_wrap::FVector at{h.point.X + h.normal.X, h.point.Y + h.normal.Y, h.point.Z + h.normal.Z};
    void* const nail = E::BeginDeferredSpawn(nr.cls, at, rot);
    if (!nail || !E::FinishDeferredSpawn(nail, at, rot)) return false;
    void* const fn = R::FindDispatchFunctionCached(R::ClassOf(nail), L"nailNail");
    ue_wrap::ParamFrame f(fn);
    if (!fn || !f.valid()) return false;
    f.Set<bool>(L"a", false);
    const bool ran = ue_wrap::Call(nail, f);
    UE_LOGI("[NAILH] a swing hit %ls; nailNail ran=%d", h.actor ? R::ToString(R::NameOf(h.actor)).c_str() : L"?", ran ? 1 : 0);
    return ran;
}

// One peer's two swings at box `k`, from the side toward `toward`: its near foot, then bare floor 60 cm out from it.
void SwingsAt(void* me, int k, const ue_wrap::FVector& toward) {
    ue_wrap::FVector o{}, ext{};
    void* const box = g_boxes[static_cast<size_t>(k)];
    if (!E::GetActorBounds(box, true, o, ext)) return;
    const float dx = toward.X - o.X, dy = toward.Y - o.Y, l = std::sqrt(dx * dx + dy * dy);
    if (l < 1.f) return;
    const float ux = dx / l, uy = dy / l, r = ((ext.X < ext.Y ? ext.X : ext.Y) - 2.f), floorZ = o.Z - ext.Z;
    const ue_wrap::FVector foot{o.X + ux * r, o.Y + uy * r, floorZ + 4.f};
    const bool a = Swing(me, ue_wrap::FVector{foot.X + ux * 40.f, foot.Y + uy * 40.f, foot.Z + 40.f}, foot);
    const ue_wrap::FVector bare{o.X + ux * (r + 60.f), o.Y + uy * (r + 60.f), floorZ};
    const bool b = Swing(me, ue_wrap::FVector{bare.X + ux * 30.f, bare.Y + uy * 30.f, bare.Z + 50.f}, bare);
    UE_LOGI("[NAILH] swings at box %d: foot %d, bare floor %d", k + 1, a ? 1 : 0, b ? 1 : 0);
}

void TakeHammer() {
    const std::wstring row = RowOfClass(L"prop_hammer_C");
    UE_LOGI("[NAILH] a hammer into the hand (%d)",
            !row.empty() && coop::dev::drill_hand::TakeIntoHandNow(row.c_str(), L"prop_hammer_C") ? 1 : 0);
}

// The move of each box in `order`: walk beside it, grab it, walk 2 m off with it, let go. Tick until it answers true.
struct Mover {
    std::vector<int> order;
    size_t i = 0;
    int step = 0;
    uint64_t at = 0;
    std::unique_ptr<coop::director::AimedGrab> grab;
    std::shared_ptr<coop::director::BackgroundWalk> walk;
    bool Tick(void* me, uint64_t t, const char* who) {
        if (i >= order.size()) return true;
        void* const box = g_boxes[static_cast<size_t>(order[i])];
        ue_wrap::FVector mine{}, o{}, ext{};
        if (!E::TryGetActorLocation(me, mine) || !E::GetActorBounds(box, true, o, ext)) return false;
        const float dx = mine.X - o.X, dy = mine.Y - o.Y, l = std::sqrt(dx * dx + dy * dy);
        const float ux = l > 1.f ? dx / l : 1.f, uy = l > 1.f ? dy / l : 0.f;
        if (step == 0) {
            walk = coop::director::StartBackgroundWalk(ue_wrap::FVector{o.X + ux * 90.f, o.Y + uy * 90.f, mine.Z}, 25.f, 25, false, box);
            at = t;
            step = 1;
        } else if (step == 1) {
            if (walk && walk->state.load() == 0 && t < at + 30000u) return false;
            walk.reset();
            grab = std::make_unique<coop::director::AimedGrab>(me, box);
            at = t;
            step = 2;
        } else if (step == 2) {
            const coop::director::GrabState gs = grab->Tick();
            if (gs == coop::director::GrabState::Working && t < at + 15000u) return false;
            const bool took = gs == coop::director::GrabState::Grabbed;
            UE_LOGI("[NAILH] %s: grab of box %d %s", who, order[i] + 1, took ? "took it" : "did not take it");
            grab.reset();
            if (took)
                walk = coop::director::StartBackgroundWalk(ue_wrap::FVector{mine.X + ux * 200.f, mine.Y + uy * 200.f, mine.Z}, 30.f, 15,
                                                           /*carry=*/true, box, /*straight=*/true, /*fromHere=*/true);
            at = t;
            step = 3;
        } else if (step == 3) {
            if (walk && walk->state.load() == 0 && t < at + 15000u) return false;
            walk.reset();
            coop::director::CallOnPlayer(me, L"dropGrabObject");
            UE_LOGI("[NAILH] %s: box %d let go, %.1f cm from its snap here", who, order[i] + 1, Moved(order[i]));
            ++i;
            step = 0;
        }
        return i >= order.size();
    }
};

void HostStep(coop::net::Session& session, void* me, uint64_t t) {
    static int s_step = 0;
    static uint64_t s_at = 0;
    static int s_drops0 = 0;
    static ue_wrap::FVector s_side{};
    static Mover s_move;
    void* const puppet = coop::puppet_drive::Puppet(1).GetActor();
    ue_wrap::FVector pat{};
    if (s_step == 0) {
        if (t < 40000u || !session.IsSlotWorldReady(1)) return;
        void* const cls = ue_wrap::asset_load::LoadObjectByPath(kBoxPath);
        if (!puppet || !cls || !E::TryGetActorLocation(puppet, pat)) return;
        const ue_wrap::FVector f = E::GetActorForwardVector(puppet);
        s_side = ue_wrap::FVector{-f.Y, f.X, 0.f};
        for (int k = 0; k < kBoxes; ++k) {
            const float so = (static_cast<float>(k) - 1.5f) * 90.f;
            E::SpawnActor(cls, ue_wrap::FVector{pat.X + f.X * 200.f + s_side.X * so, pat.Y + f.Y * 200.f + s_side.Y * so, pat.Z});
        }
        s_drops0 = Drops();
        UE_LOGI("[NAILH] host: four boxes before slot 1; %d loose nails", s_drops0);
        TakeHammer();
        s_step = 1;
    } else if (s_step == 1) {
        if (!DC::SeenHas("[NAILH] c nailed") || !puppet || !E::TryGetActorLocation(puppet, pat) || !FindBoxes(pat, s_side)) return;
        SwingsAt(me, 1, pat);
        s_at = t;
        s_step = 2;
    } else if (s_step == 2 && t >= s_at + 5000u) {
        Snap();
        DC::Say("[NAILH] h nailed");
        s_step = 3;
    } else if (s_step == 3 && DC::SeenHas("[NAILH] c moved")) {
        s_move.order = {0, 1, 3};
        s_step = 4;
    } else if (s_step == 4 && s_move.Tick(me, t, "host")) {
        s_at = t;
        s_step = 5;
    } else if (s_step == 5 && t >= s_at + 5000u) {
        DC::Say("[NAILH] h moved");
        s_step = 6;
    }
    std::string rest;
    if (s_step != 6 || !DC::SeenRestOf("[NAILH] c final ", &rest)) return;
    s_step = 7;
    float c[kBoxes] = {-1.f, -1.f, -1.f, -1.f};
    int cd = -1, cf = -1, cp1 = -1, cp2 = -1;
    std::sscanf(rest.c_str(), "%f %f %f %f %d %d %d %d", &c[0], &c[1], &c[2], &c[3], &cd, &cf, &cp1, &cp2);
    float h[kBoxes];
    for (int k = 0; k < kBoxes; ++k) h[k] = Moved(k);
    const int hd = Drops() - s_drops0, hf = FloorNails(), hp1 = PinsOn(g_boxes[0]), hp2 = PinsOn(g_boxes[1]);
    UE_LOGI("[NAILH] host: moved %.1f %.1f %.1f %.1f cm, new loose nails %d, floor nails %d, pins %d %d", h[0], h[1], h[2], h[3],
            hd, hf, hp1, hp2);
    UE_LOGI("[NAILH] slot 1: moved %.1f %.1f %.1f %.1f cm, new loose nails %d, floor nails %d, pins %d %d", c[0], c[1], c[2], c[3],
            cd, cf, cp1, cp2);
    const auto still = [](float d) { return d >= 0.f && d < 10.f; };
    const bool noDrops = hd == 0 && cd == 0, floors = hf >= 2 && cf >= 2;
    const bool pinned = hp1 > 0 && hp2 > 0 && cp1 > 0 && cp2 > 0;
    const bool held = still(h[0]) && still(h[1]) && still(c[0]) && still(c[1]);
    const bool reached = h[2] > 20.f && c[2] > 20.f && h[3] > 20.f && c[3] > 20.f;
    const bool pass = noDrops && floors && pinned && held && reached;
    UE_LOGI("rig: VERDICT nailhammer %s -- loose nails %s, floor nails %s, boxes %s and %s; the loose boxes %s",
            pass ? "PASS" : reached ? "FAIL" : "INVALID", noDrops ? "none" : "DROPPED", floors ? "stand" : "MISSING",
            pinned ? "nailed" : "NOT nailed", held ? "held" : "MOVED", reached ? "moved" : "did not move (the acts never reached)");
    ArmDone();
}

void ClientStep(void* me, uint64_t t) {
    static int s_step = 0;
    static uint64_t s_at = 0;
    static int s_drops0 = 0;
    static Mover s_move;
    ue_wrap::FVector mine{};
    if (!E::TryGetActorLocation(me, mine)) return;
    if (s_step == 0) {
        if (t < 40000u) return;
        const ue_wrap::FVector f = E::GetActorForwardVector(me);
        if (!FindBoxes(mine, ue_wrap::FVector{-f.Y, f.X, 0.f})) return;
        s_drops0 = Drops();
        UE_LOGI("[NAILH] client: four boxes near; %d loose nails", s_drops0);
        TakeHammer();
        s_at = t;
        s_step = 1;
    } else if (s_step == 1 && t >= s_at + 8000u) {
        SwingsAt(me, 0, mine);
        s_at = t;
        s_step = 2;
    } else if (s_step == 2 && t >= s_at + 5000u) {
        DC::Say("[NAILH] c nailed");
        s_step = 3;
    } else if (s_step == 3 && DC::SeenHas("[NAILH] h nailed")) {
        Snap();
        s_move.order = {0, 1, 2};
        s_step = 4;
    } else if (s_step == 4 && s_move.Tick(me, t, "client")) {
        s_at = t;
        s_step = 5;
    } else if (s_step == 5 && t >= s_at + 5000u) {
        DC::Say("[NAILH] c moved");
        s_step = 6;
    } else if (s_step == 6 && DC::SeenHas("[NAILH] h moved")) {
        s_at = t;
        s_step = 7;
    } else if (s_step == 7 && t >= s_at + 3000u) {
        char line[160];
        std::snprintf(line, sizeof line, "[NAILH] c final %.1f %.1f %.1f %.1f %d %d %d %d", Moved(0), Moved(1), Moved(2), Moved(3),
                      Drops() - s_drops0, FloorNails(), NailsNear(g_boxes[0]), NailsNear(g_boxes[1]));
        UE_LOGI("%s", line);
        DC::Say(line);
        s_step = 8;
    }
}

}  // namespace

void NailHammerStep(coop::net::Session& session, bool host, uint64_t t) {
    auto& reg = coop::players::Registry::Get();
    void* const me = reg.Local();
    if (!me) return;
    if (host) HostStep(session, me, t);
    else if (reg.LocalPeerId() == 1) ClientStep(me, t);
}

}  // namespace coop::dev::entity_probe::detail
