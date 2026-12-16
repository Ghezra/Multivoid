// coop/dev/entity_probe_36.cpp -- the entity probe's gaps mode: the flesh room's spit and the ghost car spawner refused on a
// client (coop/world/spawn_authority), the murderfur's dig and hunt (coop/creatures/murderfur_sync), the signal screen's
// visitors (coop/world/screen_visit_sync), and a census of the classes whose part in play their scripts do not show.

#include "entity_probe_detail.h"   // co-located private header
#include "coop/config/config.h"
#include "coop/creatures/murderfur_sync.h"
#include "coop/creatures/served_player.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"
#include "coop/session/teleport_client.h"
#include "coop/world/screen_visit_sync.h"
#include "coop/world/spawn_authority.h"
#include "coop/world/world_actor_sync.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/world/keyed_objects.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace coop::dev::entity_probe::detail {

namespace E  = ue_wrap::engine;
namespace R  = ue_wrap::reflection;
namespace SP = coop::served_player;

// The gaps arm. HOST 45 s: slot 1 ordered 3 m off. Every peer, 50 s: the census (`[GAPS-CENSUS]`); 55 s: each flesh room's
// spitOut; 60 s: the first ghost car spawner's box overlap. HOST 80 s: a dig 2 m from slot 1; slot 1, 86 s: its dig of
// its copy (asked of the host); HOST 92-116 s: attemptDigout every 4 s; 175 s: the murderfurs ended; 180 s: a TARDIS 10 m
// off, its delay 2 s; 200 s: its leave (appear false); 220 s: a Duende on the base toilet; 245 s: done. Every 3 s
// (`[GAPS]`) each peer says what it holds.
bool GapsMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "gaps";
    return v;
}

namespace {

int GInt(void* o, const wchar_t* name) {
    const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), name) : -1;
    return off >= 0 ? *reinterpret_cast<int32_t*>(static_cast<uint8_t*>(o) + off) : -1;
}

void* GSlot1() {
    auto& reg = coop::players::Registry::Get();
    if (reg.LocalPeerId() == 1) return reg.Local();
    coop::RemotePlayer* const rp = reg.Puppet(1);
    return rp && rp->valid() ? rp->GetActor() : nullptr;
}

bool GRun(void* obj, const wchar_t* fn) {
    ue_wrap::ParamFrame f(obj ? R::FindDispatchFunctionCached(R::ClassOf(obj), fn) : nullptr);
    return f.valid() && ue_wrap::Call(obj, f);
}

std::vector<void*> Live(const wchar_t* cls) {
    std::vector<void*> v;
    for (void* o : R::FindObjectsByClass(cls))
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) v.push_back(o);
    return v;
}

// The census: each class's live count, mirror count and first place; a level timer's hour and targets.
void Census(bool host) {
    static const wchar_t* const kCls[] = {L"triggerTimer_C", L"skyUfo_C", L"subPawn_C", L"trigger_bloodSkeleton_C",
                                          L"bloodSkeletonSpawner_C", L"theDryThrongler_C", L"SKEL_C", L"humpscare_C",
                                          L"kelura_C", L"ticker_eyeburn_C", L"ticker_gost_C", L"stepper_C", L"fleshroom_C",
                                          L"ghostcarSpawner_C", L"murderKerfuroDig_C", L"puddle_C", L"roz_anim_C"};
    for (const wchar_t* c : kCls) {
        const std::vector<void*> v = Live(c);
        int mirrors = 0;
        for (void* o : v) mirrors += coop::world_actor_sync::IsMirroredActor(o) ? 1 : 0;
        ue_wrap::FVector at{};
        const bool got = !v.empty() && E::TryGetActorLocation(v[0], at);
        UE_LOGI("[GAPS-CENSUS] %s %ls: %zu live, %d mirrors, first at (%.0f, %.0f, %.0f)", host ? "host" : "client", c, v.size(),
                mirrors, got ? at.X : 0.f, got ? at.Y : 0.f, got ? at.Z : 0.f);
    }
    for (void* tt : Live(L"triggerTimer_C")) {
        const int32_t off = R::FindPropertyOffset(R::ClassOf(tt), L"objects");
        std::wstring names;
        if (off >= 0) {
            void* const* data = *reinterpret_cast<void* const* const*>(static_cast<uint8_t*>(tt) + off);
            const int32_t n = *reinterpret_cast<const int32_t*>(static_cast<uint8_t*>(tt) + off + sizeof(void*));
            for (int32_t i = 0; data && i < n && i < 12; ++i)
                if (data[i] && R::IsLive(data[i])) names += R::ToString(R::NameOf(data[i])) + L"(" + R::ClassNameOf(data[i]) + L") ";
        }
        UE_LOGI("[GAPS-CENSUS] %s timer %ls hour %d invert %d targets: %ls", host ? "host" : "client", R::ToString(R::NameOf(tt)).c_str(),
                GInt(tt, L"hour"), GInt(tt, L"invert") & 0xff, names.c_str());
    }
}

}  // namespace

void GapsStep(coop::net::Session& session, bool host, uint64_t t) {
    static int s_did = 0, s_mine = 0, s_dug = 0;
    static uint64_t s_next = 0;
    static ue_wrap::FVector s_home{};
    auto& reg = coop::players::Registry::Get();
    void* const me = reg.Local();
    if (!me) return;
    void* const p1 = GSlot1();
    ue_wrap::FVector mine{}, at1{};
    E::TryGetActorLocation(me, mine);
    const bool have1 = p1 && E::TryGetActorLocation(p1, at1);
    // Every peer's own steps.
    if (s_mine == 0 && t >= 50000u) {
        s_mine = 1;
        Census(host);
    } else if (s_mine == 1 && t >= 55000u) {
        s_mine = 2;
        int ran = 0;
        const std::vector<void*> rooms = Live(L"fleshroom_C");
        for (void* fr : rooms) ran += GRun(fr, L"spitOut") ? 1 : 0;
        UE_LOGI("[GAPS] %s: each flesh room's spitOut (%zu rooms, %d called)", host ? "host" : "client", rooms.size(), ran);
    } else if (s_mine == 2 && t >= 60000u) {
        s_mine = 3;
        const std::vector<void*> boxes = Live(L"ghostcarSpawner_C");
        UE_LOGI("[GAPS] %s: the first ghost car spawner's box (%zu spawners, called=%d)", host ? "host" : "client", boxes.size(),
                !boxes.empty() && GRun(boxes[0], L"BndEvt__ghostcarSpawner_spawn_K2Node_ComponentBoundEvent_0_"
                                                 L"ComponentBeginOverlapSignature__DelegateSignature") ? 1 : 0);
    }
    if (reg.LocalPeerId() == 1 && s_dug == 0 && t >= 86000u) {
        const std::vector<void*> digs = Live(coop::murderfur_sync::kDigClass);
        if (!digs.empty()) {
            s_dug = 1;
            UE_LOGI("[GAPS] slot 1: its dig of its copy (step %d, called=%d)", GInt(digs[0], L"step"), GRun(digs[0], L"digOut") ? 1 : 0);
        }
    }
    if (host && s_did == 0 && t >= 45000u && session.IsSlotWorldReady(1)) {
        s_did = 1;
        s_home = mine;
        UE_LOGI("[GAPS] host: slot 1 ordered 3 m off (ok=%d)",
                coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{mine.X + 300.f, mine.Y, mine.Z + 50.f},
                                                   ue_wrap::FRotator{}) ? 1 : 0);
    } else if (host && s_did == 1 && t >= 80000u && have1) {
        s_did = 2;
        UE_LOGI("[GAPS] host: a murderfur dig 2 m from slot 1 (ok=%d)",
                SpawnStamped(coop::murderfur_sync::kDigClass, ue_wrap::FVector{at1.X + 200.f, at1.Y, at1.Z - 90.f}) ? 1 : 0);
    } else if (host && s_did >= 2 && s_did < 9 && t >= 92000u + 4000u * static_cast<uint64_t>(s_did - 2)) {
        ++s_did;
        const std::vector<void*> digs = Live(coop::murderfur_sync::kDigClass);
        UE_LOGI("[GAPS] host: the dig's attemptDigout (step %d, called=%d)", digs.empty() ? -1 : GInt(digs[0], L"step"),
                !digs.empty() && GRun(digs[0], L"attemptDigout") ? 1 : 0);
    } else if (host && s_did == 9 && t >= 175000u) {
        s_did = 10;
        int n = 0;
        for (void* m : Live(coop::murderfur_sync::kMurderfurClass)) n += E::DestroyActor(m) ? 1 : 0;
        const ue_wrap::FVector tAt{s_home.X + 1000.f, s_home.Y, s_home.Z - 90.f};
        const CR::Resolved r = CR::ResolveClass(L"tardis_C", CR::AnyFamily(), CR::Load::Immediate);
        void* tard = r.state == CR::ClassState::Found && r.cls ? E::BeginDeferredSpawn(r.cls, tAt, ue_wrap::FRotator{}) : nullptr;
        const float d = 2.f;
        const int32_t off = tard ? R::FindPropertyOffset(R::ClassOf(tard), L"delay") : -1;
        if (off >= 0) std::memcpy(static_cast<uint8_t*>(tard) + off, &d, sizeof(d));
        if (tard && !E::FinishDeferredSpawn(tard, tAt, ue_wrap::FRotator{})) tard = nullptr;
        UE_LOGI("[GAPS] host: %d murderfurs ended; a TARDIS 10 m off (ok=%d)", n, tard ? 1 : 0);
    } else if (host && s_did == 10 && t >= 200000u) {
        s_did = 11;
        const std::vector<void*> ts = Live(L"tardis_C");
        ue_wrap::ParamFrame f(ts.empty() ? nullptr : R::FindDispatchFunctionCached(R::ClassOf(ts[0]), L"appear"));
        UE_LOGI("[GAPS] host: the TARDIS leaves (ran=%d)",
                f.valid() && f.Set<bool>(L"condition", false) && ue_wrap::Call(ts[0], f) ? 1 : 0);
    } else if (host && s_did == 11 && t >= 220000u) {
        s_did = 12;
        void* const toilet = ue_wrap::keyed_objects::Resolve(L"basebathroomtoilet1");
        ue_wrap::FVector at{};
        const bool got = toilet && E::TryGetActorLocation(toilet, at);
        UE_LOGI("[GAPS] host: a Duende on the base toilet (toilet=%d ok=%d)", got ? 1 : 0,
                got && SpawnStamped(L"shitDuende_C", at) ? 1 : 0);
    } else if (host && s_did == 12 && t >= 245000u) {
        s_did = 13;
        UE_LOGI("[ENTITY] done");
    }
    if (t < 48000u || t > 246000u || t < s_next) return;
    s_next = t + 3000u;
    namespace SA = coop::spawn_authority;
    const std::vector<void*> digs = Live(coop::murderfur_sync::kDigClass);
    const std::vector<void*> mfs = Live(coop::murderfur_sync::kMurderfurClass);
    ue_wrap::FVector mfAt{};
    const bool haveMf = !mfs.empty() && E::TryGetActorLocation(mfs[0], mfAt);
    UE_LOGI("[GAPS] %s%u t=%llu: ghostcars %zu | dig %zu step %d | murderfur %zu at (%.0f, %.0f, %.0f) to slot 1 %.1f m served %u "
            "| tardis %zu | duende %zu | refused spit %llu box %llu digtimer %llu mftick %llu sphere %llu tardis %llu | dig "
            "sent %u applied %u asks %u | visit sent %u applied %u",
            host ? "host" : "slot ", host ? 0u : static_cast<unsigned>(reg.LocalPeerId()), static_cast<unsigned long long>(t / 1000u),
            Live(L"ghostcar_C").size(), digs.size(), digs.empty() ? -1 : GInt(digs[0], L"step"), mfs.size(),
            haveMf ? mfAt.X : 0.f, haveMf ? mfAt.Y : 0.f, haveMf ? mfAt.Z : 0.f,
            haveMf && have1 ? std::sqrt((mfAt.X - at1.X) * (mfAt.X - at1.X) + (mfAt.Y - at1.Y) * (mfAt.Y - at1.Y)) / 100.f : -1.f,
            haveMf && host ? SP::ServedSlot(mfs[0]) : 99u, Live(L"tardis_C").size(), Live(L"shitDuende_C").size(),
            static_cast<unsigned long long>(SA::RefusalCount("gap.fleshroom.spitOut")),
            static_cast<unsigned long long>(SA::RefusalCount("gap.ghostcarSpawner.box")),
            static_cast<unsigned long long>(SA::RefusalCount("gap.murderfurDig.attemptDigout")),
            static_cast<unsigned long long>(SA::RefusalCount("gap.murderfur.ReceiveTick")),
            static_cast<unsigned long long>(SA::RefusalCount("gap.murderfur.attackSphere")),
            static_cast<unsigned long long>(SA::RefusalCount("gap.tardis.sphere")), coop::murderfur_sync::DevSent(),
            coop::murderfur_sync::DevApplied(), coop::murderfur_sync::DevAsks(), coop::screen_visit_sync::DevSent(),
            coop::screen_visit_sync::DevApplied());
}

}  // namespace coop::dev::entity_probe::detail
