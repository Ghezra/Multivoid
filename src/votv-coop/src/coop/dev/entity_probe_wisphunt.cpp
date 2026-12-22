// src/coop/dev/entity_probe_wisphunt.cpp -- part of entity_probe (see coop/dev/entity_probe.h): the wisphunt arm. TEST-ONLY.

#include "entity_probe_detail.h"   // co-located private header

#include "coop/creatures/wisp_attack_sync.h"
#include "coop/dev/director/routes.h"
#include "coop/dev/spawn_npc.h"
#include "coop/player/puppet_drive.h"
#include "ue_wrap/actors/vitals.h"
#include "ue_wrap/actors/wisp.h"
#include "ue_wrap/core/trace.h"

#include <cmath>
#include <string>
#include <vector>

namespace coop::dev::entity_probe::detail {

// VOTVCOOP_ENTITY_PROBE=wisphunt (a report: a killer wisp stood still, grabbed the host in place of the client it hunted, paid
// its escape award and vanished). HOST, once slot 1 lives and t >= 45 s: a killerwisp_C on the nearest NavMesh point 9 m (else
// 7 m) from slot 1 that sees it, its first pick slot 1, the host standing where it joined, beside slot 1. Each second its
// place, its distances and its flags. `rig: VERDICT wisphunt`, 60 s after slot 1's death, or after the spawn: PASS when it
// killed slot 1, never grabbed the host nor hurt it before that, and 10 s after the death lived and had travelled over 2 m since
// it let go, and no client was killed again within 15 s of waking. Reds: wisp_move_off (it stands), wisp_answer_off (it
// grabs the host).
bool WispHuntMode() {
    return ArmIs("wisphunt");
}

void WispHuntStep(coop::net::Session& session, bool host, uint64_t t) {
    if (!host) return;
    namespace W = ue_wrap::wisp;
    static int s_step = 0;
    static void* s_wisp = nullptr;
    static int32_t s_idx = 0;
    static uint64_t s_born = 0, s_died = 0, s_next = 0;
    static float s_hp0 = 0.f, s_path = 0.f, s_pathAt10 = -1.f;
    static uint64_t s_woke[3] = {};
    static bool s_dead[3] = {};
    static bool s_hostGrab = false, s_hostHurt = false, s_aliveAt10 = false, s_again = false;
    static ue_wrap::FVector s_last{};
    auto& reg = coop::players::Registry::Get();
    void* const me = reg.Local();
    void* const puppet = coop::puppet_drive::Puppet(1).GetActor();
    if (!me) return;
    if (s_step == 0) {
        ue_wrap::FVector at{};
        if (t < 45000u || !session.IsSlotWorldReady(1) || !puppet || !E::TryGetActorLocation(puppet, at)) return;
        s_step = 1;
        CR::ResolveClass(L"killerwisp_C", CR::AnyFamily(), CR::Load::Immediate);
        for (const float ring : {900.f, 700.f}) {
            for (const ue_wrap::FVector& p : coop::director::ReachableStandpoints(me, at, ring, 12, 100.f)) {
                if (ue_wrap::trace::LineBlockedStatDyn(me, {p.X, p.Y, p.Z + 60.f}, at) != 0) continue;
                coop::wisp_attack_sync::DevPickFirst(1);
                s_wisp = coop::dev::spawn_npc::SpawnAt(L"killerwisp_C", {p.X, p.Y, p.Z + 60.f});
                break;
            }
            if (s_wisp) break;
        }
        if (!s_wisp) {
            UE_LOGI("rig: VERDICT wisphunt INVALID -- no NavMesh point about slot 1 sees it");
            s_step = 3;
            ArmDone();
            return;
        }
        s_idx = R::InternalIndexOf(s_wisp);
        E::TryGetActorLocation(s_wisp, s_last);
        ue_wrap::vitals::Read(ue_wrap::vitals::Field::Health, &s_hp0);
        s_born = t;
        UE_LOGI("[WHUNT] a killer wisp %.0f cm from slot 1, %.0f from the host (health %.1f)", W::DistanceTo(s_wisp, puppet),
                W::DistanceTo(s_wisp, me), s_hp0);
        return;
    }
    if (s_step != 1) return;
    const bool live = R::IsLiveByIndex(s_wisp, s_idx);
    W::State st;
    ue_wrap::FVector now{};
    if (live && W::ReadState(s_wisp, st) && E::TryGetActorLocation(s_wisp, now)) {
        const float dx = now.X - s_last.X, dy = now.Y - s_last.Y;   // the plane: the lift is not a walk
        s_path += std::sqrt(dx * dx + dy * dy);
        s_last = now;
    }
    float hp = s_hp0;
    ue_wrap::vitals::Read(ue_wrap::vitals::Field::Health, &hp);
    if (!s_died) {
        if (st.grab) s_hostGrab = true;   // the graph's grab is of the host alone
        if (hp < s_hp0 - 1.f) s_hostHurt = true;
        if (!reg.SlotAlive(1)) {
            s_died = t;
            s_path = 0.f;
            UE_LOGI("[WHUNT] slot 1 died %.1f s after the spawn; the wisp lives %d", static_cast<double>(t - s_born) / 1000.0,
                    live ? 1 : 0);
        }
    } else if (s_pathAt10 < 0.f && t >= s_died + 10000u) {
        s_aliveAt10 = live;
        s_pathAt10 = s_path;
    }
    for (uint8_t slot = 1; slot <= 2; ++slot) {
        const bool dead = coop::puppet_drive::Puppet(slot).GetActor() && !reg.SlotAlive(slot);
        if (dead && !s_dead[slot] && s_woke[slot] && t < s_woke[slot] + 15000u) s_again = true;
        if (!dead && s_dead[slot]) s_woke[slot] = t;
        if (dead != s_dead[slot]) UE_LOGI("[WHUNT] slot %u %s", static_cast<unsigned>(slot), dead ? "died" : "woke");
        s_dead[slot] = dead;
    }
    if (t >= s_next) {
        s_next = t + 1000u;
        UE_LOGI("[WHUNT] t=%llu wisp live=%d at (%.0f,%.0f,%.0f) path %.0f, to slot 1 %.0f, to the host %.0f, target %s, try=%d "
                "grab=%d killed=%d; alive %d/%d, host health %.1f",
                static_cast<unsigned long long>((t - s_born) / 1000u), live ? 1 : 0, now.X, now.Y, now.Z, s_path,
                live && puppet ? W::DistanceTo(s_wisp, puppet) : -1.f, live ? W::DistanceTo(s_wisp, me) : -1.f,
                !st.target ? "none" : st.target == me ? "host" : reg.IsPuppet(st.target) ? "client" : "other", st.tryGrab ? 1 : 0,
                st.grab ? 1 : 0, st.killed ? 1 : 0, reg.SlotAlive(0) ? 1 : 0, reg.SlotAlive(1) ? 1 : 0, hp);
    }
    if (s_died ? t < s_died + 60000u : t < s_born + 60000u) return;
    s_step = 3;
    const bool killed = s_died != 0, spared = !s_hostGrab && !s_hostHurt, on = s_aliveAt10 && s_pathAt10 > 200.f;
    UE_LOGI("rig: VERDICT wisphunt %s -- slot 1 %s%s, the host %s, the wisp %s (%.0f cm in the 10 s after)",
            killed && spared && on && !s_again ? "PASS" : "FAIL", killed ? "killed" : "NEVER reached", s_again ? " and a client AGAIN as it woke" : "", spared ? "spared" : "GRABBED or hurt",
            !killed ? "has no kill to go on from" : on ? "hunts on" : s_aliveAt10 ? "STANDS" : "is GONE", s_pathAt10);
    ArmDone();
}

}  // namespace coop::dev::entity_probe::detail
