// coop/dev/sibling_drill_more.cpp -- the sibling drill's later arms and its shared reads. See coop/dev/sibling_drill.h.

#include "sibling_drill_arms.h"  // co-located private header

#include "coop/creatures/served_player.h"
#include "coop/element/registry.h"
#include "coop/player/players_registry.h"
#include "coop/props/prop_act_state.h"
#include "coop/props/prop_pry_sync.h"
#include "coop/world/explosion_sync.h"
#include "ue_wrap/actors/prop_fire.h"
#include "ue_wrap/actors/prop_flags.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_component.h"
#include "ue_wrap/engine/engine_mainplayer.h"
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
bool CallHolder(void* held, const wchar_t* fn, void* player) {
    ue_wrap::ParamFrame f(held ? R::FindDispatchFunctionCached(R::ClassOf(held), fn) : nullptr);
    return f.valid() && f.Set<void*>(L"player", player) && ue_wrap::Call(held, f);
}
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

// Blast arms: the explosion lane's counters as deltas from this process's first read (the start state each side reads
// before its act). v0 the prop is still there, v1 the host's captured blasts (a client's applied ones), v2 the blasts a
// client dissolved. A blast's prop is laid 60 m out, past its radius.
bool ReadBlast(void* a, State& s) {
    namespace X = coop::explosion_sync;
    const X::Counters c = X::GetCounters();
    const uint32_t made = c.captured + c.applied[0] + c.applied[1] + c.applied[2];  // a host only captures, a client only applies
    static const uint32_t made0 = made, gone0 = c.dissolved;
    s.v[0] = a ? 1.f : 0.f;
    s.v[1] = static_cast<float>(made - made0);
    s.v[2] = static_cast<float>(c.dissolved - gone0);
    return true;
}
// The one blast the host made reached the client once, and neither copy is left.
bool JudgeOneBlast(const State&, const State& now, const State& client) {
    return now.v[0] == 0.f && now.v[1] == 1.f && client.v[0] == 0.f && client.v[1] == 1.f;
}
void* AMicrowave() {
    for (void* o : R::FindObjectsByClass(L"prop_microwave_C"))
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) return o;
    return nullptr;
}
// A microwave's wave on a copy, as a running microwave's tick calls it on what it holds.
bool Wave(void* p) {
    ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(p), L"microwave"));
    return f.valid() && f.Set<void*>(L"microwave", AMicrowave()) && ue_wrap::Call(p, f);
}
void HostWave(void* p) { UE_LOGI("[SIBLING] host: the microwave's wave ran=%d", Wave(p) ? 1 : 0); }
// popcorn: fully puffed, so the first wave that rolls a pop bursts it; waves until one does (a roll is 1-5%).
void PopcornPrep(void* p) {
    const int32_t off = R::FindPropertyOffset(R::ClassOf(p), L"inflat");
    if (off >= 0) *reinterpret_cast<float*>(static_cast<char*>(p) + off) = 1000.f;
}
void HostWaves(void* p) {
    int n = 0;
    while (n < 1000 && R::IsLive(p) && Wave(p)) ++n;
    UE_LOGI("[SIBLING] host: %d microwave wave(s) until it burst", n);
}
// cf_egg: its pressure one short of the burst (1000), then one wave.
void EggPrep(void* p) {
    const int32_t off = R::FindPropertyOffset(R::ClassOf(p), L"pressure");
    if (off >= 0) *reinterpret_cast<float*>(static_cast<char*>(p) + off) = 999.f;
}
constexpr const char* kBlastWhat = "the blast's prop left, the host's made (the client's applied), the client's dissolved";
constexpr float kFar = 6000.f;

// Births by a spot: v0 those of `cls` within 10 m with an element id (the shared ones), v1 those with none (a copy's own),
// v2 the arm's prop is still there. The spot is the prop's, kept once it is gone.
bool ReadBorn(void* a, const wchar_t* cls, State& s) {
    static FVector spot{};
    static bool    have = false;
    if (a && E::TryGetActorLocation(a, spot)) have = true;
    if (!have) return false;
    int shared = 0, own = 0;
    for (void* o : R::FindObjectsByClass(cls)) {
        FVector p{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, p)) continue;
        const float dx = p.X - spot.X, dy = p.Y - spot.Y, dz = p.Z - spot.Z;
        if (dx * dx + dy * dy + dz * dz > 1000.f * 1000.f) continue;
        if (coop::element::Registry::Get().EidForActor(o) == coop::element::kInvalidId) ++own; else ++shared;
    }
    s.v[0] = static_cast<float>(shared);
    s.v[1] = static_cast<float>(own);
    s.v[2] = a ? 1.f : 0.f;
    return true;
}
bool ReadPlushes(void* a, State& s) { return ReadBorn(a, L"prop_erieplush_supereater_C", s); }
bool ReadFish(void* a, State& s) { return ReadBorn(a, L"prop_C", s); }
bool ReadSoftGuns(void* a, State& s) { return ReadBorn(a, L"prop_physgun_soft_C", s); }
// A gun's shot from the client's hand: the host gained a shared birth and the client holds none of its own.
bool JudgeShot(const State& before, const State& now, const State& client) {
    return now.v[0] > before.v[0] && client.v[0] >= 1.f && client.v[1] == 0.f;
}
// A conversion: the prop left both, its result is the host's on both and no copy made its own.
bool JudgeConverted(const State&, const State& now, const State& client) {
    return now.v[2] == 0.f && now.v[0] >= 1.f && client.v[2] == 0.f && client.v[0] >= 1.f && client.v[1] == 0.f;
}
// One pull of the held gun's trigger: its use (one shot now, more every 0.2 s while held) and its release.
bool Shoot(void*) {
    void* const me = coop::players::Registry::Get().Local();
    E::MainPlayerGrabState g{};
    if (!me || !E::ReadMainPlayerGrabState(me, g) || !g.holdingActor) return false;
    const bool used = CallHolder(g.holdingActor, L"playerHandUse_RMB", me);
    CallHolder(g.holdingActor, L"playerHandRelease_RMB", me);
    return used;
}
// A charge one short of its 250th, which spawns a soft physgun in its place.
bool Charge(void* gun) {
    const int32_t off = R::FindPropertyOffset(R::ClassOf(gun), L"charges");
    if (off >= 0) *reinterpret_cast<int32_t*>(static_cast<char*>(gun) + off) = 249;
    return Call0(gun, L"microwaveElec");
}
void HostCharge(void* gun) { UE_LOGI("[SIBLING] host: the gravity gun's charge ran=%d", Charge(gun) ? 1 : 0); }
constexpr const char* kShotWhat = "the client's shot: shared births by it, own ones, the prop there; the host's before, now, and the client's";

// arg2 colours: the host sets its shrimp's `size` to 3 and tells it; the client's copy holds 3 (the critter kind found
// through the colour's super).
void HostArgSize(void* a) {
    const int32_t off = R::FindPropertyOffset(R::ClassOf(a), L"size");
    if (off >= 0) *reinterpret_cast<int32_t*>(static_cast<char*>(a) + off) = 3;
    coop::prop_act_state::Changed(a);
    UE_LOGI("[SIBLING] host: the shrimp's size set to 3 and told (field=%d)", off >= 0 ? 1 : 0);
}
bool ReadSize(void* a, State& s) { return ReadInt(a, L"size", s); }
bool JudgeThree(const State&, const State& now, const State& client) { return now.v[0] == 3.f && client.v[0] == 3.f; }
// fire_*: the host lights its prop; the client's copy shows the host's fire (v0 burning).
void HostLight(void* p) { UE_LOGI("[SIBLING] host: lit=%d", ue_wrap::prop::CallIgnite(p, 10.f) ? 1 : 0); }
bool ReadBurning(void* a, State& s) {
    if (!a) return false;
    s.v[0] = ue_wrap::prop::PropBurning(a) ? 1.f : 0.f;
    return true;
}
bool JudgeLit(const State&, const State& now, const State& client) { return now.v[0] == 1.f && client.v[0] == 1.f; }
// gamer: the client's turn-on (action 8) of its copy of the host's gamer Omega prop; the host converts it, so the Omega
// is the host's on both and the client made none of its own.
bool TurnOnGamer(void* prop) {
    void* const me = coop::players::Registry::Get().Local();
    ue_wrap::ParamFrame f(prop && me ? R::FindDispatchFunctionCached(R::ClassOf(prop), L"actionOptionIndex") : nullptr);
    return f.valid() && f.Set<void*>(L"player", me) && f.Set<uint8_t>(L"action", 8) && ue_wrap::Call(prop, f);
}
bool ReadOmegas(void* a, State& s) { return ReadBorn(a, L"kerfurOmega_col_gamer_C", s); }
constexpr const char* kArgWhat = "the host's shrimp size set to 3: the host's before, now, and the client's";
constexpr const char* kFireWhat = "the host's light: burning, the host's before, now, and the client's";

// fixture: the basement's secret wall, a jointed prop, laid by the host and set static as the placed one is, its health
// at 1; the client swings a crowbar from its hand at its copy (the host's judge caps the damage at the crowbar's). The host's copy takes it and breaks, and its joints free the client's copy too.
// v0 the copy is freed (no longer static).
void FixturePrep(void* w) {
    ue_wrap::prop::CallSetPropProps(w, true, false, false, false);
    const int32_t off = R::FindPropertyOffset(R::ClassOf(w), L"health");   // one swing's worth: a crowbar's hit is capped
    if (off >= 0) *reinterpret_cast<float*>(static_cast<char*>(w) + off) = 1.f;
}
bool SwingAt(void* w) {
    void* const me = coop::players::Registry::Get().Local();
    FVector at{};
    E::TryGetActorLocation(w, at);
    ue_wrap::ParamFrame f(w && me ? R::FindDispatchFunctionCached(R::ClassOf(w), L"addDamage") : nullptr);
    return f.valid() && f.Set<void*>(L"actor", me) && f.Set<float>(L"damage", 1000.f) &&
           ue_wrap::hit_result::Write(f, L"hit", w, E::RootComponentOf(w), at) && ue_wrap::Call(w, f);
}
// v0 the copy is freed (no longer static), v1 its joints broken, as this peer's pry lane records them.
bool ReadFreed(void* w, State& s) {
    if (!w) return false;
    s.v[0] = ue_wrap::prop::IsStatic(w) ? 0.f : 1.f;
    int broken = 0;
    for (unsigned m = coop::prop_pry_sync::JointMask(w); m; m &= m - 1) ++broken;
    s.v[1] = static_cast<float>(broken);
    return true;
}
// The host's own copy broke (the red breaks the client's alone), and the client's copy took its joints.
bool JudgeFreed(const State& before, const State& now, const State& client) {
    return before.v[1] == 0.f && now.v[1] >= 1.f && client.v[0] == 1.f && client.v[1] >= 1.f;
}

// fish_die: the host's fish dies (its health spent, its own checkDead); the client's copy is dead too. fish_hit: its health
// at 10, the client's crowbar swing (15) kills the host's fish.
void SetHealth(void* p, float h) {
    const int32_t off = R::FindPropertyOffset(R::ClassOf(p), L"health");
    if (off >= 0) *reinterpret_cast<float*>(static_cast<char*>(p) + off) = h;
}
void FishPrep(void* f) { SetHealth(f, 10.f); }   // under one crowbar hit (15), over a few seconds out of water
void HostFishDie(void* f) {
    SetHealth(f, -1.f);
    UE_LOGI("[SIBLING] host: the fish's checkDead ran=%d", Call0(f, L"checkDead") ? 1 : 0);
}
bool ReadDead(void* f, State& s) {
    const int32_t off = f ? R::FindPropertyOffset(R::ClassOf(f), L"dead") : -1;
    if (off < 0) return false;
    s.v[0] = *reinterpret_cast<const uint8_t*>(static_cast<char*>(f) + off) ? 1.f : 0.f;   // a bool alone in its byte
    return true;
}
bool JudgeDead(const State& before, const State& now, const State& client) {
    return before.v[0] == 0.f && now.v[0] == 1.f && client.v[0] == 1.f;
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
    {"igp", L"prop_igp_C", &Wave, &ReadBlast, &JudgeOneBlast, kBlastWhat, nullptr, nullptr, nullptr, &HostWave, kFar},
    {"popcorn", L"prop_popcorn_C", nullptr, &ReadBlast, &JudgeOneBlast, kBlastWhat, &PopcornPrep, nullptr, nullptr, &HostWaves, kFar},
    {"egg", L"prop_cf_egg_C", nullptr, &ReadBlast, &JudgeOneBlast, kBlastWhat, &EggPrep, nullptr, nullptr, &HostWave, kFar},
    {"grenade", L"prop_grenade_a_C", nullptr, &ReadBlast, &JudgeOneBlast, kBlastWhat, nullptr, nullptr, nullptr, nullptr, kFar},
    {"erie", L"prop_erieGun_C", &Shoot, &ReadPlushes, &JudgeShot, kShotWhat, nullptr, L"erie", L"prop_erieGun_C"},
    {"fish", L"prop_fishGun_C", &Shoot, &ReadFish, &JudgeShot, kShotWhat, nullptr, L"fish", L"prop_fishGun_C"},
    {"gravgun", L"prop_gravgun_C", &Charge, &ReadSoftGuns, &JudgeConverted,
     "a charge on each copy: soft physguns by it shared, own, the gravity gun there; the host's before, now, and the client's",
     nullptr, nullptr, nullptr, &HostCharge},
    {"arg2b", L"prop_arg2_b_C", nullptr, &ReadSize, &JudgeThree, kArgWhat, nullptr, nullptr, nullptr, &HostArgSize},
    {"arg2g", L"prop_arg2_g_C", nullptr, &ReadSize, &JudgeThree, kArgWhat, nullptr, nullptr, nullptr, &HostArgSize},
    {"arg2r", L"prop_arg2_r_C", nullptr, &ReadSize, &JudgeThree, kArgWhat, nullptr, nullptr, nullptr, &HostArgSize},
    {"fire_coal", L"prop_coal_C", nullptr, &ReadBurning, &JudgeLit, kFireWhat, nullptr, nullptr, nullptr, &HostLight},
    {"fire_ball", L"prop_fireball_C", nullptr, &ReadBurning, &JudgeLit, kFireWhat, nullptr, nullptr, nullptr, &HostLight},
    {"fire_gascan", L"prop_gascan_big_C", nullptr, &ReadBurning, &JudgeLit, kFireWhat, nullptr, nullptr, nullptr, &HostLight},
    {"fire_prop", L"prop_C", nullptr, &ReadBurning, &JudgeLit, kFireWhat, nullptr, nullptr, nullptr, &HostLight},
    {"gamer", L"prop_kerfurOmega_col_gamer_C", &TurnOnGamer, &ReadOmegas, &JudgeConverted,
     "the client's turn-on: gamer Omegas by it shared, own, the prop there; the host's before, now, and the client's"},
    {"fixture", L"prop_basementSecretWall_C", &SwingAt, &ReadFreed, &JudgeFreed,
     "the client's swing at the secret wall: freed, joints broken; the host's before, now, and the client's", &FixturePrep, L"crowbar",
     L"prop_crowbar_C"},
    {"fish_die", L"prop_fish_C", nullptr, &ReadDead, &JudgeDead, "the host's fish's death: dead, the host's before, now, and the client's",
     nullptr, nullptr, nullptr, &HostFishDie},
    {"fish_hit", L"prop_fish_C", &SwingAt, &ReadDead, &JudgeDead,
     "the client's swing at the fish: dead, the host's before, now, and the client's", &FishPrep, L"crowbar", L"prop_crowbar_C"},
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
