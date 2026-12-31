// ui/server_browser_selftest_pane.cpp -- see ui/server_browser_selftest_pane.h.

#include "ui/server_browser_selftest_pane.h"

#include "ui/server_browser_pane.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/dev/posted_click.h"   // LostClick -- the trace of a click with no effect
#include "coop/net/lobby_client.h"
#include "coop/net/lobby_detail.h"
#include "coop/net/master_slots.h"
#include "coop/session/rig_verdict.h"
#include "coop/session/session_manager.h"
#include "l10n/l10n.h"
#include "ui/mod_settings/mod_settings_calls.h"
#include "ui/server_browser_actions.h"
#include "ui/server_browser_native.h"
#include "ui/server_browser_panels.h"
#include "ui/server_browser_rows.h"
#include "ui/server_browser_table.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/engine/engine_widget.h"
#include "ue_wrap/engine/umg_build.h"
#include "ue_wrap/engine/widget_state.h"

#include <windows.h>

#include <climits>
#include <cstdint>
#include <string>

namespace ui::server_browser_selftest::pane {
namespace {

namespace U  = ue_wrap::umg;
namespace SP = ui::server_browser_pane;
namespace LD = coop::net::lobby_detail;
namespace calls = ui::mod_settings::calls;
namespace RW = ui::server_browser_rows;
namespace TB = ui::server_browser_table;
namespace panels = ui::server_browser_panels;
namespace PC = coop::dev::posted_click;

// The lobby the two pane shots are about; empty before the pick and after a SKIP.
std::string g_shotId;
bool        g_foldBegun = false;   // the checks before the fold click have run

constexpr uint64_t kDetailWaitMs = 10000;   // how long the master's answer may take to be drawn before the shot is INVALID

bool Visible(void* w) {
    const auto v = U::WidgetVisibility(w);
    return v.has_value() && *v == 0;   // ESlateVisibility::Visible
}

// What the text block says now, through its own GetText; false when the read itself failed.
bool Read(void* w, std::wstring& out) { return w && calls::GetText(w, L"TextBlock", L"GetText", out); }

// The fixture names each malformed value by its id. A bad optional field must leave the rest of its row usable.
bool CheckUptimeRows(std::string& why) {
    constexpr struct { const char* id; int seconds; } cases[] = {
        {"zero", 0}, {"day", 86400}, {"max", INT_MAX}, {"missing", -1}, {"null", -1}, {"fraction", -1},
        {"negative", -1}, {"over", -1}, {"wrap", -1}, {"under", -1}, {"string", -1}, {"bool", -1},
    };
    for (const auto& c : cases) {
        const coop::net::lobby::LobbyRow* found = nullptr;
        for (int i = 0; i < RW::ShownRows(); ++i)
            if (RW::ShownAt(i).lobbyId == c.id) found = &RW::ShownAt(i);
        if (!found || found->ageSec != 7 || found->uptimeSec != c.seconds) {
            why = std::string("row ") + c.id + (found ? " read " + std::to_string(found->uptimeSec) : " lost");
            return false;
        }
    }
    return true;
}

bool UptimeReads(const std::wstring& want) {
    void* line = SP::UptimeLine();
    std::wstring text;
    return Read(line, text) && text == want && U::WidgetVisibility(line) == (want.empty() ? 1 : 0);
}

// A refresh or a rebuild can span several seconds. The fixture fixes the larger units and the row
// supplies the live second. Read back the whole English line, including zero units and plural endings.
bool UptimeInMinute(const wchar_t* prefix, int minuteStart) {
    coop::net::lobby::LobbyRow row;
    if (!RW::Selected(row)) return false;
    const int seconds = row.UptimeNowSec() - minuteStart;
    if (seconds < 0 || seconds >= 60) return false;
    return UptimeReads(prefix + std::to_wstring(seconds) + (seconds == 1 ? L" second" : L" seconds"));
}

bool DayUptime() {
    return UptimeInMinute(L"Uptime 1 day, 0 hours, 0 minutes, ", 86400);
}

bool PickUptime(const char* id) {
    RW::Choose(id);
    SP::Sync();
    return std::string(RW::SelectedId()) == id;
}

// Judges one drawn row against what a made detail says: whether it is shown, its nick and time exactly, and whether its mark
// holds a word. The mark's word is the interface language's, so only its presence is judged.
bool RowSays(int i, bool shown, const wchar_t* nick, const wchar_t* time, bool hostMark, std::string& why) {
    SP::PlayerWidgets w;
    if (!SP::PlayerAt(i, w)) { why = "row " + std::to_string(i) + " is not in the pool"; return false; }
    if (Visible(w.row) != shown) { why = "row " + std::to_string(i) + (shown ? " is hidden" : " is shown"); return false; }
    if (!shown) return true;
    std::wstring n, t, m;
    if (!Read(w.nick, n) || !Read(w.time, t) || !Read(w.mark, m)) { why = "row " + std::to_string(i) + " could not be read"; return false; }
    if (n != nick || t != time || m.empty() == hostMark) {
        why = "row " + std::to_string(i) + " reads '" + calls::Narrow(n) + "' '" + calls::Narrow(t) + "' '" + calls::Narrow(m) + "'";
        return false;
    }
    return true;
}

// A line that stands where it should: shown, and saying something.
bool LineSays(void* line, std::string& why, const char* what) {
    std::wstring text;
    if (!Read(line, text) || !Visible(line) || text.empty()) { why = std::string(what) + " is not drawn"; return false; }
    return true;
}

// The pane's Players section drawn from a made detail: three players, the host nameless, then the same lobby with its names
// kept private. A row is judged by what its text blocks read back, not by what the pane meant to write.
void CheckPlayers() {
    LD::Detail d;
    d.state = LD::State::Ready;
    d.namesKnown = true;
    d.players = {{std::string(), 5400, true}, {"Ghezra", 3725, false}, {"Pel", 59, false}};
    SP::ShowPlayers(d, "Test Lobby");
    std::string why;
    bool ok = RowSays(0, true, L"Test Lobby", L"1:30:00", true, why) && RowSays(1, true, L"Ghezra", L"1:02:05", false, why) &&
              RowSays(2, true, L"Pel", L"0:00:59", false, why) && RowSays(3, false, nullptr, nullptr, false, why) &&
              LineSays(SP::PlayersFootnote(), why, "the footnote under the rows");
    if (ok) {
        d.namesHidden = true;
        SP::ShowPlayers(d, "Test Lobby");
        ok = RowSays(0, false, nullptr, nullptr, false, why) && RowSays(1, false, nullptr, nullptr, false, why) &&
             LineSays(SP::PlayersNoteLine(), why, "the hidden-names line");
        if (ok && Visible(SP::PlayersFootnote())) {
            ok = false;
            why = "the footnote shows over hidden names";
        }
    }
    if (ok)
        UE_LOGW("server_browser_native: PLAYERS PASS -- a made detail drew three rows (the nameless host as the lobby's name "
                "and 'host', 3725 s as 1:02:05) and hidden names drew the hidden line and no row.");
    else
        UE_LOGE("server_browser_native: PLAYERS FAIL -- %s.", why.c_str());
}

// Picks the first unlocked row at or after `from`, as a click does, and opens Players over it. False when there is none.
bool PickUnlockedFrom(int from) {
    int at = -1;
    for (int i = from; i < RW::ShownRows() && at < 0; ++i)
        if (!RW::ShownAt(i).locked) at = i;
    if (at < 0) return false;
    g_shotId = RW::RowId(at);
    RW::Choose(g_shotId);
    TB::RepaintPick();
    TB::ScrollPickIntoView();
    SP::OnHeaderClicked(SP::PlayersHeader());   // Players is the open section, whatever the fold phase left
    SP::Sync();
    panels::Sync(true);
    ui::server_browser_actions::SyncEnabled();
    return true;
}

}  // namespace

// The fixture repeats a 59-second sample, refuses one fetch, then omits uptime and fills the table past its cut.
// The repaint counter includes failed requests. Only the data counter proves a replacement arrived.
void TickUptime(ue_wrap::widget_click::Handler onSort) {
    using coop::rig_verdict::Outcome;
    namespace SM = coop::session_manager;
    namespace Browser = ui::server_browser_native;
    namespace Actions = ui::server_browser_actions;
    enum class Step { List, Minute, Cached, Refused, Refresh, Rebuilt, Done };
    static const std::string mode = coop::config::ResolveEnum(::coop::config_registry::rows::browser_uptime_test);
    static Step step = Step::List;
    if (step == Step::Done || (mode != "parse" && mode != "pane")) return;
    static uint64_t generation = 0, data = 0;
    static int64_t edgeStartMs = 0;
    static uint64_t layoutDeadline = 0;
    const auto finish = [](Outcome result, const char* why) {
        step = Step::Done;
        coop::rig_verdict::Say("browser-uptime", result, "%s", why);
    };
    if (!SM::RowsHaveData() || RW::PaintedGeneration() != SM::RowsGeneration()) return;
    const auto fetch = [](Step next) {
        generation = RW::PaintedGeneration();
        data = SM::RowsDataGeneration();
        step = next;
        SM::Refresh();
    };
    if (step == Step::Cached || step == Step::Refused || step == Step::Refresh) {
        if (RW::PaintedGeneration() == generation) return;
        if (step == Step::Refused) {
            if (SM::RowsDataGeneration() != data || SM::FetchFailures() != 1)
                return finish(Outcome::Invalid, "fixture did not refuse the fetch");
        } else if (SM::RowsDataGeneration() == data || SM::FetchFailures()) {
            return finish(Outcome::Invalid, "fixture refresh failed");
        }
        if (std::string(RW::SelectedId()) != "edge") return finish(Outcome::Fail, "refresh lost selection");
    }
    switch (step) {
    case Step::List: {
        if (mode == "parse") {
            std::string why;
            if (!CheckUptimeRows(why)) return finish(Outcome::Fail, why.c_str());
            return finish(Outcome::Pass, "valid and malformed uptime rows");
        }
        if (l10n::ActiveLocale()[0] != '\0') return finish(Outcome::Invalid, "requires English");
        if (!UptimeReads(L"")) return finish(Outcome::Fail, "uptime without selection");
        if (!PickUptime("day") || !DayUptime()) return finish(Outcome::Fail, "day uptime missing");
        if (!ue_wrap::engine::SetWidgetVisibility(SP::UptimeLine(), 1) || U::WidgetVisibility(SP::UptimeLine()) != 1)
            return finish(Outcome::Invalid, "could not collapse the uptime line");
        SP::Sync();
        if (!DayUptime()) return finish(Outcome::Fail, "uptime stayed collapsed");
        if (!PickUptime("missing") || !UptimeReads(L"")) return finish(Outcome::Fail, "old master kept uptime");
        if (!PickUptime("max") || !UptimeReads(L"Uptime 24855 days, 3 hours, 14 minutes, 7 seconds"))
            return finish(Outcome::Fail, "maximum uptime wrong");
        if (!PickUptime("wrap") || !UptimeReads(L"")) return finish(Outcome::Fail, "invalid uptime shown");
        if (!PickUptime("zero") || !UptimeReads(L"Uptime 0 seconds")) return finish(Outcome::Fail, "zero uptime missing");
        coop::net::lobby::LobbyRow edge;
        if (!PickUptime("edge") || !RW::Selected(edge) || edge.uptimeSec != 59 || !UptimeReads(L"Uptime 59 seconds"))
            return finish(Outcome::Fail, "first minute missing");
        edgeStartMs = edge.uptimeStartMs;
        generation = RW::PaintedGeneration();
        step = Step::Minute;
        return;
    }
    case Step::Minute:
        if (RW::PaintedGeneration() != generation) return finish(Outcome::Invalid, "list replaced before minute change");
        if (UptimeReads(L"Uptime 59 seconds")) return;
        if (!UptimeInMinute(L"Uptime 1 minute, ", 60)) return finish(Outcome::Fail, "wrong minute");
        fetch(Step::Cached);
        return;
    case Step::Cached:
    case Step::Refused: {
        coop::net::lobby::LobbyRow edge;
        if (!RW::Selected(edge) || edge.uptimeStartMs != edgeStartMs || !UptimeInMinute(L"Uptime 1 minute, ", 60))
            return finish(Outcome::Fail, step == Step::Cached ? "cached list rolled back uptime" : "failed fetch lost uptime");
        fetch(step == Step::Cached ? Step::Refused : Step::Refresh);
        return;
    }
    case Step::Refresh: {
        coop::net::lobby::LobbyRow row;
        if (!RW::Selected(row) || row.uptimeSec != -1) return finish(Outcome::Fail, "replacement kept uptime");
        if (!UptimeReads(L"")) return finish(Outcome::Fail, "refresh left old uptime");
        if (!PickUptime("max") || !UptimeReads(L"Uptime 10 seconds")) return finish(Outcome::Fail, "lower count kept old clock");
        if (!PickUptime("day") || !DayUptime()) return finish(Outcome::Fail, "reselection lost uptime");
        Actions::SyncEnabled();
        if (RW::Matching() <= RW::kMaxRows || !onSort || !TB::ServerHeader() || U::WidgetIsEnabled(Actions::JoinButton()) != true)
            return finish(Outcome::Invalid, "missing sort fixture or selection");
        onSort(TB::ServerHeader(), nullptr);
        if (RW::CurrentSort().descending || !DayUptime())
            return finish(Outcome::Fail, "ascending sort lost uptime");
        onSort(TB::ServerHeader(), nullptr);
        if (*RW::SelectedId() || !UptimeReads(L"") || U::WidgetIsEnabled(Actions::JoinButton()) != false)
            return finish(Outcome::Fail, "sort kept dropped selection");
        onSort(TB::ServerHeader(), nullptr);
        if (!PickUptime("day") || !DayUptime()) return finish(Outcome::Fail, "sort lost reselection");
        Browser::OnLanguageChanged();
        if (SP::UptimeLine()) return finish(Outcome::Fail, "Forget kept uptime widget");
        step = Step::Rebuilt;
        layoutDeadline = ::GetTickCount64() + 30000;
        return;
    }
    case Step::Rebuilt: {
        if (std::string(RW::SelectedId()) != "day" || !DayUptime())
            return finish(Outcome::Fail, "rebuilt uptime missing");
        // Slate gives even a visible widget zero cached height before layout. Both headers and the footer
        // have to be on the rebuilt screen before the line and the open section can be judged.
        if (!Usable(Browser::BackButton()) || !Usable(SP::PlayersHeader()) || !Usable(SP::MoreInfoHeader())) {
            if (::GetTickCount64() >= layoutDeadline) return finish(Outcome::Invalid, "layout watchdog timeout");
            return;
        }
        ue_wrap::FVector2D line{}, body{};
        if (!U::WidgetLocalSize(SP::UptimeLine(), line) || !U::WidgetLocalSize(SP::PlayersBody(), body))
            return finish(Outcome::Invalid, "could not read pane layout");
        UE_LOGI("browser-uptime: arranged height %.1f for uptime, %.1f for Players", line.Y, body.Y);
        if (line.Y < 1.f || body.Y < 1.f) return finish(Outcome::Fail, "empty uptime or Players layout");
        return finish(Outcome::Pass, "selection, visibility, minute, cached and refused fetch, refresh, sort and rebuild");
    }
    case Step::Done: return;
    }
}

Move Run(int step, const Frame& f) {
    const uint64_t nowMs = f.nowMs;
    uint64_t& holdUntilMs = f.holdUntilMs;
    switch (step) {
        case kFoldClick: {
            // Judged once, before the pointer moves: the click changes the open section.
            if (!g_foldBegun) {
                g_foldBegun = true;
                CheckPlayers();   // its own verdict, said before the fold click's and not skipped by a FAIL of that one
                if (SP::Open() != SP::Section::Players) {
                    g_foldBegun = false;
                    UE_LOGE("server_browser_native: MORE INFO FAIL -- the pane did not start with Players open.");
                    return Jump(kFoldAfter);
                }
            }
            void* h = SP::MoreInfoHeader();
            const Click click = ClickStep(h, "MORE INFO", "the More info header");
            if (click == Click::Waiting) return Hold();
            g_foldBegun = false;   // the next run of the self-check judges them anew
            switch (click) {
                case Click::Done: break;
                case Click::NoRect:
                    UE_LOGE("server_browser_native: MORE INFO FAIL -- the More info header has no usable rect to click (%p).", h);
                    return Jump(kFoldAfter);
                case Click::Invalid: return Jump(kFoldAfter);
            }
            break;
        }
        case kFoldVerify: {
            const bool folded = SP::Open() == SP::Section::MoreInfo && Visible(SP::MoreInfoBody()) && !Visible(SP::PlayersBody());
            if (folded) {
                UE_LOGW("server_browser_native: MORE INFO PASS -- a click on the More info header opened that section and "
                        "folded Players.");
            } else {
                PC::LostClick();
                UE_LOGE("server_browser_native: MORE INFO FAIL -- after a click on the More info header the open section reads "
                        "%s, More info is %s and Players is %s (expected More info open, Visible, and Players hidden).",
                        SP::Open() == SP::Section::MoreInfo ? "More info" : "Players",
                        Visible(SP::MoreInfoBody()) ? "Visible" : "hidden", Visible(SP::PlayersBody()) ? "Visible" : "hidden");
            }
            // A FAIL is said and the ladder goes on to the next family, as every red arm does.
            break;
        }
        case kShotPick: {
            // The pick a click makes (the keys' path: the model's Choose, then every repaint OnRowClicked runs), on the first
            // row that is not locked: the fake master answers an unlocked lobby's detail with its players, bar one lobby that
            // answers hidden names (the next phase moves on from it).
            g_shotId.clear();
            if (!PickUnlockedFrom(0)) {
                UE_LOGE("server_browser_native: PANE SHOT SKIP -- the list shows %d row(s) and none is unlocked, so the pane "
                        "over a real picked row is UNMEASURED -- not passing.", RW::ShownRows());
                return Jump(kShotAfter);
            }
            holdUntilMs = nowMs + kDetailWaitMs;   // the bound on the wait below, which can only say INVALID
            break;
        }
        case kShotPlayers: {
            // The wait is on the detail itself: Ready is the master's answer, and the rows are read back as drawn. Nothing here
            // repaints the pane: it repaints on the menu tick that sees the answer land, which is the path measured. A terminal
            // answer that is not a detail is said at once.
            const std::string master = coop::net::master_slots::Selected().url;
            const LD::Detail d = LD::CopyDetail(master, g_shotId);
            if (d.state == LD::State::Ready && d.namesHidden) {
                // The lobby that keeps its names private has no rows to shoot: the next unlocked row is the one to show.
                int at = 0;
                while (at < RW::ShownRows() && RW::RowId(at) != g_shotId) ++at;
                if (PickUnlockedFrom(at + 1)) {
                    holdUntilMs = nowMs + kDetailWaitMs;
                    return Hold();
                }
                UE_LOGE("server_browser_native: PANE SHOT SKIP -- every unlocked row answers hidden names, so the pane over a "
                        "real picked row with players is UNMEASURED -- not passing.");
                return Jump(kShotAfter);
            }
            // Terminal: an answer that is not a detail, or one with no player rows to draw (nobody listed).
            const bool terminal = d.state == LD::State::Gone || d.state == LD::State::OldMaster ||
                                  d.state == LD::State::TooMany || d.state == LD::State::Failed ||
                                  (d.state == LD::State::Ready && d.players.empty());
            SP::PlayerWidgets w;
            const bool drawn = d.state == LD::State::Ready && SP::PlayerAt(0, w) && Visible(w.row) &&
                               SP::Open() == SP::Section::Players && Visible(SP::PlayersBody());
            if (!drawn && !terminal && nowMs < holdUntilMs) return Hold();   // WAITING: the answer or its repaint
            if (!drawn) {
                UE_LOGE("server_browser_native: PANE SHOT INVALID -- lobby '%s' detail state %d (waited up to %llu ms): the pane "
                        "never drew a real detail, so no frame holds what the shot describes -- not passing.",
                        g_shotId.c_str(), static_cast<int>(d.state), static_cast<unsigned long long>(kDetailWaitMs));
                return Jump(kShotAfter);
            }
            UE_LOGW("server_browser_native: PANE SHOT PLAYERS -- the pane shows picked lobby '%s' (unlocked) with Players open and "
                    "%d player(s) in its detail: the About lines over the Players rows, the host's row first and marked, then the "
                    "footnote.", g_shotId.c_str(), static_cast<int>(d.players.size()));
            holdUntilMs = nowMs + kShotHoldMs;
            break;
        }
        case kShotMore:
            if (nowMs < holdUntilMs) return Hold();   // HOLDING: give the capture poll a window
            SP::OnHeaderClicked(SP::MoreInfoHeader());
            if (SP::Open() != SP::Section::MoreInfo || !Visible(SP::MoreInfoBody()) || Visible(SP::PlayersBody())) {
                UE_LOGE("server_browser_native: PANE SHOT INVALID -- More info did not open over the picked lobby '%s', so the "
                        "frame is not the one the shot describes -- not passing.", g_shotId.c_str());
                return Jump(kShotAfter);
            }
            UE_LOGW("server_browser_native: PANE SHOT MORE -- the pane shows picked lobby '%s' with More info open: Connection, "
                    "Already in, Game, Multivoid, World, Mode, Cheats, Custom content, Host key, Listed.", g_shotId.c_str());
            holdUntilMs = nowMs + kShotHoldMs;
            break;
        case kShotMoreHold:
            if (nowMs < holdUntilMs) return Hold();   // HOLDING
            SP::OnHeaderClicked(SP::PlayersHeader());   // the pane is left on the section it opens on
            break;
        default:
            break;
    }
    return Advance();
}

}  // namespace ui::server_browser_selftest::pane
