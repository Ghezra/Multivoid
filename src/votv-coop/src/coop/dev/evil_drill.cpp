// coop/dev/evil_drill.cpp -- see coop/dev/evil_drill.h.

#include "coop/dev/evil_drill.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/dev/drill_chat.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/session/host_world_settle.h"
#include "coop/session/net_pump.h"
#include "coop/session/rig_verdict.h"
#include "coop/session/world_load_episode.h"
#include "coop/world/evil_ending_sync.h"

#include "ue_wrap/actors/item_spawn.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/desk/drive_chain.h"
#include "ue_wrap/desk/signal_dynamic.h"
#include "ue_wrap/engine/engine.h"

#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <string>

namespace coop::dev::evil_drill {
namespace {

namespace R  = ue_wrap::reflection;
namespace DC = coop::dev::drill_chat;
namespace RV = coop::rig_verdict;
namespace EV = coop::evil_ending_sync;

constexpr const char* kHead     = "[EVIL] ";
constexpr uint64_t    kBoundMs  = 240000;  // any step to its event (the game over types for most of a minute)
constexpr uint32_t    kLagTicks = 120;     // the host's erase to the client's read

bool Enabled() {
    static const bool on = coop::config::ResolveFlag(::coop::config_registry::rows::evil_drill);
    return on;
}
bool Three() {
    static const bool on = coop::config::ResolveFlag(::coop::config_registry::rows::evil_three);
    return on;
}

enum class Step : uint8_t { Arm, Begin, Erase, Await, Done };
Step     g_step = Step::Arm;
uint64_t g_stepMs = 0;
uint32_t g_ticks = 0;
EV::Counts g_base{};

void Next(Step s) {
    g_step = s;
    g_stepMs = ::GetTickCount64();
    g_ticks = 0;
}
bool Expired() { return ::GetTickCount64() - g_stepMs > kBoundMs; }
void HostEnds(RV::Outcome o, const std::string& why) {
    UE_LOGI("%shost %s: %s", kHead, o == RV::Outcome::Pass ? "PASS" : o == RV::Outcome::Fail ? "FAIL" : "INVALID", why.c_str());
    RV::Say("evil", o, "%s", why.c_str());
    Next(Step::Done);
}
void ClientSays(const std::string& what) {
    const unsigned me = coop::players::Registry::Get().LocalPeerId();
    UE_LOGI("%sclient %u: %s", kHead, me, what.c_str());
    DC::Say(std::string(kHead) + "c" + std::to_string(me) + " " + what);
}

// A client's exit line, judged: it played and finished the ending and holds no evil.
bool ExitClean(const std::string& rest) {
    unsigned played = 0, finished = 0;
    int rows = -1, evils = -1;
    return std::sscanf(rest.c_str(), "played=%u finished=%u rows=%d evils=%d", &played, &finished, &rows, &evils) == 4 &&
           played >= 1 && finished >= 1 && rows == 0 && evils == 0;
}

int LiveEvils() {
    int n = 0;
    for (void* e : R::FindObjectsByClass(L"theEvil_C"))
        if (e && R::IsLive(e) && !R::NameStartsWith(R::NameOf(e), L"Default__")) ++n;
    return n;
}

// A drive holding the evil signal two metres ahead of the host's player, and the Evil with two seconds left.
bool Stage() {
    void* const me = coop::players::Registry::Get().Local();
    ue_wrap::FVector at{};
    if (!me || !ue_wrap::engine::TryGetActorLocation(me, at)) return false;
    const ue_wrap::FVector fwd = ue_wrap::engine::GetActorForwardVector(me);
    void* const drive = ue_wrap::item_spawn::Spawn(L"prop_drive_C", {at.X + fwd.X * 200.f, at.Y + fwd.Y * 200.f, at.Z});
    ue_wrap::signal_dynamic::Row row;
    row.name = L"evil";
    row.signal = L"evil";
    row.object = L"evil";
    row.size = 1.f;
    row.decoded = 1.f;
    row.hasData = true;
    if (!drive || !ue_wrap::drive_chain::WriteDriveRow(drive, row)) return false;
    ue_wrap::drive_chain::CallDriveUpd(drive);
    void* const evil = ue_wrap::item_spawn::Spawn(L"theEvil_C", {0.f, 0.f, 0.f});
    const int32_t timeOff = evil ? R::FindPropertyOffset(R::ClassOf(evil), L"time") : -1;
    int32_t off = -1;
    uint8_t mask = 0;
    if (timeOff < 0 || !R::FindBoolProperty(R::ClassOf(evil), L"active", off, mask) || off < 0) return false;
    *reinterpret_cast<float*>(static_cast<char*>(evil) + timeOff) = 2.f;
    *(static_cast<uint8_t*>(evil) + off) |= mask;
    return true;
}

void HostTick(coop::net::Session* s) {
    if (g_step == Step::Arm) {
        if (g_stepMs == 0) g_stepMs = ::GetTickCount64();
        const bool twoReady = !Three() || (s->IsSlotWorldReady(2) && DC::SeenHas(std::string(kHead) + "c2 ready"));
        if (!coop::host_world_settle::Settled() || !s->IsSlotWorldReady(1) || !DC::SeenHas(std::string(kHead) + "c1 ready") ||
            !twoReady) {
            if (Expired()) HostEnds(RV::Outcome::Invalid, "the client never became ready");
            return;
        }
        g_base = EV::Read();
        const bool staged = Stage();
        const int rows = EV::CountEvilRows();
        UE_LOGI("%shost: an evil drive and the Evil staged (ok=%d, evil rows %d)", kHead, staged ? 1 : 0, rows);
        if (!staged || rows < 1) { HostEnds(RV::Outcome::Invalid, "the evil drive or the Evil did not stage"); return; }
        Next(Step::Begin);
        return;
    }
    if (g_step == Step::Begin) {
        if (EV::Read().begun > g_base.begun) Next(Step::Erase);
        else if (Expired()) HostEnds(RV::Outcome::Invalid, "the Evil's ending never began");
        return;
    }
    if (g_step == Step::Erase) {
        if (EV::Read().erasures > g_base.erasures) {
            char b[96];
            std::snprintf(b, sizeof(b), "rows=%d evils=%d", EV::CountEvilRows(), LiveEvils());
            DC::Say(std::string(kHead) + "host erased " + b);
            UE_LOGI("%shost: erased, %s", kHead, b);
            Next(Step::Await);
        } else if (Expired()) {
            HostEnds(RV::Outcome::Fail, "the players never all finished the ending, so nothing was erased");
        }
        return;
    }
    if (g_step != Step::Await) return;
    std::string rest, rest2, host;
    const bool two = !Three() || DC::SeenRestOf(std::string(kHead) + "c2 exit ", &rest2);
    if (DC::SeenRestOf(std::string(kHead) + "c1 exit ", &rest) && two &&
        DC::SeenRestOf(std::string(kHead) + "host erased ", &host)) {
        int hrows = -1, hevils = -1;
        const bool hostClean = std::sscanf(host.c_str(), "rows=%d evils=%d", &hrows, &hevils) == 2 && hrows == 0 && hevils == 0;
        const bool pass = hostClean && ExitClean(rest) && (!Three() || ExitClean(rest2));
        HostEnds(pass ? RV::Outcome::Pass : RV::Outcome::Fail, "after the erase the host holds " + host + ", slot 1 " + rest +
                                                             (Three() ? ", slot 2 " + rest2 : std::string()));
    } else if (Expired()) {
        HostEnds(RV::Outcome::Invalid, "the client never read after the erase");
    }
}

void ClientTick() {
    switch (g_step) {
    case Step::Arm:
        if (!coop::net_pump::HasAnnouncedWorldReady() || !coop::players::Registry::Get().Local() ||
            coop::world_load_episode::InReconcileWindow())
            return;
        g_base = EV::Read();
        ClientSays("ready");
        Next(Step::Await);
        return;
    case Step::Await: {
        if (!DC::SeenHas(std::string(kHead) + "host erased ")) return;
        if (++g_ticks < kLagTicks) return;
        const EV::Counts now = EV::Read();
        char b[128];
        std::snprintf(b, sizeof(b), "played=%u finished=%u rows=%d evils=%d", now.played - g_base.played,
                      now.finished - g_base.finished, EV::CountEvilRows(), LiveEvils());
        ClientSays(std::string("exit ") + b);
        Next(Step::Done);
        return;
    }
    default:
        return;
    }
}

}  // namespace

void Tick(coop::net::Session* s) {
    if (!Enabled() || !s || !s->running() || !s->connected() || g_step == Step::Done) return;
    if (s->role() == coop::net::Role::Host) HostTick(s);
    else if (coop::players::Registry::Get().LocalPeerId() == 1 || (Three() && coop::players::Registry::Get().LocalPeerId() == 2))
        ClientTick();
}

void OnDisconnect() {
    if (g_step == Step::Done) return;
    g_step = Step::Arm;
    g_stepMs = 0;
    g_ticks = 0;
}

}  // namespace coop::dev::evil_drill
