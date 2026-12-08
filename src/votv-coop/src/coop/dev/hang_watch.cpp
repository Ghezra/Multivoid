// coop/dev/hang_watch.cpp -- [dev] a stopped game thread's stack, said in the log. See coop/dev/hang_watch.h.

#include "coop/dev/hang_watch.h"

#include "coop/config/config.h"
#include "ue_wrap/core/log.h"

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <cstdlib>

namespace coop::dev::hang_watch {
namespace {

constexpr int kFrames = 48;
constexpr uint64_t kSayAtMs[] = {8000, 20000, 45000};

std::atomic<uint64_t> g_beatMs{0};
std::atomic<DWORD> g_gameTid{0};

bool On() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_HANG_WATCH") == "1";
    return v;
}

// The game thread's frames, taken while it is suspended: nothing here allocates or takes a lock the game thread
// could hold, but the unwinder's own lookup.
int Unwind(HANDLE th, DWORD64* pcs) {
    CONTEXT ctx{};
    ctx.ContextFlags = CONTEXT_FULL;
    if (!::GetThreadContext(th, &ctx)) return 0;
    int n = 0;
    while (n < kFrames && ctx.Rip) {
        pcs[n++] = ctx.Rip;
        DWORD64 base = 0;
        PRUNTIME_FUNCTION fn = ::RtlLookupFunctionEntry(ctx.Rip, &base, nullptr);
        if (!fn) {   // a leaf: its return address is at the stack's top
            ctx.Rip = *reinterpret_cast<DWORD64*>(ctx.Rsp);
            ctx.Rsp += 8;
            continue;
        }
        void* handlerData = nullptr;
        DWORD64 establisher = 0;
        ::RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, ctx.Rip, fn, &ctx, &handlerData, &establisher, nullptr);
    }
    return n;
}

void Say(DWORD tid, uint64_t stoppedMs) {
    HANDLE th = ::OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, tid);
    if (!th) {
        UE_LOGW("[HANG] the game thread (tid %lu) has not beaten for %llu ms; it cannot be opened (%lu)", tid,
                static_cast<unsigned long long>(stoppedMs), ::GetLastError());
        return;
    }
    DWORD64 pcs[kFrames];
    int n = 0;
    if (::SuspendThread(th) != static_cast<DWORD>(-1)) {
        n = Unwind(th, pcs);
        ::ResumeThread(th);
    }
    ::CloseHandle(th);
    UE_LOGW("[HANG] the game thread (tid %lu) has not beaten for %llu ms; its stack, %d frame(s):", tid,
            static_cast<unsigned long long>(stoppedMs), n);
    for (int i = 0; i < n; ++i) {
        HMODULE mod = nullptr;
        wchar_t path[MAX_PATH] = L"?";
        if (::GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                 reinterpret_cast<LPCWSTR>(pcs[i]), &mod))
            ::GetModuleFileNameW(mod, path, MAX_PATH);
        const wchar_t* name = path;
        for (const wchar_t* p = path; *p; ++p)
            if (*p == L'\\' || *p == L'/') name = p + 1;
        UE_LOGW("[HANG]   #%02d %ls+0x%llx", i, name,
                static_cast<unsigned long long>(pcs[i] - reinterpret_cast<DWORD64>(mod)));
    }
}

DWORD WINAPI Watch(void*) {
    uint64_t sawBeat = 0;
    size_t said = 0;
    for (;;) {
        ::Sleep(500);
        const uint64_t beat = g_beatMs.load(std::memory_order_relaxed);
        if (beat != sawBeat) {
            if (said) UE_LOGW("[HANG] the game thread beats again");
            sawBeat = beat;
            said = 0;
            continue;
        }
        const uint64_t stopped = ::GetTickCount64() - beat;
        if (said < std::size(kSayAtMs) && stopped >= kSayAtMs[said]) {
            ++said;
            Say(g_gameTid.load(std::memory_order_relaxed), stopped);
        }
    }
}

}  // namespace

void Beat() {
    if (!On()) return;
    const uint64_t now = ::GetTickCount64();
    g_beatMs.store(now, std::memory_order_relaxed);
    // VOTVCOOP_HANG_WATCH_RED_S=N: the watch's red, a stall of 12 s once, N s after its first beat.
    static const int s_redS = std::atoi(coop::config::ReadEnv("VOTVCOOP_HANG_WATCH_RED_S").c_str());
    static uint64_t s_first = now;
    static bool s_stalled = false;
    if (s_redS > 0 && !s_stalled && now - s_first >= static_cast<uint64_t>(s_redS) * 1000u) {
        s_stalled = true;
        UE_LOGW("[HANG] red: the game thread sleeps 12 s");
        ::Sleep(12000);
    }
    if (g_gameTid.load(std::memory_order_relaxed) != 0) return;
    g_gameTid.store(::GetCurrentThreadId(), std::memory_order_relaxed);
    HMODULE self = nullptr;   // the watcher keeps a hold on this module, so an unload cannot pull its code away
    ::GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&Watch), &self);
    if (HANDLE h = ::CreateThread(nullptr, 0, &Watch, nullptr, 0, nullptr)) ::CloseHandle(h);
    UE_LOGI("[HANG] watching the game thread (tid %lu)", ::GetCurrentThreadId());
}

}  // namespace coop::dev::hang_watch
