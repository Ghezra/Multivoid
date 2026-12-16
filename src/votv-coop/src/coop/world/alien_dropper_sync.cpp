// coop/world/alien_dropper_sync.cpp -- see coop/world/alien_dropper_sync.h.
//
// 0.9.0n ufoAlienDropper_C ReceiveBeginPlay: addHint "HOLY FUCK LOOK AN OOFO!!", Delay(1) forceDeploy and the mortar and
// customEvent timers, Delay(30) the piramid spawner's runTrigger and addHint "OH SHIT, WATCH OUT! ITS JOHN HALLOWEEN!!
// HES COMING!!", Delay(30) powerControl.solar, the `healer` timer (0.1 s, looping), addHint "I CAN FEEL THE POWER OF
// HALLOWEEN!!!!!!!!!111111111", eff_halloweenPower activated and attached to GetPlayerPawn(0)'s root (KeepRelative x3,
// welded). Every addHint passes the dropper as its world context and type 1.

#include "coop/world/alien_dropper_sync.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/fname_utils.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/engine/engine_attach.h"
#include "ue_wrap/facts/function_row.h"
#include "ue_wrap/world/votv_lib.h"
#include "ue_wrap/world/world_instances.h"

#include <atomic>
#include <cstdint>
#include <cstring>
#include <unordered_map>

namespace coop::alien_dropper_sync {
namespace {

namespace N  = coop::net;
namespace R  = ue_wrap::reflection;
namespace sg = ue_wrap::script_gate;

UE_FACT_FN(kRowAddHint, "alien_dropper_sync", L"lib_C", L"addHint", Declared);
constexpr int kTagAddHint = 0x55414448;   // 'UADH'
constexpr const wchar_t* kDropper = L"ufoAlienDropper_C";

// The dropper's three hints, in the order its graph says them.
constexpr const wchar_t* kHints[] = {
    L"HOLY FUCK LOOK AN OOFO!!",
    L"OH SHIT, WATCH OUT! ITS JOHN HALLOWEEN!! HES COMING!!",
    L"I CAN FEEL THE POWER OF HALLOWEEN!!!!!!!!!111111111",
};
constexpr uint8_t kHintType = 1;
constexpr float kHealSeconds = 0.1f;

std::atomic<N::Session*> g_session{nullptr};
bool g_watched = false;
bool g_liveSaid = false;
std::unordered_map<void*, int> g_said;   // HOST: each dropper's hints so far
R::ParamOffset g_context{L"__WorldContext"};
uint32_t g_taken = 0;
bool g_healArmed = false;

bool Off() {
    static const bool s = coop::config::ResolveFlag(coop::config_registry::rows::dropper_hint_off);
    return s;
}

bool IsDropper(void* obj) {
    static void* s_cls = nullptr;
    if (!s_cls) s_cls = R::FindClass(kDropper);
    return obj && s_cls && R::IsLive(obj) && R::IsDescendantOfAny(R::ClassOf(obj), &s_cls, 1);
}

// HOST: a hint whose world context is a dropper is that dropper's next hint; its index goes to every client.
sg::Verdict OnAddHintPre(const sg::Call& c) {
    const int32_t off = g_context.Of(c.function);
    void* ctx = nullptr;
    if (off >= 0 && c.locals) std::memcpy(&ctx, c.locals + off, sizeof(ctx));
    if (!IsDropper(ctx)) return sg::Verdict::Run;
    N::Session* const s = g_session.load(std::memory_order_acquire);
    if (!s || !s->connected() || s->role() != N::Role::Host) return sg::Verdict::Run;
    const int n = ++g_said[ctx];
    if (n > 3) return sg::Verdict::Run;
    if (n == 3) g_said.erase(ctx);
    N::EventCuePayload p{};
    p.cueId = kCueDropperHint;
    p.x = static_cast<float>(n);
    s->SendReliable(N::ReliableKind::EventCue, &p, sizeof(p));
    UE_LOGI("alien_dropper: the host's dropper hint %d sent", n);
    return sg::Verdict::Run;
}

void* LiveAt(void* base, int32_t off) {
    if (!base || off < 0) return nullptr;
    void* v = nullptr;
    std::memcpy(&v, static_cast<const uint8_t*>(base) + off, sizeof(v));
    return v && R::IsLive(v) ? v : nullptr;
}

// CLIENT: the third hint's power and heal, on this machine's dropper copy and player.
void PowerUp(void* dropper, void* me) {
    static R::InstanceOffset s_eff{L"eff_halloweenPower"};
    void* const eff = LiveAt(dropper, s_eff.Of(dropper));
    void* const root = ue_wrap::engine::RootComponentOf(me);
    bool shown = false;
    if (eff && root) {
        ue_wrap::ParamFrame act(R::FindDispatchFunctionCached(R::ClassOf(eff), L"Activate"));
        ue_wrap::ParamFrame at(R::FindDispatchFunctionCached(R::ClassOf(eff), L"K2_AttachToComponent"));
        shown = act.valid() && act.Set<bool>(L"bReset", false) && ue_wrap::Call(eff, act) && at.valid() &&
                at.Set<void*>(L"Parent", root) && at.Set<uint8_t>(L"LocationRule", 0) &&
                at.Set<uint8_t>(L"RotationRule", 0) && at.Set<uint8_t>(L"ScaleRule", 0) &&
                at.Set<bool>(L"bWeldSimulatedBodies", true) && ue_wrap::Call(eff, at);
    }
    // KismetSystemLibrary::K2_SetTimer(dropper, "healer", 0.1, true): the graph's own timer on this copy, its body
    // reading this machine's save slot.
    static void* s_ksl = nullptr;
    if (!s_ksl) s_ksl = R::FindClassDefaultObject(L"KismetSystemLibrary");
    ue_wrap::ParamFrame t(s_ksl ? R::FindFunction(R::ClassOf(s_ksl), L"K2_SetTimer") : nullptr);
    const R::FName healer = ue_wrap::fname_utils::StringToFName(L"healer");
    g_healArmed = t.valid() && t.Set<void*>(L"Object", dropper) && t.SetRaw(L"FunctionName", &healer, sizeof(healer)) &&
                  t.Set<float>(L"Time", kHealSeconds) && t.Set<bool>(L"bLooping", true) && ue_wrap::Call(s_ksl, t);
    UE_LOGI("alien_dropper: the power shown here %d, its heal armed %d", shown ? 1 : 0, g_healArmed ? 1 : 0);
}

}  // namespace

void Install(N::Session* session) {
    g_session.store(session, std::memory_order_release);
    if (!g_watched && !Off() && !(g_watched = sg::WatchName(kRowAddHint, kTagAddHint, &OnAddHintPre, nullptr)))
        UE_LOGE("alien_dropper: the gate took no watch on the dropper's addHint");
}

void Tick() {
    if (Off()) return;
    if (!g_watched) return;
    if (!g_liveSaid) {
        sg::ResolvePendingNames();
        if (sg::NameWatchLive(kRowAddHint, kTagAddHint)) {
            g_liveSaid = true;
            UE_LOGI("alien_dropper: lib_C's addHint is watched (a dropper's hints cross)");
        }
    }
}

bool OnCue(const N::EventCuePayload& p) {
    if (p.cueId != kCueDropperHint) return false;
    if (Off()) return true;
    const int n = static_cast<int>(p.x);
    void* const me = coop::players::Registry::Get().Local();
    if (n < 1 || n > 3 || !me) return true;
    void* dropper[1] = {};
    const bool have = ue_wrap::world_instances::Find(kDropper, dropper, 1) > 0 && dropper[0] && R::IsLive(dropper[0]);
    ue_wrap::votv_lib::AddHint(kHints[n - 1], kHintType, have ? dropper[0] : me);
    ++g_taken;
    UE_LOGI("alien_dropper: the host's dropper hint %d said here (dropper copy %d)", n, have ? 1 : 0);
    if (n == 3 && have) PowerUp(dropper[0], me);
    return true;
}

void OnDisconnect() {
    g_said.clear();
    g_healArmed = false;
    g_session.store(nullptr, std::memory_order_release);
}

uint32_t HintsTaken() { return g_taken; }
bool HealArmed() { return g_healArmed; }

}  // namespace coop::alien_dropper_sync
