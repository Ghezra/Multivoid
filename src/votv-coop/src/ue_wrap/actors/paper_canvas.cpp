// ue_wrap/actors/paper_canvas.cpp -- see ue_wrap/actors/paper_canvas.h.

#include "ue_wrap/actors/paper_canvas.h"

#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/types.h"

namespace ue_wrap::paper_canvas {
namespace {

namespace R = ue_wrap::reflection;

// The paper's render target size (setRT's CreateRenderTarget2D, 0.9.0n).
constexpr float kWidth = 210.f, kHeight = 128.f;
// LowEntry's image format for both directions: PNG keeps a pencil line's pixels exact.
constexpr uint8_t kPng = 1;

struct Arr {
    uint8_t* data;
    int32_t num, max;
};

void* RenderTargetOf(void* paper) {
    static int32_t s_off = -1;
    static void* s_cls = nullptr;
    if (!paper || !R::IsLive(paper)) return nullptr;
    if (R::ClassOf(paper) != s_cls) {
        s_cls = R::ClassOf(paper);
        s_off = R::FindPropertyOffset(s_cls, L"rt");
    }
    void* const rt = s_off >= 0 ? *reinterpret_cast<void* const*>(static_cast<const char*>(paper) + s_off) : nullptr;
    return rt && R::IsLive(rt) ? rt : nullptr;
}

struct Fns {
    void* lowEntry = nullptr;   // Default__LowEntryExtendedStandardLibrary
    void* toBytes = nullptr;
    void* toImage = nullptr;
    void* render = nullptr;     // Default__KismetRenderingLibrary
    void* begin = nullptr;
    void* end = nullptr;
    void* drawTex = nullptr;
    bool ok = false;
};
const Fns& Resolve() {
    static Fns f;
    if (f.ok) return f;
    f.lowEntry = R::FindClassDefaultObject(L"LowEntryExtendedStandardLibrary");
    if (void* const le = R::FindClass(L"LowEntryExtendedStandardLibrary")) {
        f.toBytes = R::FindFunction(le, L"TextureRenderTarget2DToBytes");
        f.toImage = R::FindFunction(le, L"BytesToImage");
    }
    f.render = R::FindClassDefaultObject(L"KismetRenderingLibrary");
    if (void* const rl = R::FindClass(L"KismetRenderingLibrary")) {
        f.begin = R::FindFunction(rl, L"BeginDrawCanvasToRenderTarget");
        f.end = R::FindFunction(rl, L"EndDrawCanvasToRenderTarget");
    }
    if (void* const cv = R::FindClass(L"Canvas")) f.drawTex = R::FindFunction(cv, L"K2_DrawTexture");
    f.ok = f.lowEntry && f.toBytes && f.toImage && f.render && f.begin && f.end && f.drawTex;
    if (!f.ok) {
        static bool s_said = false;
        if (!s_said) {
            s_said = true;
            UE_LOGE("paper_canvas: did not resolve (lowEntry=%p toBytes=%p toImage=%p render=%p begin=%p end=%p drawTex=%p)",
                    f.lowEntry, f.toBytes, f.toImage, f.render, f.begin, f.end, f.drawTex);
        }
    }
    return f;
}

}  // namespace

bool ReadPng(void* paper, std::vector<uint8_t>& out) {
    out.clear();
    void* const rt = RenderTargetOf(paper);
    const Fns& f = Resolve();
    if (!rt || !f.ok) return false;
    ParamFrame j(f.toBytes);
    if (!j.valid() || j.ParamOffset(L"ByteArray") < 0) return false;
    j.Set<void*>(L"TextureRenderTarget2D", rt);
    j.Set<uint8_t>(L"ImageFormat", kPng);
    j.Set<int32_t>(L"CompressionQuality", 100);
    if (!Call(f.lowEntry, j)) return false;
    const Arr a = j.Get<Arr>(L"ByteArray");
    if (a.data && a.num > 0) out.assign(a.data, a.data + a.num);
    if (a.data) R::EngineFree(a.data);   // the out copy is ours
    return !out.empty();
}

}  // namespace ue_wrap::paper_canvas
