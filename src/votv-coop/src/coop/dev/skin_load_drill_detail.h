// coop/dev/skin_load_drill_detail.h -- private to skin_load_drill*.cpp: what the drill's plumbing and skins
// (skin_load_drill.cpp) and its arms (skin_load_drill_steps.cpp, skin_load_drill_look.cpp) share. See coop/dev/skin_load_drill.h.

#pragma once

#include "ue_wrap/cooked/skeletal_mesh_data.h"
#include "ue_wrap/core/types.h"

#include <cstdint>
#include <string>
#include <vector>

namespace coop::net { class Session; }

namespace coop::dev::skin_load_drill::detail {

enum class Arm { Off, Cost, Look };

inline constexpr int kSkins = 15;  // the most skins the drill makes at once, and the bodies of the cost arm

// ---- the plumbing (skin_load_drill.cpp) ----------------------------------------------------------------------------------------
Arm ArmOf();                 // the row, resolved once
std::wstring SkinDir();      // the folder of the `.mvskin` files; empty when the row is empty
uint64_t NowMs();
bool Finished();
void Fact(const char* fmt, ...);
// The verdicts, each said once and ending the drill: everything the drill made is taken away first.
void Fail(const char* fmt, ...);
void Invalid(const char* fmt, ...);
void Pass(const char* fmt, ...);

// ---- the skins ------------------------------------------------------------------------------------------------------------------
// Starts the one worker that reads, checks and builds `files` (of the folder) on `skeleton`, and forgets any earlier skins.
void SkinsBegin(const std::vector<std::string>& files, const ue_wrap::skeletal_mesh_package::SkeletonData& skeleton);
enum class Making { Working, Done, Stopped };
// One game-thread step: writes, mounts, loads or textures the next skin the worker has made. Stopped after a verdict.
Making SkinsTick();
int SkinsCount();
const char* SkinFile(int i);
// Puts skin `i` on both body meshes of `body` with its picture; `ms` the time of the calls. False when a call was refused or
// the meshes do not hold it afterwards.
bool SkinWear(void* body, int i, double& ms);
void SkinsDropPins();                 // the mesh and picture of every skin unpinned
void SkinsUnmountAll();
int SkinsListed();                    // how many of the skins' paks the mounted list names; -1 when it cannot be read
int SkinsMeshesAlive();               // by a weak check: the object's slot and serial, never the pointer alone
int SkinsTexturesAlive();
void* SkinMesh(int i);                // the loaded mesh while its slot still holds it, else null
// The first skin mounted again and loaded: true when it is loaded and textured; false when not yet (call again next tick) or
// not at all (`why` says which, and stays empty while waiting).
bool SkinRemount(std::string& why);
// The first skin's pak unmounted (the second mount's). The mesh is left as it is.
bool SkinUnmountFirst();
// Everything of the skins: the worker joined, pins dropped, mounts undone, the built folder emptied. Idempotent.
void SkinsEnd();

// ---- the arms (skin_load_drill_steps.cpp) ---------------------------------------------------------------------------------------
void StepsTick(coop::net::Session& session);
// The bodies destroyed, the frame rate given back and the frame clock stopped. Idempotent.
void StepsCleanup();
void StepsReset();                    // back to the first step
// 1 when a body mesh of `body` was drawn in the last 0.2 s, 0 when neither was, -1 when the engine cannot be asked.
int Drawn(void* body);
// A standing body at `at`, turned to `faceYaw`, collision off, in Dr. Kel's mesh and the local player's animation.
void* SpawnBody(void* local, const ue_wrap::FVector& at, float faceYaw);

// ---- the look arm (skin_load_drill_look.cpp) ------------------------------------------------------------------------------------
void LookTick(void* local);           // one step of the arm, from the landing to its verdict
void LookCleanup();                   // its bodies destroyed, the viewer's movement given back, its frame clock stopped
void LookReset();

}  // namespace coop::dev::skin_load_drill::detail
