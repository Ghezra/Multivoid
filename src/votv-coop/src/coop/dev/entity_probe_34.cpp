// coop/dev/entity_probe_34.cpp -- the entity probe's nisse mode: the Nisse's acts and look and the Mushroom Duende are the
// host's (coop/creatures/nisse_sync, coop/creatures/funguy_sync).

#include "entity_probe_detail.h"   // co-located private header
#include "coop/config/config.h"
#include "coop/creatures/funguy_sync.h"
#include "coop/creatures/nisse_sync.h"
#include "coop/creatures/served_player.h"
#include "coop/dev/set_clock.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"
#include "coop/session/teleport_client.h"
#include "coop/world/spawn_authority.h"
#include "coop/world/world_actor_sync.h"
#include "ue_wrap/actors/funguy.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/class_resolve.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/world/world_instances.h"

#include <cmath>
#include <cstdint>
#include <string>

namespace coop::dev::entity_probe::detail {

namespace E  = ue_wrap::engine;
namespace R  = ue_wrap::reflection;
namespace SP = coop::served_player;
namespace NS = coop::nisse_sync;
namespace FS = coop::funguy_sync;
namespace CR = ue_wrap::class_resolve;

// The nisse arm. HOST 45 s: the clock set to 01:00 (a Nisse ends itself after 03:59) and slot 1 ordered 25 m off (client2
// stays by the host). HOST 55 s: three Nisse 4 m about slot 1, minted as a Christmas tree mints them: one plain, one with
// `gift`, one `blu`, each blinded (a 1 cm sight). 80 s: the gift Nisse's `scatter` (its fright: the gift dropped and thrown) if it still carries.
// 105 s: the Nisse ended and a Mushroom Duende 3 m from slot 1; 110 s: its `awake`; 114 s: slot 1 ordered onto it (its
// knockout radius); 170 s: done. Every 3 s (`[NISSE]`) each peer says what it sees: the Nisse (count, mirrors, each one's
// material 0 and carry), the gifts and the nearest's distance to the gift Nisse; the Duende (its ground look and voice),
// the holes and the mushroom spawners by it; the host the served slots, the despawns seen, the looks, drops, wakes and
// voices sent, and slot 1's ragdoll; a client the cues it put on its copies and its refused Nisse timers.
bool NisseMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "nisse";
    return v;
}

namespace {

bool NBool(void* o, const wchar_t* name) {
    int32_t off = -1;
    uint8_t mask = 0;
    return o && R::FindBoolProperty(R::ClassOf(o), name, off, mask) && off >= 0 && (static_cast<uint8_t*>(o)[off] & mask);
}

void* NObj(void* o, const wchar_t* name) {
    const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), name) : -1;
    void* const v = off >= 0 ? *reinterpret_cast<void**>(static_cast<uint8_t*>(o) + off) : nullptr;
    return v && R::IsLive(v) ? v : nullptr;
}

float NDist(const ue_wrap::FVector& p, void* b) {
    ue_wrap::FVector q{};
    if (!b || !E::TryGetActorLocation(b, q)) return -1.f;
    return std::sqrt((p.X - q.X) * (p.X - q.X) + (p.Y - q.Y) * (p.Y - q.Y) + (p.Z - q.Z) * (p.Z - q.Z)) / 100.f;
}

void* NSlot1() {
    auto& reg = coop::players::Registry::Get();
    if (reg.LocalPeerId() == 1) return reg.Local();
    coop::RemotePlayer* const rp = reg.Puppet(1);
    return rp && rp->valid() ? rp->GetActor() : nullptr;
}

void* AnimOf(void* actor) {
    void* const mesh = NObj(actor, L"Mesh");
    ue_wrap::ParamFrame g(mesh ? R::FindDispatchFunctionCached(R::ClassOf(mesh), L"GetAnimInstance") : nullptr);
    return g.valid() && ue_wrap::Call(mesh, g) ? g.Get<void*>(L"ReturnValue") : nullptr;
}

std::wstring Material0(void* actor) {
    void* const mesh = NObj(actor, L"Mesh");
    ue_wrap::ParamFrame g(mesh ? R::FindDispatchFunctionCached(R::ClassOf(mesh), L"GetMaterial") : nullptr);
    void* const m = g.valid() && g.Set<int32_t>(L"ElementIndex", 0) && ue_wrap::Call(mesh, g) ? g.Get<void*>(L"ReturnValue") : nullptr;
    return m && R::IsLive(m) ? R::ToString(R::NameOf(m)) : std::wstring(L"none");
}

// HOST: a Nisse minted as the tree mints one, `flag` (gift or blu, or none) set before its begin play.
void* MintNisse(const ue_wrap::FVector& at, const wchar_t* flag) {
    const CR::Resolved r = CR::ResolveClass(NS::kNisseClass, CR::AnyFamily(), CR::Load::Immediate);
    if (r.state != CR::ClassState::Found || !r.cls) return nullptr;
    void* const a = E::BeginDeferredSpawn(r.cls, at, ue_wrap::FRotator{});
    if (!a) return nullptr;
    ue_wrap::spawner_stamp::Stamp(r.cls, a);
    const int32_t vr = R::FindPropertyOffset(R::ClassOf(a), L"visionradius");
    if (vr >= 0) *reinterpret_cast<float*>(static_cast<uint8_t*>(a) + vr) = 1.f;
    if (flag) {
        int32_t off = -1;
        uint8_t mask = 0;
        if (R::FindBoolProperty(R::ClassOf(a), flag, off, mask) && off >= 0) static_cast<uint8_t*>(a)[off] |= mask;
    }
    return E::FinishDeferredSpawn(a, at, ue_wrap::FRotator{}) ? a : nullptr;
}

bool RunOn(void* obj, const wchar_t* fn) {
    ue_wrap::ParamFrame f(obj ? R::FindDispatchFunctionCached(R::ClassOf(obj), fn) : nullptr);
    return f.valid() && ue_wrap::Call(obj, f);
}

int CountNear(const wchar_t* cls, const ue_wrap::FVector& at, float m) {
    void* all[256];
    const int n = ue_wrap::world_instances::Find(cls, all, 256);
    int c = 0;
    for (int i = 0; i < n; ++i) {
        const float d = NDist(at, all[i]);
        if (d >= 0.f && d <= m) ++c;
    }
    return c;
}

}  // namespace

void NisseStep(coop::net::Session& session, bool host, uint64_t t) {
    static int s_did = 0;
    static uint64_t s_next = 0;
    static int s_hostEnds = 0, s_lastCount = -1;
    static ue_wrap::FVector s_duendeAt{};
    auto& reg = coop::players::Registry::Get();
    void* const me = reg.Local();
    if (!me) return;
    void* const p1 = NSlot1();
    ue_wrap::FVector mine{}, at1{};
    E::TryGetActorLocation(me, mine);
    const bool have1 = p1 && E::TryGetActorLocation(p1, at1);
    if (host && s_did == 0 && t >= 45000u && session.IsSlotWorldReady(1)) {
        s_did = 1;
        const bool clock = coop::dev::set_clock::ApplyTimeFraction(60.f / 1440.f);
        UE_LOGI("[NISSE] host: the clock set to 01:00 (ok=%d), slot 1 ordered 25 m off (ok=%d)", clock ? 1 : 0,
                coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{mine.X + 2500.f, mine.Y, mine.Z + 50.f},
                                                   ue_wrap::FRotator{}) ? 1 : 0);
    } else if (host && s_did == 1 && t >= 55000u && have1) {
        s_did = 2;
        // Blinded (a 1 cm sight), so their fright and flight do not end them before the despawn's read is seen.
        const bool a = MintNisse(ue_wrap::FVector{at1.X + 400.f, at1.Y, at1.Z}, nullptr) != nullptr;
        const bool b = MintNisse(ue_wrap::FVector{at1.X, at1.Y + 400.f, at1.Z}, L"gift") != nullptr;
        const bool c = MintNisse(ue_wrap::FVector{at1.X, at1.Y - 400.f, at1.Z}, L"blu") != nullptr;
        UE_LOGI("[NISSE] host: three Nisse 4 m about slot 1 -- plain (ok=%d), gift (ok=%d), blu (ok=%d)", a ? 1 : 0, b ? 1 : 0,
                c ? 1 : 0);
    } else if (host && s_did == 2 && t >= 80000u) {
        s_did = 3;
        void* all[16];
        const int n = ue_wrap::world_instances::Find(NS::kNisseClass, all, 16);
        int ran = 0;
        for (int i = 0; i < n; ++i)
            if (NObj(all[i], L"giftobject") && RunOn(all[i], L"scatter")) ++ran;
        UE_LOGI("[NISSE] host: the gift Nisse's scatter (ran on %d still carrying)", ran);
    } else if (host && s_did == 3 && t >= 105000u && have1) {
        s_did = 4;
        void* all[16];
        const int n = ue_wrap::world_instances::Find(NS::kNisseClass, all, 16);
        for (int i = 0; i < n; ++i) E::DestroyActor(all[i]);
        s_lastCount = -1;
        s_duendeAt = ue_wrap::FVector{at1.X + 300.f, at1.Y, at1.Z + 50.f};
        UE_LOGI("[NISSE] host: the Nisse ended (%d); a Duende 3 m from slot 1 (ok=%d)", n,
                SpawnStamped(FS::kFunguyClass, s_duendeAt) ? 1 : 0);
    } else if (host && s_did == 4 && t >= 110000u) {
        s_did = 5;
        UE_LOGI("[NISSE] host: the Duende's awake (ran=%d)", RunOn(First(FS::kFunguyClass), L"awake") ? 1 : 0);
    } else if (host && s_did == 5 && t >= 114000u) {
        s_did = 6;
        ue_wrap::FVector d{};
        void* const f = First(FS::kFunguyClass);
        const bool got = f && E::TryGetActorLocation(f, d);
        UE_LOGI("[NISSE] host: slot 1 ordered onto the Duende (ok=%d)",
                got && coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{d.X, d.Y, d.Z + 60.f}, ue_wrap::FRotator{})
                    ? 1 : 0);
    } else if (host && s_did == 6 && t >= 170000u) {
        s_did = 7;
        E::DestroyActor(First(FS::kFunguyClass));
        UE_LOGI("[ENTITY] done");
    }
    if (t < 50000u || t > 171000u) return;
    // HOST: a Nisse ended by itself between reports (the count dropped before the drill's own end).
    if (host && s_did >= 2 && s_did < 4) {
        void* all[16];
        const int n = ue_wrap::world_instances::Find(NS::kNisseClass, all, 16);
        if (s_lastCount >= 0 && n < s_lastCount) s_hostEnds += s_lastCount - n;
        s_lastCount = n;
    }
    if (t < s_next) return;
    s_next = t + 3000u;
    const unsigned slot = static_cast<unsigned>(reg.LocalPeerId());
    std::wstring line;
    void* all[16];
    const int n = ue_wrap::world_instances::Find(NS::kNisseClass, all, 16);
    int mirrors = 0;
    void* giftNisse = nullptr;
    for (int i = 0; i < n; ++i) {
        mirrors += coop::world_actor_sync::IsMirroredActor(all[i]) ? 1 : 0;
        void* const anim = AnimOf(all[i]);
        const bool carry = NBool(anim, L"carry");
        if (carry || NBool(all[i], L"gift")) giftNisse = all[i];
        line += L" [" + Material0(all[i]) + L" carry=" + std::to_wstring(carry ? 1 : 0);
        if (host) line += L" served=" + std::to_wstring(SP::ServedSlot(all[i])) + L" mode=" + std::to_wstring(
                          [&] { const int32_t o = R::FindPropertyOffset(R::ClassOf(all[i]), L"mode");
                                return o >= 0 ? static_cast<int>(static_cast<uint8_t*>(all[i])[o]) : -1; }());
        line += L"]";
    }
    void* gifts[64];
    const int g = ue_wrap::world_instances::Find(L"prop_xmasgift_C", gifts, 64);
    float giftToNisse = -1.f;
    ue_wrap::FVector gn{};
    if (giftNisse && E::TryGetActorLocation(giftNisse, gn))
        for (int i = 0; i < g; ++i) {
            const float d = NDist(gn, gifts[i]);
            if (d >= 0.f && (giftToNisse < 0.f || d < giftToNisse)) giftToNisse = d;
        }
    void* const fg = First(FS::kFunguyClass);
    ue_wrap::FVector fa{};
    const bool haveF = fg && E::TryGetActorLocation(fg, fa);
    const ue_wrap::FVector by = haveF ? fa : s_duendeAt;
    const int inground = fg ? (NBool(AnimOf(fg), L"inground") ? 1 : 0) : -1;
    if (host) {
        coop::RemotePlayer* const rp = reg.Puppet(1);
        UE_LOGI("[NISSE] host t=%llu: nisse %d (ends by itself %d), gifts %d, nearest to the gift Nisse %.1f m, slot 1 %.1f m from "
                "the host |%ls | duende %d awoken %d inground %d voice %d, holes %d, spawners %d, slot 1 ragdoll %d | looks %u "
                "drops %u wakes %u voices %u punches %u",
                static_cast<unsigned long long>(t / 1000u), n, s_hostEnds, g, giftToNisse, NDist(mine, p1) , line.c_str(),
                fg ? 1 : 0, NBool(fg, L"awoken") ? 1 : 0, inground, ue_wrap::funguy::VoiceMode(fg),
                CountNear(L"dirthole_C", by, 15.f), CountNear(L"mushroomSpawner_C", by, 15.f),
                rp && rp->valid() && rp->IsRagdollDisplayed() ? 1 : 0, NS::DevLooksSent(), NS::DevDropsSent(),
                FS::DevWakesSent(), FS::DevVoicesSent(), FS::DevPunches());
        return;
    }
    UE_LOGI("[NISSE] slot %u t=%llu: nisse %d (mirrors %d), gifts %d, nearest to the gift Nisse %.1f m |%ls | duende %d mirror "
            "inground %d voice %d, holes %d, spawners %d | looks shown %u, drops shown %u, wakes shown %u, voices shown %u | "
            "refused despawn %llu doors %llu vision %llu",
            slot, static_cast<unsigned long long>(t / 1000u), n, mirrors, g, giftToNisse, line.c_str(), fg ? 1 : 0, inground,
            ue_wrap::funguy::VoiceMode(fg), CountNear(L"dirthole_C", by, 15.f), CountNear(L"mushroomSpawner_C", by, 15.f),
            NS::DevLooksShown(), NS::DevDropsShown(), FS::DevWakesShown(), FS::DevVoicesShown(),
            static_cast<unsigned long long>(coop::spawn_authority::RefusalCount("tomtenisse.tryToDespawn")),
            static_cast<unsigned long long>(coop::spawn_authority::RefusalCount("tomtenisse.timerOpenDoors")),
            static_cast<unsigned long long>(coop::spawn_authority::RefusalCount("tomtenisse.timerVision")));
}

}  // namespace coop::dev::entity_probe::detail
