// ue_wrap/core/walk_timer.h -- [WALK-TIME] profiling for periodic heavy passes.
//
// WHY: a periodic full-GUObjectArray walk (FindObjectByClass / a NumObjects() loop /
// SnapshotActorsByType) runs on the GAME THREAD, so a pass that takes several ms IS a frame-time
// spike. The ~3-4s FPS stutter survived two one-at-a-time walk gates because we GUESSED which walk
// caused it instead of measuring. Wrap each periodic walk in a ScopedWalkTimer and the smoke log
// shows EXACTLY which pass ate the frame, with its duration -- profile the drop, don't assume. Only
// passes over the threshold log (a cheap, gated or skipped walk stays silent), so [WALK-TIME] lines
// ARE the frame-relevant passes, rankable by duration.
//
// The log-assert harness holds the max [WALK-TIME] duration under a frame
// budget -- so an FPS regression (a new or un-gated heavy walk) FAILS the script instead of only
// being felt. Game-thread diagnostic; negligible cost (one steady_clock read per wrapped pass).
#pragma once

#include "ue_wrap/core/log.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace ue_wrap {

// [dev] VOTVCOOP_WALK_SUM=1: every wrapped pass's time, under the threshold too, is summed per name, and once a second
// the 15 costliest names are logged (`[WALK-SUM]`, microseconds in that second and calls). Off: one cached bool.
namespace walk_sum {
inline bool On() {
    static const bool on = [] {
        const char* v = std::getenv("VOTVCOOP_WALK_SUM");
        return v && v[0] == '1';
    }();
    return on;
}
inline void Add(const char* name, long long us) {
    struct Row { const char* name; long long us; long long n; };
    static std::mutex mu;
    static std::vector<Row> rows;
    static auto since = std::chrono::steady_clock::now();
    std::lock_guard<std::mutex> lk(mu);
    auto it = std::find_if(rows.begin(), rows.end(), [&](const Row& r) { return r.name == name; });
    if (it == rows.end()) rows.push_back({name, us, 1});
    else { it->us += us; ++it->n; }
    const auto now = std::chrono::steady_clock::now();
    if (now - since < std::chrono::seconds(1)) return;
    since = now;
    std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return a.us > b.us; });
    std::string line;
    for (size_t i = 0; i < rows.size() && i < 15; ++i)
        line += std::string(rows[i].name) + "=" + std::to_string(rows[i].us) + "us/" + std::to_string(rows[i].n) + " ";
    UE_LOGI("[WALK-SUM] %s", line.c_str());
    rows.clear();
}
}  // namespace walk_sum

struct ScopedWalkTimer {
    const char*                           name_;
    std::chrono::steady_clock::time_point t0_;
    explicit ScopedWalkTimer(const char* name)
        : name_(name), t0_(std::chrono::steady_clock::now()) {}
    ~ScopedWalkTimer() {
        const auto us = std::chrono::duration_cast<std::chrono::microseconds>(
                            std::chrono::steady_clock::now() - t0_)
                            .count();
        // >=1ms -- frame-time-relevant (16.7ms = a fully dropped 60fps frame; even 1-5ms is a felt hitch).
        // A gated/skipped walk costs ~0 and never logs, so the absence of a [WALK-TIME] line is the proof
        // a gate worked. The throttling lives in the caller's gate, not here.
        if (walk_sum::On()) walk_sum::Add(name_, static_cast<long long>(us));
        if (us >= 1000)
            UE_LOGI("[WALK-TIME] %s = %lld us", name_, static_cast<long long>(us));
    }
};

}  // namespace ue_wrap
