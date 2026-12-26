// src/coop/dev/entity_probe_creep.cpp -- part of entity_probe (see coop/dev/entity_probe.h): the creep arm. TEST-ONLY.

#include "entity_probe_detail.h"   // co-located private header

#include "coop/dev/drill_chat.h"
#include "coop/player/puppet_drive.h"
#include "coop/props/remote_prop.h"
#include "ue_wrap/core/asset_load.h"

#include <cmath>
#include <cstdio>
#include <string>

namespace coop::dev::entity_probe::detail {
namespace DC = coop::dev::drill_chat;

// VOTVCOOP_ENTITY_PROBE=creep: a resting prop that slides slowly on the host reaches the guests. HOST, once slot 1 lives and
// t >= 40 s: two boxes, the near one 90 cm from slot 1's puppet on its side away from the host's player (inside that
// client's reach, so its slide is the client's to claim, and out of the host's own) and the far one 300 cm before it; 8 s on, both slid sideways 1 cm a second for 10 s, under the 3 cm a read that
// body_push takes for a move; then the word. Slot 1, 4 s after it, says where its copies are. HOST: `rig: VERDICT creep`:
// PASS when both copies are within kOffCm of the host's, INVALID when the host's own boxes did not slide, one stood in the
// host's own reach, the near one left slot 1's or no copy was read. Red: VOTVCOOP_SETTLE_CREEP_OFF=1 (both 10 cm off); coast_fallback_off turns the near one alone.
bool CreepMode() {
    return ArmIs("creep");
}

namespace {

constexpr float kSlideCm = 10.f, kSlideCmS = 1.f;
constexpr float kOffCm = 3.5f;   // a move is told at 3 cm, so a slide's last part under that is not
constexpr float kReachCm = 150.f;   // body_push's kTouchCm: a prop this near the host's player is told of as its push
constexpr uint64_t kTimeoutMs = 60000;

float Apart(const ue_wrap::FVector& a, const ue_wrap::FVector& b) {
    return std::sqrt((a.X - b.X) * (a.X - b.X) + (a.Y - b.Y) * (a.Y - b.Y) + (a.Z - b.Z) * (a.Z - b.Z));
}

void HostStep(coop::net::Session& session, uint64_t t) {
    static int s_step = 0;
    static uint64_t s_at = 0, s_last = 0;
    static void* s_box[2] = {};
    static ue_wrap::FVector s_side{}, s_from[2]{};
    static float s_slid = 0.f;
    static bool s_reach = false;   // a box stood in the host's own reach, or the near one out of slot 1's
    if (s_step == 0) {
        if (t < 40000u || !session.IsSlotWorldReady(1)) return;
        void* const puppet = coop::puppet_drive::Puppet(1).GetActor();
        void* const cls = ue_wrap::asset_load::LoadObjectByPath(L"/Game/objects/prop_box.prop_box_C");
        ue_wrap::FVector at{};
        if (!puppet || !cls || !E::TryGetActorLocation(puppet, at)) return;
        const ue_wrap::FVector f = E::GetActorForwardVector(puppet);
        s_side = ue_wrap::FVector{-f.Y, f.X, 0.f};
        ue_wrap::FVector mine{};
        if (!E::TryGetActorLocation(coop::players::Registry::Get().Local(), mine)) return;
        const float dx = at.X - mine.X, dy = at.Y - mine.Y, l = std::fmax(std::sqrt(dx * dx + dy * dy), 1.f);
        s_box[0] = E::SpawnActor(cls, ue_wrap::FVector{at.X + dx / l * 90.f, at.Y + dy / l * 90.f, at.Z});
        s_box[1] = E::SpawnActor(cls, ue_wrap::FVector{at.X + f.X * 300.f, at.Y + f.Y * 300.f, at.Z});
        s_at = t;
        s_step = 1;
        return;
    }
    for (void* b : s_box)
        if (!b || !R::IsLive(b)) {
            UE_LOGI("rig: VERDICT creep INVALID -- a box is gone on the host");
            s_step = 9;
            ArmDone();
            return;
        }
    if (s_step == 1 && t >= s_at + 8000u) {
        for (int k = 0; k < 2; ++k) E::TryGetActorLocation(s_box[k], s_from[k]);
        s_last = t;
        s_step = 2;
    } else if (s_step == 2) {
        const float by = std::fmin(kSlideCmS * static_cast<float>(t - s_last) / 1000.f, kSlideCm - s_slid);
        s_last = t;
        s_slid += by;
        ue_wrap::FVector mine{};
        E::TryGetActorLocation(coop::players::Registry::Get().Local(), mine);
        ue_wrap::FVector theirs{}, close{};
        void* const puppet = coop::puppet_drive::Puppet(1).GetActor();
        if (!puppet || !E::TryGetActorLocation(puppet, theirs) || !E::TryGetActorLocation(s_box[0], close) ||
            Apart(close, theirs) > kReachCm)
            s_reach = true;
        for (void* b : s_box) {
            ue_wrap::FVector p{};
            if (E::TryGetActorLocation(b, p) && Apart(p, mine) <= kReachCm) s_reach = true;
            if (E::TryGetActorLocation(b, p)) E::SetActorLocation(b, ue_wrap::FVector{p.X + s_side.X * by, p.Y + s_side.Y * by, p.Z});
        }
        if (s_slid < kSlideCm - 0.001f) return;
        const auto& reg = coop::element::Registry::Get();
        char line[64];
        std::snprintf(line, sizeof line, "[CREEP] slid %u %u", reg.EidForActor(s_box[0]), reg.EidForActor(s_box[1]));
        DC::Say(line);
        s_at = t;
        s_step = 3;
    } else if (s_step == 3) {
        std::string rest[2];
        const bool heard = DC::SeenRestOf("[CREEP] c 0 ", &rest[0]) && DC::SeenRestOf("[CREEP] c 1 ", &rest[1]);
        if (!heard && t < s_at + kTimeoutMs) return;
        float slid[2] = {}, off[2] = {-1.f, -1.f};
        for (int k = 0; k < 2; ++k) {
            ue_wrap::FVector here{}, there{};
            E::TryGetActorLocation(s_box[k], here);
            slid[k] = Apart(here, s_from[k]);
            if (heard && std::sscanf(rest[k].c_str(), "%f %f %f", &there.X, &there.Y, &there.Z) == 3) off[k] = Apart(here, there);
        }
        const bool valid = !s_reach && slid[0] > 8.f && slid[1] > 8.f && off[0] >= 0.f && off[1] >= 0.f;
        UE_LOGI("rig: VERDICT creep %s -- the near box slid %.1f cm, slot 1's copy %.1f cm off; the far box slid %.1f cm, slot 1's "
                "copy %.1f cm off", !valid ? "INVALID" : off[0] <= kOffCm && off[1] <= kOffCm ? "PASS" : "FAIL", slid[0], off[0],
                slid[1], off[1]);
        s_step = 9;
        ArmDone();
    }
}

void ClientStep(uint64_t t) {
    static int s_step = 0;
    static uint64_t s_at = 0;
    static unsigned s_eid[2] = {};
    if (s_step == 0) {
        std::string rest;
        if (!DC::SeenRestOf("[CREEP] slid ", &rest) || std::sscanf(rest.c_str(), "%u %u", &s_eid[0], &s_eid[1]) != 2) return;
        s_at = t;
        s_step = 1;
    } else if (s_step == 1 && t >= s_at + 4000u) {
        for (int k = 0; k < 2; ++k) {
            void* const copy = coop::remote_prop::ResolveLiveActorByEid(s_eid[k]);
            ue_wrap::FVector p{};
            char line[80];
            if (copy && E::TryGetActorLocation(copy, p))
                std::snprintf(line, sizeof line, "[CREEP] c %d %.1f %.1f %.1f", k, p.X, p.Y, p.Z);
            else
                std::snprintf(line, sizeof line, "[CREEP] c %d none", k);
            UE_LOGI("%s", line);
            DC::Say(line);
        }
        s_step = 2;
    }
}

}  // namespace

void CreepStep(coop::net::Session& session, bool host, uint64_t t) {
    if (host) HostStep(session, t);
    else if (coop::players::Registry::Get().LocalPeerId() == 1) ClientStep(t);
}

}  // namespace coop::dev::entity_probe::detail
