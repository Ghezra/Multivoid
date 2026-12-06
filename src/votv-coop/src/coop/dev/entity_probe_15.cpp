// src/coop/dev/entity_probe_15.cpp -- part 15 of 19 of entity_probe (see coop/dev/entity_probe.h); its arms are told where
// each is defined. TEST-ONLY.

#include "entity_probe_detail.h"   // co-located private header

namespace coop::dev::entity_probe::detail {

void Births2Step(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    const auto spot = [&]() { return ue_wrap::FVector{s_base.X + 300.f, s_base.Y, s_base.Z + 30.f}; };
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        E::TryGetActorLocation(me, s_base);
        s_have = true;
        UE_LOGI("[BIRTHS2] host: laid a snowball (ok=%d)", SpawnStamped(L"prop_snowballRoll_C", spot()) ? 1 : 0);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_base.X + 150.f, s_base.Y, s_base.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid())
            if (E::TryGetActorLocation(hp->GetActor(), s_base)) s_have = WireNearest(L"prop_snowballRoll_C", spot()) != nullptr;
    if (!s_have) return;
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        const auto take = [&](const wchar_t* cls) {
            const std::wstring row = RowOfClass(cls);
            return !row.empty() && coop::dev::drill_hand::TakeIntoHandNow(row.c_str(), cls);
        };
        if (s_did == 0 && t >= 66000u) {
            s_did = 1;
            UE_LOGI("[BIRTHS2] slot 1: a garbage gun into its hand (ok=%d)", take(L"prop_garbageGun_C") ? 1 : 0);
        }
        if (s_did == 1 && t >= 68000u) {
            s_did = 2;
            UE_LOGI("[BIRTHS2] slot 1: its garbage gun's LMB (ran=%d)",
                    CallPlayer(coop::hand_item::LocalHandActor(), L"playerHandUse_LMB", me) ? 1 : 0);
        }
        if (s_did == 2 && t >= 72000u) {
            s_did = 3;
            UE_LOGI("[BIRTHS2] slot 1: a star spawner into its hand (ok=%d)", take(L"prop_ceilingstarsspawn_C") ? 1 : 0);
        }
        if (s_did == 3 && t >= 74000u) {
            s_did = 4;
            UE_LOGI("[BIRTHS2] slot 1: its star spawner's LMB (ran=%d)",
                    CallPlayer(coop::hand_item::LocalHandActor(), L"playerHandUse_LMB", me) ? 1 : 0);
        }
        if (s_did == 4 && t >= 78000u) {
            s_did = 5;
            void* const ball = WireNearest(L"prop_snowballRoll_C", spot());
            UE_LOGI("[BIRTHS2] slot 1: its snowman of the snowball (ran=%d)",
                    ball && ue_wrap::prop_use::CallActionOptionIndex(ball, me, nullptr, {}, 4, nullptr) ? 1 : 0);
        }
        if (s_did == 5 && t >= 100000u) {
            s_did = 6;
            UE_LOGI("[BIRTHS2] slot 1: a garbage gun into its hand again (ok=%d)", take(L"prop_garbageGun_C") ? 1 : 0);
        }
        if (s_did == 6 && t >= 102000u) {
            s_did = 7;
            UE_LOGI("[BIRTHS2] slot 1: its garbage gun's second LMB (ran=%d)",
                    CallPlayer(coop::hand_item::LocalHandActor(), L"playerHandUse_LMB", me) ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 116000u || t < s_report) return;
    s_report = t + 3000u;
    int clumps = 0;
    for (void* o : R::FindObjectsByClass(L"prop_garbageClump_C")) {
        ue_wrap::FVector q{};
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") && E::TryGetActorLocation(o, q) &&
            (q.X - s_base.X) * (q.X - s_base.X) + (q.Y - s_base.Y) * (q.Y - s_base.Y) < 3000.f * 3000.f)
            ++clumps;
    }
    UE_LOGI("[BIRTHS2] %s t=%llu: clumps %d | stars %d | snowballs %d | snowmen %d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), clumps,
            GroupACount(L"ceilingstars_C", s_base), GroupACount(L"prop_snowballRoll_C", s_base), GroupACount(L"snowman_C", s_base));
    if (host && t >= 112000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=states: a gas tank's fill, a glowstick's colour and a wind machine's wind. HOST 60 s: a gas tank,
// a colourable glowstick and a wind machine 3 m before it, 1 m apart, slot 1 sent 1.5 m before them; 62 s its tank's fuel set
// to 500. Slot 1: 66 s a gas can into its hand, 68 s its fill from the tank; 72 s the glowstick's colour picked red; 76 s
// the wind machine's colour picked (0.8, 0.6, 0). Every peer, each 3 s from 62 s (`[STATES]`): the tank's fuel, the
// glowstick's hsv and the world's wind.
bool StatesMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "states";
    return v;
}

bool StatesPick(void* a, float r, float g, float b) {
    void* const fn = a ? R::FindDispatchFunctionCached(R::ClassOf(a), L"intComs_applyColor") : nullptr;
    ue_wrap::ParamFrame f(fn);
    const float color[4] = {r, g, b, 1.f};
    return fn && f.valid() && f.SetRaw(L"color", color, sizeof(color)) && ue_wrap::Call(a, f);
}

float StatesFloat(void* a, const wchar_t* field) {
    const int32_t off = a ? R::FindPropertyOffset(R::ClassOf(a), field) : -1;
    return off >= 0 ? *reinterpret_cast<const float*>(static_cast<const char*>(a) + off) : -1.f;
}

void* StatesObj(void* a, const wchar_t* field) {
    const int32_t off = a ? R::FindPropertyOffset(R::ClassOf(a), field) : -1;
    return off >= 0 ? *reinterpret_cast<void* const*>(static_cast<const char*>(a) + off) : nullptr;
}

void StatesStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    const auto spot = [&](int k) { return ue_wrap::FVector{s_base.X + 300.f, s_base.Y + 100.f * static_cast<float>(k), s_base.Z + 30.f}; };
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        E::TryGetActorLocation(me, s_base);
        s_have = true;
        const int a = SpawnStamped(L"prop_firetankGastank_C", spot(0)) ? 1 : 0;
        const int b = SpawnStamped(L"prop_glowstick_col_C", spot(1)) ? 1 : 0;
        const int c = SpawnStamped(L"prop_winder_C", spot(2)) ? 1 : 0;
        UE_LOGI("[STATES] host: laid a gas tank (ok=%d), a glowstick (ok=%d) and a wind machine (ok=%d)", a, b, c);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_base.X + 150.f, s_base.Y, s_base.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (host && s_step == 1 && t >= 62000u) {
        s_step = 2;
        void* const tank = WireNearest(L"prop_firetankGastank_C", spot(0));
        const int32_t off = tank ? R::FindPropertyOffset(R::ClassOf(tank), L"fuel") : -1;
        if (off >= 0) *reinterpret_cast<float*>(static_cast<char*>(tank) + off) = 500.f;
        UE_LOGI("[STATES] host: its tank's fuel set to 500 (ok=%d)", off >= 0 ? 1 : 0);
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid())
            if (E::TryGetActorLocation(hp->GetActor(), s_base)) s_have = WireNearest(L"prop_winder_C", spot(2)) != nullptr;
    if (!s_have) return;
    void* const tank = WireNearest(L"prop_firetankGastank_C", spot(0));
    void* const glow = WireNearest(L"prop_glowstick_col_C", spot(1));
    void* const wind = WireNearest(L"prop_winder_C", spot(2));
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        if (s_did == 0 && t >= 66000u) {
            s_did = 1;
            const std::wstring row = RowOfClass(L"prop_gascan_C");
            const float none = 0.f;
            UE_LOGI("[STATES] slot 1: a gas can into its hand (ok=%d)",
                    !row.empty() && coop::dev::drill_hand::TakeIntoHandNow(row.c_str(), L"prop_gascan_C", &none) ? 1 : 0);
        }
        if (s_did == 1 && t >= 68000u) {
            s_did = 2;
            ue_wrap::FVector at{};
            E::TryGetActorLocation(tank, at);
            const bool ran = tank && ue_wrap::prop_use::CallPlayerUsedOn(tank, me, E::RootComponentOf(tank), at, nullptr,
                                                                         coop::hand_item::LocalHandActor(), R::FName{});
            UE_LOGI("[STATES] slot 1: its fill from the tank (ran=%d, its tank's fuel now %.1f)", ran ? 1 : 0, StatesFloat(tank, L"fuel"));
        }
        if (s_did == 2 && t >= 72000u) {
            s_did = 3;
            UE_LOGI("[STATES] slot 1: the glowstick picked red (ran=%d)", StatesPick(glow, 1.f, 0.f, 0.f) ? 1 : 0);
        }
        if (s_did == 3 && t >= 76000u) {
            s_did = 4;
            UE_LOGI("[STATES] slot 1: the wind machine picked (0.8, 0.6, 0) (ran=%d)", StatesPick(wind, 0.8f, 0.6f, 0.f) ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 100000u || t < s_report) return;
    s_report = t + 3000u;
    const int32_t ho = glow ? R::FindPropertyOffset(R::ClassOf(glow), L"hsv") : -1;
    const float* const hsv = ho >= 0 ? reinterpret_cast<const float*>(static_cast<const char*>(glow) + ho) : nullptr;
    void* const dw = StatesObj(StatesObj(wind, L"gamemode"), L"directionalWind");
    UE_LOGI("[STATES] %s t=%llu: tank fuel %.1f | glow hsv (%.1f, %.2f, %.2f) | wind strength %.2f speed %.2f", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), StatesFloat(tank, L"fuel"), hsv ? hsv[0] : -1.f, hsv ? hsv[1] : -1.f,
            hsv ? hsv[2] : -1.f, StatesFloat(dw, L"windStrength_total"), StatesFloat(dw, L"windSpeed_total"));
    if (host && t >= 94000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=tools2: a cookinator's shot, a party demon's hit and a server breaker. HOST 60 s: a raw patty and a
// party demon 3 m before it, 1 m apart, slot 1 sent 1.5 m before them; 86 s slot 1 sent 1.5 m from the nearest server box.
// Slot 1: 66 s a cookinator into its hand, 68 s its shot at the patty; 72 s its hit of the demon (addDamage 10); 94 s a
// server breaker into its hand, 96 s its look set on the box and its right use.
// Every peer, each 3 s from 62 s (`[TOOLS2]`): the food at the patty's place, the demon's flame and the box's broken flag.
bool Tools2Mode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "tools2";
    return v;
}

void* Tools2NearestOf(const wchar_t* cls, const ue_wrap::FVector& at, float within) {
    void* best = nullptr;
    float bd = within * within;
    for (void* o : R::FindObjectsByClass(cls)) {
        ue_wrap::FVector q{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
        const float d = (q.X - at.X) * (q.X - at.X) + (q.Y - at.Y) * (q.Y - at.Y) + (q.Z - at.Z) * (q.Z - at.Z);
        if (d < bd) {
            bd = d;
            best = o;
        }
    }
    return best;
}

void Tools2Step(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    const auto spot = [&](int k) { return ue_wrap::FVector{s_base.X + 300.f, s_base.Y + 100.f * static_cast<float>(k), s_base.Z + 30.f}; };
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        E::TryGetActorLocation(me, s_base);
        s_have = true;
        const int a = SpawnStamped(L"prop_cookingFood_rawPatty_C", spot(0)) ? 1 : 0;
        const int b = SpawnStamped(L"prop_partydemon_C", spot(1)) ? 1 : 0;
        UE_LOGI("[TOOLS2] host: laid a raw patty (ok=%d) and a party demon (ok=%d)", a, b);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_base.X + 150.f, s_base.Y, s_base.Z + 20.f}, ue_wrap::FRotator{});
    }
    static void* s_box = nullptr;
    if (s_have && !s_box) s_box = Tools2NearestOf(L"serverBox_C", s_base, 1.0e6f);
    if (host && s_step == 1 && t >= 86000u) {
        s_step = 2;
        ue_wrap::FVector at{};
        const bool ok = s_box && E::TryGetActorLocation(s_box, at) &&
                        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 150.f, at.Y, at.Z + 20.f}, ue_wrap::FRotator{});
        UE_LOGI("[TOOLS2] host: slot 1 sent 1.5 m from the nearest server box (ok=%d)", ok ? 1 : 0);
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid())
            if (E::TryGetActorLocation(hp->GetActor(), s_base)) s_have = WireNearest(L"prop_partydemon_C", spot(1)) != nullptr;
    if (!s_have) return;
    void* const demon = WireNearest(L"prop_partydemon_C", spot(1));
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        const auto take = [&](const wchar_t* cls) {
            const std::wstring row = RowOfClass(cls);
            return !row.empty() && coop::dev::drill_hand::TakeIntoHandNow(row.c_str(), cls);
        };
        if (s_did == 0 && t >= 66000u) {
            s_did = 1;
            UE_LOGI("[TOOLS2] slot 1: a cookinator into its hand (ok=%d)", take(L"prop_cookinator_C") ? 1 : 0);
        }
        if (s_did == 1 && t >= 68000u) {
            s_did = 2;
            void* const gun = coop::hand_item::LocalHandActor();
            void* const patty = Tools2NearestOf(L"prop_cookingFood_rawPatty_C", spot(0), 150.f);
            ue_wrap::FVector at{};
            E::TryGetActorLocation(patty, at);
            void* const fn = gun ? R::FindDispatchFunctionCached(R::ClassOf(gun), L"fired") : nullptr;
            ue_wrap::ParamFrame f(fn);
            const bool ran = fn && f.valid() && patty &&
                             ue_wrap::hit_result::Write(f, L"hit", patty, E::RootComponentOf(patty), at) && ue_wrap::Call(gun, f);
            UE_LOGI("[TOOLS2] slot 1: its cookinator's shot at the patty (ran=%d)", ran ? 1 : 0);
        }
        if (s_did == 2 && t >= 72000u) {
            s_did = 3;
            void* const fn = demon ? R::FindDispatchFunctionCached(R::ClassOf(demon), L"addDamage") : nullptr;
            ue_wrap::ParamFrame f(fn);
            const bool ran = fn && f.valid() && f.Set<float>(L"damage", 10.f) && ue_wrap::Call(demon, f);
            UE_LOGI("[TOOLS2] slot 1: its hit of the party demon (ran=%d)", ran ? 1 : 0);
        }
        if (s_did == 3 && t >= 94000u) {
            s_did = 4;
            ue_wrap::FVector at{};
            E::TryGetActorLocation(s_box, at);
            const bool held = take(L"prop_serverBreaker_C");
            const bool look = s_box && ue_wrap::hit_result::WriteField(me, L"hitResult", s_box, E::RootComponentOf(s_box), at);
            UE_LOGI("[TOOLS2] slot 1: a server breaker into its hand (ok=%d), its look on the box (ok=%d)", held ? 1 : 0, look ? 1 : 0);
        }
        if (s_did == 4 && t >= 96000u) {
            s_did = 5;
            ue_wrap::FVector at{};
            E::TryGetActorLocation(s_box, at);
            const bool look = s_box && ue_wrap::hit_result::WriteField(me, L"hitResult", s_box, E::RootComponentOf(s_box), at);
            UE_LOGI("[TOOLS2] slot 1: its server breaker's right use, its look on the box again (ok=%d) (ran=%d)", look ? 1 : 0,
                    CallPlayer(coop::hand_item::LocalHandActor(), L"playerHandUse_RMB", me) ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 116000u || t < s_report) return;
    s_report = t + 3000u;
    void* const food = Tools2NearestOf(L"prop_food_C", spot(0), 150.f);
    ue_wrap::prop::FireState fire{};
    ue_wrap::prop::ReadPropFire(demon, fire);
    UE_LOGI("[TOOLS2] %s t=%llu: food %ls | demon burning %d | box broken %d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), food ? R::ToString(R::NameOf(R::ClassOf(food))).c_str() : L"none",
            fire.burning ? 1 : 0, s_box && ue_wrap::serverbox::ReadIsBroken(s_box) ? 1 : 0);
    if (host && t >= 112000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=bowls: an open container's glue of what lies in it. HOST 60 s: a large bowl 3 m before it, slot 1
// sent 1.5 m before it; 64 s a raw patty laid in the bowl; 72 s the bowl moved 1 m aside on the host's copy. Slot 1: 80 s a
// physgun into its hand, 82 s its pickup set to the bowl, 84 s the bowl moved 1 m along x on its copy, 94 s its pickup cleared.
// Every peer, each 3 s from 62 s (`[BOWLS]`): the bowl's and the patty's places and whether the patty is attached.
bool BowlsMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "bowls";
    return v;
}

void BowlsStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    const auto spot = [&]() { return ue_wrap::FVector{s_base.X + 300.f, s_base.Y, s_base.Z + 10.f}; };
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        E::TryGetActorLocation(me, s_base);
        s_have = true;
        const ue_wrap::FVector at = spot();
        const int a = SpawnStamped(L"prop_openContainer_bowl_L_C", at) ? 1 : 0;
        UE_LOGI("[BOWLS] host: laid a bowl (ok=%d)", a);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_base.X + 150.f, s_base.Y, s_base.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid())
            if (E::TryGetActorLocation(hp->GetActor(), s_base))
                s_have = Tools2NearestOf(L"prop_openContainer_bowl_L_C", spot(), 400.f) != nullptr;
    if (!s_have) return;
    static void* s_bowl = nullptr;
    static void* s_patty = nullptr;
    if (!s_bowl || !R::IsLive(s_bowl)) s_bowl = Tools2NearestOf(L"prop_openContainer_bowl_L_C", spot(), 600.f);
    if (!s_patty || !R::IsLive(s_patty)) s_patty = Tools2NearestOf(L"prop_cookingFood_rawPatty_C", spot(), 600.f);
    if (host && s_step == 1 && t >= 64000u) {
        s_step = 2;
        ue_wrap::FVector at{};
        const bool ok = s_bowl && E::TryGetActorLocation(s_bowl, at) &&
                        SpawnStamped(L"prop_cookingFood_rawPatty_C", ue_wrap::FVector{at.X, at.Y, at.Z + 8.f});
        UE_LOGI("[BOWLS] host: laid a patty in the bowl (ok=%d)", ok ? 1 : 0);
    }
    if (host && s_step == 2 && t >= 72000u) {
        s_step = 3;
        ue_wrap::FVector at{};
        const bool ok = s_bowl && E::TryGetActorLocation(s_bowl, at) && E::SetActorLocation(s_bowl, ue_wrap::FVector{at.X, at.Y + 100.f, at.Z + 5.f});
        UE_LOGI("[BOWLS] host: the bowl moved 1 m aside (ok=%d)", ok ? 1 : 0);
    }
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        void* const gun = coop::hand_item::LocalHandActor();
        const int32_t po = gun ? R::FindPropertyOffset(R::ClassOf(gun), L"objectPickup") : -1;
        if (s_did == 0 && t >= 80000u) {
            s_did = 1;
            UE_LOGI("[BOWLS] slot 1: a physgun into its hand (ok=%d)",
                    coop::dev::drill_hand::TakeIntoHandNow(L"physgun", L"prop_physgun_C") ? 1 : 0);
        }
        if (s_did == 1 && t >= 82000u) {
            s_did = 2;
            if (po >= 0) *reinterpret_cast<void**>(static_cast<char*>(gun) + po) = s_bowl;
            UE_LOGI("[BOWLS] slot 1: its pickup set to the bowl (ok=%d)", po >= 0 && s_bowl ? 1 : 0);
        }
        if (s_did == 2 && t >= 84000u) {
            s_did = 3;
            ue_wrap::FVector at{};
            const bool ok = s_bowl && E::TryGetActorLocation(s_bowl, at) && E::SetActorLocation(s_bowl, ue_wrap::FVector{at.X + 100.f, at.Y, at.Z + 2.f});
            UE_LOGI("[BOWLS] slot 1: the bowl moved 1 m on along x on its copy (ok=%d)", ok ? 1 : 0);
        }
        if (s_did == 3 && t >= 94000u) {
            s_did = 4;
            if (po >= 0) *reinterpret_cast<void**>(static_cast<char*>(gun) + po) = nullptr;
            UE_LOGI("[BOWLS] slot 1: its pickup cleared");
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 110000u || t < s_report) return;
    s_report = t + 3000u;
    ue_wrap::FVector a{}, b{};
    E::TryGetActorLocation(s_bowl, a);
    E::TryGetActorLocation(s_patty, b);
    void* parent = nullptr;
    const bool glued = s_patty && R::IsLive(s_patty) && E::GetAttachParentActor(s_patty, parent) && parent != nullptr;
    UE_LOGI("[BOWLS] %s t=%llu: bowl (%.0f, %.0f, %.0f) | patty (%.0f, %.0f, %.0f) glued %d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), a.X, a.Y, a.Z, b.X, b.Y, b.Z, glued ? 1 : 0);
    if (host && t >= 106000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=misc: a yogurt's open, a librarian's light, the car keys' alarm and a gas bottle's spill. HOST 60 s:
// a yogurt, a librarian and a gas bottle 3 m before it, 1 m apart, slot 1 sent 1.5 m before them; 80 s its gas bottle's
// break (its `broken`); 92 s its car's alarm. Slot 1: 66 s its open of the yogurt (action 4); 70 s its light of the
// librarian (attemptIgnite); 86 s its car's alarm. Every peer, each 3 s from 62 s (`[MISC]`): the yogurt's open, cap and
// uses, the librarian's light and seconds.
bool MiscMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "misc";
    return v;
}

void MiscStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    const auto spot = [&](int k) { return ue_wrap::FVector{s_base.X + 300.f, s_base.Y + 100.f * static_cast<float>(k), s_base.Z + 30.f}; };
    const auto run0 = [](void* a, const wchar_t* fn) {
        ue_wrap::ParamFrame f(a ? R::FindDispatchFunctionCached(R::ClassOf(a), fn) : nullptr);
        return f.valid() && ue_wrap::Call(a, f);
    };
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        E::TryGetActorLocation(me, s_base);
        s_have = true;
        const int a = SpawnStamped(L"prop_arirGamerYogur_C", spot(0)) ? 1 : 0;
        const int b = SpawnStamped(L"prop_librarian_C", spot(1)) ? 1 : 0;
        const int c = SpawnStamped(L"prop_gasBottle_C", spot(2)) ? 1 : 0;
        UE_LOGI("[MISC] host: laid a yogurt (ok=%d), a librarian (ok=%d) and a gas bottle (ok=%d)", a, b, c);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_base.X + 150.f, s_base.Y, s_base.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid())
            if (E::TryGetActorLocation(hp->GetActor(), s_base)) s_have = WireNearest(L"prop_librarian_C", spot(1)) != nullptr;
    if (!s_have) return;
    void* const yog = WireNearest(L"prop_arirGamerYogur_C", spot(0));
    void* const lib = WireNearest(L"prop_librarian_C", spot(1));
    if (host && s_step == 1 && t >= 80000u) {
        s_step = 2;
        void* const gas = WireNearest(L"prop_gasBottle_C", spot(2));
        UE_LOGI("[MISC] host: its gas bottle's break (ran=%d)", run0(gas, L"broken") ? 1 : 0);
    }
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        if (s_did == 0 && t >= 66000u) {
            s_did = 1;
            UE_LOGI("[MISC] slot 1: its open of the yogurt (ran=%d)",
                    yog && ue_wrap::prop_use::CallActionOptionIndex(yog, me, nullptr, {}, 4, nullptr) ? 1 : 0);
        }
        if (s_did == 1 && t >= 70000u) {
            s_did = 2;
            UE_LOGI("[MISC] slot 1: its light of the librarian (ran=%d)", run0(lib, L"attemptIgnite") ? 1 : 0);
        }
        if (s_did == 2 && t >= 86000u) {
            s_did = 3;
            void* car = nullptr;
            for (void* g : R::FindObjectsByClass(L"mainGamemode_C")) {
                const int32_t off = g && R::IsLive(g) ? R::FindPropertyOffset(R::ClassOf(g), L"car") : -1;
                if (off >= 0 && !R::NameStartsWith(R::NameOf(g), L"Default__")) car = *reinterpret_cast<void**>(static_cast<char*>(g) + off);
            }
            UE_LOGI("[MISC] slot 1: its car's alarm (ran=%d)", car && run0(car, L"alarm") ? 1 : 0);
        }
    }
    if (host && s_step == 2 && t >= 92000u) {
        s_step = 3;
        void* car = nullptr;
        for (void* g : R::FindObjectsByClass(L"mainGamemode_C")) {
            const int32_t off = g && R::IsLive(g) ? R::FindPropertyOffset(R::ClassOf(g), L"car") : -1;
            if (off >= 0 && !R::NameStartsWith(R::NameOf(g), L"Default__")) car = *reinterpret_cast<void**>(static_cast<char*>(g) + off);
        }
        UE_LOGI("[MISC] host: its car's alarm (ran=%d)", car && run0(car, L"alarm") ? 1 : 0);
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 100000u || t < s_report) return;
    s_report = t + 3000u;
    const auto i32 = [](void* a, const wchar_t* f) {
        const int32_t off = a ? R::FindPropertyOffset(R::ClassOf(a), f) : -1;
        return off >= 0 ? *reinterpret_cast<const int32_t*>(static_cast<const char*>(a) + off) : -1;
    };
    const auto b8 = [](void* a, const wchar_t* f) {
        const int32_t off = a ? R::FindPropertyOffset(R::ClassOf(a), f) : -1;
        return off >= 0 ? static_cast<int>(*(static_cast<const uint8_t*>(a) + off)) : -1;
    };
    UE_LOGI("[MISC] %s t=%llu: yogurt open %d cap %d uses %d | librarian lig %d secs %d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), b8(yog, L"open"), b8(yog, L"cap"), i32(yog, L"uses"), b8(lib, L"lig"),
            i32(lib, L"secs"));
    if (host && t >= 96000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=guns: a zero-g gun's and a disintegrator's shot at a shared box. HOST 60 s: two boxes 3 m before it,
// 1 m apart, slot 1 sent 1.5 m before them. Slot 1: 66 s a zero-g gun into its hand, 68 s its look on the first box, 69 s
// its shot; 76 s a disintegrator into its hand, 78 s its look on the second box, 79 s its shot. Every peer, each 2 s from
// 62 s (`[GUNS]`): the first box's height and whether a zero-g component is on it, and whether the second box stands.
bool GunsMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "guns";
    return v;
}

void GunsStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    const auto spot = [&](int k) { return ue_wrap::FVector{s_base.X + 300.f, s_base.Y + 100.f * static_cast<float>(k), s_base.Z + 30.f}; };
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        E::TryGetActorLocation(me, s_base);
        s_have = true;
        const int a = SpawnStamped(L"prop_box_C", spot(0)) ? 1 : 0;
        const int b = SpawnStamped(L"prop_box_C", spot(1)) ? 1 : 0;
        UE_LOGI("[GUNS] host: laid two boxes (ok=%d, %d)", a, b);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_base.X + 150.f, s_base.Y, s_base.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid())
            if (E::TryGetActorLocation(hp->GetActor(), s_base)) s_have = Tools2NearestOf(L"prop_box_C", spot(1), 150.f) != nullptr;
    if (!s_have) return;
    static void* s_a = nullptr;
    static void* s_b = nullptr;
    if (!s_a) s_a = Tools2NearestOf(L"prop_box_C", spot(0), 80.f);
    if (!s_b) s_b = Tools2NearestOf(L"prop_box_C", spot(1), 80.f);
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        const auto take = [&](const wchar_t* cls) {
            const std::wstring row = RowOfClass(cls);
            return !row.empty() && coop::dev::drill_hand::TakeIntoHandNow(row.c_str(), cls);
        };
        const auto look = [&](void* at) {
            ue_wrap::FVector eye{}, to{};
            const bool ok = at && R::IsLive(at) && E::ReadMainPlayerCameraLocation(me, eye) && E::TryGetActorLocation(at, to);
            if (ok) E::SetControlRotation(E::GetController(me), coop::director::LookAt(eye, to));
            return ok;
        };
        static const uint64_t kAt[] = {66000u, 68000u, 69000u, 76000u, 78000u, 79000u};
        if (s_did < 6 && t >= kAt[s_did]) {
            const int k = s_did++;
            if (k == 0) UE_LOGI("[GUNS] slot 1: a zero-g gun into its hand (ok=%d)", take(L"prop_zerogun_C") ? 1 : 0);
            if (k == 1) UE_LOGI("[GUNS] slot 1: its look on the first box (ok=%d)", look(s_a) ? 1 : 0);
            if (k == 2 || k == 5)
                UE_LOGI("[GUNS] slot 1: its shot (ran=%d)", CallPlayer(coop::hand_item::LocalHandActor(), L"playerHandUse_LMB", me) ? 1 : 0);
            if (k == 3) UE_LOGI("[GUNS] slot 1: a disintegrator into its hand (ok=%d)", take(L"prop_arirDisint_C") ? 1 : 0);
            if (k == 4) UE_LOGI("[GUNS] slot 1: its look on the second box (ok=%d)", look(s_b) ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 100000u || t < s_report) return;
    s_report = t + 2000u;
    ue_wrap::FVector a{};
    const bool aLive = s_a && R::IsLive(s_a) && E::TryGetActorLocation(s_a, a);
    int zerog = 0;
    for (void* c : R::FindObjectsByClass(L"comp_zerog_C"))
        if (c && R::IsLive(c) && R::OuterOf(c) == s_a) ++zerog;
    UE_LOGI("[GUNS] %s t=%llu: first box z %.0f (live %d) zero-g %d | second box live %d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), a.Z, aLive ? 1 : 0, zerog, s_b && R::IsLive(s_b) ? 1 : 0);
    if (host && t >= 96000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=stars: a star spawner's ceiling stars. Slot 1: 66 s itself moved 1.5 m from the nearest server box,
// 68 s a star spawner into its hand, 70 s its look set on the box and its left use. Every peer, each 3 s from 62 s
// (`[STARS]`): the ceiling stars within 4 m of that box.
bool StarsMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "stars";
    return v;
}

void StarsStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static void* s_box = nullptr;
    static ue_wrap::FVector s_at{};
    if (!s_box) {
        ue_wrap::FVector base{};
        if (!E::TryGetActorLocation(me, base)) return;
        s_box = Tools2NearestOf(L"serverBox_C", base, 1.0e6f);
        if (!s_box || !E::TryGetActorLocation(s_box, s_at)) return;
    }
    if (host && t >= 60000u) {
        static bool s_sent = false;
        if (!s_sent) {
            s_sent = true;
            UE_LOGI("[STARS] host: slot 1 sent 1.5 m from the nearest server box (ok=%d)",
                    coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_at.X + 150.f, s_at.Y, s_at.Z + 20.f}, ue_wrap::FRotator{}) ? 1 : 0);
        }
    }
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        if (s_did == 0 && t >= 68000u) {
            s_did = 1;
            const std::wstring row = RowOfClass(L"prop_ceilingstarsspawn_C");
            UE_LOGI("[STARS] slot 1: a star spawner into its hand (ok=%d)",
                    !row.empty() && coop::dev::drill_hand::TakeIntoHandNow(row.c_str(), L"prop_ceilingstarsspawn_C") ? 1 : 0);
        }
        if (s_did == 1 && t >= 70000u) {
            s_did = 2;
            const bool look = ue_wrap::hit_result::WriteField(me, L"hitResult", s_box, E::RootComponentOf(s_box),
                                                              ue_wrap::FVector{s_at.X, s_at.Y, s_at.Z + 40.f});
            UE_LOGI("[STARS] slot 1: its look on the box (ok=%d) and its left use (ran=%d)", look ? 1 : 0,
                    CallPlayer(coop::hand_item::LocalHandActor(), L"playerHandUse_LMB", me) ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 100000u || t < s_report) return;
    s_report = t + 3000u;
    int n = 0;
    for (void* o : R::FindObjectsByClass(L"ceilingstars_C")) {
        ue_wrap::FVector q{};
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") && E::TryGetActorLocation(o, q) &&
            (q.X - s_at.X) * (q.X - s_at.X) + (q.Y - s_at.Y) * (q.Y - s_at.Y) < 400.f * 400.f)
            ++n;
    }
    UE_LOGI("[STARS] %s t=%llu: ceiling stars %d", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), n);
    if (host && t >= 92000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=remote: a TV remote's press of a desk lamp from 10 m. HOST 60 s: a desk lamp 3 m before it, slot 1
// sent 10 m before it. Slot 1: 66 s a TV remote into its hand, 68 s the remote linked to the lamp (its objectUse, use 1),
// 70 s its right use. Every peer, each 3 s from 62 s (`[REMOTE]`): whether the lamp is on.
bool RemoteMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "remote";
    return v;
}

}  // namespace coop::dev::entity_probe::detail
