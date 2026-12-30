// coop/props/rdrone_sync.cpp -- see coop/props/rdrone_sync.h.
//
// 0.9.0n. prop_rdrone_C: actionOptionIndex action 8, with `energy` not below 0, flips `active` and runs `upd`.
// ReceiveTick, while active, adds the hover force (staticmesh addForce z 980) and a torque toward `look`, and takes
// dt/... off `energy`, switching `active` off through `upd` below 0; while `charging` (the cord plugged) it adds energy
// up to 100. `move(forward, rot, up)` adds one frame's force (the body's flat forward times `forward`, plus `up`) and
// turns `look` by `rot * dt` in world yaw. `upd` shows the blades, the audio and the glow for `active` and `charging`.
// ui_laptop_C's drone sliders call `move` on each value change. Its light button calls `ALight` with the other value of
// `lightActive`, which only stores it: `Capture` then draws the drone's view with its night camera, and the laptop's
// `updCam` shows the button lit.

#include "coop/props/rdrone_sync.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/element/element.h"
#include "coop/element/registry.h"
#include "coop/element/intent_authority.h"
#include "coop/net/intent_queue.h"
#include "coop/net/net_clock.h"
#include "coop/net/protocol.h"
#include "coop/net/refusal_tally.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"
#include "coop/player/roster_ledger.h"
#include "coop/props/prop_drive_host.h"
#include "coop/props/prop_syncer.h"
#include "coop/requester_feedback/refusal_line.h"
#include "l10n/l10n.h"
#include "ue_wrap/actors/prop.h"
#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/core/types.h"
#include "ue_wrap/devices/laptop_widget.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/facts/function_row.h"
#include "ue_wrap/world/world_instances.h"

#include <windows.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace coop::rdrone_sync {
namespace {

namespace N  = coop::net;
namespace R  = ue_wrap::reflection;
namespace E  = ue_wrap::engine;
namespace sg = ue_wrap::script_gate;
namespace EL = coop::element;

UE_FACT_FN(kRowTick, "rdrone_sync", L"prop_rdrone_C", L"ReceiveTick", Declared);
UE_FACT_FN(kRowAction, "rdrone_sync", L"prop_rdrone_C", L"actionOptionIndex", Declared);
UE_FACT_FN(kRowMove, "rdrone_sync", L"prop_rdrone_C", L"move", Declared);
UE_FACT_FN(kRowUpd, "rdrone_sync", L"prop_rdrone_C", L"upd", Declared);
UE_FACT_FN(kRowLight, "rdrone_sync", L"prop_rdrone_C", L"ALight", Declared);
constexpr int kTagTick = 0x44524E01, kTagAction = 0x44524E02, kTagMove = 0x44524E03, kTagUpd = 0x44524E04,
              kTagLight = 0x44524E05;  // 'DRN'

constexpr const wchar_t* kDroneClass = L"prop_rdrone_C";
constexpr uint8_t kActSwitch = 8;
constexpr uint8_t kOpMove = 1, kOpSwitch = 2, kOpLight = 3;
constexpr float kReachCm = 600.f;      // a switch press: the sender's body to the drone
constexpr uint64_t kSendMs = 50;       // CLIENT: the summed flight sent at most this often
// HOST: a sender's flight asks at about thirty a second (its sends are 20 a second, summed), and its button presses at a
// hand's pace. A drone flies for one pilot at a time: another's flight is refused until the pilot is quiet a second.
constexpr N::IntentBudget kMoveBudget{40.0f, 40.0f}, kPressBudget{4.0f, 4.0f};
constexpr uint64_t kPilotQuietMs = 1000;
constexpr float kMaxAxis = 10000.f;    // HOST: the most of each axis one ask may carry (accelerations, in cm/s/s)
constexpr float kEnergyStep = 5.f;     // HOST: energy is sent when it crosses a 5% step
constexpr size_t kMaxHeld = 16;
constexpr int kCap = 64;

N::Session* g_session = nullptr;
bool g_watched = false;
void* g_applying = nullptr;  // CLIENT: the drone whose `upd` runs for the host's state
coop::roster_ledger::PerSlotState<N::IntentBucket> g_moveBucket;
struct Press { uint32_t eid; uint8_t op; bool light; };
coop::roster_ledger::PerSlotState<N::IntentQueue<Press>> g_presses;   // HOST: a slot's switch and light presses, in turn
constexpr size_t kMaxQueued = 16;
N::RefusalTally g_refusals{"rdrone_sync"};
struct Pilot { int slot = -1; uint64_t lastMs = 0; };
std::unordered_map<uint32_t, Pilot> g_pilot;   // HOST: who flies each drone, by eid
std::vector<N::RdroneStatePayload> g_held;
void* g_drones[kCap];

// CLIENT: the flight summed since the last send.
struct Pending {
    ue_wrap::CachedObjRef ref;
    float forward = 0.f, rot = 0.f, up = 0.f;
};
std::vector<Pending> g_pending;
uint64_t g_lastSendMs = 0;

// HOST: the last state sent per drone, and whether its drive is claimed.
struct Known {
    ue_wrap::CachedObjRef ref;
    bool active = false;
    bool light = false;
    int step = -1;
    bool claimed = false;
};
std::vector<Known> g_known;


bool IsHost() { return g_session && g_session->running() && g_session->role() == N::Role::Host; }
bool IsClient() { return g_session && g_session->running() && g_session->role() == N::Role::Client; }

uint64_t NowMs() { return ::GetTickCount64(); }

bool IsDrone(void* obj) { return obj && R::IsLive(obj) && R::NameEquals(R::NameOf(R::ClassOf(obj)), kDroneClass); }

R::InstanceOffset s_energy(L"energy");
float* EnergyOf(void* obj) {
    const int32_t off = obj ? s_energy.Of(obj) : -1;
    return off >= 0 ? reinterpret_cast<float*>(static_cast<char*>(obj) + off) : nullptr;
}

R::BoolOffset s_active(L"active"), s_light(L"lightActive");
bool ReadBool(void* obj, R::BoolOffset& field, bool& out) {
    int32_t off = -1;
    uint8_t mask = 0;
    if (!obj || !field.Of(obj, off, mask)) return false;
    out = (*(static_cast<uint8_t*>(obj) + off) & mask) != 0;
    return true;
}
void WriteBool(void* obj, R::BoolOffset& field, bool on) {
    int32_t off = -1;
    uint8_t mask = 0;
    if (!obj || !field.Of(obj, off, mask)) return;
    uint8_t& b = *(static_cast<uint8_t*>(obj) + off);
    b = on ? static_cast<uint8_t>(b | mask) : static_cast<uint8_t>(b & ~mask);
}
bool ReadSwitches(void* obj, bool& active, bool& light) {
    return ReadBool(obj, s_active, active) && ReadBool(obj, s_light, light);
}

// Its light changed here: the laptop's light button shows it, if the laptop's view is on this drone. updCam only redraws the
// view's buttons.
void ShowLightOnLaptop(void* drone) {
    void* const laptop = ue_wrap::laptop_widget::Widget();
    static R::InstanceOffset s_drone(L"drone");
    const int32_t off = laptop ? s_drone.Of(laptop) : -1;
    if (off < 0 || *reinterpret_cast<void**>(static_cast<char*>(laptop) + off) != drone) return;
    if (void* const fn = R::FindDispatchFunctionCached(R::ClassOf(laptop), L"updCam")) R::CallFunction(laptop, fn, nullptr);
}

uint32_t EidOf(void* obj) {
    const EL::ElementId eid = EL::Registry::Get().EidForActor(obj);
    return eid == EL::kInvalidId ? 0u : static_cast<uint32_t>(eid);
}

int StepOf(float energy) { return static_cast<int>(std::floor(energy / kEnergyStep)); }

bool SendState(void* drone, int slot) {
    N::RdroneStatePayload p{};
    bool active = false, light = false;
    const float* const energy = EnergyOf(drone);
    p.eid = EidOf(drone);
    if (!g_session || !g_session->connected() || !p.eid || !energy || !ReadSwitches(drone, active, light)) return false;
    p.energy = *energy;
    p.active = active ? 1 : 0;
    p.light = light ? 1 : 0;
    const bool ok = slot >= 0 ? g_session->SendReliableToSlot(static_cast<uint8_t>(slot), N::ReliableKind::RdroneState, &p,
                                                              sizeof(p))
                              : g_session->SendReliable(N::ReliableKind::RdroneState, &p, sizeof(p));
    UE_LOGI("rdrone_sync: HOST drone eid %u is %hs, its light %hs, energy %.1f -- sent to %hs (ok=%d)", p.eid,
            active ? "on" : "off", light ? "on" : "off", p.energy, slot >= 0 ? "one slot" : "every client", ok ? 1 : 0);
    return ok;
}

// HOST: the drone's state as it stands, sent when its switch, its light or its energy step changed; its drive claimed while on.
void Publish(void* drone, bool force) {
    bool active = false, light = false;
    const float* const energy = EnergyOf(drone);
    if (!energy || !ReadSwitches(drone, active, light)) return;
    Known* k = nullptr;
    for (Known& e : g_known)
        if (e.ref.Is(drone)) k = &e;
    if (!k) {
        for (size_t i = 0; i < g_known.size();)
            if (!g_known[i].ref.Alive()) g_known.erase(g_known.begin() + static_cast<std::ptrdiff_t>(i));
            else ++i;
        g_known.emplace_back();
        g_known.back().ref.Set(drone);
        k = &g_known.back();
        force = true;
    }
    const int step = StepOf(*energy);
    if (!force && k->active == active && k->light == light && k->step == step) return;
    k->active = active;
    k->light = light;
    k->step = step;
    SendState(drone, -1);
    if (active && !k->claimed) {
        coop::prop_drive_host::Claim(drone, "drone");
        k->claimed = true;
    } else if (!active && k->claimed) {
        coop::prop_drive_host::Release(drone);
        k->claimed = false;
    }
}

// ---- the gate --------------------------------------------------------------------------------------------------------
// CLIENT: only the host's drone hovers. HOST: after its tick, the energy step.
sg::Verdict OnTickPre(const sg::Call&) { return IsClient() ? sg::Verdict::Cancel : sg::Verdict::Run; }
void OnTickPost(const sg::Call& c) {
    if (IsHost() && c.object && g_session->connected()) Publish(c.object, false);
}

// CLIENT: the switch is the host's to judge.
sg::Verdict OnActionPre(const sg::Call& c) {
    if (!IsClient() || !c.object || !c.function || !c.locals) return sg::Verdict::Run;
    static R::ParamOffset s_action(L"action");
    const int32_t off = s_action.Of(c.function);
    if (off < 0 || c.locals[off] != kActSwitch) return sg::Verdict::Run;
    N::RdroneAskPayload p{};
    p.eid = EidOf(c.object);
    p.op = kOpSwitch;
    if (p.eid) {
        const bool ok = g_session->SendReliable(N::ReliableKind::RdroneAsk, &p, sizeof(p));
        UE_LOGI("rdrone_sync: CLIENT pressed drone eid %u's switch -- asked of the host (ok=%d)", p.eid, ok ? 1 : 0);
    }
    return sg::Verdict::Cancel;
}

// CLIENT: the flight is summed for the host; the yaw turns this copy's `look` too, so the pilot's camera answers now.
sg::Verdict OnMovePre(const sg::Call& c) {
    if (!IsClient() || !c.object || !c.function || !c.locals) return sg::Verdict::Run;
    static R::ParamOffset s_fwd(L"forward"), s_rot(L"rot"), s_up(L"up");
    const int32_t fo = s_fwd.Of(c.function), ro = s_rot.Of(c.function), uo = s_up.Of(c.function);
    if (fo < 0 || ro < 0 || uo < 0) return sg::Verdict::Cancel;
    float& fwd = *reinterpret_cast<float*>(c.locals + fo);
    float& up = *reinterpret_cast<float*>(c.locals + uo);
    const float rot = *reinterpret_cast<const float*>(c.locals + ro);
    Pending* pd = nullptr;
    for (Pending& e : g_pending)
        if (e.ref.Is(c.object)) pd = &e;
    if (!pd && g_pending.size() < 8) {
        g_pending.emplace_back();
        g_pending.back().ref.Set(c.object);
        pd = &g_pending.back();
    }
    if (pd && std::isfinite(fwd) && std::isfinite(rot) && std::isfinite(up)) {
        pd->forward += fwd;
        pd->rot += rot;
        pd->up += up;
    }
    fwd = 0.f;  // this copy adds no force: the host's drone flies
    up = 0.f;
    return sg::Verdict::Run;
}

// HOST: its switch or its energy changed. CLIENT: the body run for the host's state asks nothing.
void OnUpdPost(const sg::Call& c) {
    if (IsHost() && c.object && g_session->connected()) Publish(c.object, false);
}

// The laptop's light button. HOST: every client hears. CLIENT: this copy's light changed at the press, so the pilot's view
// answers now, and the host is asked for the same; a refusal's state puts it back.
void OnLightPost(const sg::Call& c) {
    if (!c.object || !g_session || !g_session->connected()) return;
    if (IsHost()) return Publish(c.object, false);
    static const bool sOff = coop::config::ResolveFlag(coop::config_registry::rows::rdrone_light_red);   // [dev] the red
    bool light = false;
    if (sOff || !IsClient() || !ReadBool(c.object, s_light, light)) return;
    N::RdroneAskPayload p{};
    p.eid = EidOf(c.object);
    p.op = kOpLight;
    p.light = light ? 1 : 0;
    if (!p.eid) return;
    const bool ok = g_session->SendReliable(N::ReliableKind::RdroneAsk, &p, sizeof(p));
    UE_LOGI("rdrone_sync: CLIENT turned drone eid %u's light %hs -- asked of the host (ok=%d)", p.eid, light ? "on" : "off",
            ok ? 1 : 0);
}

// CLIENT: the host's state on this copy, shown through the drone's own `upd` and the laptop's light button.
bool TakeState(const N::RdroneStatePayload& p) {
    void* const drone = EL::LiveActorOfType(static_cast<EL::ElementId>(p.eid), EL::ElementType::Prop);
    float* const energy = EnergyOf(drone);
    bool active = false, light = false;
    if (!IsDrone(drone) || !energy || !ReadSwitches(drone, active, light)) return false;
    *energy = p.energy;
    if (light != (p.light != 0)) {
        WriteBool(drone, s_light, p.light != 0);
        ShowLightOnLaptop(drone);
        UE_LOGI("rdrone_sync: CLIENT drone eid %u's light is %hs, as the host's", p.eid, p.light ? "on" : "off");
    }
    if (active != (p.active != 0)) {
        WriteBool(drone, s_active, p.active != 0);
        void* const upd = R::FindDispatchFunctionCached(R::ClassOf(drone), L"upd");
        g_applying = drone;
        const bool ran = upd && R::CallFunction(drone, upd, nullptr);
        g_applying = nullptr;
        UE_LOGI("rdrone_sync: CLIENT drone eid %u is %hs, as the host's (upd ran=%d)", p.eid, p.active ? "on" : "off",
                ran ? 1 : 0);
    }
    return true;
}

void SendPending() {
    const uint64_t now = NowMs();
    if (g_pending.empty() || now - g_lastSendMs < kSendMs) return;
    g_lastSendMs = now;
    for (Pending& pd : g_pending) {
        void* const drone = pd.ref.Get();
        if (!drone || (pd.forward == 0.f && pd.rot == 0.f && pd.up == 0.f)) continue;
        N::RdroneAskPayload p{};
        p.eid = EidOf(drone);
        p.op = kOpMove;
        p.forward = pd.forward;
        p.rot = pd.rot;
        p.up = pd.up;
        pd.forward = pd.rot = pd.up = 0.f;
        if (p.eid) g_session->SendReliable(N::ReliableKind::RdroneAsk, &p, sizeof(p));
    }
    for (size_t i = 0; i < g_pending.size();)
        if (!g_pending[i].ref.Alive()) g_pending.erase(g_pending.begin() + static_cast<std::ptrdiff_t>(i));
        else ++i;
}

float Clamp(float v) { return std::isfinite(v) ? (v > kMaxAxis ? kMaxAxis : v < -kMaxAxis ? -kMaxAxis : v) : 0.f; }

}  // namespace

void Install(N::Session* session) {
    g_session = session;
    if (g_watched) return;
    g_watched = true;
    const bool t = sg::WatchName(kRowTick, kTagTick, &OnTickPre, &OnTickPost);
    const bool a = sg::WatchName(kRowAction, kTagAction, &OnActionPre, nullptr);
    const bool m = sg::WatchName(kRowMove, kTagMove, &OnMovePre, nullptr);
    const bool u = sg::WatchName(kRowUpd, kTagUpd, nullptr, &OnUpdPost);
    const bool l = sg::WatchName(kRowLight, kTagLight, nullptr, &OnLightPost);
    if (!t || !a || !m || !u || !l)
        UE_LOGE("rdrone_sync: a watch was refused (tick=%d action=%d move=%d upd=%d light=%d)", t, a, m, u, l);
}

// HOST: one press of a drone's switch or its light, by a slot the ask was judged for. `upd` and `ALight` are watched, so the
// state goes to every client.
static void RunPress(int senderSlot, const Press& press) {
    const uint32_t eid = press.eid;
    void* const drone = EL::LiveActorOfType(static_cast<EL::ElementId>(eid), EL::ElementType::Prop);
    if (!IsDrone(drone)) return;
    if (press.op == kOpLight) {
        ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(drone), L"ALight"));
        if (!f.valid()) return;
        f.Set<bool>(L"lightActive", press.light);
        const bool ran = ue_wrap::Call(drone, f);
        ShowLightOnLaptop(drone);
        UE_LOGI("rdrone_sync: HOST slot %d turned drone eid %u's light %hs (ran=%d)", senderSlot, eid,
                press.light ? "on" : "off", ran ? 1 : 0);
        return;
    }
    ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(drone), L"actionOptionIndex"));
    if (!f.valid()) return;
    f.Set<void*>(L"player", nullptr);
    f.Set<uint8_t>(L"action", kActSwitch);
    const bool ran = ue_wrap::Call(drone, f);
    UE_LOGI("rdrone_sync: HOST slot %d pressed drone eid %u's switch (ran=%d)", senderSlot, eid, ran ? 1 : 0);
}

void Tick() {
    g_refusals.Flush(N::RefusalTally::Clock::now());
    if (IsHost())
        for (int slot = 1; slot < static_cast<int>(N::kMaxPeers); ++slot)
            g_presses[slot].Serve(kPressBudget, N::NowMs, [&](const Press& press) {
                RunPress(slot, press);
                return N::Served::Done;
            });
    if (IsClient()) SendPending();
}

void SendJoinSnapshotForSlot(int slot) {
    if (!IsHost() || slot <= 0) return;
    const int n = ue_wrap::world_instances::Find(kDroneClass, g_drones, kCap);
    int sent = 0;
    for (int i = 0; i < n; ++i)
        if (IsDrone(g_drones[i]) && SendState(g_drones[i], slot)) ++sent;
    if (sent) UE_LOGI("rdrone_sync: HOST sent %d drones to joining slot %d", sent, slot);
}

// HOST: a judged press waits its turn; one past the queue is told and shown the drone as it stands.
static void QueuePress(void* drone, uint8_t slot, const N::RdroneAskPayload& p, N::RefusalTally::Clock::time_point tnow) {
    if (g_presses[slot].Push(Press{p.eid, p.op, p.light != 0}, kMaxQueued)) return;
    g_refusals.Note(slot, "past the slot's queue", tnow);
    coop::refusal_line::Tell(*g_session, slot, l10n::T("That can't be done right now."));
    SendState(drone, slot);
}

void OnAsk(int senderSlot, const N::RdroneAskPayload& p) {
    if (!IsHost() || senderSlot <= 0 || senderSlot >= static_cast<int>(N::kMaxPeers)) return;
    const uint8_t slot = static_cast<uint8_t>(senderSlot);
    const auto tnow = N::RefusalTally::Clock::now();
    void* const drone = EL::LiveActorOfType(static_cast<EL::ElementId>(p.eid), EL::ElementType::Prop);
    if (!IsDrone(drone)) return g_refusals.Note(slot, "no such drone", tnow);
    if (coop::players::Registry::Get().LifeOf(slot) == coop::players::PuppetLife::Dead) return g_refusals.Note(slot, "the sender is dead", tnow);
    const uint64_t now = N::NowMs();
    if (p.op != kOpSwitch) {   // the laptop's, from anywhere: the flight and the light are the one pilot's
        Pilot& pilot = g_pilot[p.eid];
        if (pilot.slot >= 0 && pilot.slot != senderSlot && now < pilot.lastMs + kPilotQuietMs) {
            coop::refusal_line::Tell(*g_session, slot, l10n::T("Another player is using that item."));
            if (p.op == kOpLight) SendState(drone, senderSlot);
            return g_refusals.Note(slot, "another player flies it", tnow);
        }
        if (p.op == kOpLight) return QueuePress(drone, slot, p, tnow);
        if (!g_moveBucket[slot].Take(kMoveBudget, now)) return;   // a flood of flight is dropped, not answered
        pilot.slot = senderSlot;
        pilot.lastMs = now;
        ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(drone), L"move"));
        if (!f.valid()) return;
        f.Set<float>(L"forward", Clamp(p.forward));
        f.Set<float>(L"rot", Clamp(p.rot));
        f.Set<float>(L"up", Clamp(p.up));
        ue_wrap::Call(drone, f);
        return;
    }
    if (!EL::IntentTarget::ForClientIntent(*g_session, slot, kReachCm).Authorize(drone)) {
        g_refusals.Note(slot, "its body is not within reach", tnow);
        coop::refusal_line::Tell(*g_session, slot, l10n::T("That item is too far away."));
        SendState(drone, senderSlot);
        return;
    }
    QueuePress(drone, slot, p, tnow);
}

void OnState(const N::RdroneStatePayload& p) {
    if (!IsClient() || TakeState(p)) return;
    for (N::RdroneStatePayload& h : g_held)
        if (h.eid == p.eid) {
            h = p;
            return;
        }
    if (g_held.size() < kMaxHeld) g_held.push_back(p);
}

void OnBound(uint32_t eid, void* actor) {
    if (!IsClient() || !actor || g_held.empty()) return;
    for (size_t i = 0; i < g_held.size(); ++i) {
        if (g_held[i].eid != eid) continue;
        const N::RdroneStatePayload h = g_held[i];
        g_held.erase(g_held.begin() + static_cast<std::ptrdiff_t>(i));
        TakeState(h);
        return;
    }
}

void OnClientWorldReady() {
    g_held.clear();
    g_pending.clear();
    g_applying = nullptr;
}

void OnDisconnect() {
    OnClientWorldReady();
    g_known.clear();
    for (int i = 0; i < g_moveBucket.size(); ++i) g_moveBucket[i].Reset();
    for (int i = 0; i < g_presses.size(); ++i) g_presses[i] = {};
    g_refusals.Clear();
    g_pilot.clear();
}

}  // namespace coop::rdrone_sync
