// coop/dev/dead_body_drill.cpp -- see coop/dev/dead_body_drill.h.
//
// The words ride the drill marker, one token each: the word in the low byte, the sender's slot above it. A client's marker
// reaches the host only, so the host passes STANDING on to every client. A verdict is said once, with no step after it.

#include "coop/dev/dead_body_drill.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/dev/drill_marker.h"
#include "coop/net/session.h"
#include "coop/player/death_revive.h"
#include "coop/player/players_registry.h"
#include "coop/player/puppet_drive.h"
#include "coop/player/remote_player.h"
#include "coop/props/prop_snapshot.h"
#include "coop/save/join_window_baseline.h"
#include "coop/session/host_world_settle.h"
#include "coop/session/join_progress.h"
#include "coop/session/net_pump.h"
#include "coop/session/rig_verdict.h"

#include "ue_wrap/actors/puppet.h"
#include "ue_wrap/actors/vitals.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/types.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_bones.h"
#include "ue_wrap/engine/engine_mainplayer.h"
#include "ue_wrap/engine/engine_player_verbs.h"

#include <windows.h>

#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <string>

namespace coop::dev::dead_body_drill {
namespace {

namespace DM = coop::dev::drill_marker;
namespace E  = ue_wrap::engine;
namespace PL = coop::players;
namespace RV = coop::rig_verdict;

enum class Arm : uint8_t { Off, Green, Red };
enum class Victim : uint8_t { Arm, AwaitDie, Down, Done };
enum class View : uint8_t { AwaitDeath, Lying, Rising, Passed };

constexpr const char* kTag = "dead-body";
constexpr int      kVictim = 1;            // the slot that dies
constexpr int      kStandTicks = 60;       // from the first pose of the living body to its judgement: the stand settles
constexpr uint64_t kBoundMs = 90000;       // a wait that ends on no event says INVALID after this
constexpr float    kStandHeadCm = 30.f;    // a standing head over the body's middle, at the least

constexpr uint32_t kReady = 1;       // slot 1 to host: its revive can answer a death
constexpr uint32_t kDie = 2;         // host to slot 1
constexpr uint32_t kStanding = 3;    // slot 1 to host, host to every client: revived, neither fallen nor dead
constexpr uint32_t kPassed = 4;      // a viewing client to host
constexpr uint32_t kStoodDead = 5;   // a viewing client to host: FAIL, the body stood while dead
constexpr uint32_t kNotUp = 6;       // a viewing client to host: FAIL, the body did not stand once awake
constexpr uint32_t kUnmeasured = 7;  // a client to host: INVALID, its own line says why
constexpr uint32_t kEnded = 8;       // host to every client: the verdict is said, stop

Arm CurrentArm() {
    static const Arm arm = [] {
        const std::string v = coop::config::ResolveEnum(::coop::config_registry::rows::dead_body_drill);
        return v == "green" ? Arm::Green : v == "red" ? Arm::Red : Arm::Off;
    }();
    return arm;
}

coop::net::Session* g_session = nullptr;
bool     g_started = false, g_ended = false, g_isHost = false;
uint32_t g_markBase = 0, g_read = 0;
uint64_t g_since = 0;                  // the start of the current wait; 0 = none yet

// SLOT 1
Victim   g_victim = Victim::Arm;
bool     g_die = false;

// HOST
bool     g_ready = false, g_dieSaid = false, g_selfPassed = false;
uint32_t g_viewers = 0, g_answered = 0;  // the viewing clients at DIE, and those that passed; a bit per slot

// A VIEWER
View     g_view = View::AwaitDeath;
bool     g_stood = false;              // the body's middle was read while slot 1 was alive
float    g_stoodZ = 0.f;
bool     g_standing = false;           // STANDING arrived
int      g_standTicks = -1;            // -1 until this viewer reads slot 1 alive after STANDING, then down to 0

uint32_t Token(uint32_t word) { return word | (static_cast<uint32_t>(PL::Registry::Get().LocalPeerId()) << 8); }

// To the host from a client, to every client from the host.
void Send(uint32_t word) {
    if (g_session && !DM::Send(*g_session, DM::Tag::kDeadBody, Token(word)))
        UE_LOGW("[DEAD-BODY] word %u refused by the send", word);
}

// The verdict said, the other peers told, nothing after it. A client's word goes to the host; the host's is kEnded.
void End(RV::Outcome outcome, uint32_t clientWord, const char* fmt, ...) {
    char buf[300];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    RV::Say(kTag, outcome, "%s", buf);
    Send(g_isHost ? kEnded : clientWord);
    g_ended = true;
}

void Invalid(const char* why) { End(RV::Outcome::Invalid, kUnmeasured, "%s", why); }

bool PastJoin(int slot) {
    return g_session->IsSlotWorldReady(slot) && coop::prop_snapshot::IsBracketClosed(slot) &&
           !coop::join_window_baseline::IsLateWindowOpen(slot);
}

bool ClientMayStart() {
    return coop::net_pump::HasAnnouncedWorldReady() &&
           coop::join_progress::CurrentPhase() == coop::join_progress::Phase::Idle;
}

void HostMayPass() {
    if (!g_selfPassed || (g_answered & g_viewers) != g_viewers) return;
    int clients = 0;
    for (uint32_t m = g_viewers; m; m &= m - 1) ++clients;
    End(RV::Outcome::Pass, kEnded, "the body lay while dead and stood once awake, on the host and %d viewing client(s)",
        clients);
}

void OnWord(uint32_t word, int slot) {
    if (!g_isHost) {
        if (word == kDie) g_die = true;
        else if (word == kStanding) g_standing = true;
        else if (word == kEnded) g_ended = true;
        return;
    }
    switch (word) {
    case kReady: g_ready = true; return;
    case kStanding:
        g_standing = true;
        Send(kStanding);
        return;
    case kPassed:
        g_answered |= 1u << (slot & 31);
        HostMayPass();
        return;
    case kStoodDead:
        End(RV::Outcome::Fail, kEnded, "the viewer in slot %d: the body STOOD while dead", slot);
        return;
    case kNotUp:
        End(RV::Outcome::Fail, kEnded, "the viewer in slot %d: the body did NOT stand once awake", slot);
        return;
    case kUnmeasured:
        End(RV::Outcome::Invalid, kEnded, "slot %d could not measure; its own line says why", slot);
        return;
    default: return;
    }
}

void ReadWords() {
    while (!g_ended && DM::Count(DM::Tag::kDeadBody) - g_markBase > g_read) {
        const uint32_t token = DM::TokenAt(DM::Tag::kDeadBody, g_markBase + g_read);
        ++g_read;
        OnWord(token & 0xFFu, static_cast<int>((token >> 8) & 0xFFu));
    }
}

// ---- SLOT 1 ------------------------------------------------------------------------------------

void TakeTheHit(void* local) {
    float maxHealth = 0.f;
    bool ragdoll = false, dead = false;
    const bool hit = ue_wrap::vitals::Read(ue_wrap::vitals::Field::MaxHealth, &maxHealth) && maxHealth > 0.f &&
                     E::InvokeAddPlayerDamage(local, 2.f * maxHealth, /*blood=*/true);
    if (!hit || !E::ReadMainPlayerRagdollState(local, ragdoll, dead) || !dead) {
        Invalid("the lethal hit killed nobody");
        return;
    }
    UE_LOGI("[DEAD-BODY] slot %d is dead, fallen=%d", kVictim, ragdoll ? 1 : 0);
}

void VictimTick() {
    void* const local = PL::Registry::Get().Local();
    if (!local) return;
    switch (g_victim) {
    case Victim::Arm: {
        bool invinc = true;
        if (!coop::net_pump::IsWorldSettled() || coop::death_revive::ArmReadyAfterPawnMs() < 0 ||
            !E::ReadMainPlayerStartInvinc(local, invinc) || invinc)
            return;
        Send(kReady);
        g_victim = Victim::AwaitDie;
        g_since = ::GetTickCount64();
        UE_LOGI("[DEAD-BODY] slot %d: its revive can answer a death", kVictim);
        return;
    }
    case Victim::AwaitDie:
        if (!g_die) return;
        g_victim = Victim::Down;
        g_since = ::GetTickCount64();
        TakeTheHit(local);
        return;
    case Victim::Down: {
        bool ragdoll = false, dead = false;
        if (!E::ReadMainPlayerRagdollState(local, ragdoll, dead) || ragdoll || dead) return;
        Send(kStanding);
        g_victim = Victim::Done;
        UE_LOGI("[DEAD-BODY] slot %d is revived and stands", kVictim);
        return;
    }
    case Victim::Done: return;
    }
}

void VictimBound() {
    if (g_victim == Victim::Done || ::GetTickCount64() - g_since <= kBoundMs) return;
    Invalid(g_victim == Victim::Arm      ? "slot 1's revive was never able to answer a death"
            : g_victim == Victim::AwaitDie ? "slot 1 was never told to die"
                                           : "slot 1 never woke");
}

// ---- A VIEWER ----------------------------------------------------------------------------------

// The head of the body slot 1's puppet shows here: the falling one while a fall is displayed, else its skin's.
bool HeadOf(const coop::RemotePlayer& puppet, ue_wrap::FVector& out) {
    void* mesh = puppet.FlopComponent();
    if (!mesh) mesh = ue_wrap::puppet::GetSkeletalMeshComponent(puppet.GetActor());
    return mesh && ue_wrap::reflection::IsLive(mesh) && E::GetBoneWorldLocationByName(mesh, L"head", out);
}

// This viewer's own leg is done well: the host notes it, a client tells the host.
void ViewerPassed() {
    g_view = View::Passed;
    if (g_isHost) {
        g_selfPassed = true;
        g_since = ::GetTickCount64();
        HostMayPass();
        return;
    }
    Send(kPassed);
    g_ended = true;
}

void ViewerTick() {
    const PL::PuppetLife life = PL::Registry::Get().LifeOf(kVictim);
    const coop::RemotePlayer& puppet = coop::puppet_drive::Puppet(kVictim);
    ue_wrap::FVector body{}, head{};
    const bool read = life != PL::PuppetLife::None && puppet.HasPose() &&
                      E::TryGetActorLocation(puppet.GetActor(), body);
    switch (g_view) {
    case View::AwaitDeath:
        if (read && life == PL::PuppetLife::Alive && !puppet.IsRagdollDisplayed()) {
            g_stoodZ = body.Z;
            g_stood = true;
        }
        if (!read || life != PL::PuppetLife::Dead) return;
        if (!g_stood) {
            Invalid("this viewer never read slot 1 alive before its death");
            return;
        }
        g_view = View::Lying;
        g_since = ::GetTickCount64();
        UE_LOGI("[DEAD-BODY] slot %d died here; its middle stood at z=%.0f", kVictim, static_cast<double>(g_stoodZ));
        return;
    case View::Lying:
        if (life == PL::PuppetLife::Alive) {
            End(RV::Outcome::Fail, kStoodDead, "the body STOOD while dead");
            return;
        }
        if (!read || !puppet.IsRagdollDisplayed() || !HeadOf(puppet, head) || head.Z >= g_stoodZ) return;
        UE_LOGI("[DEAD-BODY] slot %d lies here: the head is %.0f cm from where the middle stood", kVictim,
                static_cast<double>(head.Z - g_stoodZ));
        g_view = View::Rising;
        g_since = ::GetTickCount64();
        return;
    case View::Rising: {
        // The word is reliable and the poses are not, so the settle begins at the first pose that carries the living body: its
        // health and its ragdoll bit come in one packet.
        if (g_standTicks < 0) {
            if (g_standing && read && life == PL::PuppetLife::Alive) g_standTicks = kStandTicks;
            return;
        }
        if (--g_standTicks > 0) return;
        const bool gotHead = read && HeadOf(puppet, head);
        const bool shown = puppet.IsRagdollDisplayed();
        const float over = gotHead ? head.Z - body.Z : 0.f;
        UE_LOGI("[DEAD-BODY] slot %d awake: head read=%d, %.0f cm over the middle, fall shown=%d", kVictim,
                gotHead ? 1 : 0, static_cast<double>(over), shown ? 1 : 0);
        if (gotHead && !shown && over >= kStandHeadCm) {
            ViewerPassed();
        } else {
            End(RV::Outcome::Fail, kNotUp, "the body did NOT stand once awake (head read=%d, %.0f cm over, fall shown=%d)",
                gotHead ? 1 : 0, static_cast<double>(over), shown ? 1 : 0);
        }
        return;
    }
    case View::Passed: return;
    }
}

void ViewerBound() {
    if (g_view == View::Passed || ::GetTickCount64() - g_since <= kBoundMs) return;
    Invalid(g_view == View::AwaitDeath ? "slot 1 never died here"
            : g_view == View::Lying    ? "slot 1's body neither lay down nor woke"
                                       : "slot 1 never said it stands, or was never read alive again");
}

// ---- HOST --------------------------------------------------------------------------------------

// DIE once slot 1 is ready, the run's other players are in the world past their join, and this host has read slot 1 standing.
void HostArm() {
    static const int wanted = static_cast<int>(coop::config::ResolveInt(::coop::config_registry::rows::dead_body_viewers));
    if (g_ready && g_stood && coop::host_world_settle::Settled() && PastJoin(kVictim)) {
        uint32_t clients = 0;
        int count = 1;  // the host
        for (int slot = 1; slot < PL::kMaxPeers; ++slot) {
            if (slot == kVictim || !PastJoin(slot)) continue;
            clients |= 1u << slot;
            ++count;
        }
        if (count >= wanted) {
            g_viewers = clients;
            g_dieSaid = true;
            g_since = ::GetTickCount64();
            if (!DM::SendToSlot(*g_session, kVictim, DM::Tag::kDeadBody, Token(kDie))) {
                Invalid("the word to die was refused by the send");
                return;
            }
            UE_LOGI("[DEAD-BODY] the host tells slot %d to die, %d viewer(s)", kVictim, count);
            return;
        }
    }
    if (::GetTickCount64() - g_since > kBoundMs) Invalid("slot 1 and the viewers were not all ready");
}

void HostTick() {
    ViewerTick();
    if (g_ended) return;
    if (!g_dieSaid) {
        HostArm();
    } else if (!g_selfPassed) {
        ViewerBound();
    } else if (::GetTickCount64() - g_since > kBoundMs) {
        Invalid("a viewing client never answered");
    }
}

}  // namespace

void Tick(coop::net::Session* session) {
    if (CurrentArm() == Arm::Off || !session || g_ended) return;
    g_session = session;
    g_isHost = session->role() == coop::net::Role::Host;
    if (!g_started) {
        g_started = true;
        DM::Enable();
        g_markBase = DM::Count(DM::Tag::kDeadBody);
    }
    // No wait runs before there is a peer, or before a client's world is up.
    if (!session->connected() || (!g_isHost && !ClientMayStart())) return;
    if (g_since == 0) g_since = ::GetTickCount64();
    ReadWords();
    if (g_ended) return;
    if (g_isHost) {
        HostTick();
    } else if (PL::Registry::Get().LocalPeerId() == kVictim) {
        VictimTick();
        if (!g_ended) VictimBound();
    } else {
        ViewerTick();
        if (!g_ended) ViewerBound();
    }
}

void OnDisconnect() {
    if (g_dieSaid && !g_ended) RV::Say(kTag, RV::Outcome::Invalid, "the last peer left before the verdict");
    g_started = g_ended = false;
    g_read = 0;
    g_since = 0;
    g_victim = Victim::Arm;
    g_die = g_ready = g_dieSaid = g_selfPassed = g_stood = false;
    g_viewers = g_answered = 0;
    g_view = View::AwaitDeath;
    g_stoodZ = 0.f;
    g_standing = false;
    g_standTicks = -1;
}

bool BitLeavesOutTheDead(bool dead) {
    if (!dead || CurrentArm() != Arm::Red) return false;
    static bool said = false;
    if (!said) {
        said = true;
        UE_LOGW("[DEAD-BODY] red: a dead player's pose leaves the ragdoll bit out");
    }
    return true;
}

}  // namespace coop::dev::dead_body_drill
