// coop/dev/radar_blip_drill.cpp -- see coop/dev/radar_blip_drill.h.

#include "coop/dev/radar_blip_drill.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/dev/drill_marker.h"
#include "coop/element/element.h"
#include "coop/element/registry.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/roster.h"
#include "coop/props/prop_snapshot.h"
#include "coop/save/join_window_baseline.h"
#include "coop/session/rig_verdict.h"
#include "coop/world/event_fire_sync.h"
#include "coop/world/world_actor_sync.h"

#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/engine/engine.h"

#include <windows.h>

#include <cmath>
#include <cstdint>

namespace coop::dev::radar_blip_drill {
namespace {

namespace DM = coop::dev::drill_marker;
namespace E  = ue_wrap::engine;
namespace EL = coop::element;
namespace R  = ue_wrap::reflection;
namespace RV = coop::rig_verdict;

constexpr const wchar_t* kBlip = L"fakeRadarWalker_C";
constexpr uint64_t kBoundMs = 40000;   // a step that ends on no event is INVALID after this
constexpr uint64_t kHopMs   = 8000;    // a hop comes each 2 to 5 s, and its pose behind it
constexpr uint64_t kEndMs   = 15000;   // the game's near check runs at each hop
constexpr uint64_t kStandMs = 500;     // the client's body is put back beside the blip this often, wherever the ground is
constexpr float    kFarCm = 13000.f, kHopCm = 100.f;
// The words, in the top byte; the host's named word carries the blip's element id below it.
constexpr uint32_t kNamed = 1, kHopped = 2, kEnded = 3, kGood = 4, kNoCopy = 5, kNoHop = 6, kOwn = 7, kKept = 8;

enum class St { Start, Fired, Hop, Seen, End, Told, Done };
St g_st = St::Start;
uint64_t g_at = 0, g_stoodAt = 0;
uint32_t g_markBase = 0, g_eid = 0;
bool g_enabled = false;
ue_wrap::CachedObjRef g_blip;   // HOST: the blip it named
ue_wrap::FVector g_first{};     // where the blip, or the client's copy, first stood

uint64_t Now() { return ::GetTickCount64(); }
void Go(St s) { g_st = s; g_at = Now(); }
void Verdict(RV::Outcome o, const char* why) {
    RV::Say("radar_blip", o, "%s", why);
    Go(St::Done);
}
void Late(RV::Outcome o, uint64_t bound, const char* why) { if (Now() - g_at > bound) Verdict(o, why); }

bool On() {
    static const bool on = coop::config::ResolveFlag(::coop::config_registry::rows::radar_blip_drill);
    return on;
}
uint32_t Markers() { return DM::Count(DM::Tag::kRadarBlip) - g_markBase; }
uint32_t Word() { return DM::Last(DM::Tag::kRadarBlip) >> 24; }

float Dist(const ue_wrap::FVector& a, const ue_wrap::FVector& b) {
    return std::sqrt((a.X - b.X) * (a.X - b.X) + (a.Y - b.Y) * (a.Y - b.Y) + (a.Z - b.Z) * (a.Z - b.Z));
}
bool Hopped(void* blip) {
    ue_wrap::FVector at{};
    return blip && E::TryGetActorLocation(blip, at) && Dist(at, g_first) > kHopCm;
}

// The prank as the story's event walk fires it, past the menu's cheat gate.
bool FirePrank() {
    return coop::event_fire_sync::HostFire(coop::event_fire_sync::FireKind::RunEvent, L"arirBuster", L"None");
}

void HostTick(coop::net::Session& s) {
    switch (g_st) {
    case St::Start:
        if (!s.IsSlotWorldReady(1) || !coop::prop_snapshot::IsBracketClosed(1) || coop::join_window_baseline::IsLateWindowOpen(1)) return;
        if (!FirePrank()) return Verdict(RV::Outcome::Invalid, "the prank did not fire");
        Go(St::Fired);
        return;
    case St::Fired: {
        bool stands = false;
        for (void* o : R::FindObjectsByClass(kBlip)) {
            if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__")) continue;
            stands = true;
            const EL::ElementId e = EL::Registry::Get().EidForActor(o);
            ue_wrap::FVector me{};
            if (e == EL::kInvalidId || !E::TryGetActorLocation(o, g_first) ||
                !E::TryGetActorLocation(coop::players::Registry::Get().Local(), me))
                continue;
            if (Dist(me, g_first) < kFarCm) return Verdict(RV::Outcome::Invalid, "the host stands too near the prank");
            g_blip.Set(o);
            UE_LOGI("[BLIP] the host names blip eid %u, %.0f m from it", static_cast<uint32_t>(e), Dist(me, g_first) / 100.f);
            DM::SendToSlot(s, 1, DM::Tag::kRadarBlip, kNamed << 24 | (static_cast<uint32_t>(e) & 0xFFFFFFu));
            Go(St::Hop);
            return;
        }
        return stands ? Late(RV::Outcome::Fail, 5000, "the host's blip is no shared actor")
                      : Late(RV::Outcome::Invalid, kBoundMs, "the prank bore no blip");
    }
    case St::Hop:
        if (!g_blip.Get()) return Verdict(RV::Outcome::Invalid, "the blip ended with nobody near it");
        if (!Hopped(g_blip.Get())) return Late(RV::Outcome::Invalid, kHopMs, "the host's blip did not hop");
        DM::SendToSlot(s, 1, DM::Tag::kRadarBlip, kHopped << 24);
        Go(St::Seen);
        return;
    case St::Seen:
        if (Markers() < 1) return Late(RV::Outcome::Invalid, kBoundMs, "the client did not answer");
        if (Word() == kNoCopy) return Verdict(RV::Outcome::Fail, "the client held no copy of the blip");
        if (Word() == kNoHop) return Verdict(RV::Outcome::Fail, "the client's copy did not take the host's hop");
        if (Word() == kOwn) return Verdict(RV::Outcome::Fail, "the client held a blip of its own");
        Go(St::End);
        return;
    case St::End:
        if (g_blip.Get()) return Late(RV::Outcome::Fail, kEndMs, "the blip did not end for the client who came up to it");
        DM::SendToSlot(s, 1, DM::Tag::kRadarBlip, kEnded << 24);
        Go(St::Told);
        return;
    case St::Told:
        if (Markers() < 2) return Late(RV::Outcome::Invalid, kBoundMs, "the client did not answer the end");
        return Word() == kGood ? Verdict(RV::Outcome::Pass, "a blip crossed, hopped as the host's, and ended for the client who came")
                               : Verdict(RV::Outcome::Fail, "the client kept its copy of an ended blip");
    default:
        return;
    }
}

void Answer(coop::net::Session& s, uint32_t word, St next) {
    UE_LOGI("[BLIP] the client answers %u", word);
    DM::Send(s, DM::Tag::kRadarBlip, word << 24);
    Go(next);
}

void ClientTick(coop::net::Session& s) {
    void* const copy = g_eid ? EL::LiveActorOfType(static_cast<EL::ElementId>(g_eid), EL::ElementType::WorldActor) : nullptr;
    switch (g_st) {
    case St::Start:
        if (Markers() < 1) return;
        g_eid = DM::TokenAt(DM::Tag::kRadarBlip, g_markBase) & 0xFFFFFFu;
        Go(St::Fired);
        return;
    case St::Fired:
        if (copy && E::TryGetActorLocation(copy, g_first)) Go(St::Hop);
        else if (Now() - g_at > kHopMs) Answer(s, kNoCopy, St::Done);
        return;
    case St::Hop: {
        if (Markers() < 2) return;
        if (!Hopped(copy)) {
            if (Now() - g_at > kHopMs + kHopMs) Answer(s, kNoHop, St::Done);
            return;
        }
        for (void* o : R::FindObjectsByClass(kBlip))
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") && !coop::world_actor_sync::IsMirroredActor(o))
                return Answer(s, kOwn, St::Done);
        Answer(s, kGood, St::End);
        return;
    }
    case St::End: {
        if (Markers() >= 3) return Answer(s, copy ? kKept : kGood, St::Done);
        void* const me = coop::players::Registry::Get().Local();
        if (!copy || !me || Now() - g_stoodAt < kStandMs) return;
        g_stoodAt = Now();
        const ue_wrap::FVector by{g_first.X, g_first.Y, g_first.Z + 300.f};   // a hop stays within 20 m of where it began
        if (!E::TeleportTo(me, by, {0.f, 0.f, 0.f})) E::SetActorLocation(me, by);
        return;
    }
    default:
        return;
    }
}

}  // namespace

void Tick(coop::net::Session* session) {
    if (!session || !On()) return;
    if (!g_enabled) {
        g_enabled = true;
        DM::Enable();
        g_markBase = DM::Count(DM::Tag::kRadarBlip);
        g_at = Now();
    }
    if (coop::roster::LocalIsHost()) HostTick(*session);
    else if (coop::players::Registry::Get().LocalPeerId() == 1) ClientTick(*session);
}

void OnDisconnect() {
    if (!On()) return;
    g_enabled = false;
    g_st = St::Start;
    g_eid = 0;
    g_blip.Reset();
}

}  // namespace coop::dev::radar_blip_drill
