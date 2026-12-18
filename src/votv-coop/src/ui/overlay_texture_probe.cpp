// ui/overlay_texture_probe.cpp -- see ui/overlay_texture_probe.h.

#include "ui/overlay_texture_probe.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/dev/frame_gaps.h"
#include "coop/player/skin_registry.h"
#include "ui/imgui_overlay.h"
#include "ui/overlay_backend.h"
#include "ui/skins_panel.h"
#include "ue_wrap/core/game_thread.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/engine/engine_save.h"
#include "ue_wrap/engine/world_identity.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <thread>

#include "imgui.h"

namespace ui::overlay_texture_probe {
namespace {

namespace backend = ui::overlay_backend;
using Counts = backend::TextureCounts;

enum class Stage : uint8_t { Unread, Idle, Upload, Verdict, Reuse, ReuseVerdict, Drain,
                             SkinReady, SkinStale, SkinCapture, SkinTravel, SkinDrain, Hard, Done };
Stage g_stage = Stage::Unread;
bool  g_leak = false;       // the red arm: the release is skipped
void* g_stale = nullptr;    // the handle of the first texture, kept after its release
void* g_second = nullptr;   // the texture uploaded after the first one's slot was free again
bool  g_secondRelease = false;  // the second release of the first handle has been made
Counts g_base{};            // the backend's counts before the first upload (the skin previews may hold some)
Counts g_beforeReuse{};     // the counts the reuse step started from
unsigned g_frames = 0;      // frames spent in the current stage, the bound that makes a run INVALID

namespace skins = coop::skins;
namespace thumbs = coop::skin_thumbnails;
namespace panel = ui::skins_panel;
namespace world = ue_wrap::world_identity;
namespace gaps = coop::dev::frame_gaps;

constexpr std::array kSkins{skins::kNativeSkinName, "walter_v1sc", "kerfur_omega", "kerfur_omega:maid",
                            "kerfur_gamer", "kerfur_gamer:maid"};
constexpr size_t kImages = kSkins.size() + 2 * (thumbs::kGamerFrames - 1);
unsigned g_phase = 0;
std::vector<uint8_t> g_reference;
std::array<void*, kSkins.size()> g_tiles{};
size_t g_image = 0;
size_t g_skinIndex = 0;
std::array<uint64_t, kImages> g_hashes{};
bool g_skipWorldRelease = false;
std::atomic<int> g_travel{0};
uint64_t g_skinWorld = 0;
float g_peakCapture = 0.f, g_peakReadback = 0.f;
std::atomic<bool> g_hosting{false};
bool g_cost = false, g_warm = false;
uint64_t g_begin = 0, g_lastPass = 0, g_minSpacing = UINT64_MAX;
enum class HardStep { Stall, Cap, Retry, Close, Bounds, Hold, Refresh, Idle, Wake, Fill, Replace, Disconnect, Drain, Resume };
HardStep g_step = HardStep::Stall;
unsigned g_capFailures = 0;
std::chrono::steady_clock::time_point g_capAt{};
bool g_hard = false;
std::atomic<bool> g_disconnected{false};
uint64_t g_beforeDisconnect = 0;
unsigned g_extra = 0;
std::array<void*, 2 * thumbs::kGamerFrames> g_loops{};

constexpr unsigned kSide = 8;
constexpr size_t   kBytes = static_cast<size_t>(kSide) * kSide * 4;
// A bound, never a verdict: DX12 frees a release when its fence passes and Vulkan once ImGui has destroyed
// the image (a few frames), and a swapchain re-arm refuses uploads for a few. Past it the run says INVALID.
constexpr unsigned kMaxFrames = 600;

void ReadArm() {
    const std::string arm = coop::config::ResolveEnum(::coop::config_registry::rows::overlay_texture_probe);
    g_leak = arm == "leak";
    g_skipWorldRelease = arm == "skins_leak";
    g_hard = arm.starts_with("hard_");
    g_cost = arm == "skins_cost";
    g_stage = (arm == "upload" || g_leak) ? Stage::Upload : Stage::Idle;
    if (arm == "skins" || arm == "skins_plain" || arm == "skins_frozen" || arm == "skins_pacing" ||
        g_skipWorldRelease || g_hard || g_cost)
        g_stage = Stage::SkinReady;
    if (g_stage == Stage::Upload)
        UE_LOGI("[TEX-PROBE] armed (%s): the verdict comes from the backend's own texture count", arm.c_str());
}

// A checker of two colours, so a drawn frame is visibly this block and not a blank.
void FillPixels(uint8_t* px) {
    for (unsigned y = 0; y < kSide; ++y)
        for (unsigned x = 0; x < kSide; ++x) {
            uint8_t* p = px + (static_cast<size_t>(y) * kSide + x) * 4;
            const bool on = ((x ^ y) & 1u) != 0;
            p[0] = on ? 0x20 : 0xE0;  // B
            p[1] = on ? 0xA0 : 0x40;  // G
            p[2] = on ? 0xE0 : 0x20;  // R
            p[3] = 0xFF;              // A
        }
}

const char* Rhi() { return backend::Kind() ? backend::Kind() : "?"; }

void Fail(const char* what) {
    UE_LOGE("[TEX-PROBE] FAIL: %s on %s", what, Rhi());
    g_stage = Stage::Done;
}

// Neither FAIL nor PASS: the run could not decide (an environment state, not a defect of the call).
void Invalid(const char* what) {
    UE_LOGW("[TEX-PROBE] INVALID: %s on %s", what, Rhi());
    g_stage = Stage::Done;
}

// The backend's counts; INVALID and false when it refuses to give them (not the render thread).
bool Read(Counts& out) {
    const std::optional<Counts> c = backend::CountTextures();
    if (!c) {
        Invalid("the backend gave no texture count (not the render thread, or no backend selected)");
        return false;
    }
    out = *c;
    return true;
}

bool Same(const Counts& a, const Counts& b) { return a.live == b.live && a.releasing == b.releasing; }

bool HasRef(void* handle) {
    const ImTextureRef r = backend::TextureRef(handle);
    return r._TexData || r._TexID != ImTextureID_Invalid;
}

// The refusals the calls owe, judged on the backend's count and the returned handle, with the
// once-only warnings left unspent: an upload and a release from another thread, a buffer shorter than
// w*h*4, a side over the cap. None may return a handle or move the count.
bool RefusalsHold(const uint8_t* px, void* held) {
    Counts before{};
    if (!Read(before)) return true;  // already INVALID; the caller sees the stage change
    backend::SetQuietRefusals(true);
    void* offThread = reinterpret_cast<void*>(1);
    std::thread t([&] {
        offThread = backend::CreateTextureFromBgra(px, kBytes, kSide, kSide);
        backend::DestroyTexture(held);
    });
    t.join();
    void* shortBuf = backend::CreateTextureFromBgra(px, kBytes - 1, kSide, kSide);
    void* wide = backend::CreateTextureFromBgra(px, kBytes, 4097, 1);
    backend::SetQuietRefusals(false);
    Counts after{};
    if (!Read(after)) return true;
    const bool ok = !offThread && !shortBuf && !wide && Same(after, before);
    if (!ok)
        UE_LOGE("[TEX-PROBE] refusals: off-thread upload=%s short-buffer=%s oversize=%s, count %d/%d -> %d/%d",
                offThread ? "ACCEPTED" : "refused", shortBuf ? "ACCEPTED" : "refused", wide ? "ACCEPTED" : "refused",
                before.live, before.releasing, after.live, after.releasing);
    return ok;
}

// Releases a handle that is not live and reports whether the backend's counts stayed where they were.
bool StaleReleaseIsInert(void* handle) {
    Counts before{}, after{};
    if (!Read(before)) return true;
    backend::SetQuietRefusals(true);
    backend::DestroyTexture(handle);
    backend::SetQuietRefusals(false);
    if (!Read(after)) return true;
    return Same(before, after);
}

void DrawBlock(void* handle) {
    // Foreground list: it needs no window, so the block draws whatever surface is open.
    ImGui::GetForegroundDrawList()->AddImage(backend::TextureRef(handle), ImVec2(16, 16),
                                             ImVec2(16 + 8 * kSide, 16 + 8 * kSide));
}

// Waits for the backend's count to come back to `to`, which is what a release that really reached the
// device does: true when it did. Still live with nothing releasing is a texture nobody will free (FAIL);
// released but not yet freed waits, bounded by frames, which only says INVALID.
bool Drained(const Counts& to, const char* leakWhy) {
    Counts now{};
    if (!Read(now)) return false;
    if (now.live == to.live) return true;
    if (now.releasing == to.releasing) {
        UE_LOGE("[TEX-PROBE] FAIL: %d texture(s) still live and none releasing (%s) on %s", now.live - to.live, leakWhy,
                Rhi());
        g_stage = Stage::Done;
    } else if (++g_frames > kMaxFrames) {
        Invalid("the released texture was not freed from the device in time");
    }
    return false;
}

bool CheckPortrait(const thumbs::Snapshot& frame) {
    if (frame.bgra.size() != 4u * thumbs::kWidth * thumbs::kHeight) return false;
    uint64_t hash = 14695981039346656037ull;
    int top = thumbs::kHeight, bottom = -1, foreground = 0;
    const uint8_t* const bg = frame.bgra.data();
    for (int y = 0; y < thumbs::kHeight; ++y) {
        for (int x = 0; x < thumbs::kWidth; ++x) {
            const uint8_t* px = bg + 4 * (y * thumbs::kWidth + x);
            const int delta = std::abs(px[0] - bg[0]) + std::abs(px[1] - bg[1]) + std::abs(px[2] - bg[2]);
            if (delta > 12) {
                top = std::min(top, y);
                bottom = y;
                ++foreground;
            }
            for (int channel = 0; channel < 3; ++channel) hash = (hash ^ px[channel]) * 1099511628211ull;
        }
    }
    const int bottomMargin = thumbs::kHeight - 1 - bottom;
    UE_LOGI("[TEX-PROBE] skin %s: foreground=%d top=%d bottom=%d hash=%016llx capture_ms=%.2f readback_ms=%.2f",
            frame.skin.c_str(), foreground, top, bottomMargin, static_cast<unsigned long long>(hash),
            frame.captureMs, frame.readbackMs);
    auto before = g_hashes.begin() + g_image;
    if (foreground < 160 || top < 3 || bottomMargin < 3 || std::find(g_hashes.begin(), before, hash) != before)
        return false;
    *before = hash;
    g_peakCapture = std::max(g_peakCapture, frame.captureMs);
    g_peakReadback = std::max(g_peakReadback, frame.readbackMs);
    return true;
}

void BeginPass() {
    g_begin = gaps::Serial();
    g_image = g_skinIndex = 0;
    g_peakCapture = g_peakReadback = 0.f;
    g_minSpacing = UINT64_MAX;
    g_stage = Stage::SkinCapture;
}

bool CheckVariation(const thumbs::Snapshot& frame) {
    const bool gamer = skins::BaseSkin(frame.skin) == "kerfur_gamer";
    if (frame.skin == "kerfur_omega" || (gamer && frame.frame == 0)) {
        g_reference = frame.bgra;
        return true;
    }
    if (gamer && frame.frame > 0 && frame.bgra == g_reference) return false;
    if (frame.skin != "kerfur_omega:maid" && !(gamer && frame.frame == thumbs::kGamerFrames / 2)) return true;
    if (frame.bgra.size() != g_reference.size()) return false;
    int changed = 0;
    for (size_t i = 0; i < frame.bgra.size(); i += 4) {
        const int red = g_reference[i + 2] - frame.bgra[i + 2];
        const int blue = g_reference[i] - frame.bgra[i];
        const int green = g_reference[i + 1] - frame.bgra[i + 1];
        // Red to cyan must change chroma. A brightness fluctuation cannot prove animation.
        if (gamer ? red - (blue + green) / 2 > 60 : std::abs(red) + std::abs(blue) + std::abs(green) > 90)
            ++changed;
    }
    UE_LOGI("[TEX-PROBE] %s changed pixels=%d", frame.skin.c_str(), changed);
    return changed >= 64;
}

void Travel() {
    ue_wrap::game_thread::Post([] {
        gaps::Stop();
        g_travel.store(ue_wrap::engine::ReturnToMainMenu() ? 1 : -1, std::memory_order_release);
    });
    g_stage = Stage::SkinDrain;
}

void RunHard() {
    using Result = panel::UploadResult;
    using Fault = thumbs::ProbeFault;
    Counts now{};
    thumbs::Snapshot frame;
    switch (g_step) {
    case HardStep::Stall:
    case HardStep::Bounds: {
        const bool stall = g_step == HardStep::Stall;
        thumbs::Inject(stall ? Fault::Stall : Fault::Bounds);
        if (!thumbs::ResultReady()) {
            panel::PreviewFor(kSkins[0]);
            return;
        }
        const auto result = panel::UploadPreview(&frame);
        if (result != Result::Unavailable || !frame.failure ||
            std::string(frame.failure) != (stall ? "studio readiness expired" : "invalid body bounds"))
            return Fail(stall ? "blocked mailbox" : "nonfinite origin accepted");
        if (stall) {
            bool unavailable = false;
            if (panel::PreviewFor(kSkins[0], &unavailable) || !unavailable)
                return Fail("missing unavailable cooldown");
            g_capFailures = 1;   // the stall stays: the tile keeps failing until its cap
            g_step = HardStep::Cap;
        } else {
            panel::RefreshList();
            g_step = HardStep::Hold;
        }
        return;
    }
    case HardStep::Cap: {
        // The failing tile is retried every 2 s up to the cap, then not again while F1 stays open; closing F1 lets it. 3 s
        // of quiet outlasts a retry and stays inside the studio's 5 s idle budget, so the steps after run as before.
        if (panel::PreviewFor(kSkins[0])) return Fail("failed tile became drawable while failing");
        const auto now = std::chrono::steady_clock::now();
        if (thumbs::ResultReady()) {
            if (panel::UploadPreview(&frame) != Result::Unavailable) return Fail("a failing tile did not fail");
            if (++g_capFailures > panel::kMaxPreviewFailures) return Fail("a failed tile retried past its cap");
            g_capAt = now;
            return;
        }
        if (g_capFailures < panel::kMaxPreviewFailures || now - g_capAt < std::chrono::seconds(3)) return;
        UE_LOGI("[TEX-PROBE] a failing tile stopped at %u attempts", g_capFailures);
        thumbs::Inject(Fault::None);
        panel::ResetRetries();   // as closing F1 does
        g_step = HardStep::Retry;
        return;
    }
    case HardStep::Retry: {
        bool unavailable = false;
        if (panel::PreviewFor(kSkins[0], &unavailable)) return Fail("failed tile became drawable before retry");
        if (unavailable || !thumbs::ResultReady()) return;
        if (panel::UploadPreview(&frame) != Result::Uploaded || frame.skin != kSkins[0] ||
            !HasRef(panel::CachedFrame(kSkins[0], 0))) return Fail("failed tile did not recover");
        UE_LOGI("[TEX-PROBE] unavailable, loading and retry succeeded without refresh");
        ui::imgui_overlay::SetVisible(false);
        g_step = HardStep::Close;
        return;
    }
    case HardStep::Close:
        if (thumbs::LastStudioEvent() == thumbs::StudioEvent::None) return;
        if (thumbs::LastStudioEvent() != thumbs::StudioEvent::Closed || !HasRef(panel::CachedFrame(kSkins[0], 0)))
            return Fail("F1 close did not retire only the studio");
        UE_LOGI("[TEX-PROBE] F1 close released studio and kept cached portrait");
        panel::RefreshList();
        g_step = HardStep::Bounds;
        return;
    case HardStep::Hold:
        thumbs::Inject(Fault::HoldPose);
        if (!thumbs::PoseHeld()) {
            if (thumbs::ResultReady()) return Fail("pose was never held");
            panel::PreviewFor("kerfur_gamer:maid");
            return;
        }
        if (panel::PreviewFor("kerfur_gamer")) return Fail("outfit reused the wrong frame");
        panel::RefreshList();
        g_step = HardStep::Refresh;
        return;
    case HardStep::Refresh:
        if (!thumbs::ResultReady()) return;
        if (panel::UploadPreview(&frame) != Result::Stale || frame.skin != "kerfur_gamer:maid")
            return Fail("in-flight refresh accepted old outfit");
        UE_LOGI("[TEX-PROBE] stalled pose, NaN and in-flight outfit refresh checked");
        BeginPass();
        return;
    case HardStep::Idle:
        if (thumbs::LastStudioEvent() == thumbs::StudioEvent::None) return;
        if (thumbs::LastStudioEvent() != thumbs::StudioEvent::Idle) return Fail("idle studio retained resources");
        UE_LOGI("[TEX-PROBE] idle released studio after the last Gamer outfit");
        if (!thumbs::Request(kSkins[3], 0)) return Fail("request after idle refused");
        g_step = HardStep::Wake;
        return;
    case HardStep::Wake: {
        auto resumed = thumbs::TakeResult();
        if (!resumed) return;
        if (resumed->skin != kSkins[3] || resumed->bgra.empty() || thumbs::LastStudioEvent() != thumbs::StudioEvent::None)
            return Fail("studio did not restart on demand");
        UE_LOGI("[TEX-PROBE] new portrait after idle without refresh");
        g_step = HardStep::Fill;
        return;
    }
    case HardStep::Fill: {
        // The viewport alternates outfits. Keep both loops hot while scrolling past static tiles.
        const std::string name = "hard_tile_" + std::to_string(g_extra);
        panel::StageProbeTile(name, g_reference);
        const auto result = panel::UploadPreview(&frame);
        if (result == Result::None) return;
        if (!Read(now)) return;
        if (result != Result::Uploaded || frame.skin != name || now.releasing ||
            now.live != std::min(64, static_cast<int>(kImages + g_extra + 1)))
            return Fail("LRU texture counts");
        if (!HasRef(panel::PreviewFor(kSkins[4 + g_extra % 2]))) return Fail("lost animated tile");
        for (unsigned i = 0; i < g_loops.size(); ++i) {
            void* handle = panel::CachedFrame(kSkins[4 + i / thumbs::kGamerFrames], i % thumbs::kGamerFrames);
            if (handle != g_loops[i] || !HasRef(handle)) return Fail("evicted visible Gamer frame");
        }
        if (++g_extra < 45) return;
        if (panel::CachedFrame("hard_tile_0", 0) || !HasRef(panel::CachedFrame("hard_tile_1", 0)))
            return Fail("wrong LRU eviction order");
        UE_LOGI("[TEX-PROBE] 69 uploads, 5 evictions, 20 Gamer handles intact, live=%d releasing=%d on %s",
                now.live, now.releasing, Rhi());
        g_stale = panel::CachedFrame("hard_tile_44", 0);
        if (!HasRef(g_stale)) return Fail("no texture to replace");
        g_step = HardStep::Replace;
        return;
    }
    case HardStep::Replace: {
        panel::StageProbeTile("hard_tile_44", g_reference);
        const auto result = panel::UploadPreview(&frame);
        if (result == Result::None || !Read(now)) return;
        void* replacement = panel::CachedFrame("hard_tile_44", 0);
        if (result != Result::Uploaded || !HasRef(replacement) || HasRef(g_stale) ||
            !HasRef(panel::CachedFrame("hard_tile_1", 0)) || now.live - now.releasing != 64)
            return Fail("replacement leaked or evicted a different texture");
        UE_LOGI("[TEX-PROBE] full cache replacement retired the old handle, held=%d", now.live - now.releasing);
        g_beforeDisconnect = thumbs::Generation();
        ue_wrap::game_thread::Post([] {
            thumbs::OnDisconnect();
            g_disconnected = true;
        });
        g_step = HardStep::Disconnect;
        return;
    }
    case HardStep::Disconnect:
        if (!g_disconnected) return;
        if (g_beforeDisconnect == thumbs::Generation()) return Fail("disconnect retained studio generation");
        g_step = HardStep::Drain;
        return;
    case HardStep::Drain:
        if (!Read(now) || now.releasing) return;
        if (now.live || thumbs::WorldGeneration() != g_skinWorld) return Fail("same-world release failed");
        UE_LOGI("[TEX-PROBE] disconnect drained to 0/0 in the same world");
        g_step = HardStep::Resume;
        return;
    case HardStep::Resume:
        if (!thumbs::ResultReady()) {
            panel::PreviewFor(kSkins[0]);
            return;
        }
        if (panel::UploadPreview(&frame) != Result::Uploaded || frame.skin != kSkins[0])
            return Fail("could not resume after disconnect");
        Travel();
        return;
    }
}

void RunSkins() {
    switch (g_stage) {
    case Stage::SkinReady:
        if (world::CurrentWorldKind() != world::WorldKind::Gameplay) return;
        if (g_cost && (!g_hosting || !gaps::Serial())) return;
        if (!Read(g_base)) return;
        if (!Same(g_base, Counts{})) return Invalid("thumbnail probe needs a clean backend");
        if (g_cost) BeginPass();
        else {
            ue_wrap::game_thread::Post([] { gaps::Start(); });
            g_stage = Stage::SkinStale;
        }
        panel::RefreshList();
        g_skinWorld = thumbs::WorldGeneration();
        return;
    case Stage::SkinStale: {
        if (skins::UsabilityOf(kSkins[0]) == skins::Usable::No) return Fail("Dr. Kel tile rejected by catalog");
        if (!thumbs::ResultReady()) {
            panel::PreviewFor(kSkins[0]);
            return;
        }
        panel::RefreshList();
        thumbs::Snapshot stale;
        const auto result = panel::UploadPreview(&stale);
        Counts now{};
        if (!Read(now)) return;
        if (result != panel::UploadResult::Stale || stale.bgra.empty() || !Same(now, g_base))
            return Fail("Refresh list did not discard a completed snapshot before upload");
        UE_LOGI("[TEX-PROBE] Refresh list discarded a completed snapshot before upload");
        if (g_hard) g_stage = Stage::Hard;
        else BeginPass();
        return;
    }
    case Stage::SkinCapture: {
        const std::string key = kSkins[g_skinIndex];
        const auto base = skins::BaseSkin(key);
        const bool gamer = base == "kerfur_gamer";
        if (skins::UsabilityOf(base) == skins::Usable::No) return Fail("requested skin is unusable");
        thumbs::Snapshot frame;
        const auto result = panel::UploadPreview(&frame);
        if (result == panel::UploadResult::None) {
            panel::PreviewFor(kSkins[g_skinIndex]);
            return;
        }
        if (frame.failure) return Fail(frame.failure);
        if (result != panel::UploadResult::Uploaded || frame.skin != key || frame.frame != g_phase)
            return Fail("unexpected thumbnail or frame index");
        if (!frame.depthPresent || !frame.colorPresent || (gamer && !frame.facePresent))
            return Fail("missing capture serial");
        for (uint64_t serial : {frame.facePresent, frame.depthPresent, frame.colorPresent}) {
            if (!serial) continue;
            if (g_lastPass) {
                if (serial < g_lastPass + thumbs::kPassSpacing) return Fail("readbacks too close together");
                g_minSpacing = std::min(g_minSpacing, serial - g_lastPass);
            }
            g_lastPass = serial;
        }
        if (!CheckVariation(frame)) return Fail(gamer ? "Gamer hue did not change" : "Maid did not change the portrait");
        if (!CheckPortrait(frame))
            return Fail("the tile did not produce a distinct framed portrait");
        void* handle = panel::PreviewFor(frame.skin);
        if (!HasRef(handle)) return Fail("the tile has no live texture after upload");
        DrawBlock(handle);
        ++g_image;
        if (gamer && ++g_phase < thumbs::kGamerFrames) return;
        g_phase = 0;
        g_tiles[g_skinIndex] = handle;
        if (++g_skinIndex == kSkins.size()) g_stage = Stage::SkinTravel;
        return;
    }
    case Stage::SkinTravel: {
        Counts now{};
        if (!Read(now)) return;
        if (now.live != static_cast<int>(kImages) || now.releasing != 0) return Fail("missing cached tile textures");
        for (size_t i = 0; i < kSkins.size(); ++i) {
            void* tile = panel::PreviewFor(kSkins[i]);
            if (!HasRef(tile)) return Fail("an outfit switch lost a cached tile");
            if (skins::BaseSkin(kSkins[i]) == "kerfur_gamer") {
                if (g_tiles[i] && tile == g_tiles[i]) return;
                g_tiles[i] = nullptr;
            } else if (tile != g_tiles[i]) {
                return Fail("a static tile was replaced");
            }
        }
        std::vector<float> samples;
        if (!gaps::Read(g_begin, gaps::Serial(), samples) || samples.empty()) return Invalid("missing frame gaps");
        UE_LOGI("[TEX-PROBE] thumbnail peaks %s: images=%zu spacing=%llu samples=%zu capture_ms=%.2f "
                "readback_ms=%.2f present_gap_ms=%.2f",
                g_cost ? (g_warm ? "warm" : "cold") : "probe", g_image, static_cast<unsigned long long>(g_minSpacing),
                samples.size(), g_peakCapture, g_peakReadback, *std::max_element(samples.begin(), samples.end()));
        if (g_cost) {
            if (!g_warm) {
                g_warm = true;
                BeginPass();
                panel::RefreshList();
                return;
            }
            ue_wrap::game_thread::Post([] { gaps::Stop(); });
            UE_LOGI("[TEX-PROBE] PASS: cold and warm capture spacing on %s", Rhi());
            g_stage = Stage::Done;
            return;
        }
        if (g_hard) {
            for (unsigned i = 0; i < g_loops.size(); ++i)
                g_loops[i] = panel::CachedFrame(kSkins[4 + i / thumbs::kGamerFrames], i % thumbs::kGamerFrames);
            g_step = HardStep::Idle;
            g_stage = Stage::Hard;
        } else Travel();
        return;
    }
    case Stage::SkinDrain: {
        if (g_travel.load(std::memory_order_acquire) < 0) return Invalid("world travel did not dispatch");
        if (thumbs::WorldGeneration() == g_skinWorld || world::CurrentWorldKind() != world::WorldKind::Other) return;
        Counts now{};
        if (!Read(now)) return;
        if (Same(now, g_base)) {
            UE_LOGI("[TEX-PROBE] PASS: Maid and both Gamer loops, stale snapshot discarded, world release restored %d/%d on %s",
                    now.live, now.releasing, Rhi());
            g_stage = Stage::Done;
        } else if (now.releasing == g_base.releasing) {
            UE_LOGE("[TEX-PROBE] FAIL: world release left texture counts %d/%d (baseline %d/%d) on %s",
                    now.live, now.releasing, g_base.live, g_base.releasing, Rhi());
            g_stage = Stage::Done;
        }
        return;
    }
    default:
        return;
    }
}

}  // namespace

bool SkipThumbnailWorldRelease() { return g_skipWorldRelease; }

void OnHosting() {
    if (coop::config::ResolveEnum(::coop::config_registry::rows::overlay_texture_probe) != "skins_cost") return;
    gaps::Start();
    g_hosting = true;
}

bool WantsFrame() {
    if (g_stage == Stage::Unread) ReadArm();
    return g_stage != Stage::Idle && g_stage != Stage::Done;
}

void OnFrame() {
    // Read here too: the arm must not depend on WantsFrame having been asked, which the render gate's
    // short-circuit skips whenever another operand already opened it.
    if (g_stage == Stage::Unread) ReadArm();
    switch (g_stage) {
    case Stage::Hard:
        RunHard();
        return;
    case Stage::SkinReady:
    case Stage::SkinStale:
    case Stage::SkinCapture:
    case Stage::SkinTravel:
    case Stage::SkinDrain:
        RunSkins();
        return;
    case Stage::Upload: {
        uint8_t px[kBytes];
        FillPixels(px);
        if (!Read(g_base)) return;
        void* handle = backend::CreateTextureFromBgra(px, kBytes, kSide, kSide);
        if (!handle) {
            // Retried by frame, not by clock: a swapchain re-arm refuses uploads until it is re-confirmed.
            if (++g_frames > kMaxFrames) Invalid("the upload kept returning null (an overlay that is down or re-arming)");
            return;
        }
        Counts made{};
        if (!Read(made)) return;
        if (made.live != g_base.live + 1 || made.releasing != g_base.releasing)
            return Fail("the backend's live count did not rise by one on the upload");
        if (!RefusalsHold(px, handle)) return Fail("a refusal the calls owe was not made");
        if (!HasRef(handle)) return Fail("TextureRef is empty for the handle");
        DrawBlock(handle);
        // Released in the SAME frame that draws it: the draw list built above is submitted after this
        // call, so a release keyed to anything earlier than that submit (DX12's fence, DX11's refcount)
        // frees the image under its own draw. The leak arm skips this and nothing else.
        if (!g_leak) backend::DestroyTexture(handle);
        g_stale = handle;  // kept: the later steps release it again, as a caller that holds a copy would
        g_frames = 0;
        g_stage = Stage::Verdict;
        return;
    }
    case Stage::Verdict: {
        // The second release of the same handle, a frame after the first (the leak arm never made the
        // first, so a second would be the real one and is skipped). It must change nothing.
        if (!g_leak && !g_secondRelease) {
            g_secondRelease = true;
            if (!StaleReleaseIsInert(g_stale)) return Fail("a second release of one handle changed the backend's count");
        }
        // Reaching this frame means the upload frame went through RenderDrawData. The verdict is the
        // backend's count: back to the baseline once the device object is really gone.
        if (!Drained(g_base, g_leak ? "leak arm: the release was skipped" : "the backend dropped the release")) return;
        UE_LOGI("[TEX-PROBE] uploaded %ux%u on %s, drawn, released", kSide, kSide, Rhi());
        g_stage = Stage::Reuse;
        return;
    }
    case Stage::Reuse: {
        // A new texture takes the freed one's place (the same DX12 slot, quite possibly the same Vulkan or
        // DX11 address); the old handle, released twice already, is released a third time. It must
        // retire nothing, and the new texture must stay live and resolvable.
        uint8_t px[kBytes];
        FillPixels(px);
        if (!Read(g_beforeReuse)) return;
        g_second = backend::CreateTextureFromBgra(px, kBytes, kSide, kSide);
        if (!g_second) return Fail("the upload after the release was refused");
        Counts made{};
        if (!Read(made)) return;
        if (made.live != g_beforeReuse.live + 1) return Fail("the backend's live count did not rise on the second upload");
        if (!StaleReleaseIsInert(g_stale)) return Fail("a stale handle released something once its slot was reused");
        if (HasRef(g_stale)) return Fail("a released handle still resolves to a texture");
        if (!HasRef(g_second)) return Fail("the new texture stopped resolving after a stale release");
        DrawBlock(g_second);
        g_stage = Stage::ReuseVerdict;
        return;
    }
    case Stage::ReuseVerdict: {
        Counts now{};
        if (!Read(now)) return;
        if (now.live != g_beforeReuse.live + 1 || now.releasing != g_beforeReuse.releasing || !HasRef(g_second))
            return Fail("the new texture did not stay live after the stale release");
        backend::DestroyTexture(g_second);
        g_second = nullptr;
        g_frames = 0;
        g_stage = Stage::Drain;
        return;
    }
    case Stage::Drain: {
        if (!Drained(g_base, "the backend dropped the release")) return;
        UE_LOGI("[TEX-PROBE] stale handle released again after its slot was reused: the new texture stayed live "
                "on %s",
                Rhi());
        g_stage = Stage::Done;
        return;
    }
    default:
        return;
    }
}

}  // namespace ui::overlay_texture_probe
