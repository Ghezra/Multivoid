// coop/dev/fix1220_drill.cpp -- see coop/dev/fix1220_drill.h.

#include "coop/dev/fix1220_drill.h"

#include "coop/comms/ping.h"
#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/dev/drill_chat.h"
#include "coop/dev/game_window.h"
#include "coop/interactables/sat_console_near.h"
#include "coop/interactables/sat_console_terminals.h"
#include "coop/net/net_clock.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/roster_ledger.h"
#include "coop/session/host_world_settle.h"
#include "coop/session/net_pump.h"
#include "coop/session/rig_verdict.h"
#include "coop/session/teleport_client.h"
#include "coop/world/water_sound.h"

#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/trace.h"
#include "ue_wrap/desk/console_desk.h"
#include "ue_wrap/desk/sat_console.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_audio.h"
#include "ue_wrap/world/world_instances.h"

#include <windows.h>

#include <cmath>
#include <sstream>
#include <string>
#include <vector>

namespace coop::dev::fix1220_drill {
namespace {

namespace RV = coop::rig_verdict;
namespace DC = coop::dev::drill_chat;
namespace E  = ue_wrap::engine;
namespace SC = ue_wrap::sat_console;
namespace R  = ue_wrap::reflection;

constexpr const char* kHead = "[FIX1220] ";
constexpr uint64_t kBoundMs = 60000;   // a step to its event; past it the arm says INVALID
const char* const kNickAsked = "[FIX1220] nick asked ";

std::vector<std::string> g_arms;
size_t g_at = 0;
int g_step = 0;
uint64_t g_ms = 0;
uint32_t g_before = 0;
bool g_listed = false, g_nickSet = false, g_clientDone = false;
uint64_t g_nickResetAt = 0;
ue_wrap::FVector g_near{};

uint64_t Now() { return ::GetTickCount64(); }

void List() {
    if (g_listed) return;
    g_listed = true;
    std::stringstream in(coop::config::ResolveString(coop::config_registry::rows::fix1220_drill));
    for (std::string a; std::getline(in, a, ',');)
        if (!a.empty()) g_arms.push_back(a);
}

const std::string& Arm() {
    static const std::string none;
    return g_at < g_arms.size() ? g_arms[g_at] : none;
}

void Ends(RV::Outcome o, const char* why) {
    const std::string tag = "fix1220_" + Arm();
    UE_LOGI("%shost %s: %s -- %s", kHead, tag.c_str(),
            o == RV::Outcome::Pass ? "PASS" : o == RV::Outcome::Fail ? "FAIL" : "INVALID", why);
    RV::Say(tag.c_str(), o, "%s", why);
    ++g_at;
    g_step = 0;
    g_ms = Now();
}

bool Late() { return Now() - g_ms > kBoundMs; }

// nick: the host's side waits for the client's word, then reads the client's row.
void HostNick() {
    std::string want;
    if (!DC::SeenRestOf(kNickAsked, &want)) {
        if (Late()) Ends(RV::Outcome::Invalid, "the client never said it asked for its new name");
        return;
    }
    const std::wstring got = coop::roster_ledger::Get(1).nick;
    const std::wstring w(want.begin(), want.end());
    char why[160];
    std::snprintf(why, sizeof(why), "slot 1's row reads '%ls' (want '%ls')", got.c_str(), w.c_str());
    Ends(got == w ? RV::Outcome::Pass : RV::Outcome::Fail, why);
}

// water: a 2D sound of a bucket no one holds.
void HostWater() {
    void* buckets[8];
    const int32_t n = ue_wrap::world_instances::Find(L"prop_bucket_C", buckets, 8);
    void* const cue = R::FindObject(L"wade_cue", L"SoundCue");
    if (n <= 0 || !buckets[0] || !cue) {
        if (Late()) Ends(RV::Outcome::Invalid, "no water bucket or no wade_cue in this world");
        return;
    }
    const uint32_t before = coop::water_sound::GetCounts().placed;
    E::PlaySound2D(buckets[0], cue, 1.f, 1.f, 0.f, false);
    const uint32_t after = coop::water_sound::GetCounts().placed;
    char why[120];
    std::snprintf(why, sizeof(why), "a bucket's 2D wade played at its place %u time(s) (want 1)", after - before);
    Ends(after == before + 1 ? RV::Outcome::Pass : RV::Outcome::Fail, why);
}

// ping_desk: stand where the player who reported it stood working the signal desk, face its screens as they did, press the
// ping key. The press is judged by what the ping did with it.
void HostPingDesk() {
    void* const me = coop::players::Registry::Get().Local();
    const coop::ping::Counts c = coop::ping::GetCounts();
    if (g_step == 0) {
        if (!me) return;
        coop::ping::SetKey("0x7C");   // F13: a posted key no game screen takes (a posted Alt reached no ping)
        // The reporter's pose at the desk (the host's log of Ghezra/Multivoid issue 97), through the game's own teleport
        // that keeps the clip check's backrooms trip away (a bare move tripped it).
        coop::teleport_client::ApplyLocally({132.f, 1730.f, 6346.f, 0.f, -112.4f, 0.f});
        if (void* const pc = E::GetController(me)) E::SetControlRotation(pc, ue_wrap::FRotator{0.f, -112.4f, 0.f});
        g_before = c.sent + c.missed + c.onCooldown;
        g_step = 1;
        g_ms = Now();
        return;
    }
    if (g_step == 1) {
        if (Now() - g_ms < 1500) return;   // the camera follows the pose (a setup wait, not the judged event)
        coop::dev::game_window::PostKeyDown(VK_F13);
        coop::dev::game_window::PostKeyUp(VK_F13);
        g_step = 2;
        g_ms = Now();
        return;
    }
    if (c.sent + c.missed + c.onCooldown == g_before) {
        if (Late()) Ends(RV::Outcome::Invalid, "the key press reached no ping");
        return;
    }
    char why[160];
    std::snprintf(why, sizeof(why), "at the desk: sent %u, refused at the console %u", c.sent, c.atConsole);
    if (c.atConsole > 0) Ends(RV::Outcome::Pass, why);
    else if (c.sent > 0) Ends(RV::Outcome::Fail, why);
    else Ends(RV::Outcome::Invalid, why);   // the ray hit something else
}

// sat_near: slot 1's puppet ordered to a SAT console; the host's terminal keeps the name it was given.
void HostSatNear(coop::net::Session* s) {
    void* const term = SC::LocalTerminal();
    if (g_step == 0) {
        void* panels[16];
        const size_t n = SC::Panels(panels, 16);
        void* const root = SC::RootPanel();
        void* pick = nullptr;
        for (size_t i = 0; i < n && !pick; ++i)
            if (panels[i] && panels[i] != root) pick = panels[i];
        ue_wrap::FVector at{};
        if (!term || !pick || !E::TryGetActorLocation(pick, at) || !SC::CallInit(term, L"FIXDRILL", false, nullptr)) {
            if (Late()) Ends(RV::Outcome::Invalid, "no terminal or no SAT console besides ROOT");
            return;
        }
        // First 6 m off, so the step in is a new overlap whatever stood there before.
        if (!coop::teleport_client::OrderToPose(*s, 1, ue_wrap::FVector{at.X + 600.f, at.Y, at.Z}, ue_wrap::FRotator{})) return;
        g_near = at;
        g_step = 1;
        g_ms = Now();
        return;
    }
    if (g_step == 1) {
        if (Now() - g_ms < 5000) return;   // the client's teleport lands (a setup wait, not the judged event)
        if (!coop::teleport_client::OrderToPose(*s, 1, g_near, ue_wrap::FRotator{})) return;
        g_before = coop::sat_console_near::GetCounts().puppetSeen;
        g_step = 2;
        g_ms = Now();
        return;
    }
    if (coop::sat_console_near::GetCounts().puppetSeen == g_before) {
        if (Late()) Ends(RV::Outcome::Invalid, "slot 1's puppet never stepped into a console's box");
        return;
    }
    std::wstring name;
    SC::ReadName(term, name);
    char why[160];
    std::snprintf(why, sizeof(why), "after slot 1 stepped up, the host's terminal reads '%ls' (want FIXDRILL)", name.c_str());
    Ends(_wcsicmp(name.c_str(), L"FIXDRILL") == 0 ? RV::Outcome::Pass : RV::Outcome::Fail, why);   // init lowers the name
}

// sat_note: the host's terminal at a console types a line no command names; its echo and its err must land on that
// console's own lines, which every player at it reads.
void HostSatNote() {
    void* const term = SC::LocalTerminal();
    void* const root = SC::RootPanel();
    if (!term || !root) {
        if (Late()) Ends(RV::Outcome::Invalid, "no terminal or no ROOT console");
        return;
    }
    const std::wstring panel = SC::PanelName(root);
    if (!SC::WriteUsed(term, root) || !SC::RunCommand(term, L"fixdrill.nope")) {
        Ends(RV::Outcome::Invalid, "the terminal took no line");
        return;
    }
    const coop::sat_console_terminals::Terminal* const t = coop::sat_console_terminals::ByPanel(panel);
    std::wstring log;
    if (t) SC::ReadLog(t->pin.Raw(), log);
    const bool has = log.find(L"fixdrill.nope") != std::wstring::npos;
    char why[200];
    std::snprintf(why, sizeof(why), "console '%ls' %s its terminal, whose lines %s the line", panel.c_str(),
                  t ? "has" : "has no", has ? "hold" : "lack");
    Ends(has ? RV::Outcome::Pass : RV::Outcome::Fail, why);
}

void HostTick(coop::net::Session* s) {
    if (g_at >= g_arms.size()) return;
    if (!coop::host_world_settle::Settled() || !s->IsSlotWorldReady(1)) {
        g_ms = Now();
        return;
    }
    const std::string& a = Arm();
    if (a == "nick") HostNick();
    else if (a == "water") HostWater();
    else if (a == "ping_desk") HostPingDesk();
    else if (a == "sat_near") HostSatNear(s);
    else if (a == "sat_note") HostSatNote();
    else Ends(RV::Outcome::Invalid, "no such arm");
}

// The client's part: the nick arm's rename, once its world is up.
void ClientTick() {
    // The ini keeps what a set writes: the name goes back once the host has had the word (a killed run keeps none).
    if (g_nickSet && g_nickResetAt && Now() >= g_nickResetAt) {
        coop::config::ResetValue(coop::config_registry::rows::net_nick);
        g_nickSet = false;
    }
    if (g_clientDone || !coop::net_pump::HasAnnouncedWorldReady()) return;
    bool nick = false;
    for (const std::string& a : g_arms) nick = nick || a == "nick";
    g_clientDone = true;
    if (!nick) return;
    // A name of this run's own: a name the last run left in the ini cannot pass for the rename.
    const std::string name = "NickDrill" + std::to_string(::GetTickCount64() % 100000);
    coop::config::SetValue(coop::config_registry::rows::net_nick, name.c_str());
    g_nickSet = true;
    g_nickResetAt = Now() + 10000;
    DC::Say(kNickAsked + name);
    UE_LOGI("%sclient: renamed itself in the session", kHead);
}

}  // namespace

void Tick(coop::net::Session* s) {
    static const bool on = !coop::config::ResolveString(coop::config_registry::rows::fix1220_drill).empty();
    if (!on || !s || !s->running() || !s->connected()) return;
    List();
    if (s->role() == coop::net::Role::Host) HostTick(s);
    else if (coop::players::Registry::Get().LocalPeerId() == 1) ClientTick();
}

void OnDisconnect() {
    if (g_nickSet) coop::config::ResetValue(coop::config_registry::rows::net_nick);
    g_nickSet = false;
}

}  // namespace coop::dev::fix1220_drill
