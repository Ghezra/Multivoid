// src/coop/dev/entity_probe_09.cpp -- part 9 of 19 of entity_probe (see coop/dev/entity_probe.h); its arms are told where
// each is defined. TEST-ONLY.

#include "entity_probe_detail.h"   // co-located private header

namespace coop::dev::entity_probe::detail {

void Batch5Step(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const int slot = coop::players::Registry::Get().LocalPeerId();
    static ue_wrap::FVector s_base{}, s_home{};
    static bool s_haveBase = false, s_powered = false;
    static int s_step = 0;
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        E::TryGetActorLocation(me, s_home);
        s_base = {s_home.X + 300.f, s_home.Y, s_home.Z};
        s_haveBase = true;
        int ok = 0;
        float y = -150.f;
        for (const wchar_t* c : {L"prop_duc_C", L"prop_llama_C", L"prop_dreamplush_C"}) {
            ok = ok * 10 + (SpawnStamped(c, ue_wrap::FVector{s_base.X, s_base.Y + y, s_base.Z}) ? 1 : 0);
            y += 150.f;
        }
        ok = ok * 10 + (SpawnStamped(L"prop_motionLight_C", ue_wrap::FVector{s_base.X + 1200.f, s_base.Y, s_base.Z}) ? 1 : 0);
        UE_LOGI("[BATCH5] host: the four laid (ok=%04d)", ok);
        for (int k = 1; k <= 2; ++k)
            coop::teleport_client::OrderToPose(session, k, ue_wrap::FVector{s_home.X + 150.f, s_home.Y + 100.f * k, s_home.Z + 20.f},
                                               ue_wrap::FRotator{});
    }
    static void* s_duc = nullptr;   // held once found: its hop takes it far from the layout
    if (!host && !s_duc) {
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 300.f, at.Y, at.Z};
                s_haveBase = true;
            }
        }
    }
    if (!s_haveBase) return;
    if (!s_duc || !R::IsLive(s_duc)) s_duc = WireNearest(L"prop_duc_C", s_base);
    void* const duc = s_duc;
    void* const llama = WireNearest(L"prop_llama_C", s_base);
    void* const dream = WireNearest(L"prop_dreamplush_C", s_base);
    void* const light = WireNearest(L"prop_motionLight_C", ue_wrap::FVector{s_base.X + 1200.f, s_base.Y, s_base.Z});
    auto call = [&](void* o, const wchar_t* fn, auto&& set) {
        ue_wrap::ParamFrame f(o ? R::FindDispatchFunctionCached(R::ClassOf(o), fn) : nullptr);
        if (!f.valid()) return false;
        set(f);
        return ue_wrap::Call(o, f);
    };
    if (light && !s_powered) {
        const int32_t op = R::FindPropertyOffset(R::ClassOf(light), L"power");
        if (op >= 0) *(static_cast<char*>(light) + op) = 1;
        s_powered = op >= 0;
        UE_LOGI("[BATCH5] %s: its motion light powered (%d)", host ? "host" : "client", s_powered ? 1 : 0);
    }
    if (!host && slot == 1) {
        if (s_step == 0 && t >= 60000u) {
            s_step = 1;
            UE_LOGI("[BATCH5] slot 1: its use of the duck (ran=%d)", call(duc, L"actionOptionIndex", [&](ue_wrap::ParamFrame& f) {
                f.Set<void*>(L"player", me);
                f.Set<uint8_t>(L"action", 4);
            }) ? 1 : 0);
        }
        if (s_step == 1 && t >= 80000u) {
            s_step = 2;
            coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0);
            void* const body = hp && hp->valid() ? hp->GetActor() : nullptr;
            UE_LOGI("[BATCH5] slot 1: the plush's sphere touched by the host's body (ran=%d)",
                    call(dream, L"BndEvt__prop_dreamplush_dreamrad_K2Node_ComponentBoundEvent_0_ComponentBeginOverlapSignature__DelegateSignature",
                         [&](ue_wrap::ParamFrame& f) { f.Set<void*>(L"OtherActor", body); }) ? 1 : 0);
        }
    }
    if (host && s_step == 4 && t >= 90000u) {
        s_step = 5;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(duc, at);
        UE_LOGI("[BATCH5] host: the duck dropped out of the world (from %.0f,%.0f,%.0f; ran=%d)", at.X, at.Y, at.Z,
                duc && E::SetActorLocation(duc, ue_wrap::FVector{at.X, at.Y, -1020000.f}) ? 1 : 0);
    }
    if (host && s_step == 1 && t >= 70000u) {
        s_step = 2;
        UE_LOGI("[BATCH5] host: the llama's scare (ran=%d)", call(llama, L"Jump", [](ue_wrap::ParamFrame&) {}) ? 1 : 0);
    }
    if (host && s_step == 2 && t >= 78000u) {
        s_step = 3;
        UE_LOGI("[BATCH5] host: fire on the plush (ran=%d)",
                call(dream, L"fireDamage", [](ue_wrap::ParamFrame& f) { f.Set<float>(L"damage", 10.f); }) ? 1 : 0);
    }
    if (host && s_step == 3 && t >= 85000u && light) {
        s_step = 4;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(light, at);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 120.f, at.Y, at.Z + 20.f}, ue_wrap::FRotator{});
        UE_LOGI("[BATCH5] host: slot 1 sent to the motion light");
    }
    if (host && s_step == 5 && t >= 100000u) {
        s_step = 6;
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_home.X + 150.f, s_home.Y + 100.f, s_home.Z + 20.f},
                                           ue_wrap::FRotator{});
        UE_LOGI("[BATCH5] host: slot 1 sent back");
    }
    static uint64_t s_next = 0;
    if ((host && t < 50000u) || t > 200000u || t < s_next) return;
    s_next = t + 2000u;
    auto flag = [](void* o, const wchar_t* n) {
        const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), n) : -1;
        return off >= 0 ? (*(static_cast<char*>(o) + off) ? 1 : 0) : -1;
    };
    auto visible = [](void* o, const wchar_t* n) {
        const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), n) : -1;
        void* const c = off >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(o) + off) : nullptr;
        ue_wrap::ParamFrame f(c && R::IsLive(c) ? R::FindDispatchFunctionCached(R::ClassOf(c), L"IsVisible") : nullptr);
        return f.valid() && ue_wrap::Call(c, f) && f.Get<bool>(L"ReturnValue") ? 1 : 0;
    };
    float odds = -9.f;
    if (dream) {
        const int32_t og = R::FindPropertyOffset(R::ClassOf(dream), L"gamemode");
        void* const gm = og >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(dream) + og) : nullptr;
        const int32_t oo = gm && R::IsLive(gm) ? R::FindPropertyOffset(R::ClassOf(gm), L"dreamProbability") : -1;
        if (oo >= 0) odds = *reinterpret_cast<float*>(static_cast<char*>(gm) + oo);
    }
    ue_wrap::FVector d{};
    E::TryGetActorLocation(duc, d);
    UE_LOGI("[BATCH5] %s t=%llu: duck at %.0f,%.0f,%.0f; llama h %d light %d; plush evil %d, dream odds %.0f; motion light %d",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), d.X, d.Y, d.Z, flag(llama, L"h"),
            visible(llama, L"pointlight"), flag(dream, L"isevil"), odds, visible(light, L"pointlight"));
    if (host && t >= 120000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=batch6: an argm, a radiant argem, an unwise arir and a fillable pot. HOST 40 s: the four 3 m
// before it (the arir beside slot 1's place), every client beside them. Slot 1, 60 s: its use of the argm. HOST 65 s: a
// shrimp's hit on the argem; 70-86 s: five shrimps' hits on the arir; 90 and 98 s: two dirt clumps into the pot. Every
// peer, each 2 s (`[BATCH6]`): the argm's `taken`, the argem's `i`, the arir's `i`, the pot's `dirtlevel`.
bool Batch6Mode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "batch6";
    return v;
}

constexpr float kBatch6Ys[4] = {-250.f, -100.f, 100.f, 250.f};   // each prop's place beside the layout's base

void Batch6Step(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const int slot = coop::players::Registry::Get().LocalPeerId();
    static ue_wrap::FVector s_base{};
    static bool s_haveBase = false;
    static int s_step = 0;
    static void* s_found[4] = {};
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 300.f, at.Y, at.Z};
        s_haveBase = true;
        int ok = 0;
        const wchar_t* cls[4] = {L"prop_argm_C", L"prop_radArgem_C", L"prop_unwiseArir_C", L"prop_emptyFillablePot_C"};
        for (int k = 0; k < 4; ++k)
            ok = ok * 10 + (SpawnStamped(cls[k], ue_wrap::FVector{s_base.X, s_base.Y + kBatch6Ys[k], s_base.Z}) ? 1 : 0);
        UE_LOGI("[BATCH6] host: the four laid (ok=%04d)", ok);
        for (int k = 1; k <= 2; ++k)
            coop::teleport_client::OrderToPose(session, k, ue_wrap::FVector{at.X + 150.f, at.Y + 100.f * k, at.Z + 20.f},
                                               ue_wrap::FRotator{});
    }
    if (!host && !s_found[0]) {
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 300.f, at.Y, at.Z};
                s_haveBase = true;
            }
        }
    }
    if (!s_haveBase) return;
    const wchar_t* const names[4] = {L"prop_argm_C", L"prop_radArgem_C", L"prop_unwiseArir_C", L"prop_emptyFillablePot_C"};
    for (int k = 0; k < 4; ++k)
        s_found[k] = WireNearest(names[k], ue_wrap::FVector{s_base.X, s_base.Y + kBatch6Ys[k], s_base.Z});
    void* const argm = s_found[0];
    void* const rad = s_found[1];
    void* const unwise = s_found[2];
    void* const pot = s_found[3];
    const wchar_t* const kHit = L"BndEvt__StaticMesh_K2Node_ComponentBoundEvent_0_ComponentHitSignature__DelegateSignature";
    auto hitWith = [&](void* o, const wchar_t* fn, const wchar_t* cls, int chip) {
        void* const thing = SpawnStamped(cls, ue_wrap::FVector{s_base.X - 150.f, s_base.Y, s_base.Z + 30.f});
        if (thing && chip >= 0) {
            const int32_t oc = R::FindPropertyOffset(R::ClassOf(thing), L"chiptype");
            if (oc >= 0) *(static_cast<uint8_t*>(thing) + oc) = static_cast<uint8_t>(chip);
        }
        ue_wrap::ParamFrame f(o && thing ? R::FindDispatchFunctionCached(R::ClassOf(o), fn) : nullptr);
        if (!f.valid()) return false;
        f.Set<void*>(L"OtherActor", thing);
        return ue_wrap::Call(o, f);
    };
    if (!host && slot == 1 && s_step == 0 && t >= 60000u) {
        s_step = 1;
        ue_wrap::ParamFrame f(argm ? R::FindDispatchFunctionCached(R::ClassOf(argm), L"actionOptionIndex") : nullptr);
        bool ran = false;
        if (f.valid()) {
            f.Set<void*>(L"player", me);
            f.Set<uint8_t>(L"action", 4);
            ran = ue_wrap::Call(argm, f);
        }
        UE_LOGI("[BATCH6] slot 1: its use of the argm (ran=%d)", ran ? 1 : 0);
    }
    if (host && s_step == 1 && t >= 65000u) {
        s_step = 2;
        UE_LOGI("[BATCH6] host: a shrimp's hit on the argem (ran=%d)", hitWith(rad, kHit, L"prop_food_shrimp_C", -1) ? 1 : 0);
    }
    if (host && s_step >= 2 && s_step < 7 && t >= 70000u + 4000u * static_cast<uint64_t>(s_step - 2)) {
        ++s_step;
        UE_LOGI("[BATCH6] host: shrimp %d's hit on the arir (ran=%d)", s_step - 2,
                hitWith(unwise, kHit, L"prop_food_shrimp_C", -1) ? 1 : 0);
    }
    if (host && s_step >= 7 && s_step < 9 && t >= 90000u + 8000u * static_cast<uint64_t>(s_step - 7)) {
        ++s_step;
        UE_LOGI("[BATCH6] host: dirt clump %d into the pot (ran=%d)", s_step - 7,
                hitWith(pot, L"BndEvt__prop_emptyFillablePot_dirtCollide_K2Node_ComponentBoundEvent_0_ComponentBeginOverlapSignature__DelegateSignature",
                        L"prop_garbageClump_C", 9) ? 1 : 0);
    }
    static uint64_t s_next = 0;
    if ((host && t < 50000u) || t > 200000u || t < s_next) return;
    s_next = t + 2000u;
    auto num = [](void* o, const wchar_t* n, bool byte) {
        const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), n) : -1;
        if (off < 0) return -1;
        return byte ? static_cast<int>(*(static_cast<uint8_t*>(o) + off)) : *reinterpret_cast<int32_t*>(static_cast<char*>(o) + off);
    };
    UE_LOGI("[BATCH6] %s t=%llu: argm taken %d; argem i %d; arir i %d; pot dirt %d (eid %u, pots %d)", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), num(argm, L"taken", true), num(rad, L"i", false),
            num(unwise, L"i", false), num(pot, L"dirtlevel", true),
            static_cast<unsigned>(coop::element::Registry::Get().EidForActor(pot)),
            static_cast<int>(R::FindObjectsByClass(L"prop_emptyFillablePot_C").size()));
    if (host && t >= 120000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=parts: a wire piston, a motor, a wire gun and two teleport beams. HOST 40 s: a battery and the
// parts 3 m before it, the second beam 12 m off as the first's `tpto`, every client beside them; 45 s: wires from the
// battery to the piston, the motor and the gun; 60 s: slot 1 sent onto the first beam; 66 s: a wire to the first beam.
// Every peer, each 2 s (`[PARTS]`): the piston's `alpha`, the motor's part's yaw, the shots within 30 m, and where this
// machine's own player stands.
constexpr float kPartsYs[4] = {-300.f, -100.f, 100.f, 300.f};   // piston, motor, gun, first beam

bool PartsMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "parts";
    return v;
}

void PartsStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_haveBase = false;
    static int s_step = 0;
    static void* s_battery = nullptr;
    const wchar_t* const names[4] = {L"prop_wireComponent_piston_C", L"prop_wireComponent_axis_C",
                                     L"prop_wireComponent_rozgun_C", L"prop_wireComponent_tpBeam_C"};
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 300.f, at.Y, at.Z};
        s_haveBase = true;
        int ok = 0;
        s_battery = SpawnStamped(L"prop_wirebattery_C", ue_wrap::FVector{s_base.X - 100.f, s_base.Y, s_base.Z});
        ok = s_battery ? 1 : 0;
        for (int k = 0; k < 4; ++k)
            ok = ok * 10 + (SpawnStamped(names[k], ue_wrap::FVector{s_base.X, s_base.Y + kPartsYs[k], s_base.Z}) ? 1 : 0);
        ok = ok * 10 + (SpawnStamped(names[3], ue_wrap::FVector{s_base.X + 1200.f, s_base.Y + 300.f, s_base.Z}) ? 1 : 0);
        UE_LOGI("[PARTS] host: the battery and parts laid (ok=%06d)", ok);
        for (int k = 1; k <= 2; ++k)
            coop::teleport_client::OrderToPose(session, k, ue_wrap::FVector{at.X + 150.f, at.Y - 100.f * k, at.Z + 20.f},
                                               ue_wrap::FRotator{});
    }
    if (!host) {
        static bool s_found = false;
        if (!s_found) {
            if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
                ue_wrap::FVector at{};
                if (E::TryGetActorLocation(hp->GetActor(), at)) {
                    s_base = {at.X + 300.f, at.Y, at.Z};
                    s_haveBase = true;
                    s_found = WireNearest(names[0], ue_wrap::FVector{s_base.X, s_base.Y + kPartsYs[0], s_base.Z}) != nullptr;
                }
            }
        }
    }
    if (!s_haveBase) return;
    void* part[4];
    for (int k = 0; k < 4; ++k) part[k] = WireNearest(names[k], ue_wrap::FVector{s_base.X, s_base.Y + kPartsYs[k], s_base.Z});
    void* const away = WireNearest(names[3], ue_wrap::FVector{s_base.X + 1200.f, s_base.Y + 300.f, s_base.Z});
    if (host && s_step == 1 && t >= 45000u) {
        s_step = 2;
        if (part[3] && away) {
            const int32_t ot = R::FindPropertyOffset(R::ClassOf(part[3]), L"tpto");
            if (ot >= 0) *reinterpret_cast<void**>(static_cast<char*>(part[3]) + ot) = away;
        }
        int ok = 0;
        for (int k = 0; k < 3; ++k) ok = ok * 10 + (WireDraw(s_battery, part[k]) ? 1 : 0);
        UE_LOGI("[PARTS] host: wires to the piston, the motor and the gun (ok=%03d)", ok);
    }
    if (host && s_step == 2 && t >= 60000u && part[3]) {
        s_step = 3;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(part[3], at);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X, at.Y, at.Z + 100.f}, ue_wrap::FRotator{});
        UE_LOGI("[PARTS] host: slot 1 sent onto the first beam");
    }
    if (host && s_step == 3 && t >= 66000u) {
        s_step = 4;
        UE_LOGI("[PARTS] host: a wire to the first beam (ok=%d)", WireDraw(s_battery, part[3]) ? 1 : 0);
    }
    if (host && s_step == 4 && t >= 80000u && part[3]) {
        s_step = 5;
        ue_wrap::FVector at{}, far2{};
        E::TryGetActorLocation(part[3], at);
        if (away) E::TryGetActorLocation(away, far2);
        UE_LOGI("[PARTS] host: its own player onto the first beam (the far beam at %.0f,%.0f,%.0f; ran=%d)", far2.X, far2.Y,
                far2.Z, E::SetActorLocation(me, ue_wrap::FVector{at.X, at.Y, at.Z + 100.f}) ? 1 : 0);
    }
    static uint64_t s_next = 0;
    if ((host && t < 50000u) || t > 200000u || t < s_next) return;
    s_next = t + 2000u;
    const int32_t oa = part[0] ? R::FindPropertyOffset(R::ClassOf(part[0]), L"alpha") : -1;
    const float alpha = oa >= 0 ? *reinterpret_cast<float*>(static_cast<char*>(part[0]) + oa) : -1.f;
    const int32_t oc = part[1] ? R::FindPropertyOffset(R::ClassOf(part[1]), L"component") : -1;
    void* const turn = oc >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(part[1]) + oc) : nullptr;
    ue_wrap::FRotator rot{};
    const bool haveRot = turn && R::IsLive(turn) && E::TryGetComponentWorldRotation(turn, rot);
    int shots = 0;
    for (const wchar_t* cls : {L"arirGun_shoot_C", L"tentacleBallShot_C", L"kavotiaShot_C"})
        for (void* o : R::FindObjectsByClass(cls)) {
            ue_wrap::FVector q{};
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") && E::TryGetActorLocation(o, q) &&
                (q.X - s_base.X) * (q.X - s_base.X) + (q.Y - s_base.Y) * (q.Y - s_base.Y) < 3000.f * 3000.f)
                ++shots;
        }
    ue_wrap::FVector mine{};
    E::TryGetActorLocation(me, mine);
    UE_LOGI("[PARTS] %s t=%llu: piston alpha %.2f; motor yaw %s%.0f; shots %d; this player at %.0f,%.0f,%.0f",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), alpha, haveRot ? "" : "?", rot.Yaw, shots,
            mine.X, mine.Y, mine.Z);
    if (host && t >= 120000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=ritual: a ritual knife, a furfur altar and its two pieces, a blood pipe, and the level's rune
// altar. HOST 40 s: the five 3 m before it, every client beside them; 50 s: each piece turned to the altar and touched
// to its slot; 55 s: a burning blood gib in the altar's sphere. Slot 1, 62 s: its knife's stab out; HOST 78 s: slot 1
// sent beside the rune altar; slot 1, 80 s: its knife's check of that altar; HOST 98 s: slot 1 back; slot 1, 92 s: its
// blood pipe's spray. Every peer, each 2 s (`[RITUAL]`): the knife's `bloody`, the altar's slots and `activated`, the
// furfur plushes near, and the blood marks on this machine.
constexpr float kRitualYs[3] = {-250.f, 0.f, -100.f};   // the knife, the altar, the pipe

int RitualBlood() {
    std::vector<void*> classes;
    ue_wrap::object_index::ForEachClass([](void* ctx, void* cls, void*) { static_cast<std::vector<void*>*>(ctx)->push_back(cls); },
                                        &classes);
    int n = 0;
    for (void* cls : classes) {
        if (!R::NameStartsWith(R::NameOf(cls), L"grime_blood")) continue;
        ue_wrap::object_index::ForEachInstance(cls, [](void* c, void* o, int32_t) {
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) ++*static_cast<int*>(c);
        }, &n);
    }
    return n;
}

bool RitualMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "ritual";
    return v;
}

void RitualStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const int slot = coop::players::Registry::Get().LocalPeerId();
    static ue_wrap::FVector s_base{}, s_home{};
    static bool s_haveBase = false;
    static int s_step = 0;
    const wchar_t* const names[3] = {L"prop_ritualKnife_C", L"prop_furfurPAltar_C", L"prop_bloodPipe_C"};
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        E::TryGetActorLocation(me, s_home);
        s_base = {s_home.X + 300.f, s_home.Y, s_home.Z};
        s_haveBase = true;
        int ok = 0;
        for (int k = 0; k < 3; ++k)
            ok = ok * 10 + (SpawnStamped(names[k], ue_wrap::FVector{s_base.X + (k == 1 ? 150.f : 0.f), s_base.Y + kRitualYs[k], s_base.Z}) ? 1 : 0);
        for (const wchar_t* c : {L"prop_furfurPaltar_1_C", L"prop_furfurPaltar_2_C"})
            ok = ok * 10 + (SpawnStamped(c, ue_wrap::FVector{s_base.X, s_base.Y + (c[18] == L'1' ? 200.f : 300.f), s_base.Z}) ? 1 : 0);
        UE_LOGI("[RITUAL] host: the five laid (ok=%05d)", ok);
        for (int k = 1; k <= 2; ++k)
            coop::teleport_client::OrderToPose(session, k, ue_wrap::FVector{s_home.X + 150.f, s_home.Y + 100.f * k, s_home.Z + 20.f},
                                               ue_wrap::FRotator{});
    }
    if (!host) {
        static bool s_found = false;
        if (!s_found) {
            if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
                ue_wrap::FVector at{};
                if (E::TryGetActorLocation(hp->GetActor(), at)) {
                    s_base = {at.X + 300.f, at.Y, at.Z};
                    s_haveBase = true;
                    s_found = WireNearest(names[0], ue_wrap::FVector{s_base.X, s_base.Y + kRitualYs[0], s_base.Z}) != nullptr;
                }
            }
        }
    }
    if (!s_haveBase) return;
    void* const knife = WireNearest(names[0], ue_wrap::FVector{s_base.X, s_base.Y + kRitualYs[0], s_base.Z});
    void* const altar = WireNearest(names[1], ue_wrap::FVector{s_base.X + 150.f, s_base.Y, s_base.Z});
    void* const pipe = WireNearest(names[2], ue_wrap::FVector{s_base.X, s_base.Y + kRitualYs[2], s_base.Z});
    auto call0 = [](void* o, const wchar_t* fn, auto&& set) {
        ue_wrap::ParamFrame f(o ? R::FindDispatchFunctionCached(R::ClassOf(o), fn) : nullptr);
        if (!f.valid()) return false;
        set(f);
        return ue_wrap::Call(o, f);
    };
    if (host && s_step == 1 && t >= 50000u && altar) {
        s_step = 2;
        ue_wrap::FRotator rot{};
        E::TryGetActorRotation(altar, rot);
        int ok = 0;
        const wchar_t* slotFn[2] = {
            L"BndEvt__prop_furfurPaltar_1_K2Node_ComponentBoundEvent_0_ComponentBeginOverlapSignature__DelegateSignature",
            L"BndEvt__prop_furfurPaltar_2_K2Node_ComponentBoundEvent_1_ComponentBeginOverlapSignature__DelegateSignature"};
        for (int k = 0; k < 2; ++k) {
            void* const piece = WireNearest(k ? L"prop_furfurPaltar_2_C" : L"prop_furfurPaltar_1_C", s_base);
            if (piece) E::SetActorRotation(piece, rot);
            ok = ok * 10 + (piece && call0(altar, slotFn[k], [&](ue_wrap::ParamFrame& f) { f.Set<void*>(L"OtherActor", piece); }) ? 1 : 0);
        }
        UE_LOGI("[RITUAL] host: the two pieces touched to their slots (ok=%02d)", ok);
    }
    if (host && s_step == 2 && t >= 55000u && altar) {
        s_step = 3;
        const int32_t os = R::FindPropertyOffset(R::ClassOf(altar), L"sphere");
        void* const sphere = os >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(altar) + os) : nullptr;
        ue_wrap::FVector at{};
        if (sphere) E::TryGetComponentLocation(sphere, at);
        void* const gib = SpawnStamped(L"prop_bloodGib_C", at);
        UE_LOGI("[RITUAL] host: a burning blood gib in the altar's sphere (gib %d, lit=%d)", gib ? 1 : 0,
                call0(gib, L"ignite", [](ue_wrap::ParamFrame& f) { f.Set<float>(L"fuel", 10.f); }) ? 1 : 0);
    }
    if (!host && slot == 1) {
        if (s_step == 0 && t >= 62000u) {
            s_step = 1;
            const int32_t op = knife ? R::FindPropertyOffset(R::ClassOf(knife), L"pl") : -1;
            if (op >= 0) *reinterpret_cast<void**>(static_cast<char*>(knife) + op) = me;
            UE_LOGI("[RITUAL] slot 1: its knife's stab out (ran=%d)", call0(knife, L"montageEvent", [](ue_wrap::ParamFrame& f) {
                f.Set<R::FName>(L"Name", ue_wrap::fname_utils::StringToFName(L"stabout"));
            }) ? 1 : 0);
        }
        if (s_step == 1 && t >= 80000u) {
            s_step = 2;
            void* rune = nullptr;
            for (void* o : R::FindObjectsByClass(L"altar_C"))
                if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) { rune = o; break; }
            UE_LOGI("[RITUAL] slot 1: its check of the rune altar (altar %d, ran=%d)", rune ? 1 : 0,
                    call0(rune, L"check", [](ue_wrap::ParamFrame&) {}) ? 1 : 0);
        }
        if (s_step == 2 && t >= 92000u) {
            s_step = 3;
            UE_LOGI("[RITUAL] slot 1: its blood pipe's spray (ran=%d)", call0(pipe, L"actionOptionIndex", [&](ue_wrap::ParamFrame& f) {
                f.Set<void*>(L"player", me);
                f.Set<uint8_t>(L"action", 4);
            }) ? 1 : 0);
        }
    }
    if (host && s_step == 3 && t >= 78000u) {
        s_step = 4;
        static void* found[4];
        const int n = ue_wrap::world_instances::Find(L"altar_C", found, 4);
        ue_wrap::FVector at{};
        if (n > 0 && E::TryGetActorLocation(found[0], at))
            coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 200.f, at.Y, at.Z + 100.f}, ue_wrap::FRotator{});
        UE_LOGI("[RITUAL] host: slot 1 sent beside the rune altar (%d found, at %.0f,%.0f,%.0f)", n, at.X, at.Y, at.Z);
    }
    if (host && s_step == 4 && t >= 98000u) {
        s_step = 5;
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_home.X + 150.f, s_home.Y + 100.f, s_home.Z + 20.f},
                                           ue_wrap::FRotator{});
        UE_LOGI("[RITUAL] host: slot 1 back");
    }
    static uint64_t s_next = 0;
    if ((host && t < 50000u) || t > 200000u || t < s_next) return;
    s_next = t + 2000u;
    auto flag = [](void* o, const wchar_t* n) {
        const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), n) : -1;
        return off >= 0 ? (*(static_cast<char*>(o) + off) ? 1 : 0) : -1;
    };
    // HOST, 55-100 s: the altar held upright and the gib in its sphere kept burning (the probe's own scaffolding).
    float upZ = -9.f;
    int burning = -1;
    if (altar) {
        ue_wrap::FRotator rot{};
        E::TryGetActorRotation(altar, rot);
        if (host && t >= 55000u && t < 100000u) E::SetActorRotation(altar, ue_wrap::FRotator{0.f, rot.Yaw, 0.f});
        upZ = std::cos(rot.Pitch * 0.0174533f) * std::cos(rot.Roll * 0.0174533f);
        const int32_t os = R::FindPropertyOffset(R::ClassOf(altar), L"sphere");
        void* const sphere = os >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(altar) + os) : nullptr;
        ue_wrap::FVector at{};
        if (sphere && E::TryGetComponentLocation(sphere, at))
            if (void* const gib = WireNearest(L"prop_bloodGib_C", at)) {
                const int32_t of = R::FindPropertyOffset(R::ClassOf(gib), L"flameBase");
                void* const fb = of >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(gib) + of) : nullptr;
                burning = fb && R::IsLive(fb) ? 1 : 0;
                if (host && t >= 55000u && t < 100000u) {
                    E::SetActorLocation(gib, at);
                    if (!burning) call0(gib, L"ignite", [](ue_wrap::ParamFrame& f) { f.Set<float>(L"fuel", 10.f); });
                }
            }
    }
    int plush = 0;
    for (void* o : R::FindObjectsByClass(L"prop_furfurPlush_C")) {
        ue_wrap::FVector q{};
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") && E::TryGetActorLocation(o, q) &&
            (q.X - s_base.X) * (q.X - s_base.X) + (q.Y - s_base.Y) * (q.Y - s_base.Y) < 3000.f * 3000.f)
            ++plush;
    }
    UE_LOGI("[RITUAL] %s t=%llu: knife bloody %d; altar slots %d%d, activated %d (up %.2f, gib burning %d); plushes %d; "
            "blood marks %d", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), flag(knife, L"bloody"),
            flag(altar, L"has_1"), flag(altar, L"has_2"), flag(altar, L"activated"), upZ, burning, plush, RitualBlood());
    if (host && t >= 120000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=carryfill: a client's bucket fill in water of a waterVolume_C subclass (dirty, black, blood, an
// aquarium, a basement flood, a spawned one). HOST 40 s: the count of each water class's live volumes, then an empty bucket,
// its own tick and physics off, 15 cm under the surface of the nearest subclass volume (its `depth_w`), once slot 1 has been
// ordered beside it (40 s). A client's copy simulates and fills by its own tick there, which asks the host; slot 1, 55 s:
// its copy to 30 cm besides. Every peer, each 5 s (`[CFILL]`): the bucket's water. The host's answer is the lane's line.
bool CarryFillMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "carryfill";
    return v;
}

void CarryFillStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    static ue_wrap::FVector s_wet{};
    static bool s_have = false;
    static int s_step = 0;
    if (!s_have && t >= 38000u) {
        void* const anchor = host ? me : (coop::players::Registry::Get().Puppet(0) ? coop::players::Registry::Get().Puppet(0)->actor() : nullptr);
        ue_wrap::FVector at{};
        if (anchor && E::TryGetActorLocation(anchor, at)) {
            float bestD = 1e18f;
            std::string counts;
            for (const wchar_t* cls : {L"waterVolume_C", L"waterVolume_dirty_C", L"waterVolume_black_C", L"waterVolume_blood_C",
                                       L"waterVolume_aquarium_C", L"waterVolume_basementFlooder_C", L"waterVolume_spawnable_C"}) {
                int n = 0;
                for (void* v : R::FindObjectsByClass(cls)) {
                    if (!v || !R::IsLive(v) || R::NameStartsWith(R::NameOf(v), L"Default__")) continue;
                    ++n;
                    if (cls[13] == L'C') continue;   // the plain class: the host's check already finds it
                    const int32_t bo = R::FindPropertyOffset(R::ClassOf(v), L"Box");
                    const int32_t dw = R::FindPropertyOffset(R::ClassOf(v), L"depth_w");
                    void* const box = bo >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(v) + bo) : nullptr;
                    ue_wrap::FVector c{};
                    if (!box || dw < 0 || !E::TryGetComponentLocation(box, c)) continue;
                    float surface = 0.f;
                    std::memcpy(&surface, static_cast<char*>(v) + dw, sizeof(surface));
                    const float d = (c.X - at.X) * (c.X - at.X) + (c.Y - at.Y) * (c.Y - at.Y);
                    if (d < bestD) {
                        bestD = d;
                        s_wet = ue_wrap::FVector{c.X, c.Y, surface - 15.f};
                        s_have = true;
                    }
                }
                counts += " " + std::string(cls, cls + std::wcslen(cls)) + "=" + std::to_string(n);
            }
            UE_LOGI("[CFILL] %s: water classes%s; the nearest subclass volume's water at (%.0f,%.0f,%.0f)", host ? "host" : "client",
                    counts.c_str(), s_wet.X, s_wet.Y, s_wet.Z);
            if (!s_have) s_have = true, s_wet = at, s_step = 99;   // no subclass volume: nothing to test
        }
    }
    if (!s_have || s_step == 99) return;
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_wet.X + 120.f, s_wet.Y, s_wet.Z + 110.f}, ue_wrap::FRotator{});
    }
    if (host && s_step == 1 && t >= 46000u) {
        s_step = 2;
        const CR::Resolved rc = CR::ResolveClass(L"prop_bucket_C", CR::AnyFamily(), CR::Load::Immediate);
        void* const b = rc.cls ? E::SpawnActor(rc.cls, s_wet) : nullptr;
        if (b) {
            E::SetActorTickEnabled(b, false);
            const int32_t mo = R::FindPropertyOffset(R::ClassOf(b), L"StaticMesh");
            void* const mesh = mo >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(b) + mo) : nullptr;
            if (mesh) E::SetComponentSimulatePhysics(mesh, false);
            ue_wrap::bucket::WritePlain(b, 0.f, 0, 0.f, false, false);
            coop::bucket_sync::MarkDirty(b);
        }
        UE_LOGI("[CFILL] host: an empty bucket in the subclass water, its tick and physics off (ok=%d)", b ? 1 : 0);
    }
    auto nearest = [&]() -> void* {
        void* best = nullptr;
        float bestD = 300.f * 300.f;
        for (void* b : R::FindObjectsByClass(L"prop_bucket_C")) {
            ue_wrap::FVector q{};
            if (!b || !R::IsLive(b) || R::NameStartsWith(R::NameOf(b), L"Default__") || !E::TryGetActorLocation(b, q)) continue;
            const float d = (q.X - s_wet.X) * (q.X - s_wet.X) + (q.Y - s_wet.Y) * (q.Y - s_wet.Y) + (q.Z - s_wet.Z) * (q.Z - s_wet.Z);
            if (d < bestD) {
                bestD = d;
                best = b;
            }
        }
        return best;
    };
    if (slot1 && s_step == 0 && t >= 55000u) {
        s_step = 1;
        void* const b = nearest();
        UE_LOGI("[CFILL] slot 1: its copy of the bucket to 30, as the game's fill writes it (found=%d)",
                b && ue_wrap::bucket::WritePlain(b, 30.f, 0, 0.f, false, false) ? 1 : 0);
    }
    static uint64_t s_next = 0;
    if (t < 42000u || t > 200000u || t < s_next) return;
    s_next = t + 5000u;
    void* const b = nearest();
    ue_wrap::bucket::Plain pl;
    UE_LOGI("[CFILL] %s t=%llu: the bucket's water %.1f", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u),
            b && ue_wrap::bucket::ReadPlain(b, pl) ? pl.height : -1.f);
    if (host && t >= 90000u) UE_LOGI("[ENTITY] done");
}

std::wstring CircuitClass(const wchar_t* part) { return std::wstring(L"prop_wireComponent_") + part + L"_C"; }

bool CircuitMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "circuit";
    return v;
}

}  // namespace coop::dev::entity_probe::detail
