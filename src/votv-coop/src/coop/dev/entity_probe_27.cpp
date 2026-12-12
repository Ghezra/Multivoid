// src/coop/dev/entity_probe_27.cpp -- part 27 of entity_probe (see coop/dev/entity_probe.h); its arms are told where each is
// defined. TEST-ONLY.

#include "entity_probe_detail.h"   // co-located private header

#include "coop/dev/event_trigger.h"
#include "coop/player/puppet_drive.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/engine/engine_component.h"

#include <cmath>
#include <cstring>

namespace coop::dev::entity_probe::detail {

namespace {

float Dist(void* a, void* b) {
    ue_wrap::FVector p{}, q{};
    if (!a || !b || !E::TryGetActorLocation(a, p) || !E::TryGetActorLocation(b, q)) return -1.f;
    return std::sqrt((p.X - q.X) * (p.X - q.X) + (p.Y - q.Y) * (p.Y - q.Y) + (p.Z - q.Z) * (p.Z - q.Z)) / 100.f;
}

int CountLive(const wchar_t* cls) {
    int n = 0;
    for (void* o : R::FindObjectsByClass(cls)) n += o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__");
    return n;
}

bool Slot1At(ue_wrap::FVector& out) {
    void* const p = coop::puppet_drive::Puppet(1).GetActor();
    return p && E::TryGetActorLocation(p, out);
}

}  // namespace

// VOTVCOOP_ENTITY_PROBE=wispvar: the wisp's colour variants touched by slot 1 (coop/player/puppet_identity). HOST, once slot 1
// lives and t >= 60 s: a wisp_blu on slot 1's puppet (its float), 70 s a wisp_red (its blast at itself), 78 s a wisp_g (its
// backrooms teleport), each ended 6 s on. Every peer's [PI] lines say which touches it refused: the host and slot 2 refuse
// the puppet's blu and g, a client refuses every red; the host's red runs (its blast crosses). Slot 1 runs its own touches.
bool WispVarMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "wispvar";
    return v;
}

void WispVarStep(coop::net::Session& session, bool host, uint64_t t) {
    static int s_did = 0;
    struct Arm { uint64_t at; const wchar_t* cls; };
    static const Arm kArms[] = {{60000u, L"wisp_blu_C"}, {70000u, L"wisp_red_C"}, {78000u, L"wisp_g_C"}};
    if (host && s_did < 3 && t >= kArms[s_did].at && session.IsSlotWorldReady(1)) {
        ue_wrap::FVector p1{};
        if (Slot1At(p1)) {
            const bool ok = SpawnStamped(kArms[s_did].cls, ue_wrap::FVector{p1.X, p1.Y, p1.Z + 40.f}) != nullptr;
            UE_LOGI("[WISPV] host: a %ls on slot 1 (ok=%d)", kArms[s_did].cls, ok ? 1 : 0);
            ++s_did;
        }
    }
    static int s_ended = 0;
    if (host && s_ended < s_did && t >= kArms[s_ended].at + 6000u) {
        E::DestroyActor(Tools2NearestOf(kArms[s_ended].cls, ue_wrap::FVector{}, 1e9f));
        ++s_ended;
    }
    static uint64_t s_report = 0;
    if (t >= 62000u && t <= 92000u && t >= s_report) {
        s_report = t + 5000u;
        UE_LOGI("[WISPV] %s t=%llu: blu %d red %d g %d here, explosions %d", host ? "host" : "client",
                static_cast<unsigned long long>(t / 1000u), CountLive(L"wisp_blu_C"), CountLive(L"wisp_red_C"),
                CountLive(L"wisp_g_C"), CountLive(L"explosion_C"));
    }
    if (host && t >= 95000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=hillroll: the hill roller armed by a client (the eventer's hillRoller prank: its spawner, host-only,
// makes its props on the first touch of its box, by any body). HOST 60 s: the event fired; 64 s: slot 1 sent to the centre
// of the spawner's Box component (its place and extent said), the host's player staying where it is; 90 s, if the spawn has
// not run, the host's own player moved there too (the baseline: a body moved into the box). Every peer each 3 s from 62 s
// (`[HROLL]`): the spawner here, whether its spawn ran (the host's watch on hillRollerSpawner_C::Spawn), the host's and
// slot 1's distance to the box.
bool HillRollMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "hillroll";
    return v;
}

namespace {
UE_FACT_FN(kRowHrollSpawn, "entity_probe", L"hillRollerSpawner_C", L"Spawn", Declared);
constexpr int kTagHroll = 0x48524F4C;   // 'HROL'
uint32_t g_hrollSpawns = 0;
ue_wrap::FVector g_hrollBoxAt{};

void* BoxOf(void* spawner) {
    static R::InstanceOffset s_box(L"Box");
    const int32_t off = s_box.Of(spawner);
    void* const c = off >= 0 ? *reinterpret_cast<void* const*>(static_cast<const char*>(spawner) + off) : nullptr;
    return c && R::IsLive(c) ? c : nullptr;
}
const float* BoxExtentOf(void* box) {
    const int32_t off = R::FindPropertyOffset(R::ClassOf(box), L"BoxExtent");
    return off >= 0 ? reinterpret_cast<const float*>(static_cast<const char*>(box) + off) : nullptr;
}
float DistTo(void* a, const ue_wrap::FVector& q) {
    ue_wrap::FVector p{};
    if (!a || !E::TryGetActorLocation(a, p)) return -1.f;
    return std::sqrt((p.X - q.X) * (p.X - q.X) + (p.Y - q.Y) * (p.Y - q.Y) + (p.Z - q.Z) * (p.Z - q.Z)) / 100.f;
}
ue_wrap::script_gate::Verdict HrollPre(const ue_wrap::script_gate::Call&) {
    ++g_hrollSpawns;
    return ue_wrap::script_gate::Verdict::Run;
}
}  // namespace

void HillRollStep(coop::net::Session& session, bool host, uint64_t t) {
    namespace sg = ue_wrap::script_gate;
    namespace ET = coop::dev::event_trigger;
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static bool s_watched = false;
    if (host && !s_watched) {
        s_watched = true;
        UE_LOGI("[HROLL] host: the spawn watch %s", sg::WatchName(kRowHrollSpawn, kTagHroll, &HrollPre, nullptr) ? "taken" : "REFUSED");
    }
    sg::ResolvePendingNames();
    static int s_did = 0;
    if (host && s_did == 0 && t >= 60000u && session.IsSlotWorldReady(1)) {
        s_did = 1;
        bool fired = false;
        for (const ET::EventInfo& ev : ET::Events())
            if (std::strcmp(ev.name, "hillRoller") == 0) fired = ET::Trigger(ev);
        UE_LOGI("[HROLL] host: the hillRoller event fired (ok=%d)", fired ? 1 : 0);
    } else if (host && s_did == 1 && t >= 64000u) {
        void* const sp = Tools2NearestOf(L"hillRollerSpawner_C", ue_wrap::FVector{}, 1e9f);
        void* const box = sp ? BoxOf(sp) : nullptr;
        ue_wrap::FVector at{};
        if (box && ue_wrap::engine::TryGetComponentLocation(box, at)) {
            s_did = 2;
            g_hrollBoxAt = at;
            const bool sent = coop::teleport_client::OrderToPose(session, 1, at, ue_wrap::FRotator{});
            const float* const ext = BoxExtentOf(box);
            UE_LOGI("[HROLL] host: slot 1 sent to the box at %.0f %.0f %.0f, extent %.0f %.0f %.0f (ok=%d), the host %.1f m off",
                    at.X, at.Y, at.Z, ext ? ext[0] : -1.f, ext ? ext[1] : -1.f, ext ? ext[2] : -1.f, sent ? 1 : 0, DistTo(me, at));
        } else if (t >= 70000u) {
            s_did = 2;
            UE_LOGI("[HROLL] host: no hillRollerSpawner_C here -- the drill is void");
        }
    }
    if (host && s_did == 2 && t >= 90000u) {
        s_did = 3;
        if (!g_hrollSpawns) {
            const bool moved = E::TeleportTo(me, g_hrollBoxAt, ue_wrap::FRotator{});
            UE_LOGI("[HROLL] host: no spawn from slot 1 -- the host's own player moved into the box (ok=%d)", moved ? 1 : 0);
        }
    }
    static uint64_t s_report = 0;
    if (t >= 62000u && t <= 110000u && t >= s_report) {
        s_report = t + 3000u;
        void* const sp = Tools2NearestOf(L"hillRollerSpawner_C", ue_wrap::FVector{}, 1e9f);
        void* const p1 = host ? coop::puppet_drive::Puppet(1).GetActor() : me;
        UE_LOGI("[HROLL] %s t=%llu: spawner here %d, spawns run %u, host to the box %.1f m, slot 1 to it %.1f m",
                host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), sp ? 1 : 0, g_hrollSpawns,
                host ? DistTo(me, g_hrollBoxAt) : -1.f, DistTo(p1, g_hrollBoxAt));
    }
    if (host && t >= 112000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=zswing: a zombie's attack on every peer (coop/creatures/npc_montage_relay). HOST 60 s: an
// npc_zombie_C 1.5 m before the host's player, which it attacks; 90 s it ends. The relay's own lines say each montage the
// host's zombie started and each a client's copy played (`npc_montage:`); every peer counts them by its log.
bool ZSwingMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "zswing";
    return v;
}

void ZSwingStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me || !host) return;
    static int s_did = 0;
    if (s_did == 0 && t >= 60000u && session.IsSlotWorldReady(1)) {
        s_did = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        const ue_wrap::FVector f = E::GetActorForwardVector(me);
        const bool ok = SpawnStamped(L"npc_zombie_C", ue_wrap::FVector{at.X + f.X * 150.f, at.Y + f.Y * 150.f, at.Z}) != nullptr;
        UE_LOGI("[ZSWING] host: a zombie 1.5 m before the host (ok=%d)", ok ? 1 : 0);
    } else if (s_did == 1 && t >= 90000u) {
        s_did = 2;
        E::DestroyActor(Tools2NearestOf(L"npc_zombie_C", ue_wrap::FVector{}, 1e9f));
        UE_LOGI("[ZSWING] host: the zombie ended");
    } else if (s_did == 2 && t >= 95000u) {
        s_did = 3;
        UE_LOGI("[ENTITY] done");
    }
}

// VOTVCOOP_ENTITY_PROBE=rufus: a goose's hundred Rufus on every peer. HOST, once slot 1 lives and t >= 60 s: a goose plush
// beside slot 1; 64 s its `broken` run on the host's copy. Every peer counts its live rufus_C each 3 s to 150 s (`[RUFUS]`).
bool RufusMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "rufus";
    return v;
}

void RufusStep(coop::net::Session& session, bool host, uint64_t t) {
    static int s_did = 0;
    if (host && s_did == 0 && t >= 60000u && session.IsSlotWorldReady(1)) {
        ue_wrap::FVector p1{};
        if (Slot1At(p1)) {
            s_did = 1;
            const bool ok = SpawnStamped(L"prop_goose_C", ue_wrap::FVector{p1.X + 150.f, p1.Y, p1.Z + 30.f}) != nullptr;
            UE_LOGI("[RUFUS] host: a goose beside slot 1 (ok=%d)", ok ? 1 : 0);
        }
    } else if (host && s_did == 1 && t >= 64000u) {
        s_did = 2;
        void* const goose = Tools2NearestOf(L"prop_goose_C", ue_wrap::FVector{}, 1e9f);
        ue_wrap::ParamFrame f(goose ? R::FindDispatchFunctionCached(R::ClassOf(goose), L"broken") : nullptr);
        UE_LOGI("[RUFUS] host: the goose broken (ran=%d)", f.valid() && ue_wrap::Call(goose, f) ? 1 : 0);
    }
    static uint64_t s_report = 0;
    if (t >= 62000u && t <= 150000u && t >= s_report) {
        s_report = t + 3000u;
        UE_LOGI("[RUFUS] %s t=%llu: rufus %d", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u),
                CountLive(L"rufus_C"));
    }
    if (host && t >= 152000u) UE_LOGI("[ENTITY] done");
}

}  // namespace coop::dev::entity_probe::detail
