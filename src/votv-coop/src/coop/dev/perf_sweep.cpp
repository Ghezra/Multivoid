// coop/dev/perf_sweep.cpp -- see coop/dev/perf_sweep.h.

#include "coop/dev/perf_sweep.h"

#include "coop/config/config.h"
#include "coop/dev/event_trigger.h"
#include "coop/element/registry.h"
#include "coop/net/net_stats.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"

#include "ue_wrap/core/class_resolve.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/engine/engine.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

namespace coop::dev::perf_sweep {
namespace {

namespace R  = ue_wrap::reflection;
namespace E  = ue_wrap::engine;
namespace CR = ue_wrap::class_resolve;

constexpr uint64_t kStartMs = 150000;     // the earliest sweep start: client2 joins after slot 1's join window
constexpr uint64_t kStartLatestMs = 300000;
constexpr uint64_t kBaseMs = 30000;       // the baseline before the first spawn
constexpr uint64_t kGroupMs = 8000;       // one prop group's window: its spawn, then its settle
constexpr uint64_t kNpcMs = 10000;        // one creature class's window
constexpr uint64_t kHoldMs = 60000;       // everything standing
constexpr uint64_t kEventMsDefault = 60000;  // one event's window (VOTVCOOP_PERF_EVENT_MS)
constexpr size_t kGroupSizeDefault = 20;
// VOTVCOOP_PERF_FIRST and VOTVCOOP_PERF_GROUP: the first prop class and the group size, to walk a stretch of the list
// one class at a time (each named before its spawn, so a spawn that takes the game down names its class).
size_t EnvSize(const char* name, size_t dflt) {
    const std::string v = coop::config::ReadEnv(name);
    return v.empty() ? dflt : static_cast<size_t>(std::strtoull(v.c_str(), nullptr, 10));
}
constexpr float kGridCm = 150.f;
constexpr int kGridRow = 30;
constexpr float kNpcOffCm = 4000.f;

enum class Mode { Off, Idle, All };
Mode GetMode() {
    static const Mode m = [] {
        const std::string v = coop::config::ReadEnv("VOTVCOOP_PERF_SWEEP");
        return v == "idle" ? Mode::Idle : v == "all" ? Mode::All : Mode::Off;
    }();
    return m;
}

struct Sample {
    uint64_t secondAt = 0;
    uint32_t frames = 0;
    double sumMs = 0.0, worstMs = 0.0;
    LARGE_INTEGER last{};
    bool haveLast = false;
};
Sample g_s;
double g_qpcMs = 0.0;

uint64_t g_startAt = 0, g_sweepAt = 0;
std::string g_phase = "wait";
std::vector<std::wstring> g_props, g_npcs;
bool g_loaded = false;
size_t g_nextProp = 0, g_nextNpc = 0, g_spawned = 0, g_failed = 0;
uint64_t g_nextAt = 0;
ue_wrap::FVector g_origin{};
bool g_done = false;
// VOTVCOOP_PERF_EVENTS: event_trigger rows by name, comma-separated, fired one at a time after the props and creatures.
std::vector<std::string> g_events;
size_t g_nextEvent = 0;
uint64_t g_lastSent = 0, g_lastRecv = 0;

void LoadClasses() {
    g_loaded = true;
    const std::string path = coop::config::ReadEnv("VOTVCOOP_PERF_CLASSES");
    std::ifstream in(path);
    std::string line;
    while (std::getline(in, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        const bool npc = line[0] == '*';
        const std::string name = npc ? line.substr(1) : line;
        (npc ? g_npcs : g_props).emplace_back(name.begin(), name.end());
    }
    UE_LOGI("[SWEEP] host: %zu prop classes and %zu creature classes from '%s'", g_props.size(), g_npcs.size(),
            path.c_str());
}

void* Spawn(const std::wstring& cls, const ue_wrap::FVector& at) {
    const CR::Resolved r = CR::ResolveClass(cls.c_str(), CR::AnyFamily(), CR::Load::Immediate);
    return r.cls ? E::SpawnActor(r.cls, at) : nullptr;
}

ue_wrap::FVector GridAt(size_t i) {
    return ue_wrap::FVector{g_origin.X + static_cast<float>(i % kGridRow) * kGridCm,
                            g_origin.Y + static_cast<float>(i / kGridRow) * kGridCm, g_origin.Z + 150.f};
}

// HOST: the sweep's own timeline.
void HostSweep(uint64_t t) {
    if (GetMode() != Mode::All || g_done) return;
    if (!g_sweepAt) {
        coop::net::net_stats::Snapshot ns{};
        coop::net::net_stats::Get(ns);
        if (t < kStartMs || (ns.peers < 2 && t < kStartLatestMs)) return;
        g_sweepAt = t;
        if (!g_loaded) LoadClasses();
        g_nextProp = (std::min)(g_props.size(), EnvSize("VOTVCOOP_PERF_FIRST", 0));
        // VOTVCOOP_PERF_COUNT: that many prop classes and no creatures.
        if (const size_t count = EnvSize("VOTVCOOP_PERF_COUNT", 0)) {
            g_props.resize((std::min)(g_props.size(), g_nextProp + count));
            g_npcs.clear();
        }
        {
            const std::string list = coop::config::ReadEnv("VOTVCOOP_PERF_EVENTS");
            size_t from = 0;
            while (from <= list.size() && !list.empty()) {
                const size_t comma = list.find(',', from);
                const std::string name = list.substr(from, comma == std::string::npos ? std::string::npos : comma - from);
                if (!name.empty()) g_events.push_back(name);
                if (comma == std::string::npos) break;
                from = comma + 1;
            }
            if (!g_events.empty()) UE_LOGI("[SWEEP] host: %zu event(s) to fire", g_events.size());
        }
        void* const me = coop::players::Registry::Get().Local();
        if (me) E::TryGetActorLocation(me, g_origin);
        // The grid starts 3 m off the host, toward +x and +y.
        g_origin.X += 300.f;
        g_origin.Y += 300.f;
        g_phase = "base";
        g_nextAt = t + kBaseMs;
        UE_LOGI("[SWEEP] host: the sweep starts with %d peer(s), the grid from (%.0f,%.0f,%.0f)", ns.peers, g_origin.X,
                g_origin.Y, g_origin.Z);
        return;
    }
    if (t < g_nextAt) return;
    if (g_nextProp < g_props.size()) {
        const size_t groupSize = (std::max<size_t>)(1, EnvSize("VOTVCOOP_PERF_GROUP", kGroupSizeDefault));
        const size_t end = (std::min)(g_props.size(), g_nextProp + groupSize);
        std::string names;
        size_t ok = 0;
        for (size_t i = g_nextProp; i < end; ++i) {
            if (groupSize == 1) UE_LOGI("[SWEEP] host: spawning prop %zu %ls", i, g_props[i].c_str());
            void* const a = Spawn(g_props[i], GridAt(g_spawned + g_failed));
            if (a) { ++ok; ++g_spawned; } else ++g_failed;
            names += std::string(g_props[i].begin(), g_props[i].end()) + (a ? "" : "(x)") + " ";
        }
        const size_t group = g_nextProp / groupSize;
        g_phase = "props" + std::to_string(group);
        UE_LOGI("[SWEEP] group %s: %zu of %zu spawned: %s", g_phase.c_str(), ok, end - g_nextProp, names.c_str());
        g_nextProp = end;
        g_nextAt = t + kGroupMs;
        return;
    }
    if (g_nextNpc < g_npcs.size()) {
        const std::wstring& cls = g_npcs[g_nextNpc];
        const float ang = static_cast<float>(g_nextNpc) * 0.6f;
        const ue_wrap::FVector at{g_origin.X + kNpcOffCm * std::cos(ang), g_origin.Y + kNpcOffCm * std::sin(ang),
                                  g_origin.Z + 200.f};
        void* const a = Spawn(cls, at);
        g_phase = "npc" + std::to_string(g_nextNpc);
        UE_LOGI("[SWEEP] group %s: %ls %s at (%.0f,%.0f,%.0f)", g_phase.c_str(), cls.c_str(), a ? "spawned" : "NOT spawned",
                at.X, at.Y, at.Z);
        ++g_nextNpc;
        g_nextAt = t + kNpcMs;
        return;
    }
    if (g_nextEvent < g_events.size()) {
        const std::string& name = g_events[g_nextEvent];
        const coop::dev::event_trigger::EventInfo* row = nullptr;
        for (const auto& ev : coop::dev::event_trigger::Events())
            if (name == ev.name) { row = &ev; break; }
        const bool fired = row && coop::dev::event_trigger::Trigger(*row);
        g_phase = "ev_" + name;
        UE_LOGI("[SWEEP] group %s: %s", g_phase.c_str(), !row ? "NO SUCH EVENT" : fired ? "fired" : "NOT fired");
        ++g_nextEvent;
        g_nextAt = t + EnvSize("VOTVCOOP_PERF_EVENT_MS", kEventMsDefault);
        return;
    }
    if (g_phase != "hold") {
        g_phase = "hold";
        g_nextAt = t + kHoldMs;
        UE_LOGI("[SWEEP] host: everything standing (%zu props spawned, %zu not) -- holding %llu s", g_spawned, g_failed,
                static_cast<unsigned long long>(kHoldMs / 1000));
        return;
    }
    g_done = true;
    g_phase = "done";
    UE_LOGI("[SWEEP] host done");
}

// Every 10 s: the reliable kinds and the stream types this peer spent the most wire bytes on since the last line.
std::vector<uint64_t> g_kindLast, g_streamLast;
uint64_t g_mixAt = 0, g_mixSentLast = 0;
void Mix(bool host, uint64_t t) {
    if (g_kindLast.empty()) {
        g_kindLast.assign(coop::net::kReliableKindSpace, 0);
        g_streamLast.assign(256, 0);
        for (size_t k = 0; k < g_kindLast.size(); ++k) g_kindLast[k] = coop::net::net_stats::KindBytes(static_cast<uint16_t>(k));
        for (size_t k = 0; k < 256; ++k) g_streamLast[k] = coop::net::net_stats::StreamBytes(static_cast<uint8_t>(k));
        coop::net::net_stats::Snapshot ns{};
        coop::net::net_stats::Get(ns);
        g_mixSentLast = ns.bytesSent;
        g_mixAt = t;
        return;
    }
    if (t - g_mixAt < 10000u) return;
    std::vector<std::pair<uint64_t, std::string>> top;
    uint64_t named = 0;
    for (size_t k = 0; k < g_kindLast.size(); ++k) {
        const uint64_t now = coop::net::net_stats::KindBytes(static_cast<uint16_t>(k));
        const uint64_t d = now - g_kindLast[k];
        g_kindLast[k] = now;
        if (d) { top.emplace_back(d, "k" + std::to_string(k)); named += d; }
    }
    for (size_t k = 0; k < 256; ++k) {
        const uint64_t now = coop::net::net_stats::StreamBytes(static_cast<uint8_t>(k));
        const uint64_t d = now - g_streamLast[k];
        g_streamLast[k] = now;
        if (d) { top.emplace_back(d, "s" + std::to_string(k)); named += d; }
    }
    coop::net::net_stats::Snapshot ns{};
    coop::net::net_stats::Get(ns);
    const double secs = static_cast<double>(t - g_mixAt) / 1000.0;
    const uint64_t total = ns.bytesSent - g_mixSentLast;
    g_mixSentLast = ns.bytesSent;
    g_mixAt = t;
    std::sort(top.begin(), top.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    std::string out;
    for (size_t i = 0; i < top.size() && i < 10; ++i)
        out += top[i].second + "=" + std::to_string(static_cast<uint64_t>(top[i].first / secs)) + " ";
    UE_LOGI("[SWEEP] %s mix t=%llu phase=%s total=%.0fB/s named=%.0fB/s top(B/s): %s", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), g_phase.c_str(), total / secs, named / secs, out.c_str());
}

void Sample1s(coop::net::Session& session, bool host, uint64_t t) {
    LARGE_INTEGER now{};
    ::QueryPerformanceCounter(&now);
    if (g_s.haveLast) {
        const double ms = static_cast<double>(now.QuadPart - g_s.last.QuadPart) * g_qpcMs;
        ++g_s.frames;
        g_s.sumMs += ms;
        g_s.worstMs = (std::max)(g_s.worstMs, ms);
    }
    g_s.last = now;
    g_s.haveLast = true;
    if (!g_s.secondAt) g_s.secondAt = t;
    if (t - g_s.secondAt < 1000u) return;
    coop::net::net_stats::Snapshot ns{};
    coop::net::net_stats::Get(ns);
    const double secs = static_cast<double>(t - g_s.secondAt) / 1000.0;
    const coop::element::Registry& reg = coop::element::Registry::Get();
    char rtt[64] = {};
    int at = 0;
    for (int slot = 0; slot < 4 && at < static_cast<int>(sizeof(rtt)) - 8; ++slot)
        at += std::snprintf(rtt + at, sizeof(rtt) - at, "%s%d", slot ? "/" : "", session.rttMsForSlot(slot));
    UE_LOGI("[SWEEP] %s t=%llu phase=%s fps=%.0f mean=%.2fms worst=%.1fms elements host=%zu local=%zu out=%.0fB/s "
            "in=%.0fB/s peers=%d rtt=%s",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), g_phase.c_str(), g_s.frames / secs,
            g_s.frames ? g_s.sumMs / g_s.frames : 0.0, g_s.worstMs, reg.HostCount(), reg.LocalCount(),
            static_cast<double>(ns.bytesSent - g_lastSent) / secs, static_cast<double>(ns.bytesRecv - g_lastRecv) / secs,
            ns.peers, rtt);
    g_lastSent = ns.bytesSent;
    g_lastRecv = ns.bytesRecv;
    g_s.secondAt = t;
    g_s.frames = 0;
    g_s.sumMs = 0.0;
    g_s.worstMs = 0.0;
}

// At 300 s, once: every reliable kind this peer sent since the sweep armed, by messages and wire bytes (one `kind k<n>` line each),
// so a quiet game's whole traffic is accounted kind by kind, not only the top ten of each 10 s.
std::vector<uint32_t> g_countAt0;
std::vector<uint64_t> g_bytesAt0;
bool g_kindsSaid = false;
void Kinds(bool host, uint64_t t) {
    if (g_countAt0.empty()) {
        g_countAt0.resize(coop::net::kReliableKindSpace);
        g_bytesAt0.resize(coop::net::kReliableKindSpace);
        for (size_t k = 0; k < g_countAt0.size(); ++k) {
            g_countAt0[k] = coop::net::net_stats::ReliableSent(static_cast<uint16_t>(k));
            g_bytesAt0[k] = coop::net::net_stats::KindBytes(static_cast<uint16_t>(k));
        }
        return;
    }
    if (g_kindsSaid || t < 300000u) return;
    g_kindsSaid = true;
    int kinds = 0;
    for (size_t k = 0; k < g_countAt0.size(); ++k) {
        const uint32_t n = coop::net::net_stats::ReliableSent(static_cast<uint16_t>(k)) - g_countAt0[k];
        const uint64_t b = coop::net::net_stats::KindBytes(static_cast<uint16_t>(k)) - g_bytesAt0[k];
        if (!n && !b) continue;
        ++kinds;
        UE_LOGI("[SWEEP] %s kind k%zu sent=%u bytes=%llu over %llus", host ? "host" : "client", k, n,
                static_cast<unsigned long long>(b), static_cast<unsigned long long>(t / 1000u));
    }
    UE_LOGI("[SWEEP] %s kinds done: %d kinds sent in %llus", host ? "host" : "client", kinds,
            static_cast<unsigned long long>(t / 1000u));
}

}  // namespace

void Tick(coop::net::Session* session) {
    if (GetMode() == Mode::Off || !session || !session->running() || !session->connected()) return;
    const uint64_t now = ::GetTickCount64();
    if (!g_startAt) {
        g_startAt = now;
        LARGE_INTEGER f{};
        ::QueryPerformanceFrequency(&f);
        g_qpcMs = 1000.0 / static_cast<double>(f.QuadPart);
        coop::net::net_stats::Snapshot ns{};
        coop::net::net_stats::Get(ns);
        g_lastSent = ns.bytesSent;
        g_lastRecv = ns.bytesRecv;
        UE_LOGI("[SWEEP] armed (%s)", GetMode() == Mode::All ? "all" : "idle");
    }
    const uint64_t t = now - g_startAt;
    const bool host = session->role() == coop::net::Role::Host;
    if (host) HostSweep(t);
    Sample1s(*session, host, t);
    Mix(host, t);
    Kinds(host, t);
}

}  // namespace coop::dev::perf_sweep
