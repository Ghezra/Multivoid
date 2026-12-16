// coop/dev/entity_probe_38.cpp -- the entity probe's four mode: the level triggers' census, a client's carried Erie seen
// by the others (coop/creatures/erie_sync), the soul's thief Nisse's prop on its copies (coop/creatures/nisse_sync), a
// mid-rain joiner's flesh rain (coop/world/flesh_rain_sync) and the Halloween master's hourly clump for every player
// (coop/world/world_relay_sync).

#include "entity_probe_detail.h"   // co-located private header
#include "coop/config/config.h"
#include "coop/creatures/erie_sync.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"
#include "coop/session/teleport_client.h"
#include "coop/world/world_actor_sync.h"
#include "coop/world/world_relay_sync.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/world/flesh_rain.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace coop::dev::entity_probe::detail {

namespace E = ue_wrap::engine;
namespace R = ue_wrap::reflection;

// The partials arm. HOST 45 s: slot 1 ordered 3 m off; 48 s: a flesh rain (client2 joins during it); 50 s: the level
// triggers' census (`[FOUR-TRIG]`); 60 s: a bulb 5 m off and a thief Nisse over it, holding it; 75 s: the level sound
// trigger_sound2 runs. Slot 1, 72 s: its own fake Grays' box entered (refused). HOST 145 s (the rain over): every clump
// cleared; 158 s: a living Erie 2 m from slot 1. Slot 1, 163 s: its pick-up; 185 s: its drop. HOST 188 s: slot 1 sent
// 40 m off; 193 s: a Halloween clump 10 m over the host. 205 s: done. Every 3 s (`[FOUR]`) each peer says what it holds.
bool PartialsMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "partials";
    return v;
}

namespace {

std::vector<void*> FLive(const wchar_t* cls) {
    std::vector<void*> v;
    for (void* o : R::FindObjectsByClass(cls))
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) v.push_back(o);
    return v;
}

void* FObj(void* o, const wchar_t* name) {
    const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), name) : -1;
    void* const v = off >= 0 ? *reinterpret_cast<void**>(static_cast<uint8_t*>(o) + off) : nullptr;
    return v && R::IsLive(v) ? v : nullptr;
}

float FFloat(void* o, const wchar_t* name) {
    const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), name) : -1;
    float v = -1.f;
    if (off >= 0) std::memcpy(&v, static_cast<uint8_t*>(o) + off, sizeof(v));
    return v;
}

float FDist(void* a, void* b) {
    ue_wrap::FVector p{}, q{};
    if (!a || !b || !E::TryGetActorLocation(a, p) || !E::TryGetActorLocation(b, q)) return -1.f;
    return std::sqrt((p.X - q.X) * (p.X - q.X) + (p.Y - q.Y) * (p.Y - q.Y) + (p.Z - q.Z) * (p.Z - q.Z)) / 100.f;
}

void* FSlot1() {
    auto& reg = coop::players::Registry::Get();
    if (reg.LocalPeerId() == 1) return reg.Local();
    coop::RemotePlayer* const rp = reg.Puppet(1);
    return rp && rp->valid() ? rp->GetActor() : nullptr;
}

bool FRun(void* obj, const wchar_t* fn) {
    ue_wrap::ParamFrame f(obj ? R::FindDispatchFunctionCached(R::ClassOf(obj), fn) : nullptr);
    return f.valid() && ue_wrap::Call(obj, f);
}

// Every level trigger standing: its class, name, place and the targets it runs (its `objects`).
void TriggerCensus() {
    static const wchar_t* const kCls[] = {
        L"trigger_box_C", L"trigger_box_N_C", L"trigger_box_AB_C", L"trigger_box_N_beginEnd_C", L"trigger_box_boxChecker_C",
        L"trigger_box_destroy_C", L"trigger_box_disint_C", L"trigger_box_openMapTransition_C", L"trigger_box_ragdoll_C",
        L"trigger_box_rain_C", L"trigger_button_C", L"trigger_button_cake_C", L"trigger_button_labeled_C",
        L"trigger_collision_C", L"trigger_delay_C", L"trigger_deleteSensor_C", L"trigger_deleter_C",
        L"trigger_destroyByKeys_C", L"trigger_destroyInRadius_C", L"trigger_forceObject_C", L"trigger_fuckUpTransformer_C",
        L"trigger_mover_C", L"trigger_notif_C", L"trigger_openLevel_C", L"trigger_save_C", L"trigger_serverCheck_C",
        L"trigger_sound_C", L"trigger_speaker_2_C", L"trigger_speaker_C", L"trigger_speaker_audio_C", L"trigger_switch_C",
        L"trigger_teleporter_C", L"trigger_unfreeze_C", L"triggerBase_unfreezeProp_C", L"trigger_valvePipe_C",
        L"trigger_virus_C", L"trigger_achievement_C", L"trigger_advancement1_C", L"TriggerBase_C", L"triggerTimer_C",
        L"trigger_ambience_C", L"trigger_forestMoan_C", L"trigger_lockerLooker_C", L"triggerFallingSky_C"};
    int total = 0;
    for (const wchar_t* c : kCls) {
        const std::vector<void*> v = FLive(c);
        total += static_cast<int>(v.size());
        UE_LOGI("[FOUR-TRIG] %ls: %zu", c, v.size());
        int shown = 0;
        for (void* t : v) {
            if (++shown > 30) break;
            ue_wrap::FVector at{};
            E::TryGetActorLocation(t, at);
            std::wstring names;
            const int32_t off = R::FindPropertyOffset(R::ClassOf(t), L"objects");
            if (off >= 0) {
                void* const* data = *reinterpret_cast<void* const* const*>(static_cast<uint8_t*>(t) + off);
                const int32_t n = *reinterpret_cast<const int32_t*>(static_cast<uint8_t*>(t) + off + sizeof(void*));
                for (int32_t i = 0; data && i < n && i < 8; ++i)
                    if (data[i] && R::IsLive(data[i]))
                        names += R::ToString(R::NameOf(data[i])) + L"(" + R::ClassNameOf(data[i]) + L") ";
            }
            UE_LOGI("[FOUR-TRIG]   %ls at (%.0f, %.0f, %.0f) -> %ls", R::ToString(R::NameOf(t)).c_str(), at.X, at.Y, at.Z,
                    names.c_str());
        }
    }
    UE_LOGI("[FOUR-TRIG] %d triggers in all", total);
}

}  // namespace

void PartialsStep(coop::net::Session& session, bool host, uint64_t t) {
    static int s_did = 0, s_cdid = 0;
    static uint64_t s_next = 0;
    auto& reg = coop::players::Registry::Get();
    void* const me = reg.Local();
    if (!me) return;
    void* const p1 = FSlot1();
    ue_wrap::FVector mine{}, at1{};
    E::TryGetActorLocation(me, mine);
    const bool have1 = p1 && E::TryGetActorLocation(p1, at1);
    if (host && s_did == 0 && t >= 45000u && session.IsSlotWorldReady(1)) {
        s_did = 1;
        UE_LOGI("[FOUR] host: slot 1 ordered 3 m off (ok=%d)",
                coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{mine.X + 300.f, mine.Y, mine.Z + 50.f},
                                                   ue_wrap::FRotator{}) ? 1 : 0);
    } else if (host && s_did == 1 && t >= 48000u) {
        s_did = 2;
        void* const rain = ue_wrap::flesh_rain::Begin();
        UE_LOGI("[FOUR] host: a flesh rain (ok=%d)", rain && ue_wrap::flesh_rain::Finish(rain, true) ? 1 : 0);
    } else if (host && s_did == 2 && t >= 50000u) {
        s_did = 3;
        TriggerCensus();
    } else if (host && s_did == 51 && t >= 145000u) {
        s_did = 60;
        int n = 0;
        for (void* c : FLive(L"prop_garbageClump_C")) n += E::DestroyActor(c) ? 1 : 0;
        UE_LOGI("[FOUR] host: the rain's and the drill's clumps cleared (%d), so none touches the carried Erie", n);
    } else if (host && s_did == 60 && t >= 158000u && have1) {
        s_did = 61;
        UE_LOGI("[FOUR] host: a living Erie 2 m from slot 1 (ok=%d)",
                SpawnStamped(L"eriePlushLive_C", ue_wrap::FVector{at1.X + 200.f, at1.Y, at1.Z + 30.f}) ? 1 : 0);
    } else if (host && s_did == 3 && t >= 60000u) {
        s_did = 5;
        void* const bulb = SpawnStamped(L"prop_wireComponent_bulb_C", ue_wrap::FVector{mine.X + 500.f, mine.Y, mine.Z});
        ue_wrap::FVector b{};
        const bool got = bulb && E::TryGetActorLocation(bulb, b);
        const CR::Resolved r = CR::ResolveClass(L"tomtenisse_C", CR::AnyFamily(), CR::Load::Immediate);
        const ue_wrap::FVector nAt{b.X, b.Y, b.Z + 25.f};
        void* n = got && r.state == CR::ClassState::Found && r.cls ? E::BeginDeferredSpawn(r.cls, nAt, ue_wrap::FRotator{}) : nullptr;
        if (n) {
            const int32_t po = R::FindPropertyOffset(R::ClassOf(n), L"pickup");
            if (po >= 0) *reinterpret_cast<void**>(static_cast<uint8_t*>(n) + po) = bulb;
            int32_t ko = -1;
            uint8_t km = 0;
            if (R::FindBoolProperty(R::ClassOf(n), L"keepgift", ko, km) && ko >= 0) static_cast<uint8_t*>(n)[ko] |= km;
            const float blind = 1.f;
            const int32_t vo = R::FindPropertyOffset(R::ClassOf(n), L"visionradius");
            if (vo >= 0) std::memcpy(static_cast<uint8_t*>(n) + vo, &blind, sizeof(blind));
            if (!E::FinishDeferredSpawn(n, nAt, ue_wrap::FRotator{})) n = nullptr;
        }
        UE_LOGI("[FOUR] host: a bulb 5 m off (ok=%d) and a thief Nisse over it (ok=%d, holds=%d)", bulb ? 1 : 0, n ? 1 : 0,
                n && FObj(n, L"giftobject") == bulb ? 1 : 0);
    } else if (host && s_did == 5 && t >= 75000u) {
        s_did = 51;
        void* snd = nullptr;
        for (void* s : FLive(L"trigger_sound_C"))
            if (R::ToString(R::NameOf(s)) == L"trigger_sound2") snd = s;
        UE_LOGI("[FOUR] host: the level sound trigger_sound2 runs (ran=%d)", snd && FRun(snd, L"runTrigger") ? 1 : 0);
    } else if (host && s_did == 61 && t >= 188000u) {
        s_did = 55;
        UE_LOGI("[FOUR] host: slot 1 ordered 40 m off (ok=%d)",
                coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{mine.X + 4000.f, mine.Y, mine.Z + 50.f},
                                                   ue_wrap::FRotator{}) ? 1 : 0);
    } else if (host && s_did == 55 && t >= 193000u) {
        s_did = 62;
        const ue_wrap::FVector cAt{mine.X + 300.f, mine.Y, mine.Z + 1000.f};
        const CR::Resolved r = CR::ResolveClass(L"prop_garbageClump_C", CR::AnyFamily(), CR::Load::Immediate);
        void* cl = r.state == CR::ClassState::Found && r.cls ? E::BeginDeferredSpawn(r.cls, cAt, ue_wrap::FRotator{}) : nullptr;
        if (cl) {
            const int32_t to = R::FindPropertyOffset(R::ClassOf(cl), L"chiptype");
            const int32_t lo = R::FindPropertyOffset(R::ClassOf(cl), L"lifespan");
            const float life = 600.f;
            if (to >= 0) static_cast<uint8_t*>(cl)[to] = 5;
            if (lo >= 0) std::memcpy(static_cast<uint8_t*>(cl) + lo, &life, sizeof(life));
            if (!E::FinishDeferredSpawn(cl, cAt, ue_wrap::FRotator{})) cl = nullptr;
        }
        UE_LOGI("[FOUR] host: a Halloween clump 10 m over the host (ok=%d)", cl ? 1 : 0);
    } else if (host && s_did == 62 && t >= 205000u) {
        s_did = 7;
        UE_LOGI("[ENTITY] done");
    }
    if (reg.LocalPeerId() == 1) {
        if (s_cdid == 3 && t >= 163000u) {
            const std::vector<void*> eries = FLive(L"eriePlushLive_C");
            if (!eries.empty()) {
                s_cdid = 4;
                ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(eries[0]), L"actionOptionIndex"));
                const bool ran = f.valid() && f.Set<void*>(L"player", me) && f.Set<uint8_t>(L"action", 7) && ue_wrap::Call(eries[0], f);
                UE_LOGI("[FOUR] slot 1: its pick-up of the Erie (ran=%d)", ran ? 1 : 0);
            }
        } else if (s_cdid == 4 && t >= 185000u) {
            s_cdid = 5;
            UE_LOGI("[FOUR] slot 1: the grab dropped (ran=%d)", FRun(me, L"dropGrabObject") ? 1 : 0);
        } else if (s_cdid == 0 && t >= 72000u) {
            s_cdid = 3;
            void* box = nullptr;
            for (void* b : FLive(L"trigger_box_N_C"))
                if (R::ToString(R::NameOf(b)) == L"trigger_box_fakeGrays") box = b;
            ue_wrap::ParamFrame f(box ? R::FindDispatchFunctionCached(R::ClassOf(box),
                L"BndEvt__Box_K2Node_ComponentBoundEvent_0_ComponentBeginOverlapSignature__DelegateSignature") : nullptr);
            UE_LOGI("[FOUR] slot 1: its own fake Grays' box entered (found=%d ran=%d)", box ? 1 : 0,
                    f.valid() && f.Set<void*>(L"OtherActor", me) && ue_wrap::Call(box, f) ? 1 : 0);
        }
    }
    if (t < 48000u || t > 206000u || t < s_next) return;
    s_next = t + 3000u;
    int drags = 0, dragMirrors = 0, dragShown = 0;
    float dragTo1 = -1.f;
    for (void* d : FLive(L"erieDrag_C")) {
        ++drags;
        const bool mir = coop::world_actor_sync::IsMirroredActor(d);
        dragMirrors += mir ? 1 : 0;
        bool hidden = false;
        int32_t ho = -1;
        uint8_t hm = 0;
        if (R::FindBoolProperty(R::ClassOf(d), L"bHidden", ho, hm) && ho >= 0) hidden = (static_cast<uint8_t*>(d)[ho] & hm) != 0;
        dragShown += hidden ? 0 : 1;
        if (dragTo1 < 0.f) dragTo1 = FDist(d, p1);
    }
    int thiefHolds = 0, nisses = 0;
    for (void* n : FLive(L"tomtenisse_C")) {
        ++nisses;
        thiefHolds += FObj(n, L"giftobject") ? 1 : 0;
    }
    int halloween = 0, rainClumps = 0;
    for (void* c : FLive(L"prop_garbageClump_C")) {
        const float d = FDist(c, me);
        if (d < 0.f || d > 60.f) continue;
        const float life = FFloat(c, L"lifespan");
        halloween += std::fabs(life - 600.f) < 0.5f ? 1 : 0;
        rainClumps += std::fabs(life - 120.f) < 0.5f ? 1 : 0;
    }
    UE_LOGI("[FOUR] %s%u t=%llu: me (%.0f, %.0f, %.0f) | erie drags %d mirrors %d shown %d to slot 1 %.1f m | nisse %d holding %d | clumps by me: "
            "halloween %d rain %d | rains %zu | erie takes %u lands %u held %u | clumps shared %u",
            host ? "host" : "slot ", host ? 0u : static_cast<unsigned>(reg.LocalPeerId()), static_cast<unsigned long long>(t / 1000u),
            mine.X, mine.Y, mine.Z, drags, dragMirrors, dragShown, dragTo1, nisses, thiefHolds, halloween, rainClumps, FLive(L"event_fleshRain_C").size(),
            coop::erie_sync::DevTakes(), coop::erie_sync::DevLands(), coop::erie_sync::DevHeld(),
            coop::world_relay_sync::DevClumpsShared());
}

}  // namespace coop::dev::entity_probe::detail
