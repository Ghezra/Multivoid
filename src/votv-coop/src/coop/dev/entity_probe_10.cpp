// src/coop/dev/entity_probe_10.cpp -- part 10 of 19 of entity_probe (see coop/dev/entity_probe.h); its arms are told where
// each is defined. TEST-ONLY.

#include "entity_probe_detail.h"   // co-located private header

namespace coop::dev::entity_probe::detail {

void CircuitStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_haveBase = false;
    static int s_step = 0;
    static void* s_battery = nullptr;
    auto logicAt = [&](int k) { return ue_wrap::FVector{s_base.X, s_base.Y - 600.f + 70.f * static_cast<float>(k), s_base.Z}; };
    auto bulbAt = [&](int k) { ue_wrap::FVector v = logicAt(k); v.X += 80.f; return v; };
    auto showAt = [&](int k) { return ue_wrap::FVector{s_base.X + 250.f, s_base.Y - 200.f + 80.f * static_cast<float>(k), s_base.Z}; };
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 300.f, at.Y, at.Z};
        s_haveBase = true;
        s_battery = SpawnStamped(L"prop_wirebattery_C", ue_wrap::FVector{s_base.X - 200.f, s_base.Y, s_base.Z});
        int ok = 0;
        for (int k = 0; k < kCircuitLogicN; ++k) {
            ok += SpawnStamped(CircuitClass(kCircuitLogic[k]).c_str(), logicAt(k)) ? 1 : 0;
            ok += SpawnStamped(L"prop_wireComponent_bulb_C", bulbAt(k)) ? 1 : 0;
        }
        for (int k = 0; k < kCircuitShowN; ++k) ok += SpawnStamped(CircuitClass(kCircuitShow[k]).c_str(), showAt(k)) ? 1 : 0;
        UE_LOGI("[CIRCUIT] host: a battery (%d) and %d of %d parts laid", s_battery ? 1 : 0, ok, 2 * kCircuitLogicN + kCircuitShowN);
        for (int k = 1; k <= 2; ++k)
            coop::teleport_client::OrderToPose(session, k, ue_wrap::FVector{at.X + 150.f, at.Y + 100.f * k, at.Z + 20.f},
                                               ue_wrap::FRotator{});
    }
    if (!host && !s_haveBase) {
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 300.f, at.Y, at.Z};
                s_haveBase = WireNearest(CircuitClass(kCircuitLogic[0]).c_str(), logicAt(0)) != nullptr;
            }
        }
    }
    if (!s_haveBase) return;
    auto at = [&](const wchar_t* cls, const ue_wrap::FVector& v) -> void* {
        void* best = nullptr;
        float bestD = 35.f * 35.f;   // the parts stand 70 cm apart: the nearest within half that is the one laid there
        for (void* o : R::FindObjectsByClass(cls)) {
            ue_wrap::FVector q{};
            if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
            const float d = (q.X - v.X) * (q.X - v.X) + (q.Y - v.Y) * (q.Y - v.Y);
            if (d < bestD) {
                bestD = d;
                best = o;
            }
        }
        return best;
    };
    if (host && s_step == 1 && t >= 45000u) {
        s_step = 2;
        int ok = 0, n = 0;
        for (int k = 0; k < kCircuitLogicN; ++k) {
            void* const part = at(CircuitClass(kCircuitLogic[k]).c_str(), logicAt(k));
            void* const bulb = at(L"prop_wireComponent_bulb_C", bulbAt(k));
            ok += WireDraw(s_battery, part) ? 1 : 0;
            ok += WireDraw(part, bulb) ? 1 : 0;
            n += 2;
        }
        for (int k = 0; k < kCircuitShowN; ++k) {
            ok += WireDraw(s_battery, at(CircuitClass(kCircuitShow[k]).c_str(), showAt(k))) ? 1 : 0;
            ++n;
        }
        UE_LOGI("[CIRCUIT] host: %d of %d wires drawn", ok, n);
    }
    static uint64_t s_next = 0;
    if ((host && t < 50000u) || t > 200000u || t < s_next) return;
    s_next = t + 2000u;
    std::string bulbs, shows;
    for (int k = 0; k < kCircuitLogicN; ++k) {
        void* const bulb = at(L"prop_wireComponent_bulb_C", bulbAt(k));
        const uint32_t eid = bulb ? static_cast<uint32_t>(coop::element::Registry::Get().EidForActor(bulb)) : 0;
        bulbs += !bulb ? '-' : coop::wire_sync::PartShown(eid) ? '1' : '0';
    }
    for (int k = 0; k < kCircuitShowN; ++k) {
        void* const part = at(CircuitClass(kCircuitShow[k]).c_str(), showAt(k));
        const uint32_t eid = part ? static_cast<uint32_t>(coop::element::Registry::Get().EidForActor(part)) : 0;
        shows += !part ? '-' : coop::wire_sync::PartShown(eid) ? '1' : '0';
    }
    UE_LOGI("[CIRCUIT] %s t=%llu: bulbs %s, displays %s", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u),
            bulbs.c_str(), shows.c_str());
    if (host && t >= 110000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=glue: a glue point on a prop, the host's and a client's. HOST 40 s: a glue bottle laid with its
// physics off, a crate frozen where its nozzle's trace ends (its own tick glues it), and a second crate frozen 1.5 m before
// slot 1's view. Slot 1, 44 s: a glue bottle into its hand; 50-70 s: its body moved each tick so the bottle's nozzle meets
// the second crate's near face, as a player presses it there. Every peer, each 2 s (`[GLUE]`): the glue points on each
// crate.
void* GlueFrozen(const wchar_t* cls, const ue_wrap::FVector& at) {
    void* const a = SpawnStamped(cls, at);
    const int32_t mo = a ? R::FindPropertyOffset(R::ClassOf(a), L"StaticMesh") : -1;
    void* const mesh = mo >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(a) + mo) : nullptr;
    if (mesh) E::SetComponentSimulatePhysics(mesh, false);
    return a;
}

bool GlueNozzle(void* bottle, ue_wrap::FVector& at, ue_wrap::FVector& fwd) {
    const int32_t go = bottle ? R::FindPropertyOffset(R::ClassOf(bottle), L"glue") : -1;
    void* const g = go >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(bottle) + go) : nullptr;
    ue_wrap::FRotator rot{};
    if (!g || !R::IsLive(g) || !E::TryGetComponentLocation(g, at) || !E::TryGetComponentWorldRotation(g, rot)) return false;
    const float p = rot.Pitch * 0.0174533f, y = rot.Yaw * 0.0174533f;
    fwd = {std::cos(p) * std::cos(y), std::cos(p) * std::sin(y), std::sin(p)};
    return true;
}

bool GlueMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "glue";
    return v;
}

void GlueStep(bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    static int s_step = 0;
    static ue_wrap::FVector s_crateA{}, s_crateB{};
    if (host && s_step == 0 && t >= 40000u) {
        coop::RemotePlayer* const p1 = coop::players::Registry::Get().Puppet(1);
        void* const body = p1 && p1->valid() ? p1->GetActor() : nullptr;
        if (!body) return;
        s_step = 1;
        ue_wrap::FVector at{}, b{}, nz{}, fwd{};
        E::TryGetActorLocation(me, at);
        void* const bottle = GlueFrozen(L"prop_glue_C", ue_wrap::FVector{at.X + 300.f, at.Y, at.Z});
        int ok = bottle ? 1 : 0;
        if (bottle && GlueNozzle(bottle, nz, fwd)) {
            s_crateA = {nz.X + fwd.X * 30.f, nz.Y + fwd.Y * 30.f, nz.Z + fwd.Z * 30.f};
            void* const crate = GlueFrozen(L"prop_box_C", s_crateA);
            ue_wrap::FVector o{}, e{};
            if (crate && E::GetActorBounds(crate, true, o, e)) {   // its near face where the nozzle's trace ends
                const float reach = std::fabs(e.X * fwd.X) + std::fabs(e.Y * fwd.Y) + std::fabs(e.Z * fwd.Z);
                s_crateA = {nz.X + fwd.X * (reach + 6.f), nz.Y + fwd.Y * (reach + 6.f), nz.Z + fwd.Z * (reach + 6.f)};
                E::SetActorLocation(crate, s_crateA);
                ok += 10;
            }
        }
        ue_wrap::FRotator rot{};
        E::TryGetActorLocation(body, b);
        E::TryGetActorRotation(body, rot);
        const float y = rot.Yaw * 0.0174533f;
        s_crateB = {b.X + 150.f * std::cos(y), b.Y + 150.f * std::sin(y), b.Z + 40.f};
        ok += GlueFrozen(L"prop_box_C", s_crateB) ? 100 : 0;
        UE_LOGI("[GLUE] host: the bottle, its crate and slot 1's crate laid (ok=%03d; crate A %.0f,%.0f,%.0f, B %.0f,%.0f,%.0f)", ok,
                s_crateA.X, s_crateA.Y, s_crateA.Z, s_crateB.X, s_crateB.Y, s_crateB.Z);
    }
    auto crateNear = [&](const ue_wrap::FVector& v, float within) -> void* {
        void* best = nullptr;
        float bestD = within * within;
        for (void* o : R::FindObjectsByClass(L"prop_box_C")) {
            ue_wrap::FVector q{};
            if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
            const float d = (q.X - v.X) * (q.X - v.X) + (q.Y - v.Y) * (q.Y - v.Y) + (q.Z - v.Z) * (q.Z - v.Z);
            if (d < bestD) {
                bestD = d;
                best = o;
            }
        }
        return best;
    };
    if (slot1) {
        if (s_step == 0 && t >= 44000u) {
            s_step = 1;
            bool ok = coop::dev::drill_hand::TakeIntoHandNow(L"glue", L"prop_glue_C");
            UE_LOGI("[GLUE] slot 1: a glue bottle into its hand (ok=%d)", ok ? 1 : 0);
        }
        static void* s_target = nullptr;
        if (!s_target && t >= 48000u) {
            ue_wrap::FVector at{};
            E::TryGetActorLocation(me, at);
            s_target = crateNear(at, 300.f);
        }
        void* const bottle = coop::hand_item::LocalHandActor();
        ue_wrap::FVector nz{}, fwd{}, c{}, o{}, e{}, mine{};
        if (s_target && bottle && t >= 50000u && t < 70000u && GlueNozzle(bottle, nz, fwd) && E::TryGetActorLocation(s_target, c) &&
            E::GetActorBounds(s_target, true, o, e) && E::TryGetActorLocation(me, mine)) {
            const float reach = std::fabs(e.X * fwd.X) + std::fabs(e.Y * fwd.Y) + std::fabs(e.Z * fwd.Z);
            const ue_wrap::FVector want{o.X - fwd.X * (reach + 4.f), o.Y - fwd.Y * (reach + 4.f), o.Z - fwd.Z * (reach + 4.f)};
            E::SetActorLocation(me, ue_wrap::FVector{mine.X + want.X - nz.X, mine.Y + want.Y - nz.Y, mine.Z + want.Z - nz.Z});
            static bool s_said = false;
            if (!s_said) {
                s_said = true;
                UE_LOGI("[GLUE] slot 1: its body moved so its bottle's nozzle meets the crate");
            }
        }
    }
    static uint64_t s_next = 0;
    if (t < 42000u || t > 200000u || t < s_next) return;
    s_next = t + 2000u;
    std::string line;
    int n = 0;
    for (void* g : R::FindObjectsByClass(L"gluePoint_C")) {
        if (!g || !R::IsLive(g) || R::NameStartsWith(R::NameOf(g), L"Default__")) continue;
        const int32_t go = R::FindPropertyOffset(R::ClassOf(g), L"glueda");
        void* const on = go >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(g) + go) : nullptr;
        char buf[96];
        std::snprintf(buf, sizeof(buf), " [on %ls eid %u]", on && R::IsLive(on) ? R::ClassNameOf(on).c_str() : L"-",
                      on && R::IsLive(on) ? static_cast<unsigned>(coop::element::Registry::Get().EidForActor(on)) : 0u);
        line += buf;
        ++n;
    }
    UE_LOGI("[GLUE] %s t=%llu: %d glue point(s):%s", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), n,
            line.c_str());
    if (host && t >= 100000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=strut: a client's strut maker. HOST 40 s: two crates frozen 1.5 m before slot 1's view, 1.6 m
// apart. Slot 1, 44 s: a strut maker into its hand (its row named by the class default's `name`); then its view turned until
// its own look trace names the first crate, the maker's own RMB; its view turned to the second, the maker's own release.
// Every peer, each 2 s (`[STRUT]`): the struts by the crates and the element ids of their two ends.
bool StrutMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "strut";
    return v;
}

void StrutStep(bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    static int s_step = 0;
    static ue_wrap::FVector s_mid{};
    static bool s_haveMid = false;
    if (host && s_step == 0 && t >= 40000u) {
        coop::RemotePlayer* const p1 = coop::players::Registry::Get().Puppet(1);
        void* const body = p1 && p1->valid() ? p1->GetActor() : nullptr;
        if (!body) return;
        s_step = 1;
        ue_wrap::FVector b{};
        ue_wrap::FRotator rot{};
        E::TryGetActorLocation(body, b);
        E::TryGetActorRotation(body, rot);
        const float y = rot.Yaw * 0.0174533f;
        s_mid = {b.X + 150.f * std::cos(y), b.Y + 150.f * std::sin(y), b.Z + 20.f};
        s_haveMid = true;
        int ok = 0;
        for (int k = -1; k <= 1; k += 2)
            ok += GlueFrozen(L"prop_box_C", ue_wrap::FVector{s_mid.X - 80.f * k * std::sin(y), s_mid.Y + 80.f * k * std::cos(y), s_mid.Z}) ? 1 : 0;
        UE_LOGI("[STRUT] host: %d crate(s) before slot 1", ok);
    }
    auto crates = [&](const ue_wrap::FVector& at, void** out) {
        int n = 0;
        for (void* o : R::FindObjectsByClass(L"prop_box_C")) {
            ue_wrap::FVector q{};
            if (n < 2 && o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") && E::TryGetActorLocation(o, q) &&
                (q.X - at.X) * (q.X - at.X) + (q.Y - at.Y) * (q.Y - at.Y) < 400.f * 400.f)
                out[n++] = o;
        }
        return n;
    };
    if (slot1) {
        static coop::director::AimFan s_fan;
        static void* s_crate[2] = {};
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        if (s_step == 0 && t >= 44000u) {
            s_step = 1;
            void* const cdo = R::FindClassDefaultObject(L"prop_gstMaker_C");
            const int32_t on = cdo ? R::FindPropertyOffset(R::ClassOf(cdo), L"name") : -1;
            std::wstring row = L"gstMaker";
            if (on >= 0) row = R::ToString(*reinterpret_cast<R::FName*>(static_cast<char*>(cdo) + on));
            UE_LOGI("[STRUT] slot 1: a strut maker '%ls' into its hand (ok=%d)", row.c_str(),
                    coop::dev::drill_hand::TakeIntoHandNow(row.c_str(), L"prop_gstMaker_C") ? 1 : 0);
        }
        if (s_step == 1 && t >= 48000u) {
            if (crates(at, s_crate) == 2) s_step = 2;
        }
        auto aimAt = [&](void* target) {
            ue_wrap::FVector o{}, e{};
            if (!target || !E::GetActorBounds(target, true, o, e)) return -1;
            const bool aimed = E::ReadMainPlayerHitActor(me) == target;
            const auto st = s_fan.Tick(me, o, aimed);
            return st == coop::director::AimFan::State::Aimed ? 1 : st == coop::director::AimFan::State::Failed ? -1 : 0;
        };
        auto call = [&](const wchar_t* fn) {
            void* const maker = coop::hand_item::LocalHandActor();
            ue_wrap::ParamFrame f(maker ? R::FindDispatchFunctionCached(R::ClassOf(maker), fn) : nullptr);
            if (!f.valid()) return false;
            f.Set<void*>(L"player", me);
            return ue_wrap::Call(maker, f);
        };
        if (s_step == 2) {
            const int a = aimAt(s_crate[0]);
            if (a != 0) {
                UE_LOGI("[STRUT] slot 1: aimed at the first crate (%d), the maker's RMB (ran=%d)", a, a > 0 && call(L"playerHandUse_RMB") ? 1 : 0);
                s_fan = coop::director::AimFan();
                s_step = a > 0 ? 3 : 9;
            }
        } else if (s_step == 3) {
            const int a = aimAt(s_crate[1]);
            if (a != 0) {
                UE_LOGI("[STRUT] slot 1: aimed at the second crate (%d), the maker's release (ran=%d)", a,
                        a > 0 && call(L"playerHandRelease_RMB") ? 1 : 0);
                s_step = 9;
            }
        }
    }
    static uint64_t s_next = 0;
    if (t < 42000u || t > 200000u || t < s_next) return;
    s_next = t + 2000u;
    std::string line;
    int n = 0;
    for (void* g : R::FindObjectsByClass(L"prop_gst_C")) {
        if (!g || !R::IsLive(g) || R::NameStartsWith(R::NameOf(g), L"Default__")) continue;
        auto end = [&](const wchar_t* f) -> unsigned {
            const int32_t o = R::FindPropertyOffset(R::ClassOf(g), f);
            void* const a = o >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(g) + o) : nullptr;
            return a && R::IsLive(a) ? static_cast<unsigned>(coop::element::Registry::Get().EidForActor(a)) : 0u;
        };
        char buf[80];
        std::snprintf(buf, sizeof(buf), " [eid %u: %u-%u]", static_cast<unsigned>(coop::element::Registry::Get().EidForActor(g)),
                      end(L"actor_a"), end(L"actor_b"));
        line += buf;
        ++n;
    }
    UE_LOGI("[STRUT] %s t=%llu: %d strut(s):%s", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), n, line.c_str());
    if (host && t >= 100000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=spark: a client's wire spark on a bulb with no wire. HOST 40 s: a bulb frozen 1.5 m before slot 1's
// view. Slot 1, 44 s: a spark into its hand (its row the class default's `name`), its view turned until its look trace names
// the bulb; 52 s: the spark's own LMB (one pass); 58 s: its RMB, held, released at 66 s. Every peer, each half second from
// 50 s to 86 s (`[SPARK]`): whether it shows the bulb on.
bool SparkMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "spark";
    return v;
}

void SparkStep(bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    static int s_step = 0;
    if (host && s_step == 0 && t >= 40000u) {
        coop::RemotePlayer* const p1 = coop::players::Registry::Get().Puppet(1);
        void* const body = p1 && p1->valid() ? p1->GetActor() : nullptr;
        if (!body) return;
        s_step = 1;
        ue_wrap::FVector b{};
        ue_wrap::FRotator rot{};
        E::TryGetActorLocation(body, b);
        E::TryGetActorRotation(body, rot);
        const float y = rot.Yaw * 0.0174533f;
        UE_LOGI("[SPARK] host: a bulb before slot 1 (ok=%d)",
                GlueFrozen(L"prop_wireComponent_bulb_C", ue_wrap::FVector{b.X + 150.f * std::cos(y), b.Y + 150.f * std::sin(y), b.Z + 20.f}) ? 1 : 0);
    }
    auto bulbNear = [&](const ue_wrap::FVector& at) -> void* {
        for (void* o : R::FindObjectsByClass(L"prop_wireComponent_bulb_C")) {
            ue_wrap::FVector q{};
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") && E::TryGetActorLocation(o, q) &&
                (q.X - at.X) * (q.X - at.X) + (q.Y - at.Y) * (q.Y - at.Y) < 400.f * 400.f)
                return o;
        }
        return nullptr;
    };
    static void* s_bulb = nullptr;
    coop::RemotePlayer* const p1 = host ? coop::players::Registry::Get().Puppet(1) : nullptr;
    void* const body1 = host ? (p1 && p1->valid() ? p1->GetActor() : nullptr) : me;
    if (!s_bulb && body1 && t >= 42000u) {
        ue_wrap::FVector at{};
        if (E::TryGetActorLocation(body1, at)) s_bulb = bulbNear(at);
    }
    if (slot1) {
        static coop::director::AimFan s_fan;
        auto call = [&](const wchar_t* fn) {
            void* const spark = coop::hand_item::LocalHandActor();
            ue_wrap::ParamFrame f(spark ? R::FindDispatchFunctionCached(R::ClassOf(spark), fn) : nullptr);
            if (!f.valid()) return false;
            f.Set<void*>(L"player", me);
            return ue_wrap::Call(spark, f);
        };
        if (s_step == 0 && t >= 44000u) {
            s_step = 1;
            void* const cdo = R::FindClassDefaultObject(L"prop_wireSpark_C");
            const int32_t on = cdo ? R::FindPropertyOffset(R::ClassOf(cdo), L"name") : -1;
            std::wstring row = L"wireSpark";
            if (on >= 0) row = R::ToString(*reinterpret_cast<R::FName*>(static_cast<char*>(cdo) + on));
            UE_LOGI("[SPARK] slot 1: a spark '%ls' into its hand (ok=%d)", row.c_str(),
                    coop::dev::drill_hand::TakeIntoHandNow(row.c_str(), L"prop_wireSpark_C") ? 1 : 0);
        }
        if (s_step == 1 && s_bulb) {   // aimed, and the aim held through the presses
            ue_wrap::FVector o{}, e{};
            if (E::GetActorBounds(s_bulb, true, o, e)) {
                const bool aimed = E::ReadMainPlayerHitActor(me) == s_bulb;
                const auto st = s_fan.Tick(me, o, aimed);
                if (st != coop::director::AimFan::State::Working) {
                    UE_LOGI("[SPARK] slot 1: its view %s the bulb", st == coop::director::AimFan::State::Aimed ? "names" : "never named");
                    s_step = st == coop::director::AimFan::State::Aimed ? 2 : 9;
                }
            }
        }
        if (s_step == 2 && t >= 52000u) { s_step = 3; UE_LOGI("[SPARK] slot 1: the spark's LMB (ran=%d)", call(L"playerHandUse_LMB") ? 1 : 0); }
        if (s_step == 3 && t >= 58000u) { s_step = 4; UE_LOGI("[SPARK] slot 1: the spark's RMB, held (ran=%d)", call(L"playerHandUse_RMB") ? 1 : 0); }
        if (s_step == 4 && t >= 66000u) { s_step = 5; UE_LOGI("[SPARK] slot 1: the RMB let go (ran=%d)", call(L"playerHandRelease_RMB") ? 1 : 0); }
    }
    static uint64_t s_next = 0;
    if (t < 50000u || t > 86000u || t < s_next || !s_bulb) return;
    s_next = t + 500u;
    static std::string s_line;
    s_line += coop::wire_sync::PartShown(static_cast<uint32_t>(coop::element::Registry::Get().EidForActor(s_bulb))) ? '1' : '0';
    if (s_line.size() % 8 == 0)
        UE_LOGI("[SPARK] %s t=%llu: the bulb on, each half second: %s", host ? "host" : "client",
                static_cast<unsigned long long>(t / 1000u), s_line.c_str());
    if (host && t >= 85500u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=propgun: a client's prop gun, loaded with a brick. Slot 1, 44 s: the prop gun into its hand, its
// `prop` the row `brick`; 50, 53 and 56 s: a shot by the gun's own LMB, its view level. Every peer, each 2 s
// (`[PROPGUN]`): the bricks (props named `brick`) within 30 m of slot 1's body.
bool PropGunMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "propgun";
    return v;
}

void PropGunStep(bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    static bool s_unlocked = false;
    if (!s_unlocked) {
        s_unlocked = true;
        for (void* g : R::FindObjectsByClass(L"mainGamemode_C")) {
            if (!g || !R::IsLive(g) || R::NameStartsWith(R::NameOf(g), L"Default__")) continue;
            const int32_t off = R::FindPropertyOffset(R::ClassOf(g), L"unlockFunGunsInStory");
            if (off >= 0) *reinterpret_cast<bool*>(static_cast<char*>(g) + off) = true;
        }
    }
    static int s_step = 0;
    if (slot1) {
        if (s_step == 0 && t >= 44000u) {
            s_step = 1;
            UE_LOGI("[PROPGUN] slot 1: the prop gun into its hand (ok=%d)",
                    coop::dev::drill_hand::TakeIntoHandNow(L"fungun_propgun", L"prop_funGun_propgun_C") ? 1 : 0);
        }
        if (s_step >= 1 && s_step <= 3 && t >= 47000u + 3000u * static_cast<uint64_t>(s_step)) {
            void* const gun = coop::hand_item::LocalHandActor();
            const int32_t gp = gun ? R::FindPropertyOffset(R::ClassOf(gun), L"prop") : -1;
            const int on = 0;
            if (gp >= 0) *reinterpret_cast<R::FName*>(static_cast<char*>(gun) + gp) = ue_wrap::fname_utils::StringToFName(L"brick");
            ue_wrap::FRotator rot = E::GetControlRotation(E::GetController(me));
            rot.Pitch = 5.f;
            E::SetControlRotation(E::GetController(me), rot);
            bool ran = false;
            if (gun && R::IsLive(gun)) {
                if (const int32_t o = R::FindPropertyOffset(R::ClassOf(gun), L"ammo_primary"); o >= 0)
                    *reinterpret_cast<int32_t*>(static_cast<char*>(gun) + o) = 30;
                if (const int32_t o = R::FindPropertyOffset(R::ClassOf(gun), L"reload_primary"); o >= 0)
                    *reinterpret_cast<float*>(static_cast<char*>(gun) + o) = 0.f;
                ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(gun), L"playerHandUse_LMB"));
                ran = f.valid() && f.Set<void*>(L"player", me) && ue_wrap::Call(gun, f);
                ue_wrap::ParamFrame up(R::FindDispatchFunctionCached(R::ClassOf(gun), L"playerHandRelease_LMB"));
                if (up.valid() && up.Set<void*>(L"player", me)) ue_wrap::Call(gun, up);
            }
            UE_LOGI("[PROPGUN] slot 1: shot %d (loaded %d, ran=%d)", s_step, on >= 0 && gp >= 0 ? 1 : 0, ran ? 1 : 0);
            ++s_step;
        }
    }
    static uint64_t s_next = 0;
    if (t < 42000u || t > 200000u || t < s_next) return;
    s_next = t + 2000u;
    void* body = me;
    if (!slot1) {
        coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(1);
        body = rp && rp->valid() ? rp->GetActor() : nullptr;
    }
    ue_wrap::FVector at{};
    if (!body || !E::TryGetActorLocation(body, at)) return;
    int n = 0;
    for (void* o : R::FindObjectsByClass(L"prop_C")) {
        ue_wrap::FVector q{};
        const int32_t pn = o ? R::FindPropertyOffset(R::ClassOf(o), L"name") : -1;
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") && pn >= 0 &&
            R::NameEquals(*reinterpret_cast<R::FName*>(static_cast<char*>(o) + pn), L"brick") && E::TryGetActorLocation(o, q) &&
            (q.X - at.X) * (q.X - at.X) + (q.Y - at.Y) * (q.Y - at.Y) < 3000.f * 3000.f)
            ++n;
    }
    UE_LOGI("[PROPGUN] %s t=%llu: %d brick(s) within 30 m of slot 1", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), n);
    if (host && t >= 85000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=boom: a hydrogen balloon, an explosive vehicle, wire dynamite, a wire jet and a wire laser.
// HOST 40 s: the balloon, the vehicle and a battery with the dynamite, the jet and the laser (all frozen) 15 m before it;
// every client beside the host. 45 s: wires from the battery to the jet and the laser; 50 s: the balloon lit, 53 s
// broken; 60 s: 500 impact damage to the vehicle; 68 s: a wire to the dynamite. Every peer, each 2 s (`[BOOM]`): the explosions born
// near the layout since the start, whether it shows the jet and the laser on (each half second), and whether the balloon, the vehicle and
// the dynamite still stand.
bool BoomMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "boom";
    return v;
}

void BoomStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_haveBase = false;
    static int s_step = 0;
    static void* s_battery = nullptr;
    const wchar_t* const names[5] = {L"prop_balloon_h_C", L"prop_explodVehicle_C", L"prop_wireComponent_dynamite_C",
                                     L"prop_wireComponent_jet_C", L"prop_wireComponent_laser_C"};
    auto spot = [&](int k) { return ue_wrap::FVector{s_base.X, s_base.Y - 400.f + 200.f * static_cast<float>(k), s_base.Z + 30.f}; };
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 1500.f, at.Y, at.Z};
        s_haveBase = true;
        int ok = 0;
        for (int k = 0; k < 5; ++k) ok = ok * 10 + (GlueFrozen(names[k], spot(k)) ? 1 : 0);
        s_battery = GlueFrozen(L"prop_wirebattery_C", ue_wrap::FVector{s_base.X - 150.f, s_base.Y, s_base.Z + 30.f});
        UE_LOGI("[BOOM] host: the five laid (ok=%05d), the battery (%d)", ok, s_battery ? 1 : 0);
        for (int k = 1; k <= 2; ++k)
            coop::teleport_client::OrderToPose(session, k, ue_wrap::FVector{at.X + 150.f, at.Y + 100.f * k, at.Z + 20.f},
                                               ue_wrap::FRotator{});
    }
    if (!host && !s_haveBase) {
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 1500.f, at.Y, at.Z};
                s_haveBase = WireNearest(names[3], spot(3)) != nullptr;
            }
        }
    }
    if (!s_haveBase) return;
    void* part[5];
    for (int k = 0; k < 5; ++k) part[k] = WireNearest(names[k], spot(k));
    if (host && s_step == 1 && t >= 45000u) {
        s_step = 2;
        UE_LOGI("[BOOM] host: wires to the jet and the laser (ok=%d%d)", WireDraw(s_battery, part[3]) ? 1 : 0,
                WireDraw(s_battery, part[4]) ? 1 : 0);
    }
    auto call = [](void* o, const wchar_t* fn, float damage) {
        ue_wrap::ParamFrame f(o ? R::FindDispatchFunctionCached(R::ClassOf(o), fn) : nullptr);
        if (!f.valid()) return false;
        if (damage > 0.f) f.Set<float>(L"damage", damage);
        return ue_wrap::Call(o, f);
    };
    if (host && s_step == 2 && t >= 50000u) {   // a balloon bursts into a blast only while it burns (its `flamebase`)
        s_step = 3;
        ue_wrap::ParamFrame f(part[0] ? R::FindDispatchFunctionCached(R::ClassOf(part[0]), L"ignite") : nullptr);
        UE_LOGI("[BOOM] host: the balloon lit (ran=%d)", f.valid() && f.Set<float>(L"fuel", 10.f) && ue_wrap::Call(part[0], f) ? 1 : 0);
    }
    if (host && s_step == 3 && t >= 53000u) { s_step = 4; UE_LOGI("[BOOM] host: the balloon broken (ran=%d)", call(part[0], L"broken", 0.f) ? 1 : 0); }
    if (host && s_step == 4 && t >= 60000u) {
        s_step = 5;
        // Its `canexplode` follows setPropProps' `active`, which the frozen spawn cleared.
        if (const int32_t oc = part[1] ? R::FindPropertyOffset(R::ClassOf(part[1]), L"canexplode") : -1; oc >= 0)
            *(static_cast<char*>(part[1]) + oc) = 1;
        UE_LOGI("[BOOM] host: 500 impact damage to the vehicle (ran=%d)", call(part[1], L"impactDamageCPP", 500.f) ? 1 : 0);
    }
    if (host && s_step == 5 && t >= 68000u) {
        s_step = 6;
        UE_LOGI("[BOOM] host: a wire to the dynamite (ok=%d)", WireDraw(s_battery, part[2]) ? 1 : 0);
    }
    // The explosions born near the layout: each one counted once, by its pointer, while it lives.
    static std::vector<void*> s_seen;
    for (void* o : R::FindObjectsByClass(L"explosion_C")) {
        ue_wrap::FVector q{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
        if ((q.X - s_base.X) * (q.X - s_base.X) + (q.Y - s_base.Y) * (q.Y - s_base.Y) > 2000.f * 2000.f) continue;
        if (std::find(s_seen.begin(), s_seen.end(), o) == s_seen.end()) s_seen.push_back(o);
    }
    static uint64_t s_next = 0;
    if ((host && t < 46000u) || t > 200000u || t < s_next) return;
    s_next = t + 500u;
    auto shown = [](void* o) {
        return o && coop::wire_sync::PartShown(static_cast<uint32_t>(coop::element::Registry::Get().EidForActor(o))) ? 1 : 0;
    };
    if (host && part[3] && s_battery) {
        ue_wrap::ParamFrame ti(R::FindDispatchFunctionCached(R::ClassOf(s_battery), L"GetActorTickInterval"));
        const float iv = ti.valid() && ue_wrap::Call(s_battery, ti) ? ti.Get<float>(L"ReturnValue") : -1.f;
        UE_LOGI("[BOOM] host: the battery's tick interval %.3f s", iv);
    }
    UE_LOGI("[BOOM] %s t=%llu: explosions %zu; jet %d, laser %d; standing: balloon %d, vehicle %d, dynamite %d",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), s_seen.size(), shown(part[3]), shown(part[4]),
            part[0] ? 1 : 0, part[1] ? 1 : 0, part[2] ? 1 : 0);
    if (host && t >= 95000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=switch: two wall lights and a tripod spotlight's head, a bomb box and a cockroach nest. HOST
// 40 s: the three lights and the nest 3 m before it (frozen), the bomb box 12 m off; every client beside them; 64 s: slot 1
// sent beside the box. Slot 1: 50, 53 and 56 s its use (action 4) of each light; 62 s its use of the nest (its addRoach);
// 78 s its open of the bomb box.
// Every peer, each 2 s (`[SWITCH]`): each light's `active`, the roach master's roach count, the explosions near the box
// and whether the box stands.
bool SwitchMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "switch";
    return v;
}

}  // namespace coop::dev::entity_probe::detail
