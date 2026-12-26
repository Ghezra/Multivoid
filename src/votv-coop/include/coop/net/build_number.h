// coop/net/build_number.h -- the build number of the version pair (game target + build).
//
// Two peers must carry the same value to share a lobby; the check is byte equality per lobby, an
// older cohort keeps playing among itself. Bumped on every wire change and on every release. Alone
// in its header because a bump compiles every file that includes it: include it where the number is
// read, never in a header that many files include. CMakeLists.txt, .github/ci/ledger_lib.ps1 and
// server/src/version_gate.rs read the line below as text.

#pragma once

#include <cstdint>
#include <string>

namespace coop::net {

inline constexpr uint16_t kProtocolVersion = 466;

// The build line. Ghezra/Multivoid's builds are their own line, shown "bg283" where upstream's are "b283": its numbers
// are minted apart from upstream's, so the same number names two different wires. A line build sets kLineBit, and
// what crosses to another peer -- the packet header, the admission challenge, the lobby record -- carries kWireBuild,
// so a "bg" build and a "b" build of the same number refuse each other as any two builds do. kProtocolVersion stays
// the build number itself, which the ledger, the release signature and the build scripts read. CMake's
// VOTVCOOP_BUILD_LINE ("" upstream, "g" on Ghezra/Multivoid) defines VOTVCOOP_BUILD_LINE_G.
#ifdef VOTVCOOP_BUILD_LINE_G
inline constexpr uint16_t kLineBit = 0x8000;
#else
inline constexpr uint16_t kLineBit = 0;
#endif
static_assert(kProtocolVersion < 0x8000, "the build number must leave the line bit free");
inline constexpr uint16_t kWireBuild = kProtocolVersion | kLineBit;

// A build as a player reads it: "b265", or "bg283" for a number on the wire with the line bit.
inline std::string BuildTag(uint32_t wire) {
    return std::string((wire & 0x8000u) ? "bg" : "b") + std::to_string(wire & 0x7FFFu);
}
inline std::string OurBuildTag() { return BuildTag(kWireBuild); }
// What follows a "b" a text already writes: "265", or "g283" on the line.
inline std::string OurBuildAfterB() { return OurBuildTag().substr(1); }
// The same build line as ours, read off a peer's wire number.
inline bool SameLine(uint32_t wire) { return (wire & 0x8000u) == kLineBit; }

}  // namespace coop::net
