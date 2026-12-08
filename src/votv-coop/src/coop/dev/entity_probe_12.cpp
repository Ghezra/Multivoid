// src/coop/dev/entity_probe_12.cpp -- part 12 of 19 of entity_probe (see coop/dev/entity_probe.h); its arms are told where
// each is defined. TEST-ONLY.

#include "entity_probe_detail.h"   // co-located private header

#include "coop/props/flame_sync.h"
#include "coop/props/prop_act_state.h"

namespace coop::dev::entity_probe::detail {

void HostActStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    auto spot = [&](int k) { return ue_wrap::FVector{s_base.X, s_base.Y + 80.f * static_cast<float>(k - 1), s_base.Z + 30.f}; };
    const wchar_t* const kTarget[4] = {L"prop_bandageBag_C", L"prop_equipment_scuba_C", L"prop_toiletPaperRoll_C",
                                       L"prop_container_brickstack_C"};
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 300.f, at.Y, at.Z};
        s_have = true;
        int ok = 0;
        for (int k = 0; k < 4; ++k) ok = ok * 10 + (SpawnStamped(kTarget[k], spot(k)) ? 1 : 0);
        UE_LOGI("[HOSTACT] host: laid the bag, the mask, the roll and the stack (ok=%04d)", ok);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 150.f, at.Y, at.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 300.f, at.Y, at.Z};
                s_have = WireNearest(kTarget[3], spot(3)) != nullptr;
            }
        }
    if (!s_have) return;
    if (host && s_step == 1 && t >= 63000u) {   // after every peer has the mask, so the tank goes out as a change
        s_step = 2;
        if (void* const mask = WireNearest(kTarget[1], spot(1))) {   // a tank in the mask, for slot 1 to take off
            const int32_t fo = R::FindPropertyOffset(R::ClassOf(mask), L"fuel");
            if (fo >= 0) *reinterpret_cast<float*>(static_cast<char*>(mask) + fo) = 50.f;
            ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(mask), L"init"));
            if (f.valid()) ue_wrap::Call(mask, f);
            coop::prop_act_state::Changed(mask);   // told as a verb's change is: no sweep reads a raw write
        }
    }
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static const uint64_t kAt[] = {70000u, 74000u, 78000u, 80000u, 84000u, 86000u};
        static const int kWhich[] = {0, 1, 2, 2, 3, 3};
        static size_t s_next = 0;
        while (s_next < std::size(kAt) && t >= kAt[s_next]) {
            const int k = kWhich[s_next++];
            void* const o = WireNearest(kTarget[k], spot(k));
            const bool ok = o && ue_wrap::prop_use::CallActionOptionIndex(o, me, nullptr, {}, 4, nullptr);
            UE_LOGI("[HOSTACT] slot 1: action 4 on the %ls (ok=%d)", kTarget[k], ok ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 120000u || t < s_report) return;
    s_report = t + 3000u;
    auto num = [](void* o, const wchar_t* f) -> double {
        const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), f) : -1;
        if (off < 0) return -999.0;
        return std::wstring(f) == L"fuel" ? static_cast<double>(*reinterpret_cast<float*>(static_cast<char*>(o) + off))
                                          : static_cast<double>(*reinterpret_cast<int32_t*>(static_cast<char*>(o) + off));
    };
    UE_LOGI("[HOSTACT] %s t=%llu: bags %d bandage things %d | mask fuel %.1f tanks %d | roll sheets %.0f paper sheets %d | "
            "stack bricks %.0f stacks %d",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), ToolsNear(L"bandageBag", spot(0)),
            ToolsNear(L"andage", spot(0)), num(WireNearest(kTarget[1], spot(1)), L"fuel"), ToolsNear(L"scubaTank", spot(1)),
            num(WireNearest(kTarget[2], spot(2)), L"sheets"), ToolsNear(L"papersheet", spot(2)),
            num(WireNearest(kTarget[3], spot(3)), L"bricks"), ToolsNear(L"brickstack", spot(3)));
    if (host && t >= 110000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=leftover: a client's eaten banana and food box leave their leftovers on the host. HOST 60 s: a banana
// and a food box 3 m before it, 80 cm apart, and slot 1 sent 1.5 m before them. Slot 1, each food's own eaten (the last
// bite's call): 70 s the banana, 74 s the food box; 80 s a banana into its hand, 82 s that banana's eaten. Every peer, each
// 3 s from 62 s (`[LEFTOVER]`): the bananas and husks by the first place, the food boxes and empty boxes by the second, and
// the husks by slot 1.
bool LeftoverMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "leftover";
    return v;
}

int NamedNear(const wchar_t* row, const ue_wrap::FVector& at) {
    int n = 0;
    for (void* o : R::FindObjectsByClass(L"prop_C")) {
        ue_wrap::FVector q{};
        const int32_t off = o && R::IsLive(o) ? R::FindPropertyOffset(R::ClassOf(o), L"name") : -1;
        if (off < 0 || !E::TryGetActorLocation(o, q)) continue;
        if ((q.X - at.X) * (q.X - at.X) + (q.Y - at.Y) * (q.Y - at.Y) > 600.f * 600.f) continue;
        if (R::ToString(*reinterpret_cast<R::FName*>(static_cast<char*>(o) + off)) == row) ++n;
    }
    return n;
}

void LeftoverStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    auto spot = [&](int k) { return ue_wrap::FVector{s_base.X, s_base.Y + 80.f * static_cast<float>(k - 1), s_base.Z + 30.f}; };
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 300.f, at.Y, at.Z};
        s_have = true;
        const bool a = SpawnStamped(L"prop_food_banana_C", spot(0)) != nullptr;
        const bool b = SpawnStamped(L"prop_foodBox_C", spot(1)) != nullptr;
        UE_LOGI("[LEFTOVER] host: laid a banana and a food box (ok=%d%d)", a ? 1 : 0, b ? 1 : 0);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 150.f, at.Y, at.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 300.f, at.Y, at.Z};
                s_have = WireNearest(L"prop_foodBox_C", spot(1)) != nullptr;
            }
        }
    if (!s_have) return;
    auto eaten = [&](void* food) {
        ue_wrap::ParamFrame f(food ? R::FindDispatchFunctionCached(R::ClassOf(food), L"eaten") : nullptr);
        return f.valid() && f.Set<void*>(L"player", me) && ue_wrap::Call(food, f);
    };
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        if (s_did == 0 && t >= 70000u) {
            s_did = 1;
            UE_LOGI("[LEFTOVER] slot 1: the banana's eaten (ok=%d)", eaten(WireNearest(L"prop_food_banana_C", spot(0))) ? 1 : 0);
        }
        if (s_did == 1 && t >= 74000u) {
            s_did = 2;
            UE_LOGI("[LEFTOVER] slot 1: the food box's eaten (ok=%d)", eaten(WireNearest(L"prop_foodBox_C", spot(1))) ? 1 : 0);
        }
        if (s_did == 2 && t >= 80000u) {
            s_did = 3;
            UE_LOGI("[LEFTOVER] slot 1: a banana into its hand (ok=%d)",
                    coop::dev::drill_hand::TakeIntoHandNow(L"banana", L"prop_food_banana_C") ? 1 : 0);
        }
        if (s_did == 3 && t >= 82000u) {
            s_did = 4;
            UE_LOGI("[LEFTOVER] slot 1: its hand's banana's eaten (ok=%d)", eaten(coop::hand_item::LocalHandActor()) ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 110000u || t < s_report) return;
    s_report = t + 3000u;
    coop::RemotePlayer* const one = coop::players::Registry::Get().Puppet(1);
    void* const oneBody = !host && coop::players::Registry::Get().LocalPeerId() == 1 ? me : (one && one->valid() ? one->GetActor() : nullptr);
    ue_wrap::FVector ob{};
    E::TryGetActorLocation(oneBody, ob);
    UE_LOGI("[LEFTOVER] %s t=%llu: bananas %d husks %d | food boxes %d empty boxes %d | husks by slot 1 %d",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), ToolsNear(L"prop_food_banana_C", spot(0)),
            ToolsNear(L"bananaHusk", spot(0)), ToolsNear(L"prop_foodBox_C", spot(1)), NamedNear(L"g_foodbox", spot(1)),
            ToolsNear(L"bananaHusk", ob));
    if (host && t >= 100000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=compost: a compost bucket's level and harvest. HOST 60 s: a compost bucket 3 m before it and slot 1
// sent 1.5 m before it; 63 s its level to 5 (its upd). Slot 1: 70 s scrap paper into its hand, 72 s its use on the bucket (the
// harvest, asked of the host). Every peer, each 3 s from 62 s (`[COMPOST]`): the bucket's level and the fertilizer by slot 1.
bool CompostMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "compost";
    return v;
}

void CompostStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    const ue_wrap::FVector place{s_base.X, s_base.Y, s_base.Z + 30.f};
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 300.f, at.Y, at.Z};
        s_have = true;
        UE_LOGI("[COMPOST] host: laid a compost bucket (ok=%d)",
                SpawnStamped(L"prop_compostBucket_C", ue_wrap::FVector{s_base.X, s_base.Y, s_base.Z + 30.f}) ? 1 : 0);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 150.f, at.Y, at.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 300.f, at.Y, at.Z};
                s_have = WireNearest(L"prop_compostBucket_C", ue_wrap::FVector{s_base.X, s_base.Y, s_base.Z + 30.f}) != nullptr;
            }
        }
    if (!s_have) return;
    void* const bucket = WireNearest(L"prop_compostBucket_C", place);
    const int32_t lo = bucket ? R::FindPropertyOffset(R::ClassOf(bucket), L"level") : -1;
    if (host && s_step == 1 && t >= 63000u && lo >= 0) {
        s_step = 2;
        *reinterpret_cast<int32_t*>(static_cast<char*>(bucket) + lo) = 5;
        ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(bucket), L"upd"));
        UE_LOGI("[COMPOST] host: the bucket's level to 5 (upd ran=%d)", f.valid() && ue_wrap::Call(bucket, f) ? 1 : 0);
    }
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        if (s_did == 0 && t >= 70000u) {
            s_did = 1;
            UE_LOGI("[COMPOST] slot 1: scrap paper into its hand (ok=%d)",
                    coop::dev::drill_hand::TakeIntoHandNow(L"scrap_paper", L"prop_C") ? 1 : 0);
        }
        if (s_did == 1 && t >= 72000u) {
            s_did = 2;
            std::wstring name;
            void* held = nullptr;
            ue_wrap::FVector at{};
            const bool ok = bucket && E::TryGetActorLocation(bucket, at) && ue_wrap::miner::ReadHold(me, name, held) && held &&
                            ue_wrap::prop_use::CallPlayerUsedOn(bucket, me, nullptr, at, nullptr, held,
                                                                ue_wrap::fname_utils::StringToFName(name));
            UE_LOGI("[COMPOST] slot 1: its %ls used on the bucket (ok=%d)", name.c_str(), ok ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 100000u || t < s_report) return;
    s_report = t + 3000u;
    coop::RemotePlayer* const one = coop::players::Registry::Get().Puppet(1);
    void* const oneBody = !host && coop::players::Registry::Get().LocalPeerId() == 1 ? me : (one && one->valid() ? one->GetActor() : nullptr);
    ue_wrap::FVector ob{};
    E::TryGetActorLocation(oneBody, ob);
    UE_LOGI("[COMPOST] %s t=%llu: level %d | fertilizer by slot 1 %d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), lo >= 0 ? *reinterpret_cast<int32_t*>(static_cast<char*>(bucket) + lo) : -1,
            ToolsNear(L"fertilizer", ob));
    if (host && t >= 92000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=groupa: a TV spawner, a pencil's paper and a candle. HOST 60 s: a TV spawner 3 m before it and slot 1
// sent 1.5 m before it. Slot 1: 66 s a drawable paper born on its own copy 1 m aside (as a pencil's use on a sheet makes
// it), 68 s a candle standing 1 m to the other side (as a held candle's put leaves it), 80 s the candle's use (taken back
// into the hand). Every peer, each 3 s from 62 s (`[GROUPA]`): the TVs, spawners, drawable papers and candles there.
bool GroupAMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "groupa";
    return v;
}

int GroupACount(const wchar_t* cls, const ue_wrap::FVector& at) {
    int n = 0;
    for (void* o : R::FindObjectsByClass(cls)) {
        ue_wrap::FVector q{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
        if ((q.X - at.X) * (q.X - at.X) + (q.Y - at.Y) * (q.Y - at.Y) < 800.f * 800.f) ++n;
    }
    return n;
}

void* GroupAPlain(const wchar_t* name, const ue_wrap::FVector& at) {
    const CR::Resolved r = CR::ResolveClass(name, CR::AnyFamily(), CR::Load::Immediate);
    if (r.state != CR::ClassState::Found || !r.cls) return nullptr;
    void* const a = E::BeginDeferredSpawn(r.cls, at, ue_wrap::FRotator{});
    return a && E::FinishDeferredSpawn(a, at, ue_wrap::FRotator{}) ? a : nullptr;
}

void GroupAStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 300.f, at.Y, at.Z};
        s_have = true;
        UE_LOGI("[GROUPA] host: laid a TV spawner (ok=%d)",
                SpawnStamped(L"prop_tvSpawner_C", ue_wrap::FVector{s_base.X, s_base.Y, s_base.Z + 30.f}) ? 1 : 0);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 150.f, at.Y, at.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (t >= 62000u && E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 300.f, at.Y, at.Z};
                s_have = true;
            }
        }
    if (!s_have) return;
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        if (s_did == 0 && t >= 66000u) {
            s_did = 1;
            UE_LOGI("[GROUPA] slot 1: a drawable paper born here (ok=%d)",
                    GroupAPlain(L"prop_paper_drawable_C", ue_wrap::FVector{s_base.X, s_base.Y + 100.f, s_base.Z + 30.f}) ? 1 : 0);
        }
        if (s_did == 1 && t >= 68000u) {
            s_did = 2;
            UE_LOGI("[GROUPA] slot 1: a candle put down (ok=%d)",
                    GroupAPlain(L"candle_C", ue_wrap::FVector{s_base.X, s_base.Y - 100.f, s_base.Z + 5.f}) ? 1 : 0);
        }
        if (s_did == 2 && t >= 80000u) {
            s_did = 3;
            void* const c = WireNearest(L"candle_C", ue_wrap::FVector{s_base.X, s_base.Y - 100.f, s_base.Z});
            UE_LOGI("[GROUPA] slot 1: the candle's use (ok=%d)",
                    c && ue_wrap::prop_use::CallActionOptionIndex(c, me, nullptr, {}, 4, nullptr) ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 100000u || t < s_report) return;
    s_report = t + 3000u;
    UE_LOGI("[GROUPA] %s t=%llu: tv %d | spawner %d | drawable paper %d | candle %d | candle item %d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u),
            GroupACount(L"prop_tv2_floor_C", s_base) + GroupACount(L"prop_tv2_floor1_C", s_base),
            GroupACount(L"prop_tvSpawner_C", s_base), GroupACount(L"prop_paper_drawable_C", s_base),
            GroupACount(L"candle_C", s_base), GroupACount(L"prop_candle_C", s_base));
    if (host && t >= 92000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=groupb: a flag's picture and a spawn-menu witch broom. HOST 60 s: a flag 3 m before it and slot 1
// sent 1.5 m before it. Slot 1: 68 s the flag's first picture picked (its apply, as the picker calls it), 72 s a witch broom
// made on its own copy 4 m aside and asked of the host as its spawn menu's is (every peer's gamemode set to Halloween,
// outside which the broom ends itself). Every peer, each 3 s from 62 s
// (`[GROUPB]`): the flag's picture name, and the brooms and ATVs there.
bool GroupBMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "groupb";
    return v;
}

void GroupBStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 300.f, at.Y, at.Z};
        s_have = true;
        UE_LOGI("[GROUPB] host: laid a flag (ok=%d)",
                SpawnStamped(L"prop_flag_C", ue_wrap::FVector{s_base.X, s_base.Y, s_base.Z + 30.f}) ? 1 : 0);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 150.f, at.Y, at.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (t >= 62000u && E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 300.f, at.Y, at.Z};
                s_have = true;
            }
        }
    if (!s_have) return;
    void* const flag = WireNearest(L"prop_flag_C", s_base);
    // The broom's begin play ends it, with a refund, outside Halloween: every peer's gamemode is told it is Halloween.
    static bool s_halloween = false;
    if (!s_halloween && flag) {
        static R::InstanceOffset s_gm(L"gamemode");
        const int32_t go = s_gm.Of(flag);
        void* const gm = go >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(flag) + go) : nullptr;
        int32_t off = -1;
        uint8_t mask = 0;
        if (gm && R::IsLive(gm) && R::FindBoolProperty(R::ClassOf(gm), L"isHalloween", off, mask) && off >= 0) {
            static_cast<uint8_t*>(gm)[off] |= mask;
            s_halloween = true;
            UE_LOGI("[GROUPB] %s: the gamemode's isHalloween set", host ? "host" : "client");
        }
    }
    // And outside story mode (the game instance's `gamemode` 0): every peer's is 1 from 70 s to 80 s (the host's,
    // whose clock runs ahead, to 90 s) alone, then put back.
    static int s_mode = 0;   // 0 untouched, 1 set, 2 put back
    static uint8_t s_was = 0;
    if (s_mode < 2 && t >= 70000u) {
        void* const gi = ue_wrap::world_singleton::GameInstance();
        const int32_t mo = gi ? R::FindPropertyOffset(R::ClassOf(gi), L"gamemode") : -1;
        uint8_t* const mode = mo >= 0 ? static_cast<uint8_t*>(gi) + mo : nullptr;
        if (mode && s_mode == 0) {
            s_was = *mode;
            *mode = 1;
            s_mode = 1;
            UE_LOGI("[GROUPB] %s: the game instance's mode %u -> 1 for the broom", host ? "host" : "client", s_was);
        } else if (mode && s_mode == 1 && t >= (host ? 90000u : 80000u)) {
            *mode = s_was;
            s_mode = 2;
            UE_LOGI("[GROUPB] %s: the game instance's mode put back to %u", host ? "host" : "client", s_was);
        }
    }
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        if (s_did == 0 && t >= 68000u) {
            s_did = 1;
            // The gamemode's flag list is the player's own pictures (iscustom), which the rig has none of: a name is handed
            // to the apply as the picker hands one.
            std::wstring picked;
            bool ok = flag && PicPick(flag, L"filenames_flags", L"flags", 0, picked);
            if (flag && !ok) {
                picked = L"drill_flag";
                ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(flag), L"intComs_texturePickerApply"));
                if (f.valid()) {
                    f.Set<int32_t>(L"index", 0);
                    f.Set<R::FName>(L"pickedfilename", ue_wrap::fname_utils::StringToFName(picked));
                    ok = ue_wrap::Call(flag, f);
                }
            }
            UE_LOGI("[GROUPB] slot 1: the flag's picture '%ls' picked (ok=%d)", picked.c_str(), ok ? 1 : 0);
        }
        if (s_did == 1 && t >= 72000u) {
            s_did = 2;
            const CR::Resolved r = CR::ResolveClass(L"car1_witch_C", CR::AnyFamily(), CR::Load::Immediate);
            const ue_wrap::FVector at{s_base.X, s_base.Y + 400.f, s_base.Z + 60.f};
            void* const a = r.cls ? E::BeginDeferredSpawn(r.cls, at, ue_wrap::FRotator{}) : nullptr;
            const bool ok = a && E::FinishDeferredSpawn(a, at, ue_wrap::FRotator{});
            UE_LOGI("[GROUPB] slot 1: a witch broom made here (ok=%d; the spawn menu's ask is atv_spawn_ask's)", ok ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 100000u || t < s_report) return;
    s_report = t + 3000u;
    UE_LOGI("[GROUPB] %s t=%llu: flag '%ls' | broom %d | atv %d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), flag ? PicName(flag).c_str() : L"-",
            GroupACount(L"car1_witch_C", s_base), GroupACount(L"ATV_C", s_base));
    for (void* o : R::FindObjectsByClass(L"car1_witch_C")) {
        ue_wrap::FVector q{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
        UE_LOGI("[GROUPB]   a broom '%ls' at (%.0f, %.0f, %.0f)", ue_wrap::atv::GetKeyString(o).c_str(), q.X, q.Y, q.Z);
    }
    if (host && t >= 92000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=groupc: a varg's coal and a Tio's gift. HOST 60 s: a varg and a Tio 3 m before it and slot 1 sent
// 1.5 m before it; 66 s the varg's song ends (coal), 80 s it enters water (varg). Slot 1: 70 s 51 hits on the Tio, each
// its own swing's addDamage. Every peer, each 3 s from 62 s (`[GROUPC]`): the varg's name, the Tio's hits and the gifts.
bool GroupCMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "groupc";
    return v;
}

void GroupCStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    auto run0 = [](void* o, const wchar_t* fn) {
        ue_wrap::ParamFrame f(o ? R::FindDispatchFunctionCached(R::ClassOf(o), fn) : nullptr);
        return f.valid() && ue_wrap::Call(o, f);
    };
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 300.f, at.Y, at.Z};
        s_have = true;
        const bool v = SpawnStamped(L"prop_varg_C", ue_wrap::FVector{s_base.X, s_base.Y + 80.f, s_base.Z + 30.f}) != nullptr;
        const bool l = SpawnStamped(L"prop_shitlog_C", ue_wrap::FVector{s_base.X, s_base.Y - 80.f, s_base.Z + 30.f}) != nullptr;
        UE_LOGI("[GROUPC] host: laid a varg (ok=%d) and a Tio (ok=%d)", v ? 1 : 0, l ? 1 : 0);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 150.f, at.Y, at.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (t >= 62000u && E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 300.f, at.Y, at.Z};
                s_have = true;
            }
        }
    if (!s_have) return;
    void* const varg = WireNearest(L"prop_varg_C", ue_wrap::FVector{s_base.X, s_base.Y + 80.f, s_base.Z});
    void* const tio = WireNearest(L"prop_shitlog_C", ue_wrap::FVector{s_base.X, s_base.Y - 80.f, s_base.Z});
    if (host && s_step == 1 && t >= 66000u) {
        s_step = 2;
        UE_LOGI("[GROUPC] host: the varg's song ended (ran=%d)",
                run0(varg, L"BndEvt__prop_varg_joleMonkeMode_K2Node_ComponentBoundEvent_0_OnAudioFinished__DelegateSignature") ? 1 : 0);
    }
    if (host && s_step == 2 && t >= 80000u) {
        s_step = 3;
        UE_LOGI("[GROUPC] host: the varg in water (ran=%d)", run0(varg, L"enteredTheWater") ? 1 : 0);
    }
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static bool s_did = false;
        if (!s_did && t >= 70000u && tio) {
            s_did = true;
            int ran = 0;
            for (int i = 0; i < 51; ++i) {
                ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(tio), L"addDamage"));
                if (f.valid() && f.Set<void*>(L"actor", me) && f.Set<float>(L"damage", 5.f) && ue_wrap::Call(tio, f)) ++ran;
            }
            UE_LOGI("[GROUPC] slot 1: %d hits on the Tio", ran);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 100000u || t < s_report) return;
    s_report = t + 3000u;
    static R::InstanceOffset s_name(L"name");
    const int32_t no = varg ? s_name.Of(varg) : -1;
    const int32_t ho = tio ? R::FindPropertyOffset(R::ClassOf(tio), L"hits") : -1;
    UE_LOGI("[GROUPC] %s t=%llu: varg '%ls' | Tio hits %d | gifts %d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u),
            no >= 0 ? R::ToString(*reinterpret_cast<R::FName*>(static_cast<char*>(varg) + no)).c_str() : L"-",
            ho >= 0 ? *reinterpret_cast<int32_t*>(static_cast<char*>(tio) + ho) : -1, GroupACount(L"prop_xmasgift_C", s_base));
    if (host && t >= 92000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=groupd: a thrown plunger and a crank flashlight. HOST 60 s: slot 1 sent 1.5 m before it. Slot 1:
// 66 s a plunger into its hand, 68 s its throw (the plunger's own right use, as the hand's press runs it), 74 s a crank
// flashlight into its hand, 77 s to 80 s a crank each second. Every peer, each 3 s from 62 s (`[GROUPD]`): the plungers
// within 30 m of slot 1's body, those frozen, and the cranks shown here.
bool GroupDMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "groupd";
    return v;
}

void GroupDStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static bool s_sent = false;
    if (host && !s_sent && t >= 60000u) {
        s_sent = true;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 150.f, at.Y, at.Z + 20.f}, ue_wrap::FRotator{});
    }
    const bool one = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    if (one) {
        static int s_did = 0;
        if (s_did == 0 && t >= 66000u) {
            s_did = 1;
            UE_LOGI("[GROUPD] slot 1: a plunger into its hand (ok=%d)",
                    coop::dev::drill_hand::TakeIntoHandNow(L"plunger", L"prop_plunger_C") ? 1 : 0);
        }
        if (s_did == 1 && t >= 68000u) {
            s_did = 2;
            std::wstring name;
            void* held = nullptr;
            bool ok = ue_wrap::miner::ReadHold(me, name, held) && held;
            if (ok) {
                ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(held), L"playerHandUse_RMB"));
                ok = f.valid() && f.Set<void*>(L"player", me) && ue_wrap::Call(held, f);
            }
            UE_LOGI("[GROUPD] slot 1: its %ls thrown (ok=%d)", name.c_str(), ok ? 1 : 0);
        }
        if (s_did == 2 && t >= 74000u) {
            s_did = 3;
            UE_LOGI("[GROUPD] slot 1: a crank flashlight into its hand (ok=%d)",
                    coop::dev::drill_hand::TakeIntoHandNow(L"flashlight_c", L"prop_equipment_flashlight_c_C") ? 1 : 0);
        }
        static uint64_t s_nextCrank = 77000u;
        if (s_did == 3 && t >= s_nextCrank && t <= 80500u) {
            s_nextCrank = t + 1000u;
            void* const held = coop::hand_item::LocalHandActor();
            ue_wrap::ParamFrame f(held ? R::FindDispatchFunctionCached(R::ClassOf(held), L"crank") : nullptr);
            UE_LOGI("[GROUPD] slot 1: a crank (ok=%d)", f.valid() && ue_wrap::Call(held, f) ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 100000u || t < s_report) return;
    s_report = t + 3000u;
    coop::RemotePlayer* const p1 = coop::players::Registry::Get().Puppet(1);
    void* const oneBody = one ? me : (p1 && p1->valid() ? p1->GetActor() : nullptr);
    ue_wrap::FVector ob{};
    if (!E::TryGetActorLocation(oneBody, ob)) return;
    int n = 0, frozen = 0;
    for (void* o : R::FindObjectsByClass(L"prop_plunger_C")) {
        ue_wrap::FVector q{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
        if ((q.X - ob.X) * (q.X - ob.X) + (q.Y - ob.Y) * (q.Y - ob.Y) > 3000.f * 3000.f) continue;
        ++n;
        int32_t off = -1;
        uint8_t mask = 0;
        if (R::FindBoolProperty(R::ClassOf(o), L"frozen", off, mask) && off >= 0 && (static_cast<uint8_t*>(o)[off] & mask)) {
            ++frozen;
            UE_LOGI("[GROUPD]   a stuck plunger at (%.0f, %.0f, %.0f)", q.X, q.Y, q.Z);
        }
    }
    UE_LOGI("[GROUPD] %s t=%llu: plungers %d | frozen %d | cranks shown %u", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), n, frozen, coop::flame_sync::Cranks());
    if (host && t >= 92000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=groupe: a cig pack's last cig and a copper wire's uses. HOST 60 s: a copper wire 3 m before it,
// slot 1 sent 1.5 m before it; 66 s the wire's uses to 2. Slot 1: 68 s a cig pack with one cig into its hand, 70 s its
// right use (the last cig, the pack left empty). Every peer, each 3 s from 62 s (`[GROUPE]`): the empty packs within 30 m
// of slot 1 and the wire's uses.
bool GroupEMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "groupe";
    return v;
}

}  // namespace coop::dev::entity_probe::detail
