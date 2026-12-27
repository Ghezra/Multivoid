// src/coop/dev/entity_probe_08.cpp -- part 8 of 19 of entity_probe (see coop/dev/entity_probe.h); its arms are told where
// each is defined. TEST-ONLY.

#include "entity_probe_detail.h"   // co-located private header

#include "coop/props/joint_sync.h"
#include "coop/props/arir_gun_sync.h"

namespace coop::dev::entity_probe::detail {

void WireStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const int slot = coop::players::Registry::Get().LocalPeerId();
    static ue_wrap::FVector s_base{};
    static bool s_haveBase = false;
    static int s_step = 0;
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 200.f, at.Y, at.Z};
        s_haveBase = true;
        struct P { const wchar_t* cls; float dy; };
        static const P kLay[] = {{L"prop_wireComponent_button_C", 0.f}, {L"prop_wireComponent_bulb_C", 60.f},
                                 {L"prop_wirebattery_C", -60.f}, {L"prop_wireComponent_bulb_C", -120.f}};
        for (const P& q : kLay) {
            void* const a = SpawnStamped(q.cls, ue_wrap::FVector{s_base.X, s_base.Y + q.dy, s_base.Z});
            UE_LOGI("[WIRE] host: %ls laid (ok=%d)", q.cls, a ? 1 : 0);
        }
        for (int c = 1; c <= 2; ++c)
            coop::teleport_client::OrderToPose(session, c, ue_wrap::FVector{at.X + 50.f, at.Y + 100.f * c, at.Z + 20.f},
                                               ue_wrap::FRotator{});
    }
    if (!host && !s_haveBase) {
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 200.f, at.Y, at.Z};
                s_haveBase = true;
            }
        }
    }
    if (!s_haveBase) return;
    auto at = [&](float dy) { return ue_wrap::FVector{s_base.X, s_base.Y + dy, s_base.Z}; };
    void* const button = WireNearest(L"prop_wireComponent_button_C", at(0.f));
    void* const bulb1 = WireNearest(L"prop_wireComponent_bulb_C", at(60.f));
    void* const battery = WireNearest(L"prop_wirebattery_C", at(-60.f));
    void* const bulb2 = WireNearest(L"prop_wireComponent_bulb_C", at(-120.f));
    static void* s_hostWire = nullptr;
    if (host && s_step == 1 && t >= 55000u) {
        s_step = 2;
        s_hostWire = WireDraw(battery, bulb2);
        UE_LOGI("[WIRE] host: a wire from the battery to the second bulb drawn (ok=%d)", s_hostWire ? 1 : 0);
    }
    if (!host && slot == 1) {
        if (s_step == 0 && t >= 65000u) {
            s_step = 1;
            UE_LOGI("[WIRE] slot 1: a wire from the button to the first bulb drawn (ok=%d)", WireDraw(button, bulb1) ? 1 : 0);
        }
        auto press = [&](const char* which) {
            ue_wrap::ParamFrame f(button ? R::FindDispatchFunctionCached(R::ClassOf(button), L"actionOptionIndex") : nullptr);
            const bool ok = f.valid() && f.Set<void*>(L"player", me) && f.Set<uint8_t>(L"action", 4) && ue_wrap::Call(button, f);
            UE_LOGI("[WIRE] slot 1: %s press of the button (ran=%d)", which, ok ? 1 : 0);
        };
        if (s_step == 1 && t >= 75000u) { s_step = 2; press("a first"); }
        if (s_step == 2 && t >= 80000u) { s_step = 3; press("a second"); }
        if (s_step == 3 && t >= 90000u) {
            s_step = 4;
            void* const w = WireNearest(L"wire_C", at(-90.f));
            ue_wrap::ParamFrame f(w ? R::FindDispatchFunctionCached(R::ClassOf(w), L"actionOptionIndex") : nullptr);
            const bool ok = f.valid() && f.Set<void*>(L"player", me) && f.Set<uint8_t>(L"action", 4) && ue_wrap::Call(w, f);
            UE_LOGI("[WIRE] slot 1: a cut of the wire nearest the battery (ran=%d)", ok ? 1 : 0);
        }
    }
    static uint64_t s_next = 0;
    if ((host && t < 50000u) || t > 200000u || t < s_next) return;
    s_next = t + 2000u;
    int wires = 0;
    for (void* o : R::FindObjectsByClass(L"wire_C")) {
        ue_wrap::FVector q{};
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") && E::TryGetActorLocation(o, q) &&
            (q.X - s_base.X) * (q.X - s_base.X) + (q.Y - s_base.Y) * (q.Y - s_base.Y) < 1000.f * 1000.f)
            ++wires;
    }
    UE_LOGI("[WIRE] %s t=%llu: parts %d%d%d%d, wires %d, bulb1 lit %d, bulb2 lit %d",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), button ? 1 : 0, bulb1 ? 1 : 0, battery ? 1 : 0,
            bulb2 ? 1 : 0, wires, WireLit(bulb1) ? 1 : 0, WireLit(bulb2) ? 1 : 0);
    if (host && t >= 105000u) ArmDone();
}

// VOTVCOOP_ENTITY_PROBE=joint: welds, a strut and glue. HOST 40 s: three pairs of bulbs 2 m before it (y -150, 0,
// +150, each pair 40 cm apart), a glue bottle resting on a fourth bulb, and every client beside them. Slot 1, 60 s: a
// weld of the first pair, made as the welder makes one. HOST 66 s: a weld of the second pair; 72 s: a strut between the
// third pair, made as the strut maker makes one. Every peer, each 2 s (`[JOINT]`): whether each pair's first bulb is
// attached to its second, the welds, struts tied and glue points near, and the lane's counters. HOST 90 s: every one of
// them is destroyed; 94 s, the verdict: the lane kept some before and keeps none now.
bool JointMode() {
    return ArmIs("joint");
}

void* JointWeld(void* a, void* b) {
    void* const cls = R::FindClass(L"weld_C");
    ue_wrap::FVector la{}, lb{};
    if (!cls || !a || !b || !E::TryGetActorLocation(a, la) || !E::TryGetActorLocation(b, lb)) return nullptr;
    void* const w = E::SpawnActor(cls, la);
    if (!w) return nullptr;
    E::AttachActorToActorKeepWorld(w, a, false);
    ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(w), L"weld"));
    if (f.valid() && f.Set<void*>(L"weld_a", a) && f.Set<void*>(L"weld_b", b) && f.Set<ue_wrap::FVector>(L"weldb", lb))
        ue_wrap::Call(w, f);
    return w;
}

void JointStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const int slot = coop::players::Registry::Get().LocalPeerId();
    static ue_wrap::FVector s_base{};
    static bool s_haveBase = false;
    static int s_step = 0;
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 200.f, at.Y, at.Z};
        s_haveBase = true;
        for (float y : {-150.f, 0.f, 150.f})
            for (float dx : {0.f, 40.f}) SpawnStamped(L"prop_wireComponent_bulb_C", ue_wrap::FVector{s_base.X + dx, s_base.Y + y, s_base.Z});
        void* glue = nullptr;
        for (float pitch : {-90.f, 90.f, 0.f}) {
            const float y = s_base.Y + 300.f + pitch;
            SpawnStamped(L"prop_wireComponent_bulb_C", ue_wrap::FVector{s_base.X, y, s_base.Z});
            glue = SpawnStamped(L"prop_glue_C", ue_wrap::FVector{s_base.X, y, s_base.Z + 20.f});
            if (glue) E::SetActorRotation(glue, ue_wrap::FRotator{pitch, 0.f, 0.f});
        }
        UE_LOGI("[JOINT] host: seven bulbs and a glue bottle laid (glue ok=%d)", glue ? 1 : 0);
        for (int c = 1; c <= 2; ++c)
            coop::teleport_client::OrderToPose(session, c, ue_wrap::FVector{at.X + 50.f, at.Y + 100.f * c, at.Z + 20.f},
                                               ue_wrap::FRotator{});
    }
    if (!host && !s_haveBase) {
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 200.f, at.Y, at.Z};
                s_haveBase = true;
            }
        }
    }
    if (!s_haveBase) return;
    auto bulb = [&](float y, float dx) {
        return WireNearest(L"prop_wireComponent_bulb_C", ue_wrap::FVector{s_base.X + dx, s_base.Y + y, s_base.Z});
    };
    void* const a1 = bulb(-150.f, 0.f); void* const b1 = bulb(-150.f, 40.f);
    void* const a2 = bulb(0.f, 0.f);    void* const b2 = bulb(0.f, 40.f);
    void* const a3 = bulb(150.f, 0.f);  void* const b3 = bulb(150.f, 40.f);
    if (!host && slot == 1 && s_step == 0 && t >= 60000u) {
        s_step = 1;
        UE_LOGI("[JOINT] slot 1: a weld of the first pair made (ok=%d)", JointWeld(a1, b1) ? 1 : 0);
    }
    if (host && s_step == 1 && t >= 66000u) {
        s_step = 2;
        UE_LOGI("[JOINT] host: a weld of the second pair made (ok=%d)", JointWeld(a2, b2) ? 1 : 0);
    }
    if (host && s_step == 2 && t >= 72000u) {
        s_step = 3;
        ue_wrap::FVector la{}, lb{};
        void* const cls = R::FindClass(L"prop_gst_C");
        void* gst = nullptr;
        if (cls && a3 && b3 && E::TryGetActorLocation(a3, la) && E::TryGetActorLocation(b3, lb)) {
            const ue_wrap::FVector mid{(la.X + lb.X) / 2, (la.Y + lb.Y) / 2, (la.Z + lb.Z) / 2 + 10.f};
            gst = E::BeginDeferredSpawn(cls, mid, ue_wrap::FRotator{});
            if (gst) {
                auto set = [&](const wchar_t* n, const void* v, size_t sz) {
                    const int32_t off = R::FindPropertyOffset(R::ClassOf(gst), n);
                    if (off >= 0) std::memcpy(static_cast<char*>(gst) + off, v, sz);
                };
                const bool yes = true;
                set(L"actor_a", &a3, sizeof(void*));
                set(L"actor_b", &b3, sizeof(void*));
                set(L"fix_a", &yes, 1);
                set(L"fix_b", &yes, 1);
                set(L"loc_b", &lb, sizeof(lb));
                E::FinishDeferredSpawn(gst, mid, ue_wrap::FRotator{});
                ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(gst), L"attach"));
                if (f.valid()) ue_wrap::Call(gst, f);
            }
        }
        UE_LOGI("[JOINT] host: a strut between the third pair made (ok=%d)", gst ? 1 : 0);
    }
    static uint64_t s_next = 0;
    if ((host && t < 50000u) || t > 200000u || t < s_next) return;
    s_next = t + 2000u;
    auto tied = [](void* a, void* b) {
        void* parent = nullptr;
        if (a && b && E::GetAttachParentActor(a, parent) && parent == b) return 1;
        return a && b && E::GetAttachParentActor(b, parent) && parent == a ? 1 : 0;
    };
    auto within = [&](const wchar_t* cls) {
        int n = 0;
        for (void* o : R::FindObjectsByClass(cls)) {
            ue_wrap::FVector q{};
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") && E::TryGetActorLocation(o, q) &&
                (q.X - s_base.X) * (q.X - s_base.X) + (q.Y - s_base.Y) * (q.Y - s_base.Y) < 1000.f * 1000.f)
                ++n;
        }
        return n;
    };
    int gstTied = 0;
    for (void* o : R::FindObjectsByClass(L"prop_gst_C")) {
        const int32_t off = o && R::IsLive(o) ? R::FindPropertyOffset(R::ClassOf(o), L"actor_a") : -1;
        if (off >= 0 && *reinterpret_cast<void**>(static_cast<char*>(o) + off)) ++gstTied;
    }
    UE_LOGI("[JOINT] %s t=%llu: pairs %d%d%d%d%d%d, welded %d%d, struts %d (tied %d), welds %d, glue points %d",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), a1 ? 1 : 0, b1 ? 1 : 0, a2 ? 1 : 0, b2 ? 1 : 0,
            a3 ? 1 : 0, b3 ? 1 : 0, tied(a1, b1), tied(a2, b2), within(L"prop_gst_C"), gstTied, within(L"weld_C"),
            within(L"gluePoint_C"));
    static uint32_t s_kept = 0;
    if (host && s_step == 3 && t >= 90000u) {
        s_step = 4;
        s_kept = coop::joint_sync::Read().standing;
        for (const wchar_t* cls : {L"weld_C", L"prop_gst_C", L"gluePoint_C"})
            for (void* o : R::FindObjectsByClass(cls))
                if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) E::DestroyActor(o);
        UE_LOGI("[JOINT] host: every weld, strut and glue point destroyed; the lane kept %u", s_kept);
    }
    if (host && s_step == 4 && t >= 94000u) {
        s_step = 5;
        const uint32_t left = coop::joint_sync::Read().standing;
        UE_LOGI("[JOINT] verdict %s -- the lane kept %u joints before their end and %u after", s_kept && !left ? "PASS" : "FAIL",
                s_kept, left);
    }
    if (host && t >= 105000u) ArmDone();
}

// VOTVCOOP_ENTITY_PROBE=spawns: what a wasp nest, the wend skull and a bomb bottle mint. HOST 40 s: the three 3 m
// before it, and every client beside them. Slot 1, 55 s: its copy of the nest's `hitted` (refused). HOST 60 s: the
// nest's `hitted`; 75 s: the skull's `ignite`; 85 s: the bottle's `broken`. Every peer, each 2 s (`[SPAWNS]`): the
// nest's `active`, and the swarms, wendigos, wendussies and ground fires within 20 m.
bool SpawnsMode() {
    return ArmIs("spawns");
}

void SpawnsStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const int slot = coop::players::Registry::Get().LocalPeerId();
    static ue_wrap::FVector s_base{};
    static bool s_haveBase = false;
    static int s_step = 0;
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 300.f, at.Y, at.Z};
        s_haveBase = true;
        const bool a = SpawnStamped(L"prop_waspnest_C", ue_wrap::FVector{s_base.X, s_base.Y - 150.f, s_base.Z}) != nullptr;
        const bool b = SpawnStamped(L"prop_wendSkull_C", ue_wrap::FVector{s_base.X, s_base.Y, s_base.Z}) != nullptr;
        const bool c = SpawnStamped(L"prop_bombBottle_C", ue_wrap::FVector{s_base.X, s_base.Y + 150.f, s_base.Z}) != nullptr;
        UE_LOGI("[SPAWNS] host: a nest, a skull and a bomb bottle laid (ok=%d%d%d)", a ? 1 : 0, b ? 1 : 0, c ? 1 : 0);
        for (int k = 1; k <= 2; ++k)
            coop::teleport_client::OrderToPose(session, k, ue_wrap::FVector{at.X + 50.f, at.Y + 100.f * k, at.Z + 20.f},
                                               ue_wrap::FRotator{});
    }
    if (!host && !s_haveBase) {
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 300.f, at.Y, at.Z};
                s_haveBase = true;
            }
        }
    }
    if (!s_haveBase) return;
    void* const nest = WireNearest(L"prop_waspnest_C", s_base);
    void* const skull = WireNearest(L"prop_wendSkull_C", s_base);
    void* const bomb = WireNearest(L"prop_bombBottle_C", s_base);
    auto run = [&](void* o, const wchar_t* fn) {
        ue_wrap::ParamFrame f(o ? R::FindDispatchFunctionCached(R::ClassOf(o), fn) : nullptr);
        if (!f.valid()) return false;
        if (f.ParamOffset(L"chance") >= 0) f.Set<float>(L"chance", 1.f);
        if (f.ParamOffset(L"fuel") >= 0) f.Set<float>(L"fuel", 100.f);
        return ue_wrap::Call(o, f);
    };
    if (!host && slot == 1 && s_step == 0 && t >= 55000u) {
        s_step = 1;
        UE_LOGI("[SPAWNS] slot 1: its nest copy's hitted run (ran=%d)", run(nest, L"hitted") ? 1 : 0);
    }
    if (host && s_step == 1 && t >= 60000u) { s_step = 2; UE_LOGI("[SPAWNS] host: the nest's hitted (ran=%d)", run(nest, L"hitted") ? 1 : 0); }
    if (host && s_step == 2 && t >= 75000u) { s_step = 3; UE_LOGI("[SPAWNS] host: the skull's ignite (ran=%d)", run(skull, L"ignite") ? 1 : 0); }
    if (host && s_step == 3 && t >= 85000u) { s_step = 4; UE_LOGI("[SPAWNS] host: the bottle's broken (ran=%d)", run(bomb, L"broken") ? 1 : 0); }
    static uint64_t s_next = 0;
    if ((host && t < 50000u) || t > 200000u || t < s_next) return;
    s_next = t + 2000u;
    auto within = [&](const wchar_t* cls) {
        int n = 0;
        for (void* o : R::FindObjectsByClass(cls)) {
            ue_wrap::FVector q{};
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") && E::TryGetActorLocation(o, q) &&
                (q.X - s_base.X) * (q.X - s_base.X) + (q.Y - s_base.Y) * (q.Y - s_base.Y) < 2000.f * 2000.f)
                ++n;
        }
        return n;
    };
    const int32_t oa = nest ? R::FindPropertyOffset(R::ClassOf(nest), L"active") : -1;
    UE_LOGI("[SPAWNS] %s t=%llu: nest %d skull %d bomb %d, nest active %d; swarms %d, wendigos %d, wendussies %d, fires %d",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), nest ? 1 : 0, skull ? 1 : 0, bomb ? 1 : 0,
            oa >= 0 && *(static_cast<char*>(nest) + oa) ? 1 : 0, within(L"waspSwarm_C"), within(L"wendigoDreamer_C"),
            within(L"wendussy_C"), within(L"fire_C"));
    if (host && t >= 115000u) ArmDone();
}

// VOTVCOOP_ENTITY_PROBE=arir: an arir gun and an arir crate. HOST 40 s: a crate 3 m before it, and every client beside
// it. Slot 1, 55 s: an arir gun into its hand; 60 s: it opens it; 64 s, 67 s, 70 s: a shot each. Slot 1, 80 s: its use
// of the crate. Every peer, each 2 s (`[ARIR]`): the crate's alarm, the slappers and shooters within 200 m, the beams
// alive, and the gun lane's counters.
bool ArirMode() {
    return ArmIs("arir");
}

void ArirStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const int slot = coop::players::Registry::Get().LocalPeerId();
    static ue_wrap::FVector s_base{};
    static bool s_haveBase = false;
    static int s_step = 0;
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 300.f, at.Y, at.Z};
        s_haveBase = true;
        UE_LOGI("[ARIR] host: a crate laid (ok=%d)", SpawnStamped(L"prop_arirContainer_v2_C", s_base) ? 1 : 0);
        for (int k = 1; k <= 2; ++k)
            coop::teleport_client::OrderToPose(session, k, ue_wrap::FVector{at.X + 150.f, at.Y + 100.f * k, at.Z + 20.f},
                                               ue_wrap::FRotator{});
    }
    if (!host && !s_haveBase) {
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 300.f, at.Y, at.Z};
                s_haveBase = true;
            }
        }
    }
    if (!s_haveBase) return;
    void* const crate = WireNearest(L"prop_arirContainer_v2_C", s_base);
    auto field = [](void* o, const wchar_t* n) -> char* {
        const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), n) : -1;
        return off >= 0 ? static_cast<char*>(o) + off : nullptr;
    };
    if (!host && slot == 1) {
        void* const gun = coop::hand_item::LocalHandActor();
        if (s_step == 0 && t >= 55000u) {
            s_step = 1;
            UE_LOGI("[ARIR] slot 1: an arir gun into its hand (ok=%d)",
                    coop::dev::drill_hand::TakeIntoHandNow(L"arirGun", L"prop_arirGun_C") ? 1 : 0);
        }
        auto call = [&](void* o, const wchar_t* fn, int action) {
            ue_wrap::ParamFrame f(o ? R::FindDispatchFunctionCached(R::ClassOf(o), fn) : nullptr);
            if (!f.valid()) return false;
            f.Set<void*>(L"player", me);
            if (action >= 0) f.Set<uint8_t>(L"action", static_cast<uint8_t>(action));
            return ue_wrap::Call(o, f);
        };
        if (s_step == 1 && t >= 60000u) { s_step = 2; UE_LOGI("[ARIR] slot 1: opens its gun (ran=%d)", call(gun, L"actionOptionIndex", 4) ? 1 : 0); }
        for (int k = 0; k < 3; ++k)
            if (s_step == 2 + k && t >= 64000u + 3000u * k) {
                s_step = 3 + k;
                if (char* u = field(gun, L"usable")) *reinterpret_cast<bool*>(u) = true;
                if (char* rl = field(gun, L"reload")) *reinterpret_cast<float*>(rl) = 0.f;
                UE_LOGI("[ARIR] slot 1: shot %d (ran=%d, opened=%d)", k + 1, call(gun, L"playerHandUse_LMB", -1) ? 1 : 0,
                        field(gun, L"opened") ? *field(gun, L"opened") : -1);
            }
        if (s_step == 5 && t >= 80000u) { s_step = 6; UE_LOGI("[ARIR] slot 1: uses the crate (ran=%d)", call(crate, L"actionOptionIndex", 4) ? 1 : 0); }
    }
    static uint64_t s_next = 0;
    if ((host && t < 50000u) || t > 200000u || t < s_next) return;
    s_next = t + 2000u;
    auto within = [&](const wchar_t* cls, float m) {
        int n = 0;
        for (void* o : R::FindObjectsByClass(cls)) {
            ue_wrap::FVector q{};
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") && E::TryGetActorLocation(o, q) &&
                (q.X - s_base.X) * (q.X - s_base.X) + (q.Y - s_base.Y) * (q.Y - s_base.Y) < m * m * 10000.f)
                ++n;
        }
        return n;
    };
    UE_LOGI("[ARIR] %s t=%llu: crate %d alarm %d; slappers %d, shooters %d, beams %d; sent %u, shown %u",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), crate ? 1 : 0,
            field(crate, L"alarm") ? *field(crate, L"alarm") : -1, within(L"arirSlapper_C", 200.f),
            within(L"npc_ariral_shooter_C", 200.f), within(L"arirGun_shoot_C", 200.f), coop::arir_gun_sync::Sent(),
            coop::arir_gun_sync::Shown());
    if (host && t >= 110000u) ArmDone();
}

// VOTVCOOP_ENTITY_PROBE=batch3: an arir lamp, a rune, a dodecahedron and a mature puffball. HOST 40 s: the four 3 m
// before it, and every client beside them. Slot 1, 60 s: its switch of the lamp; 66 s: its grab of the rune. HOST 72 s:
// 400 fire damage to the dodecahedron; 80 s: the puffball's break. Every peer, each 2 s (`[BATCH3]`): the lamp's
// `opened`, the rune's `active`, the dodecahedron's `isactive`, and the bursts and spores within 30 m.
bool Batch3Mode() {
    return ArmIs("batch3");
}

void Batch3Step(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const int slot = coop::players::Registry::Get().LocalPeerId();
    static ue_wrap::FVector s_base{};
    static bool s_haveBase = false;
    static int s_step = 0;
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 300.f, at.Y, at.Z};
        s_haveBase = true;
        int ok = 0;
        float y = -150.f;
        for (const wchar_t* c : {L"prop_arirLamp_C", L"prop_rune_C", L"prop_dodec_C", L"prop_puffballMature_C"}) {
            ok = ok * 10 + (SpawnStamped(c, ue_wrap::FVector{s_base.X, s_base.Y + y, s_base.Z}) ? 1 : 0);
            y += 100.f;
        }
        UE_LOGI("[BATCH3] host: the four laid (ok=%04d)", ok);
        for (int k = 1; k <= 2; ++k)
            coop::teleport_client::OrderToPose(session, k, ue_wrap::FVector{at.X + 150.f, at.Y + 100.f * k, at.Z + 20.f},
                                               ue_wrap::FRotator{});
    }
    if (!host && !s_haveBase) {
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 300.f, at.Y, at.Z};
                s_haveBase = true;
            }
        }
    }
    if (!s_haveBase) return;
    void* const lamp = WireNearest(L"prop_arirLamp_C", s_base);
    void* const rune = WireNearest(L"prop_rune_C", s_base);
    void* const dodec = WireNearest(L"prop_dodec_C", s_base);
    void* const puff = WireNearest(L"prop_puffballMature_C", s_base);
    auto call = [&](void* o, const wchar_t* fn, int action, float damage) {
        ue_wrap::ParamFrame f(o ? R::FindDispatchFunctionCached(R::ClassOf(o), fn) : nullptr);
        if (!f.valid()) return false;
        if (f.ParamOffset(L"player") >= 0) f.Set<void*>(L"player", me);
        if (action >= 0) f.Set<uint8_t>(L"action", static_cast<uint8_t>(action));
        if (damage > 0.f && f.ParamOffset(L"damage") >= 0) f.Set<float>(L"damage", damage);
        return ue_wrap::Call(o, f);
    };
    if (!host && slot == 1) {
        if (s_step == 0 && t >= 60000u) { s_step = 1; UE_LOGI("[BATCH3] slot 1: switches the lamp (ran=%d)", call(lamp, L"actionOptionIndex", 4, 0.f) ? 1 : 0); }
        if (s_step == 1 && t >= 66000u) { s_step = 2; UE_LOGI("[BATCH3] slot 1: grabs the rune (ran=%d)", call(rune, L"actionOptionIndex", 4, 0.f) ? 1 : 0); }
    }
    if (host && s_step == 1 && t >= 72000u) { s_step = 2; UE_LOGI("[BATCH3] host: fire damage to the dodecahedron (ran=%d)", call(dodec, L"fireDamage", -1, 400.f) ? 1 : 0); }
    if (host && s_step == 2 && t >= 80000u) { s_step = 3; UE_LOGI("[BATCH3] host: the puffball's break (ran=%d)", call(puff, L"broken", -1, 0.f) ? 1 : 0); }
    static uint64_t s_next = 0;
    if ((host && t < 50000u) || t > 200000u || t < s_next) return;
    s_next = t + 2000u;
    auto flag = [](void* o, const wchar_t* n) {
        const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), n) : -1;
        return off >= 0 ? (*(static_cast<char*>(o) + off) ? 1 : 0) : -1;
    };
    auto within = [&](const wchar_t* cls) {
        int n = 0;
        for (void* o : R::FindObjectsByClass(cls)) {
            ue_wrap::FVector q{};
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") && E::TryGetActorLocation(o, q) &&
                (q.X - s_base.X) * (q.X - s_base.X) + (q.Y - s_base.Y) * (q.Y - s_base.Y) < 3000.f * 3000.f)
                ++n;
        }
        return n;
    };
    UE_LOGI("[BATCH3] %s t=%llu: lamp opened %d, rune active %d, dodec active %d; bursts %d, spores %d",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), flag(lamp, L"opened"), flag(rune, L"active"),
            flag(dodec, L"isactive"), within(L"puffballExplosion_C"), within(L"mushroomSpore_C"));
    if (host && t >= 110000u) ArmDone();
}

// VOTVCOOP_ENTITY_PROBE=batch4: an obelisk, a vaccine, a sky piece, a water toy, a sauce and a fossil crystal. HOST
// 40 s: the six 3 m before it, every client beside them. Slot 1: 60 s its vaccine shot, 63 s its sky piece's capture,
// 66 s its toy's start, 70 s its step into the obelisk's walk box, 95 s a hook pulling the obelisk at 400.
// HOST 74-80 s: the sauce held upside down. Every peer, each 2 s (`[BATCH4]`): the vaccine's `used`, the toy's zero-g
// part and whirr, the obelisk's hum and physics, the sauce's drops, and the crystals and buried items within 30 m.
bool Batch4Mode() {
    return ArmIs("batch4");
}

void Batch4Step(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const int slot = coop::players::Registry::Get().LocalPeerId();
    static ue_wrap::FVector s_base{};
    static bool s_haveBase = false;
    static int s_step = 0;
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 300.f, at.Y, at.Z};
        s_haveBase = true;
        int ok = 0;
        float y = -250.f;
        for (const wchar_t* c : {L"prop_vaccine_C", L"prop_skypiece_C", L"prop_watoy_C", L"prop_sauce_C", L"prop_fossCrys_C"}) {
            ok = ok * 10 + (SpawnStamped(c, ue_wrap::FVector{s_base.X, s_base.Y + y, s_base.Z}) ? 1 : 0);
            y += 100.f;
        }
        ok = ok * 10 + (SpawnStamped(L"prop_obelisk_C", ue_wrap::FVector{s_base.X + 400.f, s_base.Y, s_base.Z + 50.f}) ? 1 : 0);
        UE_LOGI("[BATCH4] host: the six laid (ok=%06d)", ok);
        for (int k = 1; k <= 2; ++k)
            coop::teleport_client::OrderToPose(session, k, ue_wrap::FVector{at.X + 150.f, at.Y + 100.f * k, at.Z + 20.f},
                                               ue_wrap::FRotator{});
    }
    if (!host && !s_haveBase) {
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 300.f, at.Y, at.Z};
                s_haveBase = true;
            }
        }
    }
    if (!s_haveBase) return;
    void* const vac = WireNearest(L"prop_vaccine_C", s_base);
    void* const sky = WireNearest(L"prop_skypiece_C", s_base);
    void* const toy = WireNearest(L"prop_watoy_C", s_base);
    void* const sauce = WireNearest(L"prop_sauce_C", s_base);
    void* const obe = WireNearest(L"prop_obelisk_C", s_base);
    auto use = [&](void* o) {
        ue_wrap::ParamFrame f(o ? R::FindDispatchFunctionCached(R::ClassOf(o), L"actionOptionIndex") : nullptr);
        if (!f.valid()) return false;
        f.Set<void*>(L"player", me);
        f.Set<uint8_t>(L"action", 4);
        return ue_wrap::Call(o, f);
    };
    if (!host && slot == 1) {
        if (s_step == 0 && t >= 60000u) { s_step = 1; UE_LOGI("[BATCH4] slot 1: its vaccine shot (ran=%d)", use(vac) ? 1 : 0); }
        if (s_step == 1 && t >= 63000u) { s_step = 2; UE_LOGI("[BATCH4] slot 1: its sky piece's capture (ran=%d)", use(sky) ? 1 : 0); }
        if (s_step == 2 && t >= 66000u) { s_step = 3; UE_LOGI("[BATCH4] slot 1: its toy's start (ran=%d)", use(toy) ? 1 : 0); }
        if (s_step == 3 && t >= 70000u) {
            s_step = 4;
            ue_wrap::ParamFrame f(obe ? R::FindDispatchFunctionCached(R::ClassOf(obe),
                L"BndEvt__obelisk_walk_K2Node_ComponentBoundEvent_0_ComponentBeginOverlapSignature__DelegateSignature") : nullptr);
            bool ran = false;
            if (f.valid()) {
                f.Set<void*>(L"OtherActor", me);
                ran = ue_wrap::Call(obe, f);
            }
            UE_LOGI("[BATCH4] slot 1: its step into the obelisk's walk box (ran=%d)", ran ? 1 : 0);
        }
    }
    if (!host && slot == 1 && s_step == 4 && t >= 95000u) {
        s_step = 5;
        void* hook = nullptr;
        const CR::Resolved hc = CR::ResolveClass(L"hook_C", CR::AnyFamily(), CR::Load::Immediate);
        if (hc.state == CR::ClassState::Found && hc.cls) hook = E::SpawnActor(hc.cls, ue_wrap::FVector{s_base.X, s_base.Y, s_base.Z + 500.f});
        const int32_t ot = hook ? R::FindPropertyOffset(R::ClassOf(hook), L"tensionLinear") : -1;
        if (ot >= 0) *reinterpret_cast<float*>(static_cast<char*>(hook) + ot) = 400.f;
        ue_wrap::ParamFrame f(obe && ot >= 0 ? R::FindDispatchFunctionCached(R::ClassOf(obe), L"hookTension") : nullptr);
        bool ran = false;
        if (f.valid()) {
            f.Set<void*>(L"hook", hook);
            ran = ue_wrap::Call(obe, f);
        }
        UE_LOGI("[BATCH4] slot 1: a hook's pull on the obelisk (hook %d, ran=%d)", hook ? 1 : 0, ran ? 1 : 0);
    }
    if (host && sauce && t >= 74000u && t < 80000u) E::SetActorRotation(sauce, ue_wrap::FRotator{0.f, 0.f, 180.f});
    static uint64_t s_next = 0;
    if ((host && t < 50000u) || t > 200000u || t < s_next) return;
    s_next = t + 2000u;
    auto flag = [](void* o, const wchar_t* n) {
        const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), n) : -1;
        return off >= 0 ? (*(static_cast<char*>(o) + off) ? 1 : 0) : -1;
    };
    auto comp = [](void* o, const wchar_t* n) -> void* {
        const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), n) : -1;
        void* const c = off >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(o) + off) : nullptr;
        return c && R::IsLive(c) ? c : nullptr;
    };
    auto active = [&](void* o, const wchar_t* n) {
        void* const c = comp(o, n);
        ue_wrap::ParamFrame f(c ? R::FindDispatchFunctionCached(R::ClassOf(c), L"IsActive") : nullptr);
        return f.valid() && ue_wrap::Call(c, f) && f.Get<bool>(L"ReturnValue") ? 1 : 0;
    };
    auto physics = [&](void* o) {
        void* const m = comp(o, L"StaticMesh");
        ue_wrap::ParamFrame f(m ? R::FindDispatchFunctionCached(R::ClassOf(m), L"IsSimulatingPhysics") : nullptr);
        return f.valid() && ue_wrap::Call(m, f) && f.Get<bool>(L"ReturnValue") ? 1 : 0;
    };
    auto within = [&](const wchar_t* cls) {
        int n = 0;
        for (void* o : R::FindObjectsByClass(cls)) {
            ue_wrap::FVector q{};
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") && E::TryGetActorLocation(o, q) &&
                (q.X - s_base.X) * (q.X - s_base.X) + (q.Y - s_base.Y) * (q.Y - s_base.Y) < 3000.f * 3000.f)
                ++n;
        }
        return n;
    };
    const int32_t od = sauce ? R::FindPropertyOffset(R::ClassOf(sauce), L"drops") : -1;
    UE_LOGI("[BATCH4] %s t=%llu: vaccine used %d; toy zero-g %d whirr %d; obelisk hum %d physics %d; sauce drops %d; "
            "crystals %d, buried %d",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), flag(vac, L"used"), comp(toy, L"a") ? 1 : 0,
            active(toy, L"audio"), active(obe, L"obelisk_loop"), physics(obe),
            od >= 0 ? *reinterpret_cast<int32_t*>(static_cast<char*>(sauce) + od) : -1, within(L"prop_fossCrys_C"),
            within(L"dirthole_item_C"));
    if (host && t >= 120000u) ArmDone();
}

// VOTVCOOP_ENTITY_PROBE=batch5: a duck, a llama, a dream plush and a motion light. HOST 40 s: the first three 3 m before
// it, the light 12 m off, every client beside them; every peer powers its light. Slot 1, 60 s: its use of the duck. HOST
// 70 s: the llama's scare; 78 s: fire on the plush. Slot 1, 80 s: the plush's sphere touched by the host's body. HOST
// 85 s: slot 1 sent to the light, 90 s the duck dropped under its fall line (its tick hops it), 100 s slot 1 back. Each
// peer, each 2 s (`[BATCH5]`): the duck's place, the llama's `h` and light, the plush's `isevil` and this machine's
// dream odds, the motion light's light.
bool Batch5Mode() {
    return ArmIs("batch5");
}

}  // namespace coop::dev::entity_probe::detail
