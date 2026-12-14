// src/coop/dev/entity_probe_19.cpp -- part 19 of 19 of entity_probe (see coop/dev/entity_probe.h); its arms are told where
// each is defined. TEST-ONLY.

#include "entity_probe_detail.h"   // co-located private header


namespace coop::dev::entity_probe::detail {

// VOTVCOOP_ENTITY_PROBE=posterput: a client's poster taken down and put up (Ghezra/Multivoid issue 77). HOST 55 s: a poster
// (poster_C) 1 m before slot 1's body. Slot 1, 62 s: takes it down (its action 7), the poster into its hand; 66 s: looks at the
// floor; 68, 72 and 76 s: puts the held poster up (its own put), three clicks in one frame each time. Every peer, each 3 s from 58 s (`[POSTERPUT]`): its posters,
// and on slot 1 the prop it holds and that prop's element id.
bool PosterPutMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "posterput";
    return v;
}

// The prop this machine's own player holds (the grab, not the inventory hand), or null.
void* GrabbedProp(void* me) {
    E::MainPlayerGrabState g{};
    if (!me || !E::ReadMainPlayerGrabState(me, g)) return nullptr;
    return g.grabbingActor ? g.grabbingActor : g.holdingActor;
}

void PosterPutStep(bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    static int s_step = 0;
    if (host && s_step == 0 && t >= 55000u) {
        s_step = 1;
        coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(1);
        ue_wrap::FVector at{}, fwd{1.f, 0.f, 0.f};
        if (rp && rp->valid() && E::TryGetActorLocation(rp->GetActor(), at)) fwd = E::GetActorForwardVector(rp->GetActor());
        void* const p = SpawnStamped(L"poster_C", ue_wrap::FVector{at.X + fwd.X * 100.f, at.Y + fwd.Y * 100.f, at.Z + 40.f});
        UE_LOGI("[POSTERPUT] host: a poster before slot 1 (ok=%d)", p ? 1 : 0);
    }
    if (slot1 && s_step == 0 && t >= 62000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        void* const p = Tools2NearestOf(L"poster_C", at, 800.f);
        ue_wrap::FVector pa{};
        const bool took = p && E::TryGetActorLocation(p, pa) && ue_wrap::prop_use::CallActionOptionIndex(p, me, nullptr, pa, 7, nullptr);
        UE_LOGI("[POSTERPUT] client: took the poster down (ok=%d)", took ? 1 : 0);
    } else if (slot1 && s_step == 1 && t >= 66000u) {
        s_step = 2;
        // The game's hold runs the poster's playerHoldPost (its holder set, its tick on, its decal shown); the probe's take does
        // not, so it is run as the hold would.
        if (void* const held = GrabbedProp(me)) {
            ue_wrap::ParamFrame hp(R::FindDispatchFunctionCached(R::ClassOf(held), L"playerHoldPost"));
            const bool ok = hp.valid() && hp.Set<void*>(L"player", me) && ue_wrap::Call(held, hp);
            UE_LOGI("[POSTERPUT] client: the held poster's playerHoldPost (ok=%d)", ok ? 1 : 0);
        }
        void* const ctl = E::GetController(me);
        ue_wrap::FRotator r = ctl ? E::GetControlRotation(ctl) : ue_wrap::FRotator{};
        r.Pitch = -70.f;
        if (ctl) E::SetControlRotation(ctl, r);
        UE_LOGI("[POSTERPUT] client: looks at the floor (ok=%d)", ctl ? 1 : 0);
    } else if (slot1 && s_step >= 2 && s_step <= 4 && t >= 68000u + 4000u * static_cast<uint64_t>(s_step - 2)) {
        ++s_step;
        void* const hand = GrabbedProp(me);
        // What the put's ask reads off the held poster (coop/building/building_ask's AskPosterPut).
        if (hand) {
            const auto obj = [&](const wchar_t* n) {
                const int32_t o = R::FindPropertyOffset(R::ClassOf(hand), n);
                return o >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(hand) + o) : reinterpret_cast<void*>(-1);
            };
            void* const holder = obj(L"holdingPlayer");
            void* const decal = obj(L"decal");
            ue_wrap::FVector da{}, ma{};
            if (decal && decal != reinterpret_cast<void*>(-1)) da = E::GetComponentLocation(decal);
            E::TryGetActorLocation(me, ma);
            UE_LOGI("[POSTERPUT] client: decal at (%.0f,%.0f,%.0f), the player at (%.0f,%.0f,%.0f)", da.X, da.Y, da.Z, ma.X, ma.Y, ma.Z);
            ue_wrap::hit_result::Hit hit;
            const bool hr = holder && holder != reinterpret_cast<void*>(-1) && ue_wrap::hit_result::ReadField(holder, L"hitResult", &hit);
            UE_LOGI("[POSTERPUT] client: held poster reads holdingPlayer=%p (me=%p) hitRead=%d blocking=%d posterClass=%p decal=%p",
                    holder, me, hr ? 1 : 0, hr && hit.blocking ? 1 : 0, obj(L"posterClass"), obj(L"decal"));
        }
        // Three clicks in one frame, as a player's clicks inside one round trip to the host: each is cancelled here and asked.
        bool put = false;
        for (int click = 0; click < 3 && hand; ++click) {
            ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(hand), L"put"));
            put = f.valid() && ue_wrap::Call(hand, f);
        }
        UE_LOGI("[POSTERPUT] client: put %d of the held %ls (ran=%d)", s_step - 2, hand ? R::ClassNameOf(hand).c_str() : L"nothing",
                put ? 1 : 0);
    }
    static uint64_t s_report = 0;
    if (t < 58000u || t > 90000u || t < s_report) return;
    s_report = t + 3000u;
    static void* found[64];
    const int n = ue_wrap::world_instances::Find(L"poster_C", found, 64);
    void* const hand = slot1 ? GrabbedProp(me) : nullptr;
    UE_LOGI("[POSTERPUT] %s t=%llu: posters %d; hand %ls eid %u", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), n,
            hand ? R::ClassNameOf(hand).c_str() : L"-", hand ? static_cast<unsigned>(coop::element::Registry::Get().EidForActor(hand)) : 0u);
    if (t >= 88000u && host) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=kfix: a kerfur Omega sent to fix the servers, and how its copy moves (a client's kerfur was reported
// to lag-teleport, and a host's fix run to leave the servers down). HOST 40 s: an Omega spawned.
// HOST 45 s: the first two servers of the gamemode's list broken. HOST 50 s (VOTVCOOP_KFIX_WHO=client: slot 1 instead):
// fix_servers pressed on the Omega. Every peer: each frame the nearest Omega's place, counting the frames it moved more
// than 100 cm in one step (a teleport) and its largest step; each 3 s from 42 s (`[KFIX]`): the broken servers, the Omega's
// state and place, the jumps and the largest step since the last line.
bool KfixMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "kfix";
    return v;
}

void KfixStep(bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    static const bool s_clientPress = coop::config::ReadEnv("VOTVCOOP_KFIX_WHO") == "client";
    ue_wrap::FVector mine{};
    E::TryGetActorLocation(me, mine);
    // The Omega this probe spawned, on every peer: the rig save's own Omega, standing at (-1094, 626, 7032), is left out.
    const std::vector<void*> all = R::FindObjectsByClass(L"kerfurOmega_C");
    void* omega = nullptr;
    float bestD = 1e12f;
    for (void* o : all) {
        ue_wrap::FVector q{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
        if (std::fabs(q.X + 1094.f) < 100.f && std::fabs(q.Y - 626.f) < 100.f && std::fabs(q.Z - 7032.f) < 100.f) continue;
        const float d = (q.X - mine.X) * (q.X - mine.X) + (q.Y - mine.Y) * (q.Y - mine.Y) + (q.Z - mine.Z) * (q.Z - mine.Z);
        if (d < bestD) { bestD = d; omega = o; }
    }
    static int s_step = 0;
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        coop::dev::spawn_npc::SpawnKerfurOmega();
        UE_LOGI("[KFIX] host: an Omega spawned");
    }
    if (host && s_step == 1 && t >= 45000u) {
        s_step = 2;
        std::vector<void*> boxes;
        ue_wrap::serverbox::ReadServers(boxes);
        int broke = 0;
        for (size_t i = 0; i < boxes.size() && broke < 2; ++i)
            if (boxes[i] && !ue_wrap::serverbox::ReadIsBroken(boxes[i]) && ue_wrap::serverbox::CallBreakServer(boxes[i])) ++broke;
        UE_LOGI("[KFIX] host: %d of %zu servers broken", broke, boxes.size());
    }
    const bool presser = s_clientPress ? slot1 : host;
    if (presser && s_step <= 2 && t >= 50000u && omega) {
        s_step = 3;
        void* const fn = R::FindFunction(R::ClassOf(omega), L"actionName");
        static const std::string s_cmd = coop::config::ReadEnv("VOTVCOOP_KFIX_CMD");
        std::wstring name = s_cmd.empty() ? L"Fix_servers" : std::wstring(s_cmd.begin(), s_cmd.end());
        R::FString fs{name.data(), static_cast<int32_t>(name.size()) + 1, static_cast<int32_t>(name.size()) + 1};
        ue_wrap::ParamFrame pf(fn);
        const bool ran = pf.valid() && pf.Set<void*>(L"player", me) && pf.Set<R::FString>(L"name", fs) && ue_wrap::Call(omega, pf);
        UE_LOGI("[KFIX] %s: %ls on the Omega %p ran=%d", host ? "host" : "client", name.c_str(), omega, ran ? 1 : 0);
    }
    // The Omega's prop (prop_kerfurOmega_C) nearest the spawn: VOTVCOOP_KFIX_CMD=Turn_off makes one, which the presser takes
    // into its hold at 56 s and carries on its walk.
    void* kprop = nullptr;
    {
        float pd = 500.f * 500.f;
        const ue_wrap::FVector spawnAt{-1057.f, 826.f, 6651.f};
        for (void* o : R::FindObjectsByClass(L"prop_kerfurOmega_C")) {
            ue_wrap::FVector q{};
            if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
            const ue_wrap::FVector ref = s_step >= 4 ? mine : spawnAt;
            const float d = (q.X - ref.X) * (q.X - ref.X) + (q.Y - ref.Y) * (q.Y - ref.Y) + (q.Z - ref.Z) * (q.Z - ref.Z);
            if (d < pd) { pd = d; kprop = o; }
        }
    }
    static bool s_held = false;
    if (presser && s_step == 3 && !s_held && t >= 56000u && kprop) {
        s_held = true;
        bool collected = false;
        const bool held = E::CallMainPlayerHoldObject(me, kprop, collected);
        UE_LOGI("[KFIX] %s: takes the kerfur prop %p into its hold (held=%d collected=%d)", host ? "host" : "client", kprop,
                held ? 1 : 0, collected ? 1 : 0);
    }
    // The presser walks 15 m off at 60 s and back at 85 s: a following Omega follows it.
    static std::shared_ptr<coop::director::BackgroundWalk> s_walk;
    static ue_wrap::FVector s_home{};
    if (presser && s_step == 3 && t >= 60000u) {
        s_step = 4;
        s_home = mine;
        s_walk = coop::director::StartBackgroundWalk(ue_wrap::FVector{mine.X + 1500.f, mine.Y, mine.Z}, 150.f, 20);
        UE_LOGI("[KFIX] %s: walks 15 m off (ok=%d)", host ? "host" : "client", s_walk ? 1 : 0);
    }
    if (presser && s_step == 4 && t >= 85000u) {
        s_step = 5;
        s_walk = coop::director::StartBackgroundWalk(s_home, 150.f, 20);
        UE_LOGI("[KFIX] %s: walks back (ok=%d)", host ? "host" : "client", s_walk ? 1 : 0);
    }
    // The copy's own motion, each frame.
    static void* s_last = nullptr;
    static ue_wrap::FVector s_prev{};
    static uint32_t s_jumps = 0, s_frames = 0;
    static float s_maxStep = 0.f;
    ue_wrap::FVector now{};
    if (omega && E::TryGetActorLocation(omega, now)) {
        if (omega == s_last) {
            const float st = std::sqrt((now.X - s_prev.X) * (now.X - s_prev.X) + (now.Y - s_prev.Y) * (now.Y - s_prev.Y) +
                                       (now.Z - s_prev.Z) * (now.Z - s_prev.Z));
            ++s_frames;
            if (st > 100.f) ++s_jumps;
            if (st > s_maxStep) s_maxStep = st;
        }
        s_last = omega;
        s_prev = now;
    }
    static uint64_t s_report = 0;
    if (t < 42000u || t > 225000u || t < s_report) return;
    s_report = t + 3000u;
    std::vector<void*> boxes;
    ue_wrap::serverbox::ReadServers(boxes);
    int broken = 0;
    for (void* b : boxes)
        if (b && ue_wrap::serverbox::ReadIsBroken(b)) ++broken;
    const int32_t stOff = omega ? R::FindPropertyOffset(R::ClassOf(omega), L"state") : -1;
    ue_wrap::FVector kp{};
    if (kprop) E::TryGetActorLocation(kprop, kp);
    UE_LOGI("[KFIX] %s t=%llu: kerfur prop %p at (%.0f,%.0f,%.0f)", host ? "host" : (slot1 ? "client" : "client2"),
            static_cast<unsigned long long>(t / 1000u), kprop, kp.X, kp.Y, kp.Z);
    UE_LOGI("[KFIX] %s t=%llu: broken %d of %zu; Omega %p state %d at (%.0f,%.0f,%.0f); frames %u, jumps >1m %u, max step %.0f cm",
            host ? "host" : (slot1 ? "client" : "client2"), static_cast<unsigned long long>(t / 1000u), broken, boxes.size(), omega,
            stOff >= 0 ? static_cast<int>(static_cast<uint8_t*>(omega)[stOff]) : -1, now.X, now.Y, now.Z, s_frames, s_jumps, s_maxStep);
    s_jumps = s_frames = 0;
    s_maxStep = 0.f;
    if (host && t >= 222000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=fogeyes: the black fog's eyes (Ghezra/Multivoid issue 80). HOST 45 s: the black fog rolled
// (mainGamemode spawnBlackFog). Every peer each 10 s from 50 s to 105 s: its own fog made whole once, and its spawnGhost,
// which makes an eye while the fog holds. HOST 110 s: the hold spent, so the fog destroys its eyes and fades out, and a
// client's copy follows. Every peer, each 3 s from 50 s (`[FOGEYES]`): its black fogs, its eyes (eyer_C) with the first four's
// places, and how many are a fog's own (`fog` set; a shown mirror has none). Fixed: each peer holds its own fog's eyes and
// no other's. Red (fog_eyes_host_only): a client holds none of its own and the host's as mirrors.
float ProbeGetFloat(void* o, const wchar_t* n);   // entity_probe_18.cpp
bool FogEyesMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "fogeyes";
    return v;
}

void FogEyesStep(bool host, uint64_t t) {
    static bool s_fired = false;
    if (host && !s_fired && t >= 45000u) {
        s_fired = true;
        bool ok = false;
        for (const auto& ev : coop::dev::event_trigger::Events())
            if (std::strcmp(ev.name, "spawnBlackFog") == 0) ok = coop::dev::event_trigger::Trigger(ev);
        UE_LOGI("[FOGEYES] host: spawnBlackFog fired (ok=%d)", ok ? 1 : 0);
    }
    static uint64_t s_ghostAt = 50000u;
    static void* s_held = nullptr;   // the fog seen holding (its `a` the hold's count, past 1)
    static bool s_ended = false;
    if (host && !s_ended && t >= 110000u) {
        s_ended = true;
        for (void* f : R::FindObjectsByClass(L"blackFog_C"))
            if (f && R::IsLive(f) && !R::NameStartsWith(R::NameOf(f), L"Default__") && ProbeGetFloat(f, L"a") > 1.f) {
                SetFloat(f, L"a", 0.f);   // the hold spent: its next step destroys its eyes and fades out
                UE_LOGI("[FOGEYES] host: the fog's hold spent");
            }
    }
    if (t >= s_ghostAt && t < 105000u) {
        s_ghostAt = t + 10000u;
        for (void* f : R::FindObjectsByClass(L"blackFog_C")) {
            if (!f || !R::IsLive(f) || R::NameStartsWith(R::NameOf(f), L"Default__")) continue;
            const float a = ProbeGetFloat(f, L"a");
            if (a > 1.f) s_held = f;
            if (a < 1.f && s_held == f) continue;   // fading out: the game's spawnGhost makes nothing then
            if (a < 1.f) SetFloat(f, L"a", 1.f);   // fading in: full, the hold follows (its slow fade-in takes minutes)
            ue_wrap::ParamFrame gf(R::FindDispatchFunctionCached(R::ClassOf(f), L"spawnGhost"));
            const bool ran = gf.valid() && ue_wrap::Call(f, gf);
            UE_LOGI("[FOGEYES] %s: spawnGhost on the fog %p ran=%d (its a %.2f)", host ? "host" : "client", f, ran ? 1 : 0,
                    ProbeGetFloat(f, L"a"));
        }
    }
    static uint64_t s_report = 0;
    if (t < 50000u || t > 150000u || t < s_report) return;
    s_report = t + 3000u;
    int fogs = 0;
    for (void* f : R::FindObjectsByClass(L"blackFog_C"))
        if (f && R::IsLive(f) && !R::NameStartsWith(R::NameOf(f), L"Default__")) ++fogs;
    std::string places;
    int eyes = 0, fogOwn = 0;
    for (void* e : R::FindObjectsByClass(L"eyer_C")) {
        ue_wrap::FVector q{};
        if (!e || !R::IsLive(e) || R::NameStartsWith(R::NameOf(e), L"Default__") || !E::TryGetActorLocation(e, q)) continue;
        int32_t off = -1;
        uint8_t mask = 0;
        if (R::FindBoolProperty(R::ClassOf(e), L"fog", off, mask) && (static_cast<const uint8_t*>(e)[off] & mask)) ++fogOwn;
        if (++eyes <= 4) {
            char b[64];
            std::snprintf(b, sizeof(b), " (%.0f,%.0f,%.0f)", q.X, q.Y, q.Z);
            places += b;
        }
    }
    UE_LOGI("[FOGEYES] %s t=%llu: black fogs %d, eyes %d (a fog's own %d):%s", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), fogs, eyes, fogOwn, places.c_str());
    if (host && t >= 147000u) UE_LOGI("[ENTITY] done");
}

void FeedStep(bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    const ue_wrap::FVector spot{-1044.f, 576.f, 6651.f};
    static int s_step = 0;
    auto followers = [] {
        std::vector<void*> v;
        for (void* o : R::FindObjectsByClass(L"npc_arirFollower_C"))
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) v.push_back(o);
        return v;
    };
    // HOST 35, 60 and 80 s: the arirFollower event; each follower held at the pin (2.5 m off the host's spot until 80 s,
    // then beside the host). Slot 1: 48 s beside it, hand empty (the slap); 56 s 3 m off; 66 s beside the next one, a
    // shrimp pack in hand (the feed); 74 s 3 m off. HOST 82 s: a shrimp pack in its own hand.
    auto fire = [] {
        bool ok = false;
        for (const auto& ev : coop::dev::event_trigger::Events())
            if (std::strcmp(ev.name, "arirFollower") == 0) ok = coop::dev::event_trigger::Trigger(ev);
        return ok;
    };
    if (host && ((s_step == 0 && t >= 35000u) || (s_step == 1 && t >= 60000u) || (s_step == 2 && t >= 80000u))) {
        ++s_step;
        UE_LOGI("[FEED] host: the arirFollower event #%d (ok=%d)", s_step, fire() ? 1 : 0);
    }
    if (host && t >= 38000u && t < 100000u) {
        const ue_wrap::FVector pin = t < 80000u ? ue_wrap::FVector{spot.X + 250.f, spot.Y, spot.Z}
                                                : ue_wrap::FVector{spot.X + 70.f, spot.Y, spot.Z};
        for (void* f : followers()) E::TeleportTo(f, pin, ue_wrap::FRotator{});
    }
    const ue_wrap::FVector beside{spot.X + 250.f + 60.f, spot.Y, spot.Z};
    const ue_wrap::FVector away{spot.X - 300.f, spot.Y, spot.Z};
    if (slot1 && s_step == 0 && t >= 48000u) {
        s_step = 1;
        UE_LOGI("[FEED] slot 1: beside the follower (ok=%d), hand emptied (ok=%d)", E::TeleportTo(me, beside, ue_wrap::FRotator{}) ? 1 : 0,
                coop::dev::drill_hand::TakeIntoHandNow(L"None", nullptr) ? 1 : 0);
    }
    if (slot1 && (s_step == 1 || s_step == 3) && t >= (s_step == 1 ? 56000u : 74000u)) {
        ++s_step;
        UE_LOGI("[FEED] slot 1: 3 m away (ok=%d)", E::TeleportTo(me, away, ue_wrap::FRotator{}) ? 1 : 0);
    }
    if (slot1 && s_step == 2 && t >= 66000u) {
        s_step = 3;
        const bool st = E::TeleportTo(me, beside, ue_wrap::FRotator{});
        UE_LOGI("[FEED] slot 1: beside the follower (ok=%d), a shrimp pack in hand (ok=%d)", st ? 1 : 0,
                coop::dev::drill_hand::TakeIntoHandNow(L"shrimp", L"prop_food_shrimp_C") ? 1 : 0);
    }
    if (host && s_step == 3 && t >= 82000u) {
        s_step = 4;
        UE_LOGI("[FEED] host: a shrimp pack in hand (ok=%d)",
                coop::dev::drill_hand::TakeIntoHandNow(L"shrimp", L"prop_food_shrimp_C") ? 1 : 0);
    }
    static uint64_t s_next = 0;
    if (t < 36000u || t > 104000u || t < s_next) return;
    s_next = t + 500u;
    const std::vector<void*> fs = followers();
    ue_wrap::FVector body{};
    E::TryGetActorLocation(me, body);
    void* closest = nullptr;
    float bestD = 1e18f;
    for (void* f : fs) {
        ue_wrap::FVector q{};
        if (!E::TryGetActorLocation(f, q)) continue;
        const float d = (q.X - body.X) * (q.X - body.X) + (q.Y - body.Y) * (q.Y - body.Y) + (q.Z - body.Z) * (q.Z - body.Z);
        if (d < bestD) { bestD = d; closest = f; }
    }
    float rep = -9999.f;
    if (void* const ss = ue_wrap::economy::SaveSlotPtr()) {
        const int32_t off = R::FindPropertyOffset(R::ClassOf(ss), L"arirReputation");
        if (off >= 0) std::memcpy(&rep, static_cast<uint8_t*>(ss) + off, sizeof(rep));
    }
    void* const held = FeedObj(me, L"holding_actor");
    std::wstring puppets;
    if (host)
        for (int k = 1; k < 4; ++k) {
            coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(static_cast<uint8_t>(k));
            void* const pb = rp ? rp->actor() : nullptr;
            if (!pb) continue;
            void* const ph = FeedObj(pb, L"holding_actor");
            puppets += L" slot" + std::to_wstring(k) + L"=" + (ph ? R::ClassNameOf(ph) : std::wstring(L"nothing"));
        }
    UE_LOGI("[FEED] %s t=%llu: followers %zu, nearest %.0f cm, fed %d eat %d eat_s %d slapped %d; montage '%ls'; hand %ls; shrimps %zu; rep %.2f;%ls",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), fs.size(), closest ? std::sqrt(bestD) : -1.f,
            FeedFlag(closest, L"fed"), FeedFlag(closest, L"eat"), FeedFlag(closest, L"eat_s"), FeedFlag(closest, L"slapped"), FeedMontage(closest).c_str(),
            held ? R::ClassNameOf(held).c_str() : L"nothing", R::FindObjectsByClass(L"prop_food_shrimp_C").size(), rep,
            puppets.c_str());
    if (host && t >= 102000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=fork: a fork held into a powered cord socket (the sphere overlap that sparks, blows and blacks the
// base out through powerControl's solar). Every peer, 35 s: the cord socket nearest the host's spot on its floor, its
// `powered` set. HOST 36 s: a
// fork spawned 1.5 m from it. Slot 1: 45 s between the socket and the fork, held there; from 53 s its grab of it; once held, its view on the socket
// from the held distance, stepping 1 m closer over 6 s. HOST 75 s: its fork put onto the socket. Every peer, each 0.5 s (`[FORK]`): the socket's `powered`, the panel's breakers, the
// fork's distance to the socket, whether this player's grab holds it and the explosions standing.
bool ForkMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "fork";
    return v;
}

int ForkPowered(void* o) {
    int32_t off = -1;
    uint8_t mask = 0;
    return o && R::IsLive(o) && R::FindBoolProperty(R::ClassOf(o), L"powered", off, mask)
               ? ((*(static_cast<uint8_t*>(o) + off) & mask) ? 1 : 0)
               : -1;
}

// The fork nearest `at`: the host's, spawned beside the socket, not one a save left elsewhere.
void* ForkFind(const ue_wrap::FVector& at) {
    void* best = nullptr;
    float bestD = 1e18f;
    for (void* o : R::FindObjectsByClass(L"prop_fork_C")) {
        ue_wrap::FVector q{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
        const float d = (q.X - at.X) * (q.X - at.X) + (q.Y - at.Y) * (q.Y - at.Y) + (q.Z - at.Z) * (q.Z - at.Z);
        if (d < bestD) { bestD = d; best = o; }
    }
    return best;
}

void ForkStep(bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    const ue_wrap::FVector spot{-1044.f, 576.f, 6651.f};
    static void* s_socket = nullptr;
    static bool s_looked = false;
    static ue_wrap::FVector s_sock{};
    static int s_step = 0;
    static uint64_t s_holdUntil = 0;
    static float s_held = 0.f;
    static std::unique_ptr<coop::director::AimedGrab> s_grab;
    if (!s_looked && t >= 35000u) {
        s_looked = true;
        float best = 1e18f;
        for (void* o : R::FindObjectsByClass(L"cordsocket_C")) {
            ue_wrap::FVector q{};
            if (!o || ForkPowered(o) < 0 || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
            if (std::fabs(q.Z - spot.Z) > 250.f) continue;   // the spot's floor: a basement piece a client teleports into is not loaded
            const float d = (q.X - spot.X) * (q.X - spot.X) + (q.Y - spot.Y) * (q.Y - spot.Y) + (q.Z - spot.Z) * (q.Z - spot.Z);
            if (d < best) { best = d; s_socket = o; s_sock = q; }
        }
        // The probe's own power on it, on every peer: the base's breakers decide `powered`, and the spot's floor may have
        // none on in the rig's save.
        if (s_socket && ForkPowered(s_socket) == 0) {
            int32_t off = -1;
            uint8_t mask = 0;
            if (R::FindBoolProperty(R::ClassOf(s_socket), L"powered", off, mask)) *(static_cast<uint8_t*>(s_socket) + off) |= mask;
        }
        UE_LOGI("[FORK] %s: the powered socket %p at (%.0f,%.0f,%.0f), %.1f m from the spot", host ? "host" : "client", s_socket,
                s_sock.X, s_sock.Y, s_sock.Z, s_socket ? std::sqrt(best) / 100.f : -1.f);
    }
    // The socket's facing, flattened: the room side of its wall. The fork lies 1.5 m along it; the grabber stands between.
    ue_wrap::FVector way = s_socket ? E::GetActorForwardVector(s_socket) : ue_wrap::FVector{1.f, 0.f, 0.f};
    way.Z = 0.f;
    const float wl = std::sqrt(way.X * way.X + way.Y * way.Y);
    if (wl > 0.1f) { way.X /= wl; way.Y /= wl; } else way = ue_wrap::FVector{1.f, 0.f, 0.f};
    static bool s_saidWay = false;
    if (s_socket && !s_saidWay) {
        s_saidWay = true;
        UE_LOGI("[FORK] %s: the socket faces (%.2f,%.2f)", host ? "host" : "client", way.X, way.Y);
    }
    if (host && s_socket && s_step == 0 && t >= 36000u) {
        s_step = 1;
        void* cls = ue_wrap::object_index::ClassByName(L"prop_fork_C");
        if (!cls) cls = R::FindClass(L"prop_fork_C");
        void* const f = cls ? E::SpawnActor(cls, ue_wrap::FVector{s_sock.X + way.X * 150.f, s_sock.Y + way.Y * 150.f, s_sock.Z + 40.f}) : nullptr;
        UE_LOGI("[FORK] host: a fork spawned 1.5 m from the socket (%p)", f);
    }
    if (slot1 && s_socket) {
        void* const f = ForkFind(s_sock);
        ue_wrap::FVector fp{};
        if (s_step == 0 && t >= 45000u && f && E::TryGetActorLocation(f, fp)) {
            s_step = 1;
            UE_LOGI("[FORK] slot 1: beside the fork (ok=%d)",
                    E::TeleportTo(me, ue_wrap::FVector{s_sock.X + way.X * 60.f, s_sock.Y + way.Y * 60.f, s_sock.Z + 80.f}, ue_wrap::FRotator{}) ? 1 : 0);
        }
        // Held at the stand until 53 s: a level piece streams in only round a player, and one teleported into it
        // before then falls through its floor.
        if (s_step == 1 && t < 53000u) {
            const ue_wrap::FVector stand{s_sock.X + way.X * 60.f, s_sock.Y + way.Y * 60.f, s_sock.Z + 80.f};
            ue_wrap::FVector body{};
            if (E::TryGetActorLocation(me, body) && std::fabs(body.Z - stand.Z) > 30.f) E::TeleportTo(me, stand, ue_wrap::FRotator{});
        }
        if (s_step == 1 && t >= 53000u && f) {
            if (!s_grab) s_grab = std::make_unique<coop::director::AimedGrab>(me, f);
            const coop::director::GrabState gs = s_grab->Tick();
            if (gs != coop::director::GrabState::Working) {
                s_step = gs == coop::director::GrabState::Grabbed ? 2 : 9;
                ue_wrap::FVector eye{};
                if (s_step == 2 && E::ReadMainPlayerCameraLocation(me, eye) && E::TryGetActorLocation(f, fp))
                    s_held = std::sqrt((fp.X - eye.X) * (fp.X - eye.X) + (fp.Y - eye.Y) * (fp.Y - eye.Y) + (fp.Z - eye.Z) * (fp.Z - eye.Z));
                s_holdUntil = t + 6000u;
                UE_LOGI("[FORK] slot 1: the grab %s (%s), held %.0f cm from its eye", s_step == 2 ? "took the fork" : "failed",
                        s_step == 2 ? "" : s_grab->Why(), s_held);
            }
        }
        if (s_step == 2) {
            // Stand so the eye is the held distance off the socket, toward the spot, and look at it.
            ue_wrap::FVector body{}, eye{};
            E::TryGetActorLocation(me, body);
            const float rise = E::ReadMainPlayerCameraLocation(me, eye) ? eye.Z - body.Z : 64.f;
            // Stepping in over the hold, so the fork is pressed to the wall at the socket.
            const float left = s_holdUntil > t ? static_cast<float>(s_holdUntil - t) / 6000.f : 0.f;
            const float d = (s_held > 20.f ? s_held : 150.f) - 100.f + 90.f * left;
            const ue_wrap::FVector want{s_sock.X + way.X * d, s_sock.Y + way.Y * d, s_sock.Z + 80.f};
            if ((body.X - want.X) * (body.X - want.X) + (body.Y - want.Y) * (body.Y - want.Y) > 400.f)
                E::TeleportTo(me, want, ue_wrap::FRotator{});
            E::SetControlRotation(E::GetController(me),
                                  coop::director::LookAt(ue_wrap::FVector{want.X, want.Y, want.Z + rise}, s_sock));
            if (t >= s_holdUntil) {
                s_step = 3;
                UE_LOGI("[FORK] slot 1: done holding it at the socket");
            }
        }
    }
    // HOST 75 s: its own fork put onto the socket, the overlap the game's own fork makes, run where the host's copy is.
    static int s_hostPut = 0;
    if (host && s_socket && s_hostPut == 0 && t >= 75000u) {
        s_hostPut = 1;
        void* const hf = ForkFind(s_sock);
        UE_LOGI("[FORK] host: its fork put onto the socket (ok=%d)",
                hf && E::TeleportTo(hf, ue_wrap::FVector{s_sock.X + way.X * 5.f, s_sock.Y + way.Y * 5.f, s_sock.Z}, ue_wrap::FRotator{}) ? 1 : 0);
    }
    static uint64_t s_next = 0;
    if (t < 36000u || t > 100000u || t < s_next) return;
    s_next = t + 500u;
    void* const f = ForkFind(s_sock);
    ue_wrap::FVector fp{};
    const float fd = f && s_socket && E::TryGetActorLocation(f, fp)
                         ? std::sqrt((fp.X - s_sock.X) * (fp.X - s_sock.X) + (fp.Y - s_sock.Y) * (fp.Y - s_sock.Y) +
                                     (fp.Z - s_sock.Z) * (fp.Z - s_sock.Z))
                         : -1.f;
    uint8_t mask = 0;
    void* const panel = ue_wrap::power_control::Panel();
    const bool pread = panel && ue_wrap::power_control::ReadPress(panel, mask);
    UE_LOGI("[FORK] %s t=%llu: socket powered %d; panel 0x%02X (read=%d); fork %.0f cm from it, held by me %d; explosions %zu",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), ForkPowered(s_socket), mask, pread ? 1 : 0, fd,
            f && coop::director::Grabbing(me) == f ? 1 : 0, R::FindObjectsByClass(L"explosion_C").size());
    if (host && t >= 95000u) UE_LOGI("[ENTITY] done");
}

void ScrapStep(coop::net::Session& session, bool host, uint64_t t) {
    static int s_step = 0;
    static ue_wrap::FVector s_place{};
    static bool s_havePlace = false;
    static void* piles[16384];
    const int n = ue_wrap::world_instances::Find(L"actorChipPile_C", piles, 16384);
    void* const me = coop::players::Registry::Get().Local();
    ue_wrap::FVector meAt{};
    if (me) E::TryGetActorLocation(me, meAt);
    if (host && s_step == 0 && t >= 40000u && n > 0) {
        s_step = 1;
        E::TryGetActorLocation(piles[0], s_place);
        s_havePlace = true;
        UE_LOGI("[SCRAP] host: slot 1 moved beside the pile at (%.0f,%.0f,%.0f) (ok=%d)", s_place.X, s_place.Y, s_place.Z,
                coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_place.X + 150.f, s_place.Y, s_place.Z + 120.f},
                                                   ue_wrap::FRotator{}) ? 1 : 0);
    }
    if (!host && s_step == 0 && t >= 55000u && coop::players::Registry::Get().LocalPeerId() == 1) {
        s_step = 1;
        void* best = nullptr;
        float bestD = 500.f * 500.f;
        for (int k = 0; k < n; ++k) {
            ue_wrap::FVector at{};
            if (!E::TryGetActorLocation(piles[k], at)) continue;
            const float dx = at.X - meAt.X, dy = at.Y - meAt.Y, dz = at.Z - meAt.Z, d = dx * dx + dy * dy + dz * dz;
            if (d < bestD) {
                bestD = d;
                best = piles[k];
                s_place = at;
            }
        }
        s_havePlace = best != nullptr;
        ue_wrap::ParamFrame pf(best ? R::FindDispatchFunction(R::ClassOf(best), L"turnIntoScrap", nullptr) : nullptr);
        const bool ran = pf.valid() && ue_wrap::Call(best, pf);
        UE_LOGI("[SCRAP] client: the pile at (%.0f,%.0f,%.0f) scooped as the shovel does (found=%d ran=%d)", s_place.X,
                s_place.Y, s_place.Z, best ? 1 : 0, ran ? 1 : 0);
    }
    // A client learns the place from the pile nearest its body once it stands there.
    if (!host && !s_havePlace && t >= 50000u) {
        for (int k = 0; k < n; ++k) {
            ue_wrap::FVector at{};
            if (!E::TryGetActorLocation(piles[k], at)) continue;
            const float dx = at.X - meAt.X, dy = at.Y - meAt.Y;
            if (dx * dx + dy * dy < 400.f * 400.f) {
                s_place = at;
                s_havePlace = true;
            }
        }
    }
    static uint64_t s_next = 0;
    if (t < 30000u || t > 120000u || t < s_next) return;
    s_next = t + 5000u;
    int atPlace = 0;
    for (int k = 0; k < n && s_havePlace; ++k) {
        ue_wrap::FVector at{};
        if (!E::TryGetActorLocation(piles[k], at)) continue;
        const float dx = at.X - s_place.X, dy = at.Y - s_place.Y, dz = at.Z - s_place.Z;
        atPlace += dx * dx + dy * dy + dz * dz < 150.f * 150.f ? 1 : 0;
    }
    UE_LOGI("[SCRAP] %s t=%llu: piles=%d placeKnown=%d pileAtPlace=%d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), n, s_havePlace ? 1 : 0, atPlace);
    if (t >= 115000u) UE_LOGI("[ENTITY] done");
}

void FourStep(coop::net::Session& session, bool host, uint64_t t) {
    static int s_step = 0;
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    void* const me = coop::players::Registry::Get().Local();
    ue_wrap::FVector meAt{};
    ue_wrap::FRotator meRot{};
    if (me) {
        E::TryGetActorLocation(me, meAt);
        E::TryGetActorRotation(me, meRot);
    }
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        void* const stone = First(L"prop_hexpillar_C");
        if (stone && E::TryGetActorLocation(stone, at))
            UE_LOGI("[FOUR] host: slot 1 moved beside the stone (ok=%d)",
                    coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 300.f, at.Y, at.Z + 150.f},
                                                       ue_wrap::FRotator{}) ? 1 : 0);
    }
    if (slot1 && s_step == 0 && t >= 55000u) {
        s_step = 1;
        UE_LOGI("[FOUR] client: its own digUp of the stone (ran=%d)", RunOn(L"prop_hexpillar_C", L"digUp") ? 1 : 0);
    }
    if (host && s_step == 1 && t >= 70000u) {
        s_step = 2;
        void* const p = First(L"hexpillar_C");
        UE_LOGI("[FOUR] host: the pillar's a set to 0.95 (ok=%d)", p && SetFloat(p, L"a", 0.95f) ? 1 : 0);
    }
    if (host && s_step == 2 && t >= 80000u) {
        s_step = 3;
        const bool ran = RunOn(L"antibreatherSPawner_C", L"cencipede");
        // The spawner's loop ends its Wolfgang while player 0 is far and not looking: let go of her.
        void* const cave = First(L"antibreatherSPawner_C");
        const int32_t off = cave ? R::FindPropertyOffset(R::ClassOf(cave), L"brether") : -1;
        if (off >= 0) std::memset(static_cast<uint8_t*>(cave) + off, 0, sizeof(void*));
        UE_LOGI("[FOUR] host: the cave spawner's cencipede (ran=%d), its hold on her let go (ok=%d)", ran ? 1 : 0,
                off >= 0 ? 1 : 0);
    }
    if (slot1 && s_step == 1 && t >= 90000u) {
        s_step = 2;
        UE_LOGI("[FOUR] client: its own cave spawner's cencipede (ran=%d)",
                RunOn(L"antibreatherSPawner_C", L"cencipede") ? 1 : 0);
    }
    const float yaw = meRot.Yaw * 0.0174532925f;
    const CR::Resolved tree = CR::ResolveClass(L"prop_xmastree_C", CR::AnyFamily(), CR::Load::Immediate);
    if (host && s_step == 3 && t >= 100000u) {
        s_step = 4;
        void* const n = SpawnStamped(L"tomtenisse_C", ue_wrap::FVector{meAt.X + 500.f * std::cos(yaw),
                                                                     meAt.Y + 500.f * std::sin(yaw), meAt.Z});
        UE_LOGI("[FOUR] host: a Nisse (ok=%d) beside the host", n ? 1 : 0);
    }
    // A raw tree is not a keyed prop and lasts seconds: each side stands its own just before the wake.
    if (host && s_step == 4 && t >= 112000u && !First(L"prop_xmastree_C")) {
        void* const tr = tree.cls ? E::SpawnActor(tree.cls, ue_wrap::FVector{meAt.X + 600.f * std::cos(yaw),
                                                                              meAt.Y + 600.f * std::sin(yaw), meAt.Z})
                                  : nullptr;
        UE_LOGI("[FOUR] host: a Christmas tree beside the host (ok=%d)", tr ? 1 : 0);
    }
    if (slot1 && s_step == 2 && t >= 113000u && !First(L"prop_xmastree_C") && tree.cls)
        E::SpawnActor(tree.cls, ue_wrap::FVector{meAt.X + 600.f, meAt.Y, meAt.Z});
    if (slot1 && s_step == 2 && t >= 115000u) {
        s_step = 3;
        void* const tr = First(L"prop_xmastree_C");
        const bool marked = SetBool(tr, L"sleptThroughMidnight", true);
        UE_LOGI("[FOUR] client: its tree's night marked (ok=%d) and its woken (ran=%d)", marked ? 1 : 0,
                RunOn(L"prop_xmastree_C", L"woken") ? 1 : 0);
    }
    if (host && s_step == 4 && t >= 130000u) {
        s_step = 5;
        const ue_wrap::FVector at{meAt.X - 2500.f * std::cos(yaw), meAt.Y - 2500.f * std::sin(yaw), meAt.Z};
        void* const b = SpawnStamped(L"birch_C", at);
        bool set = b != nullptr;
        set = set && SetBool(b, L"angry", true) && SetBool(b, L"active", true) && SetBool(b, L"appeared", true);
        set = set && SetFloat(b, L"lookAwayTime", 5.f);
        const bool moved = b && coop::teleport_client::OrderToPose(
                                    session, 1, ue_wrap::FVector{at.X + 60.f, at.Y, at.Z + 100.f}, ue_wrap::FRotator{});
        UE_LOGI("[FOUR] host: a birch 25 m behind (ok=%d), angry and looked away from (set=%d), slot 1 into it (ok=%d)",
                b ? 1 : 0, set ? 1 : 0, moved ? 1 : 0);
    }
    // The birch's tick spends its anger at once; once slot 1 stands at it, it is angry again, each 10 s.
    static uint64_t s_reArm = 0;
    if (host && s_step == 5 && t >= 140000u && t >= s_reArm && t < 230000u) {
        s_reArm = t + 10000u;
        void* const b = First(L"birch_C");
        ue_wrap::FVector bAt{};
        if (b && E::TryGetActorLocation(b, bAt)) {
            coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{bAt.X, bAt.Y + 90.f, bAt.Z + 100.f},
                                               ue_wrap::FRotator{});
            UE_LOGI("[FOUR] host: the birch angry again (ok=%d), slot 1 moved to it", SetBool(b, L"angry", true) ? 1 : 0);
        }
    }
    static uint64_t s_next = 0;
    if (t < 30000u || t > 300000u || t < s_next) return;
    s_next = t + 10000u;
    static const wchar_t* const kSeen[] = {L"hexpillar_C", L"centipedeHead_C", L"centipedeSegmet_C",
                                           L"tomtenisse_C", L"birch_C",         L"prop_xmastree_C"};
    std::wstring line;
    void* all[512];
    for (const wchar_t* cls : kSeen) {
        const int n = ue_wrap::world_instances::Find(cls, all, 512);
        int mirrors = 0;
        for (int k = 0; k < n; ++k) mirrors += coop::world_actor_sync::IsMirroredActor(all[k]) ? 1 : 0;
        line += std::wstring(cls) + L"=" + std::to_wstring(n) + L"/" + std::to_wstring(mirrors) + L" ";
    }
    UE_LOGI("[FOUR] %s t=%llu: (count/mirrors) %ls", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u),
            line.c_str());
    if (void* const b = host ? First(L"birch_C") : nullptr) {
        auto bit = [&](const wchar_t* n) {
            int32_t off = -1;
            uint8_t mask = 0;
            return R::FindBoolProperty(R::ClassOf(b), n, off, mask) ? ((static_cast<const uint8_t*>(b)[off] & mask) ? 1 : 0) : -1;
        };
        auto flt = [&](const wchar_t* n) {
            const int32_t off = R::FindPropertyOffset(R::ClassOf(b), n);
            float v = -1.f;
            if (off >= 0) std::memcpy(&v, static_cast<const uint8_t*>(b) + off, sizeof(v));
            return v;
        };
        ue_wrap::FVector bAt{}, pAt{};
        E::TryGetActorLocation(b, bAt);
        coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(1);
        if (rp && rp->actor()) E::TryGetActorLocation(rp->actor(), pAt);
        const float dx = bAt.X - pAt.X, dy = bAt.Y - pAt.Y, dz = bAt.Z - pAt.Z;
        UE_LOGI("[FOUR] host birch: newvar_1=%d active=%d appeared=%d angry=%d rendered=%d lookAway=%.1f lookAt=%.1f "
                "slot1 at %.0f cm", bit(L"NewVar_1"), bit(L"active"), bit(L"appeared"), bit(L"angry"), bit(L"rendered"),
                flt(L"lookAwayTime"), flt(L"lookAtTime"), std::sqrt(dx * dx + dy * dy + dz * dz));
    }
    if (t >= 290000u) UE_LOGI("[ENTITY] done");
}

void HostStep(uint64_t now, uint64_t t) {
    if (g_spawned && now - g_spawnedAt >= 12000u) {
        const bool live = R::IsLive(g_spawned);
        UE_LOGI("[ENTITY] host: destroy %ls (live=%d ok=%d)", R::ClassNameOf(g_spawned).c_str(), live ? 1 : 0,
                live && E::DestroyActor(g_spawned) ? 1 : 0);
        g_spawned = nullptr;
    }
    const uint64_t first = Anom() ? 80000u : 35000u;
    if (g_next >= ListCount() || t < first + static_cast<uint64_t>(g_next) * 20000u) return;
    const wchar_t* const name = List()[g_next++];
    const CR::Resolved r = CR::ResolveClass(name, CR::AnyFamily(), CR::Load::Immediate);
    void* const me = coop::players::Registry::Get().Local();
    ue_wrap::FVector at{};
    ue_wrap::FRotator rot{};
    if (!me || !E::TryGetActorLocation(me, at)) return;
    E::TryGetActorRotation(me, rot);
    const float yaw = rot.Yaw * 0.0174532925f;
    const ue_wrap::FVector to{at.X + 3000.f * std::cos(yaw), at.Y + 3000.f * std::sin(yaw), at.Z + 200.f};
    g_spawned = r.state == CR::ClassState::Found && r.cls ? E::SpawnActor(r.cls, to) : nullptr;
    g_spawnedAt = now;
    UE_LOGI("[ENTITY] host: spawn %ls (class %s, spawned=%d)", name,
            r.state == CR::ClassState::Found ? "found" : r.state == CR::ClassState::Absent ? "absent" : "not ready",
            g_spawned ? 1 : 0);
}

}  // namespace coop::dev::entity_probe::detail
