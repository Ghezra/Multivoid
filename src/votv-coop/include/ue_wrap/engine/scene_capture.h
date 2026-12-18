#pragma once

#include "ue_wrap/core/types.h"

namespace ue_wrap::scene_capture {

bool SetDiffuseOnly(void* light, bool diffuseOnly);
bool HasExpectedSpecular(void* light, bool diffuseOnly);
bool PrepareStill(void* mesh, void* animation, void* capture);
bool CaptureScene(void* capture);

// Game-thread calls. The capture and lights belong to the supplied studio actor.
void* AddCapture(void* owner, void* target);
void* AddPointLight(void* owner, float candelas);
bool SetPosition(void* component, const FVector& location, const FRotator& rotation);
bool ClearPrimitives(void* capture);
bool AddPrimitive(void* capture, void* primitive);
bool IsolatePrimitive(void* primitive);
enum class Source : uint8_t { FinalColorLdr = 2, DeviceDepth = 5 };
bool CaptureScene(void* capture, Source source);
void ReleaseTarget(void* target);

bool GetBounds(void* component, FVector& origin, FVector& extent);
bool PauseAnims(void* component, bool paused);
bool PreparePose(void* component);

}  // namespace ue_wrap::scene_capture
