#include "ue_wrap/core/wine_cpp_error.h"

#include "ue_wrap/core/log.h"

#include <windows.h>
#include <psapi.h>

#include <intrin.h>

#include <atomic>
#include <cstring>
#include <system_error>

namespace ue_wrap::wine_cpp_error {
namespace {

constexpr char kName[] = "?_Throw_Cpp_error@std@@YAXH@Z";
constexpr int kLoggedCalls = 32;   // the first calls name their callers; later ones are only counted
std::atomic<int> g_calls{0};
void* g_drillSlot = nullptr;

bool EnvOn(const char* name) {
    char v[8]{};
    return ::GetEnvironmentVariableA(name, v, sizeof(v)) > 0 && v[0] == '1';
}

bool OnWine() {
    const HMODULE ntdll = ::GetModuleHandleW(L"ntdll.dll");
    return ntdll && ::GetProcAddress(ntdll, "wine_get_version");
}

// Microsoft's table: the int each caller passes, and the error it stands for.
[[noreturn]] void __cdecl ThrowCppError(int code) {
    static constexpr std::errc kCodes[] = {
        std::errc::device_or_resource_busy, std::errc::invalid_argument,       std::errc::no_such_process,
        std::errc::not_enough_memory,       std::errc::operation_not_permitted, std::errc::resource_deadlock_would_occur,
        std::errc::resource_unavailable_try_again};
    const int n = g_calls.fetch_add(1, std::memory_order_relaxed) + 1;
    if (n <= kLoggedCalls) {
        void* const from = _ReturnAddress();
        HMODULE mod = nullptr;
        wchar_t path[MAX_PATH] = L"?";
        if (::GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                 static_cast<LPCWSTR>(from), &mod))
            ::GetModuleFileNameW(mod, path, MAX_PATH);
        const wchar_t* base = std::wcsrchr(path, L'\\');
        UE_LOGW("wine_cpp_error: std::_Throw_Cpp_error(%d) from %ls+0x%llX (call %d), thrown as std::system_error", code,
                base ? base + 1 : path,
                static_cast<unsigned long long>(static_cast<const char*>(from) - reinterpret_cast<const char*>(mod)), n);
    }
    const bool known = code >= 0 && code < static_cast<int>(sizeof(kCodes) / sizeof(kCodes[0]));
    throw std::system_error(std::make_error_code(known ? kCodes[code] : std::errc::invalid_argument));
}

// Points `mod`'s import of MSVCP140's _Throw_Cpp_error at ours; true when it had one.
bool PatchModule(HMODULE mod) {
    auto* const b = reinterpret_cast<uint8_t*>(mod);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(b);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(b + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) return false;
    const IMAGE_DATA_DIRECTORY& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress) return false;
    for (auto* d = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(b + dir.VirtualAddress); d->Name; ++d) {
        if (_stricmp(reinterpret_cast<const char*>(b + d->Name), "msvcp140.dll") != 0 || !d->OriginalFirstThunk) continue;
        const auto* names = reinterpret_cast<const IMAGE_THUNK_DATA64*>(b + d->OriginalFirstThunk);
        auto* slots = reinterpret_cast<IMAGE_THUNK_DATA64*>(b + d->FirstThunk);
        for (; names->u1.AddressOfData; ++names, ++slots) {
            if (IMAGE_SNAP_BY_ORDINAL64(names->u1.Ordinal)) continue;
            const auto* byName = reinterpret_cast<const IMAGE_IMPORT_BY_NAME*>(b + names->u1.AddressOfData);
            if (std::strcmp(reinterpret_cast<const char*>(byName->Name), kName) != 0) continue;
            DWORD old = 0;
            if (!::VirtualProtect(&slots->u1.Function, sizeof(slots->u1.Function), PAGE_READWRITE, &old)) return false;
            slots->u1.Function = reinterpret_cast<ULONGLONG>(&ThrowCppError);
            DWORD tmp = 0;
            ::VirtualProtect(&slots->u1.Function, sizeof(slots->u1.Function), old, &tmp);
            if (!g_drillSlot) g_drillSlot = &slots->u1.Function;
            return true;
        }
    }
    return false;
}

void Drill(bool wine) {
    if (!wine) { UE_LOGI("wine_cpp_error: drill INVALID (not running under Wine)"); return; }
    void* fn = nullptr;
    if (g_drillSlot) std::memcpy(&fn, g_drillSlot, sizeof(fn));
    if (fn != reinterpret_cast<void*>(&ThrowCppError)) {
        UE_LOGI("wine_cpp_error: drill FAIL (no module's import of _Throw_Cpp_error is ours; calling Wine's stub would end the game)");
        return;
    }
    try {
        reinterpret_cast<void(__cdecl*)(int)>(fn)(5);
        UE_LOGI("wine_cpp_error: drill FAIL (the call returned)");
    } catch (const std::system_error& e) {
        const bool ok = e.code() == std::errc::resource_deadlock_would_occur;
        UE_LOGI("wine_cpp_error: drill %s (the patched import threw std::system_error '%s')", ok ? "PASS" : "FAIL", e.what());
    }
}

}  // namespace

void Install() {
    const bool wine = OnWine();
    if (wine && !EnvOn("VOTVCOOP_CPP_ERROR_OFF")) {
        HMODULE mods[1024];
        DWORD bytes = 0;
        int patched = 0, total = 0;
        if (::K32EnumProcessModules(::GetCurrentProcess(), mods, sizeof(mods), &bytes)) {
            total = static_cast<int>(bytes / sizeof(HMODULE));
            if (total > 1024) total = 1024;
            for (int i = 0; i < total; ++i) patched += PatchModule(mods[i]) ? 1 : 0;
        }
        UE_LOGI("wine_cpp_error: under Wine; %d of %d modules' std::_Throw_Cpp_error now throws as on Windows", patched, total);
    }
    if (EnvOn("VOTVCOOP_CPP_ERROR_DRILL")) Drill(wine);
}

}  // namespace ue_wrap::wine_cpp_error
