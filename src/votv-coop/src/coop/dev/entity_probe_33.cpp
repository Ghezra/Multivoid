// coop/dev/entity_probe_33.cpp -- the entity probe's hunt5 mode: the host's Krampus, cave Antibreather, Erie zone and angry
// flesh go for a client far from the host (coop/creatures/hunt_target, coop/creatures/erie_hunt_sync).

#include "entity_probe_detail.h"   // co-located private header
#include "coop/config/config.h"
#include "coop/creatures/erie_hunt_sync.h"
#include "coop/creatures/served_player.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/puppet_drive.h"
#include "coop/player/remote_player.h"
#include "coop/session/teleport_client.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/trace.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_component.h"
#include "ue_wrap/engine/engine_pawn.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <cwctype>
#include <string>

namespace coop::dev::entity_probe::detail {

namespace E  = ue_wrap::engine;
namespace R  = ue_wrap::reflection;
namespace SP = coop::served_player;
namespace EH = coop::erie_hunt_sync;

// The hunt5 arm. HOST 45 s: slot 1 ordered 300 m off (client2 stays by the host). Every peer, 60 s: an Erie zone 3 m from
// slot 1 where none stands (a placed zone stands on every machine). HOST 62 s: a Krampus 15 m past slot 1 and a cave
// Antibreather 8 m before it, left to run; 75 s: the zone's rise montage started on the host's zone; 140 s: both ended; 145 s:
// an angry flesh 6 m from slot 1, left to run; 205 s: done. Every 3 s (`[H5]`) each peer says what it sees: the host the
// slots each one is served, Krampus's mode, distance to slot 1 and stab target, the Antibreather's `rendered`, the flesh's
// distance to slot 1 and its `kill`; a client its zones, the rises it played, its copy-trail answers and its own life.
bool Hunt5Mode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "hunt5";
    return v;
}

namespace {

bool H5Bool(void* o, const wchar_t* name) {
    int32_t off = -1;
    uint8_t mask = 0;
    return o && R::FindBoolProperty(R::ClassOf(o), name, off, mask) && off >= 0 && (static_cast<uint8_t*>(o)[off] & mask);
}

int H5Byte(void* o, const wchar_t* name) {
    const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), name) : -1;
    return off >= 0 ? static_cast<uint8_t*>(o)[off] : -1;
}

void* H5Obj(void* o, const wchar_t* name) {
    const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), name) : -1;
    void* const v = off >= 0 ? *reinterpret_cast<void**>(static_cast<uint8_t*>(o) + off) : nullptr;
    return v && R::IsLive(v) ? v : nullptr;
}

float H5Dist(void* a, void* b) {
    ue_wrap::FVector p{}, q{};
    if (!a || !b || !E::TryGetActorLocation(a, p) || !E::TryGetActorLocation(b, q)) return -1.f;
    return std::sqrt((p.X - q.X) * (p.X - q.X) + (p.Y - q.Y) * (p.Y - q.Y) + (p.Z - q.Z) * (p.Z - q.Z)) / 100.f;
}

// Slot 1's body on this machine.
void* Slot1() {
    auto& reg = coop::players::Registry::Get();
    if (reg.LocalPeerId() == 1) return reg.Local();
    coop::RemotePlayer* const rp = reg.Puppet(1);
    return rp && rp->valid() ? rp->GetActor() : nullptr;
}

const char* Whom(void* stab, void* p1) {
    if (!stab) return "none";
    if (stab == coop::players::Registry::Get().Local()) return "the host";
    return stab == p1 ? "slot 1" : "another";
}

// HOST: the zone's rise montage, started as its tick starts it.
bool StartRise(void* zone) {
    void* const comp = H5Obj(zone, L"erieplushrise");
    void* montage = nullptr;
    for (void* o : R::FindObjectsByClass(L"AnimMontage")) {
        if (!o) continue;
        std::wstring n = R::ToString(R::NameOf(o));
        for (wchar_t& ch : n) ch = static_cast<wchar_t>(std::towlower(ch));
        if (n.find(L"erieplushrise") != std::wstring::npos) {
            montage = o;
            break;
        }
    }
    void* const cdo = R::FindClassDefaultObject(L"PlayMontageCallbackProxy");
    ue_wrap::ParamFrame f(cdo ? R::FindDispatchFunctionCached(R::ClassOf(cdo), L"CreateProxyObjectForPlayMontage") : nullptr);
    return comp && montage && f.valid() && f.Set<void*>(L"InSkeletalMeshComponent", comp) &&
           f.Set<void*>(L"MontageToPlay", montage) && f.Set<float>(L"PlayRate", 1.f) && ue_wrap::Call(cdo, f);
}

}  // namespace

void Hunt5Step(coop::net::Session& session, bool host, uint64_t t) {
    static int s_did = 0;
    static bool s_zone = false;
    static uint64_t s_next = 0;
    auto& reg = coop::players::Registry::Get();
    void* const me = reg.Local();
    if (!me) return;
    void* const p1 = Slot1();
    ue_wrap::FVector mine{}, at1{};
    E::TryGetActorLocation(me, mine);
    const bool have1 = p1 && E::TryGetActorLocation(p1, at1);
    if (host && s_did == 0 && t >= 45000u && session.IsSlotWorldReady(1)) {
        s_did = 1;
        static const uint8_t kStatic[] = {0};
        ue_wrap::trace::Hit ground{};
        // VOTVCOOP_H5_NEAR=1: 60 m off, on the base's navmesh, where Krampus can walk (300 m off it has none and teleports).
        static const bool s_near = coop::config::ReadEnv("VOTVCOOP_H5_NEAR") == "1";
        const float gx = mine.X + (s_near ? 6000.f : 30000.f);
        const bool traced = ue_wrap::trace::LineHitForObjects(me, ue_wrap::FVector{gx, mine.Y, mine.Z + 100000.f},
                                                              ue_wrap::FVector{gx, mine.Y, mine.Z - 100000.f}, kStatic, 1,
                                                              nullptr, 0, &ground) && ground.blocked;
        const float gz = traced ? ground.point.Z + 200.f : mine.Z + 2000.f;
        UE_LOGI("[H5] host: slot 1 ordered off, ground %d (ok=%d)", traced ? 1 : 0,
                coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{gx, mine.Y, gz}, ue_wrap::FRotator{}) ? 1 : 0);
    }
    if (!s_zone && t >= 60000u && have1) {
        s_zone = true;
        if (!First(EH::kZoneClass)) {
            void* const cls = R::FindClass(EH::kZoneClass);
            UE_LOGI("[H5] slot %u: an Erie zone 3 m from slot 1 (ok=%d)", static_cast<unsigned>(reg.LocalPeerId()),
                    cls && E::SpawnActor(cls, ue_wrap::FVector{at1.X, at1.Y + 300.f, at1.Z - 80.f}) ? 1 : 0);
        } else {
            UE_LOGI("[H5] slot %u: an Erie zone stands here already", static_cast<unsigned>(reg.LocalPeerId()));
        }
    }
    if (host && s_did == 1 && t >= 62000u && have1) {
        s_did = 2;
        const bool k = SpawnStamped(L"npc_krampus_C", ue_wrap::FVector{at1.X + 1500.f, at1.Y, at1.Z + 20.f}) != nullptr;
        const bool a = SpawnStamped(L"antibreather_C", ue_wrap::FVector{at1.X - 800.f, at1.Y, at1.Z + 20.f}) != nullptr;
        UE_LOGI("[H5] host: a Krampus 15 m past slot 1 (ok=%d) and an Antibreather 8 m before it (ok=%d)", k ? 1 : 0, a ? 1 : 0);
    } else if (host && s_did == 2 && t >= 75000u) {
        s_did = 3;
        UE_LOGI("[H5] host: the zone's rise started (ok=%d)", StartRise(First(EH::kZoneClass)) ? 1 : 0);
    } else if (host && s_did == 3 && t >= 140000u) {
        s_did = 4;
        E::DestroyActor(First(L"npc_krampus_C"));
        E::DestroyActor(First(L"antibreather_C"));
        UE_LOGI("[H5] host: the Krampus and the Antibreather ended");
    } else if (host && s_did == 4 && t >= 145000u && have1) {
        s_did = 5;
        UE_LOGI("[H5] host: an angry flesh 6 m from slot 1 (ok=%d)",
                SpawnStamped(EH::kAngerClass, ue_wrap::FVector{at1.X + 600.f, at1.Y, at1.Z + 20.f}) ? 1 : 0);
    } else if (host && s_did == 5 && t >= 205000u) {
        s_did = 6;
        E::DestroyActor(First(EH::kAngerClass));
        UE_LOGI("[ENTITY] done");
    }
    if (t < 58000u || t > 206000u || t < s_next) return;
    s_next = t + 3000u;
    void* const zone = First(EH::kZoneClass);
    void* const flesh = First(EH::kAngerClass);
    if (host) {
        void* const kr = First(L"npc_krampus_C");
        void* const ab = First(L"antibreather_C");
        UE_LOGI("[H5] host t=%llu: served -- Krampus %u, Antibreather %u, zone %u, flesh %u | Krampus mode %d, to slot 1 %.1f m, "
                "stabs %s | Antibreather rendered %d, to slot 1 %.1f m, chases %s | flesh to slot 1 %.1f m, to the host %.1f m, "
                "kill %d | rises sent %u, kills %u, slot 1 %s",
                static_cast<unsigned long long>(t / 1000u), kr ? SP::ServedSlot(kr) : 99u, ab ? SP::ServedSlot(ab) : 99u,
                zone ? SP::ServedSlot(zone) : 99u, flesh ? SP::ServedSlot(flesh) : 99u, H5Byte(kr, L"mode"), H5Dist(kr, p1),
                Whom(H5Obj(kr, L"stabplayer"), p1), H5Bool(ab, L"rendered") ? 1 : 0, H5Dist(ab, p1), Whom(H5Obj(ab, L"player"), p1),
                H5Dist(flesh, p1), H5Dist(flesh, me), H5Bool(flesh, L"kill") ? 1 : 0, EH::DevRisesSent(), EH::DevAngerKills(),
                reg.SlotAlive(1) ? "alive" : "dead");
        return;
    }
    void* const rise = H5Obj(zone, L"erieplushrise");
    bool hidden = true;
    if (rise) E::ReadComponentHiddenInGame(rise, hidden);
    UE_LOGI("[H5] slot %u t=%llu: zone %d (rise shown %d), rises played %u | flesh %d, to me %.1f m, kill %d, trail answers %u | "
            "I am %s",
            static_cast<unsigned>(reg.LocalPeerId()), static_cast<unsigned long long>(t / 1000u), zone ? 1 : 0, hidden ? 0 : 1,
            EH::DevRisesPlayed(), flesh ? 1 : 0, H5Dist(flesh, me), H5Bool(flesh, L"kill") ? 1 : 0, EH::DevTargetAnswers(),
            reg.SlotAlive(reg.LocalPeerId()) ? "alive" : "dead");
}

}  // namespace coop::dev::entity_probe::detail
