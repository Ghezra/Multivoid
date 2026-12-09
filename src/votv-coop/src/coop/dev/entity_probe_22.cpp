// src/coop/dev/entity_probe_22.cpp -- part 22 of entity_probe (see coop/dev/entity_probe.h); its arms are told where each is
// defined. TEST-ONLY.

#include "entity_probe_detail.h"   // co-located private header

#include "coop/props/detector_sync.h"
#include "coop/world/dig_sync.h"
#include "ue_wrap/actors/chip_pile.h"
#include "ue_wrap/devices/metal_detector.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace coop::dev::entity_probe::detail {

// VOTVCOOP_ENTITY_PROBE=bagreal: the host's folded garbage bag on chip piles, its real body (bagpile destroys only; issue 48, coop/props/pack_trash_intent). HOST,
// once slot 1 lives and t >= 60 s, every 6 s for three piles: a folded bag spawned by the host, its look-at result set on a
// chip pile, then the bag's own `playerHandUse_LMB` (the game's pack: a filled bag at the pile, the pile destroyed). The
// piles: the nearest to the host, the farthest from it, and one at the middle of the list. Every peer, each 2 s (`[BAGR]`):
// its live chip piles and filled bags. Read the logs: each peer's piles fall by three and its bags rise by three.
bool BagRealMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "bagreal";
    return v;
}

namespace {

std::vector<void*> LiveOf(const wchar_t* cls) {
    std::vector<void*> out;
    for (void* o : R::FindObjectsByClass(cls))
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) out.push_back(o);
    return out;
}

float Dist2(const ue_wrap::FVector& a, const ue_wrap::FVector& b) {
    return (a.X - b.X) * (a.X - b.X) + (a.Y - b.Y) * (a.Y - b.Y) + (a.Z - b.Z) * (a.Z - b.Z);
}

// HOST: the game's own pack of `pile` by a folded bag in this player's hand. True when the pile is gone after it.
bool HostBag(void* me, void* pile) {
    const CR::Resolved rc = CR::ResolveClass(L"prop_garbBagFold_C", CR::AnyFamily(), CR::Load::Immediate);
    ue_wrap::FVector at{}, mine{};
    if (!rc.cls || !E::TryGetActorLocation(pile, at) || !E::TryGetActorLocation(me, mine)) return false;
    void* const bag = E::SpawnActor(rc.cls, ue_wrap::FVector{mine.X, mine.Y, mine.Z + 300.f});
    if (!bag || !E::WriteMainPlayerHitResult(me, pile, ue_wrap::chip_pile::VisibleMesh(pile), at)) return false;
    ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(bag), L"playerHandUse_LMB"));
    if (!f.valid() || !f.Set<void*>(L"player", me) || !ue_wrap::Call(bag, f)) return false;
    return !R::IsLive(pile);
}

}  // namespace

void BagRealStep(coop::net::Session& session, bool host, uint64_t t) {
    (void)session;
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static uint64_t s_next = 0;
    if (t >= 45000u && t >= s_next) {
        s_next = t + 2000u;
        UE_LOGI("[BAGR] %s t=%llu: chip piles %zu, filled bags %zu", host ? "host" : "client",
                static_cast<unsigned long long>(t / 1000u), LiveOf(L"actorChipPile_C").size(), LiveOf(L"prop_garbageBag_C").size());
    }
    if (!host) return;
    static int s_done = 0;
    static uint64_t s_at = 0;
    if (s_done >= 3) {
        if (s_done == 3 && t >= s_at + 180000u) {
            s_done = 4;
            UE_LOGI("[ENTITY] done");
        }
        return;
    }
    if (t < 60000u || t < s_at + 6000u || !coop::players::Registry::Get().SlotAlive(1)) return;
    ue_wrap::FVector mine{};
    if (!E::TryGetActorLocation(me, mine)) return;
    std::vector<std::pair<float, void*>> piles;
    for (void* p : LiveOf(L"actorChipPile_C")) {
        ue_wrap::FVector at{};
        if (E::TryGetActorLocation(p, at)) piles.emplace_back(Dist2(at, mine), p);
    }
    if (piles.empty()) return;
    std::sort(piles.begin(), piles.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    const size_t pick = s_done == 0 ? 0 : s_done == 1 ? piles.size() - 1 : piles.size() / 2;
    void* const pile = piles[pick].second;
    const uint32_t eid = coop::element::Registry::Get().EidForActor(pile);
    s_at = t;
    ++s_done;
    UE_LOGI("[BAGR] host: bag %d on the pile eid=%u %.0f m away (%zu piles): gone=%d", s_done, eid,
            std::sqrt(piles[pick].first) / 100.f, piles.size(), HostBag(me, pile) ? 1 : 0);
}

// VOTVCOOP_ENTITY_PROBE=rockthrow: a rock thrower throws at a client in its box (coop/creatures/hunt_target). HOST, once slot 1
// lives and t >= 45 s: a rockThrower_C spawned at the place and turn the game's eventer gives it, and its box read; 2 s later
// slot 1 sent into the box (its centre) and the host itself to the KPP gate, 1 km off. Every 5 s (`[ROCK]`): the rocks the world gained, the throws left. HOST, 40 s after the spawn, the verdict: at
// least one rock thrown. Red: hunt_rock_off (the thrower is served no one). The host's own teleport into the box lands in the
// slope's geometry and takes it to the backrooms, so no run puts the host there.
bool RockThrowMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "rockthrow";
    return v;
}

void RockThrowStep(coop::net::Session& session, bool host, uint64_t t) {
    if (!host) return;
    static int s_step = 0;
    static uint64_t s_at = 0;
    static const ue_wrap::FVector s_spot{1241.f, 2085.f, 6248.f};   // trigger_eventer_C.runSpecialEvent's
    static void* s_thrower = nullptr;
    static size_t s_rocksAtStart = 0;
    const ue_wrap::FVector gate{-37695.f, 69978.f, 6420.f};
    auto& reg = coop::players::Registry::Get();
    void* const me = reg.Local();
    // The thrower first, at the eventer's place and turn; then its box read, and the player it must see sent into it.
    static ue_wrap::FVector s_inBox{};
    if (s_step == 0 && t >= 45000u && reg.SlotAlive(1) && me) {
        s_step = 1;
        s_at = t;
        const CR::Resolved rc = CR::ResolveClass(L"rockThrower_C", CR::AnyFamily(), CR::Load::Immediate);
        s_thrower = rc.cls ? E::SpawnActor(rc.cls, s_spot) : nullptr;
        if (s_thrower) E::SetActorRotation(s_thrower, ue_wrap::FRotator{27.46f, -169.19f, 0.f});
        const int32_t bo = s_thrower ? R::FindPropertyOffset(R::ClassOf(s_thrower), L"box") : -1;
        void* const box = bo >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(s_thrower) + bo) : nullptr;
        ue_wrap::FVector c{}, ext{};
        ue_wrap::ParamFrame f(box ? R::FindDispatchFunctionCached(R::ClassOf(box), L"GetScaledBoxExtent") : nullptr);
        if (box && E::TryGetComponentLocation(box, c) && f.valid() && ue_wrap::Call(box, f)) ext = f.Get<ue_wrap::FVector>(L"ReturnValue");
        // Its centre (the box lies low over the slope below the base, under the base floor's height).
        s_inBox = ue_wrap::FVector{c.X, c.Y, c.Z};
        UE_LOGI("[ROCK] host: a rock thrower spawned at the eventer's place: %d; its box at (%.0f,%.0f,%.0f), half extent "
                "(%.0f,%.0f,%.0f) (box=%d)", s_thrower ? 1 : 0, c.X, c.Y, c.Z, ext.X, ext.Y, ext.Z, box ? 1 : 0);
    } else if (s_step == 1 && t >= s_at + 2000u) {
        s_step = 2;
        s_at = t;
        s_rocksAtStart = LiveOf(L"prop_rock_C").size();
        const bool sent = coop::teleport_client::OrderToPose(session, 1, s_inBox, ue_wrap::FRotator{});
        E::TeleportTo(me, gate, ue_wrap::FRotator{});
        UE_LOGI("[ROCK] host: slot 1 sent into the box at (%.0f,%.0f,%.0f) (ok=%d); the host to the KPP gate", s_inBox.X,
                s_inBox.Y, s_inBox.Z, sent ? 1 : 0);
    }
    if (s_step < 2) return;
    // The rocks the world gained since the spawn, and the thrower's own count of throws left (gone: all thrown).
    const size_t all = LiveOf(L"prop_rock_C").size();
    const size_t rocks = all > s_rocksAtStart ? all - s_rocksAtStart : 0;
    int32_t left = -1;
    if (s_thrower && R::IsLive(s_thrower)) {
        const int32_t off = R::FindPropertyOffset(R::ClassOf(s_thrower), L"count");
        if (off >= 0) left = *reinterpret_cast<int32_t*>(static_cast<char*>(s_thrower) + off);
    }
    static uint64_t s_next = 0;
    if (t >= s_next) {
        s_next = t + 5000u;
        UE_LOGI("[ROCK] host t=%llu: %zu rock(s) more in the world; the thrower's throws left %d (-1: gone)",
                static_cast<unsigned long long>(t / 1000u), rocks, left);
    }
    if (s_step == 2 && t >= s_at + 40000u) {
        s_step = 3;
        UE_LOGI("[ROCK] verdict %s -- %zu rock(s) thrown at slot 1 in its box, the host 1 km away", rocks ? "PASS" : "FAIL", rocks);
        UE_LOGI("[ENTITY] done");
    }
}

// VOTVCOOP_ENTITY_PROBE=detect: a client's metal detector is the host's, and buried items are the host's alone
// (coop/props/detector_sync, coop/world/build_sync). HOST, once slot 1 lives and t >= 45 s: slot 1 sent to the KPP gate
// facing east; 6 s later a buried item put 4 m east of it on the host's ground (a downward trace), its life 600 s, on this
// host alone. Slot 1, once it lands: looking 45 degrees down, east, its worn detector on (the game's activateDetector).
// Slot 1, 45 s after (past the 20 s its world keeps the save's buried items): the verdict -- the host's answers written into its detector, one of them found, and no buried item in
// its own world. Red: detector_ask_off (its own check, on its own world, finds nothing). HOST, 70 s after the send: done.
bool DetectMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "detect";
    return v;
}

void DetectStep(coop::net::Session& session, bool host, uint64_t t) {
    auto& reg = coop::players::Registry::Get();
    void* const me = reg.Local();
    if (!me) return;
    const ue_wrap::FVector gate{-37695.f, 69978.f, 6420.f};
    if (host) {
        static int s_step = 0;
        static uint64_t s_at = 0;
        if (s_step == 0 && t >= 45000u && reg.SlotAlive(1)) {
            s_step = 1;
            s_at = t;
            UE_LOGI("[DETECT] host: slot 1 sent to the KPP gate, facing east (ok=%d)",
                    coop::teleport_client::OrderToPose(session, 1, gate, ue_wrap::FRotator{}) ? 1 : 0);
        } else if (s_step == 1 && t >= s_at + 6000u) {
            s_step = 2;
            const uint8_t types[1] = {0};
            const ue_wrap::FVector a{gate.X + 400.f, gate.Y, gate.Z + 500.f}, b{gate.X + 400.f, gate.Y, gate.Z - 2000.f};
            ue_wrap::trace::Hit hit{};
            const bool ground = ue_wrap::trace::LineHitForObjects(me, a, b, types, 1, nullptr, 0, &hit) && hit.blocked;
            const ue_wrap::FVector at{a.X, a.Y, ground ? hit.point.Z - 30.f : gate.Z - 120.f};
            const CR::Resolved rc = CR::ResolveClass(L"dirthole_item_C", CR::AnyFamily(), CR::Load::Immediate);
            void* const item = rc.cls ? E::SpawnActor(rc.cls, at) : nullptr;
            if (item) {
                const int32_t to = R::FindPropertyOffset(R::ClassOf(item), L"time");
                if (to >= 0) *reinterpret_cast<float*>(static_cast<char*>(item) + to) = 600.f;
            }
            UE_LOGI("[DETECT] host: a buried item at (%.0f,%.0f,%.0f) (ground found %d): %d", at.X, at.Y, at.Z, ground ? 1 : 0,
                    item ? 1 : 0);
        } else if (s_step == 2 && t >= s_at + 70000u) {
            s_step = 3;
            UE_LOGI("[ENTITY] done");
        }
        return;
    }
    if (reg.LocalPeerId() != 1) return;
    static int s_step = 0;
    static uint64_t s_at = 0;
    static bool s_found = false;
    ue_wrap::FVector mine{};
    E::TryGetActorLocation(me, mine);
    void* const comp = ue_wrap::metal_detector::PlayerComponent(me);
    if (s_step == 0) {
        const float dx = mine.X - gate.X, dy = mine.Y - gate.Y;
        if (dx * dx + dy * dy > 500.f * 500.f) return;
        s_step = 1;
        s_at = t;
        UE_LOGI("[DETECT] slot 1: at the gate (%.0f,%.0f,%.0f)", mine.X, mine.Y, mine.Z);
    }
    E::SetControlRotation(E::GetController(me), ue_wrap::FRotator{-45.f, 0.f, 0.f});
    if (s_step == 1 && t >= s_at + 2000u) {
        s_step = 2;
        UE_LOGI("[DETECT] slot 1: its worn detector on (ok=%d)", comp && ue_wrap::metal_detector::SetActive(comp, true) ? 1 : 0);
    }
    if (s_step == 2 && comp) {
        const int32_t mo = R::FindPropertyOffset(R::ClassOf(comp), L"maxt");
        const int32_t po = R::FindPropertyOffset(R::ClassOf(comp), L"powr");
        const float maxt = mo >= 0 ? *reinterpret_cast<float*>(static_cast<char*>(comp) + mo) : 2.f;
        const float powr = po >= 0 ? *reinterpret_cast<float*>(static_cast<char*>(comp) + po) : 0.f;
        // Read once the host has answered: before any check the fields are the component's zeros.
        if (coop::detector_sync::Stats().ownApplied > 0 && maxt < 1.99f && !s_found) {
            s_found = true;
            UE_LOGI("[DETECT] slot 1: its detector shows an item (strength %.2f, beep every %.2f s)", powr, maxt);
        }
    }
    if (s_step == 2 && t >= s_at + 45000u) {
        s_step = 3;
        if (comp) ue_wrap::metal_detector::SetActive(comp, false);
        const auto st = coop::detector_sync::Stats();
        const size_t here = LiveOf(L"dirthole_item_C").size();
        const bool pass = st.ownApplied >= 4 && s_found && here == 0;
        UE_LOGI("[DETECT] verdict %s -- asked %u, the host's answers written %u, an item shown %d, buried items in this world %zu",
                pass ? "PASS" : "FAIL", st.asked, st.ownApplied, s_found ? 1 : 0, here);
    }
}

// VOTVCOOP_ENTITY_PROBE=burythin: buried loot round players who stand together is one player's share (coop/world/dig_sync).
// The rig save's spawner buries in its own box over the whole map, not round the player; HOST, t >= 45 s with the clients
// world-ready and standing where they joined, at the host: each undergroundGarbageSpawner_C set to bury round the player
// (`aroundPlayer`), so its run round each body lands in the same ring. 90 s later (`[BURY]`), the verdict: of the new buried
// items in rings that overlap, some were thinned. Red: bury_thin_off (every run's item kept, none thinned).
bool BuryThinMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "burythin";
    return v;
}

void BuryThinStep(coop::net::Session& session, bool host, uint64_t t) {
    if (!host) return;
    static int s_step = 0;
    static uint64_t s_at = 0;
    if (s_step == 0 && t >= 45000u && session.IsSlotWorldReady(1)) {
        s_step = 1;
        s_at = t;
        int set = 0;
        for (void* sp : LiveOf(L"undergroundGarbageSpawner_C")) {
            int32_t off = -1;
            uint8_t mask = 0;
            if (R::FindBoolProperty(R::ClassOf(sp), L"aroundPlayer", off, mask) && off >= 0) {
                static_cast<uint8_t*>(sp)[off] |= mask;
                ++set;
            }
        }
        UE_LOGI("[BURY] host: %d spawner(s) set to bury round the player", set);
    } else if (s_step == 1 && t >= s_at + 90000u) {
        s_step = 2;
        uint32_t kept = 0, thinned = 0;
        coop::dig_sync::BuryCounts(kept, thinned);
        UE_LOGI("[BURY] verdict %s -- new buried items kept %u, thinned where the players' rings overlap %u", thinned ? "PASS" : "FAIL",
                kept, thinned);
        UE_LOGI("[ENTITY] done");
    }
}

}  // namespace coop::dev::entity_probe::detail
