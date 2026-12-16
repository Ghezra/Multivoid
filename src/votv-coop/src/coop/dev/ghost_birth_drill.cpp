// coop/dev/ghost_birth_drill.cpp -- see coop/dev/ghost_birth_drill.h.

#include "coop/dev/ghost_birth_drill.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/dev/drill_chat.h"
#include "coop/dev/prop_birth_key_probe.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/props/prop_drop_intent.h"
#include "coop/session/host_world_settle.h"
#include "coop/session/net_pump.h"
#include "coop/session/rig_verdict.h"
#include "coop/session/world_load_episode.h"
#include "coop/world/event_box_authority.h"

#include "ue_wrap/actors/item_spawn.h"
#include "ue_wrap/actors/prop_flags.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_component.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"

#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <string>

namespace coop::dev::ghost_birth_drill {
namespace {

namespace R  = ue_wrap::reflection;
namespace DC = coop::dev::drill_chat;
namespace DI = coop::prop_drop_intent;
namespace PB = coop::dev::prop_birth_key_probe;
namespace RV = coop::rig_verdict;

constexpr const char* kVerdict = "ghost-birth";
constexpr const char* kHead    = "[GHOST-BIRTH] ";
constexpr uint64_t    kBoundMs = 90000;   // any step to its event; past it the run says INVALID

// One trigger: what the client does, in steps a tick apart, and the class the drain must decide. A staged arm's trigger
// is the host's: it drops a `source` prop into the level's `box`, and both machines' boxes see their own copy arrive.
// A client-fired arm names its `maker` (the level's own, or one made at the player when `spawn`) and the maker's `fn`,
// called with no arguments or, when `withOwner`, with (owner = the player, index 0) as a trigger runs.
struct Arm {
    const char*    name;
    const wchar_t* cls;
    const wchar_t* box       = nullptr;
    const wchar_t* source    = nullptr;
    const wchar_t* maker     = nullptr;
    const wchar_t* fn        = nullptr;
    bool           spawn     = false;
    bool           withOwner = false;
    const char*    refuse    = nullptr;   // the refusal a client's call must meet (event_box_authority); the host fires its own
    bool           roach     = false;     // the call is tryCrush on the maker's first roach (loc, object = its component)
    bool           forest    = false;     // the maker's tick, rolled until it drops something (pineconeSpawner_C)
};
// What the forest's drop can be: the drain's verdict is read off whichever of them was born.
constexpr const wchar_t* kForest[] = {L"prop_food_pinecone_C", L"prop_stick_C", L"prop_C", L"prop_crystal_C",
                                      L"prop_crystal_explode_C"};
constexpr Arm kArms[] = {
    {"cig", L"prop_boof_C", nullptr, nullptr, L"cig_boof_C", L"dropped", true, false},
    {"rune", L"prop_rune_0_C", L"airRuneBox_C", L"prop_rock_C"},
    {"waterrune", L"prop_rune_3_C", L"waterRuneTrigger_C", L"prop_rock_C"},
    {"tpchamber", L"prop_teleportChamber_C", nullptr, nullptr, L"trigger_tpChamberSpawn_C", L"runTrigger", false, true,
     "tpChamberSpawn.runTrigger"},
    {"tpchamber_red", L"prop_teleportChamber_C", nullptr, nullptr, L"trigger_tpChamberSpawn_C", L"runTrigger", false, true,
     "tpChamberSpawn.runTrigger"},
    {"poo", L"prop_poo_Child_C", nullptr, nullptr, L"effect_poo_C",
     L"BndEvt__effect_poo_Audio_K2Node_ComponentBoundEvent_0_OnAudioFinished__DelegateSignature", true, false},
    {"poo_red", L"prop_poo_Child_C", nullptr, nullptr, L"effect_poo_C",
     L"BndEvt__effect_poo_Audio_K2Node_ComponentBoundEvent_0_OnAudioFinished__DelegateSignature", true, false},
    // roach: a roach crushed on the client's own copy of the infestation leaves its husk (roach_red leaves it out).
    {"roach", L"prop_deadRoach_C", nullptr, nullptr, L"cockroachMaster_C", L"tryCrush", false, false, nullptr, true},
    {"roach_red", L"prop_deadRoach_C", nullptr, nullptr, L"cockroachMaster_C", L"tryCrush", false, false, nullptr, true},
    // pinecone: the forest's drop by the client's own camera (pinecone_red leaves its admission out).
    {"pinecone", L"prop_food_pinecone_C", nullptr, nullptr, L"pineconeSpawner_C", L"ReceiveTick", false, false, nullptr, false,
     true},
    {"pinecone_red", L"prop_food_pinecone_C", nullptr, nullptr, L"pineconeSpawner_C", L"ReceiveTick", false, false, nullptr,
     false, true},
};
constexpr float kNearCm   = 2000.f;   // a rune or rock this close to the box is the run's
constexpr float kAboveCm  = 600.f;    // the rock waits this far above the box, out of its overlap

const Arm* TheArm() {
    static const Arm* const a = [] () -> const Arm* {
        const std::string v = coop::config::ResolveString(::coop::config_registry::rows::ghost_birth_drill);
        for (const Arm& x : kArms)
            if (v == x.name) return &x;
        return nullptr;
    }();
    return a;
}

enum class Step : uint8_t { Arm, Prep, Fire, Read, Await, Done };
Step     g_step = Step::Arm;
uint64_t g_stepMs = 0;
uint64_t g_mark = 0;
uint32_t g_accepted = 0;   // HOST: the arm's class born from slot 1 since the client was ready
bool     g_subscribed = false;
bool     g_counting = false;

void Next(Step s) {
    g_step = s;
    g_stepMs = ::GetTickCount64();
}
bool Expired() { return ::GetTickCount64() - g_stepMs > kBoundMs; }

void OnBirthAccepted(uint8_t slot, DI::BirthSource /*source*/, const std::wstring& /*key*/, const std::wstring& cls,
                     void* /*actor*/) {
    const Arm* a = TheArm();
    if (g_counting && a && slot == 1 && _wcsicmp(cls.c_str(), a->cls) == 0) ++g_accepted;
}

void HostEnds(RV::Outcome o, const std::string& why) {
    UE_LOGI("%shost %s: %s", kHead, o == RV::Outcome::Pass ? "PASS" : o == RV::Outcome::Fail ? "FAIL" : "INVALID", why.c_str());
    RV::Say(kVerdict, o, "%s", why.c_str());
    Next(Step::Done);
}

void ClientSays(const std::string& what) {
    UE_LOGI("%sclient: %s", kHead, what.c_str());
    DC::Say(std::string(kHead) + "c1 " + what);
}

// The first live actor of `cls` this machine holds, or null.
void* FirstOf(const wchar_t* cls) {
    for (void* o : R::FindObjectsByClass(cls))
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) return o;
    return nullptr;
}

float Dist2(const ue_wrap::FVector& a, const ue_wrap::FVector& b) {
    const float x = a.X - b.X, y = a.Y - b.Y, z = a.Z - b.Z;
    return x * x + y * y + z * z;
}

// The live actors of `cls` on this machine.
uint32_t CountLive(const wchar_t* cls) {
    uint32_t n = 0;
    for (void* o : R::FindObjectsByClass(cls))
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) ++n;
    return n;
}

// The live actors of `cls` within kNearCm of `at`; the first of them in `first` when asked.
uint32_t CountNear(const wchar_t* cls, const ue_wrap::FVector& at, void** first = nullptr) {
    uint32_t n = 0;
    for (void* o : R::FindObjectsByClass(cls)) {
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__")) continue;
        ue_wrap::FVector p{};
        if (!ue_wrap::engine::TryGetActorLocation(o, p) || Dist2(p, at) > kNearCm * kNearCm) continue;
        if (first && n == 0) *first = o;
        ++n;
    }
    return n;
}

bool BoxAt(const Arm* a, ue_wrap::FVector& at) {
    void* const box = FirstOf(a->box);
    return box && ue_wrap::engine::TryGetActorLocation(box, at);
}


// A staged arm. HOST: a frozen rock above the box once the client is ready; unfrozen once the client holds its copy, it
// falls in and the host's box makes the rune. The client says what its drain did and how many runes it holds by the
// box: PASS when the host converted, the client's drain never let a local rune out and it holds one rune (the host's).
ue_wrap::FVector g_box{};
void*            g_rock = nullptr;
uint32_t         g_runes0 = 0;   // the arm's runes by the box when the run began, on this machine
uint32_t         g_ticks = 0;
uint64_t         g_refused0 = 0;

void PinRock(void* /*ctx*/, void* actor) { ue_wrap::prop::WriteFrozen(actor, true); }

void HostStaged(coop::net::Session* s, const Arm* a) {
    switch (g_step) {
    case Step::Arm: {
        if (!coop::host_world_settle::Settled() || !s->IsSlotWorldReady(1)) return;
        if (!DC::SeenHas(std::string(kHead) + "c1 ready")) return;
        if (!BoxAt(a, g_box)) { HostEnds(RV::Outcome::Invalid, "the host has no box of the arm"); return; }
        g_runes0 = CountNear(a->cls, g_box);
        ue_wrap::FVector at = g_box;
        at.Z += kAboveCm;
        g_rock = ue_wrap::item_spawn::Spawn(a->source, at, &PinRock, nullptr);
        if (!g_rock) { HostEnds(RV::Outcome::Invalid, "the rock did not spawn"); return; }
        UE_LOGI("%shost: a frozen rock above the box at (%.0f,%.0f,%.0f), %u rune(s) by it", kHead, g_box.X, g_box.Y, g_box.Z,
                g_runes0);
        Next(Step::Prep);
        return;
    }
    case Step::Prep:
        if (!R::IsLive(g_rock)) { HostEnds(RV::Outcome::Invalid, "the rock left before the client held it"); return; }
        if (!DC::SeenHas(std::string(kHead) + "c1 rock seen")) {
            if (Expired()) HostEnds(RV::Outcome::Invalid, "the client never held a copy of the rock");
            return;
        }
        UE_LOGI("%shost: the rock unfrozen (%d)", kHead, ue_wrap::prop::CallAwakeUnfreeze(g_rock) ? 1 : 0);
        Next(Step::Fire);
        return;
    case Step::Fire:
        if (R::IsLive(g_rock)) {
            if (Expired()) HostEnds(RV::Outcome::Invalid, "the host's box never took the rock");
            return;
        }
        UE_LOGI("%shost: the box took the rock, %u rune(s) by it", kHead, CountNear(a->cls, g_box));
        DC::Say(std::string(kHead) + "host converted");
        Next(Step::Await);
        return;
    case Step::Await: {
        std::string rest;
        if (DC::SeenRestOf(std::string(kHead) + "c1 exit ", &rest)) {
            const uint32_t hostNew = CountNear(a->cls, g_box) - g_runes0;
            const bool ghost = rest.find("not-a-place-nor-whitelisted-birth") != std::string::npos;
            const bool one = rest.find("runes=1") != std::string::npos;
            char why[240];
            std::snprintf(why, sizeof(why), "%s: the host made %u rune(s); slot 1 said %s", a->name, hostNew, rest.c_str());
            HostEnds(hostNew == 1 && !ghost && one ? RV::Outcome::Pass : RV::Outcome::Fail, why);
        } else if (DC::SeenRestOf(std::string(kHead) + "c1 done ", &rest)) {
            HostEnds(RV::Outcome::Invalid, "client: " + rest);
        } else if (Expired()) {
            HostEnds(RV::Outcome::Invalid, "the client never said what its box did");
        }
        return;
    }
    default:
        return;
    }
}

void ClientStaged(const Arm* a) {
    switch (g_step) {
    case Step::Arm:
        if (!coop::net_pump::HasAnnouncedWorldReady() || coop::world_load_episode::InReconcileWindow()) return;
        if (!PB::IsEnabled()) { ClientSays("done invalid prop_birth_key_probe is off on the client"); Next(Step::Done); return; }
        if (!BoxAt(a, g_box)) { ClientSays("done invalid the client has no box of the arm"); Next(Step::Done); return; }
        g_runes0 = CountNear(a->cls, g_box);
        g_mark = PB::EnqueueMark();
        ClientSays("ready");
        Next(Step::Prep);
        return;
    case Step::Prep:
        if (CountNear(a->source, g_box, &g_rock) == 0) {
            if (Expired()) { ClientSays("done invalid no copy of the rock came"); Next(Step::Done); }
            return;
        }
        ClientSays("rock seen");
        Next(Step::Fire);
        return;
    case Step::Fire:
        // The host's conversion said and this machine's rock copy gone: two more ticks let the drain decide any
        // local birth the box made.
        if (!DC::SeenHas(std::string(kHead) + "host converted") || R::IsLive(g_rock)) {
            if (Expired()) { ClientSays("done invalid the rock never left the client"); Next(Step::Done); }
            return;
        }
        if (++g_ticks < 3) return;
        Next(Step::Read);
        return;
    case Step::Read: {
        const uint32_t n = CountNear(a->cls, g_box) - g_runes0;
        if (n == 0) {
            if (Expired()) { ClientSays("done invalid no rune came to the client"); Next(Step::Done); }
            return;
        }
        const std::string exit = PB::ExitSince(a->cls, g_mark);
        ClientSays("exit " + (exit.empty() ? std::string("none") : exit) + " runes=" + std::to_string(n));
        Next(Step::Done);
        return;
    }
    default:
        return;
    }
}

void HostTick(coop::net::Session* s) {
    if (!g_subscribed) g_subscribed = DI::SubscribeBirthAccepted(&OnBirthAccepted);
    if (TheArm()->box) { HostStaged(s, TheArm()); return; }
    switch (g_step) {
    case Step::Arm:
        if (!coop::host_world_settle::Settled() || !s->IsSlotWorldReady(1)) return;
        if (!DC::SeenHas(std::string(kHead) + "c1 ready")) return;
        g_accepted = 0;
        g_counting = true;
        g_runes0 = CountLive(TheArm()->cls);
        if (TheArm()->roach) {
            // Roaches to crush: the host's infestation summons a few, and its snapshot carries them to the client.
            void* const m = FirstOf(TheArm()->maker);
            int ran = 0;
            for (int i = 0; i < 6 && m; ++i) {
                ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(m), L"summonRoach"));
                ran += f.valid() && ue_wrap::Call(m, f) ? 1 : 0;
            }
            UE_LOGI("%shost: its infestation summoned %d roach(es)", kHead, ran);
        }
        DC::Say(std::string(kHead) + "host armed");   // the client fires after the count, never ahead of it
        if (TheArm()->refuse) {
            void* const m = FirstOf(TheArm()->maker);
            ue_wrap::ParamFrame f(m ? R::FindDispatchFunctionCached(R::ClassOf(m), TheArm()->fn) : nullptr);
            void* const self = coop::players::Registry::Get().Local();
            const bool ran = f.valid() && f.Set<void*>(L"owner", self) && f.Set<int32_t>(L"index", 0) && ue_wrap::Call(m, f);
            UE_LOGI("%shost: its own %ls.%ls ran=%d", kHead, TheArm()->maker, TheArm()->fn, ran ? 1 : 0);
        }
        Next(Step::Await);
        return;
    case Step::Await: {
        std::string rest;
        if (DC::SeenRestOf(std::string(kHead) + "c1 exit ", &rest)) {
            // The client's intent rode the lane ahead of its line: the host's count is final here.
            const bool ghost = rest.rfind("not-a-place-nor-whitelisted-birth", 0) == 0;
            // The forest's drop may be any of its classes: the drain's verdict alone decides it.
            if (TheArm()->forest) {
                HostEnds(!ghost ? RV::Outcome::Pass : RV::Outcome::Fail, std::string(TheArm()->name) + ": slot 1's drain said " + rest);
                return;
            }
            if (TheArm()->refuse) {
                const bool one = rest == "refused copies=1" && FirstOf(TheArm()->cls) != nullptr;
                HostEnds(one ? RV::Outcome::Pass : RV::Outcome::Fail,
                         std::string(TheArm()->name) + ": slot 1 said " + rest + "; the host holds its own");
                return;
            }
            // A drop-intent place spawns the host's copy without the birth-accepted event: the host's count says it too.
            const uint32_t made = CountLive(TheArm()->cls) - g_runes0;
            char why[200];
            std::snprintf(why, sizeof(why), "%s: slot 1's drain said %s; the host accepted %u, holds %u more", TheArm()->name,
                          rest.c_str(), g_accepted, made);
            HostEnds(!ghost && (g_accepted >= 1 || made >= 1) ? RV::Outcome::Pass : RV::Outcome::Fail, why);
        } else if (DC::SeenRestOf(std::string(kHead) + "c1 done ", &rest)) {
            HostEnds(RV::Outcome::Invalid, "client: " + rest);
        } else if (Expired()) {
            HostEnds(RV::Outcome::Invalid, "the client never said its drain's verdict");
        }
        return;
    }
    default:
        return;
    }
}

void ClientTick() {
    void* const me = coop::players::Registry::Get().Local();
    const Arm* const a = TheArm();
    if (a->box) { ClientStaged(a); return; }
    switch (g_step) {
    case Step::Arm:
        // Past the join's reconcile window: a birth inside it is the load's churn to the drain, never a ghost.
        if (!coop::net_pump::HasAnnouncedWorldReady() || !me || coop::world_load_episode::InReconcileWindow()) return;
        if (!PB::IsEnabled()) { ClientSays("done invalid prop_birth_key_probe is off on the client"); Next(Step::Done); return; }
        ClientSays("ready");
        Next(Step::Prep);
        return;
    case Step::Prep: {
        if (!DC::SeenHas(std::string(kHead) + "host armed")) {
            if (Expired()) { ClientSays("done invalid the host never armed"); Next(Step::Done); }
            return;
        }
        // The maker: the level's own when it places one, else made at the player as the game makes it.
        void* m = a->spawn ? nullptr : FirstOf(a->maker);
        if (a->spawn) {
            ue_wrap::FVector at{};
            ue_wrap::engine::TryGetActorLocation(me, at);
            m = ue_wrap::item_spawn::Spawn(a->maker, at);
        }
        UE_LOGI("%sclient: the maker %ls (%d)", kHead, a->maker, m ? 1 : 0);
        if (!m) { ClientSays("done invalid the client has no maker of the arm"); Next(Step::Done); return; }
        g_rock = m;
        Next(Step::Fire);
        return;
    }
    case Step::Fire: {
        if (!R::IsLive(g_rock)) { ClientSays("done invalid the maker left before it fired"); Next(Step::Done); return; }
        g_mark = PB::EnqueueMark();
        if (a->refuse) g_refused0 = coop::event_box_authority::ChamberRefusals();
        ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(g_rock), a->fn));
        bool ran = f.valid();
        if (ran && a->withOwner) ran = f.Set<void*>(L"owner", me) && f.Set<int32_t>(L"index", 0);
        if (ran && a->roach) {
            const int32_t off = R::FindPropertyOffset(R::ClassOf(g_rock), L"roaches");
            void** const data = off >= 0 ? *reinterpret_cast<void***>(static_cast<char*>(g_rock) + off) : nullptr;
            const int32_t num = off >= 0 ? *reinterpret_cast<int32_t*>(static_cast<char*>(g_rock) + off + 8) : 0;
            void* const comp = data && num > 0 ? data[0] : nullptr;
            ue_wrap::FVector at{};
            ran = comp && R::IsLive(comp) && ue_wrap::engine::TryGetComponentLocation(comp, at) && f.Set<ue_wrap::FVector>(L"loc", at) &&
                  f.Set<void*>(L"object", comp);
            if (!ran) {
                // The host's summoned roaches come with its next snapshot.
                if (Expired()) { ClientSays("done invalid the client's infestation holds no roach"); Next(Step::Done); }
                return;
            }
        }
        if (ran && a->forest) {
            // Its roll is 1 in 100 and only on wood: rolled within this tick until a birth is enqueued, then read.
            int calls = 0;
            for (; calls < 400 && PB::EnqueueMark() == g_mark; ++calls) {
                ue_wrap::ParamFrame t(R::FindDispatchFunctionCached(R::ClassOf(g_rock), a->fn));
                if (!t.valid() || !t.Set<float>(L"DeltaSeconds", 0.1f) || !ue_wrap::Call(g_rock, t)) break;
            }
            if (PB::EnqueueMark() == g_mark) {
                if (Expired()) { ClientSays("done invalid the forest dropped nothing"); Next(Step::Done); }
                return;
            }
            UE_LOGI("%sclient: the forest dropped after %d more roll(s)", kHead, calls);
            Next(Step::Read);
            return;
        }
        ran = ran && ue_wrap::Call(g_rock, f);
        UE_LOGI("%sclient: %ls.%ls ran=%d", kHead, a->maker, a->fn, ran ? 1 : 0);
        if (!ran && !a->refuse) { ClientSays("done invalid the maker's function did not run"); Next(Step::Done); return; }
        Next(Step::Read);
        return;
    }
    case Step::Read: {
        const std::string exit = PB::ExitSince(a->cls, g_mark);
        if (a->refuse && exit.rfind("not-a-place-nor-whitelisted-birth", 0) != 0) {
            // Refused here: the host's own maker ran, and its birth reaches this machine as a copy.
            const uint64_t refused = coop::event_box_authority::ChamberRefusals() - g_refused0;
            uint32_t copies = 0;
            for (void* o : R::FindObjectsByClass(a->cls))
                if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) ++copies;
            if (refused == 0 || copies == 0) {
                if (Expired()) {
                    ClientSays("done invalid refused=" + std::to_string(refused) + " and no copy of the host's came");
                    Next(Step::Done);
                }
                return;
            }
            ClientSays("exit refused copies=" + std::to_string(copies));
            Next(Step::Done);
            return;
        }
        std::string any = exit;
        if (a->forest)
            for (const wchar_t* c : kForest)
                if (any.empty()) any = PB::ExitSince(c, g_mark);
        if (any.empty()) {
            if (Expired()) { ClientSays("done invalid no birth of the class left the drain"); Next(Step::Done); }
            return;
        }
        ClientSays("exit " + any);
        Next(Step::Done);
        return;
    }
    default:
        return;
    }
}

}  // namespace

void Tick(coop::net::Session* s) {
    if (!TheArm() || !s || !s->running() || !s->connected()) return;
    if (g_step == Step::Done) return;
    if (s->role() == coop::net::Role::Host) HostTick(s);
    else ClientTick();
}

void OnDisconnect() {
    g_step = Step::Arm;
    g_stepMs = 0;
    g_counting = false;
    g_rock = nullptr;
    g_ticks = 0;
}

}  // namespace coop::dev::ghost_birth_drill
