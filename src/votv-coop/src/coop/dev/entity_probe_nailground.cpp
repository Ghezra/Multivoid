// src/coop/dev/entity_probe_nailground.cpp -- part of entity_probe (see coop/dev/entity_probe.h): the nailground arm. TEST-ONLY.

#include "entity_probe_detail.h"   // co-located private header

#include "coop/dev/drill_chat.h"
#include "coop/dev/drill_hand.h"
#include "coop/player/hand_item.h"
#include "coop/player/puppet_drive.h"
#include "coop/props/remote_prop.h"
#include "ue_wrap/actors/nail.h"
#include "ue_wrap/core/asset_load.h"

#include <algorithm>
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace coop::dev::entity_probe::detail {
namespace DC = coop::dev::drill_chat;

// VOTVCOOP_ENTITY_PROBE=nailground: a prop a client nails to the ground stays there (a player's report: clients cannot).
// HOST, once slot 1 lives and t >= 40 s: three boxes in a row 2 m before slot 1's puppet. Slot 1, a nailgun in its hand,
// once it sees them and 8 s more: the nailgun's projectile into the foot of boxes 1 and 2, low on the near side from 40 cm
// off and 40 cm up (Shoot: the shot past its tryGetNail, the rig's player has no nails), box 3 left loose; a [NAILG] snap word
// 5 s on, when each peer notes every box's place; then for each box slot 1 walks beside it, grabs it, walks 2 m off with it
// and lets go, and 5 s on a [NAILG] word with the three moves. HOST: each nail on a box and its other end, each box's move,
// and `rig: VERDICT nailground`: PASS when boxes 1 and 2 each hold a nail to the ground and moved under 5 cm on both
// peers, and box 3 (the control, no nail) moved over 20 cm on both, so the acts reached it.
bool NailGroundMode() {
    return ArmIs("nailground");
}

namespace {

constexpr const wchar_t* kBoxPath = L"/Game/objects/prop_box.prop_box_C";

// The nails here with `box` as an end whose other end is not none (a nail stuck in the box alone pins nothing).
int PinsOn(void* box) {
    struct Q { void* box; int n; } q{box, 0};
    ue_wrap::nail::ForEachLiveNail(
        [](void* ctx, void* nail) {
            auto* k = static_cast<Q*>(ctx);
            void* x = nullptr;
            void* y = nullptr;
            if (!ue_wrap::nail::EndActors(nail, x, y) || (x != k->box && y != k->box)) return;
            void* const other = x == k->box ? y : x;
            UE_LOGI("[NAILG] a nail on box %p, its other end %ls", k->box, other ? R::ToString(R::NameOf(other)).c_str() : L"none");
            if (other) ++k->n;
        },
        &q);
    return q.n;
}

// The nailgun's shot past its tryGetNail: its nailprojectile_C at `from`, `force` the direction times 10000 and `nailtype`
// nail_C, as prop_nailgun_C's playerHandUse_RMB spawns it at the camera.
bool Shoot(const ue_wrap::FVector& from, const ue_wrap::FVector& to) {
    const CR::Resolved pr = CR::ResolveClass(L"nailprojectile_C", CR::AnyFamily(), CR::Load::Immediate);
    const CR::Resolved nr = CR::ResolveClass(L"nail_C", CR::AnyFamily(), CR::Load::Immediate);
    if (pr.state != CR::ClassState::Found || nr.state != CR::ClassState::Found) return false;
    const float dx = to.X - from.X, dy = to.Y - from.Y, dz = to.Z - from.Z, l = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (l < 1.f) return false;
    void* const p = E::BeginDeferredSpawn(pr.cls, from, ue_wrap::FRotator{});
    if (!p) return false;
    BaskWrite(p, L"force", ue_wrap::FVector{dx / l * 10000.f, dy / l * 10000.f, dz / l * 10000.f});
    BaskWrite<void*>(p, L"nailtype", nr.cls);
    return E::FinishDeferredSpawn(p, from, ue_wrap::FRotator{});
}

float Dist(const ue_wrap::FVector& a, const ue_wrap::FVector& b) {
    return std::sqrt((a.X - b.X) * (a.X - b.X) + (a.Y - b.Y) * (a.Y - b.Y) + (a.Z - b.Z) * (a.Z - b.Z));
}

std::vector<void*> g_boxes;   // this peer's three, in row order
ue_wrap::FVector g_at[3]{};

// The three boxes near `around`, in order along `side`.
bool FindBoxes(const ue_wrap::FVector& around, const ue_wrap::FVector& side) {
    std::vector<std::pair<float, void*>> cand;
    for (void* o : R::FindObjectsByClass(L"prop_box_C")) {
        ue_wrap::FVector q{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
        const float dx = q.X - around.X, dy = q.Y - around.Y;
        if (dx * dx + dy * dy < 350.f * 350.f) cand.push_back({dx * side.X + dy * side.Y, o});
    }
    if (cand.size() < 3) return false;
    std::sort(cand.begin(), cand.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    g_boxes.clear();
    for (int k = 0; k < 3; ++k) g_boxes.push_back(cand[static_cast<size_t>(k)].second);
    return true;
}

void Snap() {
    for (int k = 0; k < 3; ++k) E::TryGetActorLocation(g_boxes[static_cast<size_t>(k)], g_at[k]);
}

float Moved(int k) {
    ue_wrap::FVector p{};
    return R::IsLive(g_boxes[static_cast<size_t>(k)]) && E::TryGetActorLocation(g_boxes[static_cast<size_t>(k)], p) ? Dist(p, g_at[k]) : -1.f;
}

void HostStep(coop::net::Session& session, uint64_t t) {
    static int s_step = 0;
    static ue_wrap::FVector s_side{};
    if (s_step == 0) {
        if (t < 40000u || !session.IsSlotWorldReady(1)) return;
        void* const puppet = coop::puppet_drive::Puppet(1).GetActor();
        void* const cls = ue_wrap::asset_load::LoadObjectByPath(kBoxPath);
        ue_wrap::FVector at{};
        if (!puppet || !cls || !E::TryGetActorLocation(puppet, at)) return;
        const ue_wrap::FVector f = E::GetActorForwardVector(puppet);
        s_side = ue_wrap::FVector{-f.Y, f.X, 0.f};
        for (int k = 0; k < 3; ++k) {
            const float so = static_cast<float>(k - 1) * 90.f;
            E::SpawnActor(cls, ue_wrap::FVector{at.X + f.X * 200.f + s_side.X * so, at.Y + f.Y * 200.f + s_side.Y * so, at.Z});
        }
        UE_LOGI("[NAILG] host: three boxes before slot 1");
        s_step = 1;
        return;
    }
    if (s_step == 1) {
        if (!DC::SeenHas("[NAILG] c snap")) return;
        void* const puppet = coop::puppet_drive::Puppet(1).GetActor();
        ue_wrap::FVector at{};
        if (!puppet || !E::TryGetActorLocation(puppet, at) || !FindBoxes(at, s_side)) return;
        Snap();
        s_step = 2;
        return;
    }
    std::string rest;
    if (s_step == 2 && DC::SeenRestOf("[NAILG] c moved ", &rest)) {
        s_step = 3;
        float c[3] = {-1.f, -1.f, -1.f};
        std::sscanf(rest.c_str(), "%f %f %f", &c[0], &c[1], &c[2]);
        int pins[3];
        float h[3];
        for (int k = 0; k < 3; ++k) {
            pins[k] = PinsOn(g_boxes[static_cast<size_t>(k)]);
            h[k] = Moved(k);
        }
        UE_LOGI("[NAILG] host: pins %d %d %d; moved here %.1f %.1f %.1f cm, on slot 1 %.1f %.1f %.1f cm", pins[0], pins[1],
                pins[2], h[0], h[1], h[2], c[0], c[1], c[2]);
        const bool held = pins[0] > 0 && pins[1] > 0 && h[0] >= 0.f && h[0] < 5.f && h[1] >= 0.f && h[1] < 5.f && c[0] >= 0.f &&
                          c[0] < 5.f && c[1] >= 0.f && c[1] < 5.f;
        const bool reached = h[2] > 20.f && c[2] > 20.f;
        UE_LOGI("rig: VERDICT nailground %s -- nailed boxes %s, the loose box %s", held && reached ? "PASS" : reached ? "FAIL" : "INVALID",
                held ? "held" : "did NOT hold", reached ? "moved (the acts reached it)" : "did not move (the acts never reached it)");
        ArmDone();
    }
}

void ClientStep(void* me, uint64_t t) {
    static int s_step = 0;
    static uint64_t s_at = 0;
    static std::unique_ptr<coop::director::AimedGrab> s_grab;
    static std::shared_ptr<coop::director::BackgroundWalk> s_walk;
    ue_wrap::FVector mine{};
    if (!E::TryGetActorLocation(me, mine)) return;
    const auto toMe = [&](void* box, ue_wrap::FVector& o, ue_wrap::FVector& ext, float& ux, float& uy) {
        if (!E::GetActorBounds(box, true, o, ext)) return false;
        const float dx = mine.X - o.X, dy = mine.Y - o.Y, l = std::sqrt(dx * dx + dy * dy);
        if (l < 1.f) return false;
        ux = dx / l;
        uy = dy / l;
        return true;
    };
    const auto shoot = [&](int k) {   // at the near side 4 cm over the floor, from 40 cm off and 40 cm up, so it goes on down
        ue_wrap::FVector o{}, ext{};
        float ux = 0.f, uy = 0.f;
        if (!toMe(g_boxes[static_cast<size_t>(k)], o, ext, ux, uy)) return false;
        const float r = (ext.X < ext.Y ? ext.X : ext.Y) - 2.f;
        const ue_wrap::FVector foot{o.X + ux * r, o.Y + uy * r, o.Z - ext.Z + 4.f};
        const ue_wrap::FVector from{foot.X + ux * 40.f, foot.Y + uy * 40.f, foot.Z + 40.f};
        const bool ran = Shoot(from, foot);
        UE_LOGI("[NAILG] client: a shot at box %d's foot (ran=%d)", k + 1, ran ? 1 : 0);
        return ran;
    };
    static int s_box = 0;
    const auto beside = [&](int k) {   // a walk to 90 cm short of the box, on this player's side
        ue_wrap::FVector o{}, ext{};
        float ux = 0.f, uy = 0.f;
        void* const box = g_boxes[static_cast<size_t>(k)];
        if (!toMe(box, o, ext, ux, uy)) return;
        s_walk = coop::director::StartBackgroundWalk(ue_wrap::FVector{o.X + ux * 90.f, o.Y + uy * 90.f, mine.Z}, 25.f, 20, false, box);
        s_box = k;
        s_at = t;
    };
    if (s_step == 0) {
        if (t < 40000u) return;
        const ue_wrap::FVector f = E::GetActorForwardVector(me);
        if (!FindBoxes(mine, ue_wrap::FVector{-f.Y, f.X, 0.f})) return;
        const std::wstring row = RowOfClass(L"prop_nailgun_C");
        UE_LOGI("[NAILG] client: three boxes near; a nailgun into the hand (%d)",
                !row.empty() && coop::dev::drill_hand::TakeIntoHandNow(row.c_str(), L"prop_nailgun_C") ? 1 : 0);
        s_at = t;
        s_step = 1;
    } else if (s_step == 1 && t >= s_at + 8000u) {
        shoot(0);
        s_at = t;
        s_step = 2;
    } else if (s_step == 2 && t >= s_at + 1000u) {
        shoot(1);
        s_at = t;
        s_step = 3;
    } else if (s_step == 3 && t >= s_at + 5000u) {
        Snap();
        DC::Say("[NAILG] c snap");
        beside(0);
        s_step = 4;
    } else if (s_step == 4) {   // beside the box: the grab
        if (s_walk && s_walk->state.load() == 0 && t < s_at + 20000u) return;
        s_walk.reset();
        s_grab = std::make_unique<coop::director::AimedGrab>(me, g_boxes[static_cast<size_t>(s_box)]);
        s_at = t;
        s_step = 5;
    } else if (s_step == 5) {   // in the hand: 2 m away from it with it
        const coop::director::GrabState gs = s_grab->Tick();
        if (gs == coop::director::GrabState::Working && t < s_at + 15000u) return;
        const bool took = gs == coop::director::GrabState::Grabbed;
        UE_LOGI("[NAILG] client: grab of box %d %s", s_box + 1, took ? "took it" : "did not take it");
        s_grab.reset();
        ue_wrap::FVector o{}, ext{};
        float ux = 0.f, uy = 0.f;
        if (took && toMe(g_boxes[static_cast<size_t>(s_box)], o, ext, ux, uy))
            s_walk = coop::director::StartBackgroundWalk(ue_wrap::FVector{mine.X + ux * 200.f, mine.Y + uy * 200.f, mine.Z}, 30.f, 15,
                                                         /*carry=*/true, g_boxes[static_cast<size_t>(s_box)], /*straight=*/true,
                                                         /*fromHere=*/true);
        s_at = t;
        s_step = 6;
    } else if (s_step == 6) {
        if (s_walk && s_walk->state.load() == 0 && t < s_at + 15000u) return;
        s_walk.reset();
        coop::director::CallOnPlayer(me, L"dropGrabObject");
        UE_LOGI("[NAILG] client: box %d let go, %.1f cm from its snap here", s_box + 1, Moved(s_box));
        if (s_box < 2) {
            beside(s_box + 1);
            s_step = 4;
        } else {
            s_at = t;
            s_step = 7;
        }
    } else if (s_step == 7 && t >= s_at + 5000u) {
        char line[96];
        std::snprintf(line, sizeof line, "[NAILG] c moved %.1f %.1f %.1f", Moved(0), Moved(1), Moved(2));
        UE_LOGI("%s", line);
        DC::Say(line);
        s_step = 8;
    }
}

}  // namespace

void NailGroundStep(coop::net::Session& session, bool host, uint64_t t) {
    auto& reg = coop::players::Registry::Get();
    void* const me = reg.Local();
    if (!me) return;
    if (host) {
        HostStep(session, t);
        return;
    }
    if (reg.LocalPeerId() == 1) ClientStep(me, t);
}

}  // namespace coop::dev::entity_probe::detail
