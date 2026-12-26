// coop/dev/event_replay_drill.cpp -- see coop/dev/event_replay_drill.h.

#include "coop/dev/event_replay_drill.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/dev/drill_chat.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/session/host_world_settle.h"
#include "coop/session/net_pump.h"
#include "coop/session/rig_verdict.h"
#include "coop/session/world_load_episode.h"
#include "coop/world/event_cue_sync.h"
#include "coop/world/event_fire_sync.h"

#include "ue_wrap/core/log.h"
#include "ue_wrap/devices/serverbox.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/world/world_singleton.h"

#include <algorithm>
#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace coop::dev::event_replay_drill {
namespace {

namespace R  = ue_wrap::reflection;
namespace DC = coop::dev::drill_chat;
namespace RV = coop::rig_verdict;
namespace EF = coop::event_fire_sync;

constexpr const char* kHead      = "[REPLAY] ";
constexpr uint64_t    kBoundMs   = 90000;  // any step to its event; past it the run says INVALID
constexpr uint32_t    kRunTicks  = 360;    // the fires to their reads: a replay waits for the eventer, retried each second

bool Enabled() {
    static const bool on = coop::config::ResolveFlag(::coop::config_registry::rows::event_replay_drill);
    return on;
}
bool Breaks() {
    static const bool on = coop::config::ResolveFlag(::coop::config_registry::rows::event_replay_breaks);
    return on;
}

// The breaks mode's read: each box's broken flag as a mask and the minigame of each broken box, by save key.
std::string ReadBoxes(unsigned long long* maskOut = nullptr) {
    namespace SB = ue_wrap::serverbox;
    std::vector<SB::FarmBox> boxes;
    SB::ReadFarm(boxes);   // its order means nothing: by save key, so both peers' masks name the same boxes
    std::sort(boxes.begin(), boxes.end(),
              [](const SB::FarmBox& a, const SB::FarmBox& b) { return R::ToString(a.key) < R::ToString(b.key); });
    const bool repair = SB::EnsureRepairResolved();
    unsigned long long mask = 0;
    std::string types;
    for (size_t i = 0; i < boxes.size() && i < 64; ++i) {
        if (!SB::ReadIsBroken(boxes[i].box)) continue;
        mask |= 1ull << i;
        SB::RepairState r;
        types += (repair && SB::ReadRepairState(boxes[i].box, r)) ? std::to_string(r.minigame) : std::string("?");
        types += ',';
    }
    if (maskOut) *maskOut = mask;
    char b[48];
    std::snprintf(b, sizeof(b), "mask=0x%llX types=", mask);
    return b + types;
}

// What the fires change, read on this peer: the save's forced sky objects and the graffiti decals.
struct State {
    int force = -1, graff = 0;
};
State Read() {
    State s;
    void* const gm = ue_wrap::world_singleton::Gamemode();
    const int32_t slotOff = gm ? R::FindPropertyOffset(R::ClassOf(gm), L"saveSlot") : -1;
    void* const slot = slotOff >= 0 ? *reinterpret_cast<void* const*>(static_cast<const char*>(gm) + slotOff) : nullptr;
    const int32_t arrOff = slot && R::IsLive(slot) ? R::FindPropertyOffset(R::ClassOf(slot), L"forceObjects") : -1;
    if (arrOff >= 0) std::memcpy(&s.force, static_cast<const char*>(slot) + arrOff + sizeof(void*), sizeof(int32_t));
    for (void* o : R::FindObjectsByClass(L"grime_arirGraffiti_C"))
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) ++s.graff;
    return s;
}

enum class Step : uint8_t { Arm, Run, Await, Done };
Step     g_step = Step::Arm;
uint64_t g_stepMs = 0;
uint32_t g_ticks = 0;
State    g_before{};
unsigned g_cues = 0;
std::string g_host;
std::string g_boxesBefore;

void Next(Step s) {
    g_step = s;
    g_stepMs = ::GetTickCount64();
    g_ticks = 0;
}
bool Expired() { return ::GetTickCount64() - g_stepMs > kBoundMs; }
void HostEnds(RV::Outcome o, const std::string& why) {
    UE_LOGI("%shost %s: %s", kHead, o == RV::Outcome::Pass ? "PASS" : o == RV::Outcome::Fail ? "FAIL" : "INVALID", why.c_str());
    RV::Say("event-replay", o, "%s", why.c_str());
    Next(Step::Done);
}
void ClientSays(const std::string& what) {
    UE_LOGI("%sclient: %s", kHead, what.c_str());
    DC::Say(std::string(kHead) + "c1 " + what);
}

void HostTick(coop::net::Session* s) {
    if (g_step == Step::Arm) {
        if (g_stepMs == 0) g_stepMs = ::GetTickCount64();
        if (!coop::host_world_settle::Settled() || !s->IsSlotWorldReady(1) || !DC::SeenHas(std::string(kHead) + "c1 ready")) {
            if (Expired()) HostEnds(RV::Outcome::Invalid, "the client never became ready");
            return;
        }
        if (Breaks()) {
            // Every box the save holds broken is fixed first, so the rows' breaks read as new bits.
            std::vector<ue_wrap::serverbox::FarmBox> boxes;
            ue_wrap::serverbox::ReadFarm(boxes);
            int fixed = 0;
            for (const auto& b : boxes)
                if (ue_wrap::serverbox::ReadIsBroken(b.box) && ue_wrap::serverbox::CallFix(b.box)) ++fixed;
            g_boxesBefore = ReadBoxes();
            UE_LOGI("%shost: %d box(es) fixed first, then %s", kHead, fixed, g_boxesBefore.c_str());
            const bool ok = EF::HostFire(EF::FireKind::RunEvent, L"break_RomeoSierra", L"None") &&
                            EF::HostFire(EF::FireKind::RunEvent, L"break_Victor", L"None") &&
                            EF::HostFire(EF::FireKind::RunEvent, L"break_Victor2", L"None");
            UE_LOGI("%shost: fired the three server-break rows (ok=%d)", kHead, ok ? 1 : 0);
            if (!ok) { HostEnds(RV::Outcome::Invalid, "a host fire was refused"); return; }
            Next(Step::Run);
            return;
        }
        g_before = Read();
        if (g_before.force < 0) { HostEnds(RV::Outcome::Invalid, "the host's save has no forceObjects to read"); return; }
        const bool ok = EF::HostFire(EF::FireKind::RunEvent, L"arirSignal", L"None") &&
                        EF::HostFire(EF::FireKind::RunEvent, L"looker_0-1", L"None") &&
                        EF::HostFire(EF::FireKind::SpecialEvent, L"arirGraff_0", L"None") &&
                        EF::HostFire(EF::FireKind::RunEvent, L"starRain", L"None");
        UE_LOGI("%shost: fired arirSignal, looker_0-1, arirGraff_0 and starRain (ok=%d)", kHead, ok ? 1 : 0);
        if (!ok) { HostEnds(RV::Outcome::Invalid, "a host fire was refused"); return; }
        Next(Step::Run);
        return;
    }
    if (g_step == Step::Run) {
        if (++g_ticks < kRunTicks) return;
        if (Breaks()) {
            // A save may hold the box a row breaks broken already: its break then shows as a new minigame, not a new bit.
            g_host = ReadBoxes();
            if (g_host == g_boxesBefore) { HostEnds(RV::Outcome::Invalid, "no box changed on the host: " + g_host); return; }
            DC::Say(std::string(kHead) + "host fired " + g_host);
            Next(Step::Await);
            return;
        }
        const State now = Read();
        char b[96];
        std::snprintf(b, sizeof(b), "force=%d graff=%d", now.force - g_before.force, now.graff - g_before.graff);
        g_host = b;
        DC::Say(std::string(kHead) + "host fired " + g_host);
        Next(Step::Await);
        return;
    }
    if (g_step != Step::Await) return;
    std::string rest;
    if (Breaks() && DC::SeenRestOf(std::string(kHead) + "c1 exit ", &rest)) {
        HostEnds(rest == g_host ? RV::Outcome::Pass : RV::Outcome::Fail, "the boxes read on the host " + g_host +
                                                                         ", on the client " + rest);
    } else if (DC::SeenRestOf(std::string(kHead) + "c1 exit ", &rest)) {
        int cf = -99, cg = -99, hf = -99, hg = -99;
        unsigned cues = 0;
        const bool read = std::sscanf(rest.c_str(), "force=%d graff=%d cues=%u", &cf, &cg, &cues) == 3 &&
                          std::sscanf(g_host.c_str(), "force=%d graff=%d", &hf, &hg) == 2;
        const bool pass = read && hf == 2 && cf == hf && hg >= 1 && cg == hg && cues >= 1;
        HostEnds(pass ? RV::Outcome::Pass : RV::Outcome::Fail, "forced objects and graffiti grew on the host by " + g_host +
                                                             ", on the client by " + rest);
    } else if (Expired()) {
        HostEnds(RV::Outcome::Invalid, "the client never read after the fires");
    }
}

void ClientTick() {
    switch (g_step) {
    case Step::Arm:
        if (!coop::net_pump::HasAnnouncedWorldReady() || !coop::players::Registry::Get().Local() ||
            coop::world_load_episode::InReconcileWindow())
            return;
        g_before = Read();
        if (g_before.force < 0) return;   // its save slot is not up yet
        g_cues = coop::event_cue_sync::ReplayCount();
        ClientSays("ready");
        Next(Step::Await);
        return;
    case Step::Await: {
        if (!DC::SeenHas(std::string(kHead) + "host fired ")) return;
        // A replayed break runs when the client's eventer takes it: the boxes are read a run's length later.
        if (Breaks()) {
            if (++g_ticks < kRunTicks) return;
            ClientSays("exit " + ReadBoxes());
            Next(Step::Done);
            return;
        }
        const State now = Read();
        char b[96];
        std::snprintf(b, sizeof(b), "force=%d graff=%d cues=%u", now.force - g_before.force, now.graff - g_before.graff,
                      coop::event_cue_sync::ReplayCount() - g_cues);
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
    else if (coop::players::Registry::Get().LocalPeerId() == 1) ClientTick();
}

void OnDisconnect() {
    if (g_step == Step::Done) return;
    g_step = Step::Arm;
    g_stepMs = 0;
    g_ticks = 0;
    g_host.clear();
}

}  // namespace coop::dev::event_replay_drill
