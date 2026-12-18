#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace coop::skin_thumbnails {

inline constexpr int kWidth = 192, kHeight = kWidth;

inline constexpr unsigned kGamerFrames = 10;
inline constexpr uint64_t kPassSpacing = 3;

enum class ProbeFault { None, Stall, Bounds, HoldPose };
void Inject(ProbeFault fault);
bool PoseHeld();
enum class StudioEvent { None, Closed, Idle, Retained };
StudioEvent LastStudioEvent();

struct Snapshot {
    std::string skin;  // Canonical appearance, including :maid when selected.
    unsigned frame = 0;
    uint64_t generation = 0;
    std::vector<uint8_t> bgra;
    float u = 0.f, v = 0.f, span = 1.f;
    uint64_t facePresent = 0, depthPresent = 0, colorPresent = 0;
    const char* failure = nullptr;
    float captureMs = 0.f, readbackMs = 0.f;
};

// Render thread. One request/result mailbox shared with the game thread.
void NotePresent(uint64_t serial);
void ClosePanel();  // Also called by the F1 hotkey thread.
bool Request(const std::string& skin, unsigned frame);
bool ResultReady();
std::optional<Snapshot> TakeResult();
uint64_t Generation();
uint64_t WorldGeneration();
void Refresh();

// Game thread. Run even when no co-op session or F1 surface is open.
void Tick();
void OnDisconnect();

}  // namespace coop::skin_thumbnails
