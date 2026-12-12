// src/coop/dev/entity_probe_28.cpp -- part 28 of entity_probe (see coop/dev/entity_probe.h); its arms are told where each is
// defined. TEST-ONLY.

#include "entity_probe_detail.h"   // co-located private header

#include "coop/player/puppet_drive.h"
#include "ue_wrap/actors/lake_glow.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/devices/door_box.h"
#include "ue_wrap/engine/engine_component.h"
#include "ue_wrap/world/world_singleton.h"

#include <cmath>

namespace coop::dev::entity_probe::detail {

namespace {

float Dist(void* a, void* b) {
    ue_wrap::FVector p{}, q{};
    if (!a || !b || !E::TryGetActorLocation(a, p) || !E::TryGetActorLocation(b, q)) return -1.f;
    return std::sqrt((p.X - q.X) * (p.X - q.X) + (p.Y - q.Y) * (p.Y - q.Y) + (p.Z - q.Z) * (p.Z - q.Z)) / 100.f;
}

void* CompOf(void* actor, const wchar_t* name) {
    const int32_t off = actor ? R::FindPropertyOffset(R::ClassOf(actor), name) : -1;
    void* const c = off >= 0 ? *reinterpret_cast<void* const*>(static_cast<const char*>(actor) + off) : nullptr;
    return c && R::IsLive(c) ? c : nullptr;
}

}  // namespace

// VOTVCOOP_ENTITY_PROBE=lakeglow: the lake glow is the host's (coop/interactables/interactable_sync's lake glow lane) and
// its pull takes each machine's own player (coop/player/puppet_identity). HOST 60 s: its glow's SetActive(true); 66 s:
// slot 1 sent into the glow's pulling box; 85 s: SetActive(false). Every peer each 3 s from 62 s (`[LGLOW]`): its glow's
// isActive. Each peer's [PI] lines say the puppet touches of the pull box it refused.
bool LakeGlowMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "lakeglow";
    return v;
}

void LakeGlowStep(coop::net::Session& session, bool host, uint64_t t) {
    namespace LG = ue_wrap::lake_glow;
    if (!LG::EnsureResolved()) return;
    void* const glow = Tools2NearestOf(L"lakeglow_C", ue_wrap::FVector{}, 1e9f);
    static int s_did = 0;
    if (host && glow && s_did == 0 && t >= 60000u && session.IsSlotWorldReady(1)) {
        s_did = 1;
        UE_LOGI("[LGLOW] host: SetActive(true) on %ls (ran=%d)", LG::GetNameKey(glow).c_str(), LG::ApplyActive(glow, true) ? 1 : 0);
    } else if (host && glow && s_did == 1 && t >= 66000u) {
        s_did = 2;
        ue_wrap::FVector at{};
        void* const box = CompOf(glow, L"pulling");
        if (box && E::TryGetComponentLocation(box, at))
            UE_LOGI("[LGLOW] host: slot 1 sent into the pull box at %.0f %.0f %.0f (ok=%d)", at.X, at.Y, at.Z,
                    coop::teleport_client::OrderToPose(session, 1, at, ue_wrap::FRotator{}) ? 1 : 0);
        else
            UE_LOGI("[LGLOW] host: the glow's pull box did not resolve");
    } else if (host && glow && s_did == 2 && t >= 85000u) {
        s_did = 3;
        UE_LOGI("[LGLOW] host: SetActive(false) (ran=%d)", LG::ApplyActive(glow, false) ? 1 : 0);
    }
    static uint64_t s_report = 0;
    if (t >= 56000u && t <= 100000u && t >= s_report) {
        s_report = t + 3000u;
        bool on = false;
        const bool read = glow && LG::TryReadActive(glow, on);
        UE_LOGI("[LGLOW] %s t=%llu: glow here %d, active %d", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u),
                glow ? 1 : 0, read ? (on ? 1 : 0) : -1);
    }
    if (host && t >= 102000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=lockerhead: the gamemode's locker head is the host's, and its scare the opener's
// (coop/interactables/interactable_sync's locker head lane). HOST 60 s: the locker nearest slot 1 given the head flag,
// closed, and the lane told as after the gamemode's roll; SLOT 1 at 68 s opens the locker nearest it. Every peer each 3 s
// from 62 s (`[LHEAD]`): its lockers with the head flag, and the head scares (lockerguy_C begin plays) it spawned.
bool LockerHeadMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "lockerhead";
    return v;
}

namespace {
UE_FACT_FN(kRowLheadGuy, "entity_probe", L"lockerguy_C", L"ReceiveBeginPlay", Declared);
constexpr int kTagLhead = 0x4C484447;   // 'LHDG'
uint32_t g_lheadGuys = 0;
ue_wrap::script_gate::Verdict LheadGuyPre(const ue_wrap::script_gate::Call&) {
    ++g_lheadGuys;
    return ue_wrap::script_gate::Verdict::Run;
}

int HeadsHere() {
    int n = 0;
    for (void* o : R::FindObjectsByClass(L"locker_C")) {
        bool h = false;
        n += o && R::IsLive(o) && ue_wrap::door_box::TryReadHead(o, h) && h;
    }
    return n;
}
}  // namespace

void LockerHeadStep(coop::net::Session& session, bool host, uint64_t t) {
    namespace sg = ue_wrap::script_gate;
    namespace DB = ue_wrap::door_box;
    void* const me = coop::players::Registry::Get().Local();
    if (!me || !DB::EnsureResolved()) return;
    static bool s_watched = false;
    if (!s_watched) {
        s_watched = true;
        UE_LOGI("[LHEAD] the scare watch %s", sg::WatchName(kRowLheadGuy, kTagLhead, &LheadGuyPre, nullptr) ? "taken" : "REFUSED");
    }
    sg::ResolvePendingNames();
    static int s_did = 0;
    if (host && s_did == 0 && t >= 60000u && session.IsSlotWorldReady(1)) {
        ue_wrap::FVector p1{};
        void* const p = coop::puppet_drive::Puppet(1).GetActor();
        void* const locker = p && E::TryGetActorLocation(p, p1) ? Tools2NearestOf(L"locker_C", p1, 1e9f) : nullptr;
        if (locker) {
            s_did = 1;
            bool opened = false;
            DB::TryReadOpened(locker, opened);
            if (opened) DB::ApplyOpened(locker, false);
            const bool wrote = DB::WriteHead(locker, true);
            coop::interactable_sync::OnLockerHeadRoll(ue_wrap::world_singleton::Gamemode());
            UE_LOGI("[LHEAD] host: the head given to %ls, %.1f m from slot 1 (written=%d, was open %d)",
                    DB::GetNameKey(locker).c_str(), Dist(locker, p), wrote ? 1 : 0, opened ? 1 : 0);
        }
    }
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1 && s_did == 0 && t >= 68000u) {
        s_did = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        void* const locker = Tools2NearestOf(L"locker_C", at, 1e9f);
        bool head = false;
        if (locker) DB::TryReadHead(locker, head);
        UE_LOGI("[LHEAD] slot 1: opens %ls, its head here %d (ran=%d)", locker ? DB::GetNameKey(locker).c_str() : L"none",
                head ? 1 : 0, locker && DB::CallAction(locker, me, DB::kToggleAction) ? 1 : 0);
    }
    static uint64_t s_report = 0;
    if (t >= 62000u && t <= 90000u && t >= s_report) {
        s_report = t + 3000u;
        UE_LOGI("[LHEAD] %s t=%llu: heads %d, scares %u", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u),
                HeadsHere(), g_lheadGuys);
    }
    if (host && t >= 92000u) UE_LOGI("[ENTITY] done");
}

}  // namespace coop::dev::entity_probe::detail
