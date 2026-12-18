// ui/skins_panel.h -- the F1 Appearance > Skins model browser (gmod-style tiles).
//
// Presentation only (principle 7): renders the skin catalog
// (coop::skins::Entries) as preview tiles, highlights the current choice
// (coop::local_body::LocalSkinNameCopy) and forwards a click to
// coop::local_body::RequestSkin (which posts the game-thread apply + the wire
// announce). Render thread.

#pragma once

#include "coop/player/skin_thumbnails.h"

namespace ui::skins_panel {

// One content-pane item inside the F1 menu (dev_menu Appearance > Skins).
void Render();

// Shared by the overlay and texture probe. Present starts the frame even with F1 closed.
bool BeginPreviewFrame(bool skipWorldRelease, void (*destroy)(void*));
void RefreshList();
// A failed tile is retried at most this many times while F1 stays open; closing F1 (any thread) lets it try again.
inline constexpr unsigned kMaxPreviewFailures = 3;
void ResetRetries();
void* PreviewFor(const std::string& name, bool* unavailable = nullptr);
enum class UploadResult { None, Stale, Unavailable, Uploaded, Refused };
UploadResult UploadPreview(coop::skin_thumbnails::Snapshot* observed = nullptr);
void StageProbeTile(const std::string& name, const std::vector<uint8_t>& bgra);
void* CachedFrame(const std::string& name, unsigned frame);

}  // namespace ui::skins_panel
