// ue_wrap/engine/engine_hurt_flash.h -- the puppet's hurt flash: its two body meshes' materials swapped to a gore
// skin and put back. Engine-wrapper layer (principle 7): each call marshals reflected UFunction calls on the
// primitive components, with no gameplay, network or coop state. Game thread. Implementation:
// src/ue_wrap/engine/engine_hurt_flash.cpp.

#pragma once

#include "ue_wrap/core/types.h"

#include <cstdint>
#include <vector>

namespace ue_wrap::engine {

// SavedMaterial (types.h) is (component, slot, original, and a pin on a run-time original); the
// puppet renders two body meshes, the native ACharacter slot and mesh_playerVisible, so the saved
// set spans both. The caller owns the vector, and clearing it releases the pins.
using ue_wrap::SavedMaterial;

// Swap readable material slots to the flash material and save only successful writes.
// Restore retires successful writes and dead components, keeping outstanding slots pinned.
bool ApplyHurtFlashMaterial(void* puppet, std::vector<SavedMaterial>& saved, void* outfit = nullptr);
void* ComponentMaterial(void* comp, int32_t slot);

bool RestoreHurtFlashMaterial(void* puppet, std::vector<SavedMaterial>& saved);

enum class HurtFlashFault { None, Read, Restore };
void SetHurtFlashDrillFault(void* component, HurtFlashFault fault, bool disableGuard = false);

// The material in `slot` of one of the puppet's two visible body meshes (the native character mesh when
// `playerVisible` is false, mesh_playerVisible when true) -- the override when one is set, else the mesh's own --
// or null. Game thread.
void* PuppetBodyMaterial(void* puppet, bool playerVisible, int32_t slot);

// Eager-resolve the hurt material and the material UFunctions once per puppet spawn. Game thread.
void WarmupHurtFlashCache();

// A loaded UMaterialInterface by object name; nullptr if not loaded. Game thread.
void* ResolveMaterialByName(const wchar_t* name);

}  // namespace ue_wrap::engine
