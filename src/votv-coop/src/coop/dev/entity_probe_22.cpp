// src/coop/dev/entity_probe_22.cpp -- part 22 of entity_probe (see coop/dev/entity_probe.h); its arms are told where each is
// defined. TEST-ONLY.

#include "entity_probe_detail.h"   // co-located private header

#include "ue_wrap/actors/chip_pile.h"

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

}  // namespace coop::dev::entity_probe::detail
