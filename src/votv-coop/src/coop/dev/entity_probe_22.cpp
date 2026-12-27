// src/coop/dev/entity_probe_22.cpp -- part 22 of entity_probe (see coop/dev/entity_probe.h); its arms are told where each is
// defined. TEST-ONLY.

#include "entity_probe_detail.h"   // co-located private header

#include "coop/dev/drill_hand.h"
#include "coop/player/hand_item.h"
#include "coop/props/detector_sync.h"
#include "ue_wrap/actors/chip_pile.h"
#include "ue_wrap/actors/item_spawn.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/field_io.h"
#include "ue_wrap/core/reflection_props.h"
#include "coop/player/remote_player.h"
#include "ue_wrap/devices/metal_detector.h"
#include "ue_wrap/engine/engine_mainplayer.h"
#include "ue_wrap/world/dirthole_item.h"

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
    return ArmIs("bagreal");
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
            ArmDone();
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

// VOTVCOOP_ENTITY_PROBE=superphys: a super physgun (prop_physgun_s_C) outside Sandbox, where its BeginPlay asks lib_C::End
// (coop/player/run_end_quit). HOST at t >= 40 s (slot 1 alive): one spawned at it and taken by the game's hold-R path
// (input_drop, lookAtActor, timeDropTimer); CLIENT at its t >= 60 s: the same. HOST at t >= 100 s, the verdict
// (`rig: VERDICT superphys`): PASS when no super physgun lives here and neither the host nor slot 1's puppet moved over 2 m
// since the first take. Red: super_physgun_guard_off=1 (the quit is judged an ending: the holder wakes at the gate).
bool SuperPhysMode() {
    return ArmIs("superphys");
}

namespace {
bool SetBool(void* obj, const wchar_t* prop, bool v) {
    int32_t off = -1;
    uint8_t mask = 0;
    if (!obj || !R::FindBoolProperty(R::ClassOf(obj), prop, off, mask) || off < 0) return false;
    uint8_t* const at = static_cast<uint8_t*>(obj) + off;
    *at = v ? static_cast<uint8_t>(*at | mask) : static_cast<uint8_t>(*at & ~mask);
    return true;
}
bool TakeNew(void* me, const wchar_t* cls) {
    ue_wrap::FVector at{};
    if (!me || !E::TryGetActorLocation(me, at)) return false;
    void* const gun = ue_wrap::item_spawn::Spawn(cls, ue_wrap::FVector{at.X, at.Y, at.Z + 60.f});
    const bool live = gun && R::IsLive(gun);
    const bool set = live && SetBool(me, L"hotkeyAction_swapR", true) && SetBool(me, L"input_drop", true) &&
                     ue_wrap::field_io::WriteObjectProperty(me, L"lookAtActor", gun);
    ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(me), L"timeDropTimer"));
    const bool ran = set && f.valid() && ue_wrap::Call(me, f);
    SetBool(me, L"input_drop", false);
    UE_LOGI("[SUPERPHYS] %ls spawned=%d live=%d taken=%d at (%.0f, %.0f, %.0f)", cls, gun ? 1 : 0, live ? 1 : 0, ran ? 1 : 0,
            at.X, at.Y, at.Z);
    return gun != nullptr;
}
float Moved(const ue_wrap::FVector& a, void* actor) {
    ue_wrap::FVector b{};
    if (!actor || !E::TryGetActorLocation(actor, b)) return 1e9f;
    return std::sqrt((a.X - b.X) * (a.X - b.X) + (a.Y - b.Y) * (a.Y - b.Y) + (a.Z - b.Z) * (a.Z - b.Z));
}
void* PuppetActor() {
    coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(1);
    return rp ? rp->GetActor() : nullptr;
}
}  // namespace

void SuperPhysStep(coop::net::Session& session, bool host, uint64_t t) {
    (void)session;
    void* const me = coop::players::Registry::Get().Local();
    static int s_step = 0;
    static ue_wrap::FVector s_me{}, s_peer{};
    if (host && s_step == 0 && t >= 40000u && coop::players::Registry::Get().SlotAlive(1) && E::TryGetActorLocation(me, s_me) &&
        E::TryGetActorLocation(PuppetActor(), s_peer)) {
        s_step = 1;
        TakeNew(me, L"prop_physgun_s_C");
    }
    if (!host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        TakeNew(me, L"prop_physgun_s_C");
    }
    if (!host && s_step == 1 && t >= 70000u) {
        s_step = 2;
        UE_LOGI("[SUPERPHYS] client: %zu super physgun(s) live here", LiveOf(L"prop_physgun_s_C").size());
    }
    if (host && s_step == 1 && t >= 100000u) {
        s_step = 2;
        const size_t live = LiveOf(L"prop_physgun_s_C").size();
        const float hostMoved = Moved(s_me, me), peerMoved = Moved(s_peer, PuppetActor());
        const bool pass = live == 0 && hostMoved < 200.f && peerMoved < 200.f;
        UE_LOGI("rig: VERDICT superphys %s -- %zu super physgun(s) live on the host; the host moved %.0f cm, slot 1 %.0f cm",
                pass ? "PASS" : "FAIL", live, hostMoved, peerMoved);
        ArmDone();
    }
}

// VOTVCOOP_ENTITY_PROBE=rockthrow: a rock thrower throws at a client in its box (coop/creatures/hunt_target). HOST, once slot 1
// lives and t >= 45 s: a rockThrower_C spawned at the place and turn the game's eventer gives it, and its box read; 2 s later
// slot 1 sent into the box (its centre) and the host itself to the KPP gate, 1 km off. Every 5 s (`[ROCK]`): the rocks the world gained, the throws left. HOST, 40 s after the spawn, the verdict: at
// least one rock thrown. Red: hunt_rock_off (the thrower is served no one). The host's own teleport into the box lands in the
// slope's geometry and takes it to the backrooms, so no run puts the host there.
bool RockThrowMode() {
    return ArmIs("rockthrow");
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
        ArmDone();
    }
}

// VOTVCOOP_ENTITY_PROBE=detect: a client's metal detector, worn and then held, over an item the host buried
// (coop/props/detector_sync, coop/world/bury). HOST, once slot 1 lives and t >= 45 s: slot 1 sent to the KPP gate facing east;
// 6 s later a buried item put 4 m east of it in the host's ground, its life 600 s; 80 s after the send, the host's verdict:
// slot 1's found checks reached it and showed. Slot 1, once the item's copy stands in its own world: looking 45 degrees down,
// east, its worn detector on for 8 s (the game's activateDetector), then a detector in its hand switched on by the game's own
// right click for 8 s, then its verdict: each showed the item, by the strength and beep interval the check writes. Red, on the
// client: detector_pulse_off (its checks are not sent: the host's verdict must FAIL). The host, some 800 m
// off, also hears none of slot 1's beeps (red on the host: detector_falloff_off), and slot 1's detector's copy, told to switch on as its begin play does for one saved on, stays off (red: detector_copy_off).
bool DetectMode() {
    return ArmIs("detect");
}

namespace {

// The best a detector showed while it was on: the shortest beep interval with an item found, and the light's effect then.
struct DetectorSeen {
    int found = 0;
    float powr = 0.f, maxt = 2.f;
    std::wstring glow = L"(none)";
};

void WatchDetector(void* comp, DetectorSeen& seen) {
    static R::InstanceOffset s_maxt{L"maxt"}, s_powr{L"powr"}, s_light{L"lightComponent"}, s_template{L"Template"};
    const int32_t mo = s_maxt.Of(comp), po = s_powr.Of(comp), lo = s_light.Of(comp);
    if (mo < 0 || po < 0) return;
    const float maxt = *reinterpret_cast<float*>(static_cast<char*>(comp) + mo);
    const float powr = *reinterpret_cast<float*>(static_cast<char*>(comp) + po);
    if (!(maxt > 0.01f && maxt < 1.99f && powr > 0.f)) return;   // zeros before any check, 2 with nothing found
    ++seen.found;
    if (maxt > seen.maxt) return;
    seen.maxt = maxt;
    seen.powr = powr;
    void* const light = lo >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(comp) + lo) : nullptr;
    const int32_t to = light && R::IsLive(light) ? s_template.Of(light) : -1;
    void* const effect = to >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(light) + to) : nullptr;
    if (effect && R::IsLive(effect)) seen.glow = R::ToString(R::NameOf(effect));
}

// The held detector's own right click, which switches it on and off.
bool ClickHeldDetector(void* held, void* me) {
    ue_wrap::ParamFrame f(held ? R::FindDispatchFunctionCached(R::ClassOf(held), L"playerHandUse_RMB") : nullptr);
    return f.valid() && f.Set<void*>(L"player", me) && ue_wrap::Call(held, f);
}

// HOST: slot 1's detector's copy, told to switch on once: 1 when it stayed off, 0 when it went on, -1 not seen.
int g_copyOff = -1;

void TryCopy() {
    void* const copy = g_copyOff < 0 ? coop::hand_item::MirrorActorForSlot(1) : nullptr;
    if (!copy || R::ClassNameOf(copy) != L"prop_mdetect_C") return;
    void* const comp = ue_wrap::metal_detector::PlayerComponent(copy);
    const bool ran = comp && ue_wrap::metal_detector::SetActive(comp, true);
    const bool on = ue_wrap::metal_detector::IsActive(comp);
    g_copyOff = comp && !on ? 1 : 0;
    UE_LOGI("[DETECT] host: slot 1's detector's copy told to switch on (ran %d): on %d", ran ? 1 : 0, on ? 1 : 0);
    if (on) ue_wrap::metal_detector::SetActive(comp, false);
}

}  // namespace

void DetectStep(coop::net::Session& session, bool host, uint64_t t) {
    auto& reg = coop::players::Registry::Get();
    void* const me = reg.Local();
    if (!me) return;
    const ue_wrap::FVector gate{-37695.f, 69978.f, 6420.f};
    if (host) {
        static int s_step = 0;
        static uint64_t s_at = 0;
        if (s_step >= 2) TryCopy();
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
            ue_wrap::dirthole_item::Mound m;
            m.at = ue_wrap::FVector{a.X, a.Y, ground ? hit.point.Z - 30.f : gate.Z - 120.f};
            m.name = L"rock";
            m.time = 600.f;
            void* const item = ue_wrap::dirthole_item::Spawn(m);
            UE_LOGI("[DETECT] host: a buried item at (%.0f,%.0f,%.0f) (ground found %d): %d", m.at.X, m.at.Y, m.at.Z, ground ? 1 : 0,
                    item ? 1 : 0);
        } else if (s_step == 2 && t >= s_at + 80000u) {
            s_step = 3;
            const auto st = coop::detector_sync::Stats();
            UE_LOGI("[DETECT] host verdict %s -- slot 1's checks applied %u, its found ones shown %u, beeps %u, refused %u",
                    st.applied > 0 && st.shown > 0 ? "PASS" : "FAIL", st.applied, st.shown, st.beeps,
                    st.refusedReach + st.refusedRate);
            UE_LOGI("[DETECT] heard verdict %s -- slot 1's beeps heard from afar %u, its copy stays off %d",
                    st.beeps == 0 && g_copyOff == 1 ? "PASS" : "FAIL", st.beeps, g_copyOff);
            ArmDone();
        }
        return;
    }
    if (reg.LocalPeerId() != 1) return;
    static int s_step = 0;
    static uint64_t s_at = 0;
    static DetectorSeen s_worn, s_held;
    ue_wrap::FVector mine{};
    E::TryGetActorLocation(me, mine);
    if (s_step == 0) {
        const float dx = mine.X - gate.X, dy = mine.Y - gate.Y;
        if (dx * dx + dy * dy > 500.f * 500.f) return;
        s_step = 1;
        s_at = t;
        UE_LOGI("[DETECT] slot 1: at the gate (%.0f,%.0f,%.0f)", mine.X, mine.Y, mine.Z);
    }
    if (s_step >= 6) return;
    E::SetControlRotation(E::GetController(me), ue_wrap::FRotator{-45.f, 0.f, 0.f});
    void* const comp = ue_wrap::metal_detector::PlayerComponent(me);
    void* const hand = coop::hand_item::LocalHandActor();
    void* const held = hand && R::ClassNameOf(hand) == L"prop_mdetect_C" ? hand : nullptr;
    if (s_step == 1) {
        size_t here = 0;
        for (void* o : LiveOf(L"dirthole_item_C")) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(o, at) && std::fabs(at.X - gate.X - 400.f) < 50.f && std::fabs(at.Y - gate.Y) < 50.f) ++here;
        }
        if (!here && t < s_at + 30000u) return;
        s_step = 2;
        s_at = t;
        UE_LOGI("[DETECT] slot 1: the host's buried item stands in this world: %zu; its worn detector on (ok=%d)", here,
                comp && ue_wrap::metal_detector::SetActive(comp, true) ? 1 : 0);
    } else if (s_step == 2) {
        if (comp) WatchDetector(comp, s_worn);
        if (t < s_at + 8000u) return;
        if (comp) ue_wrap::metal_detector::SetActive(comp, false);
        s_step = 3;
        s_at = t;
        UE_LOGI("[DETECT] slot 1: a detector taken into the hand (ok=%d)",
                coop::dev::drill_hand::TakeIntoHandNow(L"mdetect", L"prop_mdetect_C") ? 1 : 0);
    } else if (s_step == 3) {
        if (!(held && t >= s_at + 2000u) && t < s_at + 15000u) return;
        s_step = 4;
        s_at = t;
        UE_LOGI("[DETECT] slot 1: the held detector switched on (held %d, ok=%d)", held ? 1 : 0, ClickHeldDetector(held, me) ? 1 : 0);
    } else if (s_step == 4) {
        // The held prop's own comp_metalDetector: the same field name as the player's.
        if (void* const hc = ue_wrap::metal_detector::PlayerComponent(held)) WatchDetector(hc, s_held);
        if (t < s_at + 8000u) return;
        ClickHeldDetector(held, me);
        s_step = 6;
        UE_LOGI("[DETECT] client verdict %s -- worn: found %d time(s), best strength %.2f, beep every %.2f s, light %ls; held: "
                "found %d time(s), best strength %.2f, beep every %.2f s, light %ls",
                s_worn.found && s_held.found ? "PASS" : "FAIL", s_worn.found, s_worn.powr, s_worn.maxt, s_worn.glow.c_str(),
                s_held.found, s_held.powr, s_held.maxt, s_held.glow.c_str());
    }
}

}  // namespace coop::dev::entity_probe::detail
