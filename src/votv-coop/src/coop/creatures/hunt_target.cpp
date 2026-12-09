// coop/creatures/hunt_target.cpp -- see coop/creatures/hunt_target.h.

#include "coop/creatures/hunt_target.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/creatures/served_player.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/engine/engine.h"

#include <windows.h>

#include <cmath>
#include <cwchar>
#include <vector>

namespace coop::hunt_target {
namespace {

namespace N  = coop::net;
namespace R  = ue_wrap::reflection;
namespace SP = coop::served_player;

// The hunters, each with the player-0 reads its graph makes. Krampus reads two: GetPlayerPawn(0) for its chase and its
// fireballs' aim, and lib.getMainPlayer for the player its attack radius stabs (`stabplayer`); both answer the one it hunts,
// or its stab lands on the host wherever the host stands (Ghezra/Multivoid issue 81).
struct Hunter {
    const wchar_t* cls;
    uint8_t seams;
};
constexpr Hunter kHunters[] = {
    {L"npc_krampus_C", static_cast<uint8_t>(SP::kPlayerPawn | SP::kMainPlayer)},
    {L"superHolyShitAngryBunny_C", SP::kPlayerPawn},
    {L"waspSwarm_C", SP::kPlayerCharacter},
    {L"wendussy_C", SP::kPlayerCharacter},
    // The hunting Ariral (the arirFollower event's): its getTarget is GetPlayerPawn(0) unless a specificTarget is set, and its
    // playerspd matches GetPlayerCharacter(0)'s speed. Served the host alone, it walked off to the host after a client fed it,
    // where in single player it stays with the player.
    {L"npc_arirFollower_C", SP::kPlayerPawn},
};
// [dev] the hunt probe's red (config_registry_rows_dev.inc): Krampus is served through GetPlayerPawn(0) alone.
bool StabOff() {
    static const bool s = coop::config::ResolveFlag(coop::config_registry::rows::hunt_stab_off);
    return s;
}
// [dev] the feedstay probe's red: the hunting Ariral is not served.
bool ArirOff() {
    static const bool s = coop::config::ResolveFlag(coop::config_registry::rows::hunt_arir_off);
    return s;
}
constexpr uint64_t kPeriodMs = 1000;
constexpr float kSwitchCm = 300.f;   // a new target must be this much nearer than the one it has

N::Session* g_session = nullptr;
uint64_t g_nextAt = 0;
uint32_t g_switches = 0;

bool Distance2(void* body, const ue_wrap::FVector& at, float& out) {
    ue_wrap::FVector p{};
    if (!body || !ue_wrap::engine::TryGetActorLocation(body, p)) return false;
    const float dx = p.X - at.X, dy = p.Y - at.Y, dz = p.Z - at.Z;
    out = dx * dx + dy * dy + dz * dz;
    return true;
}

// Slot `slot`'s body: the host's own player for 0, else a puppet with a body and a pose.
void* BodyOf(uint8_t slot) {
    auto& reg = coop::players::Registry::Get();
    if (slot == 0) return reg.Local();
    coop::RemotePlayer* const rp = reg.Puppet(slot);
    return rp && rp->valid() && rp->HasPose() ? rp->GetActor() : nullptr;
}

void ServeAll() {
    static std::vector<void*> s_found;
    for (const Hunter& h : kHunters) {
        if (!SP::SeamsReady(h.seams)) continue;
        if (ArirOff() && std::wcscmp(h.cls, L"npc_arirFollower_C") == 0) continue;
        s_found.clear();
        void* const base = ue_wrap::object_index::IsSeeded() ? ue_wrap::object_index::ClassByName(h.cls) : nullptr;
        if (!base) continue;
        ue_wrap::object_index::ForEachInstanceOfKind(
            base, [](void* ctx, void* o, int32_t) { static_cast<std::vector<void*>*>(ctx)->push_back(o); }, &s_found);
        for (void* a : s_found) {
            ue_wrap::FVector at{};
            if (!a || !R::IsLive(a) || R::NameStartsWith(R::NameOf(a), L"Default__") ||
                !ue_wrap::engine::TryGetActorLocation(a, at))
                continue;
            const uint8_t had = SP::ServedSlot(a);
            float hadD = 3.4e38f;
            if (!Distance2(BodyOf(had), at, hadD)) hadD = 3.4e38f;
            uint8_t want = had;
            float wantD = hadD;
            for (uint8_t slot = 0; slot < N::kMaxPeers; ++slot) {
                float d = 0.f;
                if (slot == had || !Distance2(BodyOf(slot), at, d)) continue;
                if (d < wantD && (hadD >= 3.3e38f || std::sqrt(hadD) - std::sqrt(d) > kSwitchCm)) {
                    want = slot;
                    wantD = d;
                }
            }
            if (want == had) continue;
            if (want == 0) SP::Unserve(a);
            else if (!SP::Serve(a, want, StabOff() ? static_cast<uint8_t>(h.seams & ~SP::kMainPlayer) : h.seams)) continue;
            ++g_switches;
            UE_LOGI("hunt_target: HOST %ls hunts %s%u", h.cls, want ? "slot " : "the host ", static_cast<unsigned>(want));
        }
    }
}

}  // namespace

void Install(N::Session* session) { g_session = session; }

void Tick() {
    if (!g_session || !g_session->running() || !g_session->connected() || g_session->role() != N::Role::Host) return;
    const uint64_t now = ::GetTickCount64();
    if (now < g_nextAt) return;
    g_nextAt = now + kPeriodMs;
    ServeAll();
}

void OnDisconnect() {
    if (g_switches) UE_LOGI("hunt_target: session end -- %u target switch(es)", g_switches);
    g_switches = 0;
    g_session = nullptr;
}

}  // namespace coop::hunt_target
