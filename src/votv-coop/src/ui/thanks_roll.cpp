// ui/thanks_roll.cpp -- see ui/thanks_roll.h. The tree, built detached and attached with one AddChild
// (a slot's raw fields are read once, when Slate builds it, so every slot is written before that):
//
//   the game's rows container (a vertical box: our version line, "Alpha", "Build")
//     root (vertical box)
//       title: fixed, it never moves
//       window (size box, the fixed frame, ClipToBounds) >
//         columns (horizontal box)
//           left clip (size box, ClipToBounds) > roll (vertical box, the part that moves)
//             one copy of the column's text, then the same text again until it is taller than the window
//           line (size box > image, a thin solid rect)
//           right clip, built as the left one
//
// The sections go to the left and the right column in turn, in the list's order.

#include "ui/thanks_roll.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/dev/mod_settings_drill.h"
#include "coop/text/utf8_codec.h"
#include "coop/thanks/thanks_list.h"
#include "l10n/l10n.h"
#include "ui/native_screen.h"
#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/sdk_profile.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/umg_build.h"
#include "ue_wrap/engine/widget_state.h"

#include <windows.h>

#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <optional>
#include <string>
#include <vector>

namespace ui::thanks_roll {

namespace {

namespace NS = ui::native_screen;
namespace U = ue_wrap::umg;
namespace E = ue_wrap::engine;
namespace P = ue_wrap::profile;
namespace R = ue_wrap::reflection;
using coop::thanks_list::List;
using coop::thanks_list::Section;

// The frame, in Slate units. The version lines end near y 210 and the band behind the game's
// title starts near 412; this height ends 12 units above it. The game gives the rows container a
// canvas slot 500 units wide and a vertical box never lays a child wider than itself; the window
// stays inside that. A name wider than its column is cut by the column's clip: at its end on the
// right, at its start on the left.
constexpr float kWindowW = 400.f;
constexpr float kWindowH = 112.f;
constexpr float kGapAboveTitle = 14.f;     // the space under the game's "Build" line
constexpr float kGapUnderTitle = 4.f;
constexpr float kRuleW = 2.f;              // the line between the columns
constexpr float kRuleGap = 8.f;            // on each side of it
constexpr float kRuleAlpha = 0.4f;         // of the credits colour's own alpha
constexpr int   kWindowLines = 12;         // the second block has at least these: more than the window shows
constexpr float kLinesPerSecond = 3.f;     // the speed of the game's own patron list
// What the game's own credits text block ("Founder / Head of Development: ...", bottom left of the
// menu) says of its type: the font struct (face, typeface name, size), the line height, the colour
// with its opacity, and the shadow (none, in the dump: the kit's own black shadow is overwritten
// with the game's). The roll reads them off that live widget at every build, so it follows the
// game; the colour and shadow below are the values of the game's dump, used only when the widget
// cannot be found. Every line of the roll, the title included, is set in it. The section colours
// of the data file are not used: the file keeps them for the builds that still draw them, and
// this roll ignores them.
constexpr size_t kFontBytes = 0x80;  // room for the font struct's reflected members
struct TextStyle {
    int32_t pt = 10;
    uint8_t font[kFontBytes] = {};  // the live block's reflected font members, at their own offsets
    bool    haveFont = false;
    float   lineHeight = 0.9f;
    ue_wrap::FLinearColor colour{0.5f, 0.5f, 0.5f, 0.5f};
    ue_wrap::FVector2D shadowOffset{0.f, 0.f};
    ue_wrap::FLinearColor shadowColour{0.f, 0.f, 0.f, 0.f};
};

// ESlateVisibility.
constexpr uint8_t kCollapsed = 1, kHitTestInvisible = 3;

struct Column {
    void* roll = nullptr;    // the part that moves
    void* first = nullptr;   // the block holding one copy; its height is the distance of one round
    int   lines = 0;         // text lines in one copy; 0 for an empty column, which has nothing to move
    float phase = 0.f;       // how far round, from 0 to 1
};

void* g_menu = nullptr;            // the menu instance built into (compared, never dereferenced)
ue_wrap::CachedObjRef g_root;      // our root; its children are read only while it is alive
std::array<Column, 2> g_columns;   // left and right
bool g_rebuild = false;            // the language changed: build again
TextStyle g_style;                 // read off the credits block at each build; used while building
uint64_t g_builtGeneration = 0;    // the list generation the tree was built from
uint64_t g_lastAttemptMs = 0;      // one build attempt a second while one is failing
int  g_failures = 0;               // failed builds for this menu and list
bool g_settled = false;            // nothing more to do for this menu and list
constexpr int kMaxBuildAttempts = 5;
// When the columns last moved; none on a fresh build or after the roll was put away, so the first step is 0.
std::optional<std::chrono::steady_clock::time_point> g_lastTick;
bool g_hidden = false;            // ui.hide_thanks, as the row last told it
bool g_collapsed = false;          // the roll is put away for it: the standing root was collapsed

std::wstring Wide(const std::string& utf8) {
    return coop::text::FromUtf8Lossy(utf8.data(), utf8.size());  // the list's parser refused ill-formed text
}

// The headings this catalogue knows, marked where the template extractor reads them; the lookups below are by the
// title the master sent, so nothing else reads this array.
constexpr const char* const kMarked[] = {
#include "thanks_msgids.inc"
};

// A heading of the list through the catalogue; one it does not know comes back as it was sent.
std::wstring Heading(const char* ctx, const std::string& title) {
    return Wide(l10n::Tc(ctx, title.c_str()));
}

// The text block's layout as the engine reflects it, resolved once from the first live credits
// block: the members of its font struct, and the line height. A member the engine does not reflect
// is said once and the roll keeps the kit's value for it (for the font struct that is the menu
// font at the credits size). The font struct is copied member by member, never as one block: its
// composite-font shared pointer is not reflected, and a raw copy would alias it with no reference.
struct BlockLayout {
    bool resolved = false;
    std::vector<R::StructFieldInfo> fontMembers;
    int32_t lineHeightOff = -1;
};
BlockLayout g_layout;

void ResolveBlockLayout(void* blockClass) {
    g_layout.resolved = true;
    void* fontStruct = R::PropertyInnerStruct(blockClass, L"Font");
    if (fontStruct) g_layout.fontMembers = R::EnumerateStructFields(fontStruct);
    if (g_layout.fontMembers.empty())
        UE_LOGW("thanks_roll: the text block's Font struct is not reflected -- the roll keeps the "
                "kit's face and typeface");
    g_layout.lineHeightOff = R::FindPropertyOffset(blockClass, L"LineHeightPercentage");
    if (g_layout.lineHeightOff < 0)
        UE_LOGW("thanks_roll: the text block's LineHeightPercentage is not reflected -- the roll "
                "keeps the kit's line height");
}

// Reads the game's credits block off the live menu. A block that is not there, is not a text
// block, or reads as no type at all leaves the dump's values and says so once.
void ReadCreditsStyle(void* menu) {
    static bool said = false;
    static R::InstanceOffset creditsOff{P::name::UiMenuCreditsTextProp};  // resolved once per menu class
    g_style = TextStyle{};
    const int32_t off = creditsOff.Of(menu);
    const auto* block = static_cast<const uint8_t*>(NS::ReadPtr(menu, off));
    void* blockClass = block ? R::ClassOf(const_cast<uint8_t*>(block)) : nullptr;
    const bool isText = blockClass && R::ClassNameOf(const_cast<uint8_t*>(block)) == P::name::TextBlockClass;
    const int32_t pt = isText ? *reinterpret_cast<const int32_t*>(block + P::off::UTextBlock_Font +
                                                                  P::off::FSlateFontInfo_Size)
                              : 0;
    if (pt < 1 || pt > 100) {
        if (!said) UE_LOGW("thanks_roll: the game's credits text block was not found -- the roll "
                           "keeps the values of the game's dump");
        said = true;
        return;
    }
    if (!g_layout.resolved) ResolveBlockLayout(blockClass);
    g_style.pt = pt;
    for (const R::StructFieldInfo& m : g_layout.fontMembers) {
        if (m.offset < 0 || m.size <= 0 || static_cast<size_t>(m.offset + m.size) > kFontBytes) continue;
        std::memcpy(g_style.font + m.offset, block + P::off::UTextBlock_Font + m.offset,
                    static_cast<size_t>(m.size));
        g_style.haveFont = true;
    }
    if (g_layout.lineHeightOff >= 0)
        g_style.lineHeight = *reinterpret_cast<const float*>(block + g_layout.lineHeightOff);
    g_style.colour = *reinterpret_cast<const ue_wrap::FLinearColor*>(block + P::off::UTextBlock_ColorAndOpacity);
    g_style.shadowOffset = *reinterpret_cast<const ue_wrap::FVector2D*>(block + P::off::UTextBlock_ShadowOffset);
    g_style.shadowColour =
        *reinterpret_cast<const ue_wrap::FLinearColor*>(block + P::off::UTextBlock_ShadowColorAndOpacity);
}

// A text block of the roll in the credits block's type. Built as the kit builds one (native_screen
// AddText), but the type is written BEFORE the block joins its parent: UMG bakes a block's
// properties into Slate when it is attached.
void* AddText(void* panel, const wchar_t* text, uint8_t justify) {
    void* block = NS::Spawn(P::name::TextBlockClass, panel);
    if (!block) return nullptr;
    U::StyleTextBlock(block, g_style.pt, g_style.colour, justify);
    auto* d = static_cast<uint8_t*>(block);
    if (g_style.haveFont) {
        for (const R::StructFieldInfo& m : g_layout.fontMembers)
            if (m.offset >= 0 && m.size > 0 && static_cast<size_t>(m.offset + m.size) <= kFontBytes)
                std::memcpy(d + P::off::UTextBlock_Font + m.offset, g_style.font + m.offset,
                            static_cast<size_t>(m.size));
        *reinterpret_cast<int32_t*>(d + P::off::UTextBlock_Font + P::off::FSlateFontInfo_Size) = g_style.pt;
    }
    if (g_layout.lineHeightOff >= 0)
        *reinterpret_cast<float*>(d + g_layout.lineHeightOff) = g_style.lineHeight;
    *reinterpret_cast<ue_wrap::FVector2D*>(d + P::off::UTextBlock_ShadowOffset) = g_style.shadowOffset;
    *reinterpret_cast<ue_wrap::FLinearColor*>(d + P::off::UTextBlock_ShadowColorAndOpacity) =
        g_style.shadowColour;
    E::SetWidgetText(block, text);
    U::AddChild(panel, block);
    return block;
}

void PadSlot(void* slot, size_t padOff, float l, float t, float r, float b) {
    if (slot) NS::SetSlotPadding(slot, padOff, l, t, r, b);
}

// The rows container the game's version label sits in: the label's row, then the row's parent.
void* RowsContainer(void* versionText) {
    const int32_t parentOff = static_cast<int32_t>(P::off::UPanelSlot_Parent);
    void* row = NS::ReadPtr(NS::SlotOf(versionText), parentOff);
    return row ? NS::ReadPtr(NS::SlotOf(row), parentOff) : nullptr;
}

// The title above the columns. A list with none has no line, and the window takes the title's gap.
bool AddTitle(void* root, const List& list) {
    const std::wstring title = Heading("thanks title", list.title);
    if (title.empty()) return true;
    void* head = AddText(root, title.c_str(), NS::kJustLeft);
    if (!head) return false;
    PadSlot(NS::SlotOf(head), P::off::UVerticalBoxSlot_Padding, 0.f, kGapAboveTitle, 0.f, 0.f);
    return true;
}

// One copy of a column's text: every second section of the list from `from`, each as its heading behind a
// '>', its names behind dashes, as the game lists its own supporters, and one blank line. The marks are the
// roll's; the data file holds names and nothing else. `lines` takes the copy's line count.
std::wstring CopyText(const List& list, size_t from, int& lines) {
    std::wstring text;
    lines = 0;
    for (size_t i = from; i < list.sections.size(); i += 2) {
        const Section& section = list.sections[i];
        if (lines) text.push_back(L'\n');
        text.push_back(L'>');
        text += Heading("thanks section", section.title);
        for (const std::string& name : section.names) {
            text += L"\n- ";
            text += Wide(name);
        }
        text.push_back(L'\n');  // the blank line under the section
        lines += static_cast<int>(section.names.size()) + 2;
    }
    return text;
}

// One column of the window: the clip its roll passes behind, holding one copy and under it the same text
// again until that is taller than the window, so a short list never shows a hole. A list of one section
// leaves the right column its clip alone.
bool BuildColumn(void* columns, const List& list, size_t from, uint8_t justify, Column& out) {
    out = Column{};
    void* clip = NS::Spawn(L"SizeBox", columns);
    void* roll = clip ? NS::Spawn(P::name::VerticalBoxClass, clip) : nullptr;
    if (!roll) return false;
    U::SetClipping(clip, 1);  // ClipToBounds: the window the roll passes behind

    int lines = 0;
    const std::wstring copy = CopyText(list, from, lines);
    if (lines > 0) {
        std::wstring more = copy;
        for (int shown = lines; shown < kWindowLines; shown += lines) {
            more.push_back(L'\n');
            more += copy;
        }
        void* first = AddText(roll, copy.c_str(), justify);
        if (!first || !AddText(roll, more.c_str(), justify)) return false;
        out = Column{roll, first, lines, 0.f};
    }
    U::SetContent(clip, roll);
    NS::AddHFill(columns, clip, 1.f, NS::kFill, NS::kFill);
    return true;
}

// The thin line between the columns: an image with no art, only a tint, in the credits colour made fainter.
bool AddRule(void* columns) {
    void* box = NS::Spawn(L"SizeBox", columns);
    void* image = box ? NS::Spawn(L"Image", box) : nullptr;
    if (!image) return false;
    ue_wrap::FLinearColor colour = g_style.colour;
    colour.A *= kRuleAlpha;
    U::SetImageTintRaw(image, colour);
    U::SetContent(box, image);
    U::SetSizeBoxWidth(box, kRuleW);
    PadSlot(NS::AddHFill(columns, box, 0.f, NS::kFill, NS::kFill),
            P::off::UHorizontalBoxSlot_Padding, kRuleGap, 0.f, kRuleGap, 0.f);
    return true;
}

// Build the whole tree detached, then attach it as the container's last row. False leaves
// nothing attached; the unattached widgets are collected with the next GC.
bool Build(void* container, const List& list) {
    void* root = NS::Spawn(P::name::VerticalBoxClass, container);
    if (!root) return false;
    E::SetWidgetVisibility(root, kHitTestInvisible);  // drawn, never a click target
    if (!AddTitle(root, list)) return false;

    void* window = NS::Spawn(L"SizeBox", root);
    void* columns = window ? NS::Spawn(L"HorizontalBox", window) : nullptr;
    if (!columns) return false;
    U::SetSizeBoxWidth(window, kWindowW);
    U::SetSizeBoxHeight(window, kWindowH);
    U::SetClipping(window, 1);  // ClipToBounds

    if (!BuildColumn(columns, list, 0, NS::kJustRight, g_columns[0]) || !AddRule(columns) ||
        !BuildColumn(columns, list, 1, NS::kJustLeft, g_columns[1]))
        return false;
    U::SetContent(window, columns);
    PadSlot(NS::AddVFill(root, window, 0.f, NS::kLeft, NS::kTop),
            P::off::UVerticalBoxSlot_Padding, 0.f, list.title.empty() ? kGapAboveTitle : kGapUnderTitle,
            0.f, 0.f);

    if (!U::AddChild(container, root)) return false;
    g_root.Set(root);
    g_lastTick.reset();
    return true;
}

// One menu tick of one column, as the game's patron list moves: the phase goes once round in the time the
// copy's lines take at kLinesPerSecond, and the roll stands that share of one copy's height higher. A block
// not yet laid out is 0 high, so the roll stands at the top.
void Scroll(Column& c, float dt) {
    if (c.lines <= 0) return;
    c.phase = std::fmod(c.phase + dt * kLinesPerSecond / static_cast<float>(c.lines), 1.f);
    ue_wrap::FVector2D size{};
    if (!U::WidgetDesiredSize(c.first, size)) return;
    U::SetRenderTranslation(c.roll, ue_wrap::FVector2D{0.f, -c.phase * size.Y});
}

// The row's subscriber, and its first read. A roll that was never built is built at the next tick, so the throttle is reset.
void OnHideRow() {
    g_hidden = coop::config::ResolveFlag(::coop::config_registry::rows::ui_hide_thanks);
    g_lastAttemptMs = 0;
    UE_LOGI("thanks_roll: the thanks list is %s", g_hidden ? "hidden (ui.hide_thanks)" : "shown");
}

// Applies the row, on its edges only. True while the roll is put away.
bool Hidden() {
    // Subscribed before the first read, as the config asks; a later set arrives on the game thread.
    static const bool followed = [] {
        coop::config::Subscribe(::coop::config_registry::rows::ui_hide_thanks, &OnHideRow);
        OnHideRow();
        return true;
    }();
    (void)followed;
    const bool hide = g_hidden && !coop::dev::mod_settings_drill::ThanksRollKept();
    if (hide != g_collapsed) {
        if (g_root.Alive()) E::SetWidgetVisibility(g_root.Raw(), hide ? kCollapsed : kHitTestInvisible);
        g_collapsed = hide;
    }
    return hide;
}

}  // namespace

bool IsHidden() { return g_hidden; }

void OnLanguageChanged() {
    g_rebuild = true;       // the section headings are looked up at a build
    g_lastAttemptMs = 0;
}

std::optional<uint8_t> RootVisibility() {
    void* const root = g_root.Get();
    return root ? ue_wrap::umg::WidgetVisibility(root) : std::nullopt;
}

void OnMenuTick(void* menu, void* versionText) {
    if (!menu || !versionText) return;
    if (Hidden()) {
        g_lastTick.reset();  // the time it is put away is not rolled through
        return;
    }
    const uint64_t generation = coop::thanks_list::Generation();
    const bool same = menu == g_menu && generation == g_builtGeneration;
    const bool current = same && !g_rebuild;
    if (current && g_settled) return;  // an empty list, or a build that kept failing: nothing to drive
    const bool alive = g_root.Alive();
    if (current && alive) {
        const auto tick = std::chrono::steady_clock::now();
        const float dt = g_lastTick ? std::chrono::duration<float>(tick - *g_lastTick).count() : 0.f;
        g_lastTick = tick;
        for (Column& c : g_columns) Scroll(c, dt);
        return;
    }
    const uint64_t now = ::GetTickCount64();
    if (now - g_lastAttemptMs < 1000) return;
    g_lastAttemptMs = now;

    void* container = RowsContainer(versionText);
    if (!container) return;
    // A replaced list rebuilds the roll: the old root leaves the container first.
    if (alive && menu == g_menu) U::RemoveChild(container, g_root.Raw());
    g_root.Reset();
    g_columns = {};
    g_rebuild = false;
    if (!current) { g_failures = 0; g_settled = false; }

    List list;
    g_builtGeneration = coop::thanks_list::Copy(list);
    g_menu = menu;
    if (list.sections.empty()) { g_settled = true; return; }  // no roll until the list moves
    ReadCreditsStyle(menu);
    if (Build(container, list)) {
        UE_LOGI("thanks_roll: built under the version lines (revision %d, %zu sections, columns of %d and %d "
                "lines, credits style: %d pt, colour %.2f %.2f %.2f %.2f)", list.revision, list.sections.size(),
                g_columns[0].lines, g_columns[1].lines, g_style.pt, g_style.colour.R, g_style.colour.G,
                g_style.colour.B, g_style.colour.A);
    } else if (++g_failures >= kMaxBuildAttempts) {
        g_settled = true;
        UE_LOGE("thanks_roll: build failed %d times -- no roll on this menu", g_failures);
    }
}

}  // namespace ui::thanks_roll
