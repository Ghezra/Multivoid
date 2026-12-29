// coop/player/level_visit.cpp -- see coop/player/level_visit.h.

#include "coop/player/level_visit.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/player/death_revive.h"
#include "coop/player/death_screen.h"
#include "coop/player/level_visit_cave.h"
#include "coop/player/level_visit_maps.h"
#include "coop/player/hand_item.h"
#include "coop/player/level_visit_sky.h"
#include "coop/player/players_registry.h"
#include "coop/player/run_end_travel.h"
#include "coop/player/shelter_spot.h"
#include "coop/player/puppet_events.h"
#include "coop/player/puppet_hide.h"

#include "ue_wrap/actors/vitals.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/field_io.h"
#include "ue_wrap/core/game_thread.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/core/sdk_profile_names.h"
#include "ue_wrap/core/ufunction_hook.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_attach.h"
#include "ue_wrap/engine/engine_mainplayer.h"
#include "ue_wrap/engine/engine_pawn.h"
#include "ue_wrap/facts/function_row.h"
#include "ue_wrap/world/active_events.h"
#include "ue_wrap/world/level_instance.h"
#include "ue_wrap/world/world_instances.h"
#include "ue_wrap/world/world_singleton.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <string>
#include <unordered_map>
#include <vector>

namespace coop::level_visit {
namespace {

namespace R  = ue_wrap::reflection;
namespace E  = ue_wrap::engine;
namespace OI = ue_wrap::object_index;
namespace LVM = coop::level_visit_maps;
namespace LVC = coop::level_visit_cave;
namespace sg = ue_wrap::script_gate;
namespace LI = ue_wrap::level_instance;

// lib_C is a function library whose class and functions are new objects with each level: name watches.
UE_FACT_FN(kRowLoadLevel, "level_visit", nullptr, L"loadLevel", AnyClass);
UE_FACT_FN(kRowEnd, "level_visit", L"lib_C", L"End", Declared);
UE_FACT_FN(kRowQuitGame, "level_visit", L"KismetSystemLibrary", L"QuitGame", Declared);
constexpr int kTagLoadLevel = 0x4C564C56;  // 'LVLV'
constexpr int kTagEnd = 0x4C56454E;        // 'LVEN'
// The game's own clip check, a Blueprint function on the game mode: a name watch on the class that owns it.
UE_FACT_FN(kRowCanBackrooms, "level_visit", L"mainGamemode_C", L"canBackrooms", Declared);
constexpr int kTagCanBackrooms = 0x4C564342;  // 'LVCB'

// Where a visited map is put: far below the world, where nothing of the world reaches.
constexpr ue_wrap::FVector kOrigin{0.f, 0.f, LVM::kOriginZ};
// A visitor this far from the map's origin, above it, came back by another way (the usual revive).
constexpr float kBackCm = 40000.f;
constexpr ULONGLONG kLoadBoundMs = 180000;

enum class Phase : uint8_t { None, Loading, In };

std::atomic<coop::net::Session*> g_session{nullptr};
bool g_quitHooked = false;
int32_t g_quitCtxOff = -1;  // QuitGame's WorldContextObject in its parameters

// Game thread: the visit.
Phase g_phase = Phase::None;
// A trip the loadLevel watch let through, until the posted task that starts its visit has run: the gap in which no phase
// says a visit is under way yet.
bool g_tripPending = false;
std::wstring g_map, g_lastEnd;
void* g_streaming = nullptr;
void* g_level = nullptr;
void* g_controller = nullptr;  // this machine's player controller, kept at the trip's start for the visit's end
// The world's own actors (its persistent level's) when the visit began: what a map's script spawns lands in that level
// too, far below the world, and is told apart from them at the end and removed with the map.
std::unordered_map<void*, R::SlotId> g_worldActors;   // each with its SlotId: a script's actor at a dead one's address is new
// The visitor's own item in hand during the visit (one of the world's), and the one to give back after the end: the
// game's death drops what the player holds where it dies, which is in the map.
void* g_carried = nullptr;
void* g_carriedClass = nullptr;  // its class: the game's drop replaces the held actor with a new one of it
void* g_return = nullptr;
R::SlotId g_controllerSlot, g_carriedSlot, g_returnSlot, g_streamingSlot, g_levelSlot;  // each taken with its pointer
ULONGLONG g_returnSinceMs = 0;
ue_wrap::FVector g_home{};
ULONGLONG g_loadAtMs = 0;
std::wstring g_slotName;   // the game instance's slot name before the map's script blanked it
std::wstring g_pass;       // and its NewVar_6, which the clip writes for untitled_219
uint8_t g_gameMode = 0;    // and its game mode byte
LVM::Kind g_kind = LVM::Kind::Clip;
uint32_t g_limitSec = 0;   // the visit's own clock (a dimension with no way out), from the player's arrival
ULONGLONG g_inAtMs = 0;
bool g_wakeAtSpot = false;  // the clock or a cave's eating ended it: the player wakes at the gate (the bed in a Bad Sun)
// A death in a dimension: the place its revive puts the player (where the trip set off), until the revive takes it.
bool g_deathHomePending = false;
ue_wrap::FVector g_deathHome{};
std::wstring g_option;     // a dimension's trip: the game instance's NewVar_1 before loadLevel's option took it
R::FName g_subArea{};      // and its subArea before the trip cleared it
bool g_haveGameMode = false;
// Raised by a script callback, run by the next tick: the visit's end, and whether a revive is owed.
std::atomic<bool> g_endAsked{false};
std::atomic<bool> g_endIsDeath{false};
std::wstring g_endBy;  // which calls asked for the end, for its log line
// Until when the game's clip check is answered no after a visit: the view's jump back out of it is not a clip.
std::atomic<ULONGLONG> g_quietUntilMs{0};
constexpr ULONGLONG kQuietMs = 5000;

// A visit is under way from the moment its trip is let through, before and after its phase says so.
bool VisitUnderway() { return g_phase != Phase::None || g_tripPending; }

bool InSession() {
    coop::net::Session* s = g_session.load(std::memory_order_acquire);
    return s && s->running();
}

const LVM::Spec* VisitSpec(const R::FName& level) { return LVM::Find(R::ToString(level)); }

void* Local() { return coop::players::Registry::Get().Local(); }

// This machine's own player: the pawn the game's clip may send on a trip. Every other mainPlayer_C is a peer's copy or a
// map's placed player, and none of them is a trip of this machine's.
bool OwnPlayer(void* obj) { return obj && obj == Local(); }
bool IsPlayerPawn(void* obj) {
    return obj && R::NameEquals(R::NameOf(R::ClassOf(obj)), ue_wrap::profile::name::MainPlayerClass);
}

// `pc` possesses `pawn` (AController::Possess): the pawn it had is let go, and the view follows the new one.
bool Possess(void* pc, void* pawn) {
    void* fn = pc && R::IsLive(pc) ? R::FindDispatchFunctionCached(R::ClassOf(pc), L"Possess") : nullptr;
    ue_wrap::ParamFrame pf(fn);
    return fn && pf.valid() && pawn && pf.Set<void*>(L"InPawn", pawn) && ue_wrap::Call(pc, pf);
}

int32_t GiOffset(const wchar_t* name) {
    void* gi = ue_wrap::world_singleton::GameInstance();
    return gi ? R::FindPropertyOffset(R::ClassOf(gi), name) : -1;
}

void Teleport(void* player, const ue_wrap::FVector& at) {
    void* f = player ? R::FindDispatchFunction(R::ClassOf(player), L"teleportWObackrooms", nullptr) : nullptr;
    ue_wrap::ParamFrame pf(f);
    ue_wrap::FTransform t{};
    t.TX = at.X; t.TY = at.Y; t.TZ = at.Z;
    if (f && pf.valid() && pf.Set<ue_wrap::FTransform>(L"newTransform", t)) ue_wrap::Call(player, pf);
}

// Every actor of the world's own level (the level the local player is in): what the object index lists with that
// outer, over the actor classes only (the walk skips every other class's instances, most of the object array).
void* HeldActor(void* me) {
    static int32_t sOff = -2;
    if (sOff == -2) sOff = me ? R::FindPropertyOffset(R::ClassOf(me), L"holding_actor") : -2;
    void* h = (me && sOff >= 0) ? *reinterpret_cast<void* const*>(static_cast<const char*>(me) + sOff) : nullptr;
    return h && R::IsLive(h) ? h : nullptr;
}

void* Streaming() { return R::IsLiveAt(g_streaming, g_streamingSlot) ? g_streaming : nullptr; }
void* VisitLevel() { return R::IsLiveAt(g_level, g_levelSlot) ? g_level : nullptr; }
bool OfTheWorld(void* a) { auto it = g_worldActors.find(a); return it != g_worldActors.end() && R::IsSlotStill(a, it->second); }
bool InVisitedLevel(void* obj) { return obj && VisitLevel() && R::IsLive(obj) && R::OuterOf(obj) == g_level; }

// Whether `obj` belongs to the visited map, for the whole visit: once the level is known, its own objects; while it
// still loads (its BeginPlay and first ticks run inside the engine's add-to-world, before the tick below sees it), any
// object of a level other than the world's own.
bool FromVisitedMap(void* obj) {
    if (g_phase == Phase::None || !obj || !R::IsLive(obj)) return false;
    if (g_level) return InVisitedLevel(obj);
    void* level = R::OuterOf(obj);
    void* mine = R::OuterOf(Local());
    return level && mine && level != mine && R::NameEquals(R::NameOf(R::ClassOf(level)), L"Level");
}

// The host's world.backrooms, the session's value on every peer, kept as it changes (config::Subscribe): the clip check
// below asks for it on every tick, and a layered resolve reads the environment each time.
std::atomic<bool> g_closed{false};
void OnBackroomsRow() {
    const bool closed = !coop::config::ResolveFlag(coop::config_registry::rows::world_backrooms);
    if (g_closed.exchange(closed) != closed) UE_LOGI("level_visit: the host %hs the backrooms", closed ? "closed" : "opened");
}

// [dev] The drill's counts, and its red arms (each latched once).
std::atomic<uint32_t> g_tripsStarted{0}, g_clipsHeldClosed{0}, g_clipChecksAsked{0};
std::atomic<int> g_lastClipWhy{-1};
bool CloseOff() {
    static const bool off = coop::config::ResolveFlag(coop::config_registry::rows::backrooms_close_off);
    return off;
}
// level_visit_home_off: a dimension's end is a clip's (the player's death there and the usual revive).
bool HomeOff() {
    static const bool off = coop::config::ResolveFlag(coop::config_registry::rows::level_visit_home_off);
    return off;
}

// ---- the watches (game thread, inside the VM's body loop: decisions only, the work is the tick's) ----------------

// The game's own clip check, mainGamemode_C::canBackrooms(out return): mainPlayer_C's tick asks it every tick, and its
// answer gates the whole clip chain (black screen, teleport, save, then lib_C::loadLevel). It is answered no, in the out
// parameter, for this machine's own player while the host has closed the backrooms, a visit runs, or the quiet window
// after one is open (the view's jump into the map and back out would read as a clip); otherwise the game's own logic
// runs. A player that is not this machine's own (a copy, whose tick is off, or the visited map's placed player, which
// ticks and is the view target until it is taken) is always answered no: a trip is this machine's own player's alone.
// When the out parameter cannot be written the body runs and the clip is not held: said once.
bool AnswerNo(const sg::Call& call) {
    static void* sFn = nullptr;
    static int32_t sOff = -1;
    if (call.function != sFn) {
        sFn = call.function;
        sOff = R::FindParamOffset(call.function, L"return");
    }
    uint8_t* out = sOff >= 0 ? sg::OutParamPtr(call, sOff) : nullptr;
    if (!out) {
        static bool s_warned = false;
        if (!s_warned) {
            s_warned = true;
            UE_LOGW("level_visit: canBackrooms's result cannot be written -- the clip is NOT held (said once)");
        }
        return false;
    }
    *out = 0;
    return true;
}

sg::Verdict OnCanBackroomsPre(const sg::Call& call) {
    if (!call.function || !call.callerObject || !InSession() || CloseOff()) return sg::Verdict::Run;
    if (!OwnPlayer(call.callerObject)) {
        static bool s_saidOther = false;
        if (!s_saidOther) {
            s_saidOther = true;
            UE_LOGI("level_visit: the game's clip check is answered no for a player that is not this machine's own "
                    "(said once)");
        }
        return AnswerNo(call) ? sg::Verdict::Cancel : sg::Verdict::Run;
    }
    const bool closed = g_closed.load();
    const bool visiting = VisitUnderway();
    const int why = closed ? 1 : visiting ? 2 : ::GetTickCount64() < g_quietUntilMs.load() ? 3 : 0;
    ++g_clipChecksAsked;
    g_lastClipWhy = why;
    static int s_said = 0;
    if (why != s_said) {
        s_said = why;
        if (why)
            UE_LOGI("level_visit: the game's clip check is answered no -- %hs",
                    why == 1 ? "the host has closed the backrooms" : why == 2 ? "a visit runs" : "a visit just ended");
    }
    if (!why || !AnswerNo(call)) return sg::Verdict::Run;
    if (closed) ++g_clipsHeldClosed;
    return sg::Verdict::Cancel;
}

// A clip chain that reached loadLevel has put up its black screen (mainPlayer_C's tick: Create(blackScreen_C),
// AddToViewport 666, teleportWObackrooms, then loadLevel). With the call refused nothing follows that would take it
// down, so it is detached here, in the mod's next frame (the detach runs engine code, which the VM's body loop
// must not).
void ClearRefusedClipScreen() {
    ue_wrap::game_thread::Post([] {
        const bool cleared = coop::death_screen::ClearBlackScreen();
        UE_LOGI("level_visit: the black screen a refused clip put up is cleared (%d)", cleared ? 1 : 0);
    });
}

sg::Verdict OnLoadLevelPre(const sg::Call& call) {
    if (!call.locals || !call.function || !InSession()) return sg::Verdict::Run;
    void* owner = R::OuterOf(call.function);
    if (!owner || !R::NameEquals(R::NameOf(owner), L"lib_C")) return sg::Verdict::Run;  // the basement flooder's
    static int32_t sLevelOff = -1, sAuthorOff = -1;
    if (sLevelOff < 0) sLevelOff = R::FindParamOffset(call.function, L"level");
    if (sAuthorOff < 0) sAuthorOff = R::FindParamOffset(call.function, L"__WorldContext");
    if (sLevelOff < 0 || sAuthorOff < 0) return sg::Verdict::Run;
    const R::FName level = *reinterpret_cast<const R::FName*>(call.locals + sLevelOff);
    void* author = *reinterpret_cast<void* const*>(call.locals + sAuthorOff);
    // A dimension's own way out (a trip its map asks for, to the world or the menu) is the visit's end: home.
    if (g_phase != Phase::None && g_kind != LVM::Kind::Clip && FromVisitedMap(author)) {
        g_endBy += L", loadLevel(" + R::ToString(level) + L") from " + R::ClassNameOf(author);
        g_endIsDeath.store(true);
        g_endAsked.store(true);
        return sg::Verdict::Cancel;
    }
    const LVM::Spec* spec = VisitSpec(level);
    if (!spec) return sg::Verdict::Run;
    const bool dim = spec->kind != LVM::Kind::Clip;
    // A copy cannot author a trip (a copy is never the view target and its actor tick is off), but the visited map's
    // placed player can: it ticks the clip chain as the player does and holds the view until it is taken. So the author
    // is judged by ownership: a player that is not this machine's own is refused, and only its own player's call goes on.
    // A dimension's trip is authored by the world object that sends this machine's player (the scripts act on
    // getMainPlayer), so only another player's pawn is refused there.
    if (!OwnPlayer(author) && (!dim || IsPlayerPawn(author))) {
        if (!IsPlayerPawn(author)) return sg::Verdict::Run;
        static bool s_saidOther = false;
        if (!s_saidOther) {
            s_saidOther = true;
            UE_LOGW("level_visit: a trip to %ls authored by a player that is not this machine's own is refused (said "
                    "once)", R::ToString(level).c_str());
        }
        return sg::Verdict::Cancel;
    }
    // The game's own clip is not taken seated or riding (mainGamemode_C::canBackrooms); a trip asked so is not one.
    void* on = nullptr;
    void* parent = nullptr;
    if (!dim && ((E::ReadMainPlayerSittingOn(author, on) && on) || (E::GetAttachParentActor(author, parent) && parent))) {
        UE_LOGW("level_visit: a trip to %ls while the player is seated or riding is refused -- the clip never sends "
                "one", R::ToString(level).c_str());
        ClearRefusedClipScreen();
        return sg::Verdict::Cancel;
    }
    const std::wstring map = R::ToString(level);
    // The host's closed switch holds for a chain that passed the clip check before the row reached this machine too.
    if (!dim && g_closed.load() && !CloseOff()) {
        UE_LOGI("level_visit: a trip to %ls is refused -- the host has closed the backrooms", map.c_str());
        ClearRefusedClipScreen();
        return sg::Verdict::Cancel;
    }
    // One visit at a time: a second call of the clip chain (or of a clip after the first is let through) is not a trip.
    if (g_phase != Phase::None || g_tripPending) {
        UE_LOGI("level_visit: a trip to %ls is refused -- a visit is already under way", map.c_str());
        return sg::Verdict::Cancel;
    }
    g_tripPending = true;
    ++g_tripsStarted;
    static int32_t sOptOff = -2, sClearOff = -2;
    if (sOptOff == -2) sOptOff = R::FindParamOffset(call.function, L"option");
    if (sClearOff == -2) sClearOff = R::FindParamOffset(call.function, L"clearSubArea");
    const std::wstring option = sOptOff >= 0 ? ue_wrap::field_io::ReadFStringAt(call.locals, sOptOff) : std::wstring();
    const bool clearSub = sClearOff >= 0 && call.locals[sClearOff] != 0;
    UE_LOGI("level_visit: the %hs trip to %ls is this player's alone -- the map is loaded below the world",
            dim ? "dimension" : "clip", map.c_str());
    ue_wrap::game_thread::Post([map, spec, option, clearSub] {
        struct Settled { ~Settled() { g_tripPending = false; } } settled;
        void* me = Local();
        if (!me) return;
        g_map = map;
        g_kind = spec->kind;
        g_limitSec = spec->limitSec;
        E::TryGetActorLocation(me, g_home);
        void* gi = ue_wrap::world_singleton::GameInstance();
        const int32_t offSlot = GiOffset(L"slotName"), offMode = GiOffset(L"gamemode"), offFlag = GiOffset(L"NewVar_0");
        g_slotName = (gi && offSlot >= 0) ? ue_wrap::field_io::ReadFStringAt(gi, offSlot) : std::wstring();
        g_haveGameMode = gi && offMode >= 0;
        if (g_haveGameMode) g_gameMode = *(static_cast<uint8_t*>(gi) + offMode);
        if (gi && offFlag >= 0) *(static_cast<uint8_t*>(gi) + offFlag) = 1;  // the clip's own flag, which a map checks
        // The string the clip writes when it picks untitled_219 (empty for the others), which that map checks.
        const int32_t offPass = GiOffset(L"NewVar_6");
        if (gi && offPass >= 0) {
            g_pass = ue_wrap::field_io::ReadFStringAt(gi, offPass);
            ue_wrap::field_io::WriteFStringField(gi, offPass, spec->pass ? spec->pass : L"");
        }
        // What lib_C::loadLevel writes before its travel, which a dimension checks: the option, and subArea cleared.
        const int32_t offOpt = GiOffset(L"NewVar_1"), offSub = GiOffset(L"subArea");
        if (gi && offOpt >= 0) {
            g_option = ue_wrap::field_io::ReadFStringAt(gi, offOpt);
            ue_wrap::field_io::WriteFStringField(gi, offOpt, option);
        }
        if (gi && offSub >= 0) {
            g_subArea = *reinterpret_cast<const R::FName*>(static_cast<uint8_t*>(gi) + offSub);
            if (clearSub) *reinterpret_cast<R::FName*>(static_cast<uint8_t*>(gi) + offSub) = R::FName{};
        }
        if (spec->kind == LVM::Kind::Cave) g_subArea = R::FName{}, LVM::ClearSubArea();
        g_controller = E::GetController(me);  // the placed player takes it as its level begins play: kept now
        g_controllerSlot = R::SlotOf(g_controller);
        coop::death_screen::ClearBlackScreen();
        g_worldActors.clear();
        for (void* a : LVM::LevelActors(R::OuterOf(Local()))) g_worldActors[a] = R::SlotOf(a);
        g_carried = HeldActor(me);
        g_carriedSlot = R::SlotOf(g_carried);
        LVM::HoldFallRescue(me);
        g_carriedClass = g_carried ? R::ClassOf(g_carried) : nullptr;
        g_streaming = LI::Load(me, g_map, kOrigin);
        g_streamingSlot = R::SlotOf(g_streaming);
        g_level = nullptr;
        g_loadAtMs = ::GetTickCount64();
        g_endAsked.store(false);
        g_phase = g_streaming ? Phase::Loading : Phase::None;
        if (!g_streaming) g_controller = nullptr;
        UE_LOGI("level_visit: %ls %hs", g_map.c_str(), g_streaming ? "loading" : "did NOT load -- the player stays");
    });
    return sg::Verdict::Cancel;
}

// untitled_untitled's hook check (a 5 s timer into its event graph) ends the map when GetActorOfClass finds a grappling
// hook. In the game the map is the whole world, so a hook there is one the player brought; loaded in place, the world's
// own hooks are found too. Only a hook down in the map counts. Its graph's other ends are the guard (not taken: the
// visit sets NewVar_0) and its sequence's end after a 2400 s delay, so an End from that graph before then is the check.
constexpr ULONGLONG kUntitledSequenceMs = 2400000;
// Set when the hook check's End was let pass as no end: the QuitGame it calls next, in the same frame, is let pass too.
bool g_hookCheckQuit = false;

sg::Verdict OnEndPre(const sg::Call& call) {
    if (g_phase == Phase::None || !call.locals || !call.function) return sg::Verdict::Run;
    static int32_t sCtxOff = -1;
    if (sCtxOff < 0) sCtxOff = R::FindParamOffset(call.function, L"__WorldContext");
    void* ctx = sCtxOff >= 0 ? *reinterpret_cast<void* const*>(call.locals + sCtxOff) : nullptr;
    if (!FromVisitedMap(ctx) && !FromVisitedMap(call.callerObject)) return sg::Verdict::Run;
    if (::GetTickCount64() - g_loadAtMs < kUntitledSequenceMs && call.callerObject &&
        R::NameStartsWith(R::NameOf(R::ClassOf(call.callerObject)), L"untitled_untitled") &&
        !LVM::HookInMap(kVisitFloorZ)) {
        g_hookCheckQuit = true;
        static bool s_said = false;
        if (!s_said) {
            s_said = true;
            UE_LOGI("level_visit: untitled_untitled's hook check found a hook outside the map -- not an end "
                    "(said once)");
        }
        return sg::Verdict::Cancel;
    }
    if (!g_level) {
        static bool s_saidLoading = false;
        if (!s_saidLoading) {
            s_saidLoading = true;
            UE_LOGI("level_visit: the visited map's End during loading is cancelled");
        }
    }
    const std::wstring by = call.callerObject ? R::ClassNameOf(call.callerObject) : std::wstring(L"?");
    const std::wstring in = call.callerFunction ? R::ToString(R::NameOf(call.callerFunction)) : std::wstring(L"?");
    g_endBy += L", End from " + by + L"." + in + L" on " + (ctx ? R::ClassNameOf(ctx) : std::wstring(L"?"));
    g_endIsDeath.store(true);
    g_endAsked.store(true);
    return sg::Verdict::Cancel;
}

QuitListener g_quitListener = nullptr;

// A quit that goes on, its caller offered to the listener first.
sg::Verdict LetQuit(void* sourceObject) {
    if (g_quitListener) g_quitListener(sourceObject);
    return sg::Verdict::Run;
}

sg::Verdict OnQuitGamePre(void* context, void* sourceObject, const uint8_t* parms) {
    void* worldContext = (parms && g_quitCtxOff >= 0) ? *reinterpret_cast<void* const*>(parms + g_quitCtxOff) : nullptr;
    // Outside a visit, a quit is a run-ending of the world itself: coop/player/run_end_travel judges it.
    if (g_phase == Phase::None)
        return coop::player::run_end_travel::RefuseQuit(worldContext ? worldContext : sourceObject, L"QuitGame")
                   ? sg::Verdict::Cancel : LetQuit(sourceObject);
    if (!FromVisitedMap(sourceObject) && !FromVisitedMap(context) && !FromVisitedMap(worldContext))
        return LetQuit(sourceObject);
    if (g_hookCheckQuit) {
        g_hookCheckQuit = false;
        return sg::Verdict::Cancel;
    }
    if (!g_level) {
        static bool s_saidLoading = false;
        if (!s_saidLoading) {
            s_saidLoading = true;
            UE_LOGI("level_visit: the visited map's QuitGame during loading is cancelled");
        }
    }
    g_endBy += L", QuitGame from " + (sourceObject ? R::ClassNameOf(sourceObject) : std::wstring(L"?")) + L" on " +
               (worldContext ? R::ClassNameOf(worldContext) : std::wstring(L"?"));
    g_endIsDeath.store(true);
    g_endAsked.store(true);
    return sg::Verdict::Cancel;
}

// ---- the visit (game thread) ---------------------------------------------------------------------------------------

void Finish(bool revive, const wchar_t* why) {
    if (g_phase == Phase::None) return;
    void* me = Local();
    LVM::EndLevelEvents(g_level);
    if (me) LI::DeactivateUntaggedReverb(me);
    void* gi = ue_wrap::world_singleton::GameInstance();
    const int32_t offSlot = GiOffset(L"slotName"), offMode = GiOffset(L"gamemode"), offFlag = GiOffset(L"NewVar_0");
    if (gi && offSlot >= 0 && ue_wrap::field_io::ReadFStringAt(gi, offSlot) != g_slotName)
        ue_wrap::field_io::WriteFStringField(gi, offSlot, g_slotName);
    if (gi && offMode >= 0 && g_haveGameMode) *(static_cast<uint8_t*>(gi) + offMode) = g_gameMode;
    if (gi && offFlag >= 0) *(static_cast<uint8_t*>(gi) + offFlag) = 0;
    const int32_t offPass = GiOffset(L"NewVar_6");
    if (gi && offPass >= 0) ue_wrap::field_io::WriteFStringField(gi, offPass, g_pass);
    if (g_kind != LVM::Kind::Clip) {
        const int32_t offOpt = GiOffset(L"NewVar_1"), offSub = GiOffset(L"subArea");
        if (gi && offOpt >= 0) ue_wrap::field_io::WriteFStringField(gi, offOpt, g_option);
        if (gi && offSub >= 0) *reinterpret_cast<R::FName*>(static_cast<uint8_t*>(gi) + offSub) = g_subArea;
    }
    if (me && E::GetController(me) == nullptr && R::IsLiveAt(g_controller, g_controllerSlot))
        UE_LOGW("level_visit: the player had no controller at the visit's end -- possessed again (ok=%d)",
                Possess(g_controller, me) ? 1 : 0);
    coop::level_visit_sky::Show();
    LVM::ReleaseFallRescue(me);
    // What the map's script spawned into the world's level goes with the map; the visitor, the copies of other
    // players and what the visitor holds stay. The visitor's own item, dropped down there, comes back: the actor it
    // held, or, when the game's death replaced that one with a new drop, the new one of its class.
    int removed = 0;
    void* held = HeldActor(me);
    const bool carriedGone = g_carried && !R::IsLiveAt(g_carried, g_carriedSlot);
    void* dropped = nullptr;
    for (void* a : LVM::LevelActors(R::OuterOf(Local()))) {
        ue_wrap::FVector at{};
        void* parent = nullptr;
        if (a == me || a == held || OfTheWorld(a) || !E::TryGetActorLocation(a, at) || at.Z >= kVisitFloorZ ||
            coop::players::Registry::Get().IsPuppetBody(a) || coop::hand_item::IsHandAxisActor(a) ||
            (E::GetAttachParentActor(a, parent) && parent && (parent == me || parent == held)))
            continue;
        if (carriedGone && !dropped && R::ClassOf(a) == g_carriedClass) {
            dropped = a;
            continue;
        }
        if (E::DestroyActor(a)) ++removed;
    }
    ue_wrap::FVector carriedAt{};
    if (!carriedGone && g_carried && g_carried != held && E::TryGetActorLocation(g_carried, carriedAt) &&
        carriedAt.Z < kVisitFloorZ)
        dropped = g_carried;
    if (dropped) {
        E::TeleportTo(dropped, {g_home.X, g_home.Y, g_home.Z + 50.f}, ue_wrap::FRotator{});
        g_return = dropped;
        g_returnSlot = R::SlotOf(dropped);
        g_returnSinceMs = ::GetTickCount64();
    }
    UE_LOGI("level_visit: %d actor(s) the map's script spawned removed with it; the visitor's dropped item %hs",
            removed, dropped ? "comes back" : "-- none");
    g_worldActors.clear();
    g_carried = nullptr;
    g_carriedClass = nullptr;
    // A dimension's end is no death: the player goes back where it set off (the game's next launch continues there).
    // A ragdolled player (sl_place drops its arrival in one) is stood up first, on the map's floor: the teleport moves
    // the capsule only, and the ragdoll's recovery would put it back with the body below the world.
    const bool home = revive && g_kind != LVM::Kind::Clip && (g_wakeAtSpot || !HomeOff());
    ue_wrap::FVector to = g_home;
    if (home && g_wakeAtSpot && !HomeOff()) {
        const coop::shelter_spot::Target t = coop::shelter_spot::WakeSpot(me);
        to = {t.x, t.y, t.z};
    }
    g_wakeAtSpot = false;
    bool ragdoll = false, dead = false;
    if (home && me && E::ReadMainPlayerRagdollState(me, ragdoll, dead) && ragdoll)
        UE_LOGI("level_visit: the visitor was ragdolled -- stood up before it goes home (ok=%d)",
                E::SetMainPlayerRagdollMode(me, false, false, false) ? 1 : 0);
    const bool unloaded = LI::Unload(Streaming());
    const bool canRevive = revive && !home && coop::death_revive::ReviveAvailable();
    if (canRevive) coop::death_revive::NoteRunEndCancelled(nullptr, L"the visit's end", false);
    else if (revive && me) Teleport(me, home ? to : g_home);
    UE_LOGI("level_visit: %ls ended (%ls%ls) -- unloaded=%d, %hs", g_map.c_str(), why, g_endBy.c_str(),
            unloaded ? 1 : 0,
            home        ? (to.X != g_home.X ? "the player wakes at its wake spot" : "the player is back where it set off")
            : canRevive ? "the player is revived in the world"
            : revive    ? "the player is put back where it clipped"
                        : "the player is already back");
    g_lastEnd = why;
    g_endBy.clear();
    g_controller = nullptr;
    g_quietUntilMs.store(::GetTickCount64() + kQuietMs);
    g_phase = Phase::None;
    g_streaming = nullptr;
    g_level = nullptr;
    g_endAsked.store(false);
    g_endIsDeath.store(false);
    g_kind = LVM::Kind::Clip;
    g_limitSec = 0;
}

// The map's own placed player (each map is a world of its own and carries one): where its player starts, and then
// gone, so it is not a second player in this one. It possessed this machine's controller as its level began play
// (it is placed to be the map's player), so the controller goes back to this machine's player first.
ue_wrap::FVector TakePlacedPlayer(void* me) {
    ue_wrap::FVector at = kOrigin;
    void* cls = OI::ClassByName(L"mainPlayer_C");
    struct Ctx { void* level; void* found; } c{g_level, nullptr};
    if (cls)
        OI::ForEachInstance(cls, [](void* ctx, void* o, int32_t) {
            auto* k = static_cast<Ctx*>(ctx);
            if (!k->found && R::IsLive(o) && R::OuterOf(o) == k->level) k->found = o;
        }, &c);
    if (c.found) {
        E::TryGetActorLocation(c.found, at);
        void* pc = E::GetController(c.found);
        if (pc && me && E::GetController(me) == nullptr) {
            UE_LOGI("level_visit: the map's placed player had taken the controller -- given back (ok=%d)",
                    Possess(pc, me) ? 1 : 0);
        }
        void* destroy = R::FindDispatchFunctionCached(R::ClassOf(c.found), L"K2_DestroyActor");
        ue_wrap::ParamFrame d(destroy);
        if (destroy && d.valid()) ue_wrap::Call(c.found, d);
    }
    return at;
}

// What each slot's last applied pose says: its player stands below the visit floor, in a visited map. The pose
// listener only records (coop/player/puppet_events.h); Tick hands the record to puppet_hide, which owns the flag.
// Recorded on every pose, so a copy born below, a respawned copy and a lost packet all follow the next pose.
bool g_below[coop::players::kMaxPeers] = {};

void OnPose(uint8_t slot, const coop::net::PoseSnapshot& pose) {
    if (slot < coop::players::kMaxPeers) g_below[slot] = pose.z < kVisitFloorZ;
}

// [dev red] level_visit_hide_off: the record never hides a copy.
bool HideOff() {
    static const bool off = coop::config::ResolveFlag(coop::config_registry::rows::level_visit_hide_off);
    return off;
}

// The visit reason of every copy's hidden flag, from the record. The same answer again changes nothing there.
void ApplyVisitHide() {
    const bool off = HideOff();
    for (int slot = 0; slot < static_cast<int>(coop::players::kMaxPeers); ++slot)
        coop::puppet_hide::Set(static_cast<uint8_t>(slot), coop::puppet_hide::Reason::Visit, g_below[slot] && !off);
}


// The visitor's item that its death dropped in the map, back in its hand once it is revived (or at its feet).
void GiveBack() {
    if (!g_return) return;
    if (!R::IsLiveAt(g_return, g_returnSlot)) {
        g_return = nullptr;
        return;
    }
    void* me = Local();
    float hp = 0.f, dead = 1.f;
    const bool alive = ue_wrap::vitals::Read(ue_wrap::vitals::Field::Health, &hp) && hp > 0.f &&
                       ue_wrap::vitals::Read(ue_wrap::vitals::Field::Dead, &dead) && dead == 0.f;
    const ULONGLONG waited = ::GetTickCount64() - g_returnSinceMs;
    if (!me || waited < 2000 || (!alive && waited < 60000)) return;
    bool collected = false;
    const bool inHand = alive && !HeldActor(me) && E::CallMainPlayerHoldObject(me, g_return, collected);
    ue_wrap::FVector at{};
    if (!inHand && E::TryGetActorLocation(me, at))
        E::TeleportTo(g_return, {at.X, at.Y, at.Z + 50.f}, ue_wrap::FRotator{});
    UE_LOGI("level_visit: the item the visitor dropped in the map is back %hs", inHand ? "in its hand" : "at its feet");
    g_return = nullptr;
}
// QuitGame's pre hook, tried again by the tick until it is in: one attempt a second at most while it fails, said once.
void HookQuitGame() {
    static ULONGLONG s_nextTryMs = 0;
    if (::GetTickCount64() < s_nextTryMs) return;
    s_nextTryMs = ::GetTickCount64() + 1000;
    const ue_wrap::facts::Resolved quit = ue_wrap::facts::Resolve(kRowQuitGame);
    if (quit.Fn()) g_quitCtxOff = R::FindParamOffset(quit.Fn(), L"WorldContextObject");
    if (quit.Fn() && ue_wrap::ufunction_hook::InstallPreHook(quit, &OnQuitGamePre, /*armed=*/true)) {
        g_quitHooked = true;
        UE_LOGI("level_visit: QuitGame from a visited map is refused");
        return;
    }
    static bool s_warned = false;
    if (!s_warned) {
        s_warned = true;
        UE_LOGW("level_visit: QuitGame cannot be hooked yet -- a visited map's QuitGame is not refused until it is "
                "(retried each second, said once)");
    }
}
}  // namespace

void Install(coop::net::Session* session) {
    g_session.store(session, std::memory_order_release);
    static bool s_following = false;
    if (!s_following) {
        s_following = true;
        coop::config::Subscribe(coop::config_registry::rows::world_backrooms, &OnBackroomsRow);
        OnBackroomsRow();
    }
    static bool s_watchTried = false;
    if (!s_watchTried) {
        s_watchTried = true;
        // A refusal is final for this game build: one attempt, the outcome said once.
        const bool load = sg::WatchName(kRowLoadLevel, kTagLoadLevel, &OnLoadLevelPre, nullptr);
        const bool end = sg::WatchName(kRowEnd, kTagEnd, &OnEndPre, nullptr);
        const bool clip = sg::WatchName(kRowCanBackrooms, kTagCanBackrooms, &OnCanBackroomsPre, nullptr);
        if (load && end && clip)
            UE_LOGI("level_visit: the watches on lib_C::loadLevel, lib_C::End and the clip check are registered -- a clip's "
                    "trip is the clipping player's alone");
        else
            UE_LOGE("level_visit: a watch was refused (loadLevel=%d End=%d clip=%d) -- a clip's trip is not the clipping "
                    "player's alone", load ? 1 : 0, end ? 1 : 0, clip ? 1 : 0);
    }
    if (!g_quitHooked) HookQuitGame();
    LVC::Install();
    static bool s_listening = false;
    if (!s_listening) {
        s_listening = true;
        coop::puppet_events::AddPoseListener(&OnPose);
    }
}

void SetQuitListener(QuitListener listener) { g_quitListener = listener; }

void OnPeerLeft(uint8_t slot) {
    if (slot < coop::players::kMaxPeers) g_below[slot] = false;
}

void Tick() {
    if (!InSession()) return;
    if (!g_quitHooked) Install(g_session.load(std::memory_order_acquire));
    ApplyVisitHide();
    if (g_phase == Phase::None) {
        GiveBack();
        return;
    }
    void* me = Local();
    g_hookCheckQuit = false;
    if (void* h = HeldActor(me); h && OfTheWorld(h)) {
        g_carried = h;
        g_carriedSlot = R::SlotOf(h);
        g_carriedClass = R::ClassOf(h);
    }
    // A map that ends before it has loaded ends a visit the player never began: it is still in the world.
    if (g_endAsked.load()) return Finish(g_phase == Phase::In && g_endIsDeath.load(), L"the map's own end");
    if (g_phase == Phase::Loading) {
        // Polled: the streaming level's own loaded event (ULevelStreaming's OnLevelLoaded / OnLevelShown) would announce
        // it, but no production code of ours binds an engine delegate (the one binder in the tree, coop/dev/
        // pause_menu_probe_bind, measures a bound pair and not the engine's own broadcast), so nothing announces the
        // load through our substrate yet. A delegate-binding substrate is its own package; the poll goes with it.
        g_level = LI::LoadedLevel(Streaming());
        g_levelSlot = R::SlotOf(g_level);
        static ULONGLONG s_said = 0;
        if (!g_level && ::GetTickCount64() - s_said > 5000) {
            s_said = ::GetTickCount64();
            UE_LOGI("level_visit: %ls still loading (%llu ms) -- %hs", g_map.c_str(), ::GetTickCount64() - g_loadAtMs,
                    LI::DescribeState(Streaming()).c_str());
        }
        if (!g_level) {
            if (::GetTickCount64() - g_loadAtMs > kLoadBoundMs) Finish(false, L"the map did not load");
            return;
        }
        const ue_wrap::FVector start = TakePlacedPlayer(me);
        // The placed player began play as the controller's player and put up its own black screen, as a player who
        // starts a level does; the visitor did not start one.
        const bool cleared = coop::death_screen::ClearBlackScreen();
        UE_LOGI("level_visit: the black screen the map's player put up is cleared (%d)", cleared ? 1 : 0);
        LVM::RemoveWorldDuplicates(g_level);
        LVM::HoldCycleTick(g_level);
        coop::level_visit_sky::Hide(g_level);
        if (me) Teleport(me, {start.X, start.Y, start.Z + 50.f});
        g_phase = Phase::In;
        g_inAtMs = ::GetTickCount64();
        UE_LOGI("level_visit: %ls loaded below the world; the player is in it at (%.0f,%.0f,%.0f)", g_map.c_str(),
                start.X, start.Y, start.Z);
        return;
    }
    if (const LVC::Sleep sl = LVC::TakeSleep(); sl != LVC::Sleep::None) {
        g_wakeAtSpot = sl == LVC::Sleep::Eaten;
        Finish(true, sl == LVC::Sleep::Eaten ? L"eaten in the cave" : L"kicked out of the cave");
        if (sl == LVC::Sleep::Kicked) LVC::BreatherBehind(me, g_session.load(std::memory_order_acquire));
        return;
    }
    if (g_limitSec && ::GetTickCount64() - g_inAtMs > g_limitSec * 1000ULL) {
        g_endBy += L", the visit's " + std::to_wstring(g_limitSec) + L" s";
        g_wakeAtSpot = true;
        return Finish(true, L"the dimension's time");
    }
    // A death in a dimension is its way out, as in the game (the next launch continues from the trip's save): the visit
    // ends at once and the revive puts the player where it set off.
    bool ragdoll = false, dead = false;
    const bool haveState = me && E::ReadMainPlayerRagdollState(me, ragdoll, dead);
    if (haveState && dead && g_kind != LVM::Kind::Clip && !HomeOff()) {
        g_deathHome = g_home;
        g_deathHomePending = true;
        return Finish(false, L"a death in the dimension");
    }
    // A ragdolled player's capsule is not where its body is (sl_place drops its arrival in a ragdoll, as do the shake
    // and the well), so only a standing player far above the map came back another way.
    ue_wrap::FVector at{};
    if (me && !(haveState && (ragdoll || dead)) && E::TryGetActorLocation(me, at) && at.Z > kVisitFloorZ) {
        const float dx = at.X - kOrigin.X, dy = at.Y - kOrigin.Y, dz = at.Z - kOrigin.Z;
        if (std::sqrt(dx * dx + dy * dy + dz * dz) > kBackCm) {
            UE_LOGI("level_visit: the standing player is at (%.0f,%.0f,%.0f), above the map", at.X, at.Y, at.Z);
            Finish(false, L"the player came back another way");
        }
    }
}

void OnDisconnect(coop::subsystems::DisconnectEdge edge) {
    if (edge == coop::subsystems::DisconnectEdge::LastPeerLeft) return;  // the host alone keeps its visit
    if (g_phase != Phase::None) {
        void* me = Local();
        Finish(false, L"the session ended");
        if (me) Teleport(me, g_home);
    }
    g_deathHomePending = false;
    g_return = nullptr;  // an item the visit gave back to the home spot stays there: it is not handed over in a next session
    for (bool& b : g_below) b = false;
}

bool IsVisitMap(const std::wstring& level) { return LVM::Find(level) != nullptr; }

bool InVisitedMap(void* actor) {
    if (g_phase == Phase::None || !actor) return false;
    void* me = Local();
    void* level = R::OuterOf(actor);
    if (me && level && level != R::OuterOf(me)) return true;
    // What the map's own script spawns is in the persistent level, at the map's place far below the world.
    ue_wrap::FVector at{};
    return E::TryGetActorLocation(actor, at) && at.Z < kVisitFloorZ;
}

bool SlotBelow(int slot) { return slot >= 0 && slot < static_cast<int>(coop::players::kMaxPeers) && g_below[slot]; }

bool Visiting() { return VisitUnderway(); }

bool ReturnSpot(float& x, float& y, float& z) { return g_phase != Phase::None && (x = g_home.X, y = g_home.Y, z = g_home.Z, true); }

bool TakeDeathHome(float& x, float& y, float& z) {
    if (!g_deathHomePending) return false;
    g_deathHomePending = false;
    x = g_deathHome.X;
    y = g_deathHome.Y;
    z = g_deathHome.Z;
    return true;
}

bool QuitHome() {
    if (g_phase != Phase::In || g_kind == LVM::Kind::Clip || HomeOff()) return false;
    g_endBy += L", the pause menu's quit";
    g_endIsDeath.store(true);
    g_endAsked.store(true);
    return true;
}
std::wstring CurrentMap() { return g_phase != Phase::None ? g_map : std::wstring(); }
std::wstring LastEnd() { return g_lastEnd; }
void* CurrentLevel() { return g_phase == Phase::In ? VisitLevel() : nullptr; }
bool ReturnPending() { return g_return != nullptr; }
DrillStats Stats() {
    return {g_tripsStarted.load(), g_clipsHeldClosed.load(), g_clipChecksAsked.load(), g_lastClipWhy.load()};
}

}  // namespace coop::level_visit
