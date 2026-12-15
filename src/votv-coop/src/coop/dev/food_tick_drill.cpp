// coop/dev/food_tick_drill.cpp -- see coop/dev/food_tick_drill.h.

#include "coop/dev/food_tick_drill.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/dev/drill_chat.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"
#include "coop/props/food_tick_gate.h"
#include "coop/session/host_world_settle.h"
#include "coop/session/net_pump.h"
#include "coop/session/rig_verdict.h"
#include "coop/session/world_load_episode.h"

#include "ue_wrap/actors/item_spawn.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/engine/engine.h"

#include <windows.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

namespace coop::dev::food_tick_drill {
namespace {

namespace R  = ue_wrap::reflection;
namespace E  = ue_wrap::engine;
namespace DC = coop::dev::drill_chat;
namespace RV = coop::rig_verdict;
namespace FT = coop::food_tick_gate;
using ue_wrap::FVector;

constexpr const char*    kVerdict = "food-tick";
constexpr const char*    kHead    = "[FOOD-TICK] ";
constexpr const wchar_t* kClasses[] = {L"prop_cookingFood_C", L"prop_fish_C", L"prop_food_coffeeCup_C"};
constexpr int      kN          = 3;
constexpr uint64_t kBoundMs    = 90000;  // any step to its event; past it the run says INVALID
constexpr uint32_t kSeenTicks  = 60;     // the copies to the first count: their tick is on
constexpr uint32_t kCountTicks = 120;    // one copy's count

enum class Step : uint8_t { Arm, Prep, Count, Await, Done };
Step     g_step = Step::Arm;
uint64_t g_stepMs = 0;
uint32_t g_ticks = 0;
int      g_at = 0;
void*    g_copy[kN] = {};
uint64_t g_refused[kN] = {}, g_ran[kN] = {};

void Next(Step s) {
    g_step = s;
    g_stepMs = ::GetTickCount64();
    g_ticks = 0;
}
bool Expired() { return ::GetTickCount64() - g_stepMs > kBoundMs; }
bool At(void* o, FVector& out) { return o && R::IsLive(o) && E::TryGetActorLocation(o, out); }

void HostEnds(RV::Outcome o, const std::string& why) {
    UE_LOGI("%shost %s: %s", kHead, o == RV::Outcome::Pass ? "PASS" : o == RV::Outcome::Fail ? "FAIL" : "INVALID", why.c_str());
    RV::Say(kVerdict, o, "%s", why.c_str());
    Next(Step::Done);
}
void ClientSays(const std::string& what) {
    UE_LOGI("%sclient: %s", kHead, what.c_str());
    DC::Say(std::string(kHead) + "c1 " + what);
}

void HostTick(coop::net::Session* s) {
    if (g_step == Step::Arm) {
        if (!coop::host_world_settle::Settled() || !s->IsSlotWorldReady(1)) return;
        if (!DC::SeenHas(std::string(kHead) + "c1 ready")) return;
        if (g_stepMs == 0) g_stepMs = ::GetTickCount64();  // the bound runs from the client's ready
        coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(1);
        FVector at{};
        if (!rp || !rp->valid() || !rp->HasPose() || !At(rp->GetActor(), at)) {
            if (Expired()) HostEnds(RV::Outcome::Invalid, "the host's puppet of slot 1 never took a pose");
            return;
        }
        const FVector f = E::GetActorForwardVector(rp->GetActor());
        int laid = 0;
        for (int i = 0; i < kN; ++i) {
            const float side = 60.f * static_cast<float>(i - 1);
            laid += ue_wrap::item_spawn::Spawn(kClasses[i], FVector{at.X + f.X * 150.f - f.Y * side, at.Y + f.Y * 150.f + f.X * side,
                                                                    at.Z + 20.f})
                        ? 1
                        : 0;
        }
        UE_LOGI("%shost: laid %d of %d foods before slot 1", kHead, laid, kN);
        if (laid != kN) { HostEnds(RV::Outcome::Invalid, "a food did not spawn"); return; }
        DC::Say(std::string(kHead) + "host armed");
        Next(Step::Await);
        return;
    }
    if (g_step != Step::Await) return;
    std::string rest;
    if (DC::SeenRestOf(std::string(kHead) + "c1 exit ", &rest)) {
        unsigned long long r[kN] = {}, n[kN] = {};
        const bool read = std::sscanf(rest.c_str(), "refused=%llu,%llu,%llu ran=%llu,%llu,%llu", &r[0], &r[1], &r[2], &n[0], &n[1],
                                      &n[2]) == 6;
        bool ok = read;
        for (int i = 0; i < kN; ++i) ok = ok && r[i] > 0 && n[i] == 0;
        HostEnds(ok ? RV::Outcome::Pass : RV::Outcome::Fail, "the client's copies (cooking food, fish, coffee cup): " + rest);
    } else if (DC::SeenRestOf(std::string(kHead) + "c1 done ", &rest)) {
        HostEnds(RV::Outcome::Invalid, "client: " + rest);
    } else if (Expired()) {
        HostEnds(RV::Outcome::Invalid, "the client never counted its copies");
    }
}

void ClientTick() {
    void* const me = coop::players::Registry::Get().Local();
    switch (g_step) {
    case Step::Arm:
        if (!coop::net_pump::HasAnnouncedWorldReady() || !me || coop::world_load_episode::InReconcileWindow()) return;
        ClientSays("ready");
        Next(Step::Prep);
        return;
    case Step::Prep: {
        if (!DC::SeenHas(std::string(kHead) + "host armed")) {
            if (Expired()) { ClientSays("done invalid the host never armed"); Next(Step::Done); }
            return;
        }
        FVector at{};
        At(me, at);
        bool all = true;
        for (int i = 0; i < kN; ++i) {
            float best = 800.f;
            for (void* o : R::FindObjectsByClass(kClasses[i])) {
                FVector p{};
                if (!At(o, p) || R::NameStartsWith(R::NameOf(o), L"Default__") || !R::NameEquals(R::NameOf(R::ClassOf(o)), kClasses[i]))
                    continue;
                const float d = std::sqrt((p.X - at.X) * (p.X - at.X) + (p.Y - at.Y) * (p.Y - at.Y));
                if (d < best) { best = d; g_copy[i] = o; }
            }
            all = all && g_copy[i];
        }
        if (!all) {
            if (Expired()) { ClientSays("done invalid a food's copy never came"); Next(Step::Done); }
            return;
        }
        if (++g_ticks < kSeenTicks) return;
        g_at = 0;
        FT::CountRefusalsOf(g_copy[0]);
        Next(Step::Count);
        return;
    }
    case Step::Count:
        if (++g_ticks < kCountTicks) return;
        g_refused[g_at] = FT::RefusalsOfCounted();
        g_ran[g_at] = FT::RanOfCounted();
        if (++g_at < kN) {
            FT::CountRefusalsOf(R::IsLive(g_copy[g_at]) ? g_copy[g_at] : nullptr);
            g_ticks = 0;
            return;
        }
        FT::CountRefusalsOf(nullptr);
        {
            char line[160];
            std::snprintf(line, sizeof(line), "exit refused=%llu,%llu,%llu ran=%llu,%llu,%llu",
                          static_cast<unsigned long long>(g_refused[0]), static_cast<unsigned long long>(g_refused[1]),
                          static_cast<unsigned long long>(g_refused[2]), static_cast<unsigned long long>(g_ran[0]),
                          static_cast<unsigned long long>(g_ran[1]), static_cast<unsigned long long>(g_ran[2]));
            ClientSays(line);
        }
        Next(Step::Done);
        return;
    default:
        return;
    }
}

}  // namespace

void Tick(coop::net::Session* s) {
    static const bool on = coop::config::ResolveFlag(::coop::config_registry::rows::food_tick_drill);
    if (!on || !s || !s->running() || !s->connected() || g_step == Step::Done) return;
    if (s->role() == coop::net::Role::Host) HostTick(s);
    else if (coop::players::Registry::Get().LocalPeerId() == 1) ClientTick();
}

void OnDisconnect() {
    if (g_step == Step::Done) return;
    g_step = Step::Arm;
    g_stepMs = 0;
    g_ticks = 0;
    g_at = 0;
    for (int i = 0; i < kN; ++i) {
        g_copy[i] = nullptr;
        g_refused[i] = g_ran[i] = 0;
    }
}

}  // namespace coop::dev::food_tick_drill
