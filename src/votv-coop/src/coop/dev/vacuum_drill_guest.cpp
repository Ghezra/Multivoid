// coop/dev/vacuum_drill_guest.cpp -- see coop/dev/vacuum_drill.h. The two guests, each told what to do by the host's lines.
//
// Guest 1 vacuums with its asks held (prop_act_request::dev::OnlyAsk) until the host tells it to take; in its second life it
// does nothing. Guest 2 asks for the thing by the game's own put-away while guest 1 pulls it, and later vacuums up what
// guest 1 left. A guest that cannot go on says `cN void=<why>` and the host says INVALID.

#include "vacuum_drill_detail.h"

#include "coop/config/config.h"
#include "coop/dev/director/peer_stand.h"
#include "coop/dev/director/stand_check.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"
#include "coop/props/prop_act_request.h"
#include "coop/session/net_pump.h"
#include "coop/session/teleport_client.h"

#include "ue_wrap/core/log.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_mainplayer.h"
#include "ue_wrap/engine/engine_pawn.h"

#include <cmath>
#include <cstdlib>
#include <string>

namespace coop::dev::vacuum_drill::detail {
namespace {

namespace E  = ue_wrap::engine;
namespace AR = coop::prop_act_request;
using ue_wrap::FVector;

constexpr float kRingCm = 150.f;    // guest 2's own stand, from the thing the leaver left
constexpr float kLandedCm = 200.f;  // this near its stand, a teleported guest has landed

// Guest 1: Start, Hand, Thing, Press, Pull, Taking, Thing2, Press2, Leaving. Guest 2: Start, Stand, Landing, Ask, Check,
// Heir, Landing2, Hand2, Press3, Pull3.
enum class Step : uint8_t { Start, Hand, Thing, Press, Pull, Taking, Thing2, Press2, Leaving,
                            Stand, Landing, Ask, Check, Heir, Landing2, Hand2, Press3, Pull3, Done };

struct GuestState {
    Step step = Step::Start;
    uint64_t since = 0;
    uint32_t eid = 0;
    int base = 0;          // the screwdriver records before the take
    bool asked = false;    // the vacuum has been written into the hand
    FVector stand{};
};
GuestState g_g;

void Go(Step s) {
    g_g.step = s;
    g_g.since = NowMs();
    UE_LOGI("%sguest: step %d", kHead, static_cast<int>(s));
}

void Void(int who, const std::string& why) {
    UE_LOGI("%sguest %d: %s", kHead, who, why.c_str());
    Say("c" + std::to_string(who) + " void=" + why);
    g_g.step = Step::Done;
}

bool Overdue(int who, const char* what) {
    if (NowMs() - g_g.since <= kBoundMs) return false;
    Void(who, what);
    return true;
}

// The rejoined guest 1 is a second process of the run: the rig sets the variable for it alone.
bool Rejoined() {
    static const bool r = coop::config::ReadEnv("VOTVCOOP_VACUUM_DRILL_REJOIN") == "1";
    return r;
}

// The host's word for a thing: its element id once `word` is heard. Until then the step's bound has not started.
bool HeardThing(const char* word) {
    std::string rest;
    if (!HeardRest(word, &rest)) {
        g_g.since = NowMs();
        return false;
    }
    g_g.eid = static_cast<uint32_t>(std::strtoul(rest.c_str(), nullptr, 10));
    return true;
}

bool Teleport(void* me, const FVector& at) {
    g_g.stand = at;
    ue_wrap::FRotator view{};
    if (void* const ctrl = E::GetController(me)) view = E::GetControlRotation(ctrl);
    const coop::teleport_client::ApplyArgs args{at.X, at.Y, at.Z, view.Pitch, view.Yaw, view.Roll};
    UE_LOGI("%sguest: the stand is (%.0f,%.0f,%.0f)", kHead, at.X, at.Y, at.Z);
    return coop::teleport_client::ApplyLocally(args);
}

bool Landed(void* me) {
    FVector now{};
    return E::TryGetActorLocation(me, now) && Dist(now, g_g.stand) <= kLandedCm;
}

// The screwdriver records gained since the step's base; false, and said, when the inventory does not read.
bool Gained(int who, int& out) {
    const int records = Records();
    if (records < 0) {
        Void(who, "the inventory could not be read after the take");
        return false;
    }
    out = records - g_g.base;
    return true;
}

// Guest 1's body stands here with a pose, so a stand beside it can be taken.
bool Guest1Posed() {
    coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(1);
    return rp && rp->valid() && rp->HasPose();
}

// Beside guest 1, on the side away from the thing, by the stage's own stand beside a player.
bool StandBeside(void* me, const FVector& thing) {
    coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(1);
    FVector peer{}, mine{};
    if (!rp || !rp->TryGetLocation(peer) || !E::TryGetActorLocation(me, mine)) return false;
    const FVector behind{2.f * peer.X - thing.X, 2.f * peer.Y - thing.Y, peer.Z};
    for (const coop::director::PeerStand& s : coop::director::PeerStands(me, mine, behind))
        if (s.slot == 1) return Teleport(me, s.at);
    return false;
}

// Beside the thing itself, for guest 2's own pull: the first checked stand of the ring, the side toward guest 2 first.
bool StandBy(void* me, const FVector& thing) {
    FVector mine{}, at{};
    const float half = E::GetActorCharacterHalfHeight(me);
    if (!(half > 0.f) || !E::TryGetActorLocation(me, mine)) return false;
    float dx = mine.X - thing.X, dy = mine.Y - thing.Y;
    const float len = std::hypot(dx, dy);
    if (len < 1.f) {
        dx = 1.f;
        dy = 0.f;
    } else {
        dx /= len;
        dy /= len;
    }
    const char* why = "";
    if (!coop::director::RingStand(me, thing, kRingCm, dx, dy, mine.Z - half, nullptr, &at, &why)) {
        UE_LOGI("%sguest: no stand by the thing: %s", kHead, why);
        return false;
    }
    return Teleport(me, at);
}

void Pull1(void* me) {
    switch (g_g.step) {
    case Step::Start:
        if (!coop::net_pump::HasAnnouncedWorldReady()) return;
        AR::dev::OnlyAsk(0u);
        return Go(Step::Hand);
    case Step::Hand:
        if (!g_g.asked) g_g.asked = TakeVacuum();
        if (!VacuumInHand()) {
            Overdue(1, "the vacuum never came to the hand");
            return;
        }
        g_g.base = Records();
        if (g_g.base < 0) return Void(1, "the inventory could not be read");
        Say("c1 ready");
        return Go(Step::Thing);
    case Step::Thing:
    case Step::Thing2: {
        const bool second = g_g.step == Step::Thing2;
        if (!HeardThing(second ? "host thing2=" : "host thing=")) return;
        if (second) {
            AR::dev::OnlyAsk(0u);
            if (!g_g.asked) g_g.asked = TakeVacuum();
        }
        void* const thing = Thing(g_g.eid);
        if (!thing) {
            Overdue(1, "its copy of the thing never came");
            return;
        }
        if (!VacuumInHand()) {
            Overdue(1, "the vacuum never came back to the hand");
            return;
        }
        AimAt(me, thing);
        return Go(second ? Step::Press2 : Step::Press);
    }
    case Step::Press:
    case Step::Press2: {
        const bool second = g_g.step == Step::Press2;
        if (!Use(me, L"playerHandUse_RMB")) return Void(1, "the vacuum's use did not run");
        UE_LOGI("%sguest 1: the vacuum runs", kHead);
        Say(second ? "c1 pulling2" : "c1 pulling");
        return Go(second ? Step::Leaving : Step::Pull);
    }
    case Step::Pull:
        if (void* const thing = Thing(g_g.eid)) AimAt(me, thing);
        if (!Heard("host take")) return;
        AR::dev::OnlyAsk(g_g.eid);
        return Go(Step::Taking);
    case Step::Taking: {
        if (void* const thing = Thing(g_g.eid)) {
            AimAt(me, thing);
            return;
        }
        if (!Heard("host check")) return;
        Use(me, L"playerHandRelease_RMB");
        int gained = 0;
        if (!Gained(1, gained)) return;
        EmptyHand();
        g_g.asked = false;
        Say("c1 took=" + std::to_string(gained));
        return Go(Step::Thing2);
    }
    case Step::Leaving:
        if (void* const thing = Thing(g_g.eid)) AimAt(me, thing);
        if (!Heard("host leave")) return;
        UE_LOGI("vacuum: client life 1 pulls");   // the rig ends this client at this line, its vacuum still running
        g_g.step = Step::Done;
        return;
    default:
        return;
    }
}

void Pull2(void* me) {
    switch (g_g.step) {
    case Step::Start:
        if (!coop::net_pump::HasAnnouncedWorldReady()) return;
        Say("c2 ready");
        return Go(Step::Stand);
    case Step::Stand: {
        if (!HeardThing("host thing=")) return;
        void* const thing = Thing(g_g.eid);
        FVector at{};
        if (!thing || !E::TryGetActorLocation(thing, at)) {
            Overdue(2, "its copy of the thing never came");
            return;
        }
        if (!Guest1Posed()) {
            Overdue(2, "guest 1's body never had a pose here");
            return;
        }
        if (!StandBeside(me, at)) return Void(2, "it found no stand beside guest 1");
        return Go(Step::Landing);
    }
    case Step::Landing:
        if (!Landed(me)) {
            Overdue(2, "it never landed beside guest 1");
            return;
        }
        Say("c2 staged");
        return Go(Step::Ask);
    case Step::Ask: {
        if (!Heard("host ask")) return;
        void* const thing = Thing(g_g.eid);
        if (!thing) return Void(2, "its copy of the thing is gone before it asked");
        bool taken = false;
        if (!E::CallPutObjectInventory2(me, thing, true, taken) || AR::dev::PendingId() == 0)
            return Void(2, "its ask for the thing was not sent");
        Say("c2 asked");
        return Go(Step::Check);
    }
    case Step::Check:
        if (!Heard("host check") || Thing(g_g.eid)) return;
        Say("c2 gone");
        return Go(Step::Heir);
    case Step::Heir: {
        if (!HeardThing("host pull=")) return;
        void* const thing = Thing(g_g.eid);
        FVector at{};
        if (!thing || !E::TryGetActorLocation(thing, at)) {
            Overdue(2, "its copy of the thing the leaver left never came");
            return;
        }
        if (!StandBy(me, at)) return Void(2, "it found no stand by the thing the leaver left");
        AR::dev::OnlyAsk(g_g.eid);
        return Go(Step::Landing2);
    }
    case Step::Landing2:
        if (!Landed(me)) {
            Overdue(2, "it never landed by the leaver's thing");
            return;
        }
        return Go(Step::Hand2);
    case Step::Hand2: {
        if (!g_g.asked) g_g.asked = TakeVacuum();
        void* const thing = Thing(g_g.eid);
        if (!thing) return Void(2, "its copy of the thing the leaver left went before it vacuumed");
        if (!VacuumInHand()) {
            Overdue(2, "the vacuum never came to the hand");
            return;
        }
        g_g.base = Records();
        if (g_g.base < 0) return Void(2, "the inventory could not be read");
        AimAt(me, thing);
        return Go(Step::Press3);
    }
    case Step::Press3:
        if (!Use(me, L"playerHandUse_RMB")) return Void(2, "the vacuum's use did not run");
        UE_LOGI("%sguest 2: the vacuum runs", kHead);
        return Go(Step::Pull3);
    case Step::Pull3: {
        if (void* const thing = Thing(g_g.eid)) {
            AimAt(me, thing);
            return;
        }
        Use(me, L"playerHandRelease_RMB");
        int gained = 0;
        if (!Gained(2, gained)) return;
        EmptyHand();
        Say("c2 took=" + std::to_string(gained));
        g_g.step = Step::Done;
        return;
    }
    default:
        return;
    }
}

}  // namespace

void GuestTick() {
    if (g_g.step == Step::Done) return;
    void* const me = coop::players::Registry::Get().Local();
    const uint8_t slot = coop::players::Registry::Get().LocalPeerId();
    if (!me) return;
    if (slot == 1 && !Rejoined()) Pull1(me);
    else if (slot == 2) Pull2(me);
}

void GuestReset() {
    g_g = GuestState{};
}

}  // namespace coop::dev::vacuum_drill::detail
