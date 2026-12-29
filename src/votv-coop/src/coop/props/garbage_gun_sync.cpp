// coop/props/garbage_gun_sync.cpp -- see coop/props/garbage_gun_sync.h.

#include "coop/props/garbage_gun_sync.h"

#include "coop/element/intent_authority.h"
#include "coop/net/intent_queue.h"
#include "coop/net/net_clock.h"
#include "coop/net/protocol.h"
#include "coop/net/refusal_tally.h"
#include "coop/player/hand_item.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"
#include "coop/player/roster_ledger.h"
#include "coop/requester_feedback/refusal_line.h"
#include "l10n/l10n.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/object_map.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_attach.h"
#include "ue_wrap/engine/engine_pawn.h"
#include "ue_wrap/engine/engine_physics.h"
#include "ue_wrap/facts/function_row.h"

#include <cmath>
#include <utility>
#include <vector>
#include <windows.h>

namespace coop::garbage_gun_sync {
namespace {

namespace R = ue_wrap::reflection;
namespace E = ue_wrap::engine;
namespace sg = ue_wrap::script_gate;

UE_FACT_FN(kRowGarbageShot, "garbage_gun_sync", L"prop_garbageGun_C", L"playerHandUse_LMB", Declared);
constexpr int kTagGarbageShot = 0x47415231;   // 'GAR1'
constexpr const wchar_t* kClump = L"prop_garbageClump_C";
constexpr float kReach = 600.f;
// HOST: a sender's clumps at the gun's pace (one a 150 ms use), a short run allowed. The shooter's own clump is gone by then,
// so a run the link let go at once waits its turn instead of being lost. The tally is flushed at each shot.
constexpr coop::net::IntentBudget kBudget{4.0f, 7.0f};
coop::roster_ledger::PerSlotState<coop::net::IntentQueue<coop::net::GarbageShotPayload>> g_shots;
constexpr size_t kMaxQueued = 32;
coop::net::RefusalTally g_refusals{"garbage_gun_sync"};

coop::net::Session* g_session = nullptr;
bool g_watched = false;
ue_wrap::ObjectMap<bool> g_before;   // CLIENT: the clumps that stood before the use

bool ClientNow() { return g_session && g_session->connected() && g_session->role() == coop::net::Role::Client; }

// Only a clump of the leaf class: a leaves or concrete clump is no gun's.
std::vector<void*> Clumps() {
    std::vector<void*> out;
    for (void* o : R::FindObjectsByClass(kClump))
        if (o && R::IsLive(o) && R::ClassOf(o) && R::NameEquals(R::NameOf(R::ClassOf(o)), kClump)) out.push_back(o);
    return out;
}

sg::Verdict OnShotPre(const sg::Call& c) {
    if (c.tag == kTagGarbageShot && ClientNow()) {
        g_before.Clear();
        for (void* o : Clumps()) g_before[o] = true;
    }
    return sg::Verdict::Run;
}

// CLIENT: the clump its use made goes to the host, and this copy of it goes.
void OnShotPost(const sg::Call& c) {
    if (c.tag != kTagGarbageShot || !ClientNow()) return;
    for (void* o : Clumps()) {
        if (g_before.Find(o)) continue;
        ue_wrap::FVector at{};
        if (!E::TryGetActorLocation(o, at)) continue;
        const ue_wrap::FVector v = E::GetActorVelocity(o);
        coop::net::GarbageShotPayload p{};
        p.locX = at.X;
        p.locY = at.Y;
        p.locZ = at.Z;
        p.velX = v.X;
        p.velY = v.Y;
        p.velZ = v.Z;
        const bool sent = g_session->SendReliable(coop::net::ReliableKind::GarbageShot, &p, sizeof(p));
        E::DestroyActor(o);
        UE_LOGI("garbage_gun_sync: CLIENT its garbage gun's clump at (%.0f, %.0f, %.0f) -- %s", at.X, at.Y, at.Z,
                sent ? "asked of the host" : "the send failed");
        break;
    }
    g_before.Clear();
}

// HOST: a judged shot's clump, made and thrown.
void MakeClump(int senderSlot, const coop::net::GarbageShotPayload& p) {
    void* const cls = R::FindClass(kClump);
    const ue_wrap::FVector at{p.locX, p.locY, p.locZ};
    void* const a = cls ? E::BeginDeferredSpawn(cls, at, ue_wrap::FRotator{}) : nullptr;
    if (!a) return;
    // The gun's own spawn marks its clump convertible before it finishes.
    int32_t off = -1;
    uint8_t mask = 0;
    if (R::FindBoolProperty(R::ClassOf(a), L"canConvert", off, mask) && off >= 0) *(static_cast<uint8_t*>(a) + off) |= mask;
    if (!E::FinishDeferredSpawn(a, at, ue_wrap::FRotator{})) return;
    void* const root = E::RootComponentOf(a);
    const bool thrown = root && E::SetComponentLinearVelocity(root, p.velX, p.velY, p.velZ);
    UE_LOGI("garbage_gun_sync: HOST made slot %d's clump at (%.0f, %.0f, %.0f) (thrown=%d)", senderSlot, p.locX, p.locY, p.locZ,
            thrown ? 1 : 0);
}

void ServeShots(uint8_t slot) {
    g_shots[slot].Serve(kBudget, coop::net::NowMs, [&](const coop::net::GarbageShotPayload& p) {
        MakeClump(slot, p);
        return coop::net::Served::Done;
    });
}

}  // namespace

void Install(coop::net::Session* session) {
    g_session = session;
    if (session && session->running() && session->role() == coop::net::Role::Host)
        for (uint8_t slot = 1; slot < coop::net::kMaxPeers; ++slot)
            if (!g_shots[slot].empty()) ServeShots(slot);
    if (g_watched) return;
    g_watched = true;
    if (!sg::WatchName(kRowGarbageShot, kTagGarbageShot, &OnShotPre, &OnShotPost))
        UE_LOGE("garbage_gun_sync: the watch on a garbage gun's use was refused -- a client's clump stays its own");
}

void OnGarbageShot(int senderSlot, const coop::net::GarbageShotPayload& p) {
    if (!g_session || g_session->role() != coop::net::Role::Host || senderSlot < 1 ||
        senderSlot >= static_cast<int>(coop::net::kMaxPeers))
        return;
    const float f[] = {p.locX, p.locY, p.locZ, p.velX, p.velY, p.velZ};
    for (float x : f)
        if (!std::isfinite(x) || std::fabs(x) > coop::net::kMaxCoord) return;
    const auto tnow = coop::net::RefusalTally::Clock::now();
    g_refusals.Flush(tnow);
    const uint8_t slot = static_cast<uint8_t>(senderSlot);
    const ue_wrap::FVector place{p.locX, p.locY, p.locZ};
    coop::hand_item::ApplyOwedNow(*g_session, slot);
    const char* why = nullptr;
    const char* line = nullptr;   // told to the asker; a dead one is told nothing
    if (coop::players::Registry::Get().LifeOf(slot) == coop::players::PuppetLife::Dead) why = "the sender is dead";
    else if (!coop::hand_item::HeldClassIsA(slot, L"prop_garbageGun_C") && !coop::hand_item::LastHeldClassIsA(slot, L"prop_garbageGun_C"))
        why = "the sender's hand holds no garbage gun", line = l10n::T("That can't be done right now.");
    else if (!coop::element::IntentTarget::ForClientIntent(*g_session, slot, kReach).AuthorizeSegment(place, place))
        why = "the clump is out of the sender's reach", line = l10n::T("That item is too far away.");
    if (why) {
        g_refusals.Note(slot, why, tnow);
        return coop::refusal_line::Tell(*g_session, slot, line);
    }
    coop::net::GarbageShotPayload shot = p;
    if (!g_shots[slot].Push(std::move(shot), kMaxQueued)) {
        g_refusals.Note(slot, "past the slot's queue", tnow);
        return coop::refusal_line::Tell(*g_session, slot, l10n::T("That can't be done right now."));
    }
    ServeShots(slot);
}

}  // namespace coop::garbage_gun_sync
