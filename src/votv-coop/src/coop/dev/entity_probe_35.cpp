// coop/dev/entity_probe_35.cpp -- the entity probe's p5 mode: Krampus's chase on navmesh, a fossilhound's dig-out
// (coop/creatures/hound_sync),
// (coop/creatures/hunt_target), the Cookier's walk (coop/world/cookier_sync) and a client's carry of the living Erie
// (coop/creatures/erie_sync).

#include "entity_probe_detail.h"   // co-located private header
#include "coop/config/config.h"
#include "coop/creatures/erie_sync.h"
#include "coop/creatures/hound_sync.h"
#include "coop/creatures/served_player.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"
#include "coop/session/teleport_client.h"
#include "coop/world/cookier_sync.h"
#include "coop/world/world_actor_sync.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_component.h"
#include "ue_wrap/world/world_instances.h"

#include <cmath>
#include <cstdint>
#include <string>

namespace coop::dev::entity_probe::detail {

namespace E  = ue_wrap::engine;
namespace R  = ue_wrap::reflection;
namespace SP = coop::served_player;

// The p5 arm. HOST 45 s: slot 1 ordered 25 m off (on the base's navmesh; client2 stays by the host). Krampus: 50 s one 15 m
// past slot 1, left to run; 80 s slot 1 sent 2 m from it (its attack radius); 110 s ended. Hound: 115 s one 6 m from slot 1, 3 m up, left to fall and dig out; 140 s ended.
// Trasher: 142 s one at the world's origin (its box is the base); the host moves 80 m from the box and slot 1 into it;
// 170 s ended, the host back. Cookier: 172 s the host's placed Cookier's Run. Erie: 200 s a living Erie 2 m from slot 1;
// slot 1, 205 s: its pick-up (actionOptionIndex 7); 215 s: the grab dropped (dropGrabObject), the drag falls and lands;
// 250 s: done. Every 3 s (`[P5]`) each peer says what it sees.
bool P5Mode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "p5";
    return v;
}

namespace {

bool PBool(void* o, const wchar_t* name) {
    int32_t off = -1;
    uint8_t mask = 0;
    return o && R::FindBoolProperty(R::ClassOf(o), name, off, mask) && off >= 0 && (static_cast<uint8_t*>(o)[off] & mask);
}

int PByte(void* o, const wchar_t* name) {
    const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), name) : -1;
    return off >= 0 ? static_cast<uint8_t*>(o)[off] : -1;
}

int PInt(void* o, const wchar_t* name) {
    const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), name) : -1;
    return off >= 0 ? *reinterpret_cast<int32_t*>(static_cast<uint8_t*>(o) + off) : -1;
}

void* PObj(void* o, const wchar_t* name) {
    const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), name) : -1;
    void* const v = off >= 0 ? *reinterpret_cast<void**>(static_cast<uint8_t*>(o) + off) : nullptr;
    return v && R::IsLive(v) ? v : nullptr;
}

float PDist(const ue_wrap::FVector& p, const ue_wrap::FVector& q) {
    return std::sqrt((p.X - q.X) * (p.X - q.X) + (p.Y - q.Y) * (p.Y - q.Y) + (p.Z - q.Z) * (p.Z - q.Z)) / 100.f;
}

float PDistA(void* a, void* b) {
    ue_wrap::FVector p{}, q{};
    if (!a || !b || !E::TryGetActorLocation(a, p) || !E::TryGetActorLocation(b, q)) return -1.f;
    return PDist(p, q);
}

void* PSlot1() {
    auto& reg = coop::players::Registry::Get();
    if (reg.LocalPeerId() == 1) return reg.Local();
    coop::RemotePlayer* const rp = reg.Puppet(1);
    return rp && rp->valid() ? rp->GetActor() : nullptr;
}

bool PRun(void* obj, const wchar_t* fn) {
    ue_wrap::ParamFrame f(obj ? R::FindDispatchFunctionCached(R::ClassOf(obj), fn) : nullptr);
    return f.valid() && ue_wrap::Call(obj, f);
}

// The first actor of `cls` that is (or is not) a world-actor copy here.
void* FirstKind(const wchar_t* cls, bool mirror) {
    void* all[32];
    const int n = ue_wrap::world_instances::Find(cls, all, 32);
    for (int i = 0; i < n; ++i)
        if (coop::world_actor_sync::IsMirroredActor(all[i]) == mirror) return all[i];
    return nullptr;
}

bool BoxAt(void* trasher, ue_wrap::FVector& at) {
    void* const box = PObj(trasher, L"box");
    return box && E::TryGetComponentLocation(box, at);
}

}  // namespace

void P5Step(coop::net::Session& session, bool host, uint64_t t) {
    static int s_did = 0, s_cdid = 0;
    static uint64_t s_next = 0;
    static ue_wrap::FVector s_home{};
    auto& reg = coop::players::Registry::Get();
    void* const me = reg.Local();
    if (!me) return;
    void* const p1 = PSlot1();
    ue_wrap::FVector mine{}, at1{};
    E::TryGetActorLocation(me, mine);
    const bool have1 = p1 && E::TryGetActorLocation(p1, at1);
    if (host && s_did == 0 && t >= 45000u && session.IsSlotWorldReady(1)) {
        s_did = 1;
        s_home = mine;
        UE_LOGI("[P5] host: slot 1 ordered 25 m off (ok=%d)",
                coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{mine.X + 2500.f, mine.Y, mine.Z + 50.f},
                                                   ue_wrap::FRotator{}) ? 1 : 0);
    } else if (host && s_did == 1 && t >= 50000u && have1) {
        s_did = 2;
        UE_LOGI("[P5] host: a Krampus 15 m past slot 1 (ok=%d)",
                SpawnStamped(L"npc_krampus_C", ue_wrap::FVector{at1.X + 1500.f, at1.Y, at1.Z + 20.f}) ? 1 : 0);
    } else if (host && s_did == 2 && t >= 80000u && have1) {
        s_did = 20;
        ue_wrap::FVector k{};
        void* const kr = First(L"npc_krampus_C");
        const bool got = kr && E::TryGetActorLocation(kr, k);
        UE_LOGI("[P5] host: slot 1 ordered 2 m from the Krampus, into its attack radius (ok=%d)",
                got && coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{k.X + 200.f, k.Y, k.Z + 50.f},
                                                          ue_wrap::FRotator{}) ? 1 : 0);
    } else if (host && s_did == 20 && t >= 110000u && have1) {
        s_did = 3;
        E::DestroyActor(First(L"npc_krampus_C"));
        UE_LOGI("[P5] host: the Krampus ended");
    } else if (host && s_did == 3 && t >= 115000u && have1) {
        s_did = 4;
        UE_LOGI("[P5] host: a fossilhound 6 m from slot 1, 3 m up (ok=%d)",
                SpawnStamped(L"fossilhound_C", ue_wrap::FVector{at1.X + 600.f, at1.Y, at1.Z + 300.f}) ? 1 : 0);
    } else if (host && s_did == 4 && t >= 140000u) {
        s_did = 5;
        E::DestroyActor(First(L"fossilhound_C"));
        void* const tr = SpawnStamped(L"arirTrasher_C", ue_wrap::FVector{0.f, 0.f, 0.f});
        ue_wrap::FVector box{};
        const bool got = tr && BoxAt(tr, box);
        const bool moved = got && E::SetActorLocation(me, ue_wrap::FVector{box.X + 8000.f, box.Y, box.Z + 3000.f});
        const bool sent = got && coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{box.X, box.Y, box.Z + 200.f},
                                                                    ue_wrap::FRotator{});
        UE_LOGI("[P5] host: the hound ended; a trasher (ok=%d, box %d at %.0f,%.0f,%.0f), the host 80 m off (ok=%d), slot 1 into "
                "the box (ok=%d)", tr ? 1 : 0, got ? 1 : 0, box.X, box.Y, box.Z, moved ? 1 : 0, sent ? 1 : 0);
    } else if (host && s_did == 5 && t >= 170000u) {
        s_did = 6;
        E::DestroyActor(First(L"arirTrasher_C"));
        E::SetActorLocation(me, ue_wrap::FVector{s_home.X, s_home.Y, s_home.Z + 50.f});
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_home.X + 2500.f, s_home.Y, s_home.Z + 50.f},
                                           ue_wrap::FRotator{});
        void* const ck = FirstKind(coop::cookier_sync::kCookierClass, false);
        UE_LOGI("[P5] host: the trasher ended, the host home; the Cookier's Run (found=%d, ran=%d)", ck ? 1 : 0,
                ck && PRun(ck, L"Run") ? 1 : 0);
    } else if (host && s_did == 6 && t >= 200000u && have1) {
        s_did = 7;
        UE_LOGI("[P5] host: a living Erie 2 m from slot 1 (ok=%d)",
                SpawnStamped(L"eriePlushLive_C", ue_wrap::FVector{at1.X + 200.f, at1.Y, at1.Z + 30.f}) ? 1 : 0);
    } else if (host && s_did == 7 && t >= 250000u) {
        s_did = 8;
        UE_LOGI("[ENTITY] done");
    }
    // Slot 1's carry of the Erie.
    if (reg.LocalPeerId() == 1) {
        if (s_cdid == 0 && t >= 205000u) {
            void* const erie = First(L"eriePlushLive_C");
            if (erie) {
                s_cdid = 1;
                ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(erie), L"actionOptionIndex"));
                const bool ran = f.valid() && f.Set<void*>(L"player", me) && f.Set<uint8_t>(L"action", 7) && ue_wrap::Call(erie, f);
                UE_LOGI("[P5] slot 1: its pick-up of the Erie (ran=%d)", ran ? 1 : 0);
            }
        } else if (s_cdid == 1 && t >= 215000u) {
            s_cdid = 2;
            void* const grab = PObj(me, L"grabbing_actor");
            UE_LOGI("[P5] slot 1: the grab (%ls) dropped (ran=%d)", grab ? R::ClassNameOf(grab).c_str() : L"none",
                    PRun(me, L"dropGrabObject") ? 1 : 0);
        }
    }
    if (t < 48000u || t > 251000u || t < s_next) return;
    s_next = t + 3000u;
    const unsigned slot = static_cast<unsigned>(reg.LocalPeerId());
    void* const kr = First(L"npc_krampus_C");
    void* const hd = First(L"fossilhound_C");
    void* const tr = First(L"arirTrasher_C");
    void* const ckHost = FirstKind(coop::cookier_sync::kCookierClass, false);
    void* const ckCopy = FirstKind(coop::cookier_sync::kCookierClass, true);
    void* const ck = host ? ckHost : ckCopy;
    ue_wrap::FVector box{}, ckAt{};
    const bool haveBox = tr && BoxAt(tr, box);
    const bool haveCk = ck && E::TryGetActorLocation(ck, ckAt);
    bool ckShown = false;
    if (void* const m = PObj(ck, L"staticmesh")) E::ReadComponentVisible(m, ckShown);
    int eries = 0, drags = 0;
    {
        void* all[32];
        eries = ue_wrap::world_instances::Find(L"eriePlushLive_C", all, 32);
        drags = ue_wrap::world_instances::Find(L"erieDrag_C", all, 32);
    }
    UE_LOGI("[P5] %s%u t=%llu: krampus %d mode %d to slot 1 %.1f m served %u | hound %d hidden %d digout %d | trasher %d served %u "
            "box to me %.1f m, to slot 1 %.1f m, count %d | cookier %d shown %d at (%.0f, %.0f) | erie %d drag %d | I am %s | hound "
            "outs %u/%u hidden %u | cookier %u/%u | erie takes %u lands %u held %u asks %u",
            host ? "host" : "slot ", host ? 0u : slot, static_cast<unsigned long long>(t / 1000u), kr ? 1 : 0, PByte(kr, L"mode"),
            kr && p1 ? PDistA(kr, p1) : -1.f, kr && host ? SP::ServedSlot(kr) : 99u, hd ? 1 : 0, PBool(hd, L"bHidden") ? 1 : 0,
            PBool(hd, L"digout") ? 1 : 0, tr ? 1 : 0, tr && host ? SP::ServedSlot(tr) : 99u, haveBox ? PDist(box, mine) : -1.f,
            haveBox && have1 ? PDist(box, at1) : -1.f, PInt(tr, L"count"), ck ? 1 : 0, ckShown ? 1 : 0, haveCk ? ckAt.X : 0.f,
            haveCk ? ckAt.Y : 0.f, eries, drags, reg.SlotAlive(reg.LocalPeerId()) ? "alive" : "dead",
            coop::hound_sync::DevOutsSent(), coop::hound_sync::DevOutsShown(), coop::hound_sync::DevHidden(),
            coop::cookier_sync::DevSent(), coop::cookier_sync::DevShown(), coop::erie_sync::DevTakes(), coop::erie_sync::DevLands(),
            coop::erie_sync::DevHeld(), coop::erie_sync::DevLandAsks());
}

}  // namespace coop::dev::entity_probe::detail
