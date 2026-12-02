// coop/world/halloween_sync.cpp -- see coop/world/halloween_sync.h.
//
// 0.9.0n halloweenPumpkin_C: actionOptionIndex, whatever the action, runs the gamemode's halloweenMaster.addPumpkin and
// destroys the pumpkin. halloweenMaster_C.addPumpkin counts `pumpkins`; below 13 a hint, at 13 a zombieHordeController_C.

#include "coop/world/halloween_sync.h"

#include "coop/items/save_record_wire.h"
#include "coop/net/blob_chunks.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"
#include "coop/world/anomaly_ask.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/class_resolve.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_pawn.h"
#include "ue_wrap/facts/function_row.h"
#include "ue_wrap/world/world_singleton.h"

#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <unordered_set>
#include <vector>

namespace coop::halloween_sync {
namespace {

namespace CR = ue_wrap::class_resolve;
namespace E  = ue_wrap::engine;
namespace N  = coop::net;
namespace R  = ue_wrap::reflection;
namespace SG = ue_wrap::script_gate;
namespace W  = coop::save_record_wire;

UE_FACT_FN(kRowTake, "halloween_sync", L"halloweenPumpkin_C", L"actionOptionIndex", Declared);
constexpr int kTagTake = 0x484C5731;   // 'HLW1'

constexpr const wchar_t* kPumpkin = L"halloweenPumpkin_C";
constexpr const wchar_t* kDropper = L"ufoAlienDropper_C";
constexpr uint64_t kPollMs = 1000;
constexpr float kSameCm = 100.f;     // a pumpkin within this of the host's place is that pumpkin
constexpr float kTakeCm = 150.f;     // the asked place to the host's pumpkin
constexpr float kReachCm = 600.f;    // the asker's body to the pumpkin
constexpr uint16_t kMaxPumpkins = 512;

N::Session* g_session = nullptr;
coop::blob_chunks::Assembler g_asm;
uint32_t g_seq = 0;
bool g_watched = false;
bool g_bypass = false;   // our own run of a take on the host

bool IsHost() { return g_session && g_session->running() && g_session->role() == N::Role::Host; }
bool IsClient() { return g_session && g_session->connected() && g_session->role() == N::Role::Client; }

float Dist2(const ue_wrap::FVector& a, const ue_wrap::FVector& b) {
    const float dx = a.X - b.X, dy = a.Y - b.Y, dz = a.Z - b.Z;
    return dx * dx + dy * dy + dz * dz;
}

std::vector<void*>& Instances(const wchar_t* cls, std::vector<void*>& out) {
    out.clear();
    void* const base = ue_wrap::object_index::IsSeeded() ? ue_wrap::object_index::ClassByName(cls) : nullptr;
    if (base)
        ue_wrap::object_index::ForEachInstanceOfKind(
            base, [](void* ctx, void* o, int32_t) { static_cast<std::vector<void*>*>(ctx)->push_back(o); }, &out);
    out.erase(std::remove_if(out.begin(), out.end(),
                             [](void* o) { return !o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__"); }),
              out.end());
    return out;
}

void* Master() {
    void* const gm = ue_wrap::world_singleton::Gamemode();
    const int32_t off = gm ? R::FindPropertyOffset(R::ClassOf(gm), L"halloweenMaster") : -1;
    void* m = nullptr;
    if (off >= 0) std::memcpy(&m, static_cast<const uint8_t*>(gm) + off, sizeof(m));
    return m && R::IsLive(m) ? m : nullptr;
}
int32_t* CountField(void* master) {
    const int32_t off = master ? R::FindPropertyOffset(R::ClassOf(master), L"pumpkins") : -1;
    return off >= 0 ? reinterpret_cast<int32_t*>(static_cast<uint8_t*>(master) + off) : nullptr;
}

// ---- CLIENT: the take ----

R::ParamOffset g_playerOff{L"player"};

SG::Verdict OnPre(const SG::Call& c) {
    if (!IsClient() || !c.object || g_bypass) return SG::Verdict::Run;
    ue_wrap::FVector at{};
    if (!E::TryGetActorLocation(c.object, at)) return SG::Verdict::Run;
    const bool sent = coop::anomaly_ask::Send(N::kAnomalyAskPumpkinTake, at.X, at.Y, at.Z);
    UE_LOGI("halloween_sync: CLIENT its take of the pumpkin at (%.0f, %.0f, %.0f) asked of the host (sent=%d)", at.X, at.Y,
            at.Z, sent ? 1 : 0);
    return SG::Verdict::Cancel;
}

// ---- HOST: the set ----

std::vector<ue_wrap::FVector> g_told;
int32_t g_toldCount = -1;
bool g_ready[N::kMaxPeers] = {};
uint64_t g_nextPoll = 0;

std::vector<uint8_t> SetBlob(const std::vector<ue_wrap::FVector>& at, int32_t count) {
    std::vector<uint8_t> b;
    W::AppU32(b, static_cast<uint32_t>(count < 0 ? 0 : count));
    W::AppU16(b, static_cast<uint16_t>(at.size()));
    for (const ue_wrap::FVector& v : at) {
        W::AppF32(b, v.X);
        W::AppF32(b, v.Y);
        W::AppF32(b, v.Z);
    }
    return b;
}

bool SameSet(const std::vector<ue_wrap::FVector>& a, const std::vector<ue_wrap::FVector>& b) {
    if (a.size() != b.size()) return false;
    for (const ue_wrap::FVector& v : a) {
        bool found = false;
        for (const ue_wrap::FVector& w : b) found = found || Dist2(v, w) < kSameCm * kSameCm * 0.25f;
        if (!found) return false;
    }
    return true;
}

void HostPoll() {
    const uint64_t now = ::GetTickCount64();
    bool joiner[N::kMaxPeers] = {};
    bool any = false;
    for (int slot = 1; slot < static_cast<int>(N::kMaxPeers); ++slot) {
        const bool ready = g_session->connected() && g_session->IsSlotWorldReady(slot);
        if (ready && !g_ready[slot]) any = joiner[slot] = true;
        g_ready[slot] = ready;
    }
    if (!any && now < g_nextPoll) return;
    g_nextPoll = now + kPollMs;
    void* const master = Master();
    if (!master) return;   // not the Halloween mode
    static std::vector<void*> s_pumpkins;
    std::vector<ue_wrap::FVector> at;
    for (void* p : Instances(kPumpkin, s_pumpkins)) {
        ue_wrap::FVector v{};
        if (E::TryGetActorLocation(p, v) && at.size() < kMaxPumpkins) at.push_back(v);
    }
    const int32_t* const cnt = CountField(master);
    const int32_t count = cnt ? *cnt : 0;
    const std::vector<uint8_t> blob = SetBlob(at, count);
    for (int slot = 1; slot < static_cast<int>(N::kMaxPeers); ++slot)
        if (joiner[slot]) coop::blob_chunks::SendBlobToSlot(g_session, slot, N::ReliableKind::HalloweenPumpkins, ++g_seq, blob);
    if (count == g_toldCount && SameSet(at, g_told)) return;
    if (g_session->connected() && coop::blob_chunks::SendBlob(g_session, N::ReliableKind::HalloweenPumpkins, ++g_seq, blob)) {
        UE_LOGI("halloween_sync: HOST %zu pumpkin(s), %d counted -- named to every client", at.size(), count);
        g_told = std::move(at);
        g_toldCount = count;
    }
}

// ---- CLIENT: the set ----

std::vector<ue_wrap::FVector> g_wanted;
int32_t g_wantedCount = 0;
bool g_have = false, g_applied = true;
std::unordered_set<void*> g_deployed;

void ClientApply() {
    // Again every 2 s: a pumpkin this machine's own master mints after the set came is ended too.
    static uint64_t s_again = 0;
    if (g_have && ::GetTickCount64() >= s_again) {
        s_again = ::GetTickCount64() + 2000;
        g_applied = false;
    }
    if (g_have && !g_applied) {
        g_applied = true;
        if (int32_t* const cnt = CountField(Master())) *cnt = g_wantedCount;
        static std::vector<void*> s_pumpkins;
        Instances(kPumpkin, s_pumpkins);
        std::vector<bool> matched(g_wanted.size(), false);
        int ended = 0, made = 0;
        for (void* p : s_pumpkins) {
            ue_wrap::FVector v{};
            if (!E::TryGetActorLocation(p, v)) continue;
            int best = -1;
            for (size_t i = 0; i < g_wanted.size(); ++i)
                if (!matched[i] && Dist2(v, g_wanted[i]) < kSameCm * kSameCm) {
                    best = static_cast<int>(i);
                    break;
                }
            if (best >= 0) matched[best] = true;
            else if (E::DestroyActor(p)) ++ended;
        }
        const CR::Resolved r = CR::ResolveClass(kPumpkin, CR::AnyFamily(), CR::Load::Immediate);
        for (size_t i = 0; i < g_wanted.size(); ++i) {
            if (matched[i] || r.state != CR::ClassState::Found || !r.cls) continue;
            void* const a = E::BeginDeferredSpawn(r.cls, g_wanted[i], ue_wrap::FRotator{});
            if (a && E::FinishDeferredSpawn(a, g_wanted[i], ue_wrap::FRotator{})) ++made;
        }
        if (ended || made)
            UE_LOGI("halloween_sync: CLIENT pumpkins as the host's -- %d ended, %d made, %d counted", ended, made,
                    g_wantedCount);
    }
    // The alien dropper's descent: its timeline, played once on each copy here.
    static uint64_t s_next = 0;
    const uint64_t now = ::GetTickCount64();
    if (now < s_next) return;
    s_next = now + 500;
    static std::vector<void*> s_droppers;
    for (void* d : Instances(kDropper, s_droppers)) {
        if (!g_deployed.insert(d).second) continue;
        void* const f = R::FindDispatchFunctionCached(R::ClassOf(d), L"forceDeploy");
        ue_wrap::ParamFrame pf(f);
        UE_LOGI("halloween_sync: CLIENT the alien dropper's descent played here (ok=%d)",
                f && pf.valid() && ue_wrap::Call(d, pf) ? 1 : 0);
    }
    if (g_deployed.size() > 64) g_deployed.clear();
}

}  // namespace

void Install(N::Session* session) { g_session = session; }

void Tick() {
    if (!g_session || !g_session->running()) return;
    if (!g_watched) {
        g_watched = SG::WatchName(kRowTake, kTagTake, &OnPre, nullptr);
        if (g_watched) UE_LOGI("halloween_sync: the watch on a pumpkin's take is taken");
    }
    static auto s_sweep = std::chrono::steady_clock::now();
    const auto now = std::chrono::steady_clock::now();
    if (now - s_sweep >= std::chrono::seconds(1)) {
        s_sweep = now;
        g_asm.Sweep(now, std::chrono::seconds(20));
    }
    if (IsHost()) HostPoll();
    else if (IsClient()) ClientApply();
}

void OnPumpkinsChunk(const N::BlobChunkPayload& p) {
    if (!IsClient()) return;
    std::vector<uint8_t> b;
    if (!g_asm.OnChunk(p, 0, b)) return;
    size_t o = 0;
    uint32_t count = 0;
    uint16_t n = 0;
    if (!W::RdU32(b, o, count) || !W::RdU16(b, o, n) || n > kMaxPumpkins || count > 1000) return;
    std::vector<ue_wrap::FVector> at(n);
    for (ue_wrap::FVector& v : at)
        if (!W::RdF32(b, o, v.X) || !W::RdF32(b, o, v.Y) || !W::RdF32(b, o, v.Z) || !std::isfinite(v.X) ||
            !std::isfinite(v.Y) || !std::isfinite(v.Z) || std::fabs(v.X) > N::kMaxCoord || std::fabs(v.Y) > N::kMaxCoord ||
            std::fabs(v.Z) > N::kMaxCoord)
            return;
    if (o != b.size()) return;
    g_wanted = std::move(at);
    g_wantedCount = static_cast<int32_t>(count);
    g_have = true;
    g_applied = false;
}

void OnTakeAsk(uint8_t senderSlot, float x, float y, float z) {
    if (!IsHost()) return;
    const ue_wrap::FVector asked{x, y, z};
    coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(senderSlot);
    void* const body = rp && rp->valid() ? rp->GetActor() : nullptr;
    ue_wrap::FVector bodyAt{};
    if (!body || !E::TryGetActorLocation(body, bodyAt) || Dist2(bodyAt, asked) > kReachCm * kReachCm) {
        UE_LOGW("halloween_sync: HOST slot %u's pumpkin take refused: its body is not within reach", senderSlot);
        return;
    }
    static std::vector<void*> s_pumpkins;
    void* best = nullptr;
    float bestD = kTakeCm * kTakeCm;
    for (void* p : Instances(kPumpkin, s_pumpkins)) {
        ue_wrap::FVector v{};
        if (E::TryGetActorLocation(p, v) && Dist2(v, asked) < bestD) {
            bestD = Dist2(v, asked);
            best = p;
        }
    }
    if (!best) {
        UE_LOGW("halloween_sync: HOST slot %u's pumpkin take refused: no pumpkin of the host's there", senderSlot);
        g_nextPoll = 0;   // its copy is stale: the set goes out again
        g_toldCount = -1;
        return;
    }
    void* const f = R::FindDispatchFunctionCached(R::ClassOf(best), L"actionOptionIndex");
    ue_wrap::ParamFrame pf(f);
    bool ran = false;
    if (f && pf.valid()) {
        pf.Set<void*>(L"player", body);
        pf.Set<uint8_t>(L"action", 0);
        g_bypass = true;
        ran = ue_wrap::Call(best, pf);
        g_bypass = false;
    }
    g_nextPoll = 0;
    UE_LOGI("halloween_sync: HOST slot %u took the pumpkin at (%.0f, %.0f, %.0f) (ran=%d)", senderSlot, x, y, z, ran ? 1 : 0);
}

void OnPeerLeftSlot(int slot) {
    if (slot > 0 && slot < static_cast<int>(N::kMaxPeers)) g_ready[slot] = false;
}

void OnDisconnect() {
    g_told.clear();
    g_toldCount = -1;
    g_wanted.clear();
    g_have = false;
    g_applied = true;
    g_deployed.clear();
    for (bool& r : g_ready) r = false;
    g_asm.Clear();
    g_session = nullptr;
}

}  // namespace coop::halloween_sync
