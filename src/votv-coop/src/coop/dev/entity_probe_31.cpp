// coop/dev/entity_probe_31.cpp -- the entity probe's birchgaze arm (coop/creatures/birch_sync's gaze answer).

#include "entity_probe_detail.h"   // co-located private header
#include "coop/config/config.h"
#include "coop/creatures/birch_sync.h"
#include "coop/net/session.h"
#include "coop/player/player_damage.h"
#include "coop/player/players_registry.h"
#include "coop/session/teleport_client.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_pawn.h"

#include <cmath>
#include <cstdint>
#include <cstring>

namespace coop::dev::entity_probe::detail {

namespace E = ue_wrap::engine;
namespace R = ue_wrap::reflection;

// VOTVCOOP_ENTITY_PROBE=birchgaze: a client's look at the Killer Birch counts. HOST, once slot 1's world is ready and
// t >= 60 s: a birch stamped as its spawner stamps it, 30 m behind the host, which keeps facing away; slot 1 placed 20 m
// behind the host, facing it. SLOT 1, once the birch's copy stands within 15 m: 22 s looking at it, then looking away.
// Each 2 s the host logs the birch's `rendered`, its look times, `angry` and the reads a client's sight answered
// (`[BGAZE]`); 44 s after the spawn the birch ends. Fixed: rendered while slot 1 looks, angry after 10 s of it, unseen
// once slot 1 looks away. Red (birch_gaze_off): never rendered, never angry.
bool BirchGazeMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "birchgaze" || BirchKillMode();
    return v;
}

// VOTVCOOP_ENTITY_PROBE=birchkill: the birchgaze steps, and 16 s after the spawn, the birch angry, slot 1 moved into it;
// slot 1 looks away at 22 s, as before. The host also logs the punches delivered, slot 1's life and its own pause.
// Fixed: the angry birch, unseen for 3 s, kills slot 1 by a delivered punch, and the host plays on unpaused. Red
// (birch_kill_off): slot 1 stands in it unharmed.
bool BirchKillMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "birchkill";
    return v;
}

namespace {

int Bit(void* o, const wchar_t* n) {
    int32_t off = -1;
    uint8_t mask = 0;
    return R::FindBoolProperty(R::ClassOf(o), n, off, mask) ? ((static_cast<const uint8_t*>(o)[off] & mask) ? 1 : 0) : -1;
}

float Flt(void* o, const wchar_t* n) {
    const int32_t off = R::FindPropertyOffset(R::ClassOf(o), n);
    float v = -1.f;
    if (off >= 0) std::memcpy(&v, static_cast<const uint8_t*>(o) + off, sizeof(v));
    return v;
}

// The local player's view turned to `yawDeg`, level.
void Face(float yawDeg) {
    void* const me = coop::players::Registry::Get().Local();
    void* const ctrl = me ? E::GetController(me) : nullptr;
    if (ctrl) E::SetControlRotation(ctrl, ue_wrap::FRotator{0.f, yawDeg, 0.f});
}

}  // namespace

void BirchGazeStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static int s_did = 0;
    static uint64_t s_at = 0, s_next = 0;
    static float s_yaw = 0.f;
    ue_wrap::FVector meAt{};
    E::TryGetActorLocation(me, meAt);
    if (host) {
        if (s_did == 0 && t >= 60000u && session.IsSlotWorldReady(1)) {
            s_did = 1;
            s_at = t;
            void* const ctrl = E::GetController(me);
            s_yaw = ctrl ? E::GetControlRotation(ctrl).Yaw : 0.f;
            const float y = s_yaw * 0.0174532925f, cx = std::cos(y), cy = std::sin(y);
            const ue_wrap::FVector at{meAt.X - 3000.f * cx, meAt.Y - 3000.f * cy, meAt.Z};
            void* const b = SpawnStamped(L"birch_C", at);
            const bool set = b && SetBool(b, L"active", true) && SetBool(b, L"appeared", true);
            const bool moved = coop::teleport_client::OrderToPose(
                session, 1, ue_wrap::FVector{meAt.X - 2000.f * cx, meAt.Y - 2000.f * cy, meAt.Z + 100.f},
                ue_wrap::FRotator{0.f, s_yaw + 180.f, 0.f});
            UE_LOGI("[BGAZE] host: a birch 30 m behind the host (ok=%d set=%d), slot 1 20 m behind, facing it (ok=%d)",
                    b ? 1 : 0, set ? 1 : 0, moved ? 1 : 0);
        }
        if (s_did == 1) Face(s_yaw);   // the host keeps its back to the birch
        static bool s_inside = false;
        if (BirchKillMode() && s_did == 1 && !s_inside && t >= s_at + 16000u) {
            s_inside = true;
            void* const b = First(L"birch_C");
            ue_wrap::FVector bAt{};
            const bool moved = b && E::TryGetActorLocation(b, bAt) &&
                               coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{bAt.X + 40.f, bAt.Y, bAt.Z + 100.f},
                                                                  ue_wrap::FRotator{0.f, s_yaw + 180.f, 0.f});
            UE_LOGI("[BGAZE] host: slot 1 moved into the birch (ok=%d)", moved ? 1 : 0);
        }
        if (s_did == 1 && t >= s_next) {
            s_next = t + 2000u;
            void* const b = First(L"birch_C");
            coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(1);
            ue_wrap::FVector bAt{}, pAt{};
            if (b) E::TryGetActorLocation(b, bAt);
            if (rp && rp->actor()) E::TryGetActorLocation(rp->actor(), pAt);
            const float dx = bAt.X - pAt.X, dy = bAt.Y - pAt.Y;
            if (b)
                UE_LOGI("[BGAZE] host t=%llu: rendered=%d lookAt=%.1f lookAway=%.1f angry=%d (newvar_1=%d active=%d "
                        "appeared=%d bleed=%d); client sight reads %u; slot 1 at %.0f cm, alive %d; delivered %u; host "
                        "paused %d",
                        static_cast<unsigned long long>((t - s_at) / 1000u), Bit(b, L"rendered"), Flt(b, L"lookAtTime"),
                        Flt(b, L"lookAwayTime"), Bit(b, L"angry"), Bit(b, L"NewVar_1"), Bit(b, L"active"),
                        Bit(b, L"appeared"), Bit(b, L"bleed"), coop::birch_sync::DevClientSeenReads(),
                        std::sqrt(dx * dx + dy * dy), coop::players::Registry::Get().SlotAlive(1) ? 1 : 0,
                        coop::player_damage::DeliveredCount(), E::IsGamePaused() ? 1 : 0);
        }
        if (s_did == 1 && t >= s_at + 44000u) {
            s_did = 2;
            void* const b = First(L"birch_C");
            if (b) E::DestroyActor(b);
            UE_LOGI("[BGAZE] host: the birch ended");
            UE_LOGI("[ENTITY] done");
        }
        return;
    }
    if (coop::players::Registry::Get().LocalPeerId() != 1) return;
    void* const b = First(L"birch_C");
    ue_wrap::FVector bAt{};
    if (!b || !E::TryGetActorLocation(b, bAt)) return;
    const float dx = bAt.X - meAt.X, dy = bAt.Y - meAt.Y;
    if (s_did == 0) {
        if (dx * dx + dy * dy > 1500.f * 1500.f) return;
        s_did = 1;
        s_at = t;
        UE_LOGI("[BGAZE] client: the birch's copy at %.0f cm -- looking at it", std::sqrt(dx * dx + dy * dy));
    }
    const float toward = std::atan2(dy, dx) * 57.2957795f;
    if (s_did == 1 && t >= s_at + 22000u) {
        s_did = 2;
        UE_LOGI("[BGAZE] client: looking away");
    }
    Face(s_did == 1 ? toward : toward + 180.f);
}

}  // namespace coop::dev::entity_probe::detail
