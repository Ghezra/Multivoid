// ue_wrap/core/pak_mount.h -- mount and unmount a .pak while the game runs, through the helpers the game's own
// plugins expose.
//
// VOTV ships URyRuntimePakHelpers and UPakLoaderLibrary (UBlueprintFunctionLibrary classes) whose functions reach the
// engine's pak file system. This wraps those reflected calls -- pure engine access, no coop or gameplay logic
// (principle 7). The classes and functions are looked up once and kept; a name that is not there is said once.
//
// Game thread only (the calls go through ProcessEvent).

#pragma once

#include <string>
#include <vector>

namespace ue_wrap::pak_mount {

// Which of the functions below the two libraries have.
struct Functions {
    bool unmount = false;  // RyRuntimePakHelpers::UnmountPakFile
    bool mounted = false;  // RyRuntimePakHelpers::GetMountedPakFilenames
    bool mountAt = false;  // PakLoaderLibrary::MountPakFile
};
Functions Found();

// PakLoaderLibrary::MountPakFile(pakFile, mountPath): a mount at a mount point the caller names. False also when the
// function is not there or the call does not dispatch.
bool MountAt(const std::wstring& pakFile, const std::wstring& mountPath);

// RyRuntimePakHelpers::UnmountPakFile: the library's own answer. False as for MountAt.
bool Unmount(const std::wstring& pakFile);

// RyRuntimePakHelpers::GetMountedPakFilenames into `out`. False, `out` empty, when the function is not there or the call
// does not dispatch.
bool Mounted(std::vector<std::wstring>& out);

}  // namespace ue_wrap::pak_mount
