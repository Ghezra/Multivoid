// coop/interactables/radar_mods_sync.cpp -- see coop/interactables/radar_mods_sync.h.

#include "coop/interactables/radar_mods_sync.h"

#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"

#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/facts/function_row.h"

#include <atomic>
#include <cmath>
#include <cstring>

namespace coop::radar_mods_sync {
namespace {

namespace N  = coop::net;
namespace R  = ue_wrap::reflection;
namespace E  = ue_wrap::engine;
namespace sg = ue_wrap::script_gate;

UE_FACT_FN(kRowSetSlot, "radar_mods_sync", L"panel_radar_C", L"setUpgSlot", Declared);
UE_FACT_FN(kRowAction, "radar_mods_sync", L"panel_radar_C", L"actionOptionIndex", Declared);
UE_FACT_FN(kRowUpdModules, "radar_mods_sync", L"panel_radar_C", L"updModules", Declared);
constexpr int kTagSetSlot = 0x52444D31, kTagAction = 0x52444D32, kTagUpd = 0x52444D33;   // "RDM" 1..3

constexpr uint8_t kSlots = 4;
constexpr uint8_t kActPull = 4;
constexpr uint8_t kMaxModule = 64;      // EPhysicalModules: the radar takes 22..26
constexpr float kPullReachCm = 400.f;   // the use trace, and a body's half
constexpr float kDropAheadCm = 60.f;    // a pulled module lands this far before the radar

std::atomic<N::Session*> g_session{nullptr};
bool g_watched = false;
void* g_applying = nullptr;   // the radar a host state is written on: its updModules tells nothing
uint32_t g_sent = 0, g_applied = 0, g_pulls = 0, g_refused = 0;

struct ByteArray {
    uint8_t* data;
    int32_t num, max;
};
ByteArray* Slots(void* radar) {
    const int32_t off = radar ? R::FindPropertyOffset(R::ClassOf(radar), L"upgrades") : -1;
    ByteArray* const a = off >= 0 ? reinterpret_cast<ByteArray*>(static_cast<char*>(radar) + off) : nullptr;
    return a && a->data && a->num == kSlots ? a : nullptr;
}

void* Radar() {
    for (void* r : R::FindObjectsByClass(L"panel_radar_C"))
        if (r && R::IsLive(r) && !R::NameStartsWith(R::NameOf(r), L"Default__")) return r;
    return nullptr;
}

N::Session* Linked() {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    return s && s->connected() ? s : nullptr;
}
bool IsHost() {
    N::Session* const s = Linked();
    return s && s->role() == N::Role::Host;
}
bool IsClient() {
    N::Session* const s = Linked();
    return s && s->role() == N::Role::Client;
}

void Run0(void* o, const wchar_t* fn) {
    ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(o), fn));
    if (f.valid()) ue_wrap::Call(o, f);
}

void Sound(void* radar, bool in) {
    ue_wrap::FVector at{};
    if (!E::TryGetActorLocation(radar, at)) return;
    ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(radar), L"soundPlugModule"));
    if (f.valid() && f.SetRaw(L"location", &at, sizeof(at)) && f.Set<bool>(L"in", in)) ue_wrap::Call(radar, f);
}

// HOST: the radar's slots, to every client or to one.
void SendState(void* radar, int onlySlot) {
    N::Session* const s = Linked();
    const ByteArray* const a = Slots(radar);
    if (!s || !a) return;
    N::PhysModsStatePayload p{};
    p.op = kOpRadarState;
    std::memcpy(p.bytes, a->data, kSlots);
    const bool ok = onlySlot > 0 ? s->SendReliableToSlot(onlySlot, N::ReliableKind::PhysModsState, &p, sizeof(p))
                                 : s->SendReliable(N::ReliableKind::PhysModsState, &p, sizeof(p));
    if (ok && ++g_sent <= 5)
        UE_LOGI("radar_mods: HOST the radar's slots %u,%u,%u,%u sent%s", p.bytes[0], p.bytes[1], p.bytes[2], p.bytes[3],
                onlySlot > 0 ? " to a joiner" : "");
}

// ---- the watches ----

// A module dropped on a slot of a client's copy: the host's copy, where it lands too, plugs it.
sg::Verdict PreSetSlot(const sg::Call&) { return IsClient() ? sg::Verdict::Cancel : sg::Verdict::Run; }

// A client's pull: action 4 on a looked-at slot that holds a module, asked with that module.
sg::Verdict PreAction(const sg::Call& c) {
    static R::ParamOffset sAction{L"action"};
    N::Session* const s = Linked();
    if (!IsClient() || !c.object || !c.function || !c.locals || sAction.Of(c.function) < 0) return sg::Verdict::Run;
    if (*reinterpret_cast<const uint8_t*>(c.locals + sAction.Of(c.function)) != kActPull) return sg::Verdict::Run;
    int32_t off = -1;
    uint8_t mask = 0;
    if (!R::FindBoolProperty(R::ClassOf(c.object), L"lookAtSlot", off, mask) || off < 0 ||
        !(static_cast<const uint8_t*>(c.object)[off] & mask))
        return sg::Verdict::Run;   // the lever or the screen: the game's own
    const int32_t mo = R::FindPropertyOffset(R::ClassOf(c.object), L"lookAtModule");
    const uint8_t module = mo >= 0 ? static_cast<const uint8_t*>(c.object)[mo] : 0;
    if (module == 0) return sg::Verdict::Run;   // the game's own "slot is empty" hint
    N::PhysModsStatePayload p{};
    p.op = kOpRadarPull;
    p.byte = module;
    const bool ok = s->SendReliableToSlot(0, N::ReliableKind::PhysModsState, &p, sizeof(p));
    UE_LOGI("radar_mods: CLIENT the pull of module %u from the radar asked of the host (ok=%d)", static_cast<unsigned>(module),
            ok ? 1 : 0);
    return sg::Verdict::Cancel;
}

// HOST: its updModules ran (its own plug or pull, a client's dropped module, a pull it ran for a client): the slots are told.
void PostUpd(const sg::Call& c) {
    if (IsHost() && c.object && c.object != g_applying) SendState(c.object, -1);
}

// ---- the host's pull for a client ----

void* ModuleClass(void* radar, uint8_t module) {
    void* const lib = R::FindClassDefaultObject(L"lib_C");
    ue_wrap::ParamFrame f(lib ? R::FindDispatchFunctionCached(R::ClassOf(lib), L"physModToActor") : nullptr);
    if (!f.valid() || !f.Set<uint8_t>(L"physMod", module) || !f.Set<void*>(L"__WorldContext", radar) || !ue_wrap::Call(lib, f))
        return nullptr;
    return f.Get<void*>(L"actor");
}

void HostPull(uint8_t slot, uint8_t module) {
    void* const radar = Radar();
    ByteArray* const a = Slots(radar);
    coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(slot);
    ue_wrap::FVector at{}, body{};
    const char* why = nullptr;
    int index = -1;
    if (!a || !E::TryGetActorLocation(radar, at)) why = "no radar";
    else if (module == 0 || module > kMaxModule) why = "no module";
    else if (!rp || !rp->valid() || !E::TryGetActorLocation(rp->GetActor(), body)) why = "no body";
    else if ((body.X - at.X) * (body.X - at.X) + (body.Y - at.Y) * (body.Y - at.Y) + (body.Z - at.Z) * (body.Z - at.Z) >
             kPullReachCm * kPullReachCm)
        why = "out of reach";
    else
        for (uint8_t i = 0; i < kSlots && index < 0; ++i)
            if (a->data[i] == module) index = i;
    if (!why && index < 0) why = "the slot was emptied first";
    if (why) {
        ++g_refused;
        UE_LOGW("radar_mods: HOST slot %u's pull of module %u refused: %s (its body %.0f cm from the radar)", static_cast<unsigned>(slot),
                static_cast<unsigned>(module), why, std::sqrt((body.X - at.X) * (body.X - at.X) + (body.Y - at.Y) * (body.Y - at.Y) + (body.Z - at.Z) * (body.Z - at.Z)));
        SendState(radar, slot);   // the asker's copy takes the host's slots again
        return;
    }
    const ue_wrap::FVector fwd = E::GetActorForwardVector(radar);
    void* const cls = ModuleClass(radar, module);
    void* const spawned =
        cls ? E::SpawnActor(cls, ue_wrap::FVector{at.X + fwd.X * kDropAheadCm, at.Y + fwd.Y * kDropAheadCm, at.Z + 40.f}) : nullptr;
    a->data[index] = 0;
    Run0(radar, L"updModules");   // its POST tells the slots
    Sound(radar, false);
    ++g_pulls;
    UE_LOGI("radar_mods: HOST slot %u pulled module %u from the radar's slot %d (dropped=%d)", static_cast<unsigned>(slot),
            static_cast<unsigned>(module), index, spawned ? 1 : 0);
}

// CLIENT: the host's slots written on this copy, and its updModules run.
void Apply(const uint8_t* bytes) {
    void* const radar = Radar();
    ByteArray* const a = Slots(radar);
    if (!a) return;
    for (uint8_t i = 0; i < kSlots; ++i)
        if (bytes[i] > kMaxModule) return;
    if (std::memcmp(a->data, bytes, kSlots) == 0) return;
    bool plugged = false;
    for (uint8_t i = 0; i < kSlots; ++i)
        if (bytes[i] && !a->data[i]) plugged = true;
    std::memcpy(a->data, bytes, kSlots);
    g_applying = radar;
    Run0(radar, L"updModules");
    g_applying = nullptr;
    Sound(radar, plugged);
    if (++g_applied <= 5) UE_LOGI("radar_mods: CLIENT the host's slots %u,%u,%u,%u written", bytes[0], bytes[1], bytes[2], bytes[3]);
}

}  // namespace

void Install(N::Session* session) {
    g_session.store(session, std::memory_order_release);
    if (g_watched) return;
    g_watched = sg::WatchName(kRowSetSlot, kTagSetSlot, &PreSetSlot, nullptr) &&
                sg::WatchName(kRowAction, kTagAction, &PreAction, nullptr) &&
                sg::WatchName(kRowUpdModules, kTagUpd, nullptr, &PostUpd);
    if (!g_watched) UE_LOGE("radar_mods: the radar's watches were refused -- its modules stay each machine's own");
}

void Tick() {
    if (g_watched) sg::ResolvePendingNames();
}

void OnPayload(const N::PhysModsStatePayload& p, uint8_t senderSlot) {
    N::Session* const s = Linked();
    if (!s) return;
    if (p.op == kOpRadarState) {
        if (s->role() == N::Role::Client && senderSlot == 0) Apply(p.bytes);
        return;
    }
    if (p.op == kOpRadarPull && s->role() == N::Role::Host && senderSlot > 0) HostPull(senderSlot, p.byte);
}

void SendTo(int slot) {
    if (IsHost() && slot > 0) SendState(Radar(), slot);
}

void OnDisconnect() {
    if (g_sent || g_applied || g_pulls || g_refused)
        UE_LOGI("radar_mods: session end -- slots sent %u, written %u, pulls %u (refused %u)", g_sent, g_applied, g_pulls, g_refused);
    g_sent = g_applied = g_pulls = g_refused = 0;
    g_applying = nullptr;
    g_session.store(nullptr, std::memory_order_release);
}

}  // namespace coop::radar_mods_sync
