// ui/skins_panel.cpp -- see ui/skins_panel.h.

#include "ui/skins_panel.h"

#include "l10n/l10n.h"

#include "coop/player/local_body.h"
#include "coop/player/skin_registry.h"
#include "coop/player/skin_preview.h"  // the live in-world mannequin preview on hover
#include "ui/f1_search.h"
#include "ui/help_marker.h"
#include "ui/overlay_backend.h"
#include "ui/palette.h"
#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "ui/scale.h"
#include "ui/status_label.h"
#include "ue_wrap/core/log.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <map>
#include <string>
#include <utility>

#include "imgui.h"

namespace ui::skins_panel {
namespace {

using Clock = std::chrono::steady_clock;
constexpr auto kRetryDelay = std::chrono::seconds(2);

struct Preview {
    void* srv;
    uint64_t lastVisible;
    ImVec2 uvMin, uvMax;
    Clock::time_point retryAt{};
    unsigned failures = 0;   // capture failures since F1 last closed
};
std::atomic<bool> g_resetRetries{false};

namespace thumbs = coop::skin_thumbnails;
using FrameKey = std::pair<std::string, unsigned>;
std::map<FrameKey, Preview> g_previews;
std::optional<thumbs::Snapshot> g_upload;
bool g_scanned = false;
bool g_uploadedThisFrame = false;
bool g_retired = false;
uint64_t g_frame = 0;
uint64_t g_generation = 0, g_worldGeneration = 0;
constexpr size_t kCacheSize = 64;

constexpr float kTileW = 112.f;

bool ClearPreviews(void (*destroy)(void*)) {
    bool retired = false;
    if (destroy) {
        for (const auto& [name, preview] : g_previews) {
            if (!preview.srv) continue;
            destroy(preview.srv);
            retired = true;
        }
    }
    g_previews.clear();
    g_upload.reset();
    return retired;
}

const ui::f1_search::Entry kSearch[] = {
    {"Appearance", "Skins", "skins", L10N_MARK("Skins"),
     L10N_MARK("Your body skin -- what you see looking down and what others see. Your choice is saved and restored "
               "when you rejoin."),
     "character model body outfit costume appearance look clothes dress scientist pak mannequin change swap"},
    {"Appearance", "Skins", "refresh_list", L10N_MARK("Refresh list"), nullptr,
     "reload rescan paks skins mods new files"},
    {"Appearance", "Skins", "outfit", L10N_MARK("Outfit"), nullptr, "kerfur maid dress gamer"},
};
const ui::f1_search::Registrar kSearchReg(kSearch);

const char kHelpId = 0;   // the help marker's id: its address

// The Skins help, translated and joined. Render thread only: the buffer is the one the marker's tip reads.
const char* SkinsHelp() {
    static char help[1024];
    std::snprintf(help, sizeof(help), "%s %s %s",
                  l10n::T("Skins come from .pak files under Content/Paks/LogicMods "
                          "(any subfolder). One pak may carry several skins -- the four "
                          "scientists ship together in scientists.pak."),
                  l10n::T("Players without that pak see the default kel body instead."),
                  l10n::T("A pak that carries no skin (another mod's) is dropped from this "
                          "list once the game has been asked -- it is not a skin."));
    return help;
}

// The catalog is OURS (render thread); the verdict is the game thread's. Hand it a COPY of
// the names -- never the vector -- so neither thread can see the other's storage move.
void PublishNamesForResolve(const std::vector<coop::skins::SkinEntry>& entries) {
    std::vector<std::string> names;
    names.reserve(entries.size());
    for (const auto& e : entries) names.push_back(e.name);
    coop::skins::RequestUsabilityScan(std::move(names));
}

}  // namespace

bool BeginPreviewFrame(bool skipWorldRelease, void (*destroy)(void*)) {
    thumbs::NotePresent(++g_frame);
    g_uploadedThisFrame = false;
    const uint64_t generation = thumbs::Generation();
    const uint64_t world = thumbs::WorldGeneration();
    const bool pending = std::exchange(g_retired, false);
    if (generation == g_generation && world == g_worldGeneration) return pending;
    const bool retired = ClearPreviews(skipWorldRelease && world != g_worldGeneration ? nullptr : destroy);
    g_generation = generation;
    g_worldGeneration = world;
    return retired || pending;
}

void RefreshList() {
    g_scanned = true;
    PublishNamesForResolve(coop::skins::Entries(true));
    thumbs::Refresh();
    g_retired |= ClearPreviews(&ui::overlay_backend::DestroyTexture);
    g_generation = thumbs::Generation();
}

void ResetRetries() { g_resetRetries = true; }

static const Preview* FindPreview(const std::string& appearance, bool animate) {
    const auto now = Clock::now();
    if (g_resetRetries.exchange(false))
        for (auto& [key, p] : g_previews)
            if (!p.srv) { p.failures = 0; p.retryAt = {}; }
    const auto base = coop::skins::BaseSkin(appearance);
    const unsigned count = animate && base == "kerfur_gamer" ? thumbs::kGamerFrames : 1;
    unsigned selected = 0;
    if (count > 1) {
        using namespace std::chrono;
        const auto ms = duration_cast<milliseconds>(now.time_since_epoch()).count();
        selected = static_cast<unsigned>((ms % 1000) * count / 1000);
    }
    const Preview* displayed = nullptr;
    const Preview* failed = nullptr;
    unsigned missing = count;
    for (unsigned i = 0; i < count; ++i) {
        const auto entry = g_previews.find({appearance, i});
        if (entry == g_previews.end()) {
            if (missing == count) missing = i;
            continue;
        }
        entry->second.lastVisible = g_frame;
        if (entry->second.srv) {
            if (!displayed || i == selected) displayed = &entry->second;
        } else if (now < entry->second.retryAt) {
            failed = &entry->second;
        } else if (missing == count) {
            missing = i;
        }
    }
    if (missing < count && !g_upload && coop::skins::UsabilityOf(base) == coop::skins::Usable::Yes)
        thumbs::Request(appearance, missing);
    return displayed ? displayed : failed;
}

void* PreviewFor(const std::string& appearance, bool* unavailable) {
    const Preview* preview = FindPreview(appearance, true);
    if (unavailable) *unavailable = preview && !preview->srv;
    return preview ? preview->srv : nullptr;
}

void StageProbeTile(const std::string& name, const std::vector<uint8_t>& bgra) {
    if (g_upload) return;
    g_upload.emplace();
    g_upload->skin = name;
    g_upload->generation = thumbs::Generation();
    g_upload->bgra = bgra;
}

void* CachedFrame(const std::string& name, unsigned frame) {
    const auto it = g_previews.find({name, frame});
    return it == g_previews.end() ? nullptr : it->second.srv;
}

UploadResult UploadPreview(thumbs::Snapshot* observed) {
    if (g_uploadedThisFrame) return UploadResult::None;
    if (!g_upload) g_upload = thumbs::TakeResult();
    if (!g_upload) return UploadResult::None;
    UploadResult result = UploadResult::Stale;
    if (g_upload->generation == thumbs::Generation()) {
        static const auto arm = coop::config::ResolveEnum(coop::config_registry::rows::overlay_texture_probe);
        const FrameKey key{g_upload->skin, g_upload->frame};
        const auto existing = g_previews.find(key);
        if (existing != g_previews.end()) {
            if (existing->second.srv && !g_upload->bgra.empty()) {
                // Retire this slot before allocating its successor, even in a full Vulkan pool.
                if (arm != "hard_replace") ui::overlay_backend::DestroyTexture(existing->second.srv);
                existing->second.srv = nullptr;
                g_retired = true;
            }
        } else if (g_previews.size() == kCacheSize) {
            const auto oldest = std::min_element(g_previews.begin(), g_previews.end(), [](const auto& a, const auto& b) {
                return a.second.lastVisible < b.second.lastVisible;
            });
            if (arm != "hard_lru") ui::overlay_backend::DestroyTexture(oldest->second.srv);
            g_retired |= oldest->second.srv != nullptr;
            g_previews.erase(oldest);
        }
        void* srv = nullptr;
        result = UploadResult::Unavailable;
        if (!g_upload->bgra.empty()) {
            // Vulkan cannot reuse a slot until the previous image has retired.
            const auto counts = ui::overlay_backend::CountTextures();
            if (counts && counts->releasing != 0) return UploadResult::None;
            g_uploadedThisFrame = true;
            srv = ui::overlay_backend::CreateTextureFromBgra(g_upload->bgra.data(), g_upload->bgra.size(),
                                                             thumbs::kWidth, thumbs::kHeight);
            result = srv ? UploadResult::Uploaded : UploadResult::Refused;
            if (!srv) UE_LOGW("skins_panel: thumbnail upload refused for '%s'", g_upload->skin.c_str());
        }
        const auto& frame = *g_upload;
        if (srv || existing == g_previews.end() || !existing->second.srv) {
            Preview preview{srv, g_frame, {frame.u, frame.v}, {frame.u + frame.span, frame.v + frame.span}};
            if (!srv) {
                // A tile that keeps failing holds the one capture slot and respawns the studio each time: past the cap
                // it waits for F1 to close.
                preview.failures = (existing != g_previews.end() ? existing->second.failures : 0) + 1;
                if (arm != "hard_retry") preview.retryAt = Clock::now() + kRetryDelay;
                if (preview.failures >= kMaxPreviewFailures && arm != "hard_retry_cap")
                    preview.retryAt = Clock::time_point::max();
            }
            g_previews.insert_or_assign(key, preview);
        }
    }
    if (observed) *observed = std::move(*g_upload);
    g_upload.reset();
    return result;
}

void Render() {
    if (!g_scanned) RefreshList();
    const auto& entries = coop::skins::Entries();
    namespace skins = coop::skins;
    const std::string choice = coop::local_body::LocalSkinNameCopy();
    const std::string current = skins::BaseSkin(choice);
    const auto outfit = skins::OutfitOf(choice);

    ImGui::TextWrapped("%s", l10n::T("Your body skin -- what you see looking down and what others see. "
                                     "Your choice is saved and restored when you rejoin."));
    ui::f1_search::Anchor("skins");
    // Where skins come from is for whoever adds one: it sits behind a marker, so the first skin is the first thing below.
    // Build the translated help only while its tip is shown.
    ImGui::SameLine();
    ui::help_marker::HelpMarkerBuilt(&kHelpId, &SkinsHelp);
    if (ImGui::Button(l10n::Label(l10n::T("Refresh list"), "refresh_list"))) RefreshList();
    UploadPreview();
    ui::f1_search::Anchor("refresh_list");
    ImGui::SameLine();
    const char* outfits[] = {l10n::T("none"), l10n::T("maid")};
    int selected = static_cast<int>(outfit);
    ImGui::BeginDisabled(!skins::SupportsOutfit(current));
    ImGui::SetNextItemWidth(ui::scale::S(100.f));
    if (ImGui::Combo("##outfit", &selected, outfits, IM_ARRAYSIZE(outfits)))
        coop::local_body::RequestSkin(skins::Appearance(current, static_cast<skins::Outfit>(selected)));
    ImGui::EndDisabled();
    ui::f1_search::Anchor("outfit");
    ImGui::SameLine();
    ImGui::TextColored(ImVec4(1.f, 1.f, 1.f, 1.f), "%s", l10n::T("Outfit"));
    ImGui::SameLine();
    char currentLine[256];
    l10n::Fmt(currentLine, sizeof(currentLine), l10n::T("current: %s"), current.c_str());
    ImGui::TextDisabled("%s", currentLine);
    ImGui::Separator();

    // gmod-style tile grid: as many tiles per row as the pane fits.
    using ui::scale::S;
    const float tileW = S(kTileW);
    const ImVec2 tileSize{tileW, tileW};
    const float availW = ImGui::GetContentRegionAvail().x;
    const float cellW = tileW + ImGui::GetStyle().ItemSpacing.x;
    int perRow = static_cast<int>(availW / cellW);
    if (perRow < 1) perRow = 1;

    int i = 0;
    size_t visiblePreviews = 0;
    std::string hoveredName;  // the tile under the cursor -> live mannequin preview
    for (const auto& e : entries) {
        // A PAK IS NOT A SKIN. The scan lists the stem of every .pak under LogicMods, so
        // another mod's pak lands here and resolves to no mesh anywhere; offering it is how
        // a player picked one and diverged every peer to the native kel. `Unknown` stays
        // VISIBLE on purpose -- it means the game thread has not been asked yet (a couple of
        // entries per tick), not that the skin is bad, and hiding it would make the grid
        // shuffle while the player looks at it.
        if (coop::skins::UsabilityOf(e.name) == coop::skins::Usable::No) continue;
        if (i % perRow != 0) ImGui::SameLine();
        ++i;
        ImGui::PushID(e.name.c_str());
        ImGui::BeginGroup();

        const bool isCurrent = (e.name == current);
        const bool visible = ImGui::IsRectVisible(tileSize);
        const auto appearance = skins::Appearance(e.name, static_cast<skins::Outfit>(selected));
        const Preview* preview = nullptr;
        const bool inBudget = visiblePreviews < kCacheSize;
        if (visible && inBudget) {
            const size_t frames = e.name == "kerfur_gamer" ? thumbs::kGamerFrames : 1;
            const bool fits = visiblePreviews + frames <= kCacheSize;
            visiblePreviews += fits ? frames : 1;
            preview = FindPreview(appearance, fits);
        }
        if (isCurrent) {
            ImGui::PushStyleColor(ImGuiCol_Button, ui::palette::kButtonCurrent);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ui::palette::kButtonCurrentHover);
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ui::palette::kButtonCurrentActive);
        }
        const bool clicked = ImGui::Button("##tile", tileSize);
        if (preview && preview->srv) {
            auto* draw = ImGui::GetWindowDrawList();
            const ImVec2 min = ImGui::GetItemRectMin(), max = ImGui::GetItemRectMax();
            const float rounding = ImGui::GetStyle().FrameRounding;
            draw->AddImageRounded(ui::overlay_backend::TextureRef(preview->srv), min, max,
                                  preview->uvMin, preview->uvMax, IM_COL32_WHITE, rounding);
            if (isCurrent || ImGui::IsItemHovered() || ImGui::IsItemFocused()) {
                const auto color = isCurrent ? ui::palette::kOkTextBright : ImGui::GetStyleColorVec4(ImGuiCol_Text);
                draw->AddRect(min, max, ImGui::GetColorU32(color), rounding, S(1.5f));
            }
        } else if (visible && inBudget) {   // a tile past the preview budget was never asked for: no status
            const char* status = preview ? l10n::T("Unavailable") : l10n::T("Loading...");
            const ImVec2 size = ImGui::CalcTextSize(status);
            const float scale = std::min(1.f, (tileW - S(8.f)) / std::max(1.f, size.x));
            const ImVec2 min = ImGui::GetItemRectMin();
            const ImVec2 pos{min.x + (tileW - size.x * scale) * .5f, min.y + (tileW - size.y * scale) * .5f};
            ImGui::GetWindowDrawList()->AddText(ImGui::GetFont(), ImGui::GetFontSize() * scale, pos,
                                                ImGui::GetColorU32(ImGuiCol_Text), status);
        }
        // Hover -> live mannequin preview of this skin.
        if (ImGui::IsItemHovered()) hoveredName = e.name;
        if (isCurrent) ImGui::PopStyleColor(3);
        // Name line under the tile, clipped to the tile width.
        ImGui::PushTextWrapPos(ImGui::GetCursorPos().x + tileW);
        if (isCurrent) ImGui::TextColored(ui::palette::kOkTextBright, "%s", e.name.c_str());
        else           ImGui::TextUnformatted(e.name.c_str());
        ImGui::PopTextWrapPos();
        // The chosen skin says so in a word: the tile's colour and border are only the second carrier.
        if (isCurrent) ui::status_label::StatusLabel(ui::status_label::Status::Ok, l10n::T("Current"));

        if (clicked && !isCurrent) coop::local_body::RequestSkin(appearance);
        ImGui::EndGroup();
        ImGui::PopID();
    }
    // The live in-world mannequin preview -- show the hovered skin, else the
    // current one. Runs every frame this section is visible; skin_preview::Tick
    // (game thread) spawns/despawns the mannequin by this keep-alive.
    coop::skin_preview::Activate(hoveredName.empty() ? choice : skins::Appearance(hoveredName, static_cast<skins::Outfit>(selected)));
}

}  // namespace ui::skins_panel
