// src/coop/dev/entity_probe_11.cpp -- part 11 of 19 of entity_probe (see coop/dev/entity_probe.h); its arms are told where
// each is defined. TEST-ONLY.

#include "entity_probe_detail.h"   // co-located private header

namespace coop::dev::entity_probe::detail {

void SwitchStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const int slot = coop::players::Registry::Get().LocalPeerId();
    static ue_wrap::FVector s_base{};
    static bool s_haveBase = false;
    static int s_step = 0;
    const wchar_t* const names[5] = {L"prop_lightIntWall1_C", L"prop_lightIntWall2_C", L"prop_spotlightHead_tripod_C",
                                     L"prop_cockroachNest_C", L"prop_bombbox_C"};
    auto spot = [&](int k) {
        return k == 4 ? ue_wrap::FVector{s_base.X + 1200.f, s_base.Y, s_base.Z + 30.f}
                      : ue_wrap::FVector{s_base.X, s_base.Y - 300.f + 200.f * static_cast<float>(k), s_base.Z + 30.f};
    };
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 300.f, at.Y, at.Z};
        s_haveBase = true;
        int ok = 0;
        for (int k = 0; k < 5; ++k) ok = ok * 10 + ((k == 4 ? SpawnStamped(names[k], spot(k)) : GlueFrozen(names[k], spot(k))) ? 1 : 0);
        UE_LOGI("[SWITCH] host: the five laid (ok=%05d)", ok);
        for (int k = 1; k <= 2; ++k)
            coop::teleport_client::OrderToPose(session, k, ue_wrap::FVector{at.X + 150.f, at.Y + 100.f * k, at.Z + 20.f},
                                               ue_wrap::FRotator{});
    }
    if (!host && !s_haveBase) {
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 300.f, at.Y, at.Z};
                s_haveBase = WireNearest(names[0], spot(0)) != nullptr;
            }
        }
    }
    if (!s_haveBase) return;
    void* part[5];
    for (int k = 0; k < 5; ++k) part[k] = WireNearest(names[k], spot(k));
    auto use = [&](void* o) {
        ue_wrap::ParamFrame f(o ? R::FindDispatchFunctionCached(R::ClassOf(o), L"actionOptionIndex") : nullptr);
        if (!f.valid()) return false;
        f.Set<void*>(L"player", me);
        f.Set<uint8_t>(L"action", 4);
        return ue_wrap::Call(o, f);
    };
    if (!host && slot == 1) {
        if (s_step <= 2 && t >= 50000u + 3000u * static_cast<uint64_t>(s_step)) {
            UE_LOGI("[SWITCH] slot 1: its use of %ls (ran=%d)", names[s_step], use(part[s_step]) ? 1 : 0);
            ++s_step;
        }
        if (s_step == 3 && t >= 62000u) { s_step = 4; UE_LOGI("[SWITCH] slot 1: its use of the nest (ran=%d)", use(part[3]) ? 1 : 0); }
        if (s_step == 4 && t >= 78000u) { s_step = 5; UE_LOGI("[SWITCH] slot 1: its open of the bomb box (ran=%d)", use(part[4]) ? 1 : 0); }
    }
    if (host && s_step == 1 && t >= 64000u && part[4]) {   // slot 1 beside the bomb box, within its reach
        s_step = 2;
        ue_wrap::FVector b{};
        E::TryGetActorLocation(part[4], b);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{b.X - 200.f, b.Y, b.Z + 60.f}, ue_wrap::FRotator{});
        UE_LOGI("[SWITCH] host: slot 1 sent beside the bomb box");
    }
    static std::vector<void*> s_seen;
    for (void* o : R::FindObjectsByClass(L"explosion_C")) {
        ue_wrap::FVector q{};
        const ue_wrap::FVector b = spot(4);
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
        if ((q.X - b.X) * (q.X - b.X) + (q.Y - b.Y) * (q.Y - b.Y) > 800.f * 800.f) continue;
        if (std::find(s_seen.begin(), s_seen.end(), o) == s_seen.end()) s_seen.push_back(o);
    }
    static uint64_t s_next = 0;
    if ((host && t < 46000u) || t > 200000u || t < s_next) return;
    s_next = t + 2000u;
    auto flag = [](void* o, const wchar_t* n) {
        const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), n) : -1;
        return off >= 0 ? (*(static_cast<char*>(o) + off) ? 1 : 0) : -1;
    };
    int roaches = -1;   // the roach master's own count: its roaches are its components, not actors
    for (void* m : R::FindObjectsByClass(L"cockroachMaster_C")) {
        const int32_t ro = m && R::IsLive(m) && !R::NameStartsWith(R::NameOf(m), L"Default__") ? R::FindPropertyOffset(R::ClassOf(m), L"roaches") : -1;
        if (ro >= 0) roaches = *reinterpret_cast<int32_t*>(static_cast<char*>(m) + ro + sizeof(void*));
    }
    UE_LOGI("[SWITCH] %s t=%llu: lights %d %d %d; the roach master's roaches %d; explosions by the box %zu, the box stands %d",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), flag(part[0], L"active"),
            flag(part[1], L"active"), flag(part[2], L"active"), roaches, s_seen.size(), part[4] ? 1 : 0);
    if (host && t >= 95000u) ArmDone();
}

// VOTVCOOP_ENTITY_PROBE=tools: four held tools whose effect may reach the world, and the pizza. HOST 60 s: a raw
// steak, a carrot, a can and a pizza on the floor 3 m before it, 60 cm apart across its view, and slot 1 sent 1.5 m
// before them. Slot 1, its own items into its hand and its view onto each target, as the game's own uses run: 70 s the
// knife's left use on the steak, 76 s on the carrot (slice); 82 s the spatula's right use on the can (its flip); 88 s the
// pizza's open (action 10), 92 s and 96 s two bites (action 4, its food written to 20 first); 102 s the red string's left
// use on the floor left of the row and 106 s its release on the floor right of it. Every peer, each 3 s from 62 s
// (`[TOOLS]`): its own count of steaks, patties, carrots, cut carrots and ropes near the row, the can's place, and the
// pizza's open and health.
bool ToolsMode() {
    return ArmIs("tools");
}

int ToolsNear(const wchar_t* sub, const ue_wrap::FVector& at) {
    struct Scan { ue_wrap::FVector at; int n; } scan{at, 0};
    std::vector<void*> classes;
    ue_wrap::object_index::ForEachClass([](void* ctx, void* cls, void*) { static_cast<std::vector<void*>*>(ctx)->push_back(cls); },
                                        &classes);
    for (void* cls : classes) {
        if (R::ToString(R::NameOf(cls)).find(sub) == std::wstring::npos) continue;
        ue_wrap::object_index::ForEachInstance(cls, [](void* ctx, void* o, int32_t) {
            auto* s = static_cast<Scan*>(ctx);
            ue_wrap::FVector q{};
            if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) return;
            if ((q.X - s->at.X) * (q.X - s->at.X) + (q.Y - s->at.Y) * (q.Y - s->at.Y) < 600.f * 600.f) ++s->n;
        }, &scan);
    }
    return scan.n;
}

void ToolsStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_haveBase = false;
    static int s_step = 0;
    auto spot = [&](int k) { return ue_wrap::FVector{s_base.X, s_base.Y + 60.f * static_cast<float>(k - 1), s_base.Z + 30.f}; };
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 300.f, at.Y, at.Z};
        s_haveBase = true;
        const wchar_t* const cls[4] = {L"prop_cookingFood_rawSteak_C", L"prop_carrot_C", L"prop_cannedFood_C", L"prop_pizza_C"};
        int ok = 0;
        for (int k = 0; k < 4; ++k) ok = ok * 10 + (SpawnStamped(cls[k], spot(k)) ? 1 : 0);
        UE_LOGI("[TOOLS] host: laid steak, carrot, can and pizza (ok=%04d)", ok);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 150.f, s_base.Y + 30.f, at.Z + 20.f},
                                           ue_wrap::FRotator{});
    }
    if (!host && !s_haveBase) {
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 300.f, at.Y, at.Z};
                s_haveBase = WireNearest(L"prop_pizza_C", spot(3)) != nullptr;
            }
        }
    }
    if (!s_haveBase) return;
    void* const steak = WireNearest(L"prop_cookingFood_rawSteak_C", spot(0));
    void* const carrot = WireNearest(L"prop_carrot_C", spot(1));
    void* const can = WireNearest(L"prop_cannedFood_C", spot(2));
    void* const pizza = WireNearest(L"prop_pizza_C", spot(3));
    auto aim = [&](const ue_wrap::FVector& at) {
        ue_wrap::FVector eye{};
        if (E::ReadMainPlayerCameraLocation(me, eye)) E::SetControlRotation(E::GetController(me), coop::director::LookAt(eye, at));
    };
    auto aimAt = [&](void* o) {
        ue_wrap::FVector at{};
        if (o && E::TryGetActorLocation(o, at)) aim(at);
    };
    // The player's look trace as it lands on `o`: the knife and the spatula read their target from `hitresult`, which a
    // view turned this tick has not traced yet.
    auto target = [&](void* o) {
        ue_wrap::FVector at{};
        // The prop's simulating mesh, as the trace would hit it (the spatula's flip sets that component's velocity).
        const int32_t mo = o ? R::FindPropertyOffset(R::ClassOf(o), L"StaticMesh") : -1;
        void* const mesh = mo >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(o) + mo) : nullptr;
        void* const comp = mesh ? mesh : (o ? ue_wrap::engine::RootComponentOf(o) : nullptr);
        return comp && E::TryGetActorLocation(o, at) && ue_wrap::hit_result::WriteField(me, L"hitresult", o, comp, at);
    };
    auto handCall = [&](const wchar_t* fn) {
        void* const item = coop::hand_item::LocalHandActor();
        ue_wrap::ParamFrame f(item ? R::FindDispatchFunctionCached(R::ClassOf(item), fn) : nullptr);
        if (!f.valid()) return false;
        f.Set<void*>(L"player", me);
        return ue_wrap::Call(item, f);
    };
    auto action = [&](void* o, uint8_t a) {
        ue_wrap::ParamFrame f(o ? R::FindDispatchFunctionCached(R::ClassOf(o), L"actionOptionIndex") : nullptr);
        if (!f.valid()) return false;
        f.Set<void*>(L"player", me);
        f.Set<uint8_t>(L"action", a);
        return ue_wrap::Call(o, f);
    };
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static const uint64_t kAt[] = {66000u, 70000u, 74000u, 76000u, 78000u, 82000u, 88000u, 92000u, 96000u, 99000u,
                                       102000u, 104000u, 106000u};
        static const int kKind[] = {0, 1, 2, 3, 4, 5, 6, 7, 7, 8, 9, 10, 11};
        static size_t s_next = 0;
        const ue_wrap::FVector left{s_base.X, s_base.Y - 150.f, s_base.Z - 80.f};
        const ue_wrap::FVector right{s_base.X, s_base.Y + 210.f, s_base.Z - 80.f};
        while (s_next < std::size(kAt) && t >= kAt[s_next]) {
            const int k = kKind[s_next++];
            bool ok = false;
            const char* what = "";
            switch (k) {
            case 0: what = "the knife into the hand"; ok = coop::dev::drill_hand::TakeIntoHandNow(L"ut_knife", L"prop_kitchenKnife_C"); aimAt(steak); break;
            case 1: what = "the knife's use on the steak"; aimAt(steak); ok = target(steak) && handCall(L"playerHandUse_LMB"); break;
            case 2: what = "the view onto the carrot"; aimAt(carrot); ok = carrot != nullptr; break;
            case 3: what = "the knife's use on the carrot"; aimAt(carrot); ok = target(carrot) && handCall(L"playerHandUse_LMB"); break;
            case 4: what = "the spatula into the hand"; ok = coop::dev::drill_hand::TakeIntoHandNow(L"ut_spatula", L"prop_spatula_C"); aimAt(can); break;
            case 5: what = "the spatula's flip of the can"; aimAt(can); ok = target(can) && handCall(L"playerHandUse_RMB"); break;
            case 6: what = "the pizza's open"; aimAt(pizza); ok = action(pizza, 10); break;
            case 7: what = "a bite of the pizza"; ue_wrap::vitals::Write(ue_wrap::vitals::Field::Food, 20.f); aimAt(pizza); ok = action(pizza, 4); break;
            case 8: what = "the red string into the hand"; ok = coop::dev::drill_hand::TakeIntoHandNow(L"rope", L"prop_rope_C"); aim(left); break;
            case 9: what = "the string's use on the floor"; aim(left); ok = handCall(L"playerHandUse_LMB"); break;
            case 10: what = "the view along the row"; aim(right); ok = true; break;
            default: what = "the string's release on the floor"; aim(right); ok = handCall(L"playerHandRelease_LMB"); break;
            }
            UE_LOGI("[TOOLS] slot 1: %hs (ok=%d)", what, ok ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 150000u || t < s_report) return;
    s_report = t + 3000u;
    ue_wrap::FVector cp{};
    const bool canRead = can && E::TryGetActorLocation(can, cp);
    const int32_t ho = pizza ? R::FindPropertyOffset(R::ClassOf(pizza), L"health") : -1;
    const ue_wrap::FVector mid = spot(1);
    UE_LOGI("[TOOLS] %s t=%llu: steaks %d patties %d carrots %d ropes %d | can %d at (%.0f,%.0f,%.0f) | pizza open=%d health=%d",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), ToolsNear(L"rawSteak", mid),
            ToolsNear(L"rawPatty", mid), ToolsNear(L"arrot", mid), ToolsNear(L"rope_C", mid), canRead ? 1 : 0, cp.X, cp.Y,
            cp.Z, [&] { int32_t off = -1; uint8_t mask = 0;
                        return pizza && R::FindBoolProperty(R::ClassOf(pizza), L"open", off, mask) && off >= 0
                                   ? ((static_cast<uint8_t*>(pizza)[off] & mask) ? 1 : 0) : -1; }(),
            ho >= 0 ? *reinterpret_cast<int32_t*>(static_cast<uint8_t*>(pizza) + ho) : -1);
    if (host && t >= 140000u) ArmDone();
}

// VOTVCOOP_ENTITY_PROBE=fish: a client's fishing rod. HOST 60 s: a fish bait 3 m before it and slot 1 sent 1.5 m before
// that; 84 s: slot 1 sent to the edge of the nearest water. Slot 1: 66 s its rod into the hand; 70 s the rod's right use on the
// bait (the load, asked of the host); its left use (the cast) once it was moved 10 m, 4 s and 6 s on the line 25 shorter;
// the right use (the reel-in) 3 s after a catch shows on its line or 30 s after the cast; 3 s on, the right use again (the
// bait given back, while it has one). Every peer, each 3 s from 62 s
// (`[FISH]`): slot 1's rod as it shows it (its own, or its mirror of that hand), its bait, its line, the line's length and
// float, the catch on it, and the bait props near slot 1.
bool FishMode() {
    return ArmIs("fish");
}

void* FishObj(void* o, const wchar_t* f) {
    const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), f) : -1;
    void* const v = off >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(o) + off) : nullptr;
    return v && R::IsLive(v) ? v : nullptr;
}

float FishFl(void* o, const wchar_t* f) {
    const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), f) : -1;
    return off >= 0 ? *reinterpret_cast<float*>(static_cast<char*>(o) + off) : -1.f;
}

void FishStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const bool one = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    static ue_wrap::FVector s_bait{};
    static int s_step = 0;
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        // In December the world starts in winter, its water frozen, and the game reckons the season at the start alone: with
        // VOTVCOOP_HOLIDAYS=none the host reckons it once more here, so the water thaws.
        void* gm[1]{};
        if (ue_wrap::world_instances::Find(L"mainGamemode_C", gm, 1) > 0) {
            ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(gm[0]), L"Update Season"));
            UE_LOGI("[FISH] host: the season reckoned again (ran=%d)", f.valid() && ue_wrap::Call(gm[0], f) ? 1 : 0);
        }
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_bait = {at.X + 300.f, at.Y, at.Z + 30.f};
        UE_LOGI("[FISH] host: laid a fish bait (ok=%d)", SpawnStamped(L"prop_fishbait_shroom_1_C", s_bait) ? 1 : 0);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 150.f, at.Y, at.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (host && s_step == 1 && t >= 84000u) {
        // The water: the nearest volume, not frozen, at least 50 m across, by its actor's bounds (as the bucket drill finds
        // it); slot 1 stood 2 m off its west edge, facing east across it.
        s_step = 2;
        static void* vols[64];
        const int n = ue_wrap::world_instances::Find(L"waterVolume_C", vols, 64);
        ue_wrap::FVector at{}, best{}, bestExt{};
        E::TryGetActorLocation(me, at);
        float bestD = 1e18f;
        for (int i = 0; i < n; ++i) {
            ue_wrap::FVector o{}, x{};
            int32_t fo = -1;
            uint8_t fm = 0;
            const bool frozen = R::FindBoolProperty(R::ClassOf(vols[i]), L"frozen", fo, fm) && fo >= 0 &&
                                (static_cast<uint8_t*>(vols[i])[fo] & fm) != 0;
            if (!E::GetActorBounds(vols[i], false, o, x)) continue;
            UE_LOGI("[FISH] host: water %d %ls at (%.0f,%.0f,%.0f) half (%.0f,%.0f,%.0f)%s", i, R::ToString(R::NameOf(vols[i])).c_str(),
                    o.X, o.Y, o.Z, x.X, x.Y, x.Z, frozen ? " frozen" : "");
            if (frozen || x.X < 2500.f || x.Y < 2500.f) continue;
            const float d = (o.X - at.X) * (o.X - at.X) + (o.Y - at.Y) * (o.Y - at.Y);
            if (d < bestD) {
                bestD = d;
                best = o;
                bestExt = x;
            }
        }
        const ue_wrap::FVector stand{best.X - bestExt.X - 200.f, best.Y, best.Z + bestExt.Z + 150.f};
        UE_LOGI("[FISH] host: %d water volumes; slot 1 sent to (%.0f,%.0f,%.0f), the west edge of the water at (%.0f,%.0f,%.0f)", n,
                stand.X, stand.Y, stand.Z, best.X, best.Y, best.Z);
        if (bestD < 1e18f) coop::teleport_client::OrderToPose(session, 1, stand, ue_wrap::FRotator{});
    }
    void* const rod = one ? coop::hand_item::LocalHandActor() : coop::hand_item::MirrorActorForSlot(1);
    auto handCall = [&](const wchar_t* fn) {
        ue_wrap::ParamFrame f(rod ? R::FindDispatchFunctionCached(R::ClassOf(rod), fn) : nullptr);
        if (!f.valid()) return false;
        f.Set<void*>(L"player", me);
        return ue_wrap::Call(rod, f);
    };
    if (one) {
        static uint64_t kAt[] = {66000u, 70000u, ~0ull, ~0ull, ~0ull, ~0ull, ~0ull};
        static size_t s_next = 0;
        static ue_wrap::FVector s_from{};
        ue_wrap::FVector now{};
        E::TryGetActorLocation(me, now);
        if (s_next == 2 && kAt[2] == ~0ull) {
            if (s_from.X == 0.f && s_from.Y == 0.f) s_from = now;
            const float dx = now.X - s_from.X, dy = now.Y - s_from.Y;
            if (dx * dx + dy * dy > 1000.f * 1000.f) {
                kAt[2] = t + 2000u;
                kAt[3] = t + 6000u;
                kAt[4] = t + 8000u;
                kAt[5] = t + 32000u;   // the reel-in: 30 s after the cast at the latest, before the water drowns slot 1
            }
        }
        // A catch on this player's own line brings the reel-in to 3 s on; the give-back follows the reel-in by 3 s.
        if (s_next == 5 && kAt[5] != ~0ull) {
            void* const own = coop::hand_item::LocalHandActor();
            void* const ownLine = own ? FishObj(own, L"string") : nullptr;
            if (ownLine && FishObj(ownLine, L"catched") && t + 3000u < kAt[5]) kAt[5] = t + 3000u;
        }
        if (s_next == 6 && kAt[6] == ~0ull) kAt[6] = t + 3000u;
        if (s_bait.X == 0.f && s_bait.Y == 0.f)
            if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
                ue_wrap::FVector at{};
                if (E::TryGetActorLocation(hp->GetActor(), at)) s_bait = {at.X + 300.f, at.Y, at.Z + 30.f};
            }
        void* const bait = WireNearest(L"prop_fishbait_shroom_1_C", s_bait);
        while (s_next < std::size(kAt) && t >= kAt[s_next]) {
            const size_t k = s_next++;
            bool ok = false;
            const char* what = "";
            ue_wrap::FVector eye{}, ba{};
            if (k == 0) {
                what = "the rod into the hand";
                ok = coop::dev::drill_hand::TakeIntoHandNow(L"fishingRod", L"prop_fishingRod_C");
            } else if (k == 1) {
                what = "the rod's right use on the bait (its load)";
                if (bait && E::TryGetActorLocation(bait, ba) && E::ReadMainPlayerCameraLocation(me, eye))
                    E::SetControlRotation(E::GetController(me), coop::director::LookAt(eye, ba));
                void* const mesh = FishObj(bait, L"StaticMesh");
                ok = bait && mesh && ue_wrap::hit_result::WriteField(me, L"hitresult", bait, mesh, ba) && handCall(L"playerHandUse_RMB");
            } else if (k == 2) {
                what = "the rod's left use (the cast)";
                E::SetControlRotation(E::GetController(me), ue_wrap::FRotator{20.f, 0.f, 0.f});
                ok = handCall(L"playerHandUse_LMB");
            } else if (k == 3 || k == 4) {
                what = "the line 25 shorter";
                ok = handCall(L"Down");
            } else {
                what = k == 5 ? "the rod's right use (the reel-in)" : "the rod's right use (the bait given back)";
                ok = handCall(L"playerHandUse_RMB");
            }
            UE_LOGI("[FISH] slot 1: %s (ok=%d)", what, ok ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 150000u || t < s_report) return;
    s_report = t + 3000u;
    const bool isRod = rod && R::IsLive(rod) && R::NameEquals(R::NameOf(R::ClassOf(rod)), L"prop_fishingRod_C");
    void* const line = isRod ? FishObj(rod, L"string") : nullptr;
    void* const buoy = line ? FishObj(line, L"buoycomp") : nullptr;
    void* const fish = line ? FishObj(line, L"catched") : nullptr;
    ue_wrap::FVector bp{}, holder{};
    if (buoy) E::TryGetComponentLocation(buoy, bp);
    coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(1);
    void* const holderBody = one ? me : (hp && hp->valid() ? hp->GetActor() : nullptr);
    E::TryGetActorLocation(holderBody, holder);
    std::wstring row;
    if (isRod) {
        const int32_t bo = R::FindPropertyOffset(R::ClassOf(rod), L"bait");
        if (bo >= 0) row = R::ToString(*reinterpret_cast<R::FName*>(static_cast<char*>(rod) + bo));
    }
    const coop::element::ElementId fe = fish ? coop::element::Registry::Get().EidForActor(fish) : coop::element::kInvalidId;
    const std::wstring fishCls = fish ? R::ToString(R::NameOf(R::ClassOf(fish))) : std::wstring(L"-");
    ue_wrap::FVector rodAt{}, endAt{}, lineAt{}, hookAt{};
    if (isRod) E::TryGetActorLocation(rod, rodAt);
    if (void* const end = isRod ? FishObj(rod, L"end") : nullptr) E::TryGetComponentLocation(end, endAt);
    if (line) E::TryGetActorLocation(line, lineAt);
    if (void* const hook = line ? FishObj(line, L"hookcomp") : nullptr) E::TryGetComponentLocation(hook, hookAt);
    UE_LOGI("[FISH] %s places: holder (%.0f,%.0f,%.0f) rod (%.0f,%.0f,%.0f) tip (%.0f,%.0f,%.0f) line (%.0f,%.0f,%.0f) hook (%.0f,%.0f,%.0f)",
            host ? "host" : one ? "slot 1" : "client", holder.X, holder.Y, holder.Z, rodAt.X, rodAt.Y, rodAt.Z, endAt.X, endAt.Y,
            endAt.Z, lineAt.X, lineAt.Y, lineAt.Z, hookAt.X, hookAt.Y, hookAt.Z);
    UE_LOGI("[FISH] %s t=%llu: rod %d bait '%ls' luck %.2f | line %d length %.0f float (%.0f,%.0f,%.0f) | catch %ls eid %u | "
            "baits near slot 1: %d",
            host ? "host" : one ? "slot 1" : "client", static_cast<unsigned long long>(t / 1000u), isRod ? 1 : 0, row.c_str(),
            static_cast<double>(FishFl(rod, L"luck")), line ? 1 : 0, static_cast<double>(FishFl(rod, L"length")), bp.X, bp.Y,
            bp.Z, fishCls.c_str(), fe == coop::element::kInvalidId ? 0u : static_cast<unsigned>(fe), ToolsNear(L"fishbait", holder));
    if (host && t >= 140000u) ArmDone();
}

// VOTVCOOP_ENTITY_PROBE=poo: a poo's splats. HOST 60 s: a poo dropped from 1.5 m 3 m before it (its impact's splat) and
// a second laid on the floor 1 m to its side, slot 1 sent 1.2 m before the second. Slot 1, 72 s: its own step on the
// second (the poo's steppedOn, its player and a hit on the poo). Every peer, each 3 s from 62 s (`[POO]`): the poo splats
// near the two poos.
bool PooMode() {
    return ArmIs("poo");
}

void PooStep(coop::net::Session& session, bool host, uint64_t t) {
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
        const bool a = SpawnStamped(L"prop_poo_C", ue_wrap::FVector{s_base.X, s_base.Y, s_base.Z + 150.f}) != nullptr;
        const bool b = SpawnStamped(L"prop_poo_C", ue_wrap::FVector{s_base.X, s_base.Y + 100.f, s_base.Z - 60.f}) != nullptr;
        UE_LOGI("[POO] host: dropped a poo and laid another (ok=%d%d)", a ? 1 : 0, b ? 1 : 0);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_base.X - 120.f, s_base.Y + 100.f, at.Z + 20.f},
                                           ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 300.f, at.Y, at.Z};
                s_have = WireNearest(L"prop_poo_C", ue_wrap::FVector{s_base.X, s_base.Y + 100.f, s_base.Z - 60.f}) != nullptr;
            }
        }
    if (!s_have) return;
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1 && s_step == 0 && t >= 72000u) {
        s_step = 1;
        const ue_wrap::FVector laid{s_base.X, s_base.Y + 100.f, s_base.Z - 60.f};
        void* const poo = WireNearest(L"prop_poo_C", laid);
        ue_wrap::FVector pa{};
        const int32_t mo = poo ? R::FindPropertyOffset(R::ClassOf(poo), L"StaticMesh") : -1;
        void* const mesh = mo >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(poo) + mo) : nullptr;
        ue_wrap::ParamFrame f(poo ? R::FindDispatchFunctionCached(R::ClassOf(poo), L"steppedOn") : nullptr);
        const bool ok = poo && mesh && E::TryGetActorLocation(poo, pa) && f.valid() && f.Set<void*>(L"player", me) &&
                        ue_wrap::hit_result::Write(f, L"hit", poo, mesh, pa) && ue_wrap::Call(poo, f);
        UE_LOGI("[POO] slot 1: its step on the laid poo at (%.0f,%.0f,%.0f) (ok=%d)", pa.X, pa.Y, pa.Z, ok ? 1 : 0);
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 110000u || t < s_report) return;
    s_report = t + 3000u;
    const ue_wrap::FVector mid{s_base.X, s_base.Y + 50.f, s_base.Z};
    UE_LOGI("[POO] %s t=%llu: poo splats near the poos %d, poos %d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), ToolsNear(L"grime_poo", mid), ToolsNear(L"prop_poo", mid));
    if (host && t >= 100000u) ArmDone();
}

// VOTVCOOP_ENTITY_PROBE=usedon: a client's held item used on a world prop that turns it into another. HOST 60 s: a baking tray,
// a bread mold and a meatball 3 m before it, 80 cm apart across its view, and slot 1 sent 1.5 m before them. Slot 1, its item
// into its hand and its use on each target through the target's own playerUsedOn: 66 s and 68 s cookie dough on the tray,
// 74 s and 76 s a dough ball on the mold, 82 s and 84 s fries on the meatball. HOST 60 s also: a water bucket (filled to 40
// at 62 s) and a scuba mask, whose tank it takes off at 62 s. Slot 1: 90 s and 92 s flour on the bucket (its look-at set to
// it), 98 s and 100 s a scuba tank on the mask (its look trace on it). Every peer, each 3 s from 62 s (`[USEDON]`): at each
// place, the target and what it turns into; the bucket's water, the dough balls by it, the mask's fuel and the tanks by it.
// HOST 60 s also a torch holder and a camcorder tripod; slot 1: 106 s and 108 s a torch in the holder, 114 s and 116 s a
// camcorder on the tripod, 122 s the tripod turned (angles 20, 0, 30, its setAngle). Each peer reports the torches and
// camcorders by them and the tripod's angles.
bool UsedOnMode() {
    return ArmIs("usedon");
}

void UsedOnStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    auto spot = [&](int k) { return ue_wrap::FVector{s_base.X, s_base.Y + 80.f * static_cast<float>(k - 1), s_base.Z + 30.f}; };
    const wchar_t* const kTarget[3] = {L"prop_bakingtray_C", L"prop_breadmold_C", L"prop_meatball_C"};
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        s_base = {at.X + 300.f, at.Y, at.Z};
        s_have = true;
        int ok = 0;
        for (int k = 0; k < 3; ++k) ok = ok * 10 + (SpawnStamped(kTarget[k], spot(k)) ? 1 : 0);
        ok = ok * 10 + (SpawnStamped(L"prop_bucket_C", spot(3)) ? 1 : 0);
        ok = ok * 10 + (SpawnStamped(L"prop_equipment_scuba_C", spot(4)) ? 1 : 0);
        ok = ok * 10 + (SpawnStamped(L"prop_torchHolder_C", spot(5)) ? 1 : 0);
        ok = ok * 10 + (SpawnStamped(L"prop_vidcamTripod_C", spot(-1)) ? 1 : 0);
        UE_LOGI("[USEDON] host: laid the tray, the mold, the meatball, the bucket, the mask, the holder and the tripod (ok=%07d)", ok);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 150.f, at.Y, at.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid()) {
            ue_wrap::FVector at{};
            if (E::TryGetActorLocation(hp->GetActor(), at)) {
                s_base = {at.X + 300.f, at.Y, at.Z};
                s_have = WireNearest(kTarget[2], spot(2)) != nullptr;
            }
        }
    if (!s_have) return;
    auto fuelOf = [](void* o) {
        const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), L"fuel") : -1;
        return off >= 0 ? *reinterpret_cast<float*>(static_cast<char*>(o) + off) : -9.f;
    };
    if (host && s_step == 1 && t >= 62000u) {
        s_step = 2;
        void* const bucket = WireNearest(L"prop_bucket_C", spot(3));
        ue_wrap::bucket::Plain bp;
        const bool filled = bucket && ue_wrap::bucket::ReadPlain(bucket, bp) &&
                            ue_wrap::bucket::WritePlain(bucket, 40.f, bp.soap, bp.alcoholP, bp.alcohol, bp.alcReady);
        if (filled) coop::bucket_sync::MarkDirty(bucket);
        void* const mask = WireNearest(L"prop_equipment_scuba_C", spot(4));
        ue_wrap::ParamFrame f(mask ? R::FindDispatchFunctionCached(R::ClassOf(mask), L"actionOptionIndex") : nullptr);
        const bool off = f.valid() && f.Set<void*>(L"player", me) && f.Set<uint8_t>(L"action", 4) && ue_wrap::Call(mask, f);
        UE_LOGI("[USEDON] host: the bucket filled to 40 (ok=%d), the mask's tank taken off (ok=%d, fuel now %.1f)", filled ? 1 : 0,
                off ? 1 : 0, static_cast<double>(fuelOf(mask)));
    }
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static const uint64_t kAt[] = {66000u, 68000u, 74000u, 76000u, 82000u, 84000u, 90000u, 92000u, 98000u, 100000u,
                                       106000u, 108000u, 114000u, 116000u, 122000u};
        static size_t s_next = 0;
        while (s_next < std::size(kAt) && t >= kAt[s_next]) {
            const size_t k = s_next++;
            if (k >= 10) {
                bool ok = false;
                if (k == 14) {   // the tripod turned as its ActionName turns it: the angles, then its own setAngle
                    void* const tri = WireNearest(L"prop_vidcamTripod_C", spot(-1));
                    const int32_t xo = tri ? R::FindPropertyOffset(R::ClassOf(tri), L"angle_x") : -1;
                    const int32_t zo = tri ? R::FindPropertyOffset(R::ClassOf(tri), L"angle_z") : -1;
                    if (xo >= 0 && zo >= 0) {
                        *reinterpret_cast<int32_t*>(static_cast<char*>(tri) + xo) = 20;
                        *reinterpret_cast<int32_t*>(static_cast<char*>(tri) + zo) = 30;
                        ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(tri), L"setAngle"));
                        ok = f.valid() && ue_wrap::Call(tri, f);
                    }
                    UE_LOGI("[USEDON] slot 1: the tripod turned to 20, 0, 30 (ok=%d)", ok ? 1 : 0);
                    continue;
                }
                const bool torch = k < 12;
                if (k % 2 == 0) {
                    ok = torch ? coop::dev::drill_hand::TakeIntoHandNow(L"torch", L"prop_torch_C")
                               : coop::dev::drill_hand::TakeIntoHandNow(L"vidcam", L"prop_vidcam_C");
                    UE_LOGI("[USEDON] slot 1: %s into the hand (ok=%d)", torch ? "a torch" : "a camcorder", ok ? 1 : 0);
                    continue;
                }
                void* const o = torch ? WireNearest(L"prop_torchHolder_C", spot(5)) : WireNearest(L"prop_vidcamTripod_C", spot(-1));
                std::wstring name;
                void* held = nullptr;
                ue_wrap::FVector at{};
                if (o && E::TryGetActorLocation(o, at) && ue_wrap::miner::ReadHold(me, name, held) && held)
                    ok = ue_wrap::prop_use::CallPlayerUsedOn(o, me, nullptr, at, nullptr, held,
                                                             ue_wrap::fname_utils::StringToFName(name));
                UE_LOGI("[USEDON] slot 1: %s used on the %s (ok=%d)", torch ? "the torch" : "the camcorder",
                        torch ? "holder" : "tripod", ok ? 1 : 0);
                continue;
            }
            if (k >= 6) {
                const bool flour = k < 8;
                bool ok = false;
                if (k % 2 == 0) {
                    ok = flour ? coop::dev::drill_hand::TakeIntoHandNow(L"flour", L"prop_flour_C")
                               : coop::dev::drill_hand::TakeIntoHandNow(L"scuba_t", L"prop_scubaTank_C");
                    UE_LOGI("[USEDON] slot 1: %s into the hand (ok=%d)", flour ? "flour" : "a scuba tank", ok ? 1 : 0);
                    continue;
                }
                void* const o = flour ? WireNearest(L"prop_bucket_C", spot(3)) : WireNearest(L"prop_equipment_scuba_C", spot(4));
                void* const item = coop::hand_item::LocalHandActor();
                ue_wrap::FVector at{};
                if (o && item && E::TryGetActorLocation(o, at)) {
                    if (flour) {
                        const int32_t la = R::FindPropertyOffset(R::ClassOf(me), L"lookAtActor");
                        if (la >= 0) *reinterpret_cast<void**>(static_cast<char*>(me) + la) = o;
                    } else {
                        const int32_t mo = R::FindPropertyOffset(R::ClassOf(o), L"StaticMesh");
                        void* const mesh = mo >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(o) + mo) : nullptr;
                        ue_wrap::hit_result::WriteField(me, L"hitresult", o, mesh, at);
                    }
                    ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(item), L"playerHandUse_LMB"));
                    ok = f.valid() && f.Set<void*>(L"player", me) && ue_wrap::Call(item, f);
                }
                UE_LOGI("[USEDON] slot 1: %s used on the %s (ok=%d)", flour ? "flour" : "the tank", flour ? "bucket" : "mask",
                        ok ? 1 : 0);
                continue;
            }
            const int target = static_cast<int>(k / 2);
            bool ok = false;
            if (k % 2 == 0) {
                static const wchar_t* const kItem[3][2] = {{L"cookiedough", L"prop_cookingFood_cookiedough_C"},
                                                          {L"doughball", L"prop_doughball_C"},
                                                          {L"french_sl", L"prop_food_C"}};
                ok = coop::dev::drill_hand::TakeIntoHandNow(kItem[target][0], kItem[target][1]);
                UE_LOGI("[USEDON] slot 1: %ls into the hand (ok=%d)", kItem[target][0], ok ? 1 : 0);
                continue;
            }
            void* const o = WireNearest(kTarget[target], spot(target));
            std::wstring name;
            void* held = nullptr;
            ue_wrap::FVector at{};
            if (o && E::TryGetActorLocation(o, at) && ue_wrap::miner::ReadHold(me, name, held) && held)
                ok = ue_wrap::prop_use::CallPlayerUsedOn(o, me, nullptr, at, nullptr, held,
                                                         ue_wrap::fname_utils::StringToFName(name));
            UE_LOGI("[USEDON] slot 1: its %ls used on the %ls (ok=%d)", name.c_str(), kTarget[target], ok ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 145000u || t < s_report) return;
    s_report = t + 3000u;
    void* const bucket = WireNearest(L"prop_bucket_C", spot(3));
    ue_wrap::bucket::Plain bp;
    const float water = bucket && ue_wrap::bucket::ReadPlain(bucket, bp) ? bp.height : -1.f;
    UE_LOGI("[USEDON] %s t=%llu: trays %d cookie trays %d | molds %d filled molds %d | meatballs %d foods %d | bucket water %.1f "
            "dough balls %d | mask fuel %.1f tanks %d",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), ToolsNear(L"prop_bakingtray_C", spot(0)),
            ToolsNear(L"cookietray", spot(0)), ToolsNear(L"prop_breadmold_C", spot(1)), ToolsNear(L"cfood_breadmold", spot(1)),
            ToolsNear(L"prop_meatball_C", spot(2)), ToolsNear(L"prop_food_C", spot(2)), static_cast<double>(water),
            ToolsNear(L"doughball", spot(3)), static_cast<double>(fuelOf(WireNearest(L"prop_equipment_scuba_C", spot(4)))),
            ToolsNear(L"scubaTank", spot(4)));
    void* const tri = WireNearest(L"prop_vidcamTripod_C", spot(-1));
    auto angle = [&](const wchar_t* f) {
        const int32_t off = tri ? R::FindPropertyOffset(R::ClassOf(tri), f) : -1;
        return off >= 0 ? *reinterpret_cast<int32_t*>(static_cast<char*>(tri) + off) : -999;
    };
    UE_LOGI("[USEDON] %s t=%llu: torches by the holder %d | camcorders by the tripod %d, its angles %d %d %d",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), ToolsNear(L"prop_torch_C", spot(5)),
            ToolsNear(L"prop_vidcam_C", spot(-1)), angle(L"angle_x"), angle(L"angle_y"), angle(L"angle_z"));
    if (host && t >= 135000u) ArmDone();
}

// VOTVCOOP_ENTITY_PROBE=hostact: a client's action 4 on props that make props and keep state. HOST 60 s: a bandage bag, a
// scuba mask (a tank of 50 put in it at 63 s), a toilet roll and a brick stack 3 m before it, 80 cm apart, and slot 1 sent 1.5 m before them.
// Slot 1, the props' own actionOptionIndex(4): 70 s the bag, 74 s the mask, 78 s and 80 s the roll, 84 s and 86 s the stack.
// Every peer, each 3 s from 62 s (`[HOSTACT]`): the bags and everything bandage by the first place, the mask's fuel and the
// tanks by it, the roll's sheets and the paper sheets by it, the stack's bricks.
bool HostActMode() {
    return ArmIs("hostact");
}

}  // namespace coop::dev::entity_probe::detail
