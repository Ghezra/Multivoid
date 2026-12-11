// coop/props/phys_cost.cpp -- see coop/props/phys_cost.h.

#include "coop/props/phys_cost.h"

#include "ue_wrap/core/log.h"

#include <windows.h>

#include <cstdio>

namespace coop::phys_cost {
namespace {

struct Acc {
    uint64_t sumUs = 0, maxUs = 0, frames = 0;
};
Acc g_acc[static_cast<int>(Pass::kCount)];
uint64_t g_nextSayUs = 0;
constexpr uint64_t kSayEveryUs = 10'000'000;
constexpr const char* kNames[] = {"touch", "guard", "look", "project"};

}  // namespace

uint64_t NowUs() {
    static const uint64_t f = [] {
        LARGE_INTEGER q;
        ::QueryPerformanceFrequency(&q);
        return static_cast<uint64_t>(q.QuadPart);
    }();
    LARGE_INTEGER c;
    ::QueryPerformanceCounter(&c);
    return static_cast<uint64_t>(c.QuadPart) / f * 1000000ull + static_cast<uint64_t>(c.QuadPart) % f * 1000000ull / f;
}

void Add(Pass pass, uint64_t us) {
    Acc& a = g_acc[static_cast<int>(pass)];
    a.sumUs += us;
    if (us > a.maxUs) a.maxUs = us;
    ++a.frames;
    if (us >= 1000) UE_LOGI("[WALK-TIME] phys_cost:%s = %llu us", kNames[static_cast<int>(pass)], static_cast<unsigned long long>(us));
}

void Tick() {
    const uint64_t now = NowUs();
    if (!g_nextSayUs) g_nextSayUs = now + kSayEveryUs;
    if (now < g_nextSayUs) return;
    g_nextSayUs = now + kSayEveryUs;
    bool any = false;
    for (const Acc& a : g_acc) any = any || a.frames;
    if (!any) return;
    char line[256];
    int n = 0;
    for (int i = 0; i < static_cast<int>(Pass::kCount); ++i) {
        const Acc& a = g_acc[i];
        n += std::snprintf(line + n, sizeof(line) - n, " %s mean %.1f max %llu us (%llu)", kNames[i],
                           a.frames ? static_cast<double>(a.sumUs) / static_cast<double>(a.frames) : 0.0,
                           static_cast<unsigned long long>(a.maxUs), static_cast<unsigned long long>(a.frames));
        if (n >= static_cast<int>(sizeof(line))) break;
    }
    UE_LOGI("[PHYS-COST] the last 10 s per frame:%s", line);
    for (Acc& a : g_acc) a = Acc{};
}

}  // namespace coop::phys_cost
