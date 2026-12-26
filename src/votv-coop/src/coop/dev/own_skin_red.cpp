// coop/dev/own_skin_red.cpp -- see coop/dev/own_skin_red.h.

#include "coop/dev/own_skin_red.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/text/utf8_codec.h"
#include "ue_wrap/core/log.h"

#include <string>

namespace coop::dev::own_skin_red {
namespace {

bool InRig() { return !coop::config::ReadEnv("VOTVCOOP_CAN_EPOCH").empty(); }

Arm Read() {
    const std::string v = coop::config::ResolveEnum(coop::config_registry::rows::own_skin_red);
    if (v == "none") return Arm::None;
    if (!InRig()) {
        UE_LOGW("own_skin_drill: own_skin_red=%hs is ignored outside a process the test rig started", v.c_str());
        return Arm::None;
    }
    UE_LOGW("own_skin_drill: red arm %hs is on -- a part of the player's own skin is broken on purpose", v.c_str());
    if (v == "name") return Arm::Name;
    if (v == "judge") return Arm::Judge;
    if (v == "pak") return Arm::Pak;
    return Arm::Baker;
}

std::wstring Held() {
    const std::string v = coop::config::ResolveString(coop::config_registry::rows::own_skin_hold);
    if (v.empty() || !InRig()) return {};
    UE_LOGW("own_skin_drill: the skin of %hs is held as being made", v.c_str());
    return coop::text::FromUtf8Lossy(v.data(), v.size());
}

}  // namespace

bool Is(Arm arm) {
    static const Arm on = Read();
    return on == arm;
}

bool Holds(const std::filesystem::path& file) {
    static const std::wstring held = Held();
    return !held.empty() && file.filename().wstring() == held;
}

}  // namespace coop::dev::own_skin_red
