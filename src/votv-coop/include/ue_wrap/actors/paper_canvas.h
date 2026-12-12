// ue_wrap/actors/paper_canvas.h -- a drawable paper's picture (prop_paper_drawable_C), read out.
// Engine-wrapper layer (principle 7): no network or coop state. The entity probe's paper mode reads it; the paper's
// sync is coop/object_content/kinds/paper_drawable.
//
// A drawable paper keeps its drawing in a 210x128 render target, `rt`, made by its setRT and drawn on by the pencil's
// drawing screen. The game saves it through RealtimeImport's TextureRenderTarget2D_ToByteArray and loads it back with
// LoadImageBytes and a canvas K2_DrawTexture onto `rt` at its begin play. Here the picture is read with LowEntry's
// TextureRenderTarget2DToBytes (PNG). Game thread.

#pragma once

#include <cstdint>
#include <vector>

namespace ue_wrap::paper_canvas {

// The paper's picture as PNG bytes. False when the paper has no render target yet or a call did not resolve.
bool ReadPng(void* paper, std::vector<uint8_t>& out);

}  // namespace ue_wrap::paper_canvas
