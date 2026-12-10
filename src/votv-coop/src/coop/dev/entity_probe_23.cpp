// src/coop/dev/entity_probe_23.cpp -- part 23 of entity_probe (see coop/dev/entity_probe.h); its arms are told where each is
// defined. TEST-ONLY.

#include "entity_probe_detail.h"   // co-located private header

#include "build_state_probe_detail.h"   // SpawnNail, CallVerb: a nail put in as the nailgun's projectile does
#include "coop/building/building_nail.h"
#include "coop/player/puppet_drive.h"
#include "coop/props/prop_rest_park.h"
#include "coop/props/prop_syncer.h"
#include "ue_wrap/actors/nail.h"
#include "ue_wrap/core/asset_load.h"

#include <cmath>
#include <cstring>
#include <memory>

namespace coop::dev::entity_probe::detail {

// VOTVCOOP_ENTITY_PROBE=pinned: a prop nailed to the world is no client's to carry or push (issue #88,
// coop/building/building_nail Pinned). HOST, once slot 1 lives and t >= 45 s: a box spawned 2 m before slot 1's puppet; 5 s
// later a nail driven straight down through it into the ground. Slot 1, once its copy of the box reads pinned: a body-push
// claim of it, then the director's grab of it, and, if the hand takes it, a 3 m carry and a let-go. Slot 1, 40 s after
// (`[PIN]`): the claim refused as pinned and the box out of its hand. HOST, 70 s after the nail, the verdict: the box stands
// within 20 cm of where it was nailed. Red: nail_guard_off (no peer reads a nail as pinning: the claim is granted and the
// grab is kept; the host's box still stands, held by the client's own copy of the nail, so slot 1's verdict is the one that fails).
bool PinnedMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "pinned";
    return v;
}

namespace {

constexpr const wchar_t* kBoxPath  = L"/Game/objects/prop_box.prop_box_C";
constexpr const wchar_t* kNailPath = L"/Game/objects/nail.nail_C";

float Dist(const ue_wrap::FVector& a, const ue_wrap::FVector& b) {
    const float x = a.X - b.X, y = a.Y - b.Y, z = a.Z - b.Z;
    return std::sqrt(x * x + y * y + z * z);
}

// CLIENT: the nearest box within 5 m of `from`.
void* NearestBox(const ue_wrap::FVector& from) {
    void* best = nullptr;
    float bestCm = 500.f;
    for (void* o : R::FindObjectsByClass(L"prop_box_C")) {
        ue_wrap::FVector at{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, at)) continue;
        const float cm = Dist(at, from);
        if (cm < bestCm) { bestCm = cm; best = o; }
    }
    return best;
}

}  // namespace

void PinnedStep(coop::net::Session& session, bool host, uint64_t t) {
    auto& reg = coop::players::Registry::Get();
    void* const me = reg.Local();
    if (!me) return;
    if (host) {
        static int s_step = 0;
        static uint64_t s_at = 0;
        static ue_wrap::CachedObjRef s_box;
        static ue_wrap::FVector s_nailedAt{};
        if (s_step == 0 && t >= 45000u && session.IsSlotWorldReady(1)) {
            void* const puppet = coop::puppet_drive::Puppet(1).GetActor();
            void* const cls = ue_wrap::asset_load::LoadObjectByPath(kBoxPath);
            ue_wrap::FVector at{};
            if (!puppet || !cls || !E::TryGetActorLocation(puppet, at)) return;
            const ue_wrap::FVector fwd = E::GetActorForwardVector(puppet);
            void* const box = E::SpawnActor(cls, ue_wrap::FVector{at.X + fwd.X * 200.f, at.Y + fwd.Y * 200.f, at.Z});
            s_box.Set(box);
            s_step = 1;
            s_at = t;
            UE_LOGI("[PIN] host: a box spawned before slot 1: %d", box ? 1 : 0);
        } else if (s_step == 1 && t >= s_at + 5000u) {
            s_step = 2;
            s_at = t;
            void* const box = s_box.Get();
            void* const nailCls = ue_wrap::asset_load::LoadObjectByPath(kNailPath);
            ue_wrap::FVector c{}, ext{};
            if (!box || !nailCls || !E::GetActorBounds(box, true, c, ext)) {
                UE_LOGW("[PIN] host: the box or the nail's class is not here -- INVALID");
                return;
            }
            namespace BD = coop::dev::build_state_probe::detail;
            void* const nail = BD::SpawnNail(nailCls, "PIN", ue_wrap::FVector{c.X, c.Y, c.Z + ext.Z + 1.f}, 2.f * ext.Z + 41.f,
                                             ue_wrap::FRotator{-90.f, 0.f, 0.f});
            bool fail = true;
            const bool ran = nail && BD::CallVerb(nail, L"nailNail", fail);
            E::TryGetActorLocation(box, s_nailedAt);
            UE_LOGI("[PIN] host: the box nailed into the ground (nail %d, ran %d, fail %d): pinned here %d", nail ? 1 : 0,
                    ran ? 1 : 0, fail ? 1 : 0, coop::building_nail::Pinned(box) ? 1 : 0);
        } else if (s_step == 2 && t >= s_at + 70000u) {
            s_step = 3;
            ue_wrap::FVector now{};
            void* const box = s_box.Get();
            const bool read = box && E::TryGetActorLocation(box, now);
            const float moved = read ? Dist(now, s_nailedAt) : -1.f;
            UE_LOGI("[PIN] verdict %s -- the host's box moved %.1f cm from where it was nailed",
                    read && moved < 20.f ? "PASS" : "FAIL", moved);
            UE_LOGI("[ENTITY] done");
        }
        return;
    }
    if (reg.LocalPeerId() != 1) return;
    static int s_step = 0;
    static uint64_t s_at = 0;
    static ue_wrap::CachedObjRef s_box;
    static std::unique_ptr<coop::director::AimedGrab> s_grab;
    static std::shared_ptr<coop::director::BackgroundWalk> s_walk;
    static bool s_held = false;
    ue_wrap::FVector mine{};
    if (!E::TryGetActorLocation(me, mine)) return;
    if (s_step == 0) {
        if (t < 45000u) return;
        void* const box = NearestBox(mine);
        if (!box || !coop::building_nail::Pinned(box)) {
            if (box && t >= s_at + 5000u) {
                s_at = t;
                UE_LOGI("[PIN] slot 1: a box near, not pinned here yet");
            }
            static bool s_redSaid = false;
            if (box && !s_redSaid && coop::config::ResolveFlag(coop::config_registry::rows::nail_guard_off) && t >= 70000u) {
                s_redSaid = true;   // red: nothing reads pinned; go on with the nearest box
            } else {
                return;
            }
        }
        s_box.Set(box);
        s_step = 1;
        s_at = t;
        UE_LOGI("[PIN] slot 1: the box pinned here; a body-push claim sent %d",
                coop::prop_syncer::Claim(box, coop::net::PropSyncReason::BodyPush) ? 1 : 0);
        // The grab needs the box in the trace's reach: stand beside it first, as the constraint drill's carry does.
        ue_wrap::FVector at{};
        E::TryGetActorLocation(box, at);
        const float dx = mine.X - at.X, dy = mine.Y - at.Y, d = std::sqrt(dx * dx + dy * dy);
        const float k = d > 1.f ? 90.f / d : 0.f;
        s_walk = coop::director::StartBackgroundWalk(ue_wrap::FVector{at.X + dx * k, at.Y + dy * k, mine.Z}, 30.f, 30,
                                                     /*carry=*/false, box);
        return;
    }
    void* const box = s_box.Get();
    if (s_step == 1 && !s_grab && box) {
        if (s_walk && s_walk->state.load() == 0 && t < s_at + 20000u) return;
        UE_LOGI("[PIN] slot 1: beside the box (walk state %d); the grab", s_walk ? s_walk->state.load() : -1);
        s_walk.reset();
        s_at = t;
        s_grab = std::make_unique<coop::director::AimedGrab>(me, box);
        return;
    }
    if (s_step == 1 && s_grab && box) {
        const coop::director::GrabState st = s_grab->Tick();
        if (st == coop::director::GrabState::Working && t < s_at + 15000u) return;
        s_held = st == coop::director::GrabState::Grabbed && coop::director::Grabbing(me) == box;
        UE_LOGI("[PIN] slot 1: the grab ended %s (%s); in the hand %d",
                st == coop::director::GrabState::Grabbed ? "grabbed" : st == coop::director::GrabState::Failed ? "failed"
                                                                                                          : "unfinished",
                s_grab->Why(), s_held ? 1 : 0);
        s_grab.reset();
        s_step = 2;
        if (s_held) {
            const ue_wrap::FVector back = E::GetActorForwardVector(me);
            s_walk = coop::director::StartBackgroundWalk(
                ue_wrap::FVector{mine.X - back.X * 300.f, mine.Y - back.Y * 300.f, mine.Z}, 30.f, 30, /*carry=*/true);
        }
        return;
    }
    if (s_step == 2 && s_walk && s_walk->state.load() != 0) {
        s_walk.reset();
        UE_LOGI("[PIN] slot 1: carried, let go %d", coop::director::CallOnPlayer(me, L"dropGrabObject") ? 1 : 0);
    }
    if (s_step == 2 && t >= s_at + 40000u) {
        s_step = 3;
        if (s_walk) coop::director::CancelBackgroundWalk(*s_walk);
        const uint32_t pinnedRefusals = coop::prop_syncer::dev::RefusedBy(static_cast<uint8_t>(coop::net::PropSyncRefusal::Pinned));
        const bool inHand = box && coop::director::Grabbing(me) == box;
        UE_LOGI("[PIN] slot 1 verdict %s -- claims refused as pinned %u, ever held %d, in the hand now %d",
                pinnedRefusals > 0 && !s_held && !inHand ? "PASS" : "FAIL", pinnedRefusals, s_held ? 1 : 0, inHand ? 1 : 0);
    }
}

// VOTVCOOP_ENTITY_PROBE=nailheld: the host refuses a client's nail into a prop a hand holds (issue #88,
// coop/building/building_ask DoNail). HOST, once slot 1 lives and t >= 45 s: two boxes spawned 2 m before slot 1's puppet,
// 40 cm apart. Slot 1, once it sees two boxes near: it walks beside the nearer, grabs it, and while the hand holds it runs
// tryGetNail and a nail between the two boxes as a nailgun's makes one (the building ask's own path); 3 s later it lets go.
// HOST, 60 s after the spawn, the verdict (`[NAILH]`): no live nail has the held box as an end. Red: nail_guard_off (the host
// builds the nail into the held box).
bool NailHeldMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "nailheld";
    return v;
}

void NailHeldStep(coop::net::Session& session, bool host, uint64_t t) {
    auto& reg = coop::players::Registry::Get();
    void* const me = reg.Local();
    if (!me) return;
    if (host) {
        static int s_step = 0;
        static uint64_t s_at = 0;
        static ue_wrap::CachedObjRef s_a, s_b;
        if (s_step == 0 && t >= 45000u && session.IsSlotWorldReady(1)) {
            void* const puppet = coop::puppet_drive::Puppet(1).GetActor();
            void* const cls = ue_wrap::asset_load::LoadObjectByPath(kBoxPath);
            ue_wrap::FVector at{};
            if (!puppet || !cls || !E::TryGetActorLocation(puppet, at)) return;
            const ue_wrap::FVector f = E::GetActorForwardVector(puppet);
            const ue_wrap::FVector side{-f.Y, f.X, 0.f};
            const ue_wrap::FVector c{at.X + f.X * 200.f, at.Y + f.Y * 200.f, at.Z};
            s_a.Set(E::SpawnActor(cls, ue_wrap::FVector{c.X - side.X * 20.f, c.Y - side.Y * 20.f, c.Z}));
            s_b.Set(E::SpawnActor(cls, ue_wrap::FVector{c.X + side.X * 20.f, c.Y + side.Y * 20.f, c.Z}));
            s_step = 1;
            s_at = t;
            UE_LOGI("[NAILH] host: two boxes spawned before slot 1: %d %d", s_a.Get() ? 1 : 0, s_b.Get() ? 1 : 0);
        } else if (s_step == 1 && t >= s_at + 60000u) {
            s_step = 2;
            struct Ask { void* a; void* b; int onA; int onB; } q{s_a.Get(), s_b.Get(), 0, 0};
            ue_wrap::nail::ForEachLiveNail(
                [](void* ctx, void* nail) {
                    auto* k = static_cast<Ask*>(ctx);
                    void* x = nullptr;
                    void* y = nullptr;
                    if (!ue_wrap::nail::EndActors(nail, x, y)) return;
                    if (k->a && (x == k->a || y == k->a)) ++k->onA;
                    if (k->b && (x == k->b || y == k->b)) ++k->onB;
                },
                &q);
            UE_LOGI("[NAILH] verdict %s -- nails into box A %d, into box B %d", q.onA == 0 && q.onB == 0 ? "PASS" : "FAIL", q.onA,
                    q.onB);
            UE_LOGI("[ENTITY] done");
        }
        return;
    }
    if (reg.LocalPeerId() != 1) return;
    static int s_step = 0;
    static uint64_t s_at = 0;
    static ue_wrap::CachedObjRef s_a, s_b;
    static std::unique_ptr<coop::director::AimedGrab> s_grab;
    static std::shared_ptr<coop::director::BackgroundWalk> s_walk;
    ue_wrap::FVector mine{};
    if (!E::TryGetActorLocation(me, mine)) return;
    if (s_step == 0) {
        if (t < 45000u) return;
        void* const a = NearestBox(mine);
        void* b = nullptr;
        ue_wrap::FVector pa{};
        if (!a || !E::TryGetActorLocation(a, pa)) return;
        for (void* o : R::FindObjectsByClass(L"prop_box_C")) {
            ue_wrap::FVector q{};
            if (o && o != a && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") && E::TryGetActorLocation(o, q) &&
                Dist(q, pa) < 100.f)
                b = o;
        }
        if (!b) return;
        s_a.Set(a);
        s_b.Set(b);
        s_step = 1;
        s_at = t;
        const float dx = mine.X - pa.X, dy = mine.Y - pa.Y, d = std::sqrt(dx * dx + dy * dy);
        const float k = d > 1.f ? 90.f / d : 0.f;
        s_walk = coop::director::StartBackgroundWalk(ue_wrap::FVector{pa.X + dx * k, pa.Y + dy * k, mine.Z}, 30.f, 30,
                                                     /*carry=*/false, a);
        UE_LOGI("[NAILH] slot 1: two boxes near; walks beside box A");
        return;
    }
    void* const a = s_a.Get();
    void* const b = s_b.Get();
    if (s_step == 1) {
        if (s_walk && s_walk->state.load() == 0 && t < s_at + 20000u) return;
        s_walk.reset();
        s_grab = std::make_unique<coop::director::AimedGrab>(me, a);
        s_step = 2;
        s_at = t;
        return;
    }
    if (s_step == 2 && s_grab) {
        const coop::director::GrabState st = s_grab->Tick();
        if (st == coop::director::GrabState::Working && t < s_at + 15000u) return;
        s_grab.reset();
        const bool held = a && coop::director::Grabbing(me) == a;
        if (!held) {
            s_step = 5;
            UE_LOGW("[NAILH] slot 1: box A not in the hand (%s) -- INVALID", st == coop::director::GrabState::Failed ? "failed" : "unfinished");
            return;
        }
        s_step = 3;
        s_at = t;
        UE_LOGI("[NAILH] slot 1: box A in the hand");
        return;
    }
    if (s_step == 3 && t >= s_at + 1000u) {
        s_step = 4;
        s_at = t;
        const bool asked = BaskCall(me, L"tryGetNail");
        ue_wrap::FVector pa{};
        void* nail = nullptr;
        if (a && b && E::TryGetActorLocation(a, pa)) {
            const CR::Resolved r = CR::ResolveClass(L"nail_C", CR::AnyFamily(), CR::Load::Immediate);
            nail = r.state == CR::ClassState::Found ? E::SpawnActor(r.cls, pa) : nullptr;
            R::FName ka{}, kb{};
            const int32_t ko = R::FindPropertyOffset(R::ClassOf(a), L"Key");
            if (nail && ko >= 0) {
                std::memcpy(&ka, static_cast<uint8_t*>(a) + ko, sizeof(ka));
                std::memcpy(&kb, static_cast<uint8_t*>(b) + ko, sizeof(kb));
                BaskWrite<void*>(nail, L"actor_a", a);
                BaskWrite<void*>(nail, L"actor_b", b);
                BaskWrite(nail, L"actor_a_key", ka);
                BaskWrite(nail, L"actor_b_key", kb);
                BaskCall(nail, L"aea");
            }
        }
        UE_LOGI("[NAILH] slot 1: tryGetNail (ran=%d) and a nail between the boxes while A is held (made=%d), still held %d",
                asked ? 1 : 0, nail ? 1 : 0, coop::director::Grabbing(me) == a ? 1 : 0);
        return;
    }
    if (s_step == 4 && t >= s_at + 3000u) {
        s_step = 5;
        UE_LOGI("[NAILH] slot 1: let go %d", coop::director::CallOnPlayer(me, L"dropGrabObject") ? 1 : 0);
    }
}


// VOTVCOOP_ENTITY_PROBE=parkrest: phase 1 of the host physics model (coop/props/prop_rest_park, client_park_rest on every
// peer). HOST, once slot 1 lives and t >= 45 s: eight boxes spawned 1.5 m up, in two rows of four, 2.5 m before slot 1's
// puppet, so they fall and rest on the host's physics. Slot 1, once it sees eight boxes near: 15 s later it logs each box's
// pose (its pre lines), 3 s after that it walks 8 m straight through them (run with VOTVCOOP_DRILL_DELETE=0 on the client),
// and 40 s after seeing them it logs each pose again (its post lines) with the rest park's counts. HOST: each box's pose at
// spawn+20 s and at spawn+60 s, then done. The verdict is offline: each client post line is paired with the host's by eid
// (2 cm, 3 degrees, no client copy simulating). Red: client_park_rest off.
bool ParkRestMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "parkrest";
    return v;
}

namespace {

void LogBoxes(const char* who, const char* when, const ue_wrap::FVector& around, float withinCm) {
    int n = 0;
    for (void* o : R::FindObjectsByClass(L"prop_box_C")) {
        ue_wrap::FVector at{};
        ue_wrap::FRotator rot{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, at) ||
            !E::TryGetActorRotation(o, rot) || Dist(at, around) > withinCm)
            continue;
        const uint32_t eid = coop::element::Registry::Get().EidForActor(o);
        void* const mesh = ue_wrap::prop::GetStaticMesh(o);
        UE_LOGI("[PARK] %s %s eid=%u at %.2f %.2f %.2f rot %.2f %.2f %.2f sim=%d", who, when, eid, at.X, at.Y, at.Z, rot.Pitch,
                rot.Yaw, rot.Roll, mesh && E::IsComponentSimulatingPhysics(mesh) ? 1 : 0);
        ++n;
    }
    UE_LOGI("[PARK] %s %s: %d box(es) within %.0f m", who, when, n, withinCm / 100.f);
}

}  // namespace

void ParkRestStep(coop::net::Session& session, bool host, uint64_t t) {
    auto& reg = coop::players::Registry::Get();
    void* const me = reg.Local();
    if (!me) return;
    if (host) {
        static int s_step = 0;
        static uint64_t s_at = 0;
        static ue_wrap::FVector s_c{};
        if (s_step == 0 && t >= 45000u && session.IsSlotWorldReady(1)) {
            void* const puppet = coop::puppet_drive::Puppet(1).GetActor();
            void* const cls = ue_wrap::asset_load::LoadObjectByPath(kBoxPath);
            ue_wrap::FVector at{};
            if (!puppet || !cls || !E::TryGetActorLocation(puppet, at)) return;
            const ue_wrap::FVector f = E::GetActorForwardVector(puppet);
            const ue_wrap::FVector side{-f.Y, f.X, 0.f};
            s_c = ue_wrap::FVector{at.X + f.X * 250.f, at.Y + f.Y * 250.f, at.Z};
            int made = 0;
            for (int row = 0; row < 2; ++row)
                for (int col = 0; col < 4; ++col) {
                    const float fo = row * 70.f, so = (col - 1.5f) * 70.f;
                    const ue_wrap::FVector p{s_c.X + f.X * fo + side.X * so, s_c.Y + f.Y * fo + side.Y * so, s_c.Z + 150.f};
                    if (E::SpawnActor(cls, p)) ++made;
                }
            s_step = 1;
            s_at = t;
            UE_LOGI("[PARK] host: %d boxes spawned before slot 1 (switch %d)", made, coop::prop_rest_park::FlagSet() ? 1 : 0);
        } else if (s_step == 1 && t >= s_at + 20000u) {
            s_step = 2;
            LogBoxes("host", "pre", s_c, 1500.f);
        } else if (s_step == 2 && t >= s_at + 60000u) {
            s_step = 3;
            LogBoxes("host", "post", s_c, 1500.f);
            UE_LOGI("[ENTITY] done");
        }
        return;
    }
    if (reg.LocalPeerId() != 1) return;
    static int s_step = 0;
    static uint64_t s_at = 0;
    static ue_wrap::FVector s_c{};
    static std::shared_ptr<coop::director::BackgroundWalk> s_walk;
    ue_wrap::FVector mine{};
    if (!E::TryGetActorLocation(me, mine)) return;
    if (s_step == 0) {
        if (t < 45000u) return;
        int n = 0;
        ue_wrap::FVector sum{};
        for (void* o : R::FindObjectsByClass(L"prop_box_C")) {
            ue_wrap::FVector at{};
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") && E::TryGetActorLocation(o, at) &&
                Dist(at, mine) < 600.f) {
                ++n;
                sum = ue_wrap::FVector{sum.X + at.X, sum.Y + at.Y, sum.Z + at.Z};
            }
        }
        if (n < 8) return;
        s_c = ue_wrap::FVector{sum.X / n, sum.Y / n, sum.Z / n};
        s_step = 1;
        s_at = t;
        UE_LOGI("[PARK] client: eight boxes near (switch %d)", coop::prop_rest_park::On() ? 1 : 0);
    } else if (s_step == 1 && t >= s_at + 15000u) {
        s_step = 2;
        LogBoxes("client", "pre", s_c, 1500.f);
    } else if (s_step == 2 && t >= s_at + 18000u) {
        s_step = 3;
        const float dx = s_c.X - mine.X, dy = s_c.Y - mine.Y, d = std::sqrt(dx * dx + dy * dy);
        const float k = d > 1.f ? 800.f / d : 0.f;
        s_walk = coop::director::StartBackgroundWalk(ue_wrap::FVector{mine.X + dx * k, mine.Y + dy * k, mine.Z}, 60.f, 30,
                                                     /*carry=*/false, nullptr, /*straight=*/true);
        UE_LOGI("[PARK] client: walks 8 m straight through the boxes");
    } else if (s_step == 3 && t >= s_at + 40000u) {
        s_step = 4;
        if (s_walk) coop::director::CancelBackgroundWalk(*s_walk);
        LogBoxes("client", "post", s_c, 1500.f);
        const auto st = coop::prop_rest_park::StatsNow();
        UE_LOGI("[PARK] client: rest park parked %u, given to the look %u, re-parked by the guard %u", st.parked, st.yields,
                st.reparks);
    }
}

}  // namespace coop::dev::entity_probe::detail
