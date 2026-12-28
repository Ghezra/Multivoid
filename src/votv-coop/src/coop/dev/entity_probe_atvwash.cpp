// coop/dev/entity_probe_atvwash.cpp -- the entity probe's atvwash mode: a guest's pressure washer, filled from a bucket,
// on an ATV the host syncs and on one another client drives (coop/interactables/atv_wash).

#include "atv_seat.h"
#include "atv_spawn_near.h"
#include "coop/dev/drill_hand.h"
#include "coop/dev/director/stand_check.h"
#include "entity_probe_detail.h"   // co-located private header
#include "coop/interactables/atv_sync.h"
#include "coop/interactables/atv_wash.h"
#include "coop/net/session.h"
#include "coop/player/hand_item.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"
#include "coop/props/bucket_sync.h"
#include "ue_wrap/actors/bucket.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/core/trace.h"
#include "ue_wrap/devices/atv.h"
#include "ue_wrap/devices/atv_condition.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/facts/function_row.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <string>

namespace coop::dev::entity_probe::detail {

namespace E = ue_wrap::engine;
namespace R = ue_wrap::reflection;
namespace AC = ue_wrap::atv_condition;

// The atvwash arm, on one shared clock: the host spawns an ATV on open floor by it once both guests are ready and dirties
// it 8 s on (the save's own may stand where no guest can), and T is each peer's first sight of that dirt. Slot 1, T+2 s: beside the ATV,
// an empty washer in hand. HOST T+8: a bucket with 50 of water by slot 1. Slot 1, T+14-18: its right button on the bucket
// eight times; T+20-32: its left button held at the ATV. HOST T+35-47: the same with a washer of its own, the measure of what
// the game's washer does to an ATV with no other machine in it. Slot 1, T+50-60: strokes of a sponge made twenty times as
// strong; HOST T+63: the first verdict. Slot 2, T+64: it sits in the ATV and, its syncer, sets the dirt to 1 at T+76; slot 1,
// T+80-90: the sponge again. HOST T+94: the second. Slot 2, T+95: dirt 1 again;
// HOST T+99: its own wash of it, the third at T+104. Every peer, each 2 s (`[AWASH]`): the dirt, the syncer, what its own took.
bool AtvWashMode() { return ArmIs("atvwash"); }

float AwFloat(void* o, const wchar_t* name) {
    const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), name) : -1;
    return off >= 0 ? *reinterpret_cast<const float*>(static_cast<const char*>(o) + off) : -1.f;
}

// What a drop thrown from `eye` at a target meets first: the target, or `*what` names it.
bool AwSees(void* me, const ue_wrap::FVector& eye, const ue_wrap::FVector& atvAt, void* atv, std::wstring* what) {
    constexpr uint8_t kSolid[5] = {0, 1, 2, 3, 4};  // static, dynamic, pawn, physics body, vehicle
    ue_wrap::trace::Hit hit;
    if (!ue_wrap::trace::SphereHitForObjects(me, eye, {atvAt.X, atvAt.Y, atvAt.Z + 30.f}, 12.f, kSolid, 5, nullptr, 0, &hit)) {
        *what = L"(no trace)";
        return false;
    }
    *what = hit.actor ? R::ClassNameOf(hit.actor) : L"(nothing)";
    return hit.actor == atv;
}

bool AwHand(void* me, const wchar_t* fn) {
    void* const hand = coop::hand_item::LocalHandActor();
    ue_wrap::ParamFrame f(hand ? R::FindDispatchFunctionCached(R::ClassOf(hand), fn) : nullptr);
    return f.valid() && f.Set<void*>(L"player", me) && ue_wrap::Call(hand, f);
}

namespace {

float AwDirt(void* atv) {
    AC::Snapshot s;
    return atv && (AC::Resolved() || AC::Resolve()) && AC::Read(atv, s) ? s.bodyDirt : -1.f;
}

bool AwSetDirt(void* atv, float v) {
    AC::Snapshot s;
    if (!atv || (!AC::Resolved() && !AC::Resolve()) || !AC::Read(atv, s)) return false;
    s.bodyDirt = v;
    return AC::WriteAccumulators(atv, s) && AC::CallVerb(atv, AC::Verb::UpdDirt);
}

constexpr float kFillAim[4] = {10.f, 25.f, 0.f, 35.f};  // the next one after a fill that took nothing

struct AwFirst {
    void* actor = nullptr;
    std::wstring key;
};

// What this machine's own drops hit: the first ones said each, all counted by the class hit.
namespace sg = ue_wrap::script_gate;
UE_FACT_FN(kRowDropHit, "atv_wash_drill", L"prop_sponge_p_C",
           L"BndEvt__StaticMesh_K2Node_ComponentBoundEvent_0_ComponentHitSignature__DelegateSignature", Declared);
constexpr int kTagDropHit = 0x41574448;  // 'AWDH'
std::map<std::wstring, int> g_hits;

sg::Verdict OnDropHit(const sg::Call& c) {
    static R::ParamOffset s_actor{L"OtherActor"}, s_comp{L"OtherComp"};
    auto param = [&](R::ParamOffset& po) {
        const int32_t off = c.locals ? po.Of(c.function) : -1;
        return off >= 0 ? *reinterpret_cast<void* const*>(c.locals + off) : nullptr;
    };
    void* const other = param(s_actor);
    void* const comp = param(s_comp);
    const std::wstring cls = other && R::IsLive(other) ? R::ClassNameOf(other) : L"(none)";
    int all = 0;
    for (const auto& h : g_hits) all += h.second;
    ++g_hits[cls];
    void* const me = coop::players::Registry::Get().Local();
    ue_wrap::FVector eye{}, p{};
    if (all < 10 && me && E::ReadMainPlayerCameraLocation(me, eye) && E::TryGetActorLocation(c.object, p))
        UE_LOGI("[AWASH] a drop hit '%ls' (%ls, its part %ls) at (%.0f,%.0f,%.0f), %.0f cm from the eye%s", cls.c_str(),
                other ? R::ToString(R::NameOf(other)).c_str() : L"", comp ? R::ToString(R::NameOf(comp)).c_str() : L"", p.X, p.Y, p.Z,
                std::sqrt((p.X - eye.X) * (p.X - eye.X) + (p.Y - eye.Y) * (p.Y - eye.Y) + (p.Z - eye.Z) * (p.Z - eye.Z)),
                other == me ? " -- this player" : "");
    return sg::Verdict::Run;
}

void SayHits(const char* who) {
    for (const auto& h : g_hits) UE_LOGI("[AWASH] %s: %d drops hit '%ls'", who, h.second, h.first.c_str());
    g_hits.clear();
}

// No wall between two points.
bool AwOpen(void* me, const ue_wrap::FVector& from, const ue_wrap::FVector& to) {
    constexpr uint8_t kStatic[1] = {0};
    ue_wrap::trace::Hit hit;
    return ue_wrap::trace::LineHitForObjects(me, {from.X, from.Y, from.Z + 40.f}, {to.X, to.Y, to.Z + 40.f}, kStatic, 1, nullptr, 0, &hit) &&
           !hit.blocked;
}

}  // namespace

void AtvWashStep(coop::net::Session& session, bool host, uint64_t t) {
    static int s_did = 0, s_fills = 0, s_strokes = 0, s_miss = 0;
    static float s_base = 1.f;
    static coop::atv_wash::Taken s_was;
    static uint64_t s_next = 0, s_nextFill = 0, s_ready = 0, s_t0 = 0;
    static bool s_bad = false, s_wetBad = false, s_away = false, s_sat = false;
    static const char* s_first = "";
    static coop::dev::atv_seat::SitTry s_sit;
    auto& reg = coop::players::Registry::Get();
    void* const me = reg.Local();
    if (!me || t < 5000u) return;
    static const bool s_watch = sg::WatchName(kRowDropHit, kTagDropHit, &OnDropHit, nullptr);
    (void)s_watch;
    const uint8_t slot = host ? 0 : reg.LocalPeerId();
    namespace SN = coop::dev::atv_spawn_near;
    static std::wstring s_key;
    if (host && !s_t0) {
        static SN::Spawned s_born;
        if (!session.IsSlotWorldReady(1) || !session.IsSlotWorldReady(2)) return;
        if (!s_ready) {
            s_ready = t;
            ue_wrap::FVector mine{};
            E::TryGetActorLocation(me, mine);
            for (int i = 0; i < 8 && !s_born.actor; ++i) {
                const float w = static_cast<float>(i) * 0.7854f;
                const ue_wrap::FVector to{mine.X + 450.f * std::cos(w), mine.Y + 450.f * std::sin(w), mine.Z};
                if (AwOpen(me, mine, to)) SN::SpawnAtNav(me, to, s_born);
            }
            UE_LOGI("[AWASH] host: an ATV of its own spawned (ok=%d) at (%.0f,%.0f,%.0f), the host at (%.0f,%.0f,%.0f)", s_born.actor ? 1 : 0,
                    s_born.onMesh.X, s_born.onMesh.Y, s_born.onMesh.Z, mine.X, mine.Y, mine.Z);
        }
        const char* why = "";
        if (t < s_ready + 8000u || !s_born.actor || SN::KeyOf(s_born.actor, &s_key, &why) != SN::Key::Ok) return;
        UE_LOGI("[AWASH] host: the ATV '%ls' dirtied (ok=%d)", s_key.c_str(), AwSetDirt(s_born.actor, 1.f) ? 1 : 0);
    }
    AwFirst a;
    a.key = s_key;
    coop::atv_sync::ForEachIndexed(
        [](void* ctx, const std::wstring& key, void* actor) {
            auto& f = *static_cast<AwFirst*>(ctx);
            if (!f.actor && (f.key.empty() ? AwDirt(actor) >= 0.9f : f.key == key)) { f.actor = actor; f.key = key; }
        }, &a);
    ue_wrap::FVector at{};
    if (!a.actor || !E::TryGetActorLocation(a.actor, at)) return;
    s_key = a.key;
    const float dirt = AwDirt(a.actor);
    if (!s_t0) s_t0 = t;
    const uint64_t T = t - s_t0;
    auto aim = [&](const ue_wrap::FVector& to) {
        ue_wrap::FVector eye{};
        if (E::ReadMainPlayerCameraLocation(me, eye)) E::SetControlRotation(E::GetController(me), coop::director::LookAt(eye, to));
    };
    // The first checked floor round the ATV, from `nearest` to 4 m off, clear of slot 1, from where a drop meets the ATV first.
    auto beside = [&](float nearest) {
        ue_wrap::FVector other{};
        coop::RemotePlayer* const rp = slot == 1 ? nullptr : reg.Puppet(1);
        const bool clear = rp && rp->GetActor() && E::TryGetActorLocation(rp->GetActor(), other);
        const char* why = "";
        std::wstring what;
        for (float r = nearest; r <= 400.f; r += 40.f)
            for (int i = 0; i < 8; ++i) {
                const float w = static_cast<float>(i) * 0.7854f;
                ue_wrap::FVector to{};
                if (coop::director::CheckedStand(me, ue_wrap::FVector{at.X + r * std::cos(w), at.Y + r * std::sin(w), at.Z}, at.Z, clear ? &other : nullptr, &to, &why) &&
                    AwSees(me, ue_wrap::FVector{to.X, to.Y, to.Z + 64.f}, at, a.actor, &what) && E::TeleportTo(me, to, ue_wrap::FRotator{}))
                    return true;
            }
        UE_LOGW("[AWASH] slot %u: no place beside the ATV: %s; the last line met '%ls'", static_cast<unsigned>(slot), why, what.c_str());
        return false;
    };
    // HOST: slot 1's distance from the ATV, on the host's own copies.
    auto washerOff = [&]() {
        coop::RemotePlayer* const rp = reg.Puppet(1);
        ue_wrap::FVector p{};
        if (!rp || !rp->GetActor() || !E::TryGetActorLocation(rp->GetActor(), p)) return 1.0e9f;
        const float dx = at.X - p.X, dy = at.Y - p.Y, dz = at.Z - p.Z;
        return std::sqrt(dx * dx + dy * dy + dz * dz);
    };
    auto level = [] { return AwFloat(coop::hand_item::LocalHandActor(), L"level"); };
    auto washerOn = [&](const char* who) {
        const bool in = coop::dev::drill_hand::TakeIntoHandNow(L"rifle_4", L"prop_waterShooter_C");
        UE_LOGI("[AWASH] %s: a washer in hand (ok=%d) with %.1f", who, in ? 1 : 0, level());
    };
    // The sponge's strokes: one each 700 ms, the view moved between two points (the game's body asks a new place of each).
    auto strokes = [&](uint64_t from, uint64_t to) {
        if (T < from || T >= to) return;
        aim(ue_wrap::FVector{at.X + (s_strokes % 2 ? 20.f : -20.f), at.Y + (s_strokes % 2 ? 20.f : -20.f), at.Z + 30.f});
        if (T < s_nextFill) return;
        s_nextFill = T + 700u;
        ++s_strokes;
        SetFloat(coop::hand_item::LocalHandActor(), L"power", 1.f);  // each stroke dries it
        AwHand(me, L"playerHandUse_LMB");
    };
    if (host) {
        if (s_did == 0 && T >= 8000u) {
            s_did = 1;
            coop::RemotePlayer* const rp = reg.Puppet(1);
            ue_wrap::FVector p{};
            const bool got = rp && rp->GetActor() && E::TryGetActorLocation(rp->GetActor(), p);
            // On the diagonal, where two runs of this arm took no water.
            void* const b = got ? SpawnStamped(L"prop_bucket_C", ue_wrap::FVector{p.X + 64.f, p.Y - 64.f, p.Z - 40.f}) : nullptr;
            const bool wet = b && ue_wrap::bucket::WritePlain(b, 50.f, 0, 0.f, false, false);
            if (wet) coop::bucket_sync::MarkDirty(b);
            UE_LOGI("[AWASH] host: slot 1 at (%.0f,%.0f,%.0f), a bucket with 50 of water by it (ok=%d)", p.X, p.Y, p.Z, wet ? 1 : 0);
        } else if (s_did == 1 && T >= 34000u) {
            s_did = 2;
            UE_LOGI("[AWASH] host: after slot 1's washer the dirt is %.5f", dirt);
            s_wetBad = !(dirt < 0.98f);
            UE_LOGI("[AWASH] host: slot 1's washer on the host's ATV: %s; the host beside it (ok=%d)", s_wetBad ? "FAIL" : "PASS", beside(250.f) ? 1 : 0);
            washerOn("host");
            SetFloat(coop::hand_item::LocalHandActor(), L"level", 10.f);
        } else if (s_did == 2 && T >= 35000u) {
            s_did = 3;
            s_was = coop::atv_wash::TakenHere();
            aim(ue_wrap::FVector{at.X, at.Y, at.Z + 30.f});
            AwHand(me, L"playerHandUse_LMB");
        } else if (s_did == 3 && T < 47000u) {
            aim(ue_wrap::FVector{at.X, at.Y, at.Z + 30.f});
        } else if (s_did == 3) {
            s_did = 4;
            AwHand(me, L"playerHandRelease_LMB");
            const auto n = coop::atv_wash::TakenHere();
            s_base = dirt;
            SayHits("host");
            UE_LOGI("[AWASH] host: its own washer, 10 of water: %u drops reached the ATV and took %.5f; dirt now %.5f", n.calls - s_was.calls,
                    n.fall - s_was.fall, dirt);
        } else if (s_did == 4 && T >= 63000u) {
            s_did = 5;
            s_bad = !(dirt >= 0.f && dirt < s_base - 0.05f);
            s_away = washerOff() > 500.f;
            UE_LOGI("[AWASH] host: slot 1's sponge on the host's ATV, %.0f cm off: dirt %.3f -> %.3f, %s", washerOff(), s_base, dirt,
                    s_away ? "INVALID" : s_bad ? "FAIL" : "PASS");
        } else if (s_did == 5 && T >= 94000u) {
            s_did = 6;
            coop::atv_sync::TableView v{};
            const bool driven = coop::atv_sync::ReadTable(s_key, v) && v.syncerSlot == 2 && !s_away && washerOff() <= 500.f;
            const bool ok = driven && dirt >= 0.f && dirt < 0.95f;
            UE_LOGI("[AWASH] host: slot 1's sponge on slot 2's ATV: syncer %u, dirt 1.000 -> %.3f, %s", static_cast<unsigned>(v.syncerSlot),
                    dirt, ok ? "PASS" : driven ? "FAIL" : "INVALID");
            s_first = !driven ? "INVALID" : ok && !s_bad && !s_wetBad ? "PASS" : "FAIL";
        } else if (s_did == 6 && T >= 99000u) {
            s_did = 7;
            ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(a.actor), L"cleanSponge"));
            s_base = dirt;
            const bool ran = f.valid() && f.Set<float>(L"clean", 100.f) && ue_wrap::Call(a.actor, f);  // 0.3 of its dirt, no player
            UE_LOGI("[AWASH] host: its own wash of slot 2's ATV (ran %d): dirt %.3f -> %.3f here", ran ? 1 : 0, s_base, AwDirt(a.actor));
        } else if (s_did == 7 && T >= 104000u) {
            s_did = 8;
            const bool set = s_base > 0.5f, ok = dirt >= 0.f && dirt < s_base - 0.2f;  // slot 1's sponge may have taken some first
            UE_LOGI("[AWASH] host: 5 s after its own wash of slot 2's ATV the dirt is %.3f, %s", dirt, !set ? "INVALID" : ok ? "PASS" : "FAIL");
            UE_LOGI("[AWASH] verdict %s", ok && set ? s_first : set ? "FAIL" : "INVALID");
            ArmDone();
        }
    } else if (slot == 1) {
        if (s_did == 0 && T >= 2000u) {
            s_did = 1;
            UE_LOGI("[AWASH] slot 1: beside the ATV (ok=%d)", beside(250.f) ? 1 : 0);
            washerOn("slot 1");
        }
        if (s_did == 1 && T >= 13000u) {
            ue_wrap::FVector mine{}, b{};
            E::TryGetActorLocation(me, mine);
            void* const bucket = WireNearest(L"prop_bucket_C", mine);
            if (bucket && E::TryGetActorLocation(bucket, b)) aim(ue_wrap::FVector{b.X, b.Y, b.Z + kFillAim[s_miss % 4]});
            if (bucket && T >= 14000u && T >= s_nextFill && s_fills < 8) {
                s_nextFill = T + 400u;
                ++s_fills;
                const float before = level();
                AwHand(me, L"playerHandUse_RMB");
                ue_wrap::FVector eye{};
                E::ReadMainPlayerCameraLocation(me, eye);
                const float d = (std::max)(1.f, std::sqrt((b.X - eye.X) * (b.X - eye.X) + (b.Y - eye.Y) * (b.Y - eye.Y) + (b.Z - eye.Z) * (b.Z - eye.Z)));
                const float z = b.Z + kFillAim[s_miss % 4], k = 200.f / d;
                constexpr uint8_t kAny[5] = {0, 1, 2, 3, 4};
                ue_wrap::trace::Hit hit;
                ue_wrap::trace::LineHitForObjects(me, eye, {eye.X + (b.X - eye.X) * k, eye.Y + (b.Y - eye.Y) * k, eye.Z + (z - eye.Z) * k}, kAny, 5,
                                                  nullptr, 0, &hit);
                UE_LOGI("[AWASH] slot 1: fill %d at %.0f over the bucket's foot, %.0f cm off: level %.1f -> %.1f; the line meets '%ls' %.0f cm off",
                        s_fills, kFillAim[s_miss % 4], d, before, level(), hit.actor ? R::ClassNameOf(hit.actor).c_str() : L"(nothing)", hit.distance);
                if (level() <= before) ++s_miss;
            }
            if (T >= 19000u) {
                s_did = 2;
                UE_LOGI("[AWASH] slot 1: %d fills from the bucket: level %.1f, %s; the bucket's water here %.1f", s_fills, level(),
                        level() > 0.f ? "PASS" : "FAIL", AwFloat(bucket, L"height"));
                SetFloat(coop::hand_item::LocalHandActor(), L"level", 10.f);
            }
        }
        if (s_did == 2 || s_did == 3) aim(ue_wrap::FVector{at.X, at.Y, at.Z + 30.f});
        if (s_did == 2 && T >= 20000u) {
            s_did = 3;
            ue_wrap::FVector eye{};
            std::wstring what;
            const bool sees = E::ReadMainPlayerCameraLocation(me, eye) && AwSees(me, eye, at, a.actor, &what);
            UE_LOGI("[AWASH] slot 1: its view meets '%ls' first%s", what.c_str(), sees ? "" : beside(250.f) ? ", moved" : ", not moved");
            AwHand(me, L"playerHandUse_LMB");
        }
        if (s_did == 3 && T >= 32000u) {
            s_did = 4;
            AwHand(me, L"playerHandRelease_LMB");
            const auto n = coop::atv_wash::TakenHere();
            SayHits("slot 1");
            UE_LOGI("[AWASH] slot 1: its washer, 10 of water: %u drops reached the ATV and took %.5f; dirt here %.5f", n.calls, n.fall, dirt);
        }
        if (s_did == 4 && T >= 48000u) {
            s_did = 5;
            const bool st = beside(170.f), in = coop::dev::drill_hand::TakeIntoHandNow(L"sponge", L"prop_sponge_C");
            void* const hand = coop::hand_item::LocalHandActor();
            const float strength = AwFloat(hand, L"strength");
            UE_LOGI("[AWASH] slot 1: beside the ATV (ok=%d), a sponge in hand (ok=%d), strength %.2f, set to 30 (ok=%d), wet (ok=%d)", st ? 1 : 0,
                    in ? 1 : 0, strength, SetFloat(hand, L"strength", 30.f) ? 1 : 0, SetFloat(hand, L"power", 1.f) ? 1 : 0);
            s_was = coop::atv_wash::TakenHere();
        }
        if (s_did >= 5) {
            strokes(50000u, 60000u);
            strokes(80000u, 90000u);
        }
        if ((s_did == 5 && T >= 61000u) || (s_did == 6 && T >= 91000u)) {
            ++s_did;
            const auto n = coop::atv_wash::TakenHere();
            UE_LOGI("[AWASH] slot 1: its sponge, %d strokes: %u reached the ATV and took %.4f; dirt here %.4f", s_strokes, n.calls - s_was.calls,
                    n.fall - s_was.fall, dirt);
        }
    } else if (slot == 2) {
        if (s_did == 0 && T >= 62000u) {
            s_did = 1;
            UE_LOGI("[AWASH] slot 2: beside the ATV (ok=%d)", beside(250.f) ? 1 : 0);
        }
        if (s_did == 1 && !s_sat && T >= 64000u) s_sat = coop::dev::atv_seat::TrySit(me, a.actor, s_sit);
        if (s_did == 2 && T >= 95000u) {
            s_did = 3;
            AwSetDirt(a.actor, 1.f);
        }
        if (s_did == 1 && T >= 76000u) {
            s_did = 2;
            UE_LOGI("[AWASH] slot 2: in the seat (%d), its syncer (%d), the ATV dirtied (ok=%d)",
                    coop::atv_sync::ActorSeatedBy(2) == a.actor ? 1 : 0, coop::atv_sync::OwnsTick(a.actor) ? 1 : 0,
                    AwSetDirt(a.actor, 1.f) ? 1 : 0);
        }
    }
    if (T < s_next) return;
    s_next = T + 2000u;
    coop::atv_sync::TableView v{};
    coop::atv_sync::ReadTable(a.key, v);
    const auto took = coop::atv_wash::TakenHere();
    UE_LOGI("[AWASH] slot %u T+%llu: dirt %.5f syncer %u; %u calls here took %.5f", static_cast<unsigned>(slot), static_cast<unsigned long long>(T / 1000u),
            dirt, static_cast<unsigned>(v.syncerSlot), took.calls, took.fall);
}

}  // namespace coop::dev::entity_probe::detail
