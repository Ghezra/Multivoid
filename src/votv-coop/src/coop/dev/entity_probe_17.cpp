// src/coop/dev/entity_probe_17.cpp -- part 17 of 19 of entity_probe (see coop/dev/entity_probe.h); its arms are told where
// each is defined. TEST-ONLY.

#include "entity_probe_detail.h"   // co-located private header
#include "ue_wrap/actors/paper_canvas.h"   // the paper mode's picture read
#include "coop/world/alien_dropper_sync.h"   // the halloween mode's dropper hints

namespace coop::dev::entity_probe::detail {

void OmegaHoldStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    ue_wrap::FVector mine{};
    E::TryGetActorLocation(me, mine);
    const auto omega = [&]() -> void* {
        void* best = nullptr;
        float bestD = 1e12f;
        for (void* o : R::FindObjectsByClass(L"kerfurOmega_C")) {
            ue_wrap::FVector q{};
            if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
            const float d = (q.X - mine.X) * (q.X - mine.X) + (q.Y - mine.Y) * (q.Y - mine.Y);
            if (d < bestD) {
                bestD = d;
                best = o;
            }
        }
        return best;
    };
    const auto press = [&](const wchar_t* verb) {
        void* const o = omega();
        void* const fn = o ? R::FindFunction(R::ClassOf(o), L"actionName") : nullptr;
        std::wstring name = verb;
        R::FString fs{name.data(), static_cast<int32_t>(name.size()) + 1, static_cast<int32_t>(name.size()) + 1};
        ue_wrap::ParamFrame pf(fn);
        bool ran = false;
        if (pf.valid()) {
            pf.Set<void*>(L"player", me);
            pf.Set<R::FString>(L"name", fs);
            ran = ue_wrap::Call(o, pf);
        }
        UE_LOGI("[OHOLD] slot 1: %ls on the Omega %p (ran=%d)", verb, o, ran ? 1 : 0);
    };
    static int s_step = 0;
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        ue_wrap::FVector at{mine.X + 250.f, mine.Y, mine.Z + 30.f};
        void* const o = SpawnStamped(L"kerfurOmega_C", at);
        UE_LOGI("[OHOLD] host: an Omega (%d), Asmodena (%d) and a zombie beside her (%d)", o ? 1 : 0,
                SpawnStamped(L"kerfurOmega_asmodena_C", ue_wrap::FVector{at.X - 3000.f, at.Y, at.Z + 50.f}) ? 1 : 0,
                SpawnStamped(L"npc_zombie_C", ue_wrap::FVector{at.X - 3300.f, at.Y, at.Z + 50.f}) ? 1 : 0);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{mine.X + 100.f, mine.Y, mine.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        if (s_did == 0 && t >= 55000u) {
            s_did = 1;
            void* const cls = R::FindClass(L"prop_food_banana_C");
            void* const item = cls ? E::SpawnActor(cls, ue_wrap::FVector{mine.X + 60.f, mine.Y, mine.Z}) : nullptr;
            bool collected = false;
            UE_LOGI("[OHOLD] slot 1: a banana into its hand (held=%d)",
                    item && E::CallMainPlayerHoldObject(me, item, collected) && collected ? 1 : 0);
        } else if (s_did == 1 && t >= 60000u) {
            s_did = 2;
            press(L"take_object");
        } else if (s_did == 2 && t >= 70000u) {
            s_did = 3;
            press(L"take_object");
        } else if (s_did == 3 && t >= 80000u) {
            s_did = 4;
            press(L"kill");
        }
    }
    static uint64_t s_report = 0;
    if (t < 50000u || t > 98000u || t < s_report) return;
    s_report = t + 2000u;
    void* const o = omega();
    void* held = nullptr;
    const int32_t ho = o ? R::FindPropertyOffset(R::ClassOf(o), L"holdObject") : -1;
    if (ho >= 0) std::memcpy(&held, static_cast<uint8_t*>(o) + ho, sizeof(held));
    if (held && !R::IsLive(held)) held = nullptr;
    void* parent = nullptr;
    const bool attached = held && E::GetAttachParentActor(held, parent) && parent == o;
    int32_t ko = -1;
    uint8_t km = 0;
    const bool kill = o && R::FindBoolProperty(R::ClassOf(o), L"kill", ko, km) && ko >= 0 && (static_cast<uint8_t*>(o)[ko] & km);
    void* hand = nullptr;
    const int32_t hf = R::FindPropertyOffset(R::ClassOf(me), L"holding_actor");
    if (hf >= 0) std::memcpy(&hand, static_cast<uint8_t*>(me) + hf, sizeof(hand));
    UE_LOGI("[OHOLD] %s t=%llu: the Omega holds %ls (attached=%d) | murder mode %d | the hand holds %ls",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u),
            held ? R::ClassNameOf(held).c_str() : L"nothing", attached ? 1 : 0, kill ? 1 : 0,
            hand && R::IsLive(hand) ? R::ClassNameOf(hand).c_str() : L"nothing");
    if (host && t >= 96000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=erie: a client's acts on the living Erie (coop/creatures/erie_sync). HOST 60 s: a living Erie
// 2 m before it, slot 1 sent 1 m before it. Slot 1, through the Erie's own bodies on its copy: 66 s a cheese into its
// hand, 68 s the feed (playerUsedOn); 74 s a hit (addDamage); 80 s a cut (slice); 92 s the pick-up of the nearest Erie
// (actionOptionIndex 7). Every peer, each 2 s from 62 s (`[ERIE]`): the Eries, chops, drags and Erie holds, and the hand.
bool ErieMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "erie";
    return v;
}

void ErieStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    const auto count = [](const wchar_t* cls) {
        int n = 0;
        for (void* o : R::FindObjectsByClass(cls)) n += o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__");
        return n;
    };
    const auto erie = [&]() -> void* {
        for (const wchar_t* c : {L"eriePlushLive_C", L"eriePlushLive_evil_C", L"eriePlushLive_good_C"})
            if (void* o = Tools2NearestOf(c, s_base, 3000.f)) return o;
        return nullptr;
    };
    if (host && !s_have && t >= 60000u) {
        E::TryGetActorLocation(me, s_base);
        s_have = true;
        UE_LOGI("[ERIE] host: two living Eries (ok=%d %d)",
                SpawnStamped(L"eriePlushLive_C", ue_wrap::FVector{s_base.X + 200.f, s_base.Y, s_base.Z + 30.f}) ? 1 : 0,
                SpawnStamped(L"eriePlushLive_C", ue_wrap::FVector{s_base.X + 200.f, s_base.Y + 400.f, s_base.Z + 30.f}) ? 1 : 0);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_base.X + 100.f, s_base.Y, s_base.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid())
            if (E::TryGetActorLocation(hp->GetActor(), s_base)) s_have = erie() != nullptr;
    if (!s_have) return;
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        ue_wrap::FVector mine{};
        E::TryGetActorLocation(me, mine);
        if (s_did == 0 && t >= 66000u) {
            s_did = 1;
            void* const cls = R::FindClass(L"prop_food_cheese_C");
            void* const item = cls ? E::SpawnActor(cls, ue_wrap::FVector{mine.X + 60.f, mine.Y, mine.Z}) : nullptr;
            bool collected = false;
            UE_LOGI("[ERIE] slot 1: a cheese into its hand (held=%d)",
                    item && E::CallMainPlayerHoldObject(me, item, collected) && collected ? 1 : 0);
        } else if (s_did == 1 && t >= 68000u) {
            s_did = 2;
            void* hand = nullptr;
            const int32_t hf = R::FindPropertyOffset(R::ClassOf(me), L"holding_actor");
            if (hf >= 0) std::memcpy(&hand, static_cast<uint8_t*>(me) + hf, sizeof(hand));
            UE_LOGI("[ERIE] slot 1: the feed (ran=%d)", BaskCall(erie(), L"playerUsedOn", [&](ue_wrap::ParamFrame& f) {
                        f.Set<void*>(L"player", me);
                        f.Set<void*>(L"holdObject", hand);
                    }) ? 1 : 0);
        } else if (s_did == 2 && t >= 74000u) {
            s_did = 3;
            UE_LOGI("[ERIE] slot 1: a hit (ran=%d)", BaskCall(erie(), L"addDamage", [&](ue_wrap::ParamFrame& f) {
                        f.Set<void*>(L"actor", me);
                        f.Set<float>(L"damage", 10.f);
                    }) ? 1 : 0);
        } else if (s_did == 3 && t >= 80000u) {
            s_did = 4;
            UE_LOGI("[ERIE] slot 1: the pick-up (ran=%d)", BaskCall(erie(), L"actionOptionIndex", [&](ue_wrap::ParamFrame& f) {
                        f.Set<void*>(L"player", me);
                        f.Set<uint8_t>(L"action", 7);
                    }) ? 1 : 0);
        } else if (s_did == 4 && t >= 86000u) {
            s_did = 5;
            UE_LOGI("[ERIE] slot 1: a cut of the other (ran=%d)", BaskCall(erie(), L"slice", [&](ue_wrap::ParamFrame& f) {
                        f.Set<bool>(L"clean", false);
                    }) ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 104000u || t < s_report) return;
    s_report = t + 2000u;
    void* hand = nullptr;
    const int32_t hf = R::FindPropertyOffset(R::ClassOf(me), L"holding_actor");
    if (hf >= 0) std::memcpy(&hand, static_cast<uint8_t*>(me) + hf, sizeof(hand));
    UE_LOGI("[ERIE] %s t=%llu: Eries %d (evil %d good %d) | chops %d | drags %d | Erie holds %d | the hand holds %ls",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), count(L"eriePlushLive_C"),
            count(L"eriePlushLive_evil_C"), count(L"eriePlushLive_good_C"), count(L"erieChop_C"), count(L"erieDrag_C"),
            count(L"prop_erieHold_C"), hand && R::IsLive(hand) ? R::ClassNameOf(hand).c_str() : L"nothing");
    if (host && t >= 102000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=plank: a saw's cut of a plank. HOST 60 s: a plank 2 m before it, slot 1 sent 1 m before it. Slot 1:
// 66 s a saw into its hand, 68 s its look set on the plank and its right use. Every peer, each 2 s from 62 s (`[PLANK]`): the
// planks there and their scales.
bool PlankMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "plank";
    return v;
}

void PlankStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    const auto spot = [&]() { return ue_wrap::FVector{s_base.X + 200.f, s_base.Y, s_base.Z + 30.f}; };
    if (host && !s_have && t >= 60000u) {
        E::TryGetActorLocation(me, s_base);
        s_have = true;
        UE_LOGI("[PLANK] host: laid a plank (ok=%d)", SpawnStamped(L"customPlank_C", spot()) ? 1 : 0);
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
            const std::wstring row = RowOfClass(L"prop_saw_C");
            UE_LOGI("[PLANK] slot 1: a saw into its hand (ok=%d)",
                    !row.empty() && coop::dev::drill_hand::TakeIntoHandNow(row.c_str(), L"prop_saw_C") ? 1 : 0);
        }
        if (s_did == 1 && t >= 68000u) {
            s_did = 2;
            void* const plank = Tools2NearestOf(L"customPlank_C", spot(), 300.f);
            ue_wrap::FVector at{};
            E::TryGetActorLocation(plank, at);
            const bool look = plank && ue_wrap::hit_result::WriteField(me, L"hitResult", plank, E::RootComponentOf(plank), at);
            UE_LOGI("[PLANK] slot 1: its look on the plank (ok=%d) and its cut (ran=%d)", look ? 1 : 0,
                    CallPlayer(coop::hand_item::LocalHandActor(), L"playerHandUse_RMB", me) ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 90000u || t < s_report) return;
    s_report = t + 2000u;
    std::string list;
    int n = 0;
    for (void* o : R::FindObjectsByClass(L"customPlank_C")) {
        ue_wrap::FVector q{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
        if ((q.X - s_base.X) * (q.X - s_base.X) + (q.Y - s_base.Y) * (q.Y - s_base.Y) > 800.f * 800.f) continue;
        ++n;
        const ue_wrap::FVector sc = E::GetActorScale3D(o);
        char b[48];
        std::snprintf(b, sizeof(b), " %.2f", sc.X);
        list += b;
    }
    UE_LOGI("[PLANK] %s t=%llu: planks %d, scales%s", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), n, list.c_str());
    if (host && t >= 86000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=paper: a drawable paper's drawing. HOST 60 s: a drawable paper 2 m before it, slot 1 sent 1 m before
// it. Slot 1: 66 s a pencil into its hand, 68 s its drawing screen opened on the paper (the gamemode's enterDrawPaper), 70 s
// the paper's render target painted red, 72 s the screen closed (its active interface cleared). Every peer, each 2 s from
// 62 s (`[PAPER]`): a hash of its copy's picture.
bool PaperMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "paper";
    return v;
}

void PaperStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    const auto spot = [&]() { return ue_wrap::FVector{s_base.X + 200.f, s_base.Y, s_base.Z + 30.f}; };
    if (host && !s_have && t >= 60000u) {
        E::TryGetActorLocation(me, s_base);
        s_have = true;
        UE_LOGI("[PAPER] host: laid a drawable paper (ok=%d)", SpawnStamped(L"prop_paper_drawable_C", spot()) ? 1 : 0);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_base.X + 100.f, s_base.Y, s_base.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid())
            if (E::TryGetActorLocation(hp->GetActor(), s_base)) s_have = Tools2NearestOf(L"prop_paper_drawable_C", spot(), 300.f) != nullptr;
    if (!s_have) return;
    void* const paper = Tools2NearestOf(L"prop_paper_drawable_C", spot(), 300.f);
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        void* gm = nullptr;
        for (void* g : R::FindObjectsByClass(L"mainGamemode_C"))
            if (g && R::IsLive(g) && !R::NameStartsWith(R::NameOf(g), L"Default__")) gm = g;
        if (s_did == 0 && t >= 66000u) {
            s_did = 1;
            const std::wstring row = RowOfClass(L"prop_pencil_C");
            UE_LOGI("[PAPER] slot 1: a pencil into its hand (ok=%d)",
                    !row.empty() && coop::dev::drill_hand::TakeIntoHandNow(row.c_str(), L"prop_pencil_C") ? 1 : 0);
        }
        if (s_did == 1 && t >= 68000u) {
            s_did = 2;
            ue_wrap::ParamFrame f(gm ? R::FindDispatchFunctionCached(R::ClassOf(gm), L"enterDrawPaper") : nullptr);
            const bool ran = f.valid() && paper && f.Set<void*>(L"paperDraw", paper) &&
                             f.Set<void*>(L"pencil", coop::hand_item::LocalHandActor()) && ue_wrap::Call(gm, f);
            UE_LOGI("[PAPER] slot 1: its drawing screen opened (ran=%d)", ran ? 1 : 0);
        }
        if (s_did == 2 && t >= 70000u) {
            s_did = 3;
            const int32_t off = paper ? R::FindPropertyOffset(R::ClassOf(paper), L"rt") : -1;
            void* const rt = off >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(paper) + off) : nullptr;
            void* const rl = R::FindClass(L"KismetRenderingLibrary");
            ue_wrap::ParamFrame f(rl ? R::FindFunction(rl, L"ClearRenderTarget2D") : nullptr);
            const bool ran = rt && f.valid() && f.Set<void*>(L"WorldContextObject", paper) && f.Set<void*>(L"TextureRenderTarget", rt) &&
                             f.Set<ue_wrap::FLinearColor>(L"ClearColor", ue_wrap::FLinearColor{1.f, 0.f, 0.f, 1.f}) &&
                             ue_wrap::Call(R::FindClassDefaultObject(L"KismetRenderingLibrary"), f);
            UE_LOGI("[PAPER] slot 1: the paper painted red (ran=%d)", ran ? 1 : 0);
        }
        if (s_did == 3 && t >= 72000u) {
            s_did = 4;
            const int32_t off = R::FindPropertyOffset(R::ClassOf(me), L"activeInterface");
            if (off >= 0) *reinterpret_cast<void**>(static_cast<char*>(me) + off) = nullptr;
            UE_LOGI("[PAPER] slot 1: its drawing screen closed (ok=%d)", off >= 0 ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 96000u || t < s_report) return;
    s_report = t + 2000u;
    std::vector<uint8_t> png;
    const bool ok = paper && ue_wrap::paper_canvas::ReadPng(paper, png);
    uint32_t h = 2166136261u;
    for (uint8_t b : png) h = (h ^ b) * 16777619u;
    UE_LOGI("[PAPER] %s t=%llu: paper %d picture %zu bytes hash %08x", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u),
            ok ? 1 : 0, png.size(), h);
    if (host && t >= 92000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=doll: the Store's bunny doll, a ragdoll. HOST 60 s: a bunny doll 2 m before it, slot 1 sent 1 m
// before it; 70 s the doll moved 1.5 m aside on the host's copy. Slot 1: 78 s its grab of the doll (its grabbing_actor set),
// 80 s its copy moved 1 m along x, 86 s its grab released. Every peer, each 2 s from 62 s (`[DOLL]`): the dolls it holds and
// the nearest one's place.
// The doll's body (its skeletal mesh): where it is, and a teleport of it.
bool DollMeshPlace(void* doll, ue_wrap::FVector& at) {
    const int32_t off = doll ? R::FindPropertyOffset(R::ClassOf(doll), L"skeletalMesh") : -1;
    void* const m = off >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(doll) + off) : nullptr;
    return m && ue_wrap::engine::TryGetComponentLocation(m, at);
}

bool DollMeshMove(void* doll, const ue_wrap::FVector& to) {
    const int32_t off = doll ? R::FindPropertyOffset(R::ClassOf(doll), L"skeletalMesh") : -1;
    void* const m = off >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(doll) + off) : nullptr;
    void* const sc = R::FindClass(L"SceneComponent");
    ue_wrap::ParamFrame f(sc ? R::FindFunction(sc, L"K2_SetWorldLocation") : nullptr);
    E::SetActorLocation(doll, to);
    return m && f.valid() && f.Set<ue_wrap::FVector>(L"NewLocation", to) && f.Set<bool>(L"bSweep", false) &&
           f.Set<bool>(L"bTeleport", true) && ue_wrap::Call(m, f);
}

bool DollMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "doll" ||
                          coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "corpse";
    return v;
}

// The ragdoll the doll drill lays: the bunny doll, or for `corpse` a zombie's corpse (ragdoll_zombie_C), one no client has.
const wchar_t* DollClass() {
    static const bool corpse = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "corpse";
    return corpse ? L"ragdoll_zombie_C" : L"ragdoll_bunnydoll_C";
}

void DollStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_step = 0;
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        E::TryGetActorLocation(me, s_base);
        s_have = true;
        const CR::Resolved rc = CR::ResolveClass(DollClass(), CR::AnyFamily(), CR::Load::Immediate);
        void* const cls = rc.state == CR::ClassState::Found ? rc.cls : nullptr;
        const ue_wrap::FVector at{s_base.X + 200.f, s_base.Y, s_base.Z + 40.f};
        void* const a = cls ? E::BeginDeferredSpawn(cls, at, ue_wrap::FRotator{}) : nullptr;
        UE_LOGI("[DOLL] host: laid a %ls (ok=%d)", DollClass(), a && E::FinishDeferredSpawn(a, at, ue_wrap::FRotator{}) ? 1 : 0);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_base.X + 100.f, s_base.Y, s_base.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid())
            s_have = E::TryGetActorLocation(hp->GetActor(), s_base);
    if (!s_have) return;
    void* const doll = Tools2NearestOf(DollClass(), s_base, 2000.f);
    if (host && s_step == 1 && t >= 70000u) {
        s_step = 2;
        ue_wrap::FVector at{};
        const bool ok = DollMeshPlace(doll, at) && DollMeshMove(doll, ue_wrap::FVector{at.X, at.Y + 150.f, at.Z + 20.f});
        UE_LOGI("[DOLL] host: the doll moved 1.5 m aside (ok=%d)", ok ? 1 : 0);
    }
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        const int32_t go = R::FindPropertyOffset(R::ClassOf(me), L"grabbing_actor");
        if (s_did == 0 && t >= 78000u) {
            s_did = 1;
            if (go >= 0) *reinterpret_cast<void**>(static_cast<char*>(me) + go) = doll;
            UE_LOGI("[DOLL] slot 1: its grab of the doll (ok=%d)", go >= 0 && doll ? 1 : 0);
        }
        if (s_did == 1 && t >= 80000u) {
            s_did = 2;
            ue_wrap::FVector at{};
            const bool ok = DollMeshPlace(doll, at) && DollMeshMove(doll, ue_wrap::FVector{at.X + 100.f, at.Y, at.Z + 10.f});
            UE_LOGI("[DOLL] slot 1: the doll moved 1 m along x on its copy (ok=%d)", ok ? 1 : 0);
        }
        if (s_did == 2 && t >= 86000u) {
            s_did = 3;
            if (go >= 0) *reinterpret_cast<void**>(static_cast<char*>(me) + go) = nullptr;
            UE_LOGI("[DOLL] slot 1: its grab released");
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 150000u || t < s_report) return;
    s_report = t + 2000u;
    int n = 0;
    for (void* o : R::FindObjectsByClass(DollClass())) n += o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__");
    ue_wrap::FVector at{};
    DollMeshPlace(doll, at);
    UE_LOGI("[DOLL] %s t=%llu: dolls %d | nearest at (%.0f, %.0f, %.0f)", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u),
            n, at.X, at.Y, at.Z);
    if (host && t >= 130000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=halloween: the Halloween pumpkins, a zombie's rise and the alien dropper (coop/world/
// halloween_sync, coop/creatures/zombie_sync). HOST 60 s: a Halloween master named the gamemode's, three pumpkins 2 to 4 m
// before it, slot 1 sent 1 m before it. Slot 1, 64 s: a pumpkin of its own beside it (the host has none there); 72 s
// the take of the nearest pumpkin (actionOptionIndex). HOST 80 s: a zombie 3 m up beside it (its landing rises it);
// 100 s: the alien summoner 4 m up 15 m away. Every peer, each 2 s from 62 s (`[HLW]`): pumpkins, the master's count,
// zombies and the nearest one's skin, hidden, rise and mesh height, droppers and alien zombies. Every peer, 140 s: its
// health set to 50, so the dropper's heal (its third hint, about 61 s after it lands) shows; the report runs to 198 s
// with the dropper's hints taken here, the heal armed here and the health.
bool HalloweenMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "halloween";
    return v;
}

void HalloweenStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_hostDid = 0;
    const auto count = [](const wchar_t* cls) {
        int n = 0;
        for (void* o : R::FindObjectsByClass(cls)) n += o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__");
        return n;
    };
    void* const gm = ue_wrap::world_singleton::Gamemode();
    if (host && s_hostDid == 0 && t >= 60000u) {
        s_hostDid = 1;
        E::TryGetActorLocation(me, s_base);
        s_have = true;
        void* const master = SpawnStamped(L"halloweenMaster_C", ue_wrap::FVector{s_base.X, s_base.Y, s_base.Z - 500.f});
        const bool named = master && gm && BaskWrite(gm, L"halloweenMaster", master);
        int made = 0;
        for (int i = 0; i < 3; ++i)
            made += SpawnStamped(L"halloweenPumpkin_C", ue_wrap::FVector{s_base.X + 200.f + 100.f * i, s_base.Y - 150.f, s_base.Z}) ? 1 : 0;
        UE_LOGI("[HLW] host: a master (named=%d) and %d pumpkin(s)", named ? 1 : 0, made);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_base.X + 100.f, s_base.Y, s_base.Z + 20.f}, ue_wrap::FRotator{});
    }
    if (host && s_hostDid == 1 && t >= 80000u) {
        s_hostDid = 2;
        UE_LOGI("[HLW] host: a zombie 3 m up (ok=%d)",
                SpawnStamped(L"npc_zombie_C", ue_wrap::FVector{s_base.X - 300.f, s_base.Y + 200.f, s_base.Z + 300.f}) ? 1 : 0);
    }
    if (host && s_hostDid == 2 && t >= 100000u) {
        s_hostDid = 3;
        UE_LOGI("[HLW] host: the alien summoner 4 m up (ok=%d)",
                SpawnStamped(L"npc_zombie_alienSummoner_C", ue_wrap::FVector{s_base.X - 1500.f, s_base.Y, s_base.Z + 400.f}) ? 1 : 0);
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid())
            s_have = E::TryGetActorLocation(hp->GetActor(), s_base);
    if (!s_have) return;
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        ue_wrap::FVector mine{};
        E::TryGetActorLocation(me, mine);
        if (s_did == 0 && t >= 64000u) {
            s_did = 1;
            UE_LOGI("[HLW] slot 1: a pumpkin of its own (ok=%d)",
                    SpawnStamped(L"halloweenPumpkin_C", ue_wrap::FVector{mine.X, mine.Y + 300.f, mine.Z}) ? 1 : 0);
        } else if (s_did == 1 && t >= 72000u) {
            s_did = 2;
            void* const p = Tools2NearestOf(L"halloweenPumpkin_C", mine, 1000.f);
            UE_LOGI("[HLW] slot 1: the take of the nearest pumpkin (ran=%d)", BaskCall(p, L"actionOptionIndex", [&](ue_wrap::ParamFrame& f) {
                        f.Set<void*>(L"player", me);
                        f.Set<uint8_t>(L"action", 0);
                    }) ? 1 : 0);
        }
    }
    void* slotObj = nullptr;
    if (const int32_t so = gm ? R::FindPropertyOffset(R::ClassOf(gm), L"saveSlot") : -1; so >= 0)
        std::memcpy(&slotObj, static_cast<uint8_t*>(gm) + so, sizeof(slotObj));
    if (slotObj && !R::IsLive(slotObj)) slotObj = nullptr;
    const int32_t ho = slotObj ? R::FindPropertyOffset(R::ClassOf(slotObj), L"health") : -1;
    static bool s_hurt = false;
    if (!s_hurt && t >= 140000u && ho >= 0) {
        s_hurt = true;
        const float half = 50.f;
        std::memcpy(static_cast<uint8_t*>(slotObj) + ho, &half, sizeof(half));
        UE_LOGI("[HLW] %s: its health set to 50", host ? "host" : "client");
    }
    float health = -1.f;
    if (ho >= 0) std::memcpy(&health, static_cast<uint8_t*>(slotObj) + ho, sizeof(health));
    static uint64_t s_report = 0;
    if (t < 62000u || t > 200000u || t < s_report) return;
    s_report = t + 2000u;
    int32_t counted = -1;
    void* master = nullptr;
    const int32_t mo = gm ? R::FindPropertyOffset(R::ClassOf(gm), L"halloweenMaster") : -1;
    if (mo >= 0) std::memcpy(&master, static_cast<uint8_t*>(gm) + mo, sizeof(master));
    const int32_t co = master && R::IsLive(master) ? R::FindPropertyOffset(R::ClassOf(master), L"pumpkins") : -1;
    if (co >= 0) std::memcpy(&counted, static_cast<uint8_t*>(master) + co, sizeof(counted));
    void* const z = Tools2NearestOf(L"npc_zombie_C", s_base, 3000.f);
    int skinAt = -1, hidden = -1, rise = -1;
    float meshZ = 0.f;
    if (z) {
        void* body = nullptr;
        const int32_t bo = R::FindPropertyOffset(R::ClassOf(z), L"Mesh");
        if (bo >= 0) std::memcpy(&body, static_cast<uint8_t*>(z) + bo, sizeof(body));
        if (body) {
            meshZ = ue_wrap::engine::GetComponentRelativeLocation(body).Z;
            void* worn = nullptr;
            const int32_t so = R::FindPropertyOffset(R::ClassOf(body), L"SkeletalMesh");
            if (so >= 0) std::memcpy(&worn, static_cast<uint8_t*>(body) + so, sizeof(worn));
            const int32_t lo = R::FindPropertyOffset(R::ClassOf(z), L"randomZombieSkin");
            struct Arr { void* const* d; int32_t n, m; } a{};
            if (lo >= 0) std::memcpy(&a, static_cast<uint8_t*>(z) + lo, sizeof(a));
            for (int32_t i = 0; worn && a.d && i < a.n && i < 256; ++i)
                if (a.d[i] == worn) skinAt = i;
        }
        int32_t off = -1;
        uint8_t mask = 0;
        if (R::FindBoolProperty(R::ClassOf(z), L"bHidden", off, mask) && off >= 0) hidden = (static_cast<uint8_t*>(z)[off] & mask) ? 1 : 0;
        void* anim = nullptr;
        const int32_t ao = R::FindPropertyOffset(R::ClassOf(z), L"anim");
        if (ao >= 0) std::memcpy(&anim, static_cast<uint8_t*>(z) + ao, sizeof(anim));
        if (anim && R::IsLive(anim) && R::FindBoolProperty(R::ClassOf(anim), L"rise", off, mask) && off >= 0)
            rise = (static_cast<uint8_t*>(anim)[off] & mask) ? 1 : 0;
    }
    UE_LOGI("[HLW] %s t=%llu: pumpkins %d (counted %d) | zombies %d, nearest skin %d hidden %d rise %d mesh %.0f | droppers %d | "
            "alien zombies %d | hints taken %u, heal armed %d, health %.0f",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), count(L"halloweenPumpkin_C"), counted,
            count(L"npc_zombie_C"), skinAt, hidden, rise, meshZ, count(L"ufoAlienDropper_C"), count(L"npc_zombie_alien_C"),
            coop::alien_dropper_sync::HintsTaken(), coop::alien_dropper_sync::HealArmed() ? 1 : 0, health);
    if (host && t >= 198000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=pranks: the eventer's pranks made the host's (coop/world/prank_sync, the catch). HOST 60 s: the
// salt event; 66 s: the oil prank; 72 s: the jumping alien prank; 80 s: the nearest alien shown, as its box does.
// Every peer, each 2 s from 62 s (`[PRANK]`): salt piles, oil spawners, oil stains, aliens and whether the nearest hides.
bool PrankMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "pranks";
    return v;
}

void PrankStep(bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    namespace EF = coop::event_fire_sync;
    static int s_did = 0;
    if (host && s_did == 0 && t >= 60000u) {
        s_did = 1;
        UE_LOGI("[PRANK] host: the salt event (ok=%d)", EF::HostFire(EF::FireKind::RunEvent, L"salt", L"") ? 1 : 0);
    } else if (host && s_did == 1 && t >= 66000u) {
        s_did = 2;
        UE_LOGI("[PRANK] host: the oil prank (ok=%d)", EF::HostFire(EF::FireKind::SpecialEvent, L"oil", L"") ? 1 : 0);
    } else if (host && s_did == 2 && t >= 72000u) {
        s_did = 3;
        UE_LOGI("[PRANK] host: the jumping alien (ok=%d)", EF::HostFire(EF::FireKind::SpecialEvent, L"alienJump", L"") ? 1 : 0);
    } else if (host && s_did == 3 && t >= 80000u) {
        s_did = 4;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        void* const a = Tools2NearestOf(L"alienJump_C", at, 1e6f);
        // Its box's own overlap, as a player walking in runs it: the show prank_sync watches.
        UE_LOGI("[PRANK] host: the alien shown by its box (ok=%d)",
                BaskCall(a, L"BndEvt__hillRollerSpawner_Box_K2Node_ComponentBoundEvent_1_ComponentBeginOverlapSignature__"
                            L"DelegateSignature") ? 1 : 0);
    }
    const auto count = [](const wchar_t* cls) {
        int n = 0;
        for (void* o : R::FindObjectsByClass(cls)) n += o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__");
        return n;
    };
    static uint64_t s_report = 0;
    if (t < 62000u || t > 112000u || t < s_report) return;
    s_report = t + 2000u;
    ue_wrap::FVector at{};
    E::TryGetActorLocation(me, at);
    void* const a = Tools2NearestOf(L"alienJump_C", at, 1e6f);
    int hidden = -1;
    int32_t off = -1;
    uint8_t mask = 0;
    if (a && R::FindBoolProperty(R::ClassOf(a), L"bHidden", off, mask) && off >= 0) hidden = (static_cast<uint8_t*>(a)[off] & mask) ? 1 : 0;
    UE_LOGI("[PRANK] %s t=%llu: salt piles %d | oil spawners %d | oil stains %d | aliens %d (nearest hidden %d)",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), count(L"saltpile_C"), count(L"oilStainSpawn_C"),
            count(L"grime_oil_C"), count(L"alienJump_C"), hidden);
    if (host && t >= 110000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=easter: the Easter bunny the host's (coop/world/easter_sync, coop/world/prank_sync). HOST 60 s:
// an ominous bunny 3 m before it, slot 1 sent 1 m before it; 64 s: its talk's end (fin: the eggs and the thrown items).
// Slot 1, 72 s: an egg given to the bunny (playerUsedOn). HOST 84 s: an eaten egg's spawner (bunnySpawner_C), which hides it 4 s on;
// 92 s: the bunny ended with its eggs out (the angry bunny). Every peer, each 2 s from 62 s (`[EASTER]`): bunnies and
// whether the nearest hides, eggs, angry bunnies.
bool EasterMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "easter";
    return v;
}

void EasterStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static ue_wrap::FVector s_base{};
    static bool s_have = false;
    static int s_hostDid = 0;
    const auto count = [](const wchar_t* cls) {
        int n = 0;
        for (void* o : R::FindObjectsByClass(cls)) n += o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__");
        return n;
    };
    const auto bunny = [&]() { return Tools2NearestOf(L"ominousBunny_C", s_base, 5000.f); };
    if (host && s_hostDid == 0 && t >= 60000u) {
        s_hostDid = 1;
        E::TryGetActorLocation(me, s_base);
        s_have = true;
        UE_LOGI("[EASTER] host: an ominous bunny (ok=%d)",
                SpawnStamped(L"ominousBunny_C", ue_wrap::FVector{s_base.X + 300.f, s_base.Y, s_base.Z}) ? 1 : 0);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_base.X + 150.f, s_base.Y + 100.f, s_base.Z + 20.f}, ue_wrap::FRotator{});
    } else if (host && s_hostDid == 1 && t >= 64000u) {
        s_hostDid = 2;
        UE_LOGI("[EASTER] host: the bunny's talk ends (ran=%d)", BaskCall(bunny(), L"fin") ? 1 : 0);
    } else if (host && s_hostDid == 2 && t >= 84000u) {
        s_hostDid = 3;
        // An eaten egg's spawner, the game's own: 4 s on it hides the bunny and mints the angry one.
        UE_LOGI("[EASTER] host: an eaten egg's bunny spawner (ok=%d)",
                SpawnStamped(L"bunnySpawner_C", ue_wrap::FVector{s_base.X - 300.f, s_base.Y, s_base.Z}) ? 1 : 0);
    } else if (host && s_hostDid == 3 && t >= 92000u) {
        s_hostDid = 4;
        UE_LOGI("[EASTER] host: the bunny ended (ok=%d)", E::DestroyActor(bunny()) ? 1 : 0);
    }
    if (!host && !s_have)
        if (coop::RemotePlayer* const hp = coop::players::Registry::Get().Puppet(0); hp && hp->valid())
            s_have = E::TryGetActorLocation(hp->GetActor(), s_base);
    if (!s_have) return;
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1) {
        static int s_did = 0;
        if (s_did == 0 && t >= 72000u) {
            s_did = 1;
            void* const egg = Tools2NearestOf(L"prop_easteregg_bunnyOwn_C", s_base, 1e7f);
            UE_LOGI("[EASTER] slot 1: an egg given to the bunny (egg=%d ran=%d)", egg ? 1 : 0,
                    BaskCall(bunny(), L"playerUsedOn", [&](ue_wrap::ParamFrame& f) {
                        f.Set<void*>(L"player", me);
                        f.Set<void*>(L"holdObject", egg);
                    }) ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t < 62000u || t > 116000u || t < s_report) return;
    s_report = t + 2000u;
    void* const b = bunny();
    int hidden = -1;
    int32_t off = -1;
    uint8_t mask = 0;
    if (b && R::FindBoolProperty(R::ClassOf(b), L"bHidden", off, mask) && off >= 0) hidden = (static_cast<uint8_t*>(b)[off] & mask) ? 1 : 0;
    UE_LOGI("[EASTER] %s t=%llu: bunnies %d (nearest hidden %d) | eggs %d | angry bunnies %d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), count(L"ominousBunny_C"), hidden, count(L"prop_easteregg_bunnyOwn_C"),
            count(L"superHolyShitAngryBunny_C"));
    if (host && t >= 114000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=church: the church and the fires the host's (coop/world/prank_sync, the catch, the refusals).
// HOST 60 s: the wandering church's own wander (tp); 66 s: a lightning height probe 15 m away (its strikes); 72 s: a green fire
// 6 m before it; 84 s: that fire ended. Every peer, each 2 s from 62 s (`[CHURCH]`): the church's place, green fires,
// lightning strikes and probes.
bool ChurchMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "church";
    return v;
}

}  // namespace coop::dev::entity_probe::detail
