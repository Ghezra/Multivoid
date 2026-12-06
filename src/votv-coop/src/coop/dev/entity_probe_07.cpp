// src/coop/dev/entity_probe_07.cpp -- part 7 of 19 of entity_probe (see coop/dev/entity_probe.h); its arms are told where
// each is defined. TEST-ONLY.

#include "entity_probe_detail.h"   // co-located private header

namespace coop::dev::entity_probe::detail {

void HoseFaucetStep(bool host, uint64_t t) {
    namespace E = ue_wrap::engine;
    namespace H = ue_wrap::ground_hose;
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const int slot = coop::players::Registry::Get().LocalPeerId();
    static void* s_faucet = nullptr;
    static void* s_hose = nullptr;
    static int s_step = 0;
    auto live = [](void* o) { return o && R::IsLive(o); };
    if (!host && slot == 1 && s_step == 0 && t >= 50000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        const float yaw = E::GetCameraRotation().Yaw * 3.14159265f / 180.f;
        void* const cls = ue_wrap::asset_load::LoadObjectByPath(L"/Game/objects/faucet.faucet_C");
        s_faucet = cls ? E::SpawnActor(cls, {at.X + 150.f * std::cos(yaw), at.Y + 150.f * std::sin(yaw), at.Z - 80.f}) : nullptr;
        UE_LOGI("[HOSE] slot 1: a faucet %p", s_faucet);
    }
    if (!host && slot == 1 && s_step == 1 && t >= 55000u) {
        s_step = 2;
        ue_wrap::asset_load::LoadObjectByPath(L"/Game/objects/prop_hose.prop_hose_C");
        ue_wrap::FVector f{};
        if (live(s_faucet) && E::TryGetActorLocation(s_faucet, f) && (s_hose = H::Spawn(f)) != nullptr)
            E::SetActorTickEnabled(s_hose, true);
        UE_LOGI("[HOSE] slot 1: a hose laying from it %p", s_hose);
    }
    if (!host && slot == 1 && s_step == 2 && t >= 58000u) {
        s_step = 3;
        ue_wrap::FVector f{}, m{};
        ue_wrap::save_record::SaveRecord rec;
        bool ok = false;
        if (live(s_faucet) && live(s_hose) && E::TryGetActorLocation(s_faucet, f) && E::TryGetActorLocation(me, m) &&
            H::Capture(s_hose, rec)) {
            const float dx = f.X - m.X, dy = f.Y - m.Y, d = std::sqrt(dx * dx + dy * dy) + 1.f;
            const float ex = f.X + 400.f * dx / d, ey = f.Y + 400.f * dy / d;
            rec.vectors = {{{f.X, f.Y, f.Z - 70.f}, {(f.X + ex) / 2, (f.Y + ey) / 2, f.Z}, {ex, ey, f.Z}}};
            rec.names = {{ue_wrap::appliance::GetKeyString(s_faucet), L"None"}};
            ok = H::Apply(s_hose, rec, s_faucet, nullptr, ue_wrap::save_record::ClassLoad::Immediate);
        }
        UE_LOGI("[HOSE] slot 1: the hose finished (ok=%d)", ok ? 1 : 0);
    }
    if (!host && slot == 1 && s_step == 3 && t >= 95000u) {
        s_step = 4;
        UE_LOGI("[HOSE] slot 1: the faucet's action 7 (ok=%d)",
                live(s_faucet) && ue_wrap::appliance::CallAction(s_faucet, me, 7) ? 1 : 0);
    }
    static uint64_t s_next = 0;
    if (t < 35000u || t > 175000u || t < s_next) return;
    s_next = t + 5000u;
    std::wstring faucets, hoses;
    for (void* o : R::FindObjectsByClass(L"faucet_C"))
        if (live(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) faucets += ue_wrap::appliance::GetKeyString(o) + L" ";
    std::vector<void*> hs;
    H::ListHoses(hs);
    for (void* h : hs)
        hoses += H::KeyOf(h) + (H::IsLaying(h) ? L"(laying" : L"(done") + (H::FaucetOf(h) ? L",tied) " : L",untied) ");
    UE_LOGI("[HOSE] %s t=%llu: hose class %d; faucets [%ls]; hoses [%ls]", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), H::HoseClass() ? 1 : 0, faucets.c_str(), hoses.c_str());
    if (host && t >= 170000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=skelechair: the skeleton in the centre chair. HOST 40 s: every triggerBase_skeleChair_C, every
// trigger box whose `objects` names one (its class, name, place, count and filter), skeletonChair_C's class chain and the
// centre chair. HOST 60 s: slot 1 moved into that box, so the host's box runs for its puppet and slot 1's own; HOST 80 s,
// with no skeleton yet, the trigger's own runTrigger. Every peer, each 5 s from 35 s (`[SKELE]`):
// every skeletonChair_C here and its place, and the centre chair's place and yaw.
bool SkeleMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "skelechair";
    return v;
}

void SkeleStep(coop::net::Session& session, bool host, uint64_t t) {
    namespace E = ue_wrap::engine;
    auto live = [](const wchar_t* cls) {
        std::vector<void*> out;
        for (void* o : R::FindObjectsByClass(cls))
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) out.push_back(o);
        return out;
    };
    auto chair = [&]() -> void* {
        void* const gm = R::FindObjectByClass(L"mainGamemode_C");
        ue_wrap::ParamFrame f(gm ? R::FindDispatchFunctionCached(R::ClassOf(gm), L"getObjectFromKey") : nullptr);
        const R::FName key = ue_wrap::fname_utils::StringToFName(L"centerChair");
        if (!f.valid() || !(f.Set<R::FName>(L"key", key) || f.Set<R::FName>(L"Key", key)) || !ue_wrap::Call(gm, f)) return nullptr;
        void* const o = f.Get<void*>(L"output");
        return o && R::IsLive(o) ? o : nullptr;
    };
    static int s_step = 0;
    static ue_wrap::FVector s_box{};
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        const auto trig = live(L"triggerBase_skeleChair_C");
        for (void* tr : trig) {
            ue_wrap::FVector at{};
            E::TryGetActorLocation(tr, at);
            UE_LOGI("[SKELE] host: trigger %ls at (%.0f,%.0f,%.0f)", R::ToString(R::NameOf(tr)).c_str(), at.X, at.Y, at.Z);
        }
        for (const wchar_t* bc : {L"trigger_box_C", L"trigger_box_N_C", L"trigger_box_AB_C"})
            for (void* box : live(bc)) {
                const int32_t off = R::FindPropertyOffset(R::ClassOf(box), L"objects");
                if (off < 0) continue;
                void** const data = *reinterpret_cast<void***>(static_cast<char*>(box) + off);
                const int32_t num = *reinterpret_cast<int32_t*>(static_cast<char*>(box) + off + 8);
                for (int32_t i = 0; data && i < num && i < 64; ++i) {
                    void* const o = data[i];
                    if (!o || !R::IsLive(o) || !R::NameEquals(R::NameOf(R::ClassOf(o)), L"triggerBase_skeleChair_C")) continue;
                    ue_wrap::FVector at{};
                    E::TryGetActorLocation(box, at);
                    s_box = at;
                    const int32_t no = R::FindPropertyOffset(R::ClassOf(box), L"n");
                    const int32_t fo = R::FindPropertyOffset(R::ClassOf(box), L"filter");
                    UE_LOGI("[SKELE] host: box %ls (%ls) at (%.0f,%.0f,%.0f) n=%d filter=%d names it", R::ToString(R::NameOf(box)).c_str(), bc,
                            at.X, at.Y, at.Z, no >= 0 ? *reinterpret_cast<int32_t*>(static_cast<char*>(box) + no) : -1,
                            fo >= 0 ? *reinterpret_cast<int32_t*>(static_cast<char*>(box) + fo + 8) : -1);
                }
            }
        void* const cls = CR::ResolveClass(L"skeletonChair_C", CR::AnyFamily(), CR::Load::Immediate).cls;
        std::wstring chain;
        for (void* c = cls; c; c = R::SuperStructOf(c)) chain += R::ToString(R::NameOf(c)) + L" < ";
        UE_LOGI("[SKELE] host: skeletonChair_C chain %ls; %zu trigger(s); centre chair %p", chain.c_str(), trig.size(), chair());
    }
    if (host && s_step == 1 && t >= 60000u) {
        s_step = 2;
        UE_LOGI("[SKELE] host: slot 1 moved into the box (ok=%d)",
                coop::teleport_client::OrderToPose(session, 1, s_box, ue_wrap::FRotator{}) ? 1 : 0);
    }
    if (host && s_step == 2 && t >= 80000u) {
        s_step = 3;
        if (!live(L"skeletonChair_C").empty()) return;
        const auto trig = live(L"triggerBase_skeleChair_C");
        void* const tr = trig.empty() ? nullptr : trig.front();
        ue_wrap::ParamFrame f(tr ? R::FindDispatchFunctionCached(R::ClassOf(tr), L"runTrigger") : nullptr);
        const bool ran = f.valid() && f.Set<void*>(L"owner", nullptr) && f.Set<int32_t>(L"index", 0) && ue_wrap::Call(tr, f);
        UE_LOGI("[SKELE] host: runTrigger ran=%d", ran ? 1 : 0);
    }
    static uint64_t s_next = 0;
    if (t < 35000u || t > 120000u || t < s_next) return;
    s_next = t + 5000u;
    const auto sk = live(L"skeletonChair_C");
    ue_wrap::FVector at{};
    if (!sk.empty()) E::TryGetActorLocation(sk.front(), at);
    void* const c = chair();
    ue_wrap::FVector ca{};
    ue_wrap::FRotator cr{};
    if (c) E::TryGetActorLocation(c, ca);
    const float yaw = c && E::TryGetActorRotation(c, cr) ? cr.Yaw : 0.f;
    UE_LOGI("[SKELE] %s t=%llu: %zu skeleton(s) first at (%.0f,%.0f,%.0f); centre chair %ls at (%.0f,%.0f,%.0f) yaw %.0f",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), sk.size(), at.X, at.Y, at.Z,
            c ? R::ToString(R::NameOf(c)).c_str() : L"-", ca.X, ca.Y, ca.Z, yaw);
    if (host && t >= 115000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=soap: a soap bar's uses. HOST 40 s: a soap bar of five 1.5 m before it. CLIENT slot 1, 55 s: a
// sponge into its hand; 60 s and 64 s: the bar's own playerUsedOn with its held sponge, its sponge dried between, as a
// player's use with a dry sponge runs it. HOST 80 s: a sponge into its hand and one use of its own. Every peer, each 4 s
// from 35 s (`[SOAP]`): every bar's element id and count, and its held sponge's soap.
bool SoapMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "soap";
    return v;
}

void SoapStep(bool host, uint64_t t) {
    namespace E = ue_wrap::engine;
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const int slot = coop::players::Registry::Get().LocalPeerId();
    auto bar = []() -> void* {
        for (void* o : R::FindObjectsByClass(L"prop_food_soap_C"))
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) return o;
        return nullptr;
    };
    auto field = [](void* o, const wchar_t* n) -> char* {
        const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), n) : -1;
        return off >= 0 ? static_cast<char*>(o) + off : nullptr;
    };
    auto use = [&](void* b) {
        void* const sponge = coop::hand_item::LocalHandActor();
        if (char* const s = field(sponge, L"soapamount")) *reinterpret_cast<float*>(s) = 0.f;
        ue_wrap::ParamFrame f(b ? R::FindDispatchFunctionCached(R::ClassOf(b), L"playerUsedOn") : nullptr);
        return sponge && f.valid() && f.Set<void*>(L"player", me) && f.Set<void*>(L"holdObject", sponge) && ue_wrap::Call(b, f);
    };
    static int s_step = 0;
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        const float yaw = E::GetCameraRotation().Yaw * 3.14159265f / 180.f;
        void* const cls = CR::ResolveClass(L"prop_food_soap_C", CR::AnyFamily(), CR::Load::Immediate).cls;
        void* const b = cls ? E::SpawnActor(cls, {at.X + 150.f * std::cos(yaw), at.Y + 150.f * std::sin(yaw), at.Z}) : nullptr;
        char* const n = field(b, L"soapamount");
        const int32_t was = n ? *reinterpret_cast<int32_t*>(n) : -1;
        if (n) *reinterpret_cast<int32_t*>(n) = 5;
        UE_LOGI("[SOAP] host: a soap bar %p (its own count %d, set to 5)", b, was);
    }
    if (!host && slot == 1 && s_step == 0 && t >= 55000u) {
        s_step = 1;
        UE_LOGI("[SOAP] slot 1: a sponge into its hand (ok=%d)",
                coop::dev::drill_hand::TakeIntoHandNow(L"sponge", L"prop_sponge_C") ? 1 : 0);
    }
    if (!host && slot == 1 && (s_step == 1 || s_step == 2) && t >= (s_step == 1 ? 60000u : 64000u)) {
        ++s_step;
        UE_LOGI("[SOAP] slot 1: used the bar with its sponge (ran=%d)", use(bar()) ? 1 : 0);
    }
    if (host && s_step == 1 && t >= 80000u) {
        s_step = 2;
        const bool took = coop::dev::drill_hand::TakeIntoHandNow(L"sponge", L"prop_sponge_C");
        UE_LOGI("[SOAP] host: a sponge into its hand (ok=%d)", took ? 1 : 0);
    }
    if (host && s_step == 2 && t >= 84000u) {
        s_step = 3;
        UE_LOGI("[SOAP] host: used the bar with its sponge (ran=%d)", use(bar()) ? 1 : 0);
    }
    static uint64_t s_next = 0;
    if (t < 35000u || t > 120000u || t < s_next) return;
    s_next = t + 4000u;
    void* const b = bar();
    char* const n = field(b, L"soapamount");
    char* const sp = field(coop::hand_item::LocalHandActor(), L"soapamount");
    UE_LOGI("[SOAP] %s t=%llu: bar eid=%u count=%d; held sponge soap=%.0f", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), b ? static_cast<unsigned>(coop::element::Registry::Get().EidForActor(b)) : 0u,
            n ? *reinterpret_cast<int32_t*>(n) : -1, sp ? *reinterpret_cast<float*>(sp) : -1.f);
    if (host && t >= 115000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=xmaslights: strings of Christmas lights laid and taken down. HOST 40 s: a string of three points
// 2 m before it, laid as a held spool's clicks lay one (the string's own addLight, then Finish). CLIENT slot 1, 50 s: one
// of its own beside its body, without lights (`nolight`, as the no-light spool lays). Slot 1, 75 s: takes the host's
// down with its action 7, as its radial menu does. Every peer, each 5 s from 35 s (`[XMAS]`): every string, its key,
// whether it is finished, its nolight, its point and light counts, and its place.
bool XmasMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "xmaslights";
    return v;
}

int32_t XmasCount(void* o, const wchar_t* arr) {
    const int32_t off = R::FindPropertyOffset(R::ClassOf(o), arr);
    return off >= 0 ? *reinterpret_cast<const int32_t*>(static_cast<const char*>(o) + off + 8) : -1;
}

void* XmasLay(const ue_wrap::FVector& at, float yaw, bool noLight) {
    namespace E = ue_wrap::engine;
    void* const cls = CR::ResolveClass(L"xmaslight_C", CR::AnyFamily(), CR::Load::Immediate).cls;
    void* const s = cls ? E::SpawnActor(cls, at) : nullptr;
    if (!s) return nullptr;
    if (noLight) {
        int32_t off = -1;
        uint8_t mask = 0;
        if (R::FindBoolProperty(R::ClassOf(s), L"nolight", off, mask)) static_cast<uint8_t*>(s)[off] |= mask;
    }
    const float c = std::cos(yaw + 1.5708f), n = std::sin(yaw + 1.5708f);
    for (int i = 0; i < 3; ++i) {
        ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(s), L"addLight"));
        const ue_wrap::FVector p{at.X + c * 80.f * i, at.Y + n * 80.f * i, at.Z + 60.f + 20.f * (i % 2)};
        if (!f.valid() || !f.Set<ue_wrap::FVector>(L"loc", p) || !ue_wrap::Call(s, f)) return nullptr;
    }
    ue_wrap::ParamFrame fin(R::FindDispatchFunctionCached(R::ClassOf(s), L"Finish"));
    return fin.valid() && ue_wrap::Call(s, fin) ? s : nullptr;
}

void XmasStep(bool host, uint64_t t) {
    namespace E = ue_wrap::engine;
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    ue_wrap::FVector mine{};
    E::TryGetActorLocation(me, mine);
    const float yaw = E::GetCameraRotation().Yaw * 3.14159265f / 180.f;
    const int slot = coop::players::Registry::Get().LocalPeerId();
    static int s_step = 0;
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        void* const s = XmasLay({mine.X + 200.f * std::cos(yaw), mine.Y + 200.f * std::sin(yaw), mine.Z}, yaw, false);
        UE_LOGI("[XMAS] host: laid a string %p", s);
    }
    if (!host && slot == 1 && s_step == 0 && t >= 50000u) {
        s_step = 1;
        void* const s = XmasLay({mine.X - 150.f * std::sin(yaw), mine.Y + 150.f * std::cos(yaw), mine.Z}, yaw, true);
        UE_LOGI("[XMAS] slot 1: laid a string without lights %p", s);
    }
    if (!host && slot == 1 && s_step == 1 && t >= 75000u) {
        s_step = 2;
        void* pick = nullptr;
        float pickD = -1.f;
        for (void* o : R::FindObjectsByClass(L"xmaslight_C")) {
            ue_wrap::FVector at{};
            if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || BoolOf(o, L"nolight") == 1 ||
                !E::TryGetActorLocation(o, at))
                continue;
            const float d = (at.X - mine.X) * (at.X - mine.X) + (at.Y - mine.Y) * (at.Y - mine.Y);
            if (d > pickD) { pickD = d; pick = o; }
        }
        ue_wrap::ParamFrame pf(pick ? R::FindDispatchFunction(R::ClassOf(pick), L"actionOptionIndex", nullptr) : nullptr);
        const bool ran = pf.valid() && pf.Set<void*>(L"player", me) && pf.Set<uint8_t>(L"action", 7) && ue_wrap::Call(pick, pf);
        UE_LOGI("[XMAS] slot 1: took the host's string down (%.0f m away, ran=%d)", pickD >= 0.f ? std::sqrt(pickD) / 100.f : -1.f,
                ran ? 1 : 0);
    }
    static uint64_t s_next = 0;
    if (t < 35000u || t > 160000u || t < s_next) return;
    s_next = t + 5000u;
    int n = 0;
    for (void* o : R::FindObjectsByClass(L"xmaslight_C")) {
        ue_wrap::FVector at{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, at)) continue;
        ++n;
        static R::InstanceOffset s_key(L"Key");
        const int32_t ko = s_key.Of(o);
        const std::wstring key = ko >= 0 ? R::ToString(*reinterpret_cast<const R::FName*>(static_cast<const char*>(o) + ko)) : L"?";
        UE_LOGI("[XMAS] %s t=%llu: string key=%ls fin=%d nolight=%d points=%d lights=%d at=(%.0f,%.0f,%.0f)",
                host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), key.c_str(), BoolOf(o, L"fin"),
                BoolOf(o, L"nolight"), XmasCount(o, L"spheres"), XmasCount(o, L"lights"), at.X, at.Y, at.Z);
    }
    UE_LOGI("[XMAS] %s t=%llu: %d strings", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), n);
    if (host && t >= 155000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=chipcue: a woodchipper's chipping on every peer. HOST: 40 s the woodchipper nearest it, or one
// spawned 2 m before it; 110 s its chippingSnd(true), as its intake runs it when it eats; 130 s chippingSnd(false). Every
// peer, each 2 s from 60 s to 150 s (`[CHIP]`): that chipper's chip loop sound active, and its power2.
bool ChipCueMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "chipcue";
    return v;
}

void ChipCueStep(bool host, uint64_t t) {
    namespace E = ue_wrap::engine;
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    ue_wrap::FVector mine{};
    E::TryGetActorLocation(me, mine);
    auto nearest = [&]() -> void* {
        void* best = nullptr;
        float bestD = 1e30f;
        for (void* o : R::FindObjectsByClass(L"woodchipper_C")) {
            ue_wrap::FVector at{};
            if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, at)) continue;
            const float d = (at.X - mine.X) * (at.X - mine.X) + (at.Y - mine.Y) * (at.Y - mine.Y);
            if (d < bestD) { bestD = d; best = o; }
        }
        return best;
    };
    static int s_step = 0;
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        if (!nearest()) {
            void* const cls = CR::ResolveClass(L"woodchipper_C", CR::AnyFamily(), CR::Load::Immediate).cls;
            const ue_wrap::FRotator rot = E::GetCameraRotation();
            const float yaw = rot.Yaw * 3.14159265f / 180.f;
            void* const c = cls ? E::SpawnActor(cls, {mine.X + 200.f * std::cos(yaw), mine.Y + 200.f * std::sin(yaw), mine.Z}) : nullptr;
            UE_LOGI("[CHIP] host: a woodchipper spawned %p", c);
        }
    }
    auto chipping = [&](bool on) {
        void* const c = nearest();
        ue_wrap::ParamFrame f(c ? R::FindDispatchFunctionCached(R::ClassOf(c), L"chippingSnd") : nullptr);
        return f.valid() && f.Set<bool>(L"active", on) && ue_wrap::Call(c, f);
    };
    if (host && s_step == 1 && t >= 110000u) {
        s_step = 2;
        UE_LOGI("[CHIP] host: chippingSnd(true)=%d", chipping(true) ? 1 : 0);
    }
    if (host && s_step == 2 && t >= 130000u) {
        s_step = 3;
        UE_LOGI("[CHIP] host: chippingSnd(false)=%d", chipping(false) ? 1 : 0);
    }
    static uint64_t s_next = 0;
    if (t < 60000u || t > 150000u || t < s_next) return;
    s_next = t + 2000u;
    void* const c = nearest();
    if (!c) return;
    const int32_t lo = R::FindPropertyOffset(R::ClassOf(c), L"woodchipper_chiploop");
    void* const loop = lo >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(c) + lo) : nullptr;
    ue_wrap::ParamFrame act(loop ? R::FindDispatchFunctionCached(R::ClassOf(loop), L"IsActive") : nullptr);
    const bool active = act.valid() && ue_wrap::Call(loop, act) && act.Get<bool>(L"ReturnValue");
    const int32_t po = R::FindPropertyOffset(R::ClassOf(c), L"power2");
    const float power2 = po >= 0 ? *reinterpret_cast<const float*>(static_cast<const char*>(c) + po) : -1.f;
    UE_LOGI("[CHIP] %s t=%llu: chip loop active=%d power2=%.2f", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), active ? 1 : 0, power2);
    if (host && t >= 145000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=catalog: HOST, at 20 s, the game's store table (list_store) and prop table (list_props), a row a
// line (`[CATALOG]`, the table, the row, then each column's name and value), every column read through the engine's own
// column getter.
bool Catalog() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "catalog";
    return v;
}

void DumpTable(const wchar_t* name) {
    void* const table = R::FindObject(name, L"DataTable");
    void* const rs = table ? ue_wrap::data_table::RowStruct(table) : nullptr;
    std::vector<ue_wrap::data_table::RowRef> rows;
    if (!rs || !ue_wrap::data_table::Rows(table, rows, "entity_probe")) {
        UE_LOGW("[CATALOG] %ls: not found", name);
        return;
    }
    std::vector<std::wstring> cols;
    std::vector<std::vector<std::wstring>> vals;
    for (const auto& fld : R::EnumerateStructFields(rs)) {
        std::vector<std::wstring> v;
        if (!ue_wrap::data_table::ColumnAsStrings(table, fld.name, v)) continue;
        cols.push_back(fld.name.substr(0, fld.name.find(L'_')));
        vals.push_back(std::move(v));
    }
    UE_LOGI("[CATALOG] %ls: %zu rows, %zu columns (the first column holds %zu strings)", name, rows.size(), cols.size(),
            vals.empty() ? size_t{0} : vals[0].size());
    for (size_t i = 0; i < rows.size(); ++i) {
        std::wstring line = R::ToString(rows[i].key) + L" |";
        for (size_t c = 0; c < cols.size(); ++c) {
            // A column's strings are its rows', in the RowMap's order (no title row on this build).
            const size_t at = i;
            std::wstring v = at < vals[c].size() ? vals[c][at] : L"?";
            if (v.size() > 120) v = v.substr(0, 120);
            line += L" " + cols[c] + L"=" + v;
        }
        UE_LOGI("[CATALOG] %ls %ls", name, line.c_str());
    }
}

// VOTVCOOP_ENTITY_PROBE=scrap: a trash pile's scoop. HOST 40 s: slot 1 moved beside the first actorChipPile_C, whose
// place every peer is told by that pile; CLIENT slot 1, 55 s: the pile nearest its body runs its own turnIntoScrap,
// as the shovel's dig does. Every peer, each 5 s to 120 s (`[SCRAP]`): its piles, and whether one stands at the place.
bool Scrap() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "scrap";
    return v;
}

bool Four() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "four";
    return v;
}

bool Real() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "real";
    return v;
}

// `fn` on the first live `cls`, or on `holder`'s field when `cls` is null.
bool RunOn(const wchar_t* cls, const wchar_t* fn) {
    for (void* o : R::FindObjectsByClass(cls)) {
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__")) continue;
        void* const f = R::FindDispatchFunction(R::ClassOf(o), fn, nullptr);
        ue_wrap::ParamFrame pf(f);
        return pf.valid() && ue_wrap::Call(o, pf);
    }
    return false;
}

int g_realStep = 0;

void RealStep(uint64_t t) {
    if (g_realStep == 0 && t >= 35000u) {
        g_realStep = 1;
        // As the day cycle's superFogEvent does past its 5 % roll: the super fog at the origin, whose own spawnUfo mints
        // the Thunder Wisp.
        const CR::Resolved r = CR::ResolveClass(L"superFog_C", CR::AnyFamily(), CR::Load::Immediate);
        void* const fog = r.state == CR::ClassState::Found && r.cls ? E::SpawnActor(r.cls, ue_wrap::FVector{}) : nullptr;
        UE_LOGI("[ENTITY] host: the super fog spawned as its event spawns it (spawned=%d)", fog ? 1 : 0);
    }
    if (g_realStep == 1 && t >= 75000u) {
        g_realStep = 2;
        UE_LOGI("[ENTITY] host: the signal screen's spawn_trifo (ran=%d)",
                RunOn(L"analogDScreenTest_C", L"spawn_trifo") ? 1 : 0);
    }
}

size_t LiveCount(const wchar_t* cls) {
    size_t n = 0;
    for (void* o : R::FindObjectsByClass(cls))
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) ++n;
    return n;
}

void* Field(void* obj, const wchar_t* name) {
    const int32_t off = obj ? R::FindPropertyOffset(R::ClassOf(obj), name) : -1;
    if (off < 0) return nullptr;
    void* v = nullptr;
    std::memcpy(&v, static_cast<const uint8_t*>(obj) + off, sizeof(v));
    return v && R::IsLive(v) ? v : nullptr;
}

int RunMany(const wchar_t* cls, const wchar_t* fn, int times) {
    int n = 0;
    for (int i = 0; i < times; ++i) n += RunOn(cls, fn) ? 1 : 0;
    return n;
}

void Drive() {
    UE_LOGI("[ANOM] drive: log.Teleport=%d gost.Teleport=%d booth.Timer=%d goat.lookPlace=%d gm.tickerBody=%d "
            "gm.tickerFunguy=%d mimic.gen=%d",
            RunMany(L"log_C", L"Teleport", 1), RunMany(L"gost_C", L"Teleport", 1), RunMany(L"teleBooth_C", L"Timer", 40),
            RunMany(L"goat_C", L"lookPlace", 60), RunMany(L"mainGamemode_C", L"tickerBody", 300),
            RunMany(L"mainGamemode_C", L"tickerFunguy", 300),
            RunMany(L"impostorPropsMaster_C", L"gen", 10));
}

std::wstring Points(const wchar_t* cls) {
    std::wstring out;
    int k = 0;
    for (void* o : R::FindObjectsByClass(cls)) {
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__")) continue;
        ue_wrap::FVector at{};
        if (void* stand = std::wcscmp(cls, L"goat_C") == 0 ? Field(o, L"goatstand") : nullptr)
            at = ue_wrap::engine::GetComponentLocation(stand);
        else E::TryGetActorLocation(o, at);
        if (++k > 4) break;
        out += L"(" + std::to_wstring(static_cast<int>(at.X / 1000.f)) + L"," +
               std::to_wstring(static_cast<int>(at.Y / 1000.f)) + L")";
    }
    return out;
}

// Each class with a live one: its count and its first points; then the owners of each part.
void Census(bool host, uint64_t t) {
    std::wstring line;
    for (size_t i = 0; i < ListCount(); ++i)
        if (const size_t n = LiveCount(List()[i])) line += std::wstring(List()[i]) + L"=" + std::to_wstring(n) + Points(List()[i]) + L" ";
    UE_LOGI("[ANOM] %s t=%llu: %ls", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), line.c_str());
    for (const wchar_t* part : kParts) {
        std::map<std::wstring, std::wstring> owners;
        for (void* c : R::FindObjectsByClass(part)) {
            if (!c || !R::IsLive(c) || R::NameStartsWith(R::NameOf(c), L"Default__")) continue;
            void* const a = R::OuterOf(c);
            if (!a || !R::IsLive(a)) continue;
            ue_wrap::FVector at{};
            E::TryGetActorLocation(a, at);
            owners[R::ClassNameOf(a)] += L"(" + std::to_wstring(static_cast<int>(at.X / 1000.f)) + L"," +
                                         std::to_wstring(static_cast<int>(at.Y / 1000.f)) + L")";
        }
        std::wstring o;
        for (const auto& kv : owners) o += kv.first + kv.second + L" ";
        UE_LOGI("[ANOM] %s t=%llu %ls: %ls", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), part,
                o.c_str());
    }
}

void* First(const wchar_t* cls) {
    void* one[1];
    return ue_wrap::world_instances::Find(cls, one, 1) > 0 && R::IsLive(one[0]) ? one[0] : nullptr;
}

bool SetBool(void* obj, const wchar_t* name, bool v) {
    int32_t off = -1;
    uint8_t mask = 0;
    if (!obj || !R::FindBoolProperty(R::ClassOf(obj), name, off, mask)) return false;
    uint8_t* const b = static_cast<uint8_t*>(obj) + off;
    *b = static_cast<uint8_t>(v ? (*b | mask) : (*b & ~mask));
    return true;
}

bool SetFloat(void* obj, const wchar_t* name, float v) {
    const int32_t off = obj ? R::FindPropertyOffset(R::ClassOf(obj), name) : -1;
    if (off < 0) return false;
    std::memcpy(static_cast<uint8_t*>(obj) + off, &v, sizeof(v));
    return true;
}

void* SpawnStamped(const wchar_t* name, const ue_wrap::FVector& at) {
    const CR::Resolved r = CR::ResolveClass(name, CR::AnyFamily(), CR::Load::Immediate);
    if (r.state != CR::ClassState::Found || !r.cls) return nullptr;
    void* const a = E::BeginDeferredSpawn(r.cls, at, ue_wrap::FRotator{});
    if (!a) return nullptr;
    ue_wrap::spawner_stamp::Stamp(r.cls, a);
    return E::FinishDeferredSpawn(a, at, ue_wrap::FRotator{}) ? a : nullptr;
}

// VOTVCOOP_ENTITY_PROBE=wire: wires and their circuit. HOST 40 s: a battery, a button and two bulbs 2 m before it, and
// every client moved beside them. HOST 55 s: a wire from the battery to the second bulb, drawn as the wire tool draws.
// Slot 1, 65 s: a wire from the button to the first bulb; 75 s and 80 s: a press of the button; 90 s: a cut of the
// host's wire. Every peer, each 2 s from 50 s (`[WIRE]`): the wires near the layout, each bulb lit or not, and the
// lane's counters.
bool WireMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "wire";
    return v;
}

void* WireNearest(const wchar_t* cls, const ue_wrap::FVector& at, int skip) {
    std::vector<std::pair<float, void*>> v;
    for (void* o : R::FindObjectsByClass(cls)) {
        ue_wrap::FVector q{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
        const float d = (q.X - at.X) * (q.X - at.X) + (q.Y - at.Y) * (q.Y - at.Y) + (q.Z - at.Z) * (q.Z - at.Z);
        if (d < 1500.f * 1500.f) v.push_back({d, o});
    }
    std::sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    return skip < static_cast<int>(v.size()) ? v[skip].second : nullptr;
}

void* WireDraw(void* a, void* b) {
    void* const me = coop::players::Registry::Get().Local();
    void* const cls = R::FindClass(L"wire_C");
    ue_wrap::FVector la{}, lb{};
    if (!me || !cls || !a || !b || !E::TryGetActorLocation(a, la) || !E::TryGetActorLocation(b, lb)) return nullptr;
    void* const w = E::SpawnActor(cls, la);
    if (!w) return nullptr;
    ue_wrap::ParamFrame fa(R::FindDispatchFunctionCached(R::ClassOf(w), L"attach_a"));
    if (fa.valid() && ue_wrap::hit_result::Write(fa, L"hit", a, E::RootComponentOf(a), la) && fa.Set<void*>(L"player", me))
        ue_wrap::Call(w, fa);
    if (!R::IsLive(w)) return nullptr;
    ue_wrap::ParamFrame fb(R::FindDispatchFunctionCached(R::ClassOf(w), L"attach_b"));
    if (fb.valid() && ue_wrap::hit_result::Write(fb, L"hit", b, E::RootComponentOf(b), lb) && fb.Set<void*>(L"player", me))
        ue_wrap::Call(w, fb);
    return R::IsLive(w) ? w : nullptr;
}

bool WireLit(void* bulb) {
    const int32_t off = bulb ? R::FindPropertyOffset(R::ClassOf(bulb), L"pointlight") : -1;
    void* const c = off >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(bulb) + off) : nullptr;
    if (!c || !R::IsLive(c)) return false;
    ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(c), L"IsVisible"));
    return f.valid() && ue_wrap::Call(c, f) && f.Get<bool>(L"ReturnValue");
}

}  // namespace coop::dev::entity_probe::detail
