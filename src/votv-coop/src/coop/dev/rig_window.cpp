// coop/dev/rig_window.cpp -- see coop/dev/rig_window.h.

#include "coop/dev/rig_window.h"

#include "ue_wrap/core/hook.h"
#include "ue_wrap/core/log.h"

#include <windows.h>

#include <cstdio>
#include <cwchar>

namespace coop::dev::rig_window {
namespace {

int g_x = 0, g_y = 0;

using CreateWindowExWFn = HWND(WINAPI*)(DWORD, LPCWSTR, LPCWSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE,
                                        LPVOID);
using SetWindowPosFn = BOOL(WINAPI*)(HWND, HWND, int, int, int, int, UINT);
using MoveWindowFn = BOOL(WINAPI*)(HWND, int, int, int, int, BOOL);
using HwndFn = BOOL(WINAPI*)(HWND);
using ShowWindowFn = BOOL(WINAPI*)(HWND, int);
CreateWindowExWFn g_create = nullptr;
SetWindowPosFn g_setPos = nullptr;
MoveWindowFn g_move = nullptr;
HwndFn g_setFg = nullptr;
HwndFn g_bringTop = nullptr;
ShowWindowFn g_show = nullptr;

constexpr wchar_t kClass[] = L"UnrealWindow";

bool IsGameWindow(HWND h) {
    if (!h || (::GetWindowLongW(h, GWL_STYLE) & WS_CHILD) != 0) return false;
    wchar_t cls[32] = {};
    return ::GetClassNameW(h, cls, 32) > 0 && std::wcscmp(cls, kClass) == 0;
}

HWND WINAPI CreateDetour(DWORD ex, LPCWSTR cls, LPCWSTR name, DWORD style, int x, int y, int w, int h, HWND parent,
                         HMENU menu, HINSTANCE inst, LPVOID param) {
    // A class given by atom has no name to read: only a named UnrealWindow, top level, is moved.
    const bool named = cls && reinterpret_cast<ULONG_PTR>(cls) > 0xFFFF;
    if (named && !(style & WS_CHILD) && std::wcscmp(cls, kClass) == 0) { x = g_x; y = g_y; }
    return g_create(ex, cls, name, style, x, y, w, h, parent, menu, inst, param);
}

BOOL WINAPI SetPosDetour(HWND hwnd, HWND after, int x, int y, int cx, int cy, UINT flags) {
    if (!(flags & SWP_NOMOVE) && IsGameWindow(hwnd)) { x = g_x; y = g_y; }
    return g_setPos(hwnd, after, x, y, cx, cy, flags);
}

BOOL WINAPI MoveDetour(HWND hwnd, int x, int y, int w, int h, BOOL repaint) {
    if (IsGameWindow(hwnd)) { x = g_x; y = g_y; }
    return g_move(hwnd, x, y, w, h, repaint);
}

// The game's window never takes the focus: measured, an off-screen game took it ~17 s after launch and a hand-back
// from outside was refused, so the user's keys went to a window they could not see.
BOOL WINAPI SetFgDetour(HWND hwnd) { return IsGameWindow(hwnd) ? TRUE : g_setFg(hwnd); }
BOOL WINAPI BringTopDetour(HWND hwnd) { return IsGameWindow(hwnd) ? TRUE : g_bringTop(hwnd); }
BOOL WINAPI ShowDetour(HWND hwnd, int cmd) {
    if (IsGameWindow(hwnd)) {
        if (cmd == SW_SHOW) cmd = SW_SHOWNA;
        else if (cmd == SW_SHOWNORMAL || cmd == SW_RESTORE || cmd == SW_SHOWDEFAULT) cmd = SW_SHOWNOACTIVATE;
    }
    return g_show(hwnd, cmd);
}

}  // namespace

void PatchIfAsked() {
    char v[64] = {};
    const DWORD n = ::GetEnvironmentVariableA("VOTVCOOP_RIG_OFFSCREEN", v, sizeof(v));
    if (n == 0 || n >= sizeof(v) || std::sscanf(v, "%d,%d", &g_x, &g_y) != 2) return;
    HMODULE user32 = ::GetModuleHandleW(L"user32.dll");
    if (!user32) user32 = ::LoadLibraryW(L"user32.dll");
    if (!user32 || !ue_wrap::hook::Init()) return;
    const auto hook = [user32](const char* name, void* detour, void* trampoline) {
        void* const target = reinterpret_cast<void*>(::GetProcAddress(user32, name));
        return target && ue_wrap::hook::Install(target, detour, reinterpret_cast<void**>(trampoline));
    };
    const bool ok = hook("CreateWindowExW", reinterpret_cast<void*>(&CreateDetour), &g_create) &&
                    hook("SetWindowPos", reinterpret_cast<void*>(&SetPosDetour), &g_setPos) &&
                    hook("MoveWindow", reinterpret_cast<void*>(&MoveDetour), &g_move) &&
                    hook("SetForegroundWindow", reinterpret_cast<void*>(&SetFgDetour), &g_setFg) &&
                    hook("BringWindowToTop", reinterpret_cast<void*>(&BringTopDetour), &g_bringTop) &&
                    hook("ShowWindow", reinterpret_cast<void*>(&ShowDetour), &g_show);
    UE_LOGI("[dev] rig_window: the game's window %s at (%d,%d), never activated",
            ok ? "is kept off screen" : "hooks FAILED, stays", g_x, g_y);
}

}  // namespace coop::dev::rig_window
