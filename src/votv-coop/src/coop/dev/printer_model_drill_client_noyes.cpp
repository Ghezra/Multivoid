// coop/dev/printer_model_drill_client_noyes.cpp -- the guest's steps of the noyes arm. The host has a printed object and a
// picture on a frame as the guest joins; the guest answers the window Not now. Then: (a) the object is a box and the frame
// shows no picture; (b) the host stands a second model and no line tells of it; (c) the pause menu's Players page says how
// many files this PC lacks, on its line and on the Custom content button alike, three; (d) a press on that button, both
// ticked, Download; (e) all three show as the host's, on the same actors and the same connection; (f) the line is gone. The
// two pages are pressed with posted clicks (the row drill_cursor). See coop/dev/printer_model_drill.h.

#include "printer_model_drill_client.h"

#include "mod_settings_drill_detail.h"   // pause::SendEscape
#include "picture_drill_detail.h"

#include "coop/content_policy/offer.h"
#include "coop/custom_picture/custom_picture_dev.h"
#include "coop/dev/posted_click.h"
#include "coop/text/utf8_codec.h"
#include "coop/content_policy/policy.h"
#include "l10n/l10n.h"
#include "ue_wrap/actors/picture_pieces.h"
#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/engine/umg_build.h"
#include "ui/mod_settings/mod_settings_calls.h"
#include "ui/native_dialog.h"
#include "ui/pause_menu_state.h"
#include "ui/pause_players/pause_players_dev.h"

#include <cstdint>
#include <cstdlib>
#include <string>

namespace coop::dev::printer_model_drill::detail::guest {

namespace CP  = coop::content_policy;
namespace CPD = coop::custom_picture::dev;
namespace ND  = ui::native_dialog;
namespace OF  = coop::content_policy::offer;
namespace OP  = coop::content_policy::offer_prompt;
namespace PC  = coop::dev::posted_click;
namespace PD  = ui::pause_players::dev;
namespace PIC = coop::dev::picture_drill::detail;
namespace PP  = ue_wrap::picture_pieces;
namespace PS  = coop::dev::mod_settings_drill::detail::pause;
namespace SM  = coop::content_policy::server_memory;

namespace {

// The page's own English lines, looked up as the page does.
constexpr const char* kButtonLabel = "Custom content (%llu)";
constexpr const char* kLineOne =
    "The host has %d file you have not downloaded. Without it, models are plain boxes and pictures are not shown.";
constexpr const char* kLineMany =
    "The host has %d files you have not downloaded. Without them, models are plain boxes and pictures are not shown.";
constexpr uint32_t kFiles = 3;   // two models and a picture

OF::Counts g_was;           // the windows and lines at the answer
uint64_t g_told = 0;        // and the lines of new content said by then
uint32_t g_connection = 0;  // the connection to the host at the answer
uint32_t g_eidA = 0, g_eidB = 0, g_frame = 0;
ue_wrap::CachedObjRef g_a, g_b, g_piece;
PC::Aim g_aim;
int g_phase = 0;            // a press's own phases

void NGo(C c) {
    g_phase = 0;
    PC::Forget(g_aim);
    CGo(c);
}

// True once the click on `widget` has been handled to its end; a press that cannot be made is INVALID.
bool Press(void* widget, const char* what) {
    if (!widget && g_phase < 3) return false;
    switch (g_phase) {
    case 0:
        switch (PC::AimAtWidget(g_aim, widget)) {
        case PC::Aimed::Wait: break;
        case PC::Aimed::NoWindow: Invalid("the game window was not found to post to"); break;
        case PC::Aimed::Covered: Invalid("%s: %s", what, PC::kCoveredText); break;
        case PC::Aimed::On: g_phase = 1; break;
        }
        return false;
    case 1:
        switch (PC::PostDown(g_aim, widget)) {
        case PC::Pressed::Sent: g_phase = 2; break;
        case PC::Pressed::Moved: g_phase = 0; break;
        case PC::Pressed::NoWindow: Invalid("the game window was not found to post to"); break;
        }
        return false;
    case 2:
        switch (PC::AwaitPress(g_aim, widget, what)) {
        case PC::Landing::Wait: break;
        case PC::Landing::Lost: g_phase = 0; break;
        case PC::Landing::GaveUp: Invalid("%s: %s", what, PC::kNeverPressedText); break;
        case PC::Landing::Landed:
            if (!PC::PostUp(g_aim)) Invalid("the game window was not found to post to");
            else g_phase = 3;
            break;
        }
        return false;
    default:
        if (!PC::ClickHandled(g_aim)) return false;
        if (const char* lost = PC::LostClick(false)) {
            Invalid("%s: %s", what, lost);
            return false;
        }
        return true;
    }
}

// The guest's copy of the host's frame, by the element the host said; null until both are here.
void* Frame() {
    std::string rest;
    if (!Rest("frame ", &rest)) return nullptr;
    g_frame = static_cast<uint32_t>(std::strtoul(rest.c_str(), nullptr, 10));
    return PIC::PieceOf(g_frame);
}

// The frame has been painted under the host's picture and shows none: no material of its own, or the class default.
bool ShowsNoPicture(void* piece) {
    CPD::Row row;
    std::wstring name;
    if (!CPD::RowAt(0, row) || !CPD::Gated(piece, name) || name != row.name) {
        Late("the frame was never painted under the host's picture");
        return false;
    }
    if (CPD::Held(row.id)) {
        Fail("(a) the host's picture is held after a No");
        return false;
    }
    void* tex = nullptr;
    void* def = nullptr;
    if (PP::ReadTexture(piece, tex)) {
        PP::DefaultTexture(piece, def);   // a default that does not read is null, as the gate writes it
        if (tex != def) {
            Fail("(a) the frame shows a picture after a No (%p, the class default %p)", tex, def);
            return false;
        }
    }
    return true;
}

// The window's lists as the arm needs them: one picture, and `models` models.
bool Lists(const OP::Snapshot& snap, uint32_t models) {
    const uint32_t p = snap.entry[kPictures].listing.count, m = snap.entry[kModels].listing.count;
    if (p == 1 && m == models) return true;
    Fail("the window lists %u picture(s) and %u model(s), and the host names 1 and %u", p, m, models);
    return false;
}

void NoOffer() {
    OP::Snapshot snap;
    if (!ListsUp(snap, true)) {
        Late("no offer window listed the pictures and the models", kJoinBoundMs);
        return;
    }
    if (!Lists(snap, 1)) return;
    if (Landed(CP::Kind::Pictures) || Landed(CP::Kind::Models)) {
        Fail("a file was downloaded before any answer");
        return;
    }
    NotNow(snap);
    NGo(C::NoBox);
}

void NoBox() {
    if (CP::AnswerInForce(CP::Kind::Pictures) != SM::Answer::No || CP::AnswerInForce(CP::Kind::Models) != SM::Answer::No) {
        if (Ticks() > kSettleTicks) Fail("Not now did not answer both kinds No");
        return;
    }
    Object a;
    Shape s;
    if (!Here('a', a, s)) {
        Late("the host's printed object never stood here");
        return;
    }
    if (s.s.loaded) {
        Fail("(a) the printed object showed its model after a No");
        return;
    }
    void* const piece = Frame();
    if (!IsBox(s) || !piece) {
        Late("the box and the frame never both stood here");
        return;
    }
    if (!ShowsNoPicture(piece)) return;
    g_eidA = a.eid;
    g_a.Set(ActorOfEid(g_eidA));
    g_piece.Set(piece);
    g_connection = HostConnection();
    g_was = OF::ReadCounts();
    g_told = ContentLines();
    Fact("(a) a No: the printed object is a box and the frame shows no picture");
    Say("noyes-answered");
    NGo(C::NoLater);
}

void NoLater() {
    const OF::Counts n = OF::ReadCounts();
    if (OP::IsOpen() || n.armed != g_was.armed || n.lines != g_was.lines || n.gathered != 0 || ContentLines() != g_told) {
        Fail("(b) a window or a line came for a model of a kind answered No");
        return;
    }
    Object b;
    Shape s;
    if (!Here('b', b, s)) {
        Late("the host's second model never stood here");
        return;
    }
    if (s.s.loaded) {
        Fail("(b) the second model showed without a yes");
        return;
    }
    if (!IsBox(s) || n.modelsNamed < 2) {
        Late("the second model was never named here, or never stood as a box");
        return;
    }
    if (Ticks() < kSettleTicks) return;
    g_eidB = b.eid;
    g_b.Set(ActorOfEid(g_eidB));
    Fact("(b) the second model is named and a box, and no line told of it");
    NGo(C::NoMenu);
}

void NoMenu() {
    if (!PD::WatchesLive()) {
        Late("the Players page's watches never went live");
        return;
    }
    if (!PS::SendEscape()) {
        Invalid("the Escape event was not found on the local player");
        return;
    }
    NGo(C::NoPlayers);
}

void NoPlayers() {
    if (!ui::pause_menu_state::IsPauseMenuOpen() || !PD::PlayersButton() || !Press(PD::PlayersButton(), "the Players button")) {
        Late("the pause menu's Players button never took a press");
        return;
    }
    NGo(C::NoPage);
}

void NoPage() {
    if (!PD::PageShownNow() || !PD::ContentButton()) {
        Late("the Players page never showed");
        return;
    }
    if (Ticks() < kSettleTicks) return;
    const std::wstring line = PD::FilesLine();
    std::wstring label;
    if (void* const text = ue_wrap::umg::ChildAt(PD::ContentButton(), 0))
        ui::mod_settings::calls::GetText(text, L"TextBlock", L"GetText", label);
    char wantLabel[96], wantLine[256];
    l10n::Fmt(wantLabel, sizeof(wantLabel), l10n::Tc("players page button", kButtonLabel),
              static_cast<unsigned long long>(kFiles));
    l10n::Fmt(wantLine, sizeof(wantLine), l10n::Tn(kLineOne, kLineMany, kFiles), static_cast<int>(kFiles));
    if (line.empty()) {
        Fail("(c) the files sentence is missing from the Players page, whose button reads '%s'",
             coop::text::ToUtf8(label).c_str());
        return;
    }
    if (line != coop::text::FromUtf8Lossy(wantLine) || label != coop::text::FromUtf8Lossy(wantLabel)) {
        Fail("(c) the page says '%s' and its button '%s', and both should name %u files", coop::text::ToUtf8(line).c_str(),
             coop::text::ToUtf8(label).c_str(), kFiles);
        return;
    }
    Fact("(c) the page's sentence and button both say %u files", kFiles);
    NGo(C::NoContent);
}

void NoContent() {
    if (!Press(PD::ContentButton(), "the Custom content button")) {
        Late("the Custom content button never took a press");
        return;
    }
    NGo(C::NoAgain);
}

void NoAgain() {
    OP::Snapshot snap;
    if (!ListsUp(snap, true)) {
        Late("(d) the press on Custom content opened no window");
        return;
    }
    if (!Lists(snap, 2)) return;
    Download(snap, true, true);
    NGo(C::NoShown);
}

// The frame shows the host's picture.
bool ShowsPicture(void* piece) {
    CPD::Row row;
    void* tex = nullptr;
    return CPD::RowAt(0, row) && CPD::Held(row.id) && PP::ReadTexture(piece, tex) && tex && tex == CPD::HeldTexture(row.id);
}

void NoShown() {
    if (!PD::FilesLine().empty()) {
        if (Ticks() > kFollowTicks) Fail("(f) the files sentence still stands after the yes");
        return;
    }
    // The page was up when the sentence went; the game's own resume closes the menu over the objects.
    if (ui::pause_menu_state::IsPauseMenuOpen()) {
        if (!PS::Resume()) Invalid("the pause menu could not be resumed");
        else Late("(e) the pause menu never closed");
        return;
    }
    void* const piece = PIC::PieceOf(g_frame);
    if (!g_a.Is(ActorOfEid(g_eidA)) || !g_b.Is(ActorOfEid(g_eidB)) || !g_piece.Is(piece)) {
        Fail("(e) an actor of the host's was born again between the No and the yes");
        return;
    }
    if (HostConnection() != g_connection) {
        Fail("(e) the guest's connection to the host is not the one of the No");
        return;
    }
    Object a, b;
    Shape sa, sb;
    if (!Here('a', a, sa) || !Here('b', b, sb) || !sa.s.loaded || !sb.s.loaded || !ShowsPicture(piece)) {
        Late("(e) a model or the picture never showed after the yes");
        return;
    }
    if (!Same('a', sa) || !Same('b', sb)) {
        if (!Ended()) Late("(e) a model never showed as the host's after the yes");
        return;
    }
    if (OF::ReadCounts().lines != g_was.lines || ContentLines() != g_told) {
        Fail("(b) a line came for files of a kind answered No");
        return;
    }
    Fact("(e) both models and the picture show on the same actors and connection; (f) the sentence is gone");
    Say("done noyes");
    Finish();
}

}  // namespace

bool NoyesStep(C c) {
    switch (c) {
    case C::NoOffer: NoOffer(); return true;
    case C::NoBox: NoBox(); return true;
    case C::NoLater: NoLater(); return true;
    case C::NoMenu: NoMenu(); return true;
    case C::NoPlayers: NoPlayers(); return true;
    case C::NoPage: NoPage(); return true;
    case C::NoContent: NoContent(); return true;
    case C::NoAgain: NoAgain(); return true;
    case C::NoShown: NoShown(); return true;
    default: return false;
    }
}

void NoyesReset() {
    g_was = {};
    g_told = 0;
    g_connection = 0;
    g_eidA = g_eidB = g_frame = 0;
    g_a.Reset();
    g_b.Reset();
    g_piece.Reset();
    g_phase = 0;
    PC::Forget(g_aim);
}

}  // namespace coop::dev::printer_model_drill::detail::guest
