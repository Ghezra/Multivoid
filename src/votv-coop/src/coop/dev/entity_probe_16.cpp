// src/coop/dev/entity_probe_16.cpp -- part 16 of 19 of entity_probe (see coop/dev/entity_probe.h); its arms are told where
// each is defined. TEST-ONLY.

#include "entity_probe_detail.h"   // co-located private header

namespace coop::dev::entity_probe::detail {

void RemoteStep(coop::net::Session& session, bool host, uint64_t t) {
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
        UE_LOGI("[REMOTE] host: laid a desk lamp (ok=%d)", SpawnStamped(L"prop_deskLamp_C", spot()) ? 1 : 0);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_base.X + 1300.f, s_base.Y, s_base.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid())
            if (E::TryGetActorLocation(hp->GetActor(), s_base)) s_have = Tools2NearestOf(L"prop_deskLamp_C", spot(), 200.f) != nullptr;
    if (!s_have) return;
    void* const lamp = Tools2NearestOf(L"prop_deskLamp_C", spot(), 200.f);
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        if (s_did == 0 && t >= 66000u) {
            s_did = 1;
            const std::wstring row = RowOfClass(L"prop_tvremote_C");
            UE_LOGI("[REMOTE] slot 1: a TV remote into its hand (ok=%d)",
                    !row.empty() && coop::dev::drill_hand::TakeIntoHandNow(row.c_str(), L"prop_tvremote_C") ? 1 : 0);
        }
        void* const rem = coop::hand_item::LocalHandActor();
        if (s_did == 1 && t >= 68000u) {
            s_did = 2;
            const int32_t uo = rem ? R::FindPropertyOffset(R::ClassOf(rem), L"objectUse") : -1;
            const int32_t ut = rem ? R::FindPropertyOffset(R::ClassOf(rem), L"useType") : -1;
            if (uo >= 0) *reinterpret_cast<void**>(static_cast<char*>(rem) + uo) = lamp;
            if (ut >= 0) *(static_cast<uint8_t*>(rem) + ut) = 1;   // its second use, action 5: the lamp's switch
            UE_LOGI("[REMOTE] slot 1: its remote linked to the lamp (ok=%d)", uo >= 0 && ut >= 0 && lamp ? 1 : 0);
        }
        if (s_did == 2 && t >= 70000u) {
            s_did = 3;
            UE_LOGI("[REMOTE] slot 1: its right use (ran=%d)", CallPlayer(rem, L"playerHandUse_RMB", me) ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 96000u || t < s_report) return;
    s_report = t + 3000u;
    const int32_t ao = lamp ? R::FindPropertyOffset(R::ClassOf(lamp), L"active") : -1;
    UE_LOGI("[REMOTE] %s t=%llu: lamp on %d", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u),
            ao >= 0 ? static_cast<int>(*(static_cast<const uint8_t*>(lamp) + ao)) : -1);
    if (host && t >= 92000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=shotguns: a kavotia gun's and an Igetis gun's shot. HOST 60 s: slot 1 sent 1.5 m before it. Slot 1:
// 66 s a kavotia gun into its hand, 68 s its fire; 74 s an Igetis gun into its hand, 76 s its fire; 80 s a doohickey gun,
// 82 s its fire. Every peer, each 1 s from 62 s (`[SHOTGUNS]`): the kavotia and tentacle-ball shots it holds.
bool ShotgunsMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "shotguns";
    return v;
}

void ShotgunsStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    if (host) {
        static bool s_sent = false;
        ue_wrap::FVector at{};
        if (!s_sent && t >= 60000u && E::TryGetActorLocation(me, at)) {
            s_sent = true;
            coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 150.f, at.Y, at.Z + 20.f}, ue_wrap::FRotator{});
        }
    }
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        const auto take = [&](const wchar_t* cls) {
            const std::wstring row = RowOfClass(cls);
            return !row.empty() && coop::dev::drill_hand::TakeIntoHandNow(row.c_str(), cls);
        };
        const auto fire = [&]() {
            void* const gun = coop::hand_item::LocalHandActor();
            void* const fn = gun ? R::FindDispatchFunctionCached(R::ClassOf(gun), L"fireBulletPrimary") : nullptr;
            ue_wrap::ParamFrame f(fn);
            return fn && f.valid() && ue_wrap::Call(gun, f);
        };
        static const uint64_t kAt[] = {66000u, 68000u, 74000u, 76000u, 80000u, 82000u};
        if (s_did == 0 && t >= 65000u)   // a story save keeps fun guns locked, and the hand drops a locked one
            for (void* g : R::FindObjectsByClass(L"mainGamemode_C")) {
                const int32_t off = g && R::IsLive(g) ? R::FindPropertyOffset(R::ClassOf(g), L"unlockFunGunsInStory") : -1;
                if (off >= 0 && !R::NameStartsWith(R::NameOf(g), L"Default__")) *reinterpret_cast<bool*>(static_cast<char*>(g) + off) = true;
            }
        if (s_did < 6 && t >= kAt[s_did]) {
            const int k = s_did++;
            if (k == 4) UE_LOGI("[SHOTGUNS] slot 1: a doohickey gun into its hand (ok=%d)", take(L"prop_funGun_doohickey_C") ? 1 : 0);
            if (k == 5) UE_LOGI("[SHOTGUNS] slot 1: its fire (ran=%d)", fire() ? 1 : 0);
            if (k == 0) UE_LOGI("[SHOTGUNS] slot 1: a kavotia gun into its hand (ok=%d)", take(L"prop_funGun_kavotia_C") ? 1 : 0);
            if (k == 2) UE_LOGI("[SHOTGUNS] slot 1: an Igetis gun into its hand (ok=%d)", take(L"prop_funGun_igetis_C") ? 1 : 0);
            if (k == 1 || k == 3) UE_LOGI("[SHOTGUNS] slot 1: its fire (ran=%d)", fire() ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 90000u || t < s_report) return;
    s_report = t + 1000u;
    const auto count = [](const wchar_t* cls) {
        int n = 0;
        for (void* o : R::FindObjectsByClass(cls)) n += o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__");
        return n;
    };
    UE_LOGI("[SHOTGUNS] %s t=%llu: kavotia shots %d | tentacle balls %d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), count(L"kavotiaShot_C"), count(L"tentacleBallShot_C"));
    if (host && t >= 86000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=sonic: a sonic gun's blast. HOST 60 s: three boxes 2 m before it, 0.5 m apart, slot 1 sent 1 m
// behind it facing them. Slot 1: 66 s a sonic gun into its hand, 68 s its blast. Every peer, each 1 s from 62 s (`[SONIC]`):
// the boxes' mean distance from where they were laid.
bool SonicMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "sonic";
    return v;
}

void SonicStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    const auto spot = [&](int k) { return ue_wrap::FVector{s_base.X + 200.f, s_base.Y + 50.f * static_cast<float>(k - 1), s_base.Z + 30.f}; };
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        E::TryGetActorLocation(me, s_base);
        s_have = true;
        int n = 0;
        for (int k = 0; k < 3; ++k) n += SpawnStamped(L"prop_box_C", spot(k)) ? 1 : 0;
        UE_LOGI("[SONIC] host: laid %d boxes", n);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_base.X + 100.f, s_base.Y, s_base.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid())
            if (E::TryGetActorLocation(hp->GetActor(), s_base)) s_have = Tools2NearestOf(L"prop_box_C", spot(1), 100.f) != nullptr;
    if (!s_have) return;
    static void* s_box[3] = {};
    static ue_wrap::FVector s_at[3] = {};
    for (int k = 0; k < 3; ++k)
        if (!s_box[k] && (s_box[k] = Tools2NearestOf(L"prop_box_C", spot(k), 40.f)) != nullptr) E::TryGetActorLocation(s_box[k], s_at[k]);
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        if (s_did == 0 && t >= 66000u) {
            s_did = 1;
            const std::wstring row = RowOfClass(L"prop_sonicGun_C");
            UE_LOGI("[SONIC] slot 1: a sonic gun into its hand (ok=%d)",
                    !row.empty() && coop::dev::drill_hand::TakeIntoHandNow(row.c_str(), L"prop_sonicGun_C") ? 1 : 0);
        }
        if (s_did == 1 && t >= 68000u) {
            s_did = 2;
            UE_LOGI("[SONIC] slot 1: its blast (ran=%d)", CallPlayer(coop::hand_item::LocalHandActor(), L"playerHandUse_LMB", me) ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 84000u || t < s_report) return;
    s_report = t + 1000u;
    float sum = 0.f;
    int n = 0;
    for (int k = 0; k < 3; ++k) {
        ue_wrap::FVector q{};
        if (!s_box[k] || !R::IsLive(s_box[k]) || !E::TryGetActorLocation(s_box[k], q)) continue;
        sum += std::sqrt((q.X - s_at[k].X) * (q.X - s_at[k].X) + (q.Y - s_at[k].Y) * (q.Y - s_at[k].Y) + (q.Z - s_at[k].Z) * (q.Z - s_at[k].Z));
        ++n;
    }
    UE_LOGI("[SONIC] %s t=%llu: boxes %d moved %.0f cm on average", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), n,
            n ? sum / static_cast<float>(n) : 0.f);
    if (host && t >= 80000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=discs: a disc box's take and put. HOST 60 s: a disc box 3 m before it, slot 1 sent 1.5 m before it.
// Slot 1: 66 s its take (action 7); 72 s a USB stick into its hand, 74 s its put (playerUsedOn); 80 s its take again. Every
// peer, each 2 s from 62 s (`[DISCS]`): the box's list.
bool DiscsMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "discs";
    return v;
}

void DiscsStep(coop::net::Session& session, bool host, uint64_t t) {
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
        UE_LOGI("[DISCS] host: laid a disc box (ok=%d)", SpawnStamped(L"prop_discBox_C", spot()) ? 1 : 0);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_base.X + 150.f, s_base.Y, s_base.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid())
            if (E::TryGetActorLocation(hp->GetActor(), s_base)) s_have = Tools2NearestOf(L"prop_discBox_C", spot(), 200.f) != nullptr;
    if (!s_have) return;
    void* const box = Tools2NearestOf(L"prop_discBox_C", spot(), 200.f);
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        if (s_did == 0 && t >= 66000u) {
            s_did = 1;
            UE_LOGI("[DISCS] slot 1: its take (ran=%d)",
                    box && ue_wrap::prop_use::CallActionOptionIndex(box, me, nullptr, {}, 7, nullptr) ? 1 : 0);
        }
        if (s_did == 1 && t >= 72000u) {
            s_did = 2;
            const std::wstring row = RowOfClass(L"prop_usb_C");
            UE_LOGI("[DISCS] slot 1: a USB stick into its hand (ok=%d)",
                    !row.empty() && coop::dev::drill_hand::TakeIntoHandNow(row.c_str(), L"prop_usb_C") ? 1 : 0);
        }
        if (s_did == 2 && t >= 74000u) {
            s_did = 3;
            ue_wrap::FVector at{};
            E::TryGetActorLocation(box, at);
            UE_LOGI("[DISCS] slot 1: its put (ran=%d)",
                    box && ue_wrap::prop_use::CallPlayerUsedOn(box, me, E::RootComponentOf(box), at, nullptr,
                                                               coop::hand_item::LocalHandActor(), R::FName{}) ? 1 : 0);
        }
        if (s_did == 3 && t >= 80000u) {
            s_did = 4;
            UE_LOGI("[DISCS] slot 1: its second take (ran=%d)",
                    box && ue_wrap::prop_use::CallActionOptionIndex(box, me, nullptr, {}, 7, nullptr) ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 92000u || t < s_report) return;
    s_report = t + 2000u;
    const int32_t off = box ? R::FindPropertyOffset(R::ClassOf(box), L"discs") : -1;
    std::string list;
    if (off >= 0) {
        const auto* a = reinterpret_cast<const int32_t* const*>(static_cast<const char*>(box) + off);
        const int32_t num = *reinterpret_cast<const int32_t*>(static_cast<const char*>(box) + off + 8);
        for (int32_t i = 0; i < num && i < 24; ++i) list += static_cast<char>('0' + (*a)[i]);
    }
    UE_LOGI("[DISCS] %s t=%llu: discs [%s]", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), list.c_str());
    if (host && t >= 88000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=dart: a dart thrown into the floor sticks. HOST 60 s: slot 1 sent 1 m before it. Slot 1: 66 s a dart
// into its hand, 68 s its look 60 degrees down, 69 s its throw. Every peer, each 2 s from 62 s (`[DART]`): the nearest
// dart's place and rotation.
bool DartMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "dart";
    return v;
}

void DartStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    if (host && !s_have && t >= 60000u) {
        E::TryGetActorLocation(me, s_base);
        s_have = true;
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_base.X + 100.f, s_base.Y, s_base.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid())
            s_have = E::TryGetActorLocation(hp->GetActor(), s_base);
    if (!s_have) return;
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        if (s_did == 0 && t >= 66000u) {
            s_did = 1;
            const std::wstring row = RowOfClass(L"prop_dart_C");
            UE_LOGI("[DART] slot 1: a dart into its hand (ok=%d)",
                    !row.empty() && coop::dev::drill_hand::TakeIntoHandNow(row.c_str(), L"prop_dart_C") ? 1 : 0);
        }
        if (s_did == 1 && t >= 68000u) {
            s_did = 2;
            E::SetControlRotation(E::GetController(me), ue_wrap::FRotator{-60.f, 0.f, 0.f});
            UE_LOGI("[DART] slot 1: its look 60 degrees down");
        }
        if (s_did == 2 && t >= 69000u) {
            s_did = 3;
            UE_LOGI("[DART] slot 1: its throw (ran=%d)", coop::dev::drive_drill_verbs::Throw(me) ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 96000u || t < s_report) return;
    s_report = t + 2000u;
    void* const dart = Tools2NearestOf(L"prop_dart_C", s_base, 1500.f);
    ue_wrap::FVector at{};
    ue_wrap::FRotator rot{};
    const bool ok = dart && E::TryGetActorLocation(dart, at) && E::TryGetActorRotation(dart, rot);
    UE_LOGI("[DART] %s t=%llu: dart %d at (%.0f, %.0f, %.0f) rot (%.0f, %.0f, %.0f) physics %d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), ok ? 1 : 0, at.X, at.Y, at.Z, rot.Pitch, rot.Yaw, rot.Roll,
            dart && E::IsActorRootSimulatingPhysics(dart) ? 1 : 0);
    if (host && t >= 92000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=evilerie: a held evil Erie hold's 100th hit drags it off. HOST 60 s: slot 1 sent 1 m before it. Slot
// 1: 66 s an evil Erie hold into its hand, 68 s its count set to 99 and a hit with it (playerHitWith). Every peer, each 2 s
// from 62 s (`[EVIL]`): the dragged Eries.
bool EvilErieMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "evilerie";
    return v;
}

void EvilErieStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    if (host) {
        static bool s_sent = false;
        ue_wrap::FVector at{};
        if (!s_sent && t >= 60000u && E::TryGetActorLocation(me, at)) {
            s_sent = true;
            coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 100.f, at.Y, at.Z + 20.f}, ue_wrap::FRotator{});
        }
    }
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        if (s_did == 0 && t >= 66000u) {
            s_did = 1;
            const std::wstring row = RowOfClass(L"prop_erieHold_evil_C");
            UE_LOGI("[EVIL] slot 1: an evil Erie hold into its hand (ok=%d)",
                    !row.empty() && coop::dev::drill_hand::TakeIntoHandNow(row.c_str(), L"prop_erieHold_evil_C") ? 1 : 0);
        }
        if (s_did == 1 && t >= 68000u) {
            s_did = 2;
            void* const hold = coop::hand_item::LocalHandActor();
            const int32_t off = hold ? R::FindPropertyOffset(R::ClassOf(hold), L"bonks") : -1;
            if (off >= 0) *reinterpret_cast<int32_t*>(static_cast<char*>(hold) + off) = 99;
            ue_wrap::FVector at{};
            E::TryGetActorLocation(me, at);
            void* const fn = hold ? R::FindDispatchFunctionCached(R::ClassOf(hold), L"playerHitWith") : nullptr;
            ue_wrap::ParamFrame f(fn);
            const bool ran = fn && f.valid() && ue_wrap::hit_result::Write(f, L"hit", me, E::RootComponentOf(me), at) &&
                             f.Set<void*>(L"player", me) && ue_wrap::Call(hold, f);
            UE_LOGI("[EVIL] slot 1: its count set to 99 (ok=%d) and its hit (ran=%d)", off >= 0 ? 1 : 0, ran ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 92000u || t < s_report) return;
    s_report = t + 2000u;
    int drags = 0;
    for (void* d : R::FindObjectsByClass(L"erieDrag_C")) drags += d && R::IsLive(d) && !R::NameStartsWith(R::NameOf(d), L"Default__");
    UE_LOGI("[EVIL] %s t=%llu: dragged Eries %d", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), drags);
    if (host && t >= 88000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=bunny: a bunny egg eaten by a client starts the angry bunny. HOST 60 s: a bunny egg 2 m before it,
// slot 1 sent 1 m before it. Slot 1: 66 s to 72 s its four bites of the egg (action 4). Every peer, each 2 s from 62 s
// (`[BUNNY]`): the eggs there, the bunny spawners and the angry bunnies.
bool BunnyMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "bunny";
    return v;
}

void BunnyStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    const auto spot = [&]() { return ue_wrap::FVector{s_base.X + 200.f, s_base.Y, s_base.Z + 30.f}; };
    if (host && !s_have && t >= 60000u) {
        E::TryGetActorLocation(me, s_base);
        s_have = true;
        UE_LOGI("[BUNNY] host: laid a bunny egg (ok=%d)", SpawnStamped(L"prop_easteregg_bunnyOwn_C", spot()) ? 1 : 0);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_base.X + 100.f, s_base.Y, s_base.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid())
            if (E::TryGetActorLocation(hp->GetActor(), s_base)) s_have = Tools2NearestOf(L"prop_easteregg_bunnyOwn_C", spot(), 200.f) != nullptr;
    if (!s_have) return;
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        if (s_did < 4 && t >= 66000u + 2000u * static_cast<uint64_t>(s_did)) {
            ++s_did;
            ue_wrap::vitals::Write(ue_wrap::vitals::Field::Food, 40.f);   // hungry enough to bite (the rig keeps it at 100)
            void* const egg = Tools2NearestOf(L"prop_easteregg_bunnyOwn_C", spot(), 200.f);
            UE_LOGI("[BUNNY] slot 1: its bite of the egg (ran=%d)",
                    egg && ue_wrap::prop_use::CallActionOptionIndex(egg, me, nullptr, {}, 4, nullptr) ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 96000u || t < s_report) return;
    s_report = t + 2000u;
    const auto count = [](const wchar_t* cls) {
        int n = 0;
        for (void* o : R::FindObjectsByClass(cls)) n += o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__");
        return n;
    };
    UE_LOGI("[BUNNY] %s t=%llu: eggs %d | spawners %d | angry bunnies %d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), count(L"prop_easteregg_bunnyOwn_C"), count(L"bunnySpawner_C"),
            count(L"superHolyShitAngryBunny_C"));
    if (host && t >= 92000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=spawners: the world spawners whose rolls were each machine's. Every peer at 60 s runs the
// treehouse's pig shooter, the slither field's Spawn and the sugarcane's Spawn (spawning the field and the grower beside
// it where the level has none); a client's are refused. HOST 60 s: the Firetank's UFO 10 m up, a blue brain cheese ticked
// forty times and the boar war's event 20 m off. Every peer, each 2 s from
// 62 s (`[SPAWNERS]`): what they made.
bool SpawnersMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "spawners";
    return v;
}

void SpawnersStep(bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const auto count = [](const wchar_t* cls) {
        int n = 0;
        for (void* o : R::FindObjectsByClass(cls)) n += o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__");
        return n;
    };
    static bool s_did = false;
    if (!s_did && t >= 60000u) {
        s_did = true;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        for (const wchar_t* c : {L"goreSlithersSpawner_C", L"sugarcaneGrower_C"})
            if (host && count(c) == 0)
                UE_LOGI("[SPAWNERS] host: no %ls in the level -- one spawned (ok=%d)", c,
                        SpawnStamped(c, ue_wrap::FVector{at.X + 600.f, at.Y, at.Z}) ? 1 : 0);
        UE_LOGI("[SPAWNERS] %s: treehouse pig shooter (ran=%d), slither field (ran=%d), sugarcane (ran=%d)",
                host ? "host" : "client", RunOn(L"treehouse_C", L"trySpawnPigShooter") ? 1 : 0,
                RunOn(L"goreSlithersSpawner_C", L"Spawn") ? 1 : 0, RunOn(L"sugarcaneGrower_C", L"Spawn") ? 1 : 0);
        if (host) {
            UE_LOGI("[SPAWNERS] host: the Firetank's UFO (ok=%d)",
                    SpawnStamped(L"ufoAbducter_C", ue_wrap::FVector{at.X, at.Y + 800.f, at.Z + 1000.f}) ? 1 : 0);
            // A blue brain cheese's tick rolls its slither at one in ten: forty ticks of one, run as the engine runs them.
            void* const cheese = SpawnStamped(L"prop_food_blueBrainCheese_C", ue_wrap::FVector{at.X + 300.f, at.Y, at.Z + 30.f});
            int ticks = 0;
            if (cheese)
                if (void* const f = R::FindDispatchFunction(R::ClassOf(cheese), L"ReceiveTick", nullptr))
                    for (int i = 0; i < 40; ++i) {
                        ue_wrap::ParamFrame pf(f);
                        ticks += pf.valid() && ue_wrap::Call(cheese, pf);
                    }
            UE_LOGI("[SPAWNERS] host: a blue brain cheese (ok=%d), its tick run %d times", cheese ? 1 : 0, ticks);
            UE_LOGI("[SPAWNERS] host: the boar war's event (ok=%d)",
                    SpawnStamped(L"event_fossilBoarWar_C", ue_wrap::FVector{at.X - 2000.f, at.Y, at.Z}) ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 100000u || t < s_report) return;
    s_report = t + 2000u;
    UE_LOGI("[SPAWNERS] %s t=%llu: pig beaters %d | shooters %d | gore slithers %d | underground slithers %d | dirt holes %d "
            "| growing plants %d | UFOs %d | cheese slithers %d | fossilhounds %d | gray boars %d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), count(L"npc_ariral_pigBeater_C"), count(L"npc_ariral_shooter_C"),
            count(L"npc_goreSlither_C"), count(L"prop_slitherUnderground_C"), count(L"dirthole_C"), count(L"growingPlant_C"),
            count(L"ufoAbducter_C"), count(L"npc_goreSlither_cheese_C"), count(L"fossilhound_C"), count(L"grayboar_C"));
    std::map<std::wstring, int> holes;
    for (void* o : R::FindObjectsByClass(L"dirthole_C"))
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) ++holes[R::ClassNameOf(o)];
    for (const auto& [c, n] : holes) UE_LOGI("[SPAWNERS] %s   holes of %ls: %d", host ? "host" : "client", c.c_str(), n);
    static bool s_listed = false;
    if (!s_listed && t >= 80000u) {
        s_listed = true;
        for (void* o : R::FindObjectsByClass(L"dirthole_C")) {
            ue_wrap::FVector q{};
            if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
            UE_LOGI("[SPAWNERS] %s   hole %ls '%ls' at (%.0f,%.0f,%.0f)", host ? "host" : "client", R::ClassNameOf(o).c_str(),
                    R::ToString(R::NameOf(o)).c_str(), q.X, q.Y, q.Z);
        }
    }
    if (host && t >= 96000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=buildask: a client's building acts, asked of the host (coop/building/building_ask). HOST 60 s: two
// boxes, a finished wall, a wall builder and a poster item before it, slot 1 sent 1 m before it. Slot 1, by the game's own
// bodies on what the host made, each tool taken into its hand first (the host judges the held tool): 64 s a wall builder,
// 66 s the wall builder's addWall; 68 s a poster, 70 s the poster item's put, its hit on the ground below; 74 s the take of
// the poster that put made; 76 s a nailgun, 78 s a nail into box A as a projectile's ends (its nailNail), 80 s a nail into
// box B as a hand nail's ends (its attach) -- each a local nail the host makes, traced down from 40 cm over its box;
// 84 s a hit on a nail; 88 s a hit on the wall; 90 s a wall fixer, 92 s the wall's fix. Every peer, each 2 s from 62 s
// (`[BASK]`): the pieces there and the wall's health; slot 1's local nails end at once, the host's two stay.
bool BuildAskMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "buildask";
    return v;
}

bool BaskCall(void* obj, const wchar_t* fn, const std::function<void(ue_wrap::ParamFrame&)>& set) {
    void* const f = obj ? R::FindDispatchFunction(R::ClassOf(obj), fn, nullptr) : nullptr;
    ue_wrap::ParamFrame pf(f);
    if (!f || !pf.valid()) return false;
    if (set) set(pf);
    return ue_wrap::Call(obj, pf);
}

void BuildAskStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    const auto at = [&](float x, float y, float z) { return ue_wrap::FVector{s_base.X + x, s_base.Y + y, s_base.Z + z}; };
    if (host && !s_have && t >= 60000u) {
        E::TryGetActorLocation(me, s_base);
        s_have = true;
        UE_LOGI("[BASK] host: boxes (%d %d), wall (%d), wall builder (%d), poster item (%d)",
                SpawnStamped(L"prop_box_C", at(300.f, 0.f, 30.f)) ? 1 : 0, SpawnStamped(L"prop_box_C", at(300.f, 70.f, 30.f)) ? 1 : 0,
                SpawnStamped(L"customWall_C", at(0.f, 400.f, 0.f)) ? 1 : 0,
                SpawnStamped(L"prop_wallbuilder_C", at(200.f, -200.f, 30.f)) ? 1 : 0,
                SpawnStamped(L"prop_poster_C", at(200.f, -300.f, 30.f)) ? 1 : 0);
        coop::teleport_client::OrderToPose(session, 1, at(100.f, 0.f, 20.f), ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid())
            if (E::TryGetActorLocation(hp->GetActor(), s_base)) s_have = Tools2NearestOf(L"prop_wallbuilder_C", at(200.f, -200.f, 30.f), 300.f) != nullptr;
    if (!s_have) return;
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_step = 0;
        static const uint64_t kAt[] = {64000u, 66000u, 68000u, 70000u, 74000u, 76000u, 78000u, 80000u, 84000u, 88000u, 90000u, 92000u};
        const auto take = [&](const wchar_t* cls) {
            const std::wstring row = RowOfClass(cls);
            const bool ok = !row.empty() && coop::dev::drill_hand::TakeIntoHandNow(row.c_str(), cls);
            UE_LOGI("[BASK] slot 1: %ls into its hand (row '%ls', ok=%d)", cls, row.c_str(), ok ? 1 : 0);
        };
        // A new nail over `box`, pointing down through it, `length` 120 cm, ended by its nailNail or attach as a tool's is.
        const auto nailInto = [&](void* box, bool attach) {
            ue_wrap::FVector pb{};
            if (!box || !E::TryGetActorLocation(box, pb)) return false;
            const ue_wrap::FVector np{pb.X, pb.Y, pb.Z + 40.f};
            const ue_wrap::FRotator down{-90.f, 0.f, 0.f};
            const CR::Resolved r = CR::ResolveClass(L"nail_C", CR::AnyFamily(), CR::Load::Immediate);
            void* const nail = r.state == CR::ClassState::Found ? E::BeginDeferredSpawn(r.cls, np, down) : nullptr;
            if (!nail) return false;
            BaskWrite<float>(nail, L"length", 120.f);
            if (!E::FinishDeferredSpawn(nail, np, down)) return false;
            return BaskCall(nail, attach ? L"attach" : L"nailNail", [&](ue_wrap::ParamFrame& f) { f.Set<bool>(L"a", false); });
        };
        // Box A is the one nearest its spot; box B the other one about the pair's middle, as they settle.
        const auto boxNear = [&](bool b) -> void* {
            void* const a = Tools2NearestOf(L"prop_box_C", at(300.f, 0.f, 30.f), 200.f);
            if (!b) return a;
            for (void* o : R::FindObjectsByClass(L"prop_box_C")) {
                ue_wrap::FVector q{};
                if (o && o != a && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") && E::TryGetActorLocation(o, q) &&
                    (q.X - s_base.X - 300.f) * (q.X - s_base.X - 300.f) + (q.Y - s_base.Y - 35.f) * (q.Y - s_base.Y - 35.f) < 300.f * 300.f)
                    return o;
            }
            return nullptr;
        };
        if (s_step < 12 && t >= kAt[s_step]) {
            const int step = s_step++;
            if (step == 0) {
                take(L"prop_wallbuilder_C");
            } else if (step == 2) {
                take(L"prop_poster_C");
            } else if (step == 5) {
                take(L"prop_nailgun_C");
            } else if (step == 10) {
                take(L"prop_wallfixer_C");
            } else if (step == 1) {
                // The holder's aim puts the tool's `rot` where the wall goes: here 4 m before the boxes.
                void* const tool = Tools2NearestOf(L"prop_wallbuilder_C", at(200.f, -200.f, 30.f), 400.f);
                void* rot = nullptr;
                const int32_t ro = tool ? R::FindPropertyOffset(R::ClassOf(tool), L"rot") : -1;
                if (ro >= 0) std::memcpy(&rot, static_cast<uint8_t*>(tool) + ro, sizeof(rot));
                const ue_wrap::FVector spot = at(-300.f, 0.f, 0.f);
                const bool placed = BaskCall(rot, L"K2_SetWorldLocation", [&](ue_wrap::ParamFrame& f) {
                    f.Set(L"NewLocation", spot);
                    f.Set<bool>(L"bTeleport", true);
                });
                UE_LOGI("[BASK] slot 1: the wall builder's addWall (aimed=%d ran=%d)", placed ? 1 : 0, BaskCall(tool, L"addWall") ? 1 : 0);
            } else if (step == 3) {
                // The host's poster item before the boxes, not the one this player now holds.
                void* item = nullptr;
                float best = 600.f * 600.f;
                const ue_wrap::FVector spot = at(200.f, -300.f, 30.f);
                for (void* o : R::FindObjectsByClass(L"prop_poster_C")) {
                    ue_wrap::FVector q{};
                    if (!o || o == coop::hand_item::LocalHandActor() || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") ||
                        !E::TryGetActorLocation(o, q))
                        continue;
                    const float d2 = (q.X - spot.X) * (q.X - spot.X) + (q.Y - spot.Y) * (q.Y - spot.Y) + (q.Z - spot.Z) * (q.Z - spot.Z);
                    if (d2 < best) best = d2, item = o;
                }
                ue_wrap::FVector p{};
                E::TryGetActorLocation(item, p);
                ue_wrap::trace::Hit h;
                const bool hit = item && ue_wrap::trace::LineHitStatDyn(me, ue_wrap::FVector{p.X, p.Y, p.Z + 50.f},
                                                                        ue_wrap::FVector{p.X, p.Y, p.Z - 500.f}, &h) && h.blocked;
                void* decal = nullptr;
                const int32_t dOff = item ? R::FindPropertyOffset(R::ClassOf(item), L"decal") : -1;
                if (dOff >= 0) std::memcpy(&decal, static_cast<uint8_t*>(item) + dOff, sizeof(decal));
                const bool aimed = hit && BaskWrite<void*>(item, L"holdingPlayer", me) &&
                                   ue_wrap::engine::WriteMainPlayerHitResult(me, h.actor, h.component, h.point) &&
                                   BaskCall(decal, L"K2_SetWorldLocation", [&](ue_wrap::ParamFrame& f) {
                                       f.Set(L"NewLocation", h.point);
                                       f.Set<bool>(L"bTeleport", true);
                                   });
                UE_LOGI("[BASK] slot 1: the poster item's put (aimed=%d ran=%d)", aimed ? 1 : 0,
                        aimed && BaskCall(item, L"put") ? 1 : 0);
            } else if (step == 4) {
                void* const poster = Tools2NearestOf(L"poster_C", at(200.f, -300.f, 30.f), 600.f);
                UE_LOGI("[BASK] slot 1: the poster's take (found=%d ran=%d)", poster ? 1 : 0,
                        BaskCall(poster, L"actionOptionIndex", [&](ue_wrap::ParamFrame& f) {
                            f.Set<void*>(L"player", me);
                            f.Set<uint8_t>(L"action", 7);
                        }) ? 1 : 0);
            } else if (step == 6 || step == 7) {
                void* const box = boxNear(step == 7);
                UE_LOGI("[BASK] slot 1: a nail into box %c by its %s (box=%d ran=%d)", step == 6 ? 'A' : 'B',
                        step == 6 ? "nailNail" : "attach", box ? 1 : 0, nailInto(box, step == 7) ? 1 : 0);
            } else if (step == 8) {
                void* const nail = Tools2NearestOf(L"nail_C", at(300.f, 0.f, 30.f), 3000.f);
                ue_wrap::FVector np{};
                E::TryGetActorLocation(nail, np);
                UE_LOGI("[BASK] slot 1: the nail stands %.0f cm from box A's spot", std::sqrt((np.X - s_base.X - 300.f) * (np.X - s_base.X - 300.f) +
                        (np.Y - s_base.Y) * (np.Y - s_base.Y) + (np.Z - s_base.Z - 30.f) * (np.Z - s_base.Z - 30.f)));
                UE_LOGI("[BASK] slot 1: a hit on the nail (found=%d ran=%d)", nail ? 1 : 0,
                        BaskCall(nail, L"addDamage", [&](ue_wrap::ParamFrame& f) {
                            f.Set<void*>(L"actor", me);
                            f.Set<float>(L"damage", 10.f);
                        }) ? 1 : 0);
            } else if (step == 9) {
                void* const wall = Tools2NearestOf(L"customWall_C", at(0.f, 400.f, 0.f), 300.f);
                UE_LOGI("[BASK] slot 1: a hit on the wall (found=%d ran=%d)", wall ? 1 : 0,
                        BaskCall(wall, L"addDamage", [&](ue_wrap::ParamFrame& f) {
                            f.Set<void*>(L"actor", me);
                            f.Set<float>(L"damage", 30.f);
                        }) ? 1 : 0);
            } else {
                void* const wall = Tools2NearestOf(L"customWall_C", at(0.f, 400.f, 0.f), 300.f);
                UE_LOGI("[BASK] slot 1: the wall's fix (found=%d ran=%d)", wall ? 1 : 0, BaskCall(wall, L"fix") ? 1 : 0);
            }
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 104000u || t < s_report) return;
    s_report = t + 2000u;
    const auto count = [](const wchar_t* cls) {
        int n = 0;
        for (void* o : R::FindObjectsByClass(cls)) n += o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__");
        return n;
    };
    float health = -1.f;
    if (void* const wall = Tools2NearestOf(L"customWall_C", at(0.f, 400.f, 0.f), 300.f)) {
        const int32_t off = R::FindPropertyOffset(R::ClassOf(wall), L"health");
        if (off >= 0) std::memcpy(&health, static_cast<uint8_t*>(wall) + off, sizeof(health));
    }
    UE_LOGI("[BASK] %s t=%llu: unfinished walls %d | walls %d | posters %d | poster items %d | nails %d | wall health %.1f",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), count(L"customWall_unfinished_C"),
            count(L"customWall_C"), count(L"poster_C") + count(L"poster_c_C"), count(L"prop_poster_C"), count(L"nail_C"),
            static_cast<double>(health));
    if (host && t >= 102000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=omegahold: an Omega's carried object and murder mode, and a client's take_object
// (coop/creatures/kerfur_hold_sync). HOST 40 s: an Omega, Asmodena's Omega and a zombie beside it; slot 1 sent beside the
// Omega. Slot 1: 55 s a banana into its hand; 60 s take_object on the Omega (the give); 70 s take_object again (the take
// back); 80 s kill. Every peer, each 2 s from 50 s (`[OHOLD]`): the Omega's held object, whether it is attached to it,
// murder mode, and the hand's item.
bool OmegaHoldMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "omegahold";
    return v;
}

}  // namespace coop::dev::entity_probe::detail
