// coop/dev/drill_hand.cpp -- see coop/dev/drill_hand.h.

#include "coop/dev/drill_hand.h"

#include "coop/player/players_registry.h"

#include "ue_wrap/actors/inventory.h"
#include "ue_wrap/actors/prop_gather.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/sdk_profile.h"
#include "ue_wrap/engine/engine_mainplayer.h"

#include <cwctype>
#include <string>
#include <vector>

namespace coop::dev::drill_hand {

bool TakeIntoHandNow(const wchar_t* item, const wchar_t* cls, const float* fuel, const wchar_t* key) {
    void* p = coop::players::Registry::Get().Local();
    return p && ue_wrap::inventory::WriteHeldItem(item, cls, fuel, key) && ue_wrap::engine::CallMainPlayerUpdateHold(p);
}

bool TakeRowMatching(const wchar_t* needle, const wchar_t* cls) {
    namespace R = ue_wrap::reflection;
    void* const me = coop::players::Registry::Get().Local();
    std::vector<std::wstring> names;
    if (!me || !ue_wrap::prop_gather::ListNames(names)) return false;
    for (const std::wstring& n : names) {
        std::wstring low = n;
        for (wchar_t& c : low) c = static_cast<wchar_t>(std::towlower(c));
        if (low.find(needle) == std::wstring::npos) continue;
        TakeIntoHandNow(n.c_str(), cls);
        ue_wrap::engine::MainPlayerGrabState g{};
        if (ue_wrap::engine::ReadMainPlayerGrabState(me, g) && g.holdingActor && R::IsLive(g.holdingActor) &&
            R::NameEquals(R::NameOf(R::ClassOf(g.holdingActor)), cls)) {
            UE_LOGI("drill_hand: the hand holds %ls (row %ls)", cls, n.c_str());
            return true;
        }
    }
    return false;
}

void SayListedOnHost(const wchar_t* cls) {
    UE_LOGI("held-class: %ls listed on the host: %s", cls, ue_wrap::object_index::ClassByName(cls) ? "yes" : "no");
}

bool PressFire(void* player) {
    namespace R = ue_wrap::reflection;
    void* const fn = R::FindDispatchFunctionCached(R::ClassOf(player), ue_wrap::profile::name::MainPlayerFireInputEventFn58);
    if (!fn) return false;
    ue_wrap::ParamFrame f(fn);
    return f.valid() && ue_wrap::Call(player, f);
}

}  // namespace coop::dev::drill_hand
