// coop/world/evil_ending_sync.cpp -- see coop/world/evil_ending_sync.h.

#include "coop/world/evil_ending_sync.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/actors/item_spawn.h"
#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/desk/drive_chain.h"
#include "ue_wrap/desk/saved_signals.h"
#include "ue_wrap/desk/signal_dynamic.h"
#include "ue_wrap/facts/function_row.h"
#include "ue_wrap/world/world_singleton.h"

#include <cstring>
#include <string>
#include <vector>

namespace coop::evil_ending_sync {
namespace {

namespace N  = coop::net;
namespace R  = ue_wrap::reflection;
namespace sg = ue_wrap::script_gate;
namespace DC = ue_wrap::drive_chain;
namespace SS = ue_wrap::saved_signals;
namespace SD = ue_wrap::signal_dynamic;

UE_FACT_FN(kRowTick, "evil_ending_sync", L"theEvil_C", L"ReceiveTick", Declared);
UE_FACT_FN(kRowCheck, "evil_ending_sync", L"theEvil_C", L"checkForEvil", Declared);
constexpr int kTagTick  = 0x45564c31;  // 'EVL1'
constexpr int kTagCheck = 0x45564c32;  // 'EVL2'

N::Session* g_session = nullptr;
bool g_installed = false;
bool g_waiting = false;     // HOST: an ending runs and its players are waited for
uint64_t g_pending = 0;     // HOST: the slots (bit per slot, 0 the host) not yet finished
bool g_playing = false;     // CLIENT: the host's ending was played here and this player not yet revived
ue_wrap::CachedObjRef g_made;  // CLIENT: a copy this peer made to play the ending, when it had none
Counts g_counts;

bool EraseOff() {
    static const bool v = coop::config::ResolveFlag(coop::config_registry::rows::evil_erase_off);
    return v;
}
bool Running() { return g_session && g_session->running() && g_session->connected(); }
bool IsHost() { return Running() && g_session->role() == N::Role::Host; }
bool IsClient() { return Running() && g_session->role() == N::Role::Client; }

void SendEnding(uint8_t op) {
    N::EvilEndingPayload p{};
    p.op = op;
    g_session->SendReliable(N::ReliableKind::EvilEnding, &p, sizeof(p));
}

bool IsEvil(const SD::Row& r) { return r.signal == L"evil" || r.object == L"evil"; }

bool WriteBool(void* obj, const wchar_t* field, bool v) {
    int32_t off = -1;
    uint8_t mask = 0;
    if (!obj || !R::FindBoolProperty(R::ClassOf(obj), field, off, mask) || off < 0) return false;
    uint8_t& b = *(static_cast<uint8_t*>(obj) + off);
    b = v ? static_cast<uint8_t>(b | mask) : static_cast<uint8_t>(b & ~mask);
    return true;
}

// The gamemode's array `field` of object pointers.
std::vector<void*> GamemodeObjects(const wchar_t* field) {
    std::vector<void*> out;
    void* const gm = ue_wrap::world_singleton::Gamemode();
    const int32_t off = gm ? R::FindPropertyOffset(R::ClassOf(gm), field) : -1;
    if (off < 0) return out;
    void* const* data = *reinterpret_cast<void* const* const*>(static_cast<const char*>(gm) + off);
    const int32_t num = *reinterpret_cast<const int32_t*>(static_cast<const char*>(gm) + off + sizeof(void*));
    for (int32_t i = 0; data && i < num && i < 4096; ++i)
        if (data[i] && R::IsLive(data[i])) out.push_back(data[i]);
    return out;
}

// Each "evil" row this peer holds, blanked when `erase`; the count of them.
int Walk(bool erase) {
    int n = 0;
    const SD::Row blank{};
    for (void* d : GamemodeObjects(L"allDrives")) {
        SD::Row r;
        if (!DC::ReadDriveRow(d, r) || !IsEvil(r)) continue;
        ++n;
        if (erase && DC::WriteDriveRow(d, blank)) DC::CallDriveUpd(d);
    }
    for (void* box : GamemodeObjects(L"allDriveBoxes")) {
        const int32_t off = R::FindPropertyOffset(R::ClassOf(box), L"drives");
        if (off < 0) continue;
        uint8_t* data = *reinterpret_cast<uint8_t**>(static_cast<char*>(box) + off);
        const int32_t num = *reinterpret_cast<const int32_t*>(static_cast<const char*>(box) + off + sizeof(void*));
        for (int32_t i = 0; data && i < num && i < 256; ++i) {
            SD::Row r;
            if (!SD::ReadStruct(data + i * SD::kStride, r) || !IsEvil(r)) continue;
            ++n;
            if (erase) SD::WriteStructLive(data + i * SD::kStride, blank);
        }
    }
    for (void* rack : ue_wrap::object_index::InstancesOf(L"prop_driveRack_C")) {
        if (!rack || !R::IsLive(rack) || R::NameStartsWith(R::NameOf(rack), L"Default__")) continue;
        DC::RackRow rows[DC::kRackSlots];
        int num = 0;
        if (!DC::ReadRack(rack, rows, num)) continue;
        bool wrote = false;
        for (int i = 0; i < num && i < DC::kRackSlots; ++i) {
            if (!rows[i].has || !IsEvil(rows[i].row)) continue;
            ++n;
            if (erase) wrote = DC::WriteRackRow(rack, i, DC::RackRow{}) || wrote;
        }
        if (wrote) DC::CallRackGen(rack);
    }
    if (SS::EnsureResolved())
        for (int32_t i = SS::Count() - 1; i >= 0; --i) {
            SD::Row r;
            if (!SS::ReadRow(i, r) || !IsEvil(r)) continue;
            ++n;
            if (erase) SS::DeleteSignal(i);
        }
    return n;
}

bool Destroy(void* actor) {
    ue_wrap::ParamFrame f(actor ? R::FindDispatchFunctionCached(R::ClassOf(actor), L"K2_DestroyActor") : nullptr);
    return f.valid() && ue_wrap::Call(actor, f);
}

void Erase() {
    ++g_counts.erasures;
    if (EraseOff()) {
        UE_LOGW("evil_ending_sync: the erase is switched off (evil_erase_off) -- the evil stays");
        return;
    }
    const int rows = Walk(true);
    g_counts.rowsErased += static_cast<uint32_t>(rows);
    int gone = 0;
    if (IsHost()) {
        for (void* e : ue_wrap::object_index::InstancesOf(L"theEvil_C"))
            if (e && R::IsLive(e) && !R::NameStartsWith(R::NameOf(e), L"Default__") && Destroy(e)) ++gone;
    } else if (void* const mine = g_made.Get()) {
        if (Destroy(mine)) ++gone;
    }
    g_made.Set(nullptr);
    g_counts.evilsGone += static_cast<uint32_t>(gone);
    UE_LOGI("evil_ending_sync: the evil is erased here -- %d row(s) blanked, %d Evil(s) destroyed", rows, gone);
}

// HOST: every player waited for has finished: all erase.
void MaybeFinish() {
    if (!g_waiting || g_pending != 0) return;
    g_waiting = false;
    UE_LOGI("evil_ending_sync: HOST every player has finished the Evil's ending -- the evil is erased everywhere");
    SendEnding(N::kEvilEndErase);
    Erase();
}

// CLIENT: its own copy never judges; the host's ending, told, lets it run its own ending once.
sg::Verdict OnTickPre(const sg::Call&) { return IsClient() && !g_playing ? sg::Verdict::Cancel : sg::Verdict::Run; }

// HOST: checkForEvil said yes, or the Evil is forced: the ending begins.
void OnCheckPost(const sg::Call& c) {
    if (!IsHost() || g_waiting || !c.object) return;
    static R::ParamOffset sEvil(L"evil");
    const int32_t at = c.function ? sEvil.Of(c.function) : -1;
    const uint8_t* out = at >= 0 ? sg::OutParamPtr(c, at) : nullptr;
    int32_t fo = -1;
    uint8_t fm = 0;
    const bool forced = R::FindBoolProperty(R::ClassOf(c.object), L"force", fo, fm) && fo >= 0 &&
                        (*(static_cast<const uint8_t*>(c.object) + fo) & fm) != 0;
    if (!((out && *out != 0) || forced)) return;
    g_waiting = true;
    g_pending = 1ull;
    for (int s = 1; s < N::kMaxPeers; ++s)
        if (g_session->IsSlotWorldReady(s)) g_pending |= 1ull << s;
    ++g_counts.begun;
    SendEnding(N::kEvilEndPlay);
    UE_LOGI("evil_ending_sync: HOST the Evil's ending begins -- every player plays it (waiting on mask 0x%llX)", static_cast<unsigned long long>(g_pending));
}

}  // namespace

void Install(N::Session* session) {
    g_session = session;
    if (g_installed) return;
    const bool tick = sg::WatchName(kRowTick, kTagTick, &OnTickPre, nullptr);
    const bool check = sg::WatchName(kRowCheck, kTagCheck, nullptr, &OnCheckPost);
    g_installed = tick && check;
    UE_LOGI("evil_ending_sync: watching theEvil_C's tick and checkForEvil (%d/%d)", tick ? 1 : 0, check ? 1 : 0);
}

void OnEnding(uint8_t op) {
    if (!IsClient()) return;
    if (op == N::kEvilEndErase) {
        Erase();
        return;
    }
    if (op != N::kEvilEndPlay || g_playing) return;
    void* evil = nullptr;
    for (void* e : ue_wrap::object_index::InstancesOf(L"theEvil_C"))
        if (e && R::IsLive(e) && !R::NameStartsWith(R::NameOf(e), L"Default__")) { evil = e; break; }
    if (!evil) {
        evil = ue_wrap::item_spawn::Spawn(L"theEvil_C", {0.f, 0.f, 0.f});
        g_made.Set(evil);
    }
    const int32_t timeOff = evil ? R::FindPropertyOffset(R::ClassOf(evil), L"time") : -1;
    if (timeOff >= 0) *reinterpret_cast<float*>(static_cast<char*>(evil) + timeOff) = 0.f;
    const bool armed = evil && timeOff >= 0 && WriteBool(evil, L"force", true) && WriteBool(evil, L"active", true);
    g_playing = armed;
    if (armed) ++g_counts.played;
    UE_LOGI("evil_ending_sync: CLIENT the host's Evil ending plays here (%s copy, armed=%d)",
            g_made.Get() ? "a made" : "its own", armed ? 1 : 0);
}

void OnDone(int slot) {
    if (!IsHost() || slot <= 0 || slot >= N::kMaxPeers) return;
    ++g_counts.doneHeard;
    g_pending &= ~(1ull << slot);
    UE_LOGI("evil_ending_sync: HOST slot %d finished the Evil's ending (left 0x%llX)", slot, static_cast<unsigned long long>(g_pending));
    MaybeFinish();
}

void OnRevived() {
    if (IsHost() && g_waiting && (g_pending & 1ull)) {
        ++g_counts.finished;
        g_pending &= ~1ull;
        MaybeFinish();
    } else if (IsClient() && g_playing) {
        g_playing = false;
        ++g_counts.finished;
        N::EvilEndingPayload p{};
        p.op = N::kEvilEndDone;
        g_session->SendReliable(N::ReliableKind::EvilEndDone, &p, sizeof(p));
        UE_LOGI("evil_ending_sync: CLIENT this player finished the Evil's ending -- the host is told");
    }
}

void OnPeerLeftSlot(int slot) {
    if (!IsHost() || !g_waiting || slot <= 0 || slot >= N::kMaxPeers) return;
    g_pending &= ~(1ull << slot);
    MaybeFinish();
}

void OnDisconnect() {
    g_waiting = false;
    g_pending = 0;
    g_playing = false;
    g_made.Set(nullptr);
}

Counts Read() { return g_counts; }
int CountEvilRows() { return Walk(false); }

}  // namespace coop::evil_ending_sync
