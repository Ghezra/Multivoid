// coop/world/halloween_sync.cpp -- see coop/world/halloween_sync.h.
//
// 0.9.0n halloweenPumpkin_C: actionOptionIndex, whatever the action, runs the gamemode's halloweenMaster.addPumpkin and
// destroys the pumpkin. halloweenMaster_C.addPumpkin counts `pumpkins`; below 13 a hint, at 13 a zombieHordeController_C.

#include "coop/world/halloween_sync.h"

#include "coop/items/save_record_wire.h"
#include "coop/element/death_seam.h"
#include "coop/net/blob_chunks.h"
#include "coop/element/intent_authority.h"
#include "coop/net/intent_bucket.h"
#include "coop/net/net_clock.h"
#include "coop/net/protocol.h"
#include "coop/net/refusal_tally.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"
#include "coop/player/roster_ledger.h"
#include "coop/world/ambient_births.h"
#include "coop/world/anomaly_ask.h"
#include "coop/requester_feedback/refusal_line.h"
#include "l10n/l10n.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/class_resolve.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/object_map.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_pawn.h"
#include "ue_wrap/facts/function_row.h"
#include "ue_wrap/world/world_singleton.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <vector>

namespace coop::halloween_sync {
namespace {

namespace AB = coop::ambient_births;
namespace CR = ue_wrap::class_resolve;
namespace E  = ue_wrap::engine;
namespace N  = coop::net;
// HOST: a sender's pumpkin takes at a hand's pace.
constexpr N::IntentBudget kBudget{3.0f, 2.0f};
coop::roster_ledger::PerSlotState<N::IntentBucket> g_bucket;
N::RefusalTally g_refusals{"halloween_sync"};
namespace R  = ue_wrap::reflection;
namespace SG = ue_wrap::script_gate;
namespace W  = coop::save_record_wire;

UE_FACT_FN(kRowTake, "halloween_sync", L"halloweenPumpkin_C", L"actionOptionIndex", Declared);
constexpr int kTagTake = 0x484C5731;   // 'HLW1'

constexpr const wchar_t* kPumpkin = L"halloweenPumpkin_C";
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
// A pumpkin was born or ended, or a take ran: the set is read and, when it changed, named at the next tick (the births
// and ends of one frame go as one set).
bool g_dirty = false;
bool g_endHeard = false;   // the death seam's subscription to the pumpkin's end is taken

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

// The host's pumpkins and its master's count; false outside the Halloween mode.
bool ReadSet(std::vector<ue_wrap::FVector>& at, int32_t& count) {
    void* const master = Master();
    if (!master) return false;
    static std::vector<void*> s_pumpkins;
    at.clear();
    for (void* p : Instances(kPumpkin, s_pumpkins)) {
        ue_wrap::FVector v{};
        if (E::TryGetActorLocation(p, v) && at.size() < kMaxPumpkins) at.push_back(v);
    }
    const int32_t* const cnt = CountField(master);
    count = cnt ? *cnt : 0;
    return true;
}

void OnPumpkinEnd(const coop::element::death_seam::ActorEnd&) { g_dirty = true; }

void HostSend() {
    if (!g_dirty) return;
    g_dirty = false;
    std::vector<ue_wrap::FVector> at;
    int32_t count = 0;
    if (!ReadSet(at, count)) return;   // not the Halloween mode
    const std::vector<uint8_t> blob = SetBlob(at, count);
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
ue_wrap::ObjectMap<bool> g_deployed;   // the dropper copies whose descent played here

// A pumpkin born here after the set came (this machine's own master mints its own) is ended at its birth: the birth
// sets g_applied false (TakeBirths).
void ClientApply() {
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
}

// CLIENT: the alien dropper's descent, its timeline, played once on each copy at its birth.
void Deploy(void* d) {
    if (!d || !R::IsLive(d) || !g_deployed.Emplace(d, true).second) return;
    void* const f = R::FindDispatchFunctionCached(R::ClassOf(d), L"forceDeploy");
    ue_wrap::ParamFrame pf(f);
    UE_LOGI("halloween_sync: CLIENT the alien dropper's descent played here (ok=%d)",
            f && pf.valid() && ue_wrap::Call(d, pf) ? 1 : 0);
}

// The engine's births of pumpkins and droppers (coop/world/ambient_births), every tick on both roles so none waits.
void TakeBirths() {
    static std::vector<AB::Event> s_events;
    s_events.clear();
    AB::Drain(AB::Bit(AB::Class::Pumpkin) | AB::Bit(AB::Class::AlienDropper), s_events);
    for (const AB::Event& e : s_events) {
        if (e.kind != AB::Kind::Birth) continue;
        if (e.cls == AB::Class::Pumpkin) {
            if (IsHost()) g_dirty = true;
            else if (g_have) g_applied = false;
        } else if (IsClient()) {
            Deploy(e.obj);
        }
    }
}

}  // namespace

void Install(N::Session* session) {
    g_session = session;
    if (!g_watched && (g_watched = SG::WatchName(kRowTake, kTagTake, &OnPre, nullptr)))
        UE_LOGI("halloween_sync: the watch on a pumpkin's take is taken");
    else if (!g_watched) UE_LOGE("halloween_sync: the gate took no watch on a pumpkin's take");
}

void Tick() {
    g_refusals.Flush(N::RefusalTally::Clock::now());
    if (!g_session || !g_session->running()) return;
    static auto s_sweep = std::chrono::steady_clock::now();
    const auto now = std::chrono::steady_clock::now();
    if (now - s_sweep >= std::chrono::seconds(1)) {
        s_sweep = now;
        g_asm.Sweep(now, std::chrono::seconds(20));
    }
    if (!g_endHeard && IsHost()) g_endHeard = coop::element::death_seam::Install() &&
                     coop::element::death_seam::SubscribeClass(kPumpkin, &OnPumpkinEnd);
    TakeBirths();
    if (IsHost()) HostSend();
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

// HOST: a client's refused take of a pumpkin, tallied and told to it.
void RefuseTake(uint8_t slot, const char* why, const char* line) {
    g_refusals.Note(slot, why, N::RefusalTally::Clock::now());
    coop::refusal_line::Tell(*g_session, slot, line);
}

void OnTakeAsk(uint8_t senderSlot, float x, float y, float z) {
    if (!IsHost()) return;
    const ue_wrap::FVector asked{x, y, z};
    coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(senderSlot);
    void* const body = rp && rp->valid() ? rp->GetActor() : nullptr;
    ue_wrap::FVector bodyAt{};
    const auto tnow = N::RefusalTally::Clock::now();
    if (senderSlot < 1 || senderSlot >= N::kMaxPeers) return;
    if (!body || !E::TryGetActorLocation(body, bodyAt) || coop::players::Registry::Get().LifeOf(senderSlot) == coop::players::PuppetLife::Dead)
        return g_refusals.Note(senderSlot, "the sender has no living body", tnow);
    if (!coop::element::IntentTarget::ForClientIntent(*g_session, senderSlot, kReachCm).AuthorizeSegment(asked, asked))
        return RefuseTake(senderSlot, "its body is not within reach", l10n::T("That item is too far away."));
    if (!g_bucket[senderSlot].Take(kBudget, N::NowMs()))
        return RefuseTake(senderSlot, "past the slot's budget", l10n::T("That can't be done right now."));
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
        RefuseTake(senderSlot, "no pumpkin of the host's there", l10n::T("That can't be done right now."));
        g_dirty = true;   // its copy is stale: the set goes out again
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
    g_dirty = true;
    UE_LOGI("halloween_sync: HOST slot %u took the pumpkin at (%.0f, %.0f, %.0f) (ran=%d)", senderSlot, x, y, z, ran ? 1 : 0);
}

void OnPeerWorldReady(int slot) {
    if (!IsHost() || slot < 1 || slot >= static_cast<int>(N::kMaxPeers)) return;
    std::vector<ue_wrap::FVector> at;
    int32_t count = 0;
    if (!ReadSet(at, count)) return;
    coop::blob_chunks::SendBlobToSlot(g_session, slot, N::ReliableKind::HalloweenPumpkins, ++g_seq, SetBlob(at, count));
    UE_LOGI("halloween_sync: HOST slot %d's world is ready -- %zu pumpkin(s), %d counted, sent to it", slot, at.size(), count);
}

void OnDisconnect() {
    for (int i = 0; i < g_bucket.size(); ++i) g_bucket[i].Reset();
    g_refusals.Clear();
    g_told.clear();
    g_toldCount = -1;
    g_dirty = false;
    g_wanted.clear();
    g_have = false;
    g_applied = true;
    g_deployed.Clear();
    g_asm.Clear();
    g_session = nullptr;
}

}  // namespace coop::halloween_sync
