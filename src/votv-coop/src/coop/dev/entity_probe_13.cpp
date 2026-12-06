// src/coop/dev/entity_probe_13.cpp -- part 13 of 19 of entity_probe (see coop/dev/entity_probe.h); its arms are told where
// each is defined. TEST-ONLY.

#include "entity_probe_detail.h"   // co-located private header

#include "coop/voice/repeater_voice.h"

namespace coop::dev::entity_probe::detail {

void GroupEStep(coop::net::Session& session, bool host, uint64_t t) {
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
        const bool w = SpawnStamped(L"prop_copperwire_C", ue_wrap::FVector{s_base.X, s_base.Y + 80.f, s_base.Z + 30.f}) != nullptr;
        UE_LOGI("[GROUPE] host: laid a copper wire (ok=%d)", w ? 1 : 0);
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
    void* const wire = WireNearest(L"prop_copperwire_C", ue_wrap::FVector{s_base.X, s_base.Y + 80.f, s_base.Z});
    const int32_t uo = wire ? R::FindPropertyOffset(R::ClassOf(wire), L"uses") : -1;
    if (host && s_step == 1 && t >= 66000u && uo >= 0) {
        s_step = 2;
        *reinterpret_cast<int32_t*>(static_cast<char*>(wire) + uo) = 2;
        UE_LOGI("[GROUPE] host: the wire's uses to 2");
    }
    const bool one = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    if (one) {
        static int s_did = 0;
        if (s_did == 0 && t >= 68000u) {
            s_did = 1;
            const bool ok = coop::dev::drill_hand::TakeIntoHandNow(L"cigp", L"prop_cigpack_C");
            void* const held = coop::hand_item::LocalHandActor();
            const int32_t ao = held ? R::FindPropertyOffset(R::ClassOf(held), L"amount") : -1;
            if (ao >= 0) *reinterpret_cast<int32_t*>(static_cast<char*>(held) + ao) = 1;
            UE_LOGI("[GROUPE] slot 1: a cig pack with one cig into its hand (ok=%d, amount set=%d)", ok ? 1 : 0, ao >= 0 ? 1 : 0);
        }
        if (s_did == 1 && t >= 70000u) {
            s_did = 2;
            void* const held = coop::hand_item::LocalHandActor();
            ue_wrap::ParamFrame f(held ? R::FindDispatchFunctionCached(R::ClassOf(held), L"playerHandUse_RMB") : nullptr);
            UE_LOGI("[GROUPE] slot 1: its last cig taken (ok=%d)",
                    f.valid() && f.Set<void*>(L"player", me) && ue_wrap::Call(held, f) ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 100000u || t < s_report) return;
    s_report = t + 3000u;
    coop::RemotePlayer* const p1 = coop::players::Registry::Get().Puppet(1);
    void* const oneBody = one ? me : (p1 && p1->valid() ? p1->GetActor() : nullptr);
    ue_wrap::FVector ob{};
    E::TryGetActorLocation(oneBody, ob);
    int packs = 0;
    static R::InstanceOffset s_name(L"name");
    for (void* o : R::FindObjectsByClass(L"prop_C")) {
        ue_wrap::FVector q{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
        const int32_t no = s_name.Of(o);
        if (no < 0 || R::ToString(*reinterpret_cast<R::FName*>(static_cast<char*>(o) + no)) != L"cigop") continue;
        if ((q.X - ob.X) * (q.X - ob.X) + (q.Y - ob.Y) * (q.Y - ob.Y) <= 3000.f * 3000.f) ++packs;
    }
    UE_LOGI("[GROUPE] %s t=%llu: empty packs %d | wire uses %d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), packs, uo >= 0 ? *reinterpret_cast<int32_t*>(static_cast<char*>(wire) + uo) : -1);
    if (host && t >= 92000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=groupf: a client's take of a mounted torch and a thrown plunger's flight. HOST 60 s: slot 1 sent
// 1.5 m before the map's torch holder at (-1420, 290, 5525), whose torch its begin play made (on the host alone: a client's
// copy makes none). Slot 1: 68 s its take of the holder's torch (action 7, asked of the host); 76 s a plunger into its
// hand, 78 s its throw.
// HOST: 84 s a plunger into its hand, 86 s its throw. Every peer, each 3 s from 62 s (`[GROUPF]`): the torches at the
// holder's hold, the holder's own torch, slot 1's hand (a torch or not), the frozen plungers within 30 m of slot 1, and
// the plungers this peer threw, flew for others and ended.
bool GroupFMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "groupf";
    return v;
}

void GroupFStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static int s_step = 0;
    const ue_wrap::FVector spot{-1420.f, 290.f, 5525.f};
    auto throwHeld = [&](const char* who) {
        std::wstring name;
        void* held = nullptr;
        bool ok = ue_wrap::miner::ReadHold(me, name, held) && held;
        if (ok) {
            ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(held), L"playerHandUse_RMB"));
            ok = f.valid() && f.Set<void*>(L"player", me) && ue_wrap::Call(held, f);
        }
        UE_LOGI("[GROUPF] %s: its %ls thrown (ok=%d)", who, name.c_str(), ok ? 1 : 0);
    };
    void* const holder = WireNearest(L"prop_torchHolder_C", spot);
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 3;
        ue_wrap::FVector at{};
        const bool found = holder && E::TryGetActorLocation(holder, at);
        UE_LOGI("[GROUPF] host: the map's torch holder at (%.0f, %.0f, %.0f) (found=%d)", at.X, at.Y, at.Z, found ? 1 : 0);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{spot.X, spot.Y - 150.f, spot.Z - 20.f}, ue_wrap::FRotator{});
    }
    if (host && s_step == 3 && t >= 84000u) {
        s_step = 4;
        UE_LOGI("[GROUPF] host: a plunger into its hand (ok=%d)",
                coop::dev::drill_hand::TakeIntoHandNow(L"plunger", L"prop_plunger_C") ? 1 : 0);
    }
    if (host && s_step == 4 && t >= 86000u) {
        s_step = 5;
        throwHeld("host");
    }
    const bool one = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    if (one) {
        static int s_did = 0;
        if (s_did == 0 && t >= 68000u) {
            s_did = 1;
            UE_LOGI("[GROUPF] slot 1: its take of the holder's torch (ran=%d)",
                    holder && ue_wrap::prop_use::CallActionOptionIndex(holder, me, nullptr, {}, 7, nullptr) ? 1 : 0);
        }
        if (s_did == 1 && t >= 76000u) {
            s_did = 2;
            UE_LOGI("[GROUPF] slot 1: a plunger into its hand (ok=%d)",
                    coop::dev::drill_hand::TakeIntoHandNow(L"plunger", L"prop_plunger_C") ? 1 : 0);
        }
        if (s_did == 2 && t >= 78000u) {
            s_did = 3;
            throwHeld("slot 1");
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 100000u || t < s_report) return;
    s_report = t + 3000u;
    ue_wrap::FVector hold{};
    int mounted = 0;
    if (holder) {
        const int32_t ho = R::FindPropertyOffset(R::ClassOf(holder), L"hold");
        void* const comp = ho >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(holder) + ho) : nullptr;
        if (!(comp && E::TryGetComponentLocation(comp, hold))) E::TryGetActorLocation(holder, hold);
        for (void* o : R::FindObjectsByClass(L"prop_torch_C")) {
            ue_wrap::FVector q{};
            if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
            if ((q.X - hold.X) * (q.X - hold.X) + (q.Y - hold.Y) * (q.Y - hold.Y) + (q.Z - hold.Z) * (q.Z - hold.Z) <= 40.f * 40.f)
                ++mounted;
        }
    }
    const int32_t to = holder ? R::FindPropertyOffset(R::ClassOf(holder), L"torch") : -1;
    void* const own = to >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(holder) + to) : nullptr;
    bool oneTorch = false;
    if (one) {
        std::wstring name;
        void* held = nullptr;
        oneTorch = ue_wrap::miner::ReadHold(me, name, held) && held && R::NameEquals(R::NameOf(R::ClassOf(held)), L"prop_torch_C");
    } else {
        oneTorch = coop::hand_item::HeldClassIsA(1, L"prop_torch_C");
    }
    coop::RemotePlayer* const p1 = coop::players::Registry::Get().Puppet(1);
    void* const oneBody = one ? me : (p1 && p1->valid() ? p1->GetActor() : nullptr);
    ue_wrap::FVector ob{};
    E::TryGetActorLocation(oneBody, ob);
    int frozen = 0;
    for (void* o : R::FindObjectsByClass(L"prop_plunger_C")) {
        ue_wrap::FVector q{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
        if ((q.X - ob.X) * (q.X - ob.X) + (q.Y - ob.Y) * (q.Y - ob.Y) > 3000.f * 3000.f) continue;
        int32_t off = -1;
        uint8_t mask = 0;
        if (R::FindBoolProperty(R::ClassOf(o), L"frozen", off, mask) && off >= 0 && (static_cast<uint8_t*>(o)[off] & mask)) ++frozen;
    }
    UE_LOGI("[GROUPF] %s t=%llu: torches at the hold %d | holder's own torch %d | slot 1 holds a torch %d | frozen plungers %d",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), mounted, own && R::IsLive(own) ? 1 : 0,
            oneTorch ? 1 : 0, frozen);
    if (host && t >= 98000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=groupg: a balloon tied to a nail, a baguette's plush and a goose's Rufus. HOST 60 s: two boxes 3 m
// before it 60 cm apart, two baguettes and a goose to their side, slot 1 sent 1.5 m before them; 64 s the boxes nailed
// together (the nailgun's own nailNail); 66 s a balloon pack into its hand, 67 s its left use on the nail. Slot 1: 70 s a
// balloon pack into its hand, 71 s its left use on the nail; 76 s a cigarette lit here and its seat set, 77 s its eat of a
// baguette (asked of the host; its replay's `eaten` makes the plush of the other), 84 s the seat cleared; 88 s its copy
// of the goose broken. Every peer, each 3 s from 62 s (`[GROUPG]`): the balloons by the nail and those tied, the
// baguettes and plushes by them, and the Rufus here.
bool GroupGMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "groupg";
    return v;
}

class GroupGVoice final : public coop::dev::nail_act::Voice {
public:
    void Info(const char* line) override { UE_LOGI("[GROUPG] %s", line); }
    void Warn(const char* line) override { UE_LOGW("[GROUPG] %s", line); }
    void Event(const char* line) override { UE_LOGI("[GROUPG] %s", line); }
    void Unmeasured(const char* act, const char* line) override { UE_LOGW("[GROUPG] %s: %s", act, line); }
    std::string TransformOf(void* actor) override {
        ue_wrap::FVector at{};
        char b[96] = "unread";
        if (E::TryGetActorLocation(actor, at)) std::snprintf(b, sizeof(b), "(%.0f,%.0f,%.0f)", at.X, at.Y, at.Z);
        return b;
    }
    std::string LabelOf(void* actor) override { return actor ? "box" : "none"; }
    std::string NailState(void*) override { return "-"; }
};

void GroupGStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    auto at = [&](float dx, float dy) { return ue_wrap::FVector{s_base.X + dx, s_base.Y + dy, s_base.Z + 30.f}; };
    auto tieTo = [&](void* nail, const char* who) {
        // A pack of this machine's own: its left use is the hand's Blueprint, which reads only the player's hit and itself.
        static ue_wrap::CachedObjRef s_pack;
        if (!s_pack.Get()) {
            const CR::Resolved r = CR::ResolveClass(L"prop_balloonPack_C", CR::AnyFamily(), CR::Load::Immediate);
            void* const cls = r.state == CR::ClassState::Found ? r.cls : nullptr;
            ue_wrap::FVector m{};
            E::TryGetActorLocation(me, m);
            s_pack.Set(cls ? E::SpawnActor(cls, ue_wrap::FVector{m.X, m.Y, m.Z + 400.f}) : nullptr);
        }
        void* const pack = s_pack.Get();
        ue_wrap::FVector q{};
        bool ok = nail && pack && E::TryGetActorLocation(nail, q) &&
                  ue_wrap::hit_result::WriteField(me, L"hitresult", nail, E::RootComponentOf(nail), q);
        if (ok) {
            ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(pack), L"playerHandUse_LMB"));
            ok = f.valid() && f.Set<void*>(L"player", me) && ue_wrap::Call(pack, f);
        }
        UE_LOGI("[GROUPG] %s: its balloon pack used on the nail (ok=%d; nail %d, pack %d)", who, ok ? 1 : 0, nail ? 1 : 0,
                pack ? 1 : 0);
    };
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        ue_wrap::FVector me0{};
        E::TryGetActorLocation(me, me0);
        s_base = {me0.X + 300.f, me0.Y, me0.Z};
        s_have = true;
        void* const box = R::FindClass(L"prop_box_C");
        int ok = (box && E::SpawnActor(box, at(0.f, 0.f))) ? 1 : 0;
        ok = ok * 10 + ((box && E::SpawnActor(box, at(0.f, 60.f))) ? 1 : 0);
        ok = ok * 10 + (SpawnStamped(L"prop_cookingFood_french_C", at(-100.f, -150.f)) ? 1 : 0);
        ok = ok * 10 + (SpawnStamped(L"prop_cookingFood_french_C", at(-100.f, -110.f)) ? 1 : 0);
        ok = ok * 10 + (SpawnStamped(L"prop_goose_C", at(0.f, -300.f)) ? 1 : 0);
        UE_LOGI("[GROUPG] host: laid two boxes, two baguettes and a goose (ok=%05d)", ok);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{me0.X + 150.f, me0.Y - 60.f, me0.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector h{};
            if (E::TryGetActorLocation(hp->GetActor(), h)) {
                s_base = {h.X + 300.f, h.Y, h.Z};
                s_have = WireNearest(L"prop_goose_C", at(0.f, -300.f)) != nullptr;
            }
        }
    if (!s_have) return;
    if (host && s_step == 1 && t >= 64000u) {
        s_step = 2;
        static GroupGVoice v;
        void* const a = WireNearest(L"prop_box_C", at(0.f, 0.f));
        void* const b = WireNearest(L"prop_box_C", at(0.f, 60.f));
        void* nail = nullptr;
        const bool ok = a && b && a != b &&
                        coop::dev::nail_act::NailThePair(v, "groupg", "G1",
                                                         ue_wrap::asset_load::LoadObjectByPath(L"/Game/objects/nail.nail_C"), a, b, nail);
        UE_LOGI("[GROUPG] host: the boxes nailed (ok=%d)", ok ? 1 : 0);
    }
    if (host && s_step == 2 && t >= 66000u) {
        s_step = 3;

    }
    if (host && s_step == 3 && t >= 67000u) {
        s_step = 4;
        tieTo(WireNearest(L"nail_C", at(0.f, 30.f)), "host");
    }
    const bool one = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    static ue_wrap::CachedObjRef s_cig;
    if (one) {
        static int s_did = 0;
        if (s_did == 0 && t >= 70000u) {
            s_did = 1;

        }
        if (s_did == 1 && t >= 71000u) {
            s_did = 2;
            tieTo(WireNearest(L"nail_C", at(0.f, 30.f)), "slot 1");
        }
        const int32_t so = R::FindPropertyOffset(R::ClassOf(me), L"sittingOn");
        if (s_did == 2 && t >= 76000u) {
            s_did = 3;
            const CR::Resolved cig = CR::ResolveClass(L"cig_C", CR::AnyFamily(), CR::Load::Immediate);
            ue_wrap::FVector q{};
            E::TryGetActorLocation(me, q);
            void* const c = cig.state == CR::ClassState::Found && cig.cls ? E::SpawnActor(cig.cls, ue_wrap::FVector{q.X, q.Y, q.Z + 300.f}) : nullptr;
            s_cig.Set(c);
            void* const seat = WireNearest(L"prop_box_C", at(0.f, 0.f));
            if (so >= 0) *reinterpret_cast<void**>(static_cast<char*>(me) + so) = seat;
            UE_LOGI("[GROUPG] slot 1: a cigarette lit here (ok=%d) and its seat set (ok=%d)", c ? 1 : 0, so >= 0 && seat ? 1 : 0);
        }
        if (s_did == 3 && t >= 77000u) {
            s_did = 4;
            // Its last bite's `eaten`, as the granted eat's replay runs it on this machine.
            void* const bag = WireNearest(L"prop_cookingFood_french_C", at(-100.f, -150.f));
            ue_wrap::ParamFrame f(bag ? R::FindDispatchFunctionCached(R::ClassOf(bag), L"eaten") : nullptr);
            UE_LOGI("[GROUPG] slot 1: its baguette eaten (ran=%d)", f.valid() && f.Set<void*>(L"player", me) && ue_wrap::Call(bag, f) ? 1 : 0);
        }
        if (s_did == 4 && t >= 84000u) {
            s_did = 5;
            if (so >= 0) *reinterpret_cast<void**>(static_cast<char*>(me) + so) = nullptr;
            if (void* const c = s_cig.Get()) E::DestroyActor(c);
            UE_LOGI("[GROUPG] slot 1: its seat cleared, the cigarette gone");
        }
        if (s_did == 5 && t >= 88000u) {
            s_did = 6;
            void* const goose = WireNearest(L"prop_goose_C", at(0.f, -300.f));
            ue_wrap::ParamFrame f(goose ? R::FindDispatchFunctionCached(R::ClassOf(goose), L"broken") : nullptr);
            UE_LOGI("[GROUPG] slot 1: its goose broken (ran=%d)", f.valid() && ue_wrap::Call(goose, f) ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 110000u || t < s_report) return;
    s_report = t + 3000u;
    const ue_wrap::FVector nailAt = at(0.f, 30.f);
    int balloons = 0, tied = 0;
    for (const wchar_t* cls : {L"prop_balloon_C", L"prop_balloon_b_C", L"prop_balloon_h_C"})
        for (void* o : R::FindObjectsByClass(cls)) {
            ue_wrap::FVector q{};
            if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
            if ((q.X - nailAt.X) * (q.X - nailAt.X) + (q.Y - nailAt.Y) * (q.Y - nailAt.Y) > 1500.f * 1500.f) continue;
            ++balloons;
            const int32_t no = R::FindPropertyOffset(R::ClassOf(o), L"nail");
            if (no >= 0 && *reinterpret_cast<void**>(static_cast<char*>(o) + no)) ++tied;
        }
    int rufus = 0;
    for (void* o : R::FindObjectsByClass(L"rufus_C"))
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) ++rufus;
    UE_LOGI("[GROUPG] %s t=%llu: balloons %d, tied %d | baguettes %d, plushes %d | geese %d, Rufus %d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), balloons, tied, GroupACount(L"prop_cookingFood_french_C", s_base),
            GroupACount(L"prop_moniquePlush_C", s_base), GroupACount(L"prop_goose_C", s_base), rufus);
    if (host && t >= 102000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=groupr: a mic repeater's recording, play and stream (run with the voice's test tone and activation
// mode, so a peer's voice transmits throughout). HOST 60 s: a mic repeater 3 m before it, slot 1 sent 1.5 m before it.
// Slot 1: 66 s its record (action 5), 72 s its record again (the end). HOST: 76 s its play (action 8; it has no recording
// of its own). Slot 1: 86 s its stream (action 13), 92 s its stream again (the end). Every peer, each 3 s from 62 s
// (`[GROUPR]`): its recording's state and the lane's counters.
bool GroupRMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "groupr";
    return v;
}

void GroupRStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    const ue_wrap::FVector spot{s_base.X, s_base.Y, s_base.Z + 30.f};
    auto act = [&](uint8_t action, const char* who) {
        void* const rep = WireNearest(L"prop_micRepeater_C", spot);
        UE_LOGI("[GROUPR] %s: action %u on the repeater (ran=%d)", who, static_cast<unsigned>(action),
                rep && ue_wrap::prop_use::CallActionOptionIndex(rep, me, nullptr, {}, action, nullptr) ? 1 : 0);
    };
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 300.f, at.Y, at.Z};
        s_have = true;
        UE_LOGI("[GROUPR] host: laid a mic repeater (ok=%d)",
                SpawnStamped(L"prop_micRepeater_C", ue_wrap::FVector{s_base.X, s_base.Y, s_base.Z + 30.f}) ? 1 : 0);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 150.f, at.Y, at.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 300.f, at.Y, at.Z};
                s_have = WireNearest(L"prop_micRepeater_C", ue_wrap::FVector{s_base.X, s_base.Y, s_base.Z + 30.f}) != nullptr;
            }
        }
    if (!s_have) return;
    if (host && s_step == 1 && t >= 76000u) {
        s_step = 2;
        act(8, "host");
    }
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        static const uint64_t kAt[] = {66000u, 72000u, 86000u, 92000u};
        static const uint8_t kAct[] = {5, 5, 13, 13};
        while (s_did < 4 && t >= kAt[s_did]) {
            act(kAct[s_did], "slot 1");
            ++s_did;
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 110000u || t < s_report) return;
    s_report = t + 3000u;
    void* const rep = WireNearest(L"prop_micRepeater_C", spot);
    const int32_t ro = rep ? R::FindPropertyOffset(R::ClassOf(rep), L"recorded") : -1;
    void* const rec = ro >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(rep) + ro) : nullptr;
    namespace RV = coop::voice::repeater_voice;
    UE_LOGI("[GROUPR] %s t=%llu: own recording %d | recorded %u, clip frames %u, played from clips %u, from streams %u",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), rec ? 1 : 0, RV::Recorded(), RV::ClipFrames(),
            RV::PlayedFromClips(), RV::PlayedFromStreams());
    if (host && t >= 106000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=groupk: the subclasses the lanes now take as their parents. HOST 60 s: a store pizza (pizza_1), a
// rune (rune_0), a hidden argem (radArgem_3), a big full gas can and a mop bucket 3 m before it, 80 cm apart, and slot 1
// sent 1.5 m before them; 63 s the mop bucket to 40 cm of water, the can to 7 of fuel, the argem's reveal (`ht`). Slot 1:
// 68 s the pizza's lid (action 10), 72 s the rune's grab (action 4), 76 s flour into its hand, 78 s the flour on the mop
// bucket. Every peer, each 3 s from 62 s (`[GROUPK]`): the pizza's lid, the rune active, the argem shown, the can's fuel,
// the bucket's water and the dough balls by it.
bool GroupKMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "groupk";
    return v;
}

void GroupKStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    auto spot = [&](int k) { return ue_wrap::FVector{s_base.X, s_base.Y + 80.f * static_cast<float>(k - 2), s_base.Z + 30.f}; };
    const wchar_t* const kCls[5] = {L"prop_pizza_1_C", L"prop_rune_0_C", L"prop_radArgem_3_C", L"prop_gascan_big_full_C",
                                    L"prop_bucket_mop_C"};
    auto bool_ = [](void* o, const wchar_t* f) {
        const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), f) : -1;
        return off >= 0 ? (*reinterpret_cast<uint8_t*>(static_cast<char*>(o) + off) != 0 ? 1 : 0) : -1;
    };
    auto float_ = [](void* o, const wchar_t* f) {
        const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), f) : -1;
        return off >= 0 ? *reinterpret_cast<float*>(static_cast<char*>(o) + off) : -1.f;
    };
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 300.f, at.Y, at.Z};
        s_have = true;
        int ok = 0;
        for (int k = 0; k < 5; ++k) ok = ok * 10 + (SpawnStamped(kCls[k], spot(k)) ? 1 : 0);
        UE_LOGI("[GROUPK] host: laid the five (ok=%05d)", ok);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 150.f, at.Y, at.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 300.f, at.Y, at.Z};
                s_have = WireNearest(kCls[4], spot(4)) != nullptr;
            }
        }
    if (!s_have) return;
    void* o[5];
    for (int k = 0; k < 5; ++k) o[k] = WireNearest(kCls[k], spot(k));
    if (host && s_step == 1 && t >= 63000u) {
        s_step = 2;
        ue_wrap::bucket::Plain bp;
        const bool filled = o[4] && ue_wrap::bucket::ReadPlain(o[4], bp) &&
                            ue_wrap::bucket::WritePlain(o[4], bp.maxHeight > 0.f ? bp.maxHeight : 20.f, bp.soap, bp.alcoholP, bp.alcohol,
                                                        bp.alcReady);   // full: the mop bucket holds less than a plain one
        if (filled) coop::bucket_sync::MarkDirty(o[4]);
        const int32_t ao = o[3] ? R::FindPropertyOffset(R::ClassOf(o[3]), L"amount") : -1;
        if (ao >= 0) *reinterpret_cast<float*>(static_cast<char*>(o[3]) + ao) = 7.f;
        ue_wrap::ParamFrame f(o[2] ? R::FindDispatchFunctionCached(R::ClassOf(o[2]), L"ht") : nullptr);
        UE_LOGI("[GROUPK] host: the bucket filled (ok=%d), the can's fuel set (ok=%d), the argem revealed (ok=%d)", filled ? 1 : 0,
                ao >= 0 ? 1 : 0, f.valid() && ue_wrap::Call(o[2], f) ? 1 : 0);
    }
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        if (s_did == 0 && t >= 68000u) {
            s_did = 1;
            UE_LOGI("[GROUPK] slot 1: the pizza's lid (ran=%d)",
                    o[0] && ue_wrap::prop_use::CallActionOptionIndex(o[0], me, nullptr, {}, 10, nullptr) ? 1 : 0);
        }
        if (s_did == 1 && t >= 72000u) {
            s_did = 2;
            UE_LOGI("[GROUPK] slot 1: the rune's grab (ran=%d)",
                    o[1] && ue_wrap::prop_use::CallActionOptionIndex(o[1], me, nullptr, {}, 4, nullptr) ? 1 : 0);
        }
        if (s_did == 2 && t >= 76000u) {
            s_did = 3;
            UE_LOGI("[GROUPK] slot 1: flour into its hand (ok=%d)",
                    coop::dev::drill_hand::TakeIntoHandNow(L"flour", L"prop_flour_C") ? 1 : 0);
        }
        if (s_did == 3 && t >= 78000u) {
            s_did = 4;
            void* const item = coop::hand_item::LocalHandActor();
            bool ok = false;
            if (o[4] && item) {
                const int32_t la = R::FindPropertyOffset(R::ClassOf(me), L"lookAtActor");
                if (la >= 0) *reinterpret_cast<void**>(static_cast<char*>(me) + la) = o[4];
                ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(item), L"playerHandUse_LMB"));
                ok = f.valid() && f.Set<void*>(L"player", me) && ue_wrap::Call(item, f);
            }
            UE_LOGI("[GROUPK] slot 1: its flour on the mop bucket (ok=%d)", ok ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 110000u || t < s_report) return;
    s_report = t + 3000u;
    ue_wrap::bucket::Plain bp{};
    const bool read = o[4] && ue_wrap::bucket::ReadPlain(o[4], bp);
    UE_LOGI("[GROUPK] %s t=%llu: pizza open %d | rune active %d | argem shown %d | can fuel %.1f | bucket water %.1f, dough balls %d",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), bool_(o[0], L"open"), bool_(o[1], L"active"),
            bool_(o[2], L"b"), static_cast<double>(float_(o[3], L"amount")), read ? static_cast<double>(bp.height) : -1.0,
            ToolsNear(L"doughball", spot(4)));
    if (host && t >= 100000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=groupv: what a client's verb on a shared prop makes (coop/props/verb_birth). HOST 60 s: a log, a
// bait box, a cookie tray, a mushroom, an empty bottle and a gas can (10 of fuel) 3 m before it, 80 cm apart, and slot 1 sent
// 1.5 m before them. Slot 1: 66 s the log broken (as its chop's last hit runs it), 68 s the bait box opened (action 4), 70 s
// the cookie tray's take (action 4), 72 s the mushroom cut (slice), 74 s the bottle filled from the can (gascanFuel). Every
// peer, each 3 s from 62 s (`[GROUPV]`): what each made, by it.
bool GroupVMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "groupv";
    return v;
}

void GroupVStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    auto spot = [&](int k) { return ue_wrap::FVector{s_base.X, s_base.Y + 80.f * static_cast<float>(k - 3), s_base.Z + 30.f}; };
    const wchar_t* const kCls[6] = {L"prop_logcut_C", L"prop_ubaitBox_C", L"prop_cookietray_C", L"prop_food_mushroom_C",
                                    L"prop_emptyBottle_C", L"prop_gascan_C"};
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 300.f, at.Y, at.Z};
        s_have = true;
        int ok = 0;
        for (int k = 0; k < 6; ++k) ok = ok * 10 + (SpawnStamped(kCls[k], spot(k)) ? 1 : 0);
        UE_LOGI("[GROUPV] host: laid the six (ok=%06d)", ok);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 150.f, at.Y, at.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 300.f, at.Y, at.Z};
                s_have = WireNearest(kCls[5], spot(5)) != nullptr;
            }
        }
    if (!s_have) return;
    if (host && s_step == 1 && t >= 63000u) {
        s_step = 2;
        void* const can = WireNearest(kCls[5], spot(5));
        const int32_t ao = can ? R::FindPropertyOffset(R::ClassOf(can), L"amount") : -1;
        if (ao >= 0) *reinterpret_cast<float*>(static_cast<char*>(can) + ao) = 20.f;   // a bottle's fill takes 15
        UE_LOGI("[GROUPV] host: the can's fuel to 20 (ok=%d)", ao >= 0 ? 1 : 0);
    }
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        static const uint64_t kAt[] = {66000u, 68000u, 70000u, 72000u, 74000u};
        while (s_did < 5 && t >= kAt[s_did]) {
            const int k = s_did++;
            void* const o = WireNearest(kCls[k], spot(k));
            bool ran = false;
            if (o && (k == 1 || k == 2)) {
                ran = ue_wrap::prop_use::CallActionOptionIndex(o, me, nullptr, {}, 4, nullptr);
            } else if (o) {
                ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(o), k == 0 ? L"broken" : k == 3 ? L"slice" : L"gascanFuel"));
                if (f.valid()) {
                    if (k == 4) {
                        f.Set<void*>(L"gascan", WireNearest(kCls[5], spot(5)));
                        f.Set<void*>(L"player", me);
                    }
                    ran = ue_wrap::Call(o, f);
                }
            }
            UE_LOGI("[GROUPV] slot 1: %ls's verb (ran=%d)", kCls[k], ran ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 110000u || t < s_report) return;
    s_report = t + 3000u;
    int baits = 0;
    for (const wchar_t* b : {L"prop_fishbait_ultra_luck_C", L"prop_fishbait_ultra_lure_C", L"prop_fishbait_ultra_nobite_C",
                             L"prop_fishbait_ultra_ultimate_C"})
        baits += GroupACount(b, s_base);
    UE_LOGI("[GROUPV] %s t=%llu: logs %d, log pieces %d | bait boxes %d, baits %d | trays %d, cookies %d | mushrooms %d, slices %d | "
            "empty bottles %d, gas bottles %d", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u),
            GroupACount(kCls[0], s_base), ToolsNear(L"logcut_0", s_base) + ToolsNear(L"coal_s", s_base), GroupACount(kCls[1], s_base), baits,
            GroupACount(kCls[2], s_base), ToolsNear(L"cookie", s_base), GroupACount(kCls[3], s_base), ToolsNear(L"fishbaitm", s_base),
            GroupACount(kCls[4], s_base), GroupACount(L"prop_gasBottle_C", s_base));
    if (host && t >= 100000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=groupx: a client's shared prop's explosion (coop/world/explosion_sync). HOST 60 s: a bomb barrel 4 m
// before it and slot 1 sent 1.5 m before the host. Slot 1: 70 s its copy of the barrel broken (as its last hit runs it).
// Every peer, each 3 s from 62 s (`[GROUPX]`): the barrels there, the explosions applied here and the prop explosions made
// (host) or asked (client).
bool GroupXMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "groupx";
    return v;
}

}  // namespace coop::dev::entity_probe::detail
