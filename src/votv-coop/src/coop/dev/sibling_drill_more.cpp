// coop/dev/sibling_drill_more.cpp -- the sibling drill's later arms and its shared reads. See coop/dev/sibling_drill.h.

#include "sibling_drill_arms.h"  // co-located private header

#include "coop/creatures/served_player.h"
#include "coop/props/prop_act_state.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_component.h"
#include "ue_wrap/engine/hit_result.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <cwchar>

namespace coop::dev::sibling_drill::arms {

namespace R = ue_wrap::reflection;
namespace E = ue_wrap::engine;
using ue_wrap::FRotator;
using ue_wrap::FVector;

bool Call0(void* a, const wchar_t* fn) {
    ue_wrap::ParamFrame f(a ? R::FindDispatchFunctionCached(R::ClassOf(a), fn) : nullptr);
    return f.valid() && ue_wrap::Call(a, f);
}
bool ReadInt(void* a, const wchar_t* field, State& s) {
    const int32_t off = a ? R::FindPropertyOffset(R::ClassOf(a), field) : -1;
    if (off < 0) return false;
    s.v[0] = static_cast<float>(*reinterpret_cast<const int32_t*>(static_cast<char*>(a) + off));
    return true;
}
bool Same(const State& a, const State& b) { return a.v[0] == b.v[0] && a.v[1] == b.v[1] && a.v[2] == b.v[2]; }

namespace {
bool RowIs(void* o, const wchar_t* row) {
    static const int32_t off = [] { void* c = R::FindClass(L"prop_C"); return c ? R::FindPropertyOffset(c, L"name") : -1; }();
    if (!row) return true;
    if (off < 0) return false;
    R::FName n{};
    std::memcpy(&n, static_cast<const uint8_t*>(o) + off, sizeof(n));
    return _wcsicmp(R::ToString(n).c_str(), row) == 0;
}
}  // namespace

int CountNear(const wchar_t* cls, const FVector& at, float cm, const wchar_t* row) {
    int n = 0;
    for (void* o : R::FindObjectsByClass(cls)) {
        FVector p{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !RowIs(o, row) ||
            !E::TryGetActorLocation(o, p))
            continue;
        if ((p.X - at.X) * (p.X - at.X) + (p.Y - at.Y) * (p.Y - at.Y) + (p.Z - at.Z) * (p.Z - at.Z) <= cm * cm) ++n;
    }
    return n;
}

namespace {

// crystal: the host sets its crystal's count to 7 (past the game's 1-3 roll) and tells it; the client's copy holds 7.
void HostCrystal(void* c) {
    const int32_t off = R::FindPropertyOffset(R::ClassOf(c), L"crystals");
    if (off >= 0) *reinterpret_cast<int32_t*>(static_cast<char*>(c) + off) = 7;
    coop::prop_act_state::Changed(c);
    UE_LOGI("[SIBLING] host: the crystal's count set to 7 and told (field=%d)", off >= 0 ? 1 : 0);
}
bool ReadCrystals(void* a, State& s) { return ReadInt(a, L"crystals", s); }
bool JudgeSeven(const State&, const State& now, const State& client) { return now.v[0] == 7.f && client.v[0] == 7.f; }

// vein: its begin play's roll (scale X, scale Y, coals) on the host's copy, carried at its birth to the client's.
bool ReadVein(void* a, State& s) {
    if (!a) return false;
    const FVector sc = E::GetActorScale3D(a);
    const int32_t off = R::FindPropertyOffset(R::ClassOf(a), L"coals");
    s = State{{sc.X, sc.Y, off >= 0 ? static_cast<float>(*reinterpret_cast<const int32_t*>(static_cast<const char*>(a) + off)) : -1.f}};
    return true;
}
bool JudgeVein(const State&, const State& now, const State& client) {
    return std::fabs(now.v[0] - client.v[0]) < 0.001f && std::fabs(now.v[1] - client.v[1]) < 0.001f && now.v[2] == client.v[2];
}

// boar: the host's gray boar, laid before slot 1's puppet, steers at the nearest player: its camera reads are answered with the
// client's body (v0 the host's count of such answers; the client's read is 0).
bool ReadCamAnswers(void*, State& s) {
    s.v[0] = static_cast<float>(coop::served_player::DevCameraAnswers());
    return true;
}
bool JudgeServed(const State& before, const State& now, const State&) { return now.v[0] > before.v[0]; }

// stick_*: a hard hit on the host's copy, run through its velocityStuck component's own Hit as a throw's impact would: an
// impulse well past its threshold and a hit whose normal lies along its blade, on the ground. The host's stick reaches the
// client's copy (coop/props/velocity_stick): v0 the prop's `frozen`.
template <typename T> T* FieldOf(void* o, const wchar_t* name) {
    const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), name) : -1;
    return off >= 0 ? reinterpret_cast<T*>(static_cast<char*>(o) + off) : nullptr;
}
void* StuckOf(void* prop) {
    for (void* c : R::FindObjectsByClass(L"velocityStuck_C"))
        if (c && R::IsLive(c) && !R::NameStartsWith(R::NameOf(c), L"Default__"))
            if (void** p = FieldOf<void*>(c, L"prop"); p && *p == prop) return c;
    return nullptr;
}
// The engine's rotation matrix: `v` in the frame `r` names, in world axes.
FVector Rotate(const FRotator& r, const FVector& v) {
    const float d = 3.14159265f / 180.f;
    const float cp = std::cos(r.Pitch * d), sp = std::sin(r.Pitch * d), cy = std::cos(r.Yaw * d), sy = std::sin(r.Yaw * d);
    const float cr = std::cos(r.Roll * d), sr = std::sin(r.Roll * d);
    const FVector x{cp * cy, cp * sy, sp}, y{sr * sp * cy - cr * sy, sr * sp * sy + cr * cy, -sr * cp};
    const FVector z{-(cr * sp * cy + sr * sy), cy * sr - cr * sp * sy, cr * cp};
    return FVector{v.X * x.X + v.Y * y.X + v.Z * z.X, v.X * x.Y + v.Y * y.Y + v.Z * z.Y, v.X * x.Z + v.Y * y.Z + v.Z * z.Z};
}
void* Ground() {
    for (const wchar_t* cls : {L"Landscape", L"LandscapeStreamingProxy", L"StaticMeshActor"})
        for (void* a : R::FindObjectsByClass(cls))
            if (a && R::IsLive(a) && !R::NameStartsWith(R::NameOf(a), L"Default__")) return a;
    return nullptr;
}
void HostStickHit(void* prop) {
    void* const vs = StuckOf(prop);
    void** const comp = vs ? FieldOf<void*>(vs, L"comp") : nullptr;
    const FVector* const vec = vs ? FieldOf<FVector>(vs, L"vec") : nullptr;
    const bool* const flip = vs ? FieldOf<bool>(vs, L"flip") : nullptr;
    const bool* const abs = vs ? FieldOf<bool>(vs, L"abs") : nullptr;
    const float* const thr = vs ? FieldOf<float>(vs, L"thr") : nullptr;
    void* const ground = Ground();
    FRotator rot{};
    FVector at{};
    bool ran = false;
    if (comp && *comp && vec && ground && E::TryGetComponentWorldRotation(*comp, rot) && E::TryGetActorLocation(prop, at)) {
        FVector n = Rotate(rot, *vec);
        const float len = std::sqrt(n.X * n.X + n.Y * n.Y + n.Z * n.Z);
        if (len > 0.f) n = FVector{n.X / len, n.Y / len, n.Z / len};
        // Along the blade passes `threshold` from above; a flipped component wants it from below: against the blade, or square to it
        // when the test takes the dot's size.
        if (flip && *flip) n = abs && *abs ? FVector{-n.Y, n.X, 0.f} : FVector{-n.X, -n.Y, -n.Z};
        const float push = (thr ? *thr : 1000.f) * 1000.f;
        ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(vs), L"Hit"));
        ran = f.valid() && f.Set<void*>(L"HitComponent", *comp) && f.Set<void*>(L"OtherActor", ground) &&
              f.Set<void*>(L"OtherComp", E::RootComponentOf(ground)) && f.Set<FVector>(L"NormalImpulse", FVector{n.X * push, n.Y * push, n.Z * push}) &&
              ue_wrap::hit_result::WriteNormal(f, L"Hit", ground, E::RootComponentOf(ground), at, n) && ue_wrap::Call(vs, f);
    }
    UE_LOGI("[SIBLING] host: the stick's hard hit ran=%d (component=%d ground=%d)", ran ? 1 : 0, vs ? 1 : 0, ground ? 1 : 0);
}
bool ReadFrozen(void* a, State& s) {
    const bool* const f = FieldOf<bool>(a, L"frozen");
    if (!f) return false;
    s.v[0] = *f ? 1.f : 0.f;
    return true;
}
bool JudgeStuck(const State& before, const State& now, const State& client) {
    return before.v[0] == 0.f && now.v[0] == 1.f && client.v[0] == 1.f;
}

constexpr const char* kStickWhat = "a hard hit along its blade on the host's copy: the host's frozen before, now, and the client's";

}  // namespace

const Arm kMore[] = {
    {"crystal", L"prop_radCrystal_C", nullptr, &ReadCrystals, &JudgeSeven,
     "the host's crystal count set to 7: the host's before, now, and the client's", nullptr, nullptr, nullptr, &HostCrystal},
    {"vein", L"prop_coalVein_C", nullptr, &ReadVein, &JudgeVein,
     "the vein's roll (scale X, Y, coals): the host's before, now, and the client's"},
    {"boar", L"prop_boarGray_C", nullptr, &ReadCamAnswers, &JudgeServed,
     "the boar's camera reads answered with the client's body: the host's count before, now, and the client's"},
    {"stick_screwdriver", L"prop_screwdriver_C", nullptr, &ReadFrozen, &JudgeStuck, kStickWhat, nullptr, nullptr, nullptr,
     &HostStickHit},
    {"stick_saw", L"prop_circularSaw_C", nullptr, &ReadFrozen, &JudgeStuck, kStickWhat, nullptr, nullptr, nullptr, &HostStickHit},
    {"stick_flamingo", L"prop_flamingo_C", nullptr, &ReadFrozen, &JudgeStuck, kStickWhat, nullptr, nullptr, nullptr,
     &HostStickHit},
    {"stick_duende", L"prop_duende_C", nullptr, &ReadFrozen, &JudgeStuck, kStickWhat, nullptr, nullptr, nullptr, &HostStickHit},
    {"stick_torch", L"prop_torch_C", nullptr, &ReadFrozen, &JudgeStuck, kStickWhat, nullptr, nullptr, nullptr, &HostStickHit},
};
const size_t kMoreCount = sizeof(kMore) / sizeof(kMore[0]);

}  // namespace coop::dev::sibling_drill::arms
