// coop/dev/spent_prop_drill.cpp -- see coop/dev/spent_prop_drill.h.

#include "coop/dev/spent_prop_drill.h"

#include "coffee_drill_detail.h"  // co-located private header: SpawnProp

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/dev/drill_marker.h"
#include "coop/element/registry.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/roster.h"
#include "coop/props/prop_drop_intent.h"
#include "coop/props/remote_prop.h"
#include "coop/session/join_progress.h"
#include "coop/session/net_pump.h"
#include "coop/session/rig_verdict.h"

#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_pawn.h"

#include <windows.h>

#include <cstdint>

namespace coop::dev::spent_prop_drill {
namespace {

namespace DM = coop::dev::drill_marker;
namespace E  = ue_wrap::engine;
namespace EL = coop::element;
namespace R  = ue_wrap::reflection;
namespace RV = coop::rig_verdict;

constexpr const wchar_t* kDisc = L"prop_floppyDisc_G_C";
constexpr uint64_t kBoundMs = 40000;   // a step that ends on no event is INVALID after this
constexpr uint64_t kSpendMs = 120;     // the host has the birth by then, and its spawn is still on its way back
// The client's words; the host's one word is the element id it ended.
constexpr uint32_t kBorn = 1, kGone = 2, kCopy = 3, kNamed = 4;

enum class St { Start, Born, Spent, Judge, Done };
St g_st = St::Start;
uint64_t g_at = 0;
uint32_t g_markBase = 0;
bool g_enabled = false;
ue_wrap::CachedObjRef g_disc;       // CLIENT: the disc it bore
bool g_authored = false;            // CLIENT: its birth went to the host
bool g_heard = false;               // HOST: the client's destroy was applied
uint32_t g_ended = 0;               // HOST: the element it ended

uint64_t Now() { return ::GetTickCount64(); }
void Go(St s) { g_st = s; g_at = Now(); }
void Verdict(RV::Outcome o, const char* why) {
    RV::Say("spent_prop", o, "%s", why);
    Go(St::Done);
}
void Late(const char* why) { if (Now() - g_at > kBoundMs) Verdict(RV::Outcome::Invalid, why); }

bool On() {
    static const bool on = coop::config::ResolveFlag(::coop::config_registry::rows::spent_prop_drill);
    return on;
}
uint32_t Markers() { return DM::Count(DM::Tag::kSpentProp) - g_markBase; }
uint32_t Token() { return DM::Last(DM::Tag::kSpentProp); }

void OnAuthored(void* actor) { if (g_disc.Is(actor)) g_authored = true; }
void OnDestroyHeard(int slot, void* actor) {
    if (slot != 1 || g_heard || !R::NameEquals(R::NameOf(R::ClassOf(actor)), kDisc)) return;
    const EL::ElementId e = EL::Registry::Get().EidForActor(actor);
    g_ended = e == EL::kInvalidId ? 0u : static_cast<uint32_t>(e);
    g_heard = true;
}

void HostTick(coop::net::Session& s) {
    switch (g_st) {
    case St::Start:
        coop::remote_prop::AddDestroyListener(&OnDestroyHeard);   // kept once, however often it is added
        if (Markers() < 1) return;
        if (Token() != kBorn) return Verdict(RV::Outcome::Invalid, "the client could not bear its disc");
        Go(St::Spent);
        return;
    case St::Spent:   // a frame after the destroy: this word goes behind all the host said of it
        if (!g_heard) return Late("the client's destroy did not come");
        if (!g_ended) return Verdict(RV::Outcome::Invalid, "the host's disc had no element when the client ended it");
        DM::SendToSlot(s, 1, DM::Tag::kSpentProp, g_ended);
        Go(St::Judge);
        return;
    case St::Judge:
        if (Markers() < 2) return Late("the client did not answer");
        if (Token() == kNamed) return Verdict(RV::Outcome::Invalid, "the client's disc had its element before the client ended it");
        return Token() == kGone ? Verdict(RV::Outcome::Pass, "a placed prop spent at once left the guest no second copy")
                                : Verdict(RV::Outcome::Fail, "the guest was left a copy of the prop they had spent");
    default:
        return;
    }
}

void ClientTick(coop::net::Session& s) {
    static bool s_named = false;
    switch (g_st) {
    case St::Start: {
        void* const me = coop::players::Registry::Get().Local();
        ue_wrap::FVector at{};
        if (!coop::net_pump::HasAnnouncedWorldReady() || coop::join_progress::CurrentPhase() != coop::join_progress::Phase::Idle ||
            !me || !R::IsLive(me) || !E::TryGetActorLocation(me, at) || coop::prop_drop_intent::DropWouldBeSuppressed())
            return;
        const ue_wrap::FVector f = E::GetActorForwardVector(me);
        coop::prop_drop_intent::dev::SetAuthoredObserver(&OnAuthored);
        g_disc.Set(coop::dev::coffee_drill::detail::SpawnProp(kDisc, {at.X + f.X * 90.f, at.Y + f.Y * 90.f, at.Z}, nullptr));
        Go(St::Born);
        return;
    }
    case St::Born: {
        void* const d = g_disc.Get();
        if (!d) {
            DM::Send(s, DM::Tag::kSpentProp, kGone);
            Go(St::Done);
            return;
        }
        if (!g_authored) return;
        DM::Send(s, DM::Tag::kSpentProp, kBorn);
        Go(St::Spent);
        return;
    }
    case St::Spent: {
        if (Now() - g_at < kSpendMs) return;
        void* const d = g_disc.Get();
        s_named = !d || EL::Registry::Get().EidForActor(d) != EL::kInvalidId;
        UE_LOGI("[SPENT-PROP] the client ends its disc (its element known=%d, ran=%d)", s_named ? 1 : 0, d && E::DestroyActor(d) ? 1 : 0);
        Go(St::Judge);
        return;
    }
    case St::Judge: {
        if (Markers() < 1) return;
        void* const copy = EL::LivePropActor(static_cast<EL::ElementId>(Token()));
        UE_LOGI("[SPENT-PROP] the host ended element %u; the client's copy under it: %d", Token(), copy ? 1 : 0);
        DM::Send(s, DM::Tag::kSpentProp, s_named ? kNamed : copy ? kCopy : kGone);
        Go(St::Done);
        return;
    }
    case St::Done:
        return;
    }
}

}  // namespace

void Tick(coop::net::Session* session) {
    if (!session || !On()) return;
    if (!g_enabled) {
        g_enabled = true;
        DM::Enable();
        g_markBase = DM::Count(DM::Tag::kSpentProp);
        g_at = Now();
    }
    if (coop::roster::LocalIsHost()) HostTick(*session);
    else if (coop::players::Registry::Get().LocalPeerId() == 1) ClientTick(*session);
}

void OnDisconnect() {
    if (!On()) return;
    g_enabled = g_authored = g_heard = false;
    g_ended = 0;
    g_st = St::Start;
    g_disc.Reset();
}

}  // namespace coop::dev::spent_prop_drill
