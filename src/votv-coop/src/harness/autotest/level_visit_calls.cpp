// harness/autotest/level_visit_calls.cpp -- TEST-ONLY: see level_visit_calls.h.

#include "level_visit_calls.h"
#include "ue_wrap/actors/sleep.h"
#include "disc_drills.h"
#include "coop/player/cave_stream.h"
#include "ue_wrap/core/field_io.h"
#include "ue_wrap/actors/vitals.h"

#include "ue_wrap/core/call.h"
#include "ue_wrap/core/fname_utils.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_mainplayer.h"

#include <cstdint>
#include <string>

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

bool PrepareSleep(const std::string& map, const std::string& end) {
    if (map != "sl_caves" || end != "eaten") return true;
    bool ready = false;
    disc_drill::OnGameThread([&] {
        void* script = coop::cave_stream::Script();
        ready = script && ue_wrap::field_io::WriteFloatProperty(script, L"lvl", 1.e9f);
    });
    return ready;
}

bool End(const std::string& end, void* me, void* script) {
    if (end == "wait") return true;
    if (end == "death") return E::InvokeAddPlayerDamage(me, 1000.f, /*blood=*/true);  // the game's own lethal hit
    if (end == "sleep" || end == "eaten") {
        return ue_wrap::vitals::Write(ue_wrap::vitals::Field::Sleep, 80.f) &&
               ue_wrap::sleep::CallSleepBedless() && ue_wrap::sleep::IsSleeping();
    }
    if (end == "leave") {   // the cave's own way out: its transition's Enter, as the player's use calls it
        struct Ctx { void* level; void* found; } k{script ? R::OuterOf(script) : nullptr, nullptr};
        if (void* cls = OI::ClassByName(L"subAreaTransition_C"))
            OI::ForEachInstance(cls, [](void* ctx, void* o, int32_t) {
                auto* q = static_cast<Ctx*>(ctx);
                if (!q->found && R::IsLive(o) && R::OuterOf(o) == q->level) q->found = o;
            }, &k);
        void* fn = k.found ? R::FindFunction(R::ClassOf(k.found), L"ActionName") : nullptr;
        ue_wrap::ParamFrame pf(fn);
        std::wstring name = L"Enter";
        const R::FString fs{name.data(), static_cast<int32_t>(name.size()) + 1, static_cast<int32_t>(name.size()) + 1};
        return fn && pf.valid() && pf.Set<void*>(L"player", me) && pf.Set<R::FString>(L"name", fs) && ue_wrap::Call(k.found, pf);
    }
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
