// coop/dev/sibling_drill_arms.h -- the sibling drill's arm and state types, its shared reads and the arms kept in
// sibling_drill_more.cpp. Private to coop/dev: sibling_drill.cpp and sibling_drill_more.cpp include it. Dev layer.

#pragma once

#include "ue_wrap/core/types.h"

#include <cstddef>

namespace coop::dev::sibling_drill::arms {

// Each arm reads its state as three numbers; the judge compares the host's (before and now) with the client's.
struct State {
    float v[3] = {};
};

struct Arm {
    const char*    name;
    const wchar_t* cls;
    bool (*act)(void*);  // the client's act on its copy; null: none
    bool (*read)(void*, State&);
    bool (*judge)(const State& before, const State& now, const State& client);
    const char*    what;
    void (*prep)(void*) = nullptr;     // HOST: what its prop is given before its start state is read
    const wchar_t* needle = nullptr;   // CLIENT: a list_props row holding this, of class handCls, into the hand first
    const wchar_t* handCls = nullptr;
    void (*hostAct)(void*) = nullptr;  // HOST: its act on its own prop once the client has seen its copy
    float          away = 150.f;       // HOST: how far before slot 1's puppet its prop is laid (a blast's radius past it)
};

// A paramless call of `fn` on `a`; true when it ran.
bool Call0(void* a, const wchar_t* fn);
// `a`'s int property `field` as v0.
bool ReadInt(void* a, const wchar_t* field, State& s);
// The live actors of `cls` within `cm` of `at`; with `row`, only props whose name field (their list_props row) is it.
int CountNear(const wchar_t* cls, const ue_wrap::FVector& at, float cm, const wchar_t* row = nullptr);
bool Same(const State& a, const State& b);

// The arms sibling_drill_more.cpp keeps, looked up after sibling_drill.cpp's own.
extern const Arm kMore[];
extern const size_t kMoreCount;

}  // namespace coop::dev::sibling_drill::arms
