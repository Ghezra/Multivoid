// The placed pawn must never start the host's game a second time. Hold the streaming level
// hidden until its pawn is inert and the two BeginPlay watches can identify their exact actors.
#include "coop/player/cave_stream.h"

#include "coop/player/cave_layout.h"
#include "coop/player/cave_contents.h"
#include "coop/props/prop_echo_suppress.h"
#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/player/level_visit_maps.h"
#include "ue_wrap/core/asset_load.h"
#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/core/field_io.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/core/script_calls.h"
#include "ue_wrap/core/ufunction_hook.h"
#include "ue_wrap/engine/actor_end_play.h"
#include "ue_wrap/engine/data_table.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_pawn.h"
#include "ue_wrap/facts/function_row.h"
#include "ue_wrap/world/level_instance.h"

#include <windows.h>

#include <algorithm>
#include <unordered_map>
#include <vector>

namespace coop::cave_stream {
namespace {
namespace R = ue_wrap::reflection;
namespace E = ue_wrap::engine;
namespace SG = ue_wrap::script_gate;
namespace LI = ue_wrap::level_instance;
namespace DT = ue_wrap::data_table;
namespace A = ue_wrap::actor_end_play;
namespace M = level_visit_maps;

UE_FACT_FN(kPawn, "cave_stream", L"mainPlayer_C", L"ReceiveBeginPlay", Declared);
UE_FACT_FN(kScript, "cave_stream", L"sl_caves_C", L"ReceiveBeginPlay", Declared);
UE_FACT_FN(kMaster, "cave_stream", L"caveSplineMaster_C", L"ReceiveBeginPlay", Declared);
UE_FACT_FN(kSpawn, "cave_stream", L"GameplayStatics", L"BeginDeferredActorSpawnFromClass", Declared);

UE_FACT_FN(kClamp, "cave_stream", L"KismetMathLibrary", L"FClamp", Declared);

struct Stream {
    Phase phase = Phase::Empty;
    // While hidden, a streamed actor can still name the package world. Only its
    // slot identifies it across the handoff to the gameplay world.
    struct Loaded {
        void* actor = nullptr;
        R::SlotId slot{};
        void Set(void* p) { actor = p; slot = R::SlotOf(p); }
        void* Raw() const { return actor; }
        void* Get() const { return actor && R::IsLiveAt(actor, slot) ? actor : nullptr; }
    };
    Loaded level, pawn, script, master;
    ue_wrap::CachedObjRef handle, table;
    std::unordered_map<void*, R::SlotId> children;
    ue_wrap::FVector start{};
    void* graph = nullptr;
    int32_t pitchEnd = -1, pitchZ = -1;
    int32_t threshold = -1;
    std::vector<DT::RowRef> shifted;
    ULONGLONG since = 0;
    bool copy = false;
    bool pawnBlocked = false, scriptBlocked = false, started = false;
};
Stream g;
bool g_installed = false;
Observer g_observer = nullptr;

void Notify(Event event) {
    if (g_observer) g_observer(event);
}

SG::Verdict OnBegin(const SG::Call& c) {
    if (!c.object || !Level() || R::OuterOf(c.object) != Level()) return SG::Verdict::Run;
    if (c.object == g.pawn.Get()) {
        g.pawnBlocked = true;
        Notify(Event::Pawn);
        return SG::Verdict::Cancel;
    }
    if (c.object == Script()) {
        g.scriptBlocked = !Red("script");
        Notify(Event::Script);
        return g.scriptBlocked ? SG::Verdict::Cancel : SG::Verdict::Run;
    }
    if (c.object == Master()) {
        g.started = true;
        Notify(Event::Generator);
        if (g.copy) return SG::Verdict::Cancel;
    }
    return SG::Verdict::Run;
}

// The deferred return precedes construction, including spawns made by construction itself.
void Born(void*, void* source, void* actor) {
    if (!actor || !source || (g.phase != Phase::Showing && g.phase != Phase::Ready) || (!Owns(source) && !Owns(R::OuterOf(source)))) return;
    Adopt(actor);
    cave_contents::Born(actor);
}

void Ended(void* actor, A::Reason) {
    if (!g.level.Raw()) return;
    cave_contents::Forget(actor);
    g.children.erase(actor);
}

// Only this clamp drives the entrance pitch. All three uses of the component itself stay in world space.
void Pitch(void*, void* source, void*) {
    if (!g.graph || source != g.master.Get()) return;
    namespace UH = ue_wrap::ufunction_hook;
    const auto f = UH::CurrentCallerFrame();
    if (f.function != g.graph || f.codeOffset != g.pitchEnd || !f.locals) return;
    float* result = static_cast<float*>(UH::CurrentResult());
    if (!result) return;
    const float z = *reinterpret_cast<const float*>(f.locals + g.pitchZ);
    *result = std::clamp(z - M::kOriginZ, 0.f, 1000.f);  // the graph divides by 1000 immediately afterwards
}

bool BindPitch() {
    namespace SC = ue_wrap::script_calls;
    g.graph = R::FindFunction(R::ClassOf(Master()), L"ExecuteUbergraph_caveSplineMaster");
    auto clamp = ue_wrap::facts::Resolve(kClamp);
    std::vector<SC::CallSite> sites;
    if (!g.graph || !clamp || !SC::EnumerateCalls(g.graph, sites)) return false;
    for (const auto& site : sites) {
        if (!SC::SameCallee(site, clamp.Fn()) || site.end != 987) continue;
        g.pitchEnd = site.end;
        g.pitchZ = R::FindPropertyOffset(g.graph, L"CallFunc_BreakVector_Z");
        UE_LOGI("cave_stream: pitch clamp end=%d input=%d", g.pitchEnd, g.pitchZ);
        return g.pitchZ >= 0;
    }
    return false;
}

bool ShiftHeights() {
    void* table = ue_wrap::asset_load::LoadObjectByPath(L"/Game/objects/caves2/list_caveSplines.list_caveSplines");
    void* row = DT::RowStruct(table);
    const auto field = DT::MemberName(row, L"spawnHeight_point-extend_");
    g.threshold = row && !field.empty() ? R::FindPropertyOffset(row, field.c_str()) : -1;
    std::vector<DT::RowRef> rows;
    if (g.threshold < 0 || !DT::Rows(table, rows, "cave_stream")) return false;
    g.table.Set(table);
    for (const auto& r : rows) {
        for (auto name : {L"default_coal", L"default_iron", L"default_q", L"default_q_big",
                          L"dark", L"lifeCrys", L"flesh"}) {
            if (!R::NameEquals(r.key, name)) continue;
            DT::ShiftX(r, g.threshold, M::kOriginZ);
            g.shifted.push_back(r);
            break;
        }
    }
    void* script = Script();
    int32_t off = R::FindPropertyOffset(R::ClassOf(script), L"lvl");
    if (off < 0) return false;
    const float lvl = *reinterpret_cast<const float*>(static_cast<uint8_t*>(script) + off);
    return ue_wrap::field_io::WriteFloatProperty(script, L"lvl", lvl + M::kOriginZ);
}

void Restore() {
    if (g.table.Get())
        for (const auto& r : g.shifted) DT::ShiftX(r, g.threshold, -M::kOriginZ);
    g.shifted.clear();
}

void Fail(const char* why) {
    UE_LOGW("cave_stream: %s (%hs)", why, LI::DescribeState(g.handle.Get()).c_str());
    Notify(Event::Failure);
    Close();
}

bool Prepare(void* level) {
    g.level.Set(level);
    ue_wrap::object_index::DrainAll();
    for (void* a : M::LevelActors(level)) {
        const auto name = R::NameOf(R::ClassOf(a));
        if (R::NameEquals(name, L"mainPlayer_C")) g.pawn.Set(a);
        if (R::NameEquals(name, L"sl_caves_C")) g.script.Set(a);
        if (R::NameEquals(name, L"caveSplineMaster_C")) g.master.Set(a);
    }
    void* pawn = g.pawn.Get();
    UE_LOGI("cave_stream: hidden level=%p pawn=%p script=%p master=%p", level, pawn, Script(), Master());
    Notify(Event::Hidden);
    if (!pawn || !Script() || !Master() || A::HasBegunPlay(pawn) || A::HasBegunPlay(Script()) ||
        A::HasBegunPlay(Master()) || E::GetController(pawn) || LI::LoadedLevel(g.handle.Get())) return false;
    if (!Red("pawn") && E::MakePawnInert(pawn) != E::PawnInertResult::Made) return false;
    if (!BindPitch() || !ShiftHeights()) return false;
    g.phase = Phase::Showing;
    return LI::SetVisible(g.handle.Get(), true);
}
}  // namespace

void Install() {
    static bool tried = false;
    if (tried || !SG::IsInstalled()) return;
    tried = true;
    g_installed = SG::WatchName(kPawn, 0x43415650, OnBegin, nullptr) &&
                  SG::WatchName(kScript, 0x43415653, OnBegin, nullptr) &&
                  SG::WatchName(kMaster, 0x4341564d, OnBegin, nullptr) &&
                  ue_wrap::ufunction_hook::InstallPostHook(ue_wrap::facts::Resolve(kSpawn), Born) &&
                  ue_wrap::ufunction_hook::InstallPostHook(ue_wrap::facts::Resolve(kClamp), Pitch) &&
                  A::AddSink(Ended) && cave_layout::Install() && cave_contents::Install();
    if (!g_installed) UE_LOGW("cave_stream: could not install the cave watches");
}

bool Open(void* context, bool copy) {
    if (!g_installed || !context) return false;
    if (g.phase == Phase::Removing || g.phase == Phase::Failed) Tick();
    if (g.phase != Phase::Empty)
        return g.copy == copy && (g.phase == Phase::Ready || g.phase == Phase::Loading || g.phase == Phase::Showing);
    g.copy = copy;
    g.phase = Phase::Loading;
    g.since = GetTickCount64();
    if (copy || !Drill("loadfail")) g.handle.Set(LI::Load(context, L"sl_caves", {0.f, 0.f, M::kOriginZ}));
    else UE_LOGI("cave_stream: injecting unavailable stream");
    if (!LI::SetVisible(g.handle.Get(), false)) {
        Fail("could not request a hidden level");
        return false;
    }
    UE_LOGI("cave_stream: requested hidden level");
    return true;
}

void Close() {
    if (g.phase == Phase::Empty || g.phase == Phase::Removing) return;
    cave_contents::Reset();
    g.phase = Phase::Removing;
    Notify(Event::Closing);
    g.graph = nullptr;
    g.since = GetTickCount64();
    cave_layout::Reset();
    Restore();
    auto children = std::move(g.children);
    if (Red("release")) children.clear();
    for (auto [a, id] : children) {
        if (!R::IsLiveAt(a, id)) continue;
        if (g.copy) prop_echo_suppress::MarkIncomingDestroy(a);
        if (!E::DestroyActor(a) && R::IsLiveAt(a, id)) {
            g.children.emplace(a, id);
            UE_LOGW("cave_stream: could not destroy %ls", R::ClassNameOf(a).c_str());
        }
    }
    if (void* handle = g.handle.Get(); handle && !LI::Unload(handle)) {
        UE_LOGW("cave_stream: could not request stream removal");
        g.phase = Phase::Failed;
        Notify(Event::Failure);
    }
}

void Tick() {
    if (g.phase == Phase::Empty) return;
    if (g.phase == Phase::Ready) {
        // Actor end-play and streaming removal can invalidate the resident map independently.
        if ((!g.handle.Get() || !Level() || !Master() || !Script()) && !Red("lost"))
            Fail("resident cave lost a required actor");
        return;
    }
    // No delegate binding for OnLevelLoaded, OnLevelShown or OnLevelUnloaded in the wrapper.
    void* handle = g.handle.Get();
    if (g.phase == Phase::Removing || g.phase == Phase::Failed) {
        if (!g.children.empty()) {
            std::erase_if(g.children, [](const auto& row) { return !R::IsLiveAt(row.first, row.second); });
        }
        if (g.children.empty() && LI::Removed(handle)) {
            UE_LOGI("cave_stream: removed");
            g = {};
            Notify(Event::Removed);
        } else if (g.phase == Phase::Removing && GetTickCount64() - g.since > 180000) {
            g.phase = Phase::Failed;
            UE_LOGW("cave_stream: level removal did not complete");
            Notify(Event::Failure);
        }
        return;
    }
    if (!handle || GetTickCount64() - g.since > 180000) return Fail("level unavailable");
    if (g.phase == Phase::Loading) {
        if (void* level = LI::ResidentLevel(handle); level && !Prepare(level))
            Fail("could not prepare level before play");
        return;
    }
    if (!LI::LoadedLevel(handle)) return;
    void* pawn = g.pawn.Get();
    UE_LOGI("cave_stream: visible pawnBlocked=%d scriptBlocked=%d started=%d children=%zu",
            g.pawnBlocked, g.scriptBlocked, g.started, g.children.size());
    // The level transform is applied on add-to-world. Only now is the inert marker in world space.
    if (!g.pawnBlocked || !g.scriptBlocked || !g.started || !pawn || E::GetController(pawn) ||
        !E::TryGetActorLocation(pawn, g.start) || !E::DestroyActor(pawn))
        return Fail("unexpected cave startup");
    g.phase = Phase::Ready;
    cave_contents::Ready();
    Notify(Event::Shown);
}

Phase State() { return g.phase; }
void* Level() { return g.level.Get(); }
void* Master() { return g.master.Get(); }
void* Script() { return g.script.Get(); }
ue_wrap::FVector Start() { return g.start; }

bool IsCopy() { return g.copy; }

void Adopt(void* actor) {
    if (actor && g.level.Raw() && (g.phase == Phase::Showing || g.phase == Phase::Ready))
        g.children[actor] = R::SlotOf(actor);
}

bool Owns(void* actor) {
    if (!actor || !g.level.Raw()) return false;
    if (R::IsLive(actor) && R::OuterOf(actor) == g.level.Raw() && Level()) return true;
    auto it = g.children.find(actor);
    return it != g.children.end() && R::IsLiveAt(actor, it->second);
}

void Observe(Observer observer) { g_observer = observer; }

bool Drill(const char* name) {
    static const auto drill = config::ResolveEnum(config_registry::rows::level_visit_drill);
    return drill == name;
}

bool Red(const char* guard) {
    static const auto red = config::ResolveString(config_registry::rows::cave_drill_red);
    return red == guard;
}

}  // namespace coop::cave_stream
