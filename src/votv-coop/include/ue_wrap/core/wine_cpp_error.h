// ue_wrap/core/wine_cpp_error.h -- under Wine, std::_Throw_Cpp_error throws instead of killing the game.
//
// The C++ library throws std::system_error through MSVCP140's std::_Throw_Cpp_error when a
// std::thread or std::mutex call fails (a join of a thread that cannot be joined, say). Wine's and
// Proton's MSVCP140 do not implement it: the export is a stub that raises a fatal exception, and the
// stub has no unwind data, so Proton logs "unable to dispatch exception" and the game closes with no
// crash report (issue 415). On Windows the same call is an ordinary C++ exception its caller may
// catch. Under Wine only, every loaded module's import of it is pointed at our own copy, which throws
// what Microsoft's does, and each call logs its error code and the module and offset that made it.
#pragma once

namespace ue_wrap::wine_cpp_error {

// Once at boot. Nothing outside Wine. Red: VOTVCOOP_CPP_ERROR_OFF=1 leaves the imports alone.
// Drill: VOTVCOOP_CPP_ERROR_DRILL=1 calls a patched import and logs PASS when its throw is caught,
// FAIL when the import is still Wine's stub, and INVALID outside Wine.
void Install();

}  // namespace ue_wrap::wine_cpp_error
