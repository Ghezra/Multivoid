// coop/player/level_visit_cave.cpp -- see coop/player/level_visit_cave.h.

#include "coop/player/level_visit_cave.h"

#include "coop/player/level_visit.h"
#include "coop/player/level_visit_maps.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "ue_wrap/core/asset_load.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_pawn.h"
#include "ue_wrap/facts/function_row.h"

#include <windows.h>

#include <cmath>
#include <cwchar>

namespace coop::level_visit_cave {
namespace {

namespace R  = ue_wrap::reflection;
namespace E  = ue_wrap::engine;
namespace sg = ue_wrap::script_gate;

UE_FACT_FN(kRowSleeped, "level_visit_cave", L"sl_caves_C", L"sleeped", Declared);
constexpr int kTagSleeped = 0x4C564353;  // 'LVCS'

bool g_watching = false;
Sleep g_pending = Sleep::None;

// The sleep in this machine's own cave visit: the body is refused (it would destroy the visitor's pawn and load the menu
// or the world), and its outcome, read as the body reads it, is left for the visit's tick.
sg::Verdict OnSleepedPre(const sg::Call& call) {
    if (_wcsicmp(coop::level_visit::CurrentMap().c_str(), L"sl_caves") != 0 || !call.object) return sg::Verdict::Run;
    static int32_t sLvl = -2;
    if (sLvl == -2) sLvl = R::FindPropertyOffset(R::ClassOf(call.object), L"lvl");
    const float lvl = sLvl >= 0 ? *reinterpret_cast<const float*>(static_cast<const uint8_t*>(call.object) + sLvl) : 0.f;
    // The map's depth is in its own frame; loaded in place it lies kOriginZ below it.
    const float z = E::GetCameraLocation().Z - coop::level_visit_maps::kOriginZ;
    g_pending = z <= lvl ? Sleep::Eaten : Sleep::Kicked;
    UE_LOGI("level_visit_cave: a sleep in the cave at depth %.0f (lvl %.0f) -- %hs; the game's body is refused", z, lvl,
            g_pending == Sleep::Eaten ? "eaten" : "kicked out");
    return sg::Verdict::Cancel;
}

}  // namespace

bool Install() {
    if (!g_watching && sg::IsInstalled() && sg::WatchName(kRowSleeped, kTagSleeped, &OnSleepedPre, nullptr)) {
        g_watching = true;
        UE_LOGI("level_visit_cave: watching sl_caves_C::sleeped -- a sleep in a visited cave is the visit's end");
    }
    return g_watching;
}

Sleep TakeSleep() {
    const Sleep s = g_pending;
    g_pending = Sleep::None;
    return s;
}

namespace {

// HOST: the antibreather at `at` for a minute (the game's own spawn: the NPC lanes show it on every peer).
void SpawnBreather(const ue_wrap::FVector& at, const char* whose) {
    void* cls = ue_wrap::asset_load::LoadObjectByPath(L"/Game/objects/antibreather.antibreather_C");
    void* a = cls ? E::SpawnActor(cls, at) : nullptr;
    if (a) E::SetActorLifeSpan(a, 60.f);
    UE_LOGI("level_visit_cave: the antibreather behind %hs's kicked-out player (%hs)", whose, a ? "spawned" : "NOT spawned");
}

ULONGLONG g_lastAskMs[coop::players::kMaxPeers] = {};

}  // namespace

void BreatherBehind(void* me, coop::net::Session* session) {
    ue_wrap::FVector at{};
    if (!me || !session || !E::TryGetActorLocation(me, at)) return;
    const ue_wrap::FVector f = E::GetActorForwardVector(me);
    const ue_wrap::FVector behind{at.X - f.X * 25.f, at.Y - f.Y * 25.f, at.Z};
    if (session->role() == coop::net::Role::Host) return SpawnBreather(behind, "the host");
    ue_wrap::FRotator rot{};
    E::TryGetActorRotation(me, rot);
    const coop::net::CaveBreatherPayload p{{behind.X, behind.Y, behind.Z}, rot.Yaw};
    const bool sent = session->SendReliable(coop::net::ReliableKind::CaveBreatherAsk, &p, sizeof(p));
    UE_LOGI("level_visit_cave: asked the host for the kick-out's antibreather (sent=%d)", sent ? 1 : 0);
}

void OnBreatherAsk(uint8_t slot, const float at[3], float /*yaw*/) {
    const ULONGLONG now = ::GetTickCount64();
    const bool finite = std::isfinite(at[0]) && std::isfinite(at[1]) && std::isfinite(at[2]) &&
                        std::fabs(at[0]) <= coop::net::kMaxCoord && std::fabs(at[1]) <= coop::net::kMaxCoord &&
                        std::fabs(at[2]) <= coop::net::kMaxCoord;
    if (slot >= coop::players::kMaxPeers || !finite || (g_lastAskMs[slot] && now - g_lastAskMs[slot] < 60000)) {
        UE_LOGW("level_visit_cave: slot %u's antibreather ask refused (a bad place, or one a minute)", slot);
        return;
    }
    g_lastAskMs[slot] = now;
    SpawnBreather({at[0], at[1], at[2]}, "a client");
}

}  // namespace coop::level_visit_cave
