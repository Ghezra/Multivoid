// src/coop/dev/entity_probe_06.cpp -- part 6 of 19 of entity_probe (see coop/dev/entity_probe.h); its arms are told where
// each is defined. TEST-ONLY.

#include "entity_probe_detail.h"   // co-located private header

namespace coop::dev::entity_probe::detail {

UE_FACT_FN(kRowKrepDoTask, "dev.entity_probe", L"kerfurOmega_C", L"doTask", Declared);

UE_FACT_FN(kRowKrepMove, "dev.entity_probe", L"kerfurOmega_C", L"move", Declared);

UE_FACT_FN(kRowKrepToss, "dev.entity_probe", L"kerfurOmega_C", L"OnNotifyBegin_7AC3DD824D2A2EBB4E59308080CEAB45", Declared);

UE_FACT_FN(kRowKrepLoad, "dev.entity_probe", L"kerfurOmega_C", L"loadData", Declared);

UE_FACT_FN(kRowKrepDone, "dev.entity_probe", L"kerfurOmega_C", L"OnCompleted_66CE33D54AFADA773A1C96B1EFEE3284", Declared);

ue_wrap::script_gate::Verdict KrepPre(const ue_wrap::script_gate::Call& c) {
    const std::string from = c.callerFunction ? "move/doTask from " + [&] {
        const std::wstring w = R::ToString(R::NameOf(c.callerFunction));
        return std::string(w.begin(), w.end());
    }() : std::string("move/doTask from native/reflected");
    if (c.tag == 0x4B524501) { if (++g_krepTasks <= 40) { UE_LOGI("[KREP] doTask %s", from.c_str()); KrepLog("doTask", c.object); } }
    else if (c.tag == 0x4B524502) { if (++g_krepMoves <= 60) { UE_LOGI("[KREP] move %s", from.c_str()); KrepLog("move", c.object); } }
    else if (c.tag == 0x4B524505) { KrepLog("a disc toss notify", c.object); }
    else if (c.tag == 0x4B524504) {
        UE_LOGI("[KREP] loadData on %p, called from %ls", c.object,
                c.callerFunction ? R::ToString(R::NameOf(c.callerFunction)).c_str() : L"native/reflected");
        KrepLog("before loadData", c.object);
    }
    else if (c.tag == 0x4B524503) { if (++g_krepDone <= 40) KrepLog("montage completed (one read-write)", c.object); }
    return ue_wrap::script_gate::Verdict::Run;
}

void KrepStep(bool host, uint64_t t) {
    namespace sg = ue_wrap::script_gate;
    static bool s_watched = false;
    if (!s_watched) {
        s_watched = true;
        const bool ok = sg::WatchName(kRowKrepDoTask, 0x4B524501, &KrepPre, nullptr) &&
                        sg::WatchName(kRowKrepMove, 0x4B524502, &KrepPre, nullptr) &&
                        sg::WatchName(kRowKrepDone, 0x4B524503, &KrepPre, nullptr) &&
                        sg::WatchName(kRowKrepLoad, 0x4B524504, &KrepPre, nullptr) &&
                        sg::WatchName(kRowKrepToss, 0x4B524505, &KrepPre, nullptr);
        UE_LOGI("[KREP] watches %s", ok ? "taken" : "REFUSED");
    }
    sg::ResolvePendingNames();
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const int slot = coop::players::Registry::Get().LocalPeerId();
    ue_wrap::FVector mine{};
    E::TryGetActorLocation(me, mine);
    auto omega = [&]() -> void* {
        void* best = nullptr;
        float bestD = 1e12f;
        for (void* o : R::FindObjectsByClass(L"kerfurOmega_C")) {
            ue_wrap::FVector q{};
            if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q))
                continue;
            const float d = (q.X - mine.X) * (q.X - mine.X) + (q.Y - mine.Y) * (q.Y - mine.Y);
            if (d < bestD) { bestD = d; best = o; }
        }
        return best;
    };
    static void* s_disc = nullptr;
    auto take = [&](const char* who) {
        void* const cls = R::FindClass(L"prop_floppyDisc_R_C");
        void* disc = cls ? E::SpawnActor(cls, ue_wrap::FVector{mine.X + 60.f, mine.Y, mine.Z}) : nullptr;
        bool collected = false;
        const bool held = disc && E::CallMainPlayerHoldObject(me, disc, collected) && collected;
        s_disc = held ? disc : nullptr;
        UE_LOGI("[KREP] %s: a red disc into its hand (held=%d)", who, held ? 1 : 0);
    };
    auto press = [&](const char* who) {
        void* const o = omega();
        void* const hand = KrepField<void*>(me, L"holding_actor");
        void* const disc = hand && R::IsLive(hand) ? hand : (s_disc && R::IsLive(s_disc) ? s_disc : nullptr);
        const bool held = disc != nullptr;
        void* const fn = o ? R::FindFunction(R::ClassOf(o), L"actionName") : nullptr;
        std::wstring name = L"Get_reports";
        R::FString fs{name.data(), static_cast<int32_t>(name.size()) + 1, static_cast<int32_t>(name.size()) + 1};
        ue_wrap::ParamFrame pf(fn);
        bool ran = false;
        if (pf.valid() && held) {
            pf.Set<void*>(L"player", me);
            pf.Set<R::FString>(L"name", fs);
            ran = ue_wrap::Call(o, pf);
        }
        UE_LOGI("[KREP] %s: a red disc held=%d (readWrites %d), get_reports on the Omega %p ran=%d", who, held ? 1 : 0,
                disc ? KrepField<int32_t>(disc, L"readwrites") : -1, o, ran ? 1 : 0);
        if (o) KrepLog("after the press", o);
    };
    static int s_step = 0;
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        coop::dev::spawn_npc::SpawnKerfurOmega();
        UE_LOGI("[KREP] host: an Omega spawned");
    }
    // VOTVCOOP_KREP_WHO=client: slot 1 presses; else the host does.
    static const bool s_clientPress = coop::config::ReadEnv("VOTVCOOP_KREP_WHO") == "client";
    if (host && s_step == 1 && t >= 44000u && !s_clientPress) {
        s_step = 5;
        take("host");
    }
    if (host && s_step == 5 && t >= 50000u) {
        s_step = 2;
        press("host");
    }
    if (host && s_step == 1 && t >= 50000u && s_clientPress) s_step = 2;
    if (!host && slot == 1 && s_clientPress && s_step == 0 && t >= 55000u) {
        s_step = 1;
        take("slot 1");
    }
    if (!host && slot == 1 && s_step == 1 && t >= 65000u) {
        s_step = 2;
        // Beside the Omega first, within an arm's reach.
        if (void* o = omega()) {
            ue_wrap::FVector q{};
            E::TryGetActorLocation(o, q);
            E::SetActorLocation(me, ue_wrap::FVector{q.X + 120.f, q.Y, q.Z + 20.f});
            mine = {q.X + 120.f, q.Y, q.Z + 20.f};
        }
        press("slot 1");
    }
    // HOST: the Omega set down at each dish's target as its walk there begins, so the walk ends there at once (the rig's
    // walks to the dishes fail).
    if (host && (s_step == 2)) {
        static ue_wrap::FVector s_lastTarget{};
        for (void* o : R::FindObjectsByClass(L"kerfurOmega_C")) {
            if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__")) continue;
            // Done (the dishes read): beside slot 1, which it walks back to and tosses the disc at.
            if (KrepField<uint8_t>(o, L"state") == 0 && KrepField<bool>(o, L"gatheredFloppies") &&
                KrepField<bool>(o, L"hasFloppy")) {
                static uint64_t s_besideAt = 0;
                void* const body = [&]() -> void* {
                    coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(1);
                    return rp && rp->valid() ? rp->GetActor() : nullptr;
                }();
                ue_wrap::FVector b{};
                if (body && t >= s_besideAt && E::TryGetActorLocation(body, b)) {
                    s_besideAt = t + 6000u;
                    E::SetActorLocation(o, ue_wrap::FVector{b.X + 150.f, b.Y, b.Z + 30.f});
                    UE_LOGI("[KREP] host: the done Omega %p set down beside slot 1", o);
                }
                continue;
            }
            if (KrepField<uint8_t>(o, L"state") != 4 || !KrepField<bool>(o, L"hasFloppy")) continue;
            const ue_wrap::FVector tl = KrepField<ue_wrap::FVector>(o, L"targetloc");
            if ((tl.X == 0.f && tl.Y == 0.f) || (tl.X == s_lastTarget.X && tl.Y == s_lastTarget.Y)) continue;
            s_lastTarget = tl;
            E::SetActorLocation(o, ue_wrap::FVector{tl.X, tl.Y, tl.Z + 60.f});
            UE_LOGI("[KREP] host: the Omega %p set down at its dish target (%.0f,%.0f,%.0f)", o, tl.X, tl.Y, tl.Z);
        }
    }
    static uint64_t s_next = 0;
    if (t < 35000u || t > 245000u || t < s_next) return;
    s_next = t + 3000u;
    UE_LOGI("[KREP] %s t=%llu: doTask %u, move %u, completions %u", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), g_krepTasks.load(), g_krepMoves.load(), g_krepDone.load());
    if (void* o = omega()) KrepLog("now", o);
    for (const wchar_t* dc : {L"prop_floppyDisc_C", L"prop_floppyDisc_R_C", L"prop_floppyDisc_O_C", L"prop_floppyDisc_B_C"})
    for (void* d : R::FindObjectsByClass(dc)) {
        ue_wrap::FVector q{};
        if (!d || !R::IsLive(d) || R::NameStartsWith(R::NameOf(d), L"Default__") || !E::TryGetActorLocation(d, q)) continue;
        if ((q.X - mine.X) * (q.X - mine.X) + (q.Y - mine.Y) * (q.Y - mine.Y) > 1500.f * 1500.f) continue;
        UE_LOGI("[KREP] %s disc %p (%ls) within 15 m: readWrites %d, data %d", host ? "host" : "client", d,
                R::ClassNameOf(d).c_str(), KrepField<int32_t>(d, L"readwrites"), KrepArrayNum(d, L"data"));
    }
    if (host && t >= 240000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=dig: buried loot, digging and the metal detector. HOST 40 s: the underground spawner's own
// timer run twice. HOST 50 s and 88 s: a coal buried (a dirthole_item_C named coal) 2 m before slot 1's body; 44 s, slot 1 moved beside the nearest buried item, on the landscape. CLIENT slot
// 1, 60 s: a dig over the first coal, as its shovel digs one (dig_sync's drill door). Slot 1, 72 s: a shovel into its
// hand; 75 s: its own useShovel, looking down, as the right mouse button digs. Slot 1, 90 s: a metal detector into its
// hand; 92 s: switched on (its right mouse button), looking down before it; 120 s: switched off. Every peer, each 5 s
// from 35 s (`[DIG]`): the buried items, dirt holes and coals within 40 m of slot 1, and the detector counters.
bool DigMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "dig";
    return v;
}

void DigStep(coop::net::Session& session, bool host, uint64_t t) {
    namespace E = ue_wrap::engine;
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const int slot = coop::players::Registry::Get().LocalPeerId();
    ue_wrap::FVector mine{};
    E::TryGetActorLocation(me, mine);
    auto live = [](const wchar_t* cls, const ue_wrap::FVector& at, float within) {
        std::vector<void*> out;
        for (void* o : R::FindObjectsByClass(cls)) {
            ue_wrap::FVector p{};
            if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, p)) continue;
            if ((p.X - at.X) * (p.X - at.X) + (p.Y - at.Y) * (p.Y - at.Y) < within * within) out.push_back(o);
        }
        return out;
    };
    auto call = [](void* obj, const wchar_t* fn, void* player) {
        ue_wrap::ParamFrame f(obj ? R::FindDispatchFunctionCached(R::ClassOf(obj), fn) : nullptr);
        if (!f.valid()) return false;
        if (player && f.ParamOffset(L"player") >= 0) f.Set<void*>(L"player", player);
        return ue_wrap::Call(obj, f);
    };
    auto look = [&](float pitch) {
        ue_wrap::FRotator rot = E::GetControlRotation(E::GetController(me));
        rot.Pitch = pitch;
        E::SetControlRotation(E::GetController(me), rot);
    };
    // Slot 1 faced toward the nearest buried item, looking steeply down: the game's detector finds only an item past
    // its trace's hit along its own direction.
    auto faceBuried = [&]() {
        void* best = nullptr;
        float bestD = 1e12f;
        ue_wrap::FVector bestAt{};
        for (void* o : live(L"dirthole_item_C", mine, 2000.f)) {
            ue_wrap::FVector p{};
            E::TryGetActorLocation(o, p);
            const float d = (p.X - mine.X) * (p.X - mine.X) + (p.Y - mine.Y) * (p.Y - mine.Y);
            if (d < bestD) { bestD = d; best = o; bestAt = p; }
        }
        ue_wrap::FRotator rot = E::GetControlRotation(E::GetController(me));
        if (best) rot.Yaw = std::atan2(bestAt.Y - mine.Y, bestAt.X - mine.X) * 180.f / 3.14159265f;
        rot.Pitch = -75.f;
        E::SetControlRotation(E::GetController(me), rot);
    };
    // HOST: a coal buried 2 m past slot 1's spot (+X of it), at the ground of the spawner's item it was moved beside.
    static ue_wrap::FVector s_spot{};
    static bool s_haveSpot = false;
    auto bury = [&]() -> void* {
        if (!s_haveSpot) return nullptr;
        ue_wrap::FVector at{s_spot.X + 450.f, s_spot.Y, s_spot.Z};
        void* const cls = CR::ResolveClass(L"dirthole_item_C", CR::AnyFamily(), CR::Load::Immediate).cls;
        void* const item = cls ? E::BeginDeferredSpawn(cls, at, {}) : nullptr;
        if (!item) return nullptr;
        const int32_t on = R::FindPropertyOffset(R::ClassOf(item), L"name");
        if (on >= 0) *reinterpret_cast<R::FName*>(static_cast<char*>(item) + on) = ue_wrap::fname_utils::StringToFName(L"coal");
        E::FinishDeferredSpawn(item, at, {});
        UE_LOGI("[DIG] host: a coal buried at (%.0f,%.0f,%.0f): %p", at.X, at.Y, at.Z, item);
        return item;
    };
    static int s_step = 0;
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        int ran = 0;
        for (void* sp : R::FindObjectsByClass(L"undergroundGarbageSpawner_C"))
            if (sp && R::IsLive(sp) && !R::NameStartsWith(R::NameOf(sp), L"Default__"))
                for (int i = 0; i < 2; ++i) ran += call(sp, L"Timer", nullptr) ? 1 : 0;
        UE_LOGI("[DIG] host: the underground spawner's timer run %d times", ran);
    }
    // HOST 44 s: slot 1 beside the nearest buried item the spawner laid, outdoors on the landscape.
    if (host && s_step == 1 && t >= 44000u && t < 50000u) {
        static bool s_moved = false;
        if (!s_moved) {
            s_moved = true;
            void* hole = nullptr;
            float bestD = 1e12f;
            for (void* o : live(L"dirthole_item_C", mine, 20000.f)) {
                ue_wrap::FVector p{};
                E::TryGetActorLocation(o, p);
                if (p.X == 0.f && p.Y == 0.f) continue;
                const float d = (p.X - mine.X) * (p.X - mine.X) + (p.Y - mine.Y) * (p.Y - mine.Y);
                if (d < bestD) { bestD = d; hole = o; }
            }
            ue_wrap::FVector h{};
            if (hole && E::TryGetActorLocation(hole, h)) {
                s_spot = h;
                s_haveSpot = true;
                const bool moved = coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{h.X + 250.f, h.Y, h.Z + 800.f},
                                                                      ue_wrap::FRotator{});
                UE_LOGI("[DIG] host: slot 1 moved beside the buried item at (%.0f,%.0f,%.0f) (ok=%d)", h.X, h.Y,
                        h.Z, moved ? 1 : 0);
            }
        }
    }
    if (host && s_step == 1 && t >= 50000u) {
        s_step = 2;
        bury();
    }
    if (host && s_step == 2 && t >= 88000u) {
        s_step = 3;
        bury();
    }
    if (!host && slot == 1) {
        if (s_step == 0 && t >= 60000u) {
            s_step = 1;
            void* best = nullptr;
            float bestD = 1e12f;
            ue_wrap::FVector bestAt{};
            for (void* o : live(L"dirthole_item_C", mine, 600.f)) {
                ue_wrap::FVector p{};
                E::TryGetActorLocation(o, p);
                const float d = (p.X - mine.X) * (p.X - mine.X) + (p.Y - mine.Y) * (p.Y - mine.Y);
                if (d < bestD) { bestD = d; best = o; bestAt = p; }
            }
            if (best) coop::dig_sync::DigForDrill(bestAt, {}, 0);
            UE_LOGI("[DIG] slot 1: dug over the buried item %p at (%.0f,%.0f,%.0f)", best, bestAt.X, bestAt.Y, bestAt.Z);
        }
        if (s_step == 1 && t >= 72000u) {
            s_step = 2;
            UE_LOGI("[DIG] slot 1: a shovel into its hand (ok=%d)",
                    coop::dev::drill_hand::TakeIntoHandNow(L"shovel", L"prop_shovel_C") ? 1 : 0);
        }
        if (s_step == 2 && t >= 75000u) {
            s_step = 3;
            look(-55.f);
            UE_LOGI("[DIG] slot 1: its own useShovel (ran=%d)", call(me, L"useShovel", nullptr) ? 1 : 0);
        }
        if (s_step == 3 && t >= 90000u) {
            s_step = 4;
            UE_LOGI("[DIG] slot 1: a metal detector into its hand (ok=%d)",
                    coop::dev::drill_hand::TakeIntoHandNow(L"mdetect", L"prop_mdetect_C") ? 1 : 0);
        }
        if ((s_step == 4 && t >= 92000u) || (s_step == 5 && t >= 120000u)) {
            ++s_step;
            faceBuried();
            UE_LOGI("[DIG] slot 1: its detector switched (ran=%d)",
                    call(coop::hand_item::LocalHandActor(), L"playerHandUse_RMB", me) ? 1 : 0);
        }
        if (s_step == 5) faceBuried();
    }
    static uint64_t s_next = 0;
    if (t < 35000u || t > 155000u || t < s_next) return;
    s_next = t + 5000u;
    // Counted around slot 1, where the digging is.
    ue_wrap::FVector centre = mine;
    if (slot != 1) {
        coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(1);
        void* const b = rp && rp->valid() ? rp->GetActor() : nullptr;
        if (b) E::TryGetActorLocation(b, centre);
    }
    const size_t buried = live(L"dirthole_item_C", centre, 4000.f).size();
    const size_t holes = live(L"dirthole_C", centre, 4000.f).size();
    const size_t coals = live(L"prop_coal_C", centre, 4000.f).size();
    UE_LOGI("[DIG] %s t=%llu: within 40 m of slot 1: buried %zu, holes %zu, coals %zu",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), buried, holes, coals);
    // Slot 1's detector: its hit, its direction and the nearest buried item, with the game's own facing test.
    if (!host && slot == 1 && s_step == 5) {
        void* const hand = coop::hand_item::LocalHandActor();
        for (void* comp : R::FindObjectsByClass(L"comp_metalDetector_C")) {
            if (!comp || !R::IsLive(comp) || R::OuterOf(comp) != hand) continue;
            const int32_t oh = R::FindPropertyOffset(R::ClassOf(comp), L"hitloc");
            const ue_wrap::FVector hit = oh >= 0 ? *reinterpret_cast<ue_wrap::FVector*>(static_cast<char*>(comp) + oh)
                                                 : ue_wrap::FVector{};
            ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(comp), L"getVector"));
            ue_wrap::FVector dir{};
            if (f.valid() && ue_wrap::Call(comp, f)) dir = f.Get<ue_wrap::FVector>(L"vector");
            float bestD = 1e12f, dot = 0.f;
            ue_wrap::FVector at{};
            for (void* o : live(L"dirthole_item_C", hit, 2500.f)) {
                ue_wrap::FVector q{};
                E::TryGetActorLocation(o, q);
                const float dx = q.X - hit.X, dy = q.Y - hit.Y, dz = q.Z - hit.Z;
                const float d = std::sqrt(dx * dx + dy * dy + dz * dz);
                if (d < bestD && d > 0.f) { bestD = d; at = q; dot = (dir.X * dx + dir.Y * dy + dir.Z * dz) / d; }
            }
            UE_LOGI("[DIG] slot 1 detector: hit (%.0f,%.0f,%.0f), direction (%.2f,%.2f,%.2f); nearest buried (%.0f,%.0f,%.0f) "
                    "%.0f cm, facing %.2f", hit.X, hit.Y, hit.Z, dir.X, dir.Y, dir.Z, at.X, at.Y, at.Z, bestD, dot);
            break;
        }
    }
    if (host && t >= 150000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=craft: the workbench's crafting. HOST 40 s: a workbench 1.2 m before it (each peer uses the bench nearest its player); 46 s and 76 s, a coal
// (prop_coal_C) dropped onto it. CLIENT slot 1, 60 s: its copy's own Update, then its craftItem with the first craft it
// offers (coalToSmall: the coal into four coal pieces), as the crafting menu's pick runs it. HOST 90 s: the same on its
// own copy. Every peer, each 5 s from 35 s (`[CRAFT]`): the coals and coal pieces within 4 m of the bench.
bool CraftMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "craft";
    return v;
}

void CraftStep(bool host, uint64_t t) {
    namespace E = ue_wrap::engine;
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const int slot = coop::players::Registry::Get().LocalPeerId();
    auto around = [](const wchar_t* cls, const ue_wrap::FVector& at) {
        int n = 0;
        for (void* o : R::FindObjectsByClass(cls)) {
            ue_wrap::FVector p{};
            if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, p)) continue;
            if ((p.X - at.X) * (p.X - at.X) + (p.Y - at.Y) * (p.Y - at.Y) + (p.Z - at.Z) * (p.Z - at.Z) < 400.f * 400.f) ++n;
        }
        return n;
    };
    auto spawn = [&](const wchar_t* cls, const ue_wrap::FVector& at) -> void* {
        void* const c = CR::ResolveClass(cls, CR::AnyFamily(), CR::Load::Immediate).cls;
        return c ? E::SpawnActor(c, at) : nullptr;
    };
    // The bench's own Update, then its craftItem with the first craft it offers.
    auto craft = [&](void* bench) -> std::wstring {
        ue_wrap::ParamFrame u(bench ? R::FindDispatchFunctionCached(R::ClassOf(bench), L"Update") : nullptr);
        if (!u.valid() || !ue_wrap::Call(bench, u)) return L"(no update)";
        const int32_t off = R::FindPropertyOffset(R::ClassOf(bench), L"objectCrafts");
        if (off < 0) return L"(no objectCrafts)";
        struct Str {
            const wchar_t* data;
            int32_t num, max;
        };
        struct Arr {
            const Str* data;
            int32_t num, max;
        };
        const Arr a = *reinterpret_cast<const Arr*>(static_cast<const char*>(bench) + off);
        if (a.num <= 0 || !a.data || !a.data[0].data) return L"(nothing to craft)";
        const std::wstring pick(a.data[0].data);
        ue_wrap::ParamFrame c(R::FindDispatchFunctionCached(R::ClassOf(bench), L"craftItem"));
        const bool ran = c.valid() && ue_wrap::field_io::WriteFStringField(c.data(), c.ParamOffset(L"result"), pick) &&
                         ue_wrap::Call(bench, c);
        return pick + (ran ? L" (ran)" : L" (did not run)");
    };
    static int s_step = 0;
    static ue_wrap::FVector s_benchAt{};
    // The bench nearest this player (every player stands at the host's place): the save may hold others.
    ue_wrap::FVector mine{};
    E::TryGetActorLocation(me, mine);
    void* bench = nullptr;
    float bestD = 600.f * 600.f;
    for (void* o : R::FindObjectsByClass(L"prop_workbench_C")) {
        ue_wrap::FVector p{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, p)) continue;
        const float d = (p.X - mine.X) * (p.X - mine.X) + (p.Y - mine.Y) * (p.Y - mine.Y);
        if (d < bestD) { bestD = d; bench = o; }
    }
    if (bench) E::TryGetActorLocation(bench, s_benchAt);
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        const float yaw = E::GetCameraRotation().Yaw * 3.14159265f / 180.f;
        void* const b = spawn(L"prop_workbench_C", {at.X + 120.f * std::cos(yaw), at.Y + 120.f * std::sin(yaw), at.Z - 60.f});
        UE_LOGI("[CRAFT] host: a workbench %p", b);
    }
    if (host && (s_step == 1 || s_step == 3) && t >= (s_step == 1 ? 46000u : 76000u) && bench) {
        ++s_step;
        UE_LOGI("[CRAFT] host: the bench %ls at (%.0f,%.0f,%.0f)", R::ToString(R::NameOf(bench)).c_str(), s_benchAt.X,
                s_benchAt.Y, s_benchAt.Z);
        UE_LOGI("[CRAFT] host: a coal dropped onto the bench %p", spawn(L"prop_coal_C", {s_benchAt.X, s_benchAt.Y, s_benchAt.Z + 140.f}));
    }
    if (!host && slot == 1 && s_step == 0 && t >= 60000u && bench) {
        UE_LOGI("[CRAFT] slot 1: the bench %ls at (%.0f,%.0f,%.0f)", R::ToString(R::NameOf(bench)).c_str(), s_benchAt.X,
                s_benchAt.Y, s_benchAt.Z);
        s_step = 1;
        UE_LOGI("[CRAFT] slot 1: crafted %ls", craft(bench).c_str());
    }
    if (host && s_step == 2 && t >= 60000u) s_step = 3;
    if (host && s_step == 4 && t >= 90000u && bench) {
        s_step = 5;
        UE_LOGI("[CRAFT] host: crafted %ls", craft(bench).c_str());
    }
    static uint64_t s_next = 0;
    if (t < 35000u || t > 130000u || t < s_next) return;
    s_next = t + 5000u;
    // Whether this save has learned the two coal recipes, and the craft sounds played here at a bench.
    auto knows = [](const wchar_t* recipe) {
        void* const save = ue_wrap::economy::SaveSlotPtr();
        const int32_t off = save ? R::FindPropertyOffset(R::ClassOf(save), L"crafts") : -1;
        if (off < 0) return -1;
        struct Arr {
            const R::FName* data;
            int32_t num, max;
        };
        const Arr a = *reinterpret_cast<const Arr*>(static_cast<const char*>(save) + off);
        for (int32_t i = 0; a.data && i < a.num; ++i)
            if (R::ToString(a.data[i]) == recipe) return 1;
        return 0;
    };
    UE_LOGI("[CRAFT] %s t=%llu: bench %d; within 4 m: coal %d, coal pieces %d; learned coalToSmall %d coalToBig %d; "
            "sounds at a bench %u, 2D refused %u", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u),
            bench ? 1 : 0, around(L"prop_coal_C", s_benchAt), around(L"prop_coal_s_C", s_benchAt), knows(L"coalToSmall"),
            knows(L"coalToBig"), coop::craft_sync::SoundsPlayed(), coop::craft_sync::SoundsRefused());
    if (host && t >= 125000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=whiteboard: a whiteboard's strokes on every peer. HOST 40 s: the world's first board, or one
// spawned 2.2 m before it; 46 s, turned until its view traces onto the board. A stroke is the game's own: the drawer
// aims at the board, its surface's initDraw(true, a pen), a sweep of its view across the board while the surface's tick
// draws, then the board's Release, as the mouse's release runs it. Slot 1 strokes at 60 s, the host at 80 s; slot 1
// holds a 25 s stroke from 95 s while the host strokes at 112 s, so the host's picture reaches slot 1 mid stroke. Every
// peer, each 5 s from 35 s (`[BOARD]`): the board's key, its picture's length, whether it is drawn on, and the lane's
// sent and applied counts.
bool BoardMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "whiteboard";
    return v;
}

void BoardStep(bool host, uint64_t t) {
    namespace E = ue_wrap::engine;
    namespace WB = ue_wrap::whiteboard;
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const int slot = coop::players::Registry::Get().LocalPeerId();
    auto board = []() -> void* {
        for (void* o : R::FindObjectsByClass(L"prop_whiteboard_C"))
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) return o;
        return nullptr;
    };
    auto aim = [&](void* b, float dyaw, float dpitch) {
        ue_wrap::FVector at{};
        void* const surf = WB::SurfaceOf(b);
        if (!surf || !E::TryGetActorLocation(surf, at)) return;
        ue_wrap::FRotator rot = coop::director::LookAt(E::GetCameraLocation(), at);
        rot.Yaw += dyaw;
        rot.Pitch += dpitch;
        E::SetControlRotation(E::GetController(me), rot);
    };
    auto hits = [&](void* b) {
        void* const surf = WB::SurfaceOf(b);
        ue_wrap::ParamFrame f(surf ? R::FindDispatchFunctionCached(R::ClassOf(surf), L"lineTrace") : nullptr);
        return f.valid() && ue_wrap::Call(surf, f) && f.Get<bool>(L"ReturnValue");
    };
    static void* s_pen = nullptr;
    auto begin = [&](void* b) {
        if (!s_pen || !R::IsLive(s_pen)) {
            void* const cls = CR::ResolveClass(L"prop_wbPen_R_C", CR::AnyFamily(), CR::Load::Immediate).cls;
            ue_wrap::FVector at{};
            E::TryGetActorLocation(me, at);
            s_pen = cls ? E::SpawnActor(cls, {at.X, at.Y, at.Z + 300.f}) : nullptr;
        }
        void* const surf = WB::SurfaceOf(b);
        ue_wrap::ParamFrame f(surf ? R::FindDispatchFunctionCached(R::ClassOf(surf), L"initDraw") : nullptr);
        return s_pen && f.valid() && f.Set<bool>(L"active", true) && f.Set<void*>(L"pen", s_pen) && ue_wrap::Call(surf, f);
    };
    auto end = [&](void* b) {
        ue_wrap::ParamFrame f(b ? R::FindDispatchFunctionCached(R::ClassOf(b), L"Release") : nullptr);
        return f.valid() && f.Set<bool>(L"pressed", false) && ue_wrap::Call(b, f);
    };
    static int s_step = 0;
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        void* b = board();
        if (!b) {
            ue_wrap::FVector at{};
            E::TryGetActorLocation(me, at);
            const float yaw = E::GetCameraRotation().Yaw;
            const float rad = yaw * 3.14159265f / 180.f;
            void* const cls = CR::ResolveClass(L"prop_whiteboard_C", CR::AnyFamily(), CR::Load::Immediate).cls;
            b = cls ? E::SpawnActor(cls, {at.X + 220.f * std::cos(rad), at.Y + 220.f * std::sin(rad), at.Z + 40.f}) : nullptr;
            if (b) E::SetActorRotation(b, ue_wrap::FRotator{0.f, yaw + 180.f, 0.f});
        }
        UE_LOGI("[BOARD] host: board %p", b);
    }
    // HOST 44 s on: aim at the board, and a second later read whether the view traces onto it (the camera follows the
    // aim a frame later); a board that does not face it is turned a quarter, up to three times.
    if (host && s_step >= 1 && s_step <= 8 && t >= 44000u + 1000u * static_cast<uint64_t>(s_step - 1)) {
        void* const b = board();
        if ((s_step & 1) == 1) {
            aim(b, 0.f, 0.f);
        } else if (hits(b)) {
            UE_LOGI("[BOARD] host: the view traces onto the board (after %d turn(s))", s_step / 2 - 1);
            s_step = 9;
        } else if (b) {
            ue_wrap::FRotator r{};
            E::TryGetActorRotation(b, r);
            E::SetActorRotation(b, ue_wrap::FRotator{r.Pitch, r.Yaw + 90.f, r.Roll});
            if (s_step == 8) UE_LOGI("[BOARD] host: the view never traced onto the board");
        }
        if (s_step != 9) ++s_step;
    }
    // The strokes: who (0 the host, 1 slot 1), start and length in ms.
    struct Stroke { int who; uint64_t at, len; };
    static const Stroke kStrokes[] = {{1, 60000, 1200}, {0, 80000, 1200}, {1, 95000, 25000}, {0, 112000, 1200}};
    static int s_state[4] = {};   // 0 not begun, 1 drawing, 2 released
    for (int i = 0; i < 4; ++i) {
        const Stroke& k = kStrokes[i];
        if ((k.who == 0) != host || (k.who == 1 && slot != 1)) continue;
        void* const b = board();
        if (!b) continue;
        const float pitch = -4.f + 2.f * static_cast<float>(i);
        if (s_state[i] == 0 && t >= k.at) {
            s_state[i] = 1;
            aim(b, -10.f, pitch);
            const bool began = begin(b);
            UE_LOGI("[BOARD] %s: stroke %d begins (initDraw=%d, traces=%d)", host ? "host" : "slot 1", i, began ? 1 : 0,
                    hits(b) ? 1 : 0);
        } else if (s_state[i] == 1 && t < k.at + k.len) {
            aim(b, -10.f + 20.f * static_cast<float>(t - k.at) / static_cast<float>(k.len), pitch);
        } else if (s_state[i] == 1) {
            s_state[i] = 2;
            const bool ran = end(b);
            UE_LOGI("[BOARD] %s: stroke %d released (ran=%d), picture %zu", host ? "host" : "slot 1", i, ran ? 1 : 0,
                    WB::PictureOf(WB::SurfaceOf(b)).size());
        }
    }
    static uint64_t s_next = 0;
    if (t < 35000u || t > 165000u || t < s_next) return;
    s_next = t + 5000u;
    void* const b = board();
    void* const surf = WB::SurfaceOf(b);
    UE_LOGI("[BOARD] %s t=%llu: board key %016llx picture %zu active %d; lane sent %llu applied %llu", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), static_cast<unsigned long long>(WB::KeyOf(b)),
            surf ? WB::PictureOf(surf).size() : static_cast<size_t>(0), surf && WB::IsActive(surf) ? 1 : 0,
            static_cast<unsigned long long>(coop::whiteboard_sync::SentCount()),
            static_cast<unsigned long long>(coop::whiteboard_sync::AppliedCount()));
    if (host && t >= 160000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=hosefaucet: a faucet and a hose a client lays where the host never held a coil. CLIENT slot 1,
// 50 s: a faucet 1.5 m before it, as a faucet kit's use leaves one; 55 s: a hose from it, laying (its tick on), as the
// coil's first use starts one; 58 s: the hose finished along three points from the faucet to 4 m past it, as the coil's
// second use finishes it. Slot 1, 95 s: the faucet's own action 7, as its radial menu takes it up. Every peer, each 5 s
// from 35 s (`[HOSE]`): whether the hose class is loaded, every faucet's key and every hose's key, laying and faucet.
bool HoseFaucetMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "hosefaucet";
    return v;
}

}  // namespace coop::dev::entity_probe::detail
