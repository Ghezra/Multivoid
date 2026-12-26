// src/coop/dev/entity_probe_crate.cpp -- part of entity_probe (see coop/dev/entity_probe.h): the crateshake arm. TEST-ONLY.

#include "entity_probe_detail.h"   // co-located private header

#include "coop/dev/drill_chat.h"
#include "coop/player/puppet_drive.h"
#include "coop/props/prop_rest_park.h"
#include "coop/props/remote_prop.h"
#include "drive_drill_verbs.h"
#include "coop/cheats/item_catalog.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/fname_utils.h"
#include "ue_wrap/world/world_singleton.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace coop::dev::entity_probe::detail {
namespace DC = coop::dev::drill_chat;

// VOTVCOOP_ENTITY_PROBE=crateshake: issue 98's heap of items a client disturbs. HOST, once slot 1 lives, every 45 s from
// t = 50 s: thirty metal scraps dropped tangled on each other 2 m before slot 1's puppet, and one more beside slot 1
// (the word "spare <eid>"). Slot 1, 8 s after it sees them: the spare into its hand, a turn to the heap, a throw at it
// (the word "c drop <round>"). From that word each peer follows every scrap for 20 s; one still moving (over 10 cm of path)
// from 6 s on is a mover. Slot 1 says its count; the host logs both, each scrap's place at the end (eid keyed, for the
// offset), and after three rounds `rig: VERDICT crateshake`: PASS when no round had a mover on either peer, nor a scrap on
// slot 1 whose path from 6 s on passes the host's worst by kGuestLateCm (its copy moving alone: the host's row is over). The
// game throws straight down at times and misses the heap: a round whose scraps moved under kStruckCm on the host is no
// round, and a run with none that struck is INVALID. Run at 200 ms (VOTVCOOP_NET_FAKELAG_MS=100 on every peer). Red:
// client_park_rest off, where the copies jostle each other after their Ends (up to 24 cm of path in 4 rounds of 12, against
// 1.5 cm with it on), so a red run may need a second; copy_lock_off too (18.7 cm).
bool CrateShakeMode() {
    return ArmIs("crateshake");
}

namespace {

constexpr int kRounds = 3, kDiscs = 30;

// One scrap at `where`, spawned as the game's item list does it (its row of the generic prop), as the spawn cheat does.
void* SpawnScrap(const ue_wrap::FVector& where) {
    static bool s_logged = false;
    std::wstring canonical;
    if (coop::cheats::item_catalog::Resolve("scrap_metal", canonical) != coop::cheats::item_catalog::Lookup::Found)
        canonical = L"scrap_metal";
    void* const gm = ue_wrap::world_singleton::Gamemode();
    void* const fn = gm ? R::FindFunction(R::ClassOf(gm), L"spawnPropThroughGamemode") : nullptr;
    ue_wrap::ParamFrame f(fn);
    const R::FName row = ue_wrap::fname_utils::StringToFName(canonical);
    const ue_wrap::FTransform xform = ue_wrap::MakeTransform(where);
    void* actor = nullptr;
    if (fn && f.valid() && f.SetRaw(L"prop", &row, sizeof(row)) && f.SetRaw(L"InputPin", &xform, sizeof(xform)) &&
        f.Set<int32_t>(L"Amount", 1) && ue_wrap::Call(gm, f))
        actor = f.Get<void*>(L"actor ");
    if (!s_logged) {
        s_logged = true;
        UE_LOGI("[CRATE] scrap '%ls' spawns as %ls", canonical.c_str(),
                actor ? R::ToString(R::NameOf(R::ClassOf(actor))).c_str() : L"NOTHING");
    }
    return actor && R::IsLive(actor) ? actor : nullptr;
}

constexpr uint64_t kFirstMs = 50000, kEveryMs = 45000, kWatchMs = 20000, kLateMs = 6000;
constexpr float kMoverCm = 10.f;
constexpr float kGuestLateCm = 2.f;
constexpr float kStruckCm = 20.f;

std::vector<void*> Live(const wchar_t* cls) {
    std::vector<void*> out;
    for (void* o : R::FindObjectsByClass(cls))
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) out.push_back(o);
    return out;
}

struct Track {
    void* a = nullptr;
    ue_wrap::FVector last{};
    float late = 0.f, all = 0.f;
};

// One peer's follow of a round's discs from the drop word.
struct Watch {
    uint64_t from = 0;
    std::vector<Track> discs;
    float sec[20] = {};
    void Start(uint64_t t, const std::vector<void*>& ds) {
        from = t;
        discs.clear();
        for (float& s : sec) s = 0.f;
        for (void* d : ds) {
            Track k;
            k.a = d;
            if (!d || !R::IsLive(d)) continue;   // the spare: the take into the hand destroyed it
            E::TryGetActorLocation(d, k.last);
            discs.push_back(k);
        }
    }
    void Step(uint64_t t) {
        const uint64_t in = t - from;
        for (Track& k : discs) {
            ue_wrap::FVector p{};
            if (!R::IsLive(k.a) || !E::TryGetActorLocation(k.a, p)) continue;
            const float dx = p.X - k.last.X, dy = p.Y - k.last.Y, dz = p.Z - k.last.Z;
            const float d = std::sqrt(dx * dx + dy * dy + dz * dz);
            k.last = p;
            if (d < 0.2f) continue;
            k.all += d;
            if (in >= kLateMs) k.late += d;
            if (in < kWatchMs) sec[in / 1000u] += d;
        }
    }
    int Movers(float* worst) const {
        int n = 0;
        *worst = 0.f;
        for (const Track& k : discs) {
            if (k.late > kMoverCm) ++n;
            if (k.late > *worst) *worst = k.late;
        }
        return n;
    }
    // The path of all in the first three seconds: whether the throw struck.
    float Struck() const { return sec[0] + sec[1] + sec[2]; }
    void Log(const char* who, int round) const {
        std::string line;
        char b[24];
        for (float s : sec) {
            std::snprintf(b, sizeof b, " %.0f", s);
            line += b;
        }
        UE_LOGI("[CRATE] %s round %d per-second path cm:%s", who, round, line.c_str());
        for (const Track& k : discs)
            UE_LOGI("[CRATE] %s round %d pos eid=%u %.1f %.1f %.1f late %.1f all %.1f", who, round,
                    coop::element::Registry::Get().EidForActor(k.a), k.last.X, k.last.Y, k.last.Z, k.late, k.all);
    }
};

std::vector<void*> g_made;
Watch g_watch;
std::string g_spareWord;   // said once the spare has its eid

void HostStep(coop::net::Session& session, uint64_t t) {
    static int s_spawned = 0, s_judged = 0, s_bad = 0, s_struck = 0;
    static bool s_watching = false, s_done = false;
    if (s_done) return;
    if (s_watching) {
        g_watch.Step(t);
        if (t - g_watch.from < kWatchMs) return;
        std::string rest;
        char key[40];
        std::snprintf(key, sizeof key, "[CRATE] c round %d movers ", s_judged + 1);
        if (!DC::SeenRestOf(key, &rest)) return;   // slot 1's count, its own 20 s after the same word
        float worst = 0.f;
        const int mine = g_watch.Movers(&worst);
        const int theirs = std::atoi(rest.c_str());
        g_watch.Log("h", s_judged + 1);
        UE_LOGI("[CRATE] round %d: host movers %d (worst %.1f cm late), client movers %d (%s) (park %d)", s_judged + 1, mine,
                worst, theirs, rest.c_str(), coop::prop_rest_park::FlagSet() ? 1 : 0);
        const size_t w = rest.find("worst ");
        const float guest = w == std::string::npos ? 0.f : static_cast<float>(std::atof(rest.c_str() + w + 6));
        if (mine > 0 || theirs > 0 || guest > worst + kGuestLateCm) ++s_bad;
        if (g_watch.Struck() >= kStruckCm) ++s_struck;
        ++s_judged;
        s_watching = false;
        if (s_judged == kRounds) {
            s_done = true;
            UE_LOGI("rig: VERDICT crateshake %s -- %d of %d rounds had a scrap still moving 6 s after the let-go, the throw struck in %d "
                    "(park %d)", s_bad ? "FAIL" : s_struck ? "PASS" : "INVALID", s_bad, kRounds, s_struck, coop::prop_rest_park::FlagSet() ? 1 : 0);
            ArmDone();
        }
        return;
    }
    if (!g_spareWord.empty() && g_made.size() > static_cast<size_t>(kDiscs)) {   // the spare's word once it has an eid
        uint32_t eid = coop::element::Registry::Get().EidForActor(g_made.back());
        static uint64_t s_since = 0;   // no eid in 3 s: the word says 0, and slot 1 takes the scrap nearest it
        if (!s_since) s_since = t;
        if ((eid && eid != 0xFFFFFFFFu) || t > s_since + 3000u) {
            s_since = 0;
            if (eid == 0xFFFFFFFFu) eid = 0;
            g_spareWord = "[CRATE] spare r" + std::to_string(s_spawned) + " " + std::to_string(eid);
            DC::Say(g_spareWord);
            UE_LOGI("%s said", g_spareWord.c_str());
            g_spareWord.clear();
        }
    }
    if (s_judged < s_spawned) {   // this round's drop word
        char key[32];
        std::snprintf(key, sizeof key, "[CRATE] c drop %d", s_spawned);
        if (!DC::SeenHas(key)) return;
        g_watch.Start(t, g_made);
        s_watching = true;
        return;
    }
    if (s_spawned >= kRounds || !session.IsSlotWorldReady(1)) return;
    if (t < kFirstMs + static_cast<uint64_t>(s_spawned) * kEveryMs) return;
    for (void* o : g_made)
        if (R::IsLive(o)) E::DestroyActor(o);
    g_made.clear();
    void* const puppet = coop::puppet_drive::Puppet(1).GetActor();
    ue_wrap::FVector at{};
    if (!puppet || !E::TryGetActorLocation(puppet, at)) return;
    const ue_wrap::FVector f = E::GetActorForwardVector(puppet);
    const ue_wrap::FVector side{-f.Y, f.X, 0.f};
    const ue_wrap::FVector c{at.X + f.X * 200.f, at.Y + f.Y * 200.f, at.Z};
    for (int k = 0; k < kDiscs; ++k) {   // a 3 x 3 layer every 25 cm, each turned off the one below, so they tangle
        const int i = k % 9, layer = k / 9;
        const float fo = static_cast<float>(i / 3 - 1) * 14.f + layer * 5.f, so = static_cast<float>(i % 3 - 1) * 14.f - layer * 4.f;
        const float z = c.Z + 10.f + static_cast<float>(layer) * 25.f;
        if (void* b = SpawnScrap(ue_wrap::FVector{c.X + f.X * fo + side.X * so, c.Y + f.Y * fo + side.Y * so, z}))
            g_made.push_back(b);
    }
    if (void* spare = SpawnScrap(ue_wrap::FVector{at.X + side.X * 60.f, at.Y + side.Y * 60.f, at.Z})) {
        g_made.push_back(spare);
        char line[48];
        std::snprintf(line, sizeof line, "[CRATE] spare %u", coop::element::Registry::Get().EidForActor(spare));
        g_spareWord = line;
    }
    ++s_spawned;
    UE_LOGI("[CRATE] host: round %d, %zu scrap(s) before slot 1 (park %d)", s_spawned, g_made.size(),
            coop::prop_rest_park::FlagSet() ? 1 : 0);
}

void ClientStep(void* me, uint64_t t) {
    static int s_step = 0, s_round = 0;
    static uint64_t s_at = 0;
    static std::string s_lastSpare;
    static void* s_spare = nullptr;
    static std::vector<void*> s_heap;
    if (s_round >= kRounds) return;
    if (s_step == 0) {   // this round's spare word, its heap, then 8 s to rest
        std::string rest;
        if (!DC::SeenRestOf("[CRATE] spare ", &rest) || rest == s_lastSpare) return;
        const size_t sp = rest.find(' ');
        s_spare = sp == std::string::npos ? nullptr
                  : coop::remote_prop::ResolveLiveActorByEid(static_cast<uint32_t>(std::strtoul(rest.c_str() + sp + 1, nullptr, 10)));
        if (!s_spare) {   // no copy by that eid here: the nearest generic prop within 1.5 m
            ue_wrap::FVector mine{};
            E::TryGetActorLocation(me, mine);
            float best = 150.f * 150.f;
            for (void* o : Live(L"prop_C")) {
                ue_wrap::FVector p{};
                if (!E::TryGetActorLocation(o, p)) continue;
                const float d = (p.X - mine.X) * (p.X - mine.X) + (p.Y - mine.Y) * (p.Y - mine.Y);
                if (d < best) { best = d; s_spare = o; }
            }
        }
        UE_LOGI("[CRATE] client: word 'spare %s', the spare %s", rest.c_str(), s_spare ? "found" : "NOT found");
        if (!s_spare) return;
        s_lastSpare = rest;
        s_at = t;
        s_step = 1;
        return;
    }
    if (s_step == 1) {
        if (t < s_at + 8000u) return;
        ue_wrap::FVector sp{};
        E::TryGetActorLocation(s_spare, sp);
        s_heap.clear();
        const std::wstring cls = R::ToString(R::NameOf(R::ClassOf(s_spare)));
        for (void* o : Live(cls.c_str())) {   // the round's heap: the spare's kind within 3.5 m of it
            ue_wrap::FVector p{};
            if (o == s_spare || !E::TryGetActorLocation(o, p) || std::fabs(p.Z - sp.Z) > 150.f) continue;
            if ((p.X - sp.X) * (p.X - sp.X) + (p.Y - sp.Y) * (p.Y - sp.Y) < 350.f * 350.f) s_heap.push_back(o);
        }
        const bool asked = coop::dev::drive_drill_verbs::Hold(me, s_spare);
        UE_LOGI("[CRATE] client round %d: the spare asked into the hand (%d here), %zu scrap(s) near", s_round + 1,
                asked ? 1 : 0, s_heap.size());
        s_at = t;
        s_step = 2;
        return;
    }
    if (s_step == 2) {   // 2 s for the host's answer, then the turn to the heap's middle
        if (t < s_at + 2000u) return;
        ue_wrap::FVector mid{};
        int n = 0;
        ue_wrap::FVector mine{};
        E::TryGetActorLocation(me, mine);
        for (void* o : s_heap) {
            ue_wrap::FVector p{};
            if (!E::TryGetActorLocation(o, p)) continue;
            const float d = std::sqrt((p.X - mine.X) * (p.X - mine.X) + (p.Y - mine.Y) * (p.Y - mine.Y));
            if (d > 400.f) continue;
            mid.X += p.X; mid.Y += p.Y; mid.Z += p.Z;
            ++n;
        }
        if (n) {
            mid.X /= n; mid.Y /= n; mid.Z /= n;
            if (void* ctl = E::GetController(me)) E::SetControlRotation(ctl, coop::director::LookAt(E::GetCameraLocation(), mid));
        }
        s_at = t;
        s_step = 3;
        return;
    }
    if (s_step == 3) {   // a beat for the turn, then the throw and the word
        if (t < s_at + 300u) return;
        const bool thrown = coop::dev::drive_drill_verbs::Throw(me);
        UE_LOGI("[CRATE] client round %d: throw ran %d, in the hand %d", s_round + 1, thrown ? 1 : 0,
                coop::director::Grabbing(me) == s_spare ? 1 : 0);
        char line[32];
        std::snprintf(line, sizeof line, "[CRATE] c drop %d", s_round + 1);
        DC::Say(line);
        std::vector<void*> all = s_heap;
        all.push_back(s_spare);
        g_watch.Start(t, all);
        s_step = 4;
        return;
    }
    if (s_step == 4) {
        g_watch.Step(t);
        if (t - g_watch.from < kWatchMs) return;
        float worst = 0.f;
        const int n = g_watch.Movers(&worst);
        g_watch.Log("c", s_round + 1);
        char line[96];
        std::snprintf(line, sizeof line, "[CRATE] c round %d movers %d worst %.1f", s_round + 1, n, worst);
        DC::Say(line);
        ++s_round;
        s_step = 0;
    }
}

}  // namespace

void CrateShakeStep(coop::net::Session& session, bool host, uint64_t t) {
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
