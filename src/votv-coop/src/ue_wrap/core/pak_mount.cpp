// ue_wrap/core/pak_mount.cpp -- see ue_wrap/core/pak_mount.h.

#include "ue_wrap/core/pak_mount.h"

#include "ue_wrap/core/call.h"
#include "ue_wrap/core/field_io.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"

#include <cstdint>

namespace ue_wrap::pak_mount {

namespace {

namespace R = ue_wrap::reflection;

// A static library function and the class default object it is dispatched on, looked up on the first use. Both libraries
// are native classes of the game's own plugins, so what is missing then stays missing.
struct Member {
    const wchar_t* cls;
    const wchar_t* name;
    bool tried = false;
    void* cdo = nullptr;
    void* fn = nullptr;

    bool Resolve() {
        if (!tried) {
            tried = true;
            cdo = R::FindClassDefaultObject(cls);
            fn = cdo ? R::FindFunction(R::ClassOf(cdo), name) : nullptr;
            if (!fn) UE_LOGW("pak_mount: %ls::%ls not found", cls, name);
        }
        return fn != nullptr;
    }
};

Member g_unmount{L"RyRuntimePakHelpers", L"UnmountPakFile"};
Member g_mounted{L"RyRuntimePakHelpers", L"GetMountedPakFilenames"};
Member g_mountAt{L"PakLoaderLibrary", L"MountPakFile"};

// An FString parameter that aliases `s` for the call: the callee reads it and keeps nothing, as for
// asset_load's path. Num counts the trailing NUL.
R::FString Borrow(std::wstring& s) {
    const int32_t n = static_cast<int32_t>(s.size()) + 1;
    return R::FString{s.data(), n, n};
}

bool Dispatch(Member& m, ParamFrame& f) {
    if (!Call(m.cdo, f)) {
        UE_LOGW("pak_mount: %ls::%ls did not dispatch", m.cls, m.name);
        return false;
    }
    return true;
}

}  // namespace

Functions Found() {
    Functions out;
    out.unmount = g_unmount.Resolve();
    out.mounted = g_mounted.Resolve();
    out.mountAt = g_mountAt.Resolve();
    return out;
}

bool MountAt(const std::wstring& pakFile, const std::wstring& mountPath) {
    if (!g_mountAt.Resolve()) return false;
    std::wstring file(pakFile), at(mountPath);
    ParamFrame f(g_mountAt.fn);
    if (!f.Set<R::FString>(L"PakFilename", Borrow(file)) || !f.Set<R::FString>(L"MountPath", Borrow(at))) return false;
    return Dispatch(g_mountAt, f) && f.Get<bool>(L"ReturnValue");
}

bool Unmount(const std::wstring& pakFile) {
    if (!g_unmount.Resolve()) return false;
    std::wstring file(pakFile);
    ParamFrame f(g_unmount.fn);
    if (!f.Set<R::FString>(L"pakFilePath", Borrow(file))) return false;
    return Dispatch(g_unmount, f) && f.Get<bool>(L"ReturnValue");
}

bool Mounted(std::vector<std::wstring>& out) {
    out.clear();
    if (!g_mounted.Resolve()) return false;
    ParamFrame f(g_mounted.fn);
    const int32_t off = f.ParamOffset(L"mountedPakFilenames");
    if (off < 0 || off + static_cast<int32_t>(sizeof(field_io::TArrayView)) > f.FrameSize()) {
        UE_LOGW("pak_mount: GetMountedPakFilenames has no 'mountedPakFilenames' array in this build");
        return false;
    }
    if (!Dispatch(g_mounted, f)) return false;
    out = field_io::ReadFStringArrayField(f.data(), off);
    // The engine allocated the array and its strings into the frame: writing an empty array over it gives them back.
    field_io::WriteFStringArrayField(f.data(), off, {});
    return true;
}

}  // namespace ue_wrap::pak_mount
