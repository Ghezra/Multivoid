// coop/dev/entity_probe_37.cpp -- the entity probe's open mode: the host's world acts shown on every peer
// (coop/world/world_relay_sync): the blood skeleton, a stepper a client triggers, the Rozital ship's run and attack, the hill
// roller's rumble, the flickering figure, the green-fire puddle and the sky UFOs' jumps.

#include "entity_probe_detail.h"   // co-located private header
#include "coop/config/config.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/world/spawn_authority.h"
#include "coop/world/world_relay_sync.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/engine/engine.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace coop::dev::entity_probe::detail {

namespace E = ue_wrap::engine;
namespace R = ue_wrap::reflection;

// The open arm. Every peer, 50 s and 140 s: the sky UFOs' places (`[OPEN-UFO]`). HOST 55 s: the blood skeleton's
// runTrigger. Slot 1, 60 s: its nearest stepper's runTrigger (asked of the host). HOST 75 s: the Rozital ship's runTrigger;
// 80 s: its sphere's overlap by the host's player. HOST 95 s: a hill roller 10 m off, its box run. HOST 105 s: a puddle
// 15 m off. HOST 115 s: every sky UFO's timer1. HOST 130 s: a flickering figure 20 m off, made as its ticker makes it.
// 150 s: done. Every 3 s (`[OPEN]`) each peer says what it holds.
bool OpenMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "open";
    return v;
}

namespace {

std::vector<void*> OLive(const wchar_t* cls) {
    std::vector<void*> v;
    for (void* o : R::FindObjectsByClass(cls))
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) v.push_back(o);
    return v;
}

int OBool(void* o, const wchar_t* name) {
    int32_t off = -1;
    uint8_t mask = 0;
    if (!o || !R::FindBoolProperty(R::ClassOf(o), name, off, mask) || off < 0) return -1;
    return (static_cast<uint8_t*>(o)[off] & mask) ? 1 : 0;
}

bool ORun(void* obj, const wchar_t* fn) {
    ue_wrap::ParamFrame f(obj ? R::FindDispatchFunctionCached(R::ClassOf(obj), fn) : nullptr);
    return f.valid() && ue_wrap::Call(obj, f);
}

void Ufos(bool host) {
    std::vector<std::pair<float, float>> at;
    for (void* u : OLive(L"skyUfo_C")) {
        ue_wrap::FVector p{};
        if (E::TryGetActorLocation(u, p)) at.push_back({p.X, p.Y});
    }
    std::sort(at.begin(), at.end());
    std::string s;
    char b[64];
    for (const auto& a : at) {
        std::snprintf(b, sizeof(b), "(%.0f, %.0f) ", a.first, a.second);
        s += b;
    }
    UE_LOGI("[OPEN-UFO] %s: %zu UFOs at %s", host ? "host" : "client", at.size(), s.c_str());
}

}  // namespace

void OpenStep(coop::net::Session& session, bool host, uint64_t t) {
    static int s_did = 0, s_mine = 0, s_step = 0;
    static uint64_t s_next = 0;
    auto& reg = coop::players::Registry::Get();
    void* const me = reg.Local();
    if (!me) return;
    ue_wrap::FVector mine{};
    E::TryGetActorLocation(me, mine);
    if (s_mine == 0 && t >= 50000u) {
        s_mine = 1;
        Ufos(host);
    } else if (s_mine == 1 && t >= 140000u) {
        s_mine = 2;
        Ufos(host);
    }
    if (reg.LocalPeerId() == 1 && s_step == 0 && t >= 60000u) {
        s_step = 1;
        const std::vector<void*> st = OLive(L"stepper_C");
        UE_LOGI("[OPEN] slot 1: a stepper's runTrigger (%zu steppers, called=%d)", st.size(), !st.empty() && ORun(st[0], L"runTrigger") ? 1 : 0);
    }
    if (host && s_did == 0 && t >= 55000u && session.IsSlotWorldReady(1)) {
        s_did = 1;
        const std::vector<void*> tr = OLive(L"trigger_bloodSkeleton_C");
        UE_LOGI("[OPEN] host: the blood skeleton's runTrigger (called=%d)", !tr.empty() && ORun(tr[0], L"runTrigger") ? 1 : 0);
    } else if (host && s_did == 1 && t >= 75000u) {
        s_did = 2;
        const std::vector<void*> rz = OLive(L"roz_anim_C");
        UE_LOGI("[OPEN] host: the Rozital ship's runTrigger (called=%d)", !rz.empty() && ORun(rz[0], L"runTrigger") ? 1 : 0);
    } else if (host && s_did == 2 && t >= 80000u) {
        s_did = 3;
        const std::vector<void*> rz = OLive(L"roz_anim_C");
        ue_wrap::ParamFrame f(rz.empty() ? nullptr : R::FindDispatchFunctionCached(R::ClassOf(rz[0]),
            L"BndEvt__Sphere_K2Node_ComponentBoundEvent_0_ComponentBeginOverlapSignature__DelegateSignature"));
        UE_LOGI("[OPEN] host: the Rozital ship's sphere entered by the host (ran=%d)",
                f.valid() && f.Set<void*>(L"OtherActor", me) && ue_wrap::Call(rz[0], f) ? 1 : 0);
    } else if (host && s_did == 3 && t >= 95000u) {
        s_did = 4;
        void* const hr = SpawnStamped(L"hillRollerSpawner_C", ue_wrap::FVector{mine.X + 1000.f, mine.Y, mine.Z});
        UE_LOGI("[OPEN] host: a hill roller 10 m off, its box run (ok=%d ran=%d)", hr ? 1 : 0,
                hr && ORun(hr, L"BndEvt__hillRollerSpawner_Box_K2Node_ComponentBoundEvent_1_ComponentBeginOverlapSignature__"
                               L"DelegateSignature") ? 1 : 0);
    } else if (host && s_did == 4 && t >= 105000u) {
        s_did = 5;
        UE_LOGI("[OPEN] host: a puddle 15 m off (ok=%d)",
                SpawnStamped(L"puddle_C", ue_wrap::FVector{mine.X - 1500.f, mine.Y, mine.Z}) ? 1 : 0);
    } else if (host && s_did == 5 && t >= 115000u) {
        s_did = 6;
        int n = 0;
        for (void* u : OLive(L"skyUfo_C")) n += ORun(u, L"timer1") ? 1 : 0;
        UE_LOGI("[OPEN] host: every sky UFO jumps (%d)", n);
    } else if (host && s_did == 6 && t >= 130000u) {
        s_did = 7;
        // As its ticker makes it, `newvar_6` set before its begin play: a figure made without it ends the game.
        const ue_wrap::FVector fAt{mine.X + 2000.f, mine.Y, mine.Z};
        const CR::Resolved r = CR::ResolveClass(L"NewBlueprint7_C", CR::AnyFamily(), CR::Load::Immediate);
        void* fig = r.state == CR::ClassState::Found && r.cls ? E::BeginDeferredSpawn(r.cls, fAt, ue_wrap::FRotator{}) : nullptr;
        int32_t off = -1;
        uint8_t mask = 0;
        if (fig && R::FindBoolProperty(R::ClassOf(fig), L"newvar_6", off, mask) && off >= 0) static_cast<uint8_t*>(fig)[off] |= mask;
        if (fig && !E::FinishDeferredSpawn(fig, fAt, ue_wrap::FRotator{})) fig = nullptr;
        UE_LOGI("[OPEN] host: a flickering figure 20 m off (ok=%d, newvar_6 at %d)", fig ? 1 : 0, off);
    } else if (host && s_did == 7 && t >= 150000u) {
        s_did = 8;
        UE_LOGI("[ENTITY] done");
    }
    if (t < 48000u || t > 151000u || t < s_next) return;
    s_next = t + 3000u;
    namespace SA = coop::spawn_authority;
    const std::vector<void*> st = OLive(L"stepper_C");
    const std::vector<void*> rz = OLive(L"roz_anim_C");
    ue_wrap::FVector stAt{};
    const bool haveSt = !st.empty() && E::TryGetActorLocation(st[0], stAt);
    UE_LOGI("[OPEN] %s%u t=%llu: blood decals %zu trig %zu | stepper hidden %d at (%.0f, %.0f) | roz active %d gone %d | rollers %zu "
            "| figures %zu | puddles %zu | refused puddle %llu figure %llu error %llu ufo %llu | relay sent %u applied %u asks %u",
            host ? "host" : "slot ", host ? 0u : static_cast<unsigned>(reg.LocalPeerId()), static_cast<unsigned long long>(t / 1000u),
            OLive(L"decal_skeletonBlood_C").size(), OLive(L"trigger_bloodSkeleton_C").size(), st.empty() ? -1 : OBool(st[0], L"bHidden"),
            haveSt ? stAt.X : 0.f, haveSt ? stAt.Y : 0.f, rz.empty() ? -1 : OBool(rz[0], L"active"),
            rz.empty() ? -1 : OBool(rz[0], L"disappeared"), OLive(L"hillRollerSpawner_C").size(), OLive(L"NewBlueprint7_C").size(),
            OLive(L"puddle_C").size(), static_cast<unsigned long long>(SA::RefusalCount("gap.greenfireChecker.ReceiveTick")),
            static_cast<unsigned long long>(SA::RefusalCount("gap.bp7Spawner.ReceiveTick")),
            static_cast<unsigned long long>(SA::RefusalCount("gap.tickerTick.ReceiveTick")),
            static_cast<unsigned long long>(SA::RefusalCount("gap.skyUfo.timer1")), coop::world_relay_sync::DevSent(),
            coop::world_relay_sync::DevApplied(), coop::world_relay_sync::DevAsks());
}

}  // namespace coop::dev::entity_probe::detail
