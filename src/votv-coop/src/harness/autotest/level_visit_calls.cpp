// harness/autotest/level_visit_calls.cpp -- TEST-ONLY: see level_visit_calls.h.

#include "level_visit_calls.h"

#include "ue_wrap/core/call.h"
#include "ue_wrap/core/fname_utils.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_mainplayer.h"

#include <cstdint>

namespace harness::autotest::level_visit_calls {
namespace {

namespace R  = ue_wrap::reflection;
namespace E  = ue_wrap::engine;
namespace OI = ue_wrap::object_index;

// The pause menu: the game mode's own ui_menu_C, the one live instance that is not a class default.
void* PauseMenu() {
    void* cls = OI::ClassByName(L"ui_menu_C");
    void* found = nullptr;
    if (cls)
        OI::ForEachInstance(cls, [](void* ctx, void* o, int32_t) {
            void*& f = *static_cast<void**>(ctx);
            if (!f && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) f = o;
        }, &found);
    return found;
}

}  // namespace

bool LoadLevel(void* author, const std::wstring& map, const std::wstring& option) {
    void* lib = R::FindClassDefaultObject(L"lib_C");
    void* fn = lib ? R::FindFunction(R::ClassOf(lib), L"loadLevel") : nullptr;
    ue_wrap::ParamFrame pf(fn);
    std::wstring opt = option;  // borrowed for the synchronous call; the callee copies it
    const R::FString fs{opt.data(), static_cast<int32_t>(opt.size()) + 1, static_cast<int32_t>(opt.size()) + 1};
    return fn && pf.valid() && pf.Set<R::FName>(L"level", ue_wrap::fname_utils::StringToFName(map)) &&
           pf.Set<R::FString>(L"option", fs) && pf.Set<bool>(L"clearSubArea", true) &&
           pf.Set<void*>(L"__WorldContext", author) && ue_wrap::Call(lib, pf);
}

bool End(const std::string& end, void* me, void* script) {
    if (end == "wait") return true;
    if (end == "death") return E::InvokeAddPlayerDamage(me, 1000.f, /*blood=*/true);  // the game's own lethal hit
    if (end == "menu") {
        void* menu = PauseMenu();
        return menu && LoadLevel(menu, L"menu", L"");
    }
    if (end == "quit") {
        void* cdo = R::FindClassDefaultObject(L"KismetSystemLibrary");
        void* fn = cdo ? R::FindFunction(R::ClassOf(cdo), L"QuitGame") : nullptr;
        ue_wrap::ParamFrame pf(fn);
        return fn && pf.valid() && pf.Set<void*>(L"WorldContextObject", script) && ue_wrap::Call(cdo, pf);
    }
    void* lib = R::FindClassDefaultObject(L"lib_C");
    void* fn = lib ? R::FindFunction(R::ClassOf(lib), L"End") : nullptr;
    ue_wrap::ParamFrame pf(fn);
    return fn && pf.valid() && pf.Set<void*>(L"__WorldContext", script) && ue_wrap::Call(lib, pf);
}

}  // namespace harness::autotest::level_visit_calls
