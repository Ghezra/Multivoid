// src/coop/dev/entity_probe_05.cpp -- part 5 of 19 of entity_probe (see coop/dev/entity_probe.h); its arms are told where
// each is defined. TEST-ONLY.

#include "entity_probe_detail.h"   // co-located private header

#include "coop/props/flame_sync.h"
#include "coop/props/prop_act_fire_ask.h"

#include "ue_wrap/actors/prop_fire.h"

namespace coop::dev::entity_probe::detail {

// VOTVCOOP_ENTITY_PROBE=pgun: a client's projectile guns. Every peer, 90 s: the guns unlocked in story. Slot 1, from
// 100 s, each 8 s, one gun into its hand (the nerf gun, the flare gun, the crossbow, the fireball gun) and 2 s later
// three shots a second apart, looking a little down along its facing. Every peer, each 2 s (`[PGUN]`): the props of
// the projectile classes within 30 m of slot 1's body.
bool PgunMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "pgun";
    return v;
}

void PgunStep(bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const int slot = coop::players::Registry::Get().LocalPeerId();
    static bool s_unlocked = false;
    if (!s_unlocked && t >= 90000u) {
        s_unlocked = true;
        for (void* g : R::FindObjectsByClass(L"mainGamemode_C")) {
            if (!g || !R::IsLive(g) || R::NameStartsWith(R::NameOf(g), L"Default__")) continue;
            const int32_t off = R::FindPropertyOffset(R::ClassOf(g), L"unlockFunGunsInStory");
            if (off >= 0) *reinterpret_cast<bool*>(static_cast<char*>(g) + off) = true;
        }
    }
    struct Gun { const wchar_t* row; const wchar_t* cls; };
    static const Gun kGuns[] = {{L"fungun_nerfgun", L"prop_funGun_nerfgun_C"}, {L"fungun_flaregun", L"prop_funGun_flaregun_C"},
                                {L"fungun_crossbow", L"prop_funGun_crossbow_C"}, {L"fungun_fireballgun", L"prop_funGun_fireballgun_C"}};
    if (!host && slot == 1 && t >= 100000u && t < 100000u + 8000u * 4u) {
        const uint64_t k = (t - 100000u) / 8000u, in = (t - 100000u) % 8000u;
        static int s_took = -1, s_shots = 0;
        if (static_cast<int>(k) != s_took) {
            s_took = static_cast<int>(k);
            s_shots = 0;
            const bool ok = coop::dev::drill_hand::TakeIntoHandNow(kGuns[k].row, kGuns[k].cls);
            UE_LOGI("[PGUN] slot 1: %ls into its hand (ok=%d)", kGuns[k].cls, ok ? 1 : 0);
        }
        if (in >= 2000u + 1000u * static_cast<uint64_t>(s_shots) && s_shots < 3) {
            ++s_shots;
            const int32_t oh = R::FindPropertyOffset(R::ClassOf(me), L"holding_actor");
            void* const gun = oh >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(me) + oh) : nullptr;
            ue_wrap::FRotator rot = E::GetControlRotation(E::GetController(me));
            rot.Pitch = -5.f;
            E::SetControlRotation(E::GetController(me), rot);
            bool ran = false;
            if (gun && R::IsLive(gun)) {
                for (const wchar_t* f : {L"ammo_primary"})
                    if (const int32_t o = R::FindPropertyOffset(R::ClassOf(gun), f); o >= 0) *reinterpret_cast<int32_t*>(static_cast<char*>(gun) + o) = 30;
                if (const int32_t o = R::FindPropertyOffset(R::ClassOf(gun), L"reload_primary"); o >= 0)
                    *reinterpret_cast<float*>(static_cast<char*>(gun) + o) = 0.f;
                ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(gun), L"playerHandUse_LMB"));
                ran = f.valid() && f.Set<void*>(L"player", me) && ue_wrap::Call(gun, f);
                ue_wrap::ParamFrame up(R::FindDispatchFunctionCached(R::ClassOf(gun), L"playerHandRelease_LMB"));
                if (up.valid() && up.Set<void*>(L"player", me)) ue_wrap::Call(gun, up);
            }
            UE_LOGI("[PGUN] slot 1: shot %d of %ls (hand %ls, ran=%d)", s_shots, kGuns[k].cls,
                    gun && R::IsLive(gun) ? R::ClassNameOf(gun).c_str() : L"-", ran ? 1 : 0);
        }
    }
    static uint64_t s_next = 0;
    if (t < 96000u || t > 140000u || t < s_next) return;
    s_next = t + 2000u;
    void* body = me;
    if (host || slot != 1) {
        coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(1);
        body = rp && rp->valid() ? rp->GetActor() : nullptr;
    }
    ue_wrap::FVector at{};
    if (!body || !E::TryGetActorLocation(body, at)) return;
    auto count = [&](const wchar_t* cls) {
        int n = 0;
        for (void* o : R::FindObjectsByClass(cls)) {
            ue_wrap::FVector q{};
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") && E::TryGetActorLocation(o, q) &&
                (q.X - at.X) * (q.X - at.X) + (q.Y - at.Y) * (q.Y - at.Y) < 3000.f * 3000.f)
                ++n;
        }
        return n;
    };
    UE_LOGI("[PGUN] %s t=%llu: near slot 1: darts (prop_C) %d, flares %d, flare grenades %d, bolts %d, fireballs %d",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), count(L"prop_C"), count(L"prop_flare_C"),
            count(L"prop_flaregren_C"), count(L"prop_fungunAmmo_crossbow_C"), count(L"fireball_C"));
    if (host && t >= 135000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=gun: a client's pistol. HOST 95 s: a zombie spawned 6 m before slot 1, along its facing.
// Slot 1: 98 s a pistol into its hand; from 100 s, every 0.6 s, twelve shots (firePrimary, the magazine kept full),
// each aimed at its copy of the zombie's chest. Every peer, each 2 s from 40 s (a late joiner is still logging when slot 1 fires) (`[GUN]`): the gun lane's counters and
// the zombie's health here.
bool GunMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "gun";
    return v;
}

void GunStep(bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const int slot = coop::players::Registry::Get().LocalPeerId();
    auto zombie = [&]() -> void* {
        for (void* o : R::FindObjectsByClass(L"npc_zombie_C"))
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) return o;
        return nullptr;
    };
    // A story save forbids the guns (a held one is dropped with "the g*ns are prohibited!") unless the gamemode's
    // unlockFunGunsInStory is set: the drill sets it on every peer.
    static bool s_unlocked = false;
    if (!s_unlocked && t >= 90000u) {
        s_unlocked = true;
        for (void* g : R::FindObjectsByClass(L"mainGamemode_C")) {
            if (!g || !R::IsLive(g) || R::NameStartsWith(R::NameOf(g), L"Default__")) continue;
            const int32_t off = R::FindPropertyOffset(R::ClassOf(g), L"unlockFunGunsInStory");
            if (off >= 0) *reinterpret_cast<bool*>(static_cast<char*>(g) + off) = true;
            UE_LOGI("[GUN] %s: the guns unlocked in story for the drill (field %d)", host ? "host" : "client", off >= 0 ? 1 : 0);
        }
    }
    static int s_step = 0;
    if (host && s_step == 0 && t >= 95000u) {
        s_step = 1;
        coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(1);
        void* const body = rp && rp->valid() ? rp->GetActor() : nullptr;
        ue_wrap::FVector at{};
        ue_wrap::FRotator rot{};
        if (!ue_wrap::object_index::ClassByName(L"npc_zombie_C"))
            ue_wrap::asset_load::LoadObjectByPath(L"/Game/objects/npc/npc_zombie.npc_zombie_C");
        if (body && E::TryGetActorLocation(body, at) && E::TryGetActorRotation(body, rot)) {
            const float yaw = rot.Yaw * 3.14159265f / 180.f;
            // A bolt or a fireball falls as it flies: the zombie closer for them.
            const std::string g = coop::config::ReadEnv("VOTVCOOP_GUN");
            const float ahead = (g == "crossbow" || g == "fireball") ? 350.f : 600.f;
            void* const z = coop::dev::spawn_npc::SpawnAt(L"npc_zombie_C",
                                                           ue_wrap::FVector{at.X + ahead * std::cos(yaw), at.Y + ahead * std::sin(yaw), at.Z});
            UE_LOGI("[GUN] host: a zombie spawned 6 m before slot 1: %p", z);
        }
    }
    static int s_shots = 0;
    static uint64_t s_nextShot = 0;
    if (!host && slot == 1) {
        if (s_step == 0 && t >= 98000u) {
            s_step = 1;
            // VOTVCOOP_GUN=shotgun|crossbow|fireball: that gun, else the pistol.
            const std::string g = coop::config::ReadEnv("VOTVCOOP_GUN");
            const wchar_t* row = g == "shotgun" ? L"fungun_shotgun" : g == "crossbow" ? L"fungun_crossbow"
                                 : g == "fireball" ? L"fungun_fireballgun" : L"fungun_pistol";
            const wchar_t* cls = g == "shotgun" ? L"prop_funGun_shotgun_C" : g == "crossbow" ? L"prop_funGun_crossbow_C"
                                 : g == "fireball" ? L"prop_funGun_fireballgun_C" : L"prop_funGun_pistol_C";
            UE_LOGI("[GUN] slot 1: %ls into its hand (ok=%d)", cls, coop::dev::drill_hand::TakeIntoHandNow(row, cls) ? 1 : 0);
        }
        if (s_step == 1 && t >= 100000u && s_shots < 12 && t >= s_nextShot) {
            s_nextShot = t + 600u;
            ++s_shots;
            void* gun = coop::hand_item::LocalHandActor();
            if (!gun) {
                const int32_t oh = R::FindPropertyOffset(R::ClassOf(me), L"holding_actor");
                void* const h = oh >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(me) + oh) : nullptr;
                gun = h && R::IsLive(h) ? h : nullptr;
            }
            void* const z = zombie();
            ue_wrap::FVector zat{}, eye{};
            if (s_shots <= 2)
                UE_LOGI("[GUN] slot 1: shot %d: hand %p (%ls), zombie %p", s_shots, gun,
                        gun ? R::ClassNameOf(gun).c_str() : L"-", z);
            if (gun && z && E::TryGetActorLocation(z, zat)) {
                ue_wrap::ParamFrame v(R::FindDispatchFunctionCached(R::ClassOf(gun), L"getView"));
                if (v.valid() && ue_wrap::Call(gun, v)) eye = v.Get<ue_wrap::FVector>(L"outLocation");
                const float dx = zat.X - eye.X, dy = zat.Y - eye.Y, dz = zat.Z + 40.f - eye.Z;
                ue_wrap::FRotator rot = E::GetControlRotation(E::GetController(me));
                rot.Yaw = std::atan2(dy, dx) * 180.f / 3.14159265f;
                rot.Pitch = std::atan2(dz, std::sqrt(dx * dx + dy * dy)) * 180.f / 3.14159265f;
                E::SetControlRotation(E::GetController(me), rot);
                const int32_t oa = R::FindPropertyOffset(R::ClassOf(gun), L"ammo_primary");
                const int32_t orl = R::FindPropertyOffset(R::ClassOf(gun), L"reload_primary");
                if (oa >= 0) *reinterpret_cast<int32_t*>(static_cast<char*>(gun) + oa) = 30;
                if (orl >= 0) *reinterpret_cast<float*>(static_cast<char*>(gun) + orl) = 0.f;
                // The left button, as a player fires: it names the player the gun's holder and damager, then fires.
                ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(gun), L"playerHandUse_LMB"));
                bool ran = f.valid() && f.Set<void*>(L"player", me) && ue_wrap::Call(gun, f);
                ue_wrap::ParamFrame up(R::FindDispatchFunctionCached(R::ClassOf(gun), L"playerHandRelease_LMB"));
                if (up.valid() && up.Set<void*>(L"player", me)) ue_wrap::Call(gun, up);
                if (s_shots <= 3) UE_LOGI("[GUN] slot 1: shot %d at the zombie (ran=%d)", s_shots, ran ? 1 : 0);
            }
        }
    }
    static uint64_t s_next = 0;
    if (t < 96000u || t > 130000u || t < s_next) return;
    s_next = t + 2000u;
    void* const z = zombie();
    const int32_t oh = z ? R::FindPropertyOffset(R::ClassOf(z), L"health") : -1;
    // The shots lane's own counters are its drill's (coop/dev/shots_drill); this probe reads the zombie's health alone.
    UE_LOGI("[GUN] %s t=%llu: zombie %p health %.1f", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u),
            z, oh >= 0 ? *reinterpret_cast<float*>(static_cast<char*>(z) + oh) : -1.f);
    if (host && t >= 125000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=flame: a client's flamethrower. HOST 95 s: three coals spawned 4 m before slot 1, along its
// facing. Slot 1: 98 s a flamethrower into its hand, 100 s its left button down, facing the coals 20 degrees down;
// 106 s up. Every peer, each 2 s from 40 s, so a late joiner logs while slot 1 fires (`[FLAME]`): the flame lane's
// counters, its copy of slot 1's flame active, the coals burning on it, and the fire-ask lane's lights (a client's asks
// sent, the host's lights performed).
bool FlameMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "flame";
    return v;
}

void FlameStep(bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const int slot = coop::players::Registry::Get().LocalPeerId();
    static int s_step = 0;
    if (host && s_step == 0 && t >= 95000u) {
        s_step = 1;
        coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(1);
        void* const body = rp && rp->valid() ? rp->GetActor() : nullptr;
        ue_wrap::FVector at{};
        ue_wrap::FRotator rot{};
        void* const cls = CR::ResolveClass(L"prop_coal_C", CR::AnyFamily(), CR::Load::Immediate).cls;
        if (body && cls && E::TryGetActorLocation(body, at) && E::TryGetActorRotation(body, rot)) {
            const float yaw = rot.Yaw * 3.14159265f / 180.f;
            int n = 0;
            for (int i = -1; i <= 1; ++i)
                n += E::SpawnActor(cls, ue_wrap::FVector{at.X + 400.f * std::cos(yaw) - 40.f * i * std::sin(yaw),
                                                         at.Y + 400.f * std::sin(yaw) + 40.f * i * std::cos(yaw), at.Z - 40.f})
                         ? 1 : 0;
            UE_LOGI("[FLAME] host: %d coals spawned 4 m before slot 1 (yaw %.0f)", n, rot.Yaw);
        }
    }
    if (!host && slot == 1) {
        auto lmb = [&](const wchar_t* fn) {
            void* const hand = coop::hand_item::LocalHandActor();
            ue_wrap::ParamFrame f(hand ? R::FindDispatchFunctionCached(R::ClassOf(hand), fn) : nullptr);
            if (!f.valid()) return false;
            f.Set<void*>(L"player", me);
            return ue_wrap::Call(hand, f);
        };
        if (s_step == 0 && t >= 98000u) {
            s_step = 1;
            UE_LOGI("[FLAME] slot 1: a flamethrower into its hand (ok=%d)",
                    coop::dev::drill_hand::TakeIntoHandNow(L"flamethrower", L"prop_flamethrower_C") ? 1 : 0);
        }
        if (s_step == 1 && t >= 100000u) {
            s_step = 2;
            ue_wrap::FRotator rot = E::GetControlRotation(E::GetController(me));
            rot.Pitch = -20.f;
            E::SetControlRotation(E::GetController(me), rot);
            UE_LOGI("[FLAME] slot 1: its left button down (ran=%d)", lmb(L"playerHandUse_LMB") ? 1 : 0);
        }
        if (s_step == 2 && t >= 106000u) {
            s_step = 3;
            UE_LOGI("[FLAME] slot 1: its left button up (ran=%d)", lmb(L"playerHandRelease_LMB") ? 1 : 0);
        }
    }
    static uint64_t s_next = 0;
    if (t < 40000u || t > 140000u || t < s_next) return;
    s_next = t + 2000u;
    bool active = false;
    if (void* const m = coop::hand_item::MirrorActorForSlot(1)) {
        const int32_t off = R::FindPropertyOffset(R::ClassOf(m), L"eff_flamethrower");
        void* const eff = off >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(m) + off) : nullptr;
        ue_wrap::ParamFrame f(eff ? R::FindDispatchFunctionCached(R::ClassOf(eff), L"IsActive") : nullptr);
        if (f.valid() && ue_wrap::Call(eff, f)) active = f.Get<bool>(L"ReturnValue");
    }
    int coals = 0, burning = 0;
    for (void* c : R::FindObjectsByClass(L"prop_coal_C")) {
        if (!c || !R::IsLive(c)) continue;
        ++coals;
        if (ue_wrap::prop::PropBurning(c)) ++burning;
    }
    const coop::prop_act_fire_ask::Counters fa = coop::prop_act_fire_ask::GetCounters();
    UE_LOGI("[FLAME] %s t=%llu: sent %u, shown %u, copies' rays refused %u; slot 1's flame here active %d; coals %d, burning "
            "%d; fire asks sent %u, lights performed %u",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), coop::flame_sync::Sent(),
            coop::flame_sync::Shown(), coop::flame_sync::RaysRefused(), active ? 1 : 0, coals, burning, fa.sent,
            fa.performed[0] + fa.performed[1] + fa.performed[2]);
    // Once this peer has seen slot 1's flame end, every prop burning within 20 m of its own player, by class and distance.
    static bool s_listed = false;
    void* const body1 = me;
    ue_wrap::FVector at1{};
    const bool ended = coop::flame_sync::Sent() >= 2 || coop::flame_sync::Shown() >= 2;
    if (!s_listed && ended && body1 && E::TryGetActorLocation(body1, at1)) {
        s_listed = true;
        struct Ctx { ue_wrap::FVector at; int n; } ctx{at1, 0};
        void* const base = ue_wrap::object_index::ClassByName(L"prop_C");
        ue_wrap::object_index::ForEachInstanceOfKind(base, [](void* c, void* o, int32_t) {
            auto* x = static_cast<Ctx*>(c);
            ue_wrap::FVector q{};
            if (!ue_wrap::prop::PropBurning(o) || !E::TryGetActorLocation(o, q)) return;
            const float d = std::sqrt((q.X - x->at.X) * (q.X - x->at.X) + (q.Y - x->at.Y) * (q.Y - x->at.Y) +
                                      (q.Z - x->at.Z) * (q.Z - x->at.Z));
            if (d > 2000.f) return;
            ++x->n;
            UE_LOGI("[FLAME] burning near this player: %ls at %.0f cm", R::ToString(R::NameOf(R::ClassOf(o))).c_str(), d);
        }, &ctx);
        UE_LOGI("[FLAME] %d props burning within 20 m of this player", ctx.n);
    }
    if (host && t >= 125000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=chive: a treasure chest and a bee box. HOST 40 s: a chest and a bee box spawned 2.5 m before
// it; 46 s a treasure key dropped onto the chest; 72 s its hive filled (full, as its honey rolls would). Slot 1: 55 s
// the chest opened (action 4), 60 s its gold taken (action 7), 65 s bees (`bhive`) into its hand and put in, 80 s an
// empty jar into its hand and the honey taken. Every peer, each 5 s from 35 s (`[CHIVE]`): the chest's key, lid and
// gold, the hive's bees, fullness and honey, and the points.
bool ChiveMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "chive";
    return v;
}

void ChiveStep(bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const int slot = coop::players::Registry::Get().LocalPeerId();
    auto nearest = [&](const wchar_t* cls) -> void* {
        ue_wrap::FVector mine{};
        E::TryGetActorLocation(me, mine);
        void* best = nullptr;
        float bd = 1e12f;
        for (void* o : R::FindObjectsByClass(cls)) {
            ue_wrap::FVector q{};
            if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
            const float d = (q.X - mine.X) * (q.X - mine.X) + (q.Y - mine.Y) * (q.Y - mine.Y);
            if (d < bd) { bd = d; best = o; }
        }
        return best;
    };
    auto flag = [](void* o, const wchar_t* n) {
        const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), n) : -1;
        return off >= 0 && *reinterpret_cast<bool*>(static_cast<char*>(o) + off);
    };
    auto setFlag = [](void* o, const wchar_t* n, bool v) {
        const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), n) : -1;
        if (off >= 0) *reinterpret_cast<bool*>(static_cast<char*>(o) + off) = v;
    };
    auto call = [&](void* o, const wchar_t* fn, int action) {
        ue_wrap::ParamFrame f(o ? R::FindDispatchFunctionCached(R::ClassOf(o), fn) : nullptr);
        if (!f.valid()) return false;
        f.Set<void*>(L"player", me);
        if (action >= 0) f.Set<uint8_t>(L"action", static_cast<uint8_t>(action));
        return ue_wrap::Call(o, f);
    };
    static ue_wrap::FVector s_chestAt{};
    static int s_step = 0;
    if (host) {
        if (s_step == 0 && t >= 40000u) {
            s_step = 1;
            ue_wrap::FVector at{};
            E::TryGetActorLocation(me, at);
            s_chestAt = {at.X + 250.f, at.Y + 120.f, at.Z};
            void* const cc = CR::ResolveClass(L"prop_treasureChest_C", CR::AnyFamily(), CR::Load::Immediate).cls;
            void* const hc = CR::ResolveClass(L"prop_beebox_C", CR::AnyFamily(), CR::Load::Immediate).cls;
            void* const c = cc ? E::SpawnActor(cc, s_chestAt) : nullptr;
            void* const h = hc ? E::SpawnActor(hc, ue_wrap::FVector{at.X + 250.f, at.Y - 120.f, at.Z}) : nullptr;
            UE_LOGI("[CHIVE] host: a chest %p and a bee box %p spawned", c, h);
        }
        if (s_step == 1 && t >= 46000u) {
            s_step = 2;
            void* const kc = CR::ResolveClass(L"prop_treasureKey_C", CR::AnyFamily(), CR::Load::Immediate).cls;
            void* const c = nearest(L"prop_treasureChest_C");
            ue_wrap::FVector ca{};
            if (c) E::TryGetActorLocation(c, ca);
            void* const k = kc && c ? E::SpawnActor(kc, ue_wrap::FVector{ca.X, ca.Y, ca.Z + 60.f}) : nullptr;
            // A spawned chest has no gold, and the key's fall may miss its sphere: the drill gives it both, as the key's
            // touch and the treasure's spawner would.
            setFlag(c, L"hasKey", true);
            setFlag(c, L"hasGold", true);
            ue_wrap::ParamFrame f(c ? R::FindDispatchFunctionCached(R::ClassOf(c), L"upd") : nullptr);
            if (f.valid()) ue_wrap::Call(c, f);
            UE_LOGI("[CHIVE] host: a key dropped onto the chest: %p; the chest given its key and gold", k);
        }
        if (s_step == 2 && t >= 72000u) {
            s_step = 3;
            void* const h = nearest(L"prop_beebox_C");
            setFlag(h, L"full", true);
            ue_wrap::ParamFrame f(h ? R::FindDispatchFunctionCached(R::ClassOf(h), L"upd") : nullptr);
            if (f.valid()) ue_wrap::Call(h, f);
            UE_LOGI("[CHIVE] host: its hive filled for the drill");
        }
    } else if (slot == 1) {
        void* const c = nearest(L"prop_treasureChest_C");
        void* const h = nearest(L"prop_beebox_C");
        if (s_step == 0 && t >= 55000u) { s_step = 1; UE_LOGI("[CHIVE] slot 1: opens the chest (ran=%d)", call(c, L"actionOptionIndex", 4) ? 1 : 0); }
        if (s_step == 1 && t >= 60000u) { s_step = 2; UE_LOGI("[CHIVE] slot 1: takes the gold (ran=%d)", call(c, L"actionOptionIndex", 7) ? 1 : 0); }
        if (s_step == 2 && t >= 65000u) {
            s_step = 3;
            const bool held = coop::dev::drill_hand::TakeIntoHandNow(L"bhive", L"prop_C");
            UE_LOGI("[CHIVE] slot 1: bees into its hand (ok=%d) and put in (ran=%d)", held ? 1 : 0, call(h, L"playerUsedOn", -1) ? 1 : 0);
        }
        if (s_step == 3 && t >= 80000u) {
            s_step = 4;
            const bool held = coop::dev::drill_hand::TakeIntoHandNow(L"cleanjar", L"prop_cleanjar_C");
            UE_LOGI("[CHIVE] slot 1: an empty jar into its hand (ok=%d) and the honey taken (ran=%d)", held ? 1 : 0,
                    call(h, L"playerUsedOn", -1) ? 1 : 0);
        }
    }
    static uint64_t s_next = 0;
    if (t < 35000u || t > 110000u || t < s_next) return;
    s_next = t + 5000u;
    void* const c = nearest(L"prop_treasureChest_C");
    void* const h = nearest(L"prop_beebox_C");
    int32_t points = -1;
    ue_wrap::economy::ReadPoints(&points);
    const int32_t ho = h ? R::FindPropertyOffset(R::ClassOf(h), L"honey") : -1;
    int swarms = 0;
    for (void* w : R::FindObjectsByClass(L"waspSwarm_C")) swarms += w && R::IsLive(w) && !R::NameStartsWith(R::NameOf(w), L"Default__");
    UE_LOGI("[CHIVE] %s t=%llu: chest key %d open %d gold %d; hive bees %d full %d honey %d; points %d; wasp swarms %d",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), flag(c, L"hasKey") ? 1 : 0,
            flag(c, L"opened") ? 1 : 0, flag(c, L"hasGold") ? 1 : 0, flag(h, L"hasBees") ? 1 : 0, flag(h, L"full") ? 1 : 0,
            ho >= 0 ? *reinterpret_cast<int32_t*>(static_cast<char*>(h) + ho) : -1, points, swarms);
    if (host && t >= 105000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=vend: a vending machine. HOST 40 s: slot 1 set 1.5 m before the vending machine nearest the
// host. Every peer, 45 s: its copy powered (the drill's own, so the cord does not matter). Slot 1: 50 s and 56 s a coin
// (pmoney_c_5) into its hand and put in (playerUsedOn); 63 s the first item it can afford bought (action 4, looking at
// it); 75 s its change asked (action 7). Every peer, each 5 s from 35 s (`[VEND]`): the machine's balance, its stock
// summed, and the props within 3 m of its coin and item spots.
bool VendMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "vend";
    return v;
}

void VendStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const int slot = coop::players::Registry::Get().LocalPeerId();
    ue_wrap::FVector mine{};
    E::TryGetActorLocation(me, mine);
    static void* s_m = nullptr;
    if (!s_m || !R::IsLive(s_m)) {
        s_m = nullptr;
        float best = 1e12f;
        // VOTVCOOP_VEND_CLASS=soda: only the soda machine.
        static const bool s_soda = coop::config::ReadEnv("VOTVCOOP_VEND_CLASS") == "soda";
        for (const wchar_t* cls : {L"prop_vending_C", L"prop_vending_soda_C"})
            for (void* o : s_soda && cls[13] != L's' ? std::vector<void*>{} : R::FindObjectsByClass(cls)) {
                ue_wrap::FVector q{};
                if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
                const float d = (q.X - mine.X) * (q.X - mine.X) + (q.Y - mine.Y) * (q.Y - mine.Y);
                if (d < best) { best = d; s_m = o; }
            }
    }
    void* const m = s_m;
    if (!m) return;
    auto field = [](void* o, const wchar_t* n) -> char* {
        const int32_t off = R::FindPropertyOffset(R::ClassOf(o), n);
        return off >= 0 ? static_cast<char*>(o) + off : nullptr;
    };
    struct IArr { int32_t* data; int32_t num, max; };
    struct NArr { R::FName* data; int32_t num, max; };
    auto call = [&](const wchar_t* fn, uint8_t action, void* hold, const R::FName* name) {
        ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(m), fn));
        if (!f.valid()) return false;
        f.Set<void*>(L"player", me);
        if (hold) f.Set<void*>(L"holdObject", hold);
        if (name) f.Set<R::FName>(L"holdPropName", *name);
        if (f.ParamOffset(L"action") >= 0) f.Set<uint8_t>(L"action", action);
        return ue_wrap::Call(m, f);
    };
    static int s_step = 0;
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        ue_wrap::FRotator rot{};
        E::TryGetActorLocation(m, at);
        // Out from the machine toward its item tray (`spawn`, on its front), 1.5 m, facing it.
        void* const tray = field(m, L"spawn") ? *reinterpret_cast<void**>(field(m, L"spawn")) : nullptr;
        ue_wrap::FVector tr{};
        float dx = 1.f, dy = 0.f;
        if (tray && ue_wrap::engine::TryGetComponentLocation(tray, tr)) {
            dx = tr.X - at.X;
            dy = tr.Y - at.Y;
            const float len = std::sqrt(dx * dx + dy * dy);
            if (len > 1.f) { dx /= len; dy /= len; } else { dx = 1.f; dy = 0.f; }
        }
        const ue_wrap::FVector to{at.X + 150.f * dx, at.Y + 150.f * dy, at.Z + 90.f};
        rot.Yaw = std::atan2(-dy, -dx) * 180.f / 3.14159265f;
        const bool ok = coop::teleport_client::OrderToPose(session, 1, to, ue_wrap::FRotator{0.f, rot.Yaw, 0.f});
        UE_LOGI("[VEND] host: slot 1 set before the vending machine %p at (%.0f,%.0f,%.0f) (ok=%d)", m, at.X, at.Y, at.Z, ok ? 1 : 0);
    }
    static bool s_powered = false;
    if (!s_powered && t >= 45000u) {
        s_powered = true;
        if (char* pw = field(m, L"powered")) *reinterpret_cast<bool*>(pw) = true;
        UE_LOGI("[VEND] %s: its vending machine copy powered for the drill", host ? "host" : "client");
    }
    if (!host && slot == 1) {
        auto coin = [&](const char* when) {
            bool ok = coop::dev::drill_hand::TakeIntoHandNow(L"pmoney_c_5", L"prop_physmoney_s_C");
            if (!ok) ok = coop::dev::drill_hand::TakeIntoHandNow(L"pmoney_c_5", L"prop_physmoney_C");
            void* const hand = coop::hand_item::LocalHandActor();
            const R::FName n = ue_wrap::fname_utils::StringToFName(L"pmoney_c_5");
            const bool ran = hand && call(L"playerUsedOn", 0, hand, &n);
            UE_LOGI("[VEND] slot 1: %s coin into its hand (ok=%d) and put in (ran=%d)", when, ok ? 1 : 0, ran ? 1 : 0);
        };
        if (s_step == 0 && t >= 50000u) { s_step = 1; coin("a first"); }
        if (s_step == 1 && t >= 56000u) { s_step = 10; coin("a second"); }
        if (s_step == 10 && t >= 60000u) { s_step = 2; coin("a third"); }
        if (s_step == 2 && t >= 66000u) {
            s_step = 3;
            NArr* const items = reinterpret_cast<NArr*>(field(m, L"retarget_items"));
            IArr* const amt = reinterpret_cast<IArr*>(field(m, L"retarget_amounts"));
            IArr* const pr = reinterpret_cast<IArr*>(field(m, L"retarget_prices"));
            const int32_t bal = field(m, L"balance") ? *reinterpret_cast<int32_t*>(field(m, L"balance")) : 0;
            int pick = -1;
            for (int i = 0; items && amt && pr && i < items->num && i < amt->num && i < pr->num; ++i)
                if (amt->data[i] > 0 && pr->data[i] <= bal) { pick = i; break; }
            if (pick >= 0) {
                *reinterpret_cast<bool*>(field(m, L"lookAtButtons")) = true;
                *reinterpret_cast<R::FName*>(field(m, L"lookAtItem")) = items->data[pick];
            }
            UE_LOGI("[VEND] slot 1: buys '%ls' (price %d, balance %d) (ran=%d)",
                    pick >= 0 ? R::ToString(items->data[pick]).c_str() : L"nothing", pick >= 0 ? pr->data[pick] : 0, bal,
                    pick >= 0 && call(L"actionOptionIndex", 4, nullptr, nullptr) ? 1 : 0);
        }
        if (s_step == 3 && t >= 75000u) {
            s_step = 4;
            UE_LOGI("[VEND] slot 1: asks its change (ran=%d)", call(L"actionOptionIndex", 7, nullptr, nullptr) ? 1 : 0);
        }
    }
    static uint64_t s_next = 0;
    if (t < 35000u || t > 110000u || t < s_next) return;
    s_next = t + 5000u;
    const int32_t bal = field(m, L"balance") ? *reinterpret_cast<int32_t*>(field(m, L"balance")) : -1;
    IArr* const amt = reinterpret_cast<IArr*>(field(m, L"retarget_amounts"));
    int stock = 0;
    for (int i = 0; amt && amt->data && i < amt->num; ++i) stock += amt->data[i];
    ue_wrap::FVector at{};
    E::TryGetActorLocation(m, at);
    int foods = 0, coins = 0;
    for (const wchar_t* cls : {L"prop_physmoney_s_C", L"prop_physmoney_C"})
        for (void* o : R::FindObjectsByClass(cls)) {
            ue_wrap::FVector q{};
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") && E::TryGetActorLocation(o, q) &&
                (q.X - at.X) * (q.X - at.X) + (q.Y - at.Y) * (q.Y - at.Y) < 300.f * 300.f)
                ++coins;
        }
    for (void* o : R::FindObjectsByClass(L"prop_food_C")) {
        ue_wrap::FVector q{};
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") && E::TryGetActorLocation(o, q) &&
            (q.X - at.X) * (q.X - at.X) + (q.Y - at.Y) * (q.Y - at.Y) < 300.f * 300.f)
            ++foods;
    }
    UE_LOGI("[VEND] %s t=%llu: machine %p balance %d, stock %d; within 3 m: coins %d, foods %d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), m, bal, stock, coins, foods);
    if (host && t >= 105000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=mblood: a body's blood. HOST 40 s: a fallingBody_C dropped from 15 m, 3 m before the host; it
// stains the ground where it lands. Every peer, each 5 s from 35 s (`[MBLOOD]`): the blood marks (grime_blood2_C) within
// 20 m of that spot, which the host names to the clients at 38 s.
bool MbloodMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "mblood";
    return v;
}

void MbloodStep(bool host, uint64_t t) {
    static ue_wrap::FVector s_spot{};
    static bool s_have = false;
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    if (!s_have) {
        // Every peer counts around the host's body (a client's copy of it) at 38 s.
        void* body = host ? me : nullptr;
        if (!host) {
            coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(0);
            body = rp && rp->valid() ? rp->GetActor() : nullptr;
        }
        if (t >= 38000u && body && E::TryGetActorLocation(body, s_spot)) s_have = true;
    }
    static bool s_dropped = false;
    if (host && s_have && !s_dropped && t >= 40000u) {
        s_dropped = true;
        void* const cls = CR::ResolveClass(L"fallingBody_C", CR::AnyFamily(), CR::Load::Immediate).cls;
        void* const b = cls ? E::SpawnActor(cls, ue_wrap::FVector{s_spot.X + 300.f, s_spot.Y, s_spot.Z + 1500.f}) : nullptr;
        UE_LOGI("[MBLOOD] host: a falling body dropped from 15 m: %p", b);
    }
    static uint64_t s_next = 0;
    if (!s_have || t < 35000u || t > 120000u || t < s_next) return;
    s_next = t + 5000u;
    int n = 0;
    for (void* d : R::FindObjectsByClass(L"grime_blood2_C")) {
        ue_wrap::FVector q{};
        if (!d || !R::IsLive(d) || R::NameStartsWith(R::NameOf(d), L"Default__") || !E::TryGetActorLocation(d, q)) continue;
        if ((q.X - s_spot.X) * (q.X - s_spot.X) + (q.Y - s_spot.Y) * (q.Y - s_spot.Y) <= 2000.f * 2000.f) ++n;
    }
    UE_LOGI("[MBLOOD] %s t=%llu: %d blood mark(s) within 20 m", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), n);
    if (host && t >= 100000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=kcam (with the kerfur convert drill, which turns slot 1's Omega off and on): each 5 s from
// 35 s every peer logs the gamemode's allSecurityCameras, each entry's class and the actor it hangs off, and every live
// camera on an Omega that the list lacks (`[KCAM]`).
bool KcamMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "kcam";
    return v;
}

void KcamStep(bool host, uint64_t t) {
    static uint64_t s_next = 0;
    if (t < 35000u || t > 175000u || t < s_next) return;
    s_next = t + 5000u;
    void* gm = nullptr;
    for (void* g : R::FindObjectsByClass(L"mainGamemode_C"))
        if (g && R::IsLive(g) && !R::NameStartsWith(R::NameOf(g), L"Default__")) gm = g;
    const int32_t off = gm ? R::FindPropertyOffset(R::ClassOf(gm), L"allSecurityCameras") : -1;
    if (off < 0) {
        UE_LOGI("[KCAM] %s t=%llu: no gamemode list", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u));
        return;
    }
    struct Arr { void** data; int32_t num, max; };
    const Arr a = *reinterpret_cast<const Arr*>(static_cast<char*>(gm) + off);
    UE_LOGI("[KCAM] %s t=%llu: allSecurityCameras %d", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u),
            a.num);
    std::vector<void*> listed;
    for (int32_t i = 0; a.data && i < a.num && i < 64; ++i) {
        void* const c = a.data[i];
        listed.push_back(c);
        void* const parent = c && R::IsLive(c) ? E::ParentActorOf(c) : nullptr;
        const int32_t oa = c && R::IsLive(c) ? R::FindPropertyOffset(R::ClassOf(c), L"active") : -1;
        const int32_t on = c && R::IsLive(c) ? R::FindPropertyOffset(R::ClassOf(c), L"cameraName") : -1;
        const bool act = oa >= 0 && *reinterpret_cast<const bool*>(static_cast<char*>(c) + oa);
        const std::wstring nm = on >= 0 ? ue_wrap::field_io::ReadFStringAt(static_cast<const uint8_t*>(c), on) : L"?";
        UE_LOGI("[KCAM]   %d: %p %ls on %ls %p, active %d, name '%ls'", i, c,
                c && R::IsLive(c) ? R::ClassNameOf(c).c_str() : L"(dead)", parent ? R::ClassNameOf(parent).c_str() : L"-",
                parent, act ? 1 : 0, nm.c_str());
    }
    for (void* c : R::FindObjectsByClass(L"prop_camera_good_C")) {
        if (!c || !R::IsLive(c) || R::NameStartsWith(R::NameOf(c), L"Default__")) continue;
        void* const parent = E::ParentActorOf(c);
        if (!parent || R::ClassNameOf(parent).rfind(L"kerfurOmega", 0) != 0) continue;
        if (std::find(listed.begin(), listed.end(), c) != listed.end()) continue;
        UE_LOGI("[KCAM]   NOT LISTED: the camera %p on %ls %p", c, R::ClassNameOf(parent).c_str(), parent);
    }
    if (host && t >= 170000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=kreports: an Omega's get-reports and its disc. HOST 40 s: an Omega spawned. HOST 50 s: a red
// disc into its hand and its own get_reports on the Omega. CLIENT slot 1, 115 s: the same with its own disc, on its
// copy (the seat asks the host). Every peer counts the Omega's doTask, move and its montage's completion (each spends
// one of the disc's read-writes), and each 3 s logs the nearest Omega's state, disc and done dishes (`[KREP]`).
bool KrepMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "kreports";
    return v;
}


int32_t KrepArrayNum(void* o, const wchar_t* name) {
    const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), name) : -1;
    return off >= 0 ? *reinterpret_cast<const int32_t*>(static_cast<char*>(o) + off + sizeof(void*)) : -1;
}

void KrepLog(const char* what, void* o) {
    UE_LOGI("[KREP] %s on %p: state %u, hasFloppy %d, readWrites %d, data %d, done dishes %d", what, o,
            static_cast<unsigned>(KrepField<uint8_t>(o, L"state")), KrepField<bool>(o, L"hasFloppy") ? 1 : 0,
            KrepField<int32_t>(o, L"floppyReadwrites"), KrepArrayNum(o, L"floppyData"), KrepArrayNum(o, L"doneDishes"));
}

}  // namespace coop::dev::entity_probe::detail
