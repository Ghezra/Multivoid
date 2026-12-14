// coop/dev/break_birth_drill_detail.h -- [dev] what the break-birth drill's two files share: its steps, its bounds, the
// state each mode advances and the helpers every mode calls. Private to coop/dev/break_birth_drill*.cpp.

#pragma once

#include "coop/session/rig_verdict.h"
#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/core/types.h"

#include <cstdint>
#include <string>
#include <vector>

namespace coop::net { class Session; }

namespace coop::dev::break_birth_drill::detail {

inline constexpr const char*    kVerdict  = "break-birth";
inline constexpr const char*    kHead     = "[BREAK-BIRTH] ";
inline constexpr float          kNearCm   = 600.f;    // the shards this near the barrel's spot are the break's
inline constexpr float          kRestCm   = 0.5f;     // a shard that moved less than this since the last check is at rest
inline constexpr uint64_t       kCheckMs  = 250;
inline constexpr uint64_t       kBoundMs  = 150000;   // any step to its event; past it the run says INVALID

enum class Step : uint8_t { Arm, Copy, Rest, Await, DoorSeen, Aim, Swing, Done };

// The step each mode advances, from its start and the next check of a sampled one.
extern Step g_step;
extern uint64_t g_stepMs, g_nextMs;
// The prop a mode spawned or found (its barrel, stump, vent or screwdriver) and the spot it names.
extern ue_wrap::CachedObjRef g_barrel;
extern ue_wrap::FVector g_spot;
// A swinging mode's count and its next swing.
extern int g_swings;
extern uint64_t g_swingMs;

void Next(Step s);
bool Expired();
float Dist(const ue_wrap::FVector& a, const ue_wrap::FVector& b);
// The live actors of `cls` within kNearCm of `at`.
std::vector<void*> Near(const wchar_t* cls, const ue_wrap::FVector& at);
// HOST: the one verdict, said once; the shards near the spot go.
void HostEnds(coop::rig_verdict::Outcome o, const std::string& why);
// CLIENT: a line to the host in the lobby chat, `c1 ...`.
void ClientSays(const std::string& what);

// break_birth_drill_modes.cpp: the stump, vent, comet and vacuum modes, a peer's step each tick.
void HostStumpTick(coop::net::Session* s);
void ClientStumpTick();
void HostVentTick(coop::net::Session* s);
void ClientVentTick();
void HostCometTick(coop::net::Session* s);
void ClientCometTick();
void HostVacuumTick(coop::net::Session* s);
void ClientVacuumTick();

}  // namespace coop::dev::break_birth_drill::detail
