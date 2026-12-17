// coop/dev/entity_probe_40.cpp -- the entity probe's shared mode: the scares and flickers each player met alone, made
// one for all (coop/world/shared_scare_sync).

#include "entity_probe_detail.h"   // co-located private header
#include "coop/config/config.h"
#include "coop/element/registry.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"
#include "coop/session/teleport_client.h"
#include "coop/world/event_fire_sync.h"
#include "coop/world/shared_scare_sync.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/world/keyed_objects.h"

#include <cstdint>
#include <cstring>
#include <vector>

namespace coop::dev::entity_probe::detail {

namespace E = ue_wrap::engine;
namespace R = ue_wrap::reflection;

// The shared arm. HOST 45 s: the host 300 m off, slot 1 at the base; 48 s: a Duende on the toilet (every client makes its
// copy); slot 1, 54 s: its copy's sight run (asked of the host). HOST 62 s: home; 64 s: the low-power flicker's tick run
// until it flicks; 70 s: the lamp blinker's tick run ten times; 80 s: the alien sounds fired (three noisers). HOST 150 s:
// slot 1 sent 5 m from the green-fire checker, the host 300 m off; 155 s: the checker's tick run until it mints a puddle.
// 215 s: done. Every 5 s (`[SHARED]`) each peer says what it holds.
bool SharedMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "shared";
    return v;
}

namespace {

std::vector<void*> SLive(const wchar_t* cls) {
    std::vector<void*> v;
    for (void* o : R::FindObjectsByClass(cls))
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) v.push_back(o);
    return v;
}

int SBool(void* o, const wchar_t* name) {
    int32_t off = -1;
    uint8_t mask = 0;
    if (!o || !R::FindBoolProperty(R::ClassOf(o), name, off, mask) || off < 0) return -1;
    return (static_cast<uint8_t*>(o)[off] & mask) ? 1 : 0;
}

bool SRun(void* obj, const wchar_t* fn) {
    ue_wrap::ParamFrame f(obj ? R::FindDispatchFunctionCached(R::ClassOf(obj), fn) : nullptr);
    return f.valid() && ue_wrap::Call(obj, f);
}

bool STick(void* obj) {
    ue_wrap::ParamFrame f(obj ? R::FindDispatchFunctionCached(R::ClassOf(obj), L"ReceiveTick") : nullptr);
    return f.valid() && f.Set<float>(L"DeltaSeconds", 0.5f) && ue_wrap::Call(obj, f);
}

int SMirrors(const std::vector<void*>& v) {
    int n = 0;
    for (void* o : v) {
        const coop::element::ElementId e = coop::element::Registry::Get().EidForActor(o);
        const coop::element::Element* const el = e != coop::element::kInvalidId ? coop::element::Registry::Get().Get(e) : nullptr;
        n += el && el->IsMirror() ? 1 : 0;
    }
    return n;
}

}  // namespace

void SharedStep(coop::net::Session& session, bool host, uint64_t t) {
    static int s_did = 0, s_c = 0;
    static uint64_t s_next = 0;
    static ue_wrap::FVector s_home{};
    auto& reg = coop::players::Registry::Get();
    void* const me = reg.Local();
    if (!me) return;
    ue_wrap::FVector mine{};
    E::TryGetActorLocation(me, mine);
    namespace SS = coop::shared_scare_sync;
    if (host && s_did == 0 && t >= 45000u && session.IsSlotWorldReady(1)) {
        s_did = 1;
        s_home = mine;
        const bool o1 = coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{mine.X + 300.f, mine.Y, mine.Z + 50.f},
                                                           ue_wrap::FRotator{});
        UE_LOGI("[SHARED] host: slot 1 at the base (ok=%d), the host 300 m off (ok=%d)", o1 ? 1 : 0,
                E::SetActorLocation(me, ue_wrap::FVector{mine.X - 30000.f, mine.Y, mine.Z + 3000.f}) ? 1 : 0);
    } else if (host && s_did == 1 && t >= 48000u) {
        s_did = 2;
        void* const toilet = ue_wrap::keyed_objects::Resolve(L"basebathroomtoilet1");
        ue_wrap::FVector at{};
        ue_wrap::FRotator rot{};
        if (toilet) {
            E::TryGetActorLocation(toilet, at);
            E::TryGetActorRotation(toilet, rot);
        }
        UE_LOGI("[SHARED] host: a Duende on the toilet (ok=%d)", toilet && SpawnStamped(L"shitDuende_C", at) ? 1 : 0);
    } else if (host && s_did == 2 && t >= 62000u) {
        s_did = 3;
        UE_LOGI("[SHARED] host: home (ok=%d)", E::SetActorLocation(me, s_home) ? 1 : 0);
    } else if (host && s_did == 3 && t >= 64000u) {
        s_did = 4;
        const std::vector<void*> fl = SLive(L"ticker_flickerer_C");
        const uint32_t before = SS::DevSent();
        int runs = 0;
        while (!fl.empty() && runs < 300 && SS::DevSent() == before) runs += STick(fl[0]) ? 1 : 0;
        UE_LOGI("[SHARED] host: the flicker's tick run %d times (flickers=%zu, roots=%d, flicked=%d)", runs, fl.size(),
                fl.empty() ? -1 : KrepArrayNum(fl[0], L"roots"), SS::DevSent() != before ? 1 : 0);
    } else if (host && s_did == 4 && t >= 70000u) {
        s_did = 5;
        const std::vector<void*> bl = SLive(L"lampBlinker_C");
        const uint32_t before = SS::DevSent();
        int runs = 0;
        for (int i = 0; i < 10 && !bl.empty(); ++i) runs += STick(bl[0]) ? 1 : 0;
        const int32_t lo = bl.empty() ? -1 : R::FindPropertyOffset(R::ClassOf(bl[0]), L"lamps");
        void* const* const data = lo >= 0 ? *reinterpret_cast<void* const* const*>(static_cast<char*>(bl[0]) + lo) : nullptr;
        UE_LOGI("[SHARED] host: the lamp blinker's tick run %d times (blinkers=%zu, lamps=%d of %ls, lamps sent=%u)", runs,
                bl.size(), bl.empty() ? -1 : KrepArrayNum(bl[0], L"lamps"),
                data && data[0] ? R::ClassNameOf(data[0]).c_str() : L"?", SS::DevSent() - before);
    } else if (host && s_did == 5 && t >= 80000u) {
        s_did = 6;
        UE_LOGI("[SHARED] host: the alien sounds (fired=%d)",
                coop::event_fire_sync::HostFire(coop::event_fire_sync::FireKind::SpecialEvent, L"alienSounds", L"None") ? 1 : 0);
    } else if (host && s_did == 6 && t >= 150000u) {
        s_did = 7;
        const std::vector<void*> ch = SLive(L"greenfireChecker_C");
        ue_wrap::FVector at{};
        const bool got = !ch.empty() && E::TryGetActorLocation(ch[0], at);
        const bool o1 = got && coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + 500.f, at.Y, at.Z + 100.f},
                                                                  ue_wrap::FRotator{});
        UE_LOGI("[SHARED] host: slot 1 sent 5 m from the green-fire checker (ok=%d), the host 300 m off (ok=%d)", o1 ? 1 : 0,
                E::SetActorLocation(me, ue_wrap::FVector{s_home.X - 30000.f, s_home.Y, s_home.Z + 3000.f}) ? 1 : 0);
    } else if (host && s_did == 7 && t >= 155000u) {
        s_did = 8;
        const std::vector<void*> ch = SLive(L"greenfireChecker_C");
        // A standing green fire spawner holds the checker's roll: the drill's world ends its own.
        int ended = 0;
        for (void* g : SLive(L"greenFireSpawner_C")) ended += E::DestroyActor(g) ? 1 : 0;
        UE_LOGI("[SHARED] host: %d green fire spawners ended for the checker's roll", ended);
        int runs = 0;
        while (!ch.empty() && runs < 200 && SLive(L"puddle_C").empty()) runs += STick(ch[0]) ? 1 : 0;
        UE_LOGI("[SHARED] host: the checker's tick run %d times (puddles=%zu)", runs, SLive(L"puddle_C").size());
    } else if (host && s_did == 8 && t >= 215000u) {
        s_did = 9;
        UE_LOGI("[ENTITY] done");
    }
    if (reg.LocalPeerId() == 1 && s_c == 0 && t >= 54000u) {
        const std::vector<void*> d = SLive(L"shitDuende_C");
        if (!d.empty()) {
            s_c = 1;
            UE_LOGI("[SHARED] slot 1: its Duende copy seen (gone before=%d, ran=%d)", SBool(d[0], L"afdsfdgdgd"),
                    SRun(d[0], L"diss") ? 1 : 0);
        }
    }
    if (t < s_next) return;
    s_next = t + 5000u;
    const std::vector<void*> du = SLive(L"shitDuende_C"), no = SLive(L"noiser_C"), pu = SLive(L"puddle_C");
    int fading = 0;
    for (void* d : du) fading += SBool(d, L"afdsfdgdgd") == 1 ? 1 : 0;
    UE_LOGI("[SHARED] %s%u t=%llu: duende %zu fading %d | noisers %zu mirrors %d | puddles %zu mirrors %d | sent %u applied %u | "
            "z %.0f",
            host ? "host" : "slot ", host ? 0u : static_cast<unsigned>(reg.LocalPeerId()), static_cast<unsigned long long>(t / 1000u),
            du.size(), fading, no.size(), SMirrors(no), pu.size(), SMirrors(pu), SS::DevSent(), SS::DevApplied(), mine.Z);
}

}  // namespace coop::dev::entity_probe::detail
