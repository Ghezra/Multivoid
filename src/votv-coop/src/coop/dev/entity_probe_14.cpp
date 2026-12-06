// src/coop/dev/entity_probe_14.cpp -- part 14 of 19 of entity_probe (see coop/dev/entity_probe.h); its arms are told where
// each is defined. TEST-ONLY.

#include "entity_probe_detail.h"   // co-located private header

#include "coop/world/explosion_sync.h"

namespace coop::dev::entity_probe::detail {

void GroupXStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 400.f, at.Y, at.Z};
        s_have = true;
        UE_LOGI("[GROUPX] host: laid a bomb barrel (ok=%d)",
                SpawnStamped(L"prop_bombBarrel_C", ue_wrap::FVector{s_base.X, s_base.Y, s_base.Z + 40.f}) ? 1 : 0);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 150.f, at.Y, at.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 400.f, at.Y, at.Z};
                s_have = WireNearest(L"prop_bombBarrel_C", ue_wrap::FVector{s_base.X, s_base.Y, s_base.Z + 40.f}) != nullptr;
            }
        }
    if (!s_have) return;
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static bool s_did = false;
        if (!s_did && t >= 70000u) {
            s_did = true;
            void* const b = WireNearest(L"prop_bombBarrel_C", ue_wrap::FVector{s_base.X, s_base.Y, s_base.Z + 40.f});
            ue_wrap::ParamFrame f(b ? R::FindDispatchFunctionCached(R::ClassOf(b), L"broken") : nullptr);
            UE_LOGI("[GROUPX] slot 1: its barrel broken (ran=%d)", f.valid() && ue_wrap::Call(b, f) ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 100000u || t < s_report) return;
    s_report = t + 3000u;
    const coop::explosion_sync::Counters c = coop::explosion_sync::GetCounters();
    uint32_t applied = 0;
    for (uint32_t a : c.applied) applied += a;
    UE_LOGI("[GROUPX] %s t=%llu: barrels %d | captured %u, applied %u, dissolved %u | prop explosions %u", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), GroupACount(L"prop_bombBarrel_C", s_base), c.captured, applied, c.dissolved,
            coop::explosion_sync::PropRequestsMade());
    if (host && t >= 92000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=groupn: the spawners that mint creatures, the host's alone (coop/world/spawn_authority, the EX spawn
// sources). HOST 60 s: an underground slither and an Erie hold 4 m before it, and slot 1 sent 1.5 m before it. Every peer,
// each 3 s from 62 s (`[GROUPN]`): the spawners there and the gore slithers and Eries in the world.
bool GroupNMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "groupn";
    return v;
}

void GroupNStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static int s_step = 0;
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 400.f, at.Y, at.Z};
        const int a = SpawnStamped(L"prop_slitherUnderground_C", ue_wrap::FVector{s_base.X, s_base.Y - 100.f, s_base.Z + 40.f}) ? 1 : 0;
        const int b = SpawnStamped(L"prop_erieHold_C", ue_wrap::FVector{s_base.X, s_base.Y + 100.f, s_base.Z + 40.f}) ? 1 : 0;
        UE_LOGI("[GROUPN] host: laid a slither (ok=%d) and an Erie hold (ok=%d)", a, b);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 150.f, at.Y, at.Z + 20.f}, ue_wrap::FRotator{});
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 100000u || t < s_report) return;
    s_report = t + 3000u;
    auto count = [](const wchar_t* cls) {
        int n = 0;
        for (void* o : R::FindObjectsByClass(cls))
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) ++n;
        return n;
    };
    UE_LOGI("[GROUPN] %s t=%llu: slither spawners %d, gore slithers %d | Erie holds %d, Eries alive %d, Eries dragged %d",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), count(L"prop_slitherUnderground_C"),
            count(L"npc_goreSlither_C"), count(L"prop_erieHold_C"), count(L"eriePlushLive_C"), count(L"erieDrag_C"));
    if (host && t >= 92000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=groupw: an Arg2's size, a safe's opening, a plank's cut and a honey jar's eat. HOST 60 s: an Arg2, a
// safe, a plank and a honey jar 3 m before it, 80 cm apart, and slot 1 sent 1.5 m before them; 63 s the Arg2's size to 10
// (its upd). Slot 1: 68 s its copy of the safe opened (as a crack's end runs it, asked of the host), 72 s the plank cut (its
// Cut, as a saw's right use runs it, at its middle), 76 s the honey jar eaten (action 4, asked of the host). Every peer,
// each 3 s from 62 s (`[GROUPW]`): the Arg2's size, the props by the safe, the planks and the jars.
bool GroupWMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "groupw";
    return v;
}

void GroupWStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    auto spot = [&](int k) { return ue_wrap::FVector{s_base.X, s_base.Y + 80.f * static_cast<float>(k - 2), s_base.Z + 30.f}; };
    const wchar_t* const kCls[4] = {L"prop_arg2_C", L"prop_safe_C", L"customPlank_C", L"prop_jar_honey_C"};
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 300.f, at.Y, at.Z};
        s_have = true;
        int ok = 0;
        for (int k = 0; k < 4; ++k) ok = ok * 10 + (SpawnStamped(kCls[k], spot(k)) ? 1 : 0);
        UE_LOGI("[GROUPW] host: laid the four (ok=%04d)", ok);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 150.f, at.Y, at.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 300.f, at.Y, at.Z};
                s_have = WireNearest(kCls[0], spot(0)) != nullptr;
            }
        }
    if (!s_have) return;
    void* o[4];
    for (int k = 0; k < 4; ++k) o[k] = WireNearest(kCls[k], spot(k));
    if (host && s_step == 1 && t >= 63000u) {
        s_step = 2;
        const int32_t so = o[0] ? R::FindPropertyOffset(R::ClassOf(o[0]), L"size") : -1;
        if (so >= 0) *reinterpret_cast<int32_t*>(static_cast<char*>(o[0]) + so) = 10;
        ue_wrap::ParamFrame f(o[0] ? R::FindDispatchFunctionCached(R::ClassOf(o[0]), L"upd") : nullptr);
        UE_LOGI("[GROUPW] host: the Arg2's size to 10 (ok=%d)", so >= 0 && f.valid() && ue_wrap::Call(o[0], f) ? 1 : 0);
    }
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        if (s_did == 0 && t >= 68000u) {
            s_did = 1;
            ue_wrap::ParamFrame f(o[1] ? R::FindDispatchFunctionCached(R::ClassOf(o[1]), L"opened") : nullptr);
            UE_LOGI("[GROUPW] slot 1: its safe opened (ran=%d)", f.valid() && ue_wrap::Call(o[1], f) ? 1 : 0);
        }
        if (s_did == 1 && t >= 72000u) {
            s_did = 2;
            bool ran = false;
            ue_wrap::FVector at{};
            if (o[2] && E::TryGetActorLocation(o[2], at)) {
                ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(o[2]), L"Cut"));
                if (f.valid() && ue_wrap::hit_result::Write(f, L"hit", o[2], E::RootComponentOf(o[2]), at))
                    ran = ue_wrap::Call(o[2], f);
            }
            UE_LOGI("[GROUPW] slot 1: the plank cut (ran=%d)", ran ? 1 : 0);
        }
        if (s_did == 2 && t >= 76000u) {
            s_did = 3;
            UE_LOGI("[GROUPW] slot 1: the honey jar eaten (ran=%d)",
                    o[3] && ue_wrap::prop_use::CallActionOptionIndex(o[3], me, nullptr, {}, 4, nullptr) ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 110000u || t < s_report) return;
    s_report = t + 3000u;
    const int32_t so = o[0] ? R::FindPropertyOffset(R::ClassOf(o[0]), L"size") : -1;
    int nearSafe = 0;
    ue_wrap::FVector sat{};
    if (o[1] && E::TryGetActorLocation(o[1], sat))
        for (void* a : R::FindObjectsByClass(L"prop_C")) {
            ue_wrap::FVector q{};
            if (a && R::IsLive(a) && E::TryGetActorLocation(a, q) &&
                (q.X - sat.X) * (q.X - sat.X) + (q.Y - sat.Y) * (q.Y - sat.Y) + (q.Z - sat.Z) * (q.Z - sat.Z) < 150.f * 150.f)
                ++nearSafe;
        }
    UE_LOGI("[GROUPW] %s t=%llu: arg2 size %d | plain props by the safe %d | planks %d | honey jars %d, clean jars %d",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u),
            so >= 0 ? *reinterpret_cast<int32_t*>(static_cast<char*>(o[0]) + so) : -1, nearSafe, GroupACount(kCls[2], s_base),
            GroupACount(kCls[3], s_base), GroupACount(L"prop_cleanjar_C", s_base));
    if (host && t >= 100000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=groupy: an oil lamp, a wire switch, a pumpkin pie and a shrimp plate. HOST 60 s: the four 3 m before
// it, 80 cm apart, and slot 1 sent 1.5 m before them; 62 s the lamp's fuel to 50. Slot 1: 66 s the lamp's use (action 4), 70 s
// the switch's flip (action 5), 74 s a slice of the pie (action 4), 78 s a shrimp (action 4). Every peer, each 3 s from 62 s
// (`[GROUPY]`): the lamp lit, the switch on, the pie's slices left and the shrimps left.
bool GroupYMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "groupy";
    return v;
}

void GroupYStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    auto spot = [&](int k) { return ue_wrap::FVector{s_base.X, s_base.Y + 80.f * static_cast<float>(k - 2), s_base.Z + 30.f}; };
    const wchar_t* const kCls[4] = {L"prop_lamp_C", L"prop_wireComponent_switch_C", L"prop_pumpkinpie_C", L"prop_food_shrimp_C"};
    auto field = [](void* o, const wchar_t* f, bool b) {
        const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), f) : -1;
        if (off < 0) return -1;
        return b ? (*reinterpret_cast<uint8_t*>(static_cast<char*>(o) + off) ? 1 : 0) : *reinterpret_cast<int32_t*>(static_cast<char*>(o) + off);
    };
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 300.f, at.Y, at.Z};
        s_have = true;
        int ok = 0;
        for (int k = 0; k < 4; ++k) ok = ok * 10 + (SpawnStamped(kCls[k], spot(k)) ? 1 : 0);
        UE_LOGI("[GROUPY] host: laid the four (ok=%04d)", ok);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 150.f, at.Y, at.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 300.f, at.Y, at.Z};
                s_have = WireNearest(kCls[0], spot(0)) != nullptr;
            }
        }
    if (!s_have) return;
    void* o[4];
    for (int k = 0; k < 4; ++k) o[k] = WireNearest(kCls[k], spot(k));
    if (host && s_step == 1 && t >= 62000u) {
        s_step = 2;
        const int32_t fo = o[0] ? R::FindPropertyOffset(R::ClassOf(o[0]), L"fuel") : -1;
        if (fo >= 0) *reinterpret_cast<float*>(static_cast<char*>(o[0]) + fo) = 50.f;
        UE_LOGI("[GROUPY] host: the lamp's fuel to 50 (ok=%d)", fo >= 0 ? 1 : 0);
    }
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        static const uint64_t kAt[] = {66000u, 70000u, 74000u, 78000u};
        static const uint8_t kAct[] = {4, 5, 4, 4};
        while (s_did < 4 && t >= kAt[s_did]) {
            const int k = s_did++;
            UE_LOGI("[GROUPY] slot 1: %ls's action %u (ran=%d)", kCls[k], static_cast<unsigned>(kAct[k]),
                    o[k] && ue_wrap::prop_use::CallActionOptionIndex(o[k], me, nullptr, {}, kAct[k], nullptr) ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 110000u || t < s_report) return;
    s_report = t + 3000u;
    UE_LOGI("[GROUPY] %s t=%llu: lamp lit %d | switch on %d | pie slices %d | shrimps %d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), field(o[0], L"active", true), field(o[1], L"active", true),
            field(o[2], L"piecesLeft", false), field(o[3], L"shrimps", false));
    if (host && t >= 100000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=groupz: a Lambert's heal and a table clock's alarm. HOST 60 s: slot 1 sent 4 m from it; 62 s a
// Lambert beside where slot 1 stands and a table clock 2 m before the host, the host's health to 50. Slot 1: 70 s its copy of
// the clock's alarm set to 7:30 and on (as its menu writes it). Every peer, each 3 s from 62 s (`[GROUPZ]`): its own health
// and the clock's alarm.
bool GroupZMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "groupz";
    return v;
}

void GroupZStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = at;
        s_have = true;
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 400.f, at.Y, at.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (host && s_step == 1 && t >= 62000u) {
        s_step = 2;
        const int a = SpawnStamped(L"prop_lambert_C", ue_wrap::FVector{s_base.X + 400.f, s_base.Y + 60.f, s_base.Z + 30.f}) ? 1 : 0;
        const int b = SpawnStamped(L"prop_tableclock_C", ue_wrap::FVector{s_base.X + 200.f, s_base.Y - 100.f, s_base.Z + 30.f}) ? 1 : 0;
        UE_LOGI("[GROUPZ] host: laid a Lambert by slot 1 (ok=%d) and a table clock (ok=%d), its health to 50 (ok=%d)", a, b,
                ue_wrap::vitals::Write(ue_wrap::vitals::Field::Health, 50.f) ? 1 : 0);
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = at;
                s_have = WireNearest(L"prop_tableclock_C", ue_wrap::FVector{at.X + 200.f, at.Y - 100.f, at.Z + 30.f}) != nullptr;
            }
        }
    if (!s_have) return;
    void* const clock = WireNearest(L"prop_tableclock_C", ue_wrap::FVector{s_base.X + 200.f, s_base.Y - 100.f, s_base.Z + 30.f});
    auto i32 = [](void* o, const wchar_t* f) {
        const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), f) : -1;
        return off >= 0 ? reinterpret_cast<int32_t*>(static_cast<char*>(o) + off) : nullptr;
    };
    auto b8 = [](void* o, const wchar_t* f) {
        const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), f) : -1;
        return off >= 0 ? reinterpret_cast<uint8_t*>(static_cast<char*>(o) + off) : nullptr;
    };
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static bool s_did = false;
        if (!s_did && t >= 70000u && clock) {
            s_did = true;
            int32_t* const h = i32(clock, L"alarmHour");
            int32_t* const m = i32(clock, L"alarmMin");
            uint8_t* const a = b8(clock, L"alarm");
            if (h) *h = 7;
            if (m) *m = 30;
            if (a) *a = 1;
            UE_LOGI("[GROUPZ] slot 1: its clock's alarm to 7:30, on (ok=%d)", h && m && a ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 110000u || t < s_report) return;
    s_report = t + 3000u;
    float health = -1.f;
    ue_wrap::vitals::Read(ue_wrap::vitals::Field::Health, &health);
    const int32_t* const h = i32(clock, L"alarmHour");
    const int32_t* const m = i32(clock, L"alarmMin");
    const uint8_t* const a = b8(clock, L"alarm");
    UE_LOGI("[GROUPZ] %s t=%llu: health %.1f | clock alarm %d at %d:%02d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), static_cast<double>(health), a ? (*a ? 1 : 0) : -1, h ? *h : -1, m ? *m : -1);
    if (host && t >= 100000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=groupq: held tools whose use was the holder's alone. HOST 60 s: slot 1 sent 1.5 m before it. Slot 1:
// 66 s a doohickey into its hand, 68 s its fire (its left use, which fires the laser); 72 s a lightning rod into its hand,
// 74 s its left use (a strike at its aim); 78 s a rifle into its hand, 80 s its left use. Each item's row is read off a copy
// spawned a moment here. Every peer, each 3 s from 62 s (`[GROUPQ]`): held or prop blasts made
// (host) or asked (client), and lightning strikes in the world.
bool GroupQMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "groupq";
    return v;
}

// A prop class's list_props row: the `name` its default spawn carries (a copy made and ended here).
std::wstring RowOfClass(const wchar_t* cls) {
    const CR::Resolved r = CR::ResolveClass(cls, CR::AnyFamily(), CR::Load::Immediate);
    if (r.state != CR::ClassState::Found || !r.cls) return L"";
    void* const a = E::SpawnActor(r.cls, ue_wrap::FVector{0.f, 0.f, -100000.f});
    static R::InstanceOffset s_name(L"name");
    const int32_t off = a ? s_name.Of(a) : -1;
    const std::wstring row = off >= 0 ? R::ToString(*reinterpret_cast<const R::FName*>(static_cast<const char*>(a) + off)) : L"";
    if (a) E::DestroyActor(a);
    return row;
}

void GroupQStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static int s_step = 0;
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 150.f, at.Y, at.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        static const wchar_t* const kItem[3] = {L"prop_funGun_doohickey_C", L"prop_lightningRod_C", L"prop_rifle_C"};
        static const wchar_t* const kUse[3] = {L"playerHandUse_LMB", L"playerHandUse_LMB", L"playerHandUse_LMB"};
        static const uint64_t kAt[6] = {66000u, 68000u, 72000u, 74000u, 78000u, 80000u};
        while (s_did < 6 && t >= kAt[s_did]) {
            const int k = s_did / 2;
            if (s_did % 2 == 0) {
                const std::wstring row = RowOfClass(kItem[k]);
                UE_LOGI("[GROUPQ] slot 1: %ls (row %ls) into its hand (ok=%d)", kItem[k], row.c_str(),
                        !row.empty() && coop::dev::drill_hand::TakeIntoHandNow(row.c_str(), kItem[k]) ? 1 : 0);
            } else {
                void* const held = coop::hand_item::LocalHandActor();
                ue_wrap::ParamFrame f(held ? R::FindDispatchFunctionCached(R::ClassOf(held), kUse[k]) : nullptr);
                if (f.valid()) f.Set<void*>(L"player", me);
                UE_LOGI("[GROUPQ] slot 1: its %ls's %ls (ran=%d)", kItem[k], kUse[k], f.valid() && ue_wrap::Call(held, f) ? 1 : 0);
            }
            ++s_did;
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 110000u || t < s_report) return;
    s_report = t + 3000u;
    int strikes = 0;
    for (void* o : R::FindObjectsByClass(L"lightningStrike_C"))
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) ++strikes;
    UE_LOGI("[GROUPQ] %s t=%llu: blasts made or asked %u | strikes %d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), coop::explosion_sync::PropRequestsMade(), strikes);
    if (host && t >= 100000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=groupj: a gray boar and a spooky pumpkin. HOST 60 s: a boar 6 m before it and a pumpkin 3 m before it,
// slot 1 sent 1.5 m before it. Slot 1: 70 s its take of the pumpkin (action 4, asked of the host). Every peer, each 3 s from
// 62 s (`[GROUPJ]`): the pumpkins there and the boar's place.
bool GroupJMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "groupj";
    return v;
}

void GroupJStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = at;
        s_have = true;
        const int a = SpawnStamped(L"prop_boarGray_C", ue_wrap::FVector{at.X + 600.f, at.Y, at.Z + 40.f}) ? 1 : 0;
        const int b = SpawnStamped(L"prop_spookyPumpkin_C", ue_wrap::FVector{at.X + 300.f, at.Y, at.Z + 30.f}) ? 1 : 0;
        UE_LOGI("[GROUPJ] host: laid a boar (ok=%d) and a pumpkin (ok=%d)", a, b);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 150.f, at.Y, at.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = at;
                s_have = WireNearest(L"prop_spookyPumpkin_C", ue_wrap::FVector{at.X + 300.f, at.Y, at.Z + 30.f}) != nullptr;
            }
        }
    if (!s_have) return;
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static bool s_did = false;
        if (!s_did && t >= 70000u) {
            s_did = true;
            void* const pk = WireNearest(L"prop_spookyPumpkin_C", ue_wrap::FVector{s_base.X + 300.f, s_base.Y, s_base.Z + 30.f});
            UE_LOGI("[GROUPJ] slot 1: its take of the pumpkin (ran=%d)",
                    pk && ue_wrap::prop_use::CallActionOptionIndex(pk, me, nullptr, {}, 4, nullptr) ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 110000u || t < s_report) return;
    s_report = t + 3000u;
    ue_wrap::FVector boar{};
    void* const b = WireNearest(L"prop_boarGray_C", ue_wrap::FVector{s_base.X + 600.f, s_base.Y, s_base.Z});
    E::TryGetActorLocation(b, boar);
    UE_LOGI("[GROUPJ] %s t=%llu: pumpkins %d | boar at (%.0f, %.0f, %.0f)", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), GroupACount(L"prop_spookyPumpkin_C", s_base), boar.X, boar.Y, boar.Z);
    if (host && t >= 100000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=seats: a seat's drive claimed by its sitter (coop/props/rdrone_sync). HOST 60 s: a swivel seat and a
// swing seat 3 m before it, 1 m apart, and slot 1 sent 1.5 m before them. Slot 1: 66 s its seat set to the swivel seat (as its
// sit sets it), 74 s to the swing seat, 82 s cleared. Every peer, each 3 s from 62 s (`[SEATS]`): the seats' places.
bool SeatsMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "seats";
    return v;
}

void SeatsStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    auto spot = [&](int k) { return ue_wrap::FVector{s_base.X + 300.f, s_base.Y + 100.f * static_cast<float>(k), s_base.Z + 30.f}; };
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        E::TryGetActorLocation(me, s_base);
        s_have = true;
        const int a = SpawnStamped(L"prop_seat_C", spot(0)) ? 1 : 0;
        const int b = SpawnStamped(L"prop_sitSwingSeat_C", spot(1)) ? 1 : 0;
        UE_LOGI("[SEATS] host: laid a swivel seat (ok=%d) and a swing seat (ok=%d)", a, b);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_base.X + 150.f, s_base.Y, s_base.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            if (E::TryGetActorLocation(hp->GetActor(), s_base)) s_have = WireNearest(L"prop_seat_C", spot(0)) != nullptr;
        }
    if (!s_have) return;
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        const int32_t so = R::FindPropertyOffset(R::ClassOf(me), L"sittingOn");
        static const uint64_t kAt[] = {66000u, 74000u, 82000u};
        while (s_did < 3 && t >= kAt[s_did]) {
            void* const seat = s_did == 0 ? WireNearest(L"prop_seat_C", spot(0)) : s_did == 1 ? WireNearest(L"prop_sitSwingSeat_C", spot(1)) : nullptr;
            if (so >= 0) *reinterpret_cast<void**>(static_cast<char*>(me) + so) = seat;
            UE_LOGI("[SEATS] slot 1: its seat set to %s (ok=%d)", s_did == 0 ? "the swivel seat" : s_did == 1 ? "the swing seat" : "none",
                    so >= 0 ? 1 : 0);
            ++s_did;
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 100000u || t < s_report) return;
    s_report = t + 3000u;
    ue_wrap::FVector a{}, b{};
    E::TryGetActorLocation(WireNearest(L"prop_seat_C", spot(0)), a);
    E::TryGetActorLocation(WireNearest(L"prop_sitSwingSeat_C", spot(1)), b);
    UE_LOGI("[SEATS] %s t=%llu: swivel seat (%.0f, %.0f, %.0f) | swing seat (%.0f, %.0f, %.0f)", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), a.X, a.Y, a.Z, b.X, b.Y, b.Z);
    if (host && t >= 94000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=physgun: a prop a client's physgun holds is that client's to sync (coop/props/rdrone_sync). HOST 60 s:
// a box 3 m before it, slot 1 sent 1.5 m before it. Slot 1: 66 s a physgun into its hand, 68 s its pickup set to the box (as
// its grab sets it), 70 s the box moved 1 m up on its copy, 80 s its pickup cleared. A soft physgun 1.5 m aside of the box:
// slot 1 charges its copy at 72 s (refused), the host its own at 84 s; slot 1 takes a soft physgun into its hand at 86 s and
// charges it at 88 s. Every peer, each 3 s from 62 s (`[PHYSGUN]`): the box's place, the soft physguns and gravity guns there.
bool PhysgunMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "physgun";
    return v;
}

void PhysgunStep(coop::net::Session& session, bool host, uint64_t t) {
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
        void* const box = R::FindClass(L"prop_box_C");
        UE_LOGI("[PHYSGUN] host: laid a box (ok=%d) and a soft physgun (ok=%d)", box && E::SpawnActor(box, spot()) ? 1 : 0,
                SpawnStamped(L"prop_physgun_soft_C", ue_wrap::FVector{s_base.X + 300.f, s_base.Y + 150.f, s_base.Z + 30.f}) ? 1 : 0);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_base.X + 150.f, s_base.Y, s_base.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid())
            if (E::TryGetActorLocation(hp->GetActor(), s_base)) s_have = WireNearest(L"prop_box_C", spot()) != nullptr;
    if (!s_have) return;
    void* const box = WireNearest(L"prop_box_C", spot());
    const auto charge = [&](const char* who) {
        void* const soft = WireNearest(L"prop_physgun_soft_C", ue_wrap::FVector{s_base.X + 300.f, s_base.Y + 150.f, s_base.Z + 30.f});
        void* const f = soft ? R::FindDispatchFunction(R::ClassOf(soft), L"microwaveElec", nullptr) : nullptr;
        alignas(16) unsigned char parms[256] = {};
        if (f) R::CallFunction(soft, f, parms);
        UE_LOGI("[PHYSGUN] %s: charged its soft physgun (ok=%d)", who, f ? 1 : 0);
    };
    static bool s_charged = false;
    if (host && !s_charged && t >= 84000u) {
        s_charged = true;
        charge("host");
    }
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        if (!s_charged && t >= 72000u) {
            s_charged = true;
            charge("slot 1");
        }
        void* const gun = coop::hand_item::LocalHandActor();
        const int32_t po = gun ? R::FindPropertyOffset(R::ClassOf(gun), L"objectPickup") : -1;
        if (s_did == 0 && t >= 66000u) {
            s_did = 1;
            UE_LOGI("[PHYSGUN] slot 1: a physgun into its hand (ok=%d)",
                    coop::dev::drill_hand::TakeIntoHandNow(L"physgun", L"prop_physgun_C") ? 1 : 0);
        }
        if (s_did == 1 && t >= 68000u) {
            s_did = 2;
            if (po >= 0) *reinterpret_cast<void**>(static_cast<char*>(gun) + po) = box;
            UE_LOGI("[PHYSGUN] slot 1: its pickup set to the box (ok=%d)", po >= 0 && box ? 1 : 0);
        }
        if (s_did == 2 && t >= 70000u) {
            s_did = 3;
            ue_wrap::FVector at{};
            const bool ok = box && E::TryGetActorLocation(box, at) && E::SetActorLocation(box, ue_wrap::FVector{at.X, at.Y, at.Z + 100.f});
            UE_LOGI("[PHYSGUN] slot 1: the box moved up 1 m on its copy (ok=%d)", ok ? 1 : 0);
        }
        if (s_did == 3 && t >= 80000u) {
            s_did = 4;
            if (po >= 0) *reinterpret_cast<void**>(static_cast<char*>(gun) + po) = nullptr;
            UE_LOGI("[PHYSGUN] slot 1: its pickup cleared");
        }
        if (s_did == 4 && t >= 86000u) {
            s_did = 5;
            const std::wstring row = RowOfClass(L"prop_physgun_soft_C");
            UE_LOGI("[PHYSGUN] slot 1: a soft physgun into its hand (ok=%d)",
                    !row.empty() && coop::dev::drill_hand::TakeIntoHandNow(row.c_str(), L"prop_physgun_soft_C") ? 1 : 0);
        }
        if (s_did == 5 && t >= 88000u) {
            s_did = 6;
            void* const held = coop::hand_item::LocalHandActor();
            void* const f = held ? R::FindDispatchFunction(R::ClassOf(held), L"microwaveElec", nullptr) : nullptr;
            alignas(16) unsigned char parms[256] = {};
            if (f) R::CallFunction(held, f, parms);
            UE_LOGI("[PHYSGUN] slot 1: charged the soft physgun in its hand (ok=%d)", f ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 108000u || t < s_report) return;
    s_report = t + 3000u;
    ue_wrap::FVector at{};
    E::TryGetActorLocation(box, at);
    UE_LOGI("[PHYSGUN] %s t=%llu: box at (%.0f, %.0f, %.0f) | soft %d gravgun %d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), at.X, at.Y, at.Z, GroupACount(L"prop_physgun_soft_C", s_base),
            GroupACount(L"prop_gravgun_C", s_base));
    if (host && t >= 102000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=births2: a held tool's or a verb's births. HOST 60 s: a rolling snowball 3 m before it, slot 1 sent
// 1.5 m before it. Slot 1: 66 s a garbage gun into its hand, 68 s its LMB; 72 s a star spawner into its hand, 74 s its LMB;
// 78 s its snowman of the snowball (action 4); 100 s a garbage gun into its hand again, 102 s its LMB. Every peer, each 3 s from
// 62 s (`[BIRTHS2]`): the clumps within 30 m, the stars, snowballs and snowmen there.
bool Births2Mode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "births2";
    return v;
}

}  // namespace coop::dev::entity_probe::detail
