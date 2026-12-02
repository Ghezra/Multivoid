// coop/props/gun_sync.cpp -- see coop/props/gun_sync.h.
//
// 0.9.0n prop_funGun_C::fireBulletPrimary: for each of `bulletAmount` pellets, a line trace of 100 m from getView's
// place along its rotation, spread by `bulletSpread`; on a hit, the struck actor's addDamage (`character` the damager,
// `damage`), a push on a simulating body, lib_C::physSound's impact sound and particles for the struck material, and a
// bullet hole (SpawnDecalAttached of inst_decalgunshot, size (2, 5, 5), 30 s, turned to the surface). Then the
// holder's recoil. firePrimary, around it, plays the next of `audioset_bulletPrimary` and spawns `muzzleFlash` at
// `muzzle`. The guns that override fireBulletPrimary (crossbow, flare gun, fireball gun, prop gun, nerf gun) fire their
// own projectiles and are not this lane's.
//
// prop_plunger_C::playerHandUse_RMB: a plungerProjectile_C spawned at the holder's camera with `vel` its look times 2500
// plus its own velocity, then the held plunger destroyed. The projectile's begin play sets its sphere's velocity to `vel`
// and plays a 2D swing; each tick turns it along its velocity and sphere-traces from its last place, and on a blocking hit
// spawns a frozen prop_plunger_C stuck to the surface (attached to the hit component), pushes that component, plays its
// rubber impact and destroys itself. The stuck plunger is the host's (coop/props/prop_drop_intent); the flight is here.

#include "coop/props/gun_sync.h"

#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/player/hand_item.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"
#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/engine/engine_attach.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/core/trace.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_pawn.h"
#include "ue_wrap/engine/engine_physics.h"
#include "ue_wrap/facts/function_row.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <random>
#include <vector>

namespace coop::gun_sync {
namespace {

namespace N  = coop::net;
namespace R  = ue_wrap::reflection;
namespace E  = ue_wrap::engine;
namespace sg = ue_wrap::script_gate;
using ue_wrap::FVector;

UE_FACT_FN(kRowShot, "gun_sync", L"prop_funGun_C", L"fireBulletPrimary", Declared);
constexpr int kTagShot = 0x47554E31;   // 'GUN1'
UE_FACT_FN(kRowBoltFire, "gun_sync", L"prop_funGun_crossbow_C", L"fireBulletPrimary", Declared);
// The kavotia and Igetis guns' own fire bodies: each fires a shot actor, which a client asks of the host.
UE_FACT_FN(kRowKavotiaFire, "gun_sync", L"prop_funGun_kavotia_C", L"fireBulletPrimary", Declared);
UE_FACT_FN(kRowIgetisFire, "gun_sync", L"prop_funGun_igetis_C", L"fireBulletPrimary", Declared);
// The doohickey gun's fire: a laser actor that shoots its beam and damage in its own begin play, so a client's is refused
// before it is made and asked of the host from the player's eyes.
UE_FACT_FN(kRowDoohickeyFire, "gun_sync", L"prop_funGun_doohickey_C", L"fireBulletPrimary", Declared);
// The sonic gun's blast: it pushes and damages the physics props around its holder's camera. A client's ran on copies the
// host's pose overwrote, so its eye and aim go to the host, which runs the same push and damage on its own.
UE_FACT_FN(kRowSonicBlast, "gun_sync", L"prop_sonicGun_C", L"playerHandUse_LMB", Declared);
// The star spawner's use: it sticks ceiling stars (ceilingstars_C, a save actor, not a prop) where its holder looks. A
// client's are its alone, so they go as a shot does: removed when the use returns and asked of the host.
UE_FACT_FN(kRowStarsUse, "gun_sync", L"prop_ceilingstarsspawn_C", L"playerHandUse_LMB", Declared);
// The evil Erie hold, held: each hit with it throws a small fireball at its holder (the holder's own), and the 100th drags
// it off as an erieDrag_C, a world actor. A client holder's drag goes as a shot does.
UE_FACT_FN(kRowEvilHit, "gun_sync", L"prop_erieHold_evil_C", L"playerHitWith", Declared);
UE_FACT_FN(kRowBoltBegin, "gun_sync", L"crossbowBolt_C", L"ReceiveBeginPlay", Declared);
constexpr int kTagBoltFire = 0x47554E32, kTagBoltBegin = 0x47554E33;   // 'GUN2', 'GUN3'
UE_FACT_FN(kRowPlungerThrow, "gun_sync", L"prop_plunger_C", L"playerHandUse_RMB", Declared);
UE_FACT_FN(kRowPlungerBegin, "gun_sync", L"plungerProjectile_C", L"ReceiveBeginPlay", Declared);
UE_FACT_FN(kRowPlungerTick, "gun_sync", L"plungerProjectile_C", L"ReceiveTick", Declared);
constexpr int kTagPlungerThrow = 0x47554E34, kTagPlungerBegin = 0x47554E35, kTagPlungerTick = 0x47554E36;   // 'GUN4'..'GUN6'
constexpr int kTagShotGunFire = 0x47554E37, kTagDoohickeyFire = 0x47554E38, kTagSonic = 0x47554E39;   // 'GUN7'..'GUN9'
constexpr uint8_t kKindBolt = 0, kKindZeus = 1, kKindPlunger = 2;
constexpr uint64_t kPlungerGapMs = 250;      // a client's plungers past four a second are not passed on
constexpr uint64_t kPlungerLifeMs = 4000;    // a copy that never lands ends here
constexpr float kPlungerLead = 50.f;         // a copy begins this far ahead of the thrower's eye, clear of its body
constexpr float kRangeCm = 10000.f;
constexpr int kMaxPellets = 16;
constexpr uint64_t kMinGapMs = 25;   // a client's shots past forty a second are not passed on

N::Session* g_session = nullptr;
bool g_watched = false, g_settled = false;
uint64_t g_lastAt[N::kMaxPeers] = {};
uint32_t g_sent = 0, g_shown = 0, g_holes = 0, g_dropped = 0, g_particles = 0, g_bolts = 0, g_boltCopies = 0;
int g_inBoltFire = 0;        // this peer's own crossbow's fire body is running
bool g_flyingCopy = false;   // a bolt's copy is being made here
uint64_t g_lastPlungerAt[N::kMaxPeers] = {};
uint32_t g_plungers = 0, g_plungerCopies = 0, g_plungerLanded = 0;
int g_inPlungerThrow = 0;       // this peer's own plunger's throw body is running
bool g_flyingPlunger = false;   // a plunger's copy is being made here
// The plunger copies in flight here: each ends when its flight turns (it struck something) or slows, or at its life.
struct PlungerCopy {
    ue_wrap::CachedObjRef actor;
    FVector v0{};
    uint64_t bornMs = 0;
};
std::vector<PlungerCopy> g_plungerFlights;
std::mt19937 g_rng{0x47554E31u};

bool IsHost() { return g_session && g_session->running() && g_session->role() == N::Role::Host; }
bool IsClient() { return g_session && g_session->running() && g_session->role() == N::Role::Client; }

template <typename T>
T* Field(void* o, const wchar_t* name) {
    const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), name) : -1;
    return off >= 0 ? reinterpret_cast<T*>(static_cast<char*>(o) + off) : nullptr;
}

bool IsGun(void* o) {
    for (void* c = o && R::IsLive(o) ? R::ClassOf(o) : nullptr; c; c = R::SuperStructOf(c))
        if (R::NameEquals(R::NameOf(c), L"prop_funGun_C")) return true;
    return false;
}

void* Statics() {
    static void* s_cdo = nullptr;
    if (!s_cdo) s_cdo = R::FindClassDefaultObject(L"GameplayStatics");
    return s_cdo;
}

// The gun's fire sound and muzzle flash, on this peer's copy of it.
void FireLook(void* gun) {
    struct Arr { void** data; int32_t num, max; };
    Arr* const set = Field<Arr>(gun, L"audioset_bulletPrimary");
    int32_t* const counter = Field<int32_t>(gun, L"audiosetCounter_bulletPrimary");
    if (set && set->data && set->num > 0) {
        const int32_t i = counter ? ((*counter % set->num) + set->num) % set->num : 0;
        if (counter) *counter = i + 1;
        void* const audio = set->data[i];
        ue_wrap::ParamFrame f(audio && R::IsLive(audio) ? R::FindDispatchFunctionCached(R::ClassOf(audio), L"Play") : nullptr);
        if (f.valid()) ue_wrap::Call(audio, f);
    }
    void* const* const flash = Field<void*>(gun, L"muzzleFlash");
    void* const* const muzzle = Field<void*>(gun, L"muzzle");
    void* const gs = Statics();
    if (flash && *flash && muzzle && *muzzle && gs) {
        ue_wrap::ParamFrame f(R::FindFunction(R::ClassOf(gs), L"SpawnEmitterAttached"));
        if (f.valid()) {
            f.Set<void*>(L"EmitterTemplate", *flash);
            f.Set<void*>(L"AttachToComponent", *muzzle);
            f.Set<FVector>(L"Scale", FVector{1.f, 1.f, 1.f});
            f.Set<bool>(L"bAutoDestroy", true);
            f.Set<bool>(L"bAutoActivate", true);
            ue_wrap::Call(gs, f);
        }
    }
}

// A bullet hole and the struck material's impact sound where a pellet landed.
void Impact(void* ctx, const ue_wrap::trace::Hit& hit) {
    void* const gs = Statics();
    static void* s_decal = nullptr;
    if (!s_decal || !R::IsLive(s_decal)) s_decal = R::FindObject(L"inst_decalgunshot");
    if (gs && s_decal) {
        ue_wrap::ParamFrame f(R::FindFunction(R::ClassOf(gs), L"SpawnDecalAtLocation"));
        if (f.valid()) {
            const float yaw = std::atan2(-hit.normal.Y, -hit.normal.X) * 57.2957795f;
            const float pitch = std::asin(std::fmax(-1.f, std::fmin(1.f, -hit.normal.Z))) * 57.2957795f;
            f.Set<void*>(L"WorldContextObject", ctx);
            f.Set<void*>(L"DecalMaterial", s_decal);
            f.Set<FVector>(L"DecalSize", FVector{2.f, 5.f, 5.f});
            f.Set<FVector>(L"Location", hit.point);
            f.Set<ue_wrap::FRotator>(L"Rotation", ue_wrap::FRotator{pitch, yaw, 0.f});
            f.Set<float>(L"LifeSpan", 30.f);
            if (ue_wrap::Call(gs, f)) ++g_holes;
        }
    }
    // The material's impact sound, as the game's own physSound names it.
    static void* s_lib = nullptr;
    static void* s_physSound = nullptr;
    if (!s_lib || !s_physSound) {
        s_lib = R::FindClassDefaultObject(L"lib_C");
        if (void* cls = R::FindClass(L"lib_C")) s_physSound = R::FindFunction(cls, L"physSound");
    }
    if (!s_lib || !s_physSound || !hit.physMaterial || !R::IsLive(hit.physMaterial)) return;
    ue_wrap::ParamFrame f(s_physSound);
    f.Set<void*>(L"PhysMat", hit.physMaterial);
    f.Set<void*>(L"__WorldContext", ctx);
    if (!ue_wrap::Call(s_lib, f) || !f.Get<bool>(L"return")) return;
    struct Head { void* step; void* impact; void* soft; void* damaged; };
    void* const impact = f.Get<Head>(L"Data").impact;
    if (impact && R::IsLive(impact)) E::PlaySoundAtLocation(ctx, impact, hit.point, nullptr, 1.f, 1.f);
    // The material's impact particles (the struct's particles_damage), at the hit, as the shot spawns them.
    static int32_t s_partOff = -2;
    if (s_partOff == -2) {
        void* const st = R::FindObject(L"struct_physSound");
        s_partOff = st ? ue_wrap::reflection::FindPropertyOffsetByPrefix(st, L"particles_damage_") : -1;
        if (s_partOff < 0) UE_LOGW("gun_sync: struct_physSound's particles_damage not found -- impacts play no particles");
    }
    const int32_t dataOff = f.ParamOffset(L"Data");
    void* const part = s_partOff >= 0 && dataOff >= 0 ? *reinterpret_cast<void* const*>(static_cast<const uint8_t*>(f.data()) + dataOff + s_partOff) : nullptr;
    if (!part || !R::IsLive(part) || !gs) return;
    ue_wrap::ParamFrame e(R::FindFunction(R::ClassOf(gs), L"SpawnEmitterAtLocation"));
    if (!e.valid()) return;
    const float yaw = std::atan2(hit.normal.Y, hit.normal.X) * 57.2957795f;
    const float pitch = std::asin(std::fmax(-1.f, std::fmin(1.f, hit.normal.Z))) * 57.2957795f;
    e.Set<void*>(L"WorldContextObject", ctx);
    e.Set<void*>(L"EmitterTemplate", part);
    e.Set<FVector>(L"Location", hit.point);
    e.Set<ue_wrap::FRotator>(L"Rotation", ue_wrap::FRotator{pitch, yaw, 0.f});
    e.Set<FVector>(L"Scale", FVector{1.f, 1.f, 1.f});
    e.Set<bool>(L"bAutoDestroy", true);
    if (ue_wrap::Call(gs, e)) ++g_particles;
}

// The shot as this peer shows it: the sound and flash on its copy of the gun, and each pellet's landing.
void Show(uint8_t slot, const N::GunShotPayload& p) {
    void* const gun = coop::hand_item::MirrorActorForSlot(slot);
    if (!IsGun(gun)) return;
    FireLook(gun);
    const float yaw = p.yaw / 57.2957795f, pitch = p.pitch / 57.2957795f;
    const FVector fwd{std::cos(pitch) * std::cos(yaw), std::cos(pitch) * std::sin(yaw), std::sin(pitch)};
    const FVector eye{p.x, p.y, p.z};
    std::uniform_real_distribution<float> u(-1.f, 1.f);
    const float spread = std::fmin(std::fabs(p.spread), 45.f) / 57.2957795f;
    for (int i = 0; i < p.pellets && i < kMaxPellets; ++i) {
        FVector d{fwd.X + u(g_rng) * spread, fwd.Y + u(g_rng) * spread, fwd.Z + u(g_rng) * spread};
        const float len = std::sqrt(d.X * d.X + d.Y * d.Y + d.Z * d.Z);
        if (!(len > 0.f)) continue;
        const FVector end{eye.X + d.X / len * kRangeCm, eye.Y + d.Y / len * kRangeCm, eye.Z + d.Z / len * kRangeCm};
        ue_wrap::trace::Hit hit;
        if (ue_wrap::trace::LineHitStatDyn(gun, eye, end, &hit) && hit.blocked) Impact(gun, hit);
    }
    if (++g_shown <= 6) UE_LOGI("gun_sync: slot %u's shot (%u pellet(s)) shown here", slot, p.pellets);
}

// The shooter's own hitscan shot goes out.
void OnShotPost(const sg::Call& c) {
    if (c.tag != kTagShot || !(IsHost() || IsClient()) || !g_session->connected()) return;
    if (!IsGun(c.object) || c.object != coop::hand_item::LocalHandActor()) return;
    ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(c.object), L"getView"));
    if (!f.valid() || !ue_wrap::Call(c.object, f)) return;
    const FVector eye = f.Get<FVector>(L"outLocation");
    const ue_wrap::FRotator rot = f.Get<ue_wrap::FRotator>(L"outRotation");
    const int32_t* const pellets = Field<int32_t>(c.object, L"bulletAmount");
    const float* const spread = Field<float>(c.object, L"bulletSpread");
    N::GunShotPayload p{};
    p.slot = static_cast<uint8_t>(coop::players::Registry::Get().LocalPeerId());
    p.pellets = static_cast<uint8_t>(pellets ? (*pellets < 1 ? 1 : *pellets > kMaxPellets ? kMaxPellets : *pellets) : 1);
    p.x = eye.X;
    p.y = eye.Y;
    p.z = eye.Z;
    p.pitch = rot.Pitch;
    p.yaw = rot.Yaw;
    p.spread = spread ? *spread : 0.f;
    if (g_session->SendReliable(N::ReliableKind::GunShot, &p, sizeof(p)) && ++g_sent <= 4)
        UE_LOGI("gun_sync: %s its shot sent (%u pellet(s))", IsHost() ? "HOST" : "CLIENT", p.pellets);
}

// This peer's own crossbow fires: the bolt it begins inside is the shooter's, and goes out.
sg::Verdict OnBoltFirePre(const sg::Call& c) {
    if (c.tag == kTagBoltFire && c.object == coop::hand_item::LocalHandActor()) ++g_inBoltFire;
    return sg::Verdict::Run;
}
void OnBoltFirePost(const sg::Call& c) {
    if (c.tag == kTagBoltFire && c.object == coop::hand_item::LocalHandActor() && g_inBoltFire > 0) --g_inBoltFire;
}
sg::Verdict OnBoltBeginPre(const sg::Call& c) {
    if (c.tag != kTagBoltBegin || g_flyingCopy || g_inBoltFire <= 0 || !c.object) return sg::Verdict::Run;
    if (!(IsHost() || IsClient()) || !g_session->connected()) return sg::Verdict::Run;
    const FVector* const vel = Field<FVector>(c.object, L"velocity");
    FVector at{};
    if (!vel || !E::TryGetActorLocation(c.object, at)) return sg::Verdict::Run;
    N::BoltShotPayload p{};
    p.slot = static_cast<uint8_t>(coop::players::Registry::Get().LocalPeerId());
    p.kind = R::NameEquals(R::NameOf(R::ClassOf(c.object)), L"crossbowBolt_zeus_C") ? kKindZeus : kKindBolt;
    p.loc[0] = at.X;
    p.loc[1] = at.Y;
    p.loc[2] = at.Z;
    p.vel[0] = vel->X;
    p.vel[1] = vel->Y;
    p.vel[2] = vel->Z;
    if (g_session->SendReliable(N::ReliableKind::BoltShot, &p, sizeof(p)) && ++g_bolts <= 4)
        UE_LOGI("gun_sync: %s its crossbow bolt sent", IsHost() ? "HOST" : "CLIENT");
    return sg::Verdict::Run;
}

// A copy of `slot`'s bolt, flown here: owned by this peer's copy of that player's crossbow, its view camera off.
void FlyBolt(uint8_t slot, const N::BoltShotPayload& p) {
    void* const gun = coop::hand_item::MirrorActorForSlot(slot);
    if (!IsGun(gun)) return;
    void* const cls = R::FindClass(p.kind == kKindZeus ? L"crossbowBolt_zeus_C" : L"crossbowBolt_C");
    if (!cls) return;
    const FVector at{p.loc[0], p.loc[1], p.loc[2]};
    const float speed = std::sqrt(p.vel[0] * p.vel[0] + p.vel[1] * p.vel[1] + p.vel[2] * p.vel[2]);
    const ue_wrap::FRotator rot{speed > 0.f ? std::asin(p.vel[2] / speed) * 57.2957795f : 0.f,
                                std::atan2(p.vel[1], p.vel[0]) * 57.2957795f, 0.f};
    void* const bolt = E::BeginDeferredSpawn(cls, at, rot);
    if (!bolt) return;
    if (FVector* const v = Field<FVector>(bolt, L"velocity")) *v = FVector{p.vel[0], p.vel[1], p.vel[2]};
    if (bool* const cam = Field<bool>(bolt, L"viewcam")) *cam = false;
    ue_wrap::ParamFrame o(R::FindDispatchFunctionCached(R::ClassOf(bolt), L"SetOwner"));
    if (o.valid() && o.Set<void*>(L"NewOwner", gun)) ue_wrap::Call(bolt, o);
    g_flyingCopy = true;
    const bool ok = E::FinishDeferredSpawn(bolt, at, rot);
    g_flyingCopy = false;
    if (ok && ++g_boltCopies <= 6) UE_LOGI("gun_sync: slot %u's crossbow bolt flown here", slot);
}

// This peer's own plunger is thrown: the projectile it begins inside is the thrower's, and goes out.
sg::Verdict OnPlungerThrowPre(const sg::Call& c) {
    if (c.tag == kTagPlungerThrow && c.object == coop::hand_item::LocalHandActor()) ++g_inPlungerThrow;
    return sg::Verdict::Run;
}
void OnPlungerThrowPost(const sg::Call& c) {
    if (c.tag == kTagPlungerThrow && g_inPlungerThrow > 0) --g_inPlungerThrow;
}
bool IsPlungerCopy(void* o) {
    for (const PlungerCopy& f : g_plungerFlights)
        if (f.actor.Raw() == o) return true;
    return false;
}
// A copy's own begin play (its 2D swing, heard by every player as its own) is not run: its velocity is set here. The
// thrower's own begins its flight, and the flight goes out.
sg::Verdict OnPlungerBeginPre(const sg::Call& c) {
    if (c.tag != kTagPlungerBegin || !c.object) return sg::Verdict::Run;
    if (g_flyingPlunger) return sg::Verdict::Cancel;
    if (g_inPlungerThrow <= 0 || !(IsHost() || IsClient()) || !g_session->connected()) return sg::Verdict::Run;
    const FVector* const vel = Field<FVector>(c.object, L"vel");
    FVector at{};
    if (!vel || !E::TryGetActorLocation(c.object, at)) return sg::Verdict::Run;
    N::BoltShotPayload p{};
    p.slot = static_cast<uint8_t>(coop::players::Registry::Get().LocalPeerId());
    p.kind = kKindPlunger;
    p.loc[0] = at.X;
    p.loc[1] = at.Y;
    p.loc[2] = at.Z;
    p.vel[0] = vel->X;
    p.vel[1] = vel->Y;
    p.vel[2] = vel->Z;
    if (g_session->SendReliable(N::ReliableKind::BoltShot, &p, sizeof(p)) && ++g_plungers <= 4)
        UE_LOGI("gun_sync: %s its thrown plunger sent", IsHost() ? "HOST" : "CLIENT");
    return sg::Verdict::Run;
}
// A copy's tick (its trace, whose hit would stick a second plunger) is not run: the flight is its body's own.
sg::Verdict OnPlungerTickPre(const sg::Call& c) {
    return c.tag == kTagPlungerTick && IsPlungerCopy(c.object) ? sg::Verdict::Cancel : sg::Verdict::Run;
}

// The rotation the projectile's tick gives it: its up along the velocity (makeRotationFromAxes(cross(cross(v, z), v),
// cross(v, z), v)).
ue_wrap::FRotator AlongVelocity(const FVector& v) {
    constexpr float kDeg = 57.2957795f;
    const float n = std::sqrt(v.X * v.X + v.Y * v.Y + v.Z * v.Z);
    if (n <= 0.f) return {};
    const FVector d{v.X / n, v.Y / n, v.Z / n};
    FVector x{-d.Z * d.X, -d.Z * d.Y, 1.f - d.Z * d.Z};   // z less its part along d
    const float xn = std::sqrt(x.X * x.X + x.Y * x.Y + x.Z * x.Z);
    if (xn < 1e-4f) return {d.Z > 0.f ? 0.f : 180.f, 0.f, 0.f};   // straight up or down
    x = {x.X / xn, x.Y / xn, x.Z / xn};
    const float yh = std::sqrt(d.X * d.X + d.Y * d.Y);
    const FVector y{d.Y / yh, -d.X / yh, 0.f};   // cross(d, z)
    const float pitch = std::atan2(x.Z, std::sqrt(x.X * x.X + x.Y * x.Y));
    const float yaw = std::atan2(x.Y, x.X);
    const FVector sy{-std::sin(yaw), std::cos(yaw), 0.f};   // the Y axis of (pitch, yaw, 0)
    const float roll = std::atan2(d.X * sy.X + d.Y * sy.Y + d.Z * sy.Z, y.X * sy.X + y.Y * sy.Y);
    return {pitch * kDeg, yaw * kDeg, roll * kDeg};
}

// A copy of `slot`'s thrown plunger, flown here: its body given the thrower's velocity, its tick refused.
void FlyPlunger(uint8_t slot, const N::BoltShotPayload& p) {
    void* const cls = R::FindClass(L"plungerProjectile_C");
    const FVector v{p.vel[0], p.vel[1], p.vel[2]};
    const float speed = std::sqrt(v.X * v.X + v.Y * v.Y + v.Z * v.Z);
    if (!cls || !(speed > 1.f) || !std::isfinite(speed)) return;
    const FVector at{p.loc[0] + v.X / speed * kPlungerLead, p.loc[1] + v.Y / speed * kPlungerLead,
                     p.loc[2] + v.Z / speed * kPlungerLead};
    const ue_wrap::FRotator rot = AlongVelocity(v);
    void* const copy = E::BeginDeferredSpawn(cls, at, rot);
    if (!copy) return;
    if (FVector* const f = Field<FVector>(copy, L"vel")) *f = v;
    PlungerCopy flight;
    flight.actor.Set(copy);
    flight.v0 = v;
    flight.bornMs = ::GetTickCount64();
    g_plungerFlights.push_back(flight);
    g_flyingPlunger = true;
    const bool ok = E::FinishDeferredSpawn(copy, at, rot);
    g_flyingPlunger = false;
    void* const* const sphere = ok ? Field<void*>(copy, L"sphere") : nullptr;
    const bool flies = sphere && *sphere && E::SetComponentLinearVelocity(*sphere, v.X, v.Y, v.Z);
    if (ok && ++g_plungerCopies <= 6) UE_LOGI("gun_sync: slot %u's thrown plunger flown here (flies=%d)", slot, flies ? 1 : 0);
}

// The plunger copies in flight: one whose flight turned or slowed (it struck something; the thrower's stuck plunger
// stands there, the host's) or outlived its life ends.
void TickPlungerFlights() {
    if (g_plungerFlights.empty()) return;
    const uint64_t now = ::GetTickCount64();
    for (size_t i = 0; i < g_plungerFlights.size();) {
        PlungerCopy& f = g_plungerFlights[i];
        void* const a = f.actor.Get();
        bool end = !a;
        if (a && now >= f.bornMs + 100) {
            const FVector v = E::GetActorVelocity(a);
            const float s0 = std::sqrt(f.v0.X * f.v0.X + f.v0.Y * f.v0.Y + f.v0.Z * f.v0.Z);
            const float s = std::sqrt(v.X * v.X + v.Y * v.Y + v.Z * v.Z);
            const float along = v.X * f.v0.X + v.Y * f.v0.Y + v.Z * f.v0.Z;
            end = now >= f.bornMs + kPlungerLifeMs || s < 0.4f * s0 || along < 0.5f * s * s0;
        }
        if (end) {
            if (a) {
                E::DestroyActor(a);
                ++g_plungerLanded;
            }
            g_plungerFlights[i] = g_plungerFlights.back();
            g_plungerFlights.pop_back();
            continue;
        }
        ++i;
    }
}

// A kavotia's or Igetis gun's fire body running on this machine for its own player, the shot classes it fires and the
// shots there before it.
int g_inShotGunFire = 0;
constexpr const wchar_t* kShotClasses[] = {L"kavotiaShot_C", L"tentacleBallShot_C", L"doohickeyLazer_C", L"prop_sonicGun_C",
                                           L"ceilingstars_C", L"erieDrag_C"};
constexpr uint8_t kShotDoohickey = 2, kShotSonic = 3, kShotDrag = 5;   // the sonic gun's row is a blast, not a class the host spawns
uint64_t g_shotAskAt[N::kMaxPeers] = {};
uint32_t g_shotsAsked = 0, g_shotsFired = 0;
std::vector<void*> g_shotsBefore;
void ListShots(std::vector<void*>& out) {
    out.clear();
    for (const wchar_t* cls : kShotClasses)
        for (void* o : cls == kShotClasses[kShotSonic] ? std::vector<void*>{} : R::FindObjectsByClass(cls))
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) out.push_back(o);
}
// CLIENT: its own doohickey's fire is refused and its laser asked of the host, from where its player's eyes look.
sg::Verdict OnDoohickeyFirePre(const sg::Call& c) {
    if (c.tag != kTagDoohickeyFire || !IsClient() || !g_session->connected() || c.object != coop::hand_item::LocalHandActor())
        return sg::Verdict::Run;
    void* const me = coop::players::Registry::Get().Local();
    // The gun's own start: its character's eyes viewpoint.
    static void* s_eyesFn = nullptr;
    if (!s_eyesFn)
        if (void* const cls = R::FindClass(L"Actor")) s_eyesFn = R::FindFunction(cls, L"GetActorEyesViewPoint");
    ue_wrap::ParamFrame f(s_eyesFn);
    if (!me || !f.valid() || !ue_wrap::Call(me, f)) return sg::Verdict::Run;
    const ue_wrap::FVector eye = f.Get<ue_wrap::FVector>(L"OutLocation");
    const ue_wrap::FRotator aim = f.Get<ue_wrap::FRotator>(L"OutRotation");
    N::GunShotAskPayload p{};
    p.shot = kShotDoohickey;
    p.locX = eye.X;
    p.locY = eye.Y;
    p.locZ = eye.Z;
    p.pitch = aim.Pitch;
    p.yaw = aim.Yaw;
    p.roll = 0.f;
    if (g_session->SendReliable(N::ReliableKind::GunShotAsk, &p, sizeof(p)) && ++g_shotsAsked <= 6)
        UE_LOGI("gun_sync: CLIENT its doohickey's laser at (%.0f, %.0f, %.0f) -- asked of the host", p.locX, p.locY, p.locZ);
    return sg::Verdict::Cancel;
}

// CLIENT: its own sonic blast ran here (its own knockback, sound and wave); its eye and aim go to the host.
void OnSonicPost(const sg::Call& c) {
    if (c.tag != kTagSonic || !IsClient() || !g_session->connected() || c.object != coop::hand_item::LocalHandActor()) return;
    void* const me = coop::players::Registry::Get().Local();
    static void* s_eyesFn = nullptr;
    if (!s_eyesFn)
        if (void* const cls = R::FindClass(L"Actor")) s_eyesFn = R::FindFunction(cls, L"GetActorEyesViewPoint");
    ue_wrap::ParamFrame f(s_eyesFn);
    if (!me || !f.valid() || !ue_wrap::Call(me, f)) return;
    const ue_wrap::FVector eye = f.Get<ue_wrap::FVector>(L"OutLocation");
    const ue_wrap::FRotator aim = f.Get<ue_wrap::FRotator>(L"OutRotation");
    N::GunShotAskPayload p{};
    p.shot = kShotSonic;
    p.locX = eye.X;
    p.locY = eye.Y;
    p.locZ = eye.Z;
    p.pitch = aim.Pitch;
    p.yaw = aim.Yaw;
    if (g_session->SendReliable(N::ReliableKind::GunShotAsk, &p, sizeof(p)) && ++g_shotsAsked <= 6)
        UE_LOGI("gun_sync: CLIENT its sonic blast at (%.0f, %.0f, %.0f) -- asked of the host", p.locX, p.locY, p.locZ);
}

// HOST: the sonic gun's push and damage, as its own blast does them, on the physics props within its radius of `eye`. Each
// takes the aim times 7500 and the gun's force, scaled by how squarely it lies ahead and by (1 - distance / 10 m) cubed,
// over (mass / 100 + 1); an object takes that falloff of the gun's damage. Level geometry between the eye and the prop
// shields it, as the blast's own trace does (to the prop's place, where the blast traces to its nearest point).
int SonicBlast(const ue_wrap::FVector& eye, const ue_wrap::FRotator& aim) {
    void* const cdo = R::FindClassDefaultObject(L"prop_sonicGun_C");
    const auto fieldOr = [cdo](const wchar_t* n, float d) {
        const int32_t off = cdo ? R::FindPropertyOffset(R::ClassOf(cdo), n) : -1;
        return off >= 0 ? *reinterpret_cast<const float*>(static_cast<const char*>(cdo) + off) : d;
    };
    const float radius = std::fmin(fieldOr(L"radius", 500.f), 2000.f), force = fieldOr(L"forceMultiply", 1.f),
                damage = fieldOr(L"damage", 0.f);
    constexpr float kDeg = 0.017453292f;
    const ue_wrap::FVector fwd{std::cos(aim.Pitch * kDeg) * std::cos(aim.Yaw * kDeg), std::cos(aim.Pitch * kDeg) * std::sin(aim.Yaw * kDeg),
                               std::sin(aim.Pitch * kDeg)};
    std::vector<void*> props;
    if (void* const base = R::FindClass(L"prop_C"))
        ue_wrap::object_index::ForEachInstanceOfKind(
            base, [](void* ctx, void* o, int32_t) { static_cast<std::vector<void*>*>(ctx)->push_back(o); }, &props);
    static void* s_massFn = nullptr;
    if (!s_massFn)
        if (void* const pc = R::FindClass(L"PrimitiveComponent")) s_massFn = R::FindFunction(pc, L"GetMass");
    int pushed = 0;
    for (void* o : props) {
        ue_wrap::FVector at{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, at)) continue;
        const ue_wrap::FVector d{at.X - eye.X, at.Y - eye.Y, at.Z - eye.Z};
        const float dist = std::sqrt(d.X * d.X + d.Y * d.Y + d.Z * d.Z);
        if (dist > radius || dist < 1.f || !E::IsActorRootSimulatingPhysics(o)) continue;
        // The blast's own sight test: level geometry between the eye and the prop shields it.
        static constexpr uint8_t kStatic[] = {0};
        ue_wrap::trace::Hit wall{};
        // A prop's origin may sit at its base on the floor: the test aims 20 cm above it and stops 10 cm short.
        const ue_wrap::FVector up{at.X, at.Y, at.Z + 20.f};
        const ue_wrap::FVector to{up.X - (up.X - eye.X) * 10.f / dist, up.Y - (up.Y - eye.Y) * 10.f / dist, up.Z - (up.Z - eye.Z) * 10.f / dist};
        if (!ue_wrap::trace::LineHitForObjects(o, eye, to, kStatic, 1, nullptr, 0, &wall) || wall.blocked) continue;
        const float fall = std::pow(1.f - std::fmin(dist, 1000.f) / 1000.f, 3.f);
        const float ahead = std::fmax(0.f, (d.X * fwd.X + d.Y * fwd.Y + d.Z * fwd.Z) / dist);
        ue_wrap::ParamFrame mf(s_massFn);
        void* const root = E::RootComponentOf(o);
        const float mass = root && mf.valid() && ue_wrap::Call(root, mf) ? mf.Get<float>(L"ReturnValue") : 100.f;
        const float k = 7500.f * ahead * fall / (mass / 100.f + 1.f) * force;
        ue_wrap::FVector lin{}, ang{};
        if (k > 0.f && E::GetActorRootPhysicsVelocity(o, lin, ang)) {
            E::SetActorRootPhysicsVelocity(o, ue_wrap::FVector{lin.X + fwd.X * k, lin.Y + fwd.Y * k, lin.Z + fwd.Z * k}, ang);
            ++pushed;
        }
        if (damage > 0.f && fall > 0.f) {
            ue_wrap::ParamFrame df(R::FindDispatchFunctionCached(R::ClassOf(o), L"addDamage"));
            if (df.valid() && df.Set<float>(L"damage", damage * fall)) ue_wrap::Call(o, df);
        }
    }
    return pushed;
}

sg::Verdict OnShotGunFirePre(const sg::Call& c) {
    if (c.tag == kTagShotGunFire && IsClient() && c.object == coop::hand_item::LocalHandActor()) {
        ++g_inShotGunFire;
        ListShots(g_shotsBefore);
    }
    return sg::Verdict::Run;
}
// CLIENT: the shot its own fire made is removed here and asked of the host, which fires it for every peer.
void OnShotGunFirePost(const sg::Call& c) {
    if (c.tag != kTagShotGunFire || g_inShotGunFire <= 0) return;
    --g_inShotGunFire;
    if (!IsClient() || !g_session->connected()) return;
    std::vector<void*> now;
    ListShots(now);
    for (void* a : now) {
        if (std::find(g_shotsBefore.begin(), g_shotsBefore.end(), a) != g_shotsBefore.end()) continue;
        int shot = -1;
        for (int i = 0; i < static_cast<int>(std::size(kShotClasses)); ++i)
            if (R::NameEquals(R::NameOf(R::ClassOf(a)), kShotClasses[i])) shot = i;
        ue_wrap::FVector at{};
        ue_wrap::FRotator rot{};
        if (shot < 0 || !E::TryGetActorLocation(a, at) || !E::TryGetActorRotation(a, rot)) continue;
        N::GunShotAskPayload p{};
        p.shot = static_cast<uint8_t>(shot);
        p.locX = at.X;
        p.locY = at.Y;
        p.locZ = at.Z;
        p.pitch = rot.Pitch;
        p.yaw = rot.Yaw;
        p.roll = rot.Roll;
        E::DestroyActor(a);
        if (g_session->SendReliable(N::ReliableKind::GunShotAsk, &p, sizeof(p)) && ++g_shotsAsked <= 6)
            UE_LOGI("gun_sync: CLIENT its %ls at (%.0f, %.0f, %.0f) -- asked of the host", kShotClasses[shot], p.locX, p.locY, p.locZ);
    }
    g_shotsBefore.clear();
}

}  // namespace

void OnGunShotAsk(int senderSlot, const N::GunShotAskPayload& p) {
    if (!IsHost() || senderSlot < 1 || senderSlot >= static_cast<int>(N::kMaxPeers) || p.shot >= std::size(kShotClasses)) return;
    const float v[] = {p.locX, p.locY, p.locZ, p.pitch, p.yaw, p.roll};
    for (float x : v)
        if (!std::isfinite(x) || std::fabs(x) > N::kMaxCoord) return;
    coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(static_cast<uint8_t>(senderSlot));
    ue_wrap::FVector body{};
    const bool atBody = rp && rp->valid() && E::TryGetActorLocation(rp->GetActor(), body) &&
                      (p.locX - body.X) * (p.locX - body.X) + (p.locY - body.Y) * (p.locY - body.Y) +
                              (p.locZ - body.Z) * (p.locZ - body.Z) <= 600.f * 600.f;
    const uint64_t now = ::GetTickCount64();
    if (!atBody || (g_shotAskAt[senderSlot] && now < g_shotAskAt[senderSlot] + 200)) {
        UE_LOGI("gun_sync: HOST refused slot %d's %ls (%s)", senderSlot, kShotClasses[p.shot], atBody ? "too soon" : "not at its body");
        return;
    }
    g_shotAskAt[senderSlot] = now;
    if (p.shot == kShotSonic) {
        const int pushed = SonicBlast(ue_wrap::FVector{p.locX, p.locY, p.locZ}, ue_wrap::FRotator{p.pitch, p.yaw, 0.f});
        if (++g_shotsFired <= 6) UE_LOGI("gun_sync: HOST ran slot %d's sonic blast (%d props pushed)", senderSlot, pushed);
        return;
    }
    void* const cls = R::FindClass(kShotClasses[p.shot]);
    const ue_wrap::FVector at{p.locX, p.locY, p.locZ};
    const ue_wrap::FRotator rot{p.pitch, p.yaw, p.roll};
    void* const a = cls ? E::BeginDeferredSpawn(cls, at, rot) : nullptr;
    if (a && p.shot == kShotDrag) {   // the hold's own spawn has the dragged Erie follow its velocity
        int32_t off = -1;
        uint8_t mask = 0;
        if (R::FindBoolProperty(R::ClassOf(a), L"followVelocity", off, mask) && off >= 0) *(static_cast<uint8_t*>(a) + off) |= mask;
    }
    const bool ok = a && E::FinishDeferredSpawn(a, at, rot);
    if (ok && ++g_shotsFired <= 6) UE_LOGI("gun_sync: HOST fired slot %d's %ls", senderSlot, kShotClasses[p.shot]);
}

void Install(N::Session* session) {
    g_session = session;
    if (g_watched) return;
    g_watched = true;
    if (!sg::WatchName(kRowShot, kTagShot, nullptr, &OnShotPost) ||
        !sg::WatchName(kRowBoltFire, kTagBoltFire, &OnBoltFirePre, &OnBoltFirePost) ||
        !sg::WatchName(kRowBoltBegin, kTagBoltBegin, &OnBoltBeginPre, nullptr) ||
        !sg::WatchName(kRowPlungerThrow, kTagPlungerThrow, &OnPlungerThrowPre, &OnPlungerThrowPost) ||
        !sg::WatchName(kRowPlungerBegin, kTagPlungerBegin, &OnPlungerBeginPre, nullptr) ||
        !sg::WatchName(kRowPlungerTick, kTagPlungerTick, &OnPlungerTickPre, nullptr) ||
        !sg::WatchName(kRowKavotiaFire, kTagShotGunFire, &OnShotGunFirePre, &OnShotGunFirePost) ||
        !sg::WatchName(kRowIgetisFire, kTagShotGunFire, &OnShotGunFirePre, &OnShotGunFirePost) ||
        !sg::WatchName(kRowDoohickeyFire, kTagDoohickeyFire, &OnDoohickeyFirePre, nullptr) ||
        !sg::WatchName(kRowSonicBlast, kTagSonic, nullptr, &OnSonicPost) ||
        !sg::WatchName(kRowStarsUse, kTagShotGunFire, &OnShotGunFirePre, &OnShotGunFirePost) ||
        !sg::WatchName(kRowEvilHit, kTagShotGunFire, &OnShotGunFirePre, &OnShotGunFirePost))
        UE_LOGE("gun_sync: a watch on the fun gun's shot, the crossbow's bolt or the plunger's throw was refused");
}

void Tick() {
    TickPlungerFlights();
    if (!g_watched || g_settled) return;
    sg::ResolvePendingNames();
    if (!sg::NameWatchSettled(kRowShot, kTagShot) || !sg::NameWatchSettled(kRowBoltFire, kTagBoltFire) ||
        !sg::NameWatchSettled(kRowBoltBegin, kTagBoltBegin) || !sg::NameWatchSettled(kRowPlungerThrow, kTagPlungerThrow) ||
        !sg::NameWatchSettled(kRowPlungerBegin, kTagPlungerBegin) || !sg::NameWatchSettled(kRowPlungerTick, kTagPlungerTick))
        return;
    g_settled = true;
    if (sg::NameWatchLive(kRowShot, kTagShot) && sg::NameWatchLive(kRowBoltFire, kTagBoltFire) &&
        sg::NameWatchLive(kRowBoltBegin, kTagBoltBegin) && sg::NameWatchLive(kRowPlungerThrow, kTagPlungerThrow) &&
        sg::NameWatchLive(kRowPlungerBegin, kTagPlungerBegin) && sg::NameWatchLive(kRowPlungerTick, kTagPlungerTick))
        UE_LOGI("gun_sync: the watches on the fun gun's shot, the crossbow's bolt and the plunger's throw are live");
    else
        UE_LOGE("gun_sync: a gun watch is not live -- a shot, bolt or thrown plunger stays the shooter's to see and hear");
}

void OnShot(int senderSlot, const N::GunShotPayload& in) {
    N::GunShotPayload p = in;
    if (IsHost()) {
        if (senderSlot <= 0 || senderSlot >= static_cast<int>(N::kMaxPeers)) return;
        const uint64_t now = ::GetTickCount64();
        if (g_lastAt[senderSlot] && now < g_lastAt[senderSlot] + kMinGapMs) {
            ++g_dropped;
            return;
        }
        g_lastAt[senderSlot] = now;
        p.slot = static_cast<uint8_t>(senderSlot);
        Show(p.slot, p);
        g_session->SendReliable(N::ReliableKind::GunShot, &p, sizeof(p), senderSlot);
        return;
    }
    if (!IsClient() || senderSlot != 0 || p.slot >= N::kMaxPeers) return;
    if (p.slot == static_cast<uint8_t>(coop::players::Registry::Get().LocalPeerId())) return;
    Show(p.slot, p);
}

void OnBolt(int senderSlot, const N::BoltShotPayload& in) {
    N::BoltShotPayload p = in;
    if (p.kind > kKindPlunger) return;
    const bool plunger = p.kind == kKindPlunger;
    if (IsHost()) {
        if (senderSlot <= 0 || senderSlot >= static_cast<int>(N::kMaxPeers)) return;
        if (plunger) {
            // The held plunger is destroyed by its own throw, so the hand's record may already be empty: the pace bounds it.
            const uint64_t now = ::GetTickCount64();
            if (g_lastPlungerAt[senderSlot] && now < g_lastPlungerAt[senderSlot] + kPlungerGapMs) return;
            g_lastPlungerAt[senderSlot] = now;
        } else if (!coop::hand_item::HeldClassIsA(static_cast<uint8_t>(senderSlot), L"prop_funGun_crossbow_C")) {
            return;
        }
        p.slot = static_cast<uint8_t>(senderSlot);
        if (plunger) FlyPlunger(p.slot, p);
        else FlyBolt(p.slot, p);
        g_session->SendReliable(N::ReliableKind::BoltShot, &p, sizeof(p), senderSlot);
        return;
    }
    if (!IsClient() || senderSlot != 0 || p.slot >= N::kMaxPeers) return;
    if (p.slot == static_cast<uint8_t>(coop::players::Registry::Get().LocalPeerId())) return;
    if (plunger) FlyPlunger(p.slot, p);
    else FlyBolt(p.slot, p);
}

bool IsCopyDamager(void* damager) { return IsGun(damager); }

uint32_t Bolts() { return g_bolts; }
uint32_t BoltCopies() { return g_boltCopies; }
uint32_t Plungers() { return g_plungers; }
uint32_t PlungerCopies() { return g_plungerCopies; }
uint32_t PlungersLanded() { return g_plungerLanded; }

uint32_t Sent() { return g_sent; }
uint32_t Shown() { return g_shown; }
uint32_t Holes() { return g_holes; }
uint32_t Particles() { return g_particles; }

void OnDisconnect() {
    if (g_sent || g_shown || g_dropped)
        UE_LOGI("gun_sync: session end -- shots sent %u, shown %u, bullet holes %u, a client's past the pace %u", g_sent,
                g_shown, g_holes, g_dropped);
    g_sent = g_shown = g_holes = g_dropped = g_particles = g_bolts = g_boltCopies = 0;
    if (g_plungers || g_plungerCopies)
        UE_LOGI("gun_sync: session end -- plungers thrown %u, others' flown here %u", g_plungers, g_plungerCopies);
    g_plungers = g_plungerCopies = g_plungerLanded = 0;
    g_inBoltFire = g_inPlungerThrow = 0;
    for (uint64_t& t : g_lastAt) t = 0;
    for (uint64_t& t : g_lastPlungerAt) t = 0;
    for (PlungerCopy& f : g_plungerFlights)
        if (void* const a = f.actor.Get()) E::DestroyActor(a);
    g_plungerFlights.clear();
}

}  // namespace coop::gun_sync
