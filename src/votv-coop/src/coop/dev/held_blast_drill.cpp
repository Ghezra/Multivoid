// coop/dev/held_blast_drill.cpp -- see coop/dev/held_blast_drill.h.

#include "coop/dev/held_blast_drill.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/dev/drill_chat.h"
#include "coop/dev/drill_hand.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"
#include "coop/player/run_end_travel.h"
#include "coop/session/host_world_settle.h"
#include "coop/session/net_pump.h"
#include "coop/session/rig_verdict.h"
#include "coop/session/world_load_episode.h"
#include "coop/world/explosion_sync.h"

#include "ue_wrap/actors/item_spawn.h"
#include "ue_wrap/actors/prop_gather.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_mainplayer.h"

#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <cwctype>
#include <string>
#include <vector>

namespace coop::dev::held_blast_drill {
namespace {

namespace R   = ue_wrap::reflection;
namespace E   = ue_wrap::engine;
namespace DC  = coop::dev::drill_chat;
namespace RV  = coop::rig_verdict;
namespace RET = coop::player::run_end_travel;
namespace XS  = coop::explosion_sync;

constexpr const char* kVerdict = "held-blast";
constexpr const char* kHead    = "[HELD-BLAST] ";
constexpr uint64_t    kBoundMs = 90000;  // any step to its event; past it the run says INVALID
constexpr uint32_t    kSettleTicks = 150;  // a refused trip to the black screen's read: past death_revive's 120-tick cleanup
constexpr uint32_t    kGoneTicks = 300;    // an applied blast to the grenade count's read: past the fuse's own end
constexpr float       kNearCm = 2000.f;

// What the client does. Hand: `cls` into the hand (a list_props row holding `needle`), then its `fn`. Host: the host
// spawns `cls` by the client, whose copy runs `fn`. `grenade`: the launcher's grenade, counted at the end. `trip`: a
// trip arm, judged by the travel seam.
enum class Kind : uint8_t { Hand, Host };
struct Arm {
    const char*    name;
    Kind           kind;
    const wchar_t* cls;
    const wchar_t* fn;
    const wchar_t* needle  = nullptr;
    const wchar_t* grenade = nullptr;
    bool           trip    = false;
};
constexpr Arm kArms[] = {
    {"soap", Kind::Hand, L"prop_funGun_soappoopgrenadelauncher_C", L"fireBulletPrimary", L"soappoop", L"prop_grenade_soap_C"},
    {"poop", Kind::Hand, L"prop_funGun_soappoopgrenadelauncher_C", L"fireBulletSecondary", L"soappoop", L"prop_grenade_poop_C"},
    {"glasses", Kind::Hand, L"prop_equipment_nightGlasses_C", L"playerHandUse_RMB", L"nightglass"},
    {"fork", Kind::Host, L"prop_fork_C",
     L"BndEvt__prop_fork_Sphere_K2Node_ComponentBoundEvent_0_ComponentBeginOverlapSignature__DelegateSignature"},
    {"biotoilet", Kind::Host, L"prop_biotoilet_C", L"actionOptionIndex", nullptr, nullptr, true},
    {"shake", Kind::Host, L"prop_shake_C",
     L"BndEvt__prop_shake_Audio_K2Node_ComponentBoundEvent_0_OnAudioFinished__DelegateSignature", nullptr, nullptr, true},
};

const Arm* TheArm() {
    static const Arm* const a = [] () -> const Arm* {
        const std::string v = coop::config::ResolveString(::coop::config_registry::rows::held_blast_drill);
        for (const Arm& x : kArms)
            if (v == x.name) return &x;
        return nullptr;
    }();
    return a;
}

enum class Step : uint8_t { Arm, Prep, Fire, Read, Settle, Await, Done };
Step     g_step = Step::Arm;
uint64_t g_stepMs = 0;
uint32_t g_ticks = 0;
void*    g_prop = nullptr;    // CLIENT: the copy the arm acts on, or the held item
uint32_t g_made0 = 0, g_sent0 = 0, g_applied0 = 0, g_dissolved0 = 0, g_grenades0 = 0;
unsigned long long g_trips0 = 0;
std::string g_said;         // CLIENT: the exit line's rest, held while the grenades settle
bool        g_isHost = false;  // this peer hosted the run

void Next(Step s) {
    g_step = s;
    g_stepMs = ::GetTickCount64();
    g_ticks = 0;
}
bool Expired() { return ::GetTickCount64() - g_stepMs > kBoundMs; }

void HostEnds(RV::Outcome o, const std::string& why) {
    UE_LOGI("%shost %s: %s", kHead, o == RV::Outcome::Pass ? "PASS" : o == RV::Outcome::Fail ? "FAIL" : "INVALID", why.c_str());
    RV::Say(kVerdict, o, "%s", why.c_str());
    Next(Step::Done);
}

void ClientSays(const std::string& what) {
    UE_LOGI("%sclient: %s", kHead, what.c_str());
    DC::Say(std::string(kHead) + "c1 " + what);
}
void ClientQuits(const std::string& why) {
    ClientSays("done invalid " + why);
    coop::dev::drill_hand::TakeIntoHandNow(L"None", nullptr);
    Next(Step::Done);
}

bool IsReal(void* o) { return o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__"); }

uint32_t CountLive(const wchar_t* cls) {
    uint32_t n = 0;
    if (cls)
        for (void* o : R::FindObjectsByClass(cls))
            if (IsReal(o)) ++n;
    return n;
}

// The nearest live actor of `cls` within kNearCm of `at`, or null.
void* NearestOf(const wchar_t* cls, const ue_wrap::FVector& at) {
    void* best = nullptr;
    float bestD = kNearCm * kNearCm;
    for (void* o : R::FindObjectsByClass(cls)) {
        ue_wrap::FVector p{};
        if (!IsReal(o) || !E::TryGetActorLocation(o, p)) continue;
        const float x = p.X - at.X, y = p.Y - at.Y, z = p.Z - at.Z, d = x * x + y * y + z * z;
        if (d < bestD) { bestD = d; best = o; }
    }
    return best;
}

uint32_t Applied() {
    const XS::Counters c = XS::GetCounters();
    return c.applied[0] + c.applied[1] + c.applied[2];
}

bool WriteBoolField(void* obj, const wchar_t* name, bool value) {
    int32_t off = -1;
    uint8_t mask = 0;
    if (!obj || !R::FindBoolProperty(R::ClassOf(obj), name, off, mask)) return false;
    uint8_t* b = static_cast<uint8_t*>(obj) + off;
    *b = value ? static_cast<uint8_t>(*b | mask) : static_cast<uint8_t>(*b & ~mask);
    return true;
}

// Any blackScreen_C on the viewport here.
bool BlackScreenUp() {
    for (void* w : R::FindObjectsByClass(L"blackScreen_C")) {
        if (!IsReal(w)) continue;
        ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(w), L"IsInViewport"));
        if (f.valid() && ue_wrap::Call(w, f) && f.Get<bool>(L"ReturnValue")) return true;
    }
    return false;
}

void* HeldOf(void* me, const wchar_t* cls) {
    E::MainPlayerGrabState gs{};
    if (!E::ReadMainPlayerGrabState(me, gs)) return nullptr;
    void* h = gs.holdingActor;
    return h && R::IsLive(h) && R::NameEquals(R::NameOf(R::ClassOf(h)), cls) ? h : nullptr;
}

// The arm's item into the hand: each list_props name holding the needle is tried until the hand holds the class.
void* TakeArmItem(void* me, const Arm* a) {
    std::vector<std::wstring> names;
    if (!ue_wrap::prop_gather::ListNames(names)) return nullptr;
    for (const std::wstring& n : names) {
        std::wstring low = n;
        for (wchar_t& c : low) c = static_cast<wchar_t>(std::towlower(c));
        if (low.find(a->needle) == std::wstring::npos) continue;
        coop::dev::drill_hand::TakeIntoHandNow(n.c_str(), a->cls);
        if (void* h = HeldOf(me, a->cls)) {
            UE_LOGI("%sclient: the hand holds %ls (row %ls)", kHead, a->cls, n.c_str());
            return h;
        }
    }
    return nullptr;
}

// ---- HOST ----

void HostTick(coop::net::Session* s, const Arm* a) {
    switch (g_step) {
    case Step::Arm: {
        if (!coop::host_world_settle::Settled() || !s->IsSlotWorldReady(1)) return;
        if (!DC::SeenHas(std::string(kHead) + "c1 ready")) return;
        if (g_stepMs == 0) g_stepMs = ::GetTickCount64();  // the bound runs from the client's ready
        // The client's puppet placed by its first pose: a held blast's ask is measured from it, and a prop dropped by it.
        coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(1);
        if (!rp || !rp->valid() || !rp->HasPose()) {
            if (Expired()) HostEnds(RV::Outcome::Invalid, "the host's puppet of slot 1 never took a pose");
            return;
        }
        g_made0 = XS::PropRequestsMade();
        g_grenades0 = CountLive(a->grenade);
        g_trips0 = RET::TravelsCancelled();
        if (a->kind == Kind::Host) {
            ue_wrap::FVector at{};
            if (!E::TryGetActorLocation(rp->GetActor(), at)) {
                HostEnds(RV::Outcome::Invalid, "the host has no puppet of slot 1");
                return;
            }
            at.X += 150.f;
            at.Z += 50.f;
            g_prop = ue_wrap::item_spawn::Spawn(a->cls, at);
            UE_LOGI("%shost: %ls spawned by slot 1 (%d)", kHead, a->cls, g_prop ? 1 : 0);
            if (!g_prop) { HostEnds(RV::Outcome::Invalid, "the arm's prop did not spawn"); return; }
        }
        DC::Say(std::string(kHead) + "host armed");  // the client acts after the counts, never ahead of them
        Next(Step::Await);
        return;
    }
    case Step::Await: {
        const unsigned long long hostTrips = RET::TravelsCancelled() - g_trips0;
        if (a->trip && hostTrips != 0) {
            HostEnds(RV::Outcome::Fail, std::string(a->name) + ": the host refused a trip of its own; the use ran here");
            return;
        }
        if (!s->IsSlotWorldReady(1)) {
            HostEnds(RV::Outcome::Fail, std::string(a->name) + ": slot 1 left the world");
            return;
        }
        std::string rest;
        if (DC::SeenRestOf(std::string(kHead) + "c1 exit ", &rest)) {
            char why[320];
            if (a->trip) {
                const bool ok = rest == "refused=1 black=0";
                std::snprintf(why, sizeof(why), "%s: slot 1 said %s; the host refused %llu", a->name, rest.c_str(), hostTrips);
                HostEnds(ok ? RV::Outcome::Pass : RV::Outcome::Fail, why);
                return;
            }
            const uint32_t made = XS::PropRequestsMade() - g_made0;
            const uint32_t left = CountLive(a->grenade) - g_grenades0;
            const bool ok = made == 1 && rest.find("applied=0") == std::string::npos && rest.find("left=0") != std::string::npos &&
                            left == 0;
            std::snprintf(why, sizeof(why), "%s: the host made %u blast(s), holds %u more grenade(s); slot 1 said %s", a->name,
                          made, left, rest.c_str());
            HostEnds(ok ? RV::Outcome::Pass : RV::Outcome::Fail, why);
        } else if (DC::SeenRestOf(std::string(kHead) + "c1 done ", &rest)) {
            HostEnds(RV::Outcome::Invalid, "client: " + rest);
        } else if (Expired()) {
            HostEnds(RV::Outcome::Invalid, "the client never said what its use did");
        }
        return;
    }
    default:
        return;
    }
}

// ---- CLIENT ----

bool Fire(void* me, const Arm* a) {
    ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(g_prop), a->fn));
    if (!f.valid()) return false;
    if (a->grenade) {
        // The launcher's fire body aims by its player's camera, the field its LMB use writes.
        const int32_t off = R::FindPropertyOffset(R::ClassOf(g_prop), L"player");
        if (off < 0) return false;
        *reinterpret_cast<void**>(static_cast<uint8_t*>(g_prop) + off) = me;
    } else if (a->trip) {
        // The biotoilet's use (action 4, past its ready flag) takes the player; the shake's audio end takes nothing.
        if (a->cls == kArms[4].cls &&
            !(WriteBoolField(g_prop, L"NewVar_0_0", true) && f.Set<void*>(L"player", me) && f.Set<uint8_t>(L"action", 4)))
            return false;
    } else if (a->kind == Kind::Hand) {
        if (!f.Set<void*>(L"player", me)) return false;
    } else {
        // The fork: the nearest socket, powered on this machine, is what its sphere met.
        ue_wrap::FVector at{};
        E::TryGetActorLocation(g_prop, at);
        void* sock = nullptr;
        float best = 1e18f;
        for (void* o : R::FindObjectsByClass(L"cordsocket_C")) {
            ue_wrap::FVector p{};
            if (!IsReal(o) || !E::TryGetActorLocation(o, p)) continue;
            const float x = p.X - at.X, y = p.Y - at.Y, z = p.Z - at.Z, d = x * x + y * y + z * z;
            if (d < best) { best = d; sock = o; }
        }
        if (!sock || !WriteBoolField(sock, L"powered", true) || !f.Set<void*>(L"OtherActor", sock)) return false;
    }
    return ue_wrap::Call(g_prop, f);
}

void ClientTick(const Arm* a) {
    void* const me = coop::players::Registry::Get().Local();
    switch (g_step) {
    case Step::Arm:
        if (!coop::net_pump::HasAnnouncedWorldReady() || !me || coop::world_load_episode::InReconcileWindow()) return;
        ClientSays("ready");
        Next(Step::Prep);
        return;
    case Step::Prep: {
        if (!DC::SeenHas(std::string(kHead) + "host armed")) {
            if (Expired()) ClientQuits("the host never armed");
            return;
        }
        if (a->kind == Kind::Hand) {
            g_prop = TakeArmItem(me, a);
            if (!g_prop) { ClientQuits("the hand never held the arm's item"); return; }
        } else {
            ue_wrap::FVector at{};
            E::TryGetActorLocation(me, at);
            g_prop = NearestOf(a->cls, at);
            if (!g_prop) {
                if (Expired()) ClientQuits("no copy of the host's prop came");
                return;
            }
        }
        WriteBoolField(me, L"startInvinc", true);  // the blast by the player leaves it standing
        Next(Step::Fire);
        return;
    }
    case Step::Fire: {
        if (++g_ticks < 3) return;  // the hand's take settled
        g_sent0 = XS::PropRequestsMade();
        g_applied0 = Applied();
        g_dissolved0 = XS::GetCounters().dissolved;
        g_grenades0 = CountLive(a->grenade);
        g_trips0 = RET::TravelsCancelled();
        const bool ran = R::IsLive(g_prop) && Fire(me, a);
        UE_LOGI("%sclient: %ls.%ls ran=%d", kHead, a->cls, a->fn, ran ? 1 : 0);
        if (!ran) { ClientQuits("the arm's function did not run"); return; }
        Next(Step::Read);
        return;
    }
    case Step::Read: {
        if (a->trip) {
            if (RET::TravelsCancelled() == g_trips0) {
                if (Expired()) ClientQuits("no trip came to the travel seam");
                return;
            }
            Next(Step::Settle);
            return;
        }
        const uint32_t sent = XS::PropRequestsMade() - g_sent0, applied = Applied() - g_applied0;
        const uint32_t dissolved = XS::GetCounters().dissolved - g_dissolved0;
        char line[160];
        std::snprintf(line, sizeof(line), "sent=%u applied=%u dissolved=%u", sent, applied, dissolved);
        if (sent >= 1 && applied >= 1) {
            g_said = line;
            Next(Step::Settle);
        } else if (sent == 0 && dissolved >= 1) {
            // Thrown away here, never asked: the host has nothing to make.
            ClientSays(std::string("exit ") + line + " left=" + std::to_string(CountLive(a->grenade) - g_grenades0));
            Next(Step::Done);
        } else if (Expired()) {
            ClientQuits(std::string("the blast never came: ") + line);
        }
        return;
    }
    case Step::Settle: {
        if (++g_ticks < (a->trip ? kSettleTicks : (a->grenade ? kGoneTicks : 3u))) return;
        if (a->trip) {
            ClientSays("exit refused=" + std::to_string(RET::TravelsCancelled() - g_trips0) +
                       " black=" + (BlackScreenUp() ? "1" : "0"));
        } else {
            ClientSays("exit " + g_said + " left=" + std::to_string(CountLive(a->grenade) - g_grenades0));
        }
        WriteBoolField(me, L"startInvinc", false);
        if (a->kind == Kind::Hand) coop::dev::drill_hand::TakeIntoHandNow(L"None", nullptr);
        Next(Step::Done);
        return;
    }
    default:
        return;
    }
}

}  // namespace

void Tick(coop::net::Session* s) {
    const Arm* const a = TheArm();
    if (!a || !s || !s->running() || g_step == Step::Done) return;
    // The host ticks with no peer left too: a client that travelled out of the world is its verdict.
    g_isHost = s->role() == coop::net::Role::Host;
    if (g_isHost) HostTick(s, a);
    else if (s->connected()) ClientTick(a);
}

void OnDisconnect() {
    // A trip arm's client that travelled out of the world: its leave is the verdict, said as it happens.
    if (g_isHost && g_step == Step::Await && TheArm() && TheArm()->trip)
        HostEnds(RV::Outcome::Fail, std::string(TheArm()->name) + ": slot 1 left the world during its use");
    if (g_step == Step::Done) return;
    g_step = Step::Arm;
    g_stepMs = 0;
    g_ticks = 0;
    g_prop = nullptr;
    g_said.clear();
}

}  // namespace coop::dev::held_blast_drill
