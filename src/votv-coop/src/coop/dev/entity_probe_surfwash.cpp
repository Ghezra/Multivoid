// coop/dev/entity_probe_surfwash.cpp -- the entity probe's surfwash mode: a guest cleans a sink, a shower, a toilet, a base window
// and a loose ATV wheel, and uses the toilet (coop/interactables/surface_wash, coop/props/prop_act_wheel, window_sync).

#include "coop/dev/director/director.h"
#include "coop/dev/director/stand_check.h"
#include "coop/dev/drill_hand.h"
#include "entity_probe_detail.h"   // co-located private header
#include "coop/net/session.h"
#include "coop/player/hand_item.h"
#include "coop/player/players_registry.h"
#include "coop/props/prop_act_state.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/component_calls.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_mainplayer.h"
#include "ue_wrap/world/keyed_objects.h"

#include <cmath>
#include <cstdint>
#include <string>

namespace coop::dev::entity_probe::detail {

namespace E = ue_wrap::engine;
namespace R = ue_wrap::reflection;

// The surfwash arm. HOST: once slot 1 is ready it sets the toilet clean and uses it every 6 s until slot 2 is ready, so some uses
// fall in slot 2's load. Then a wheel at 0.95 of dirt, and T is each peer's first sight of it: every peer sets its sink and shower
// to 0.1 and its window to 1, alike. Slot 1, a sponge made twenty times as strong: T+4 the sink, T+20 the shower, T+36 the toilet,
// T+52 the window; T+68 the wheel, with a washer of 6. A
// place whose first strokes take nothing is left for the next. T+84: slot 1 uses the toilet. T+92: slot 1, its hand empty, runs the
// wheel's and the toilet's cleanSponge itself, which the host must refuse and put back. T+100: the host uses the toilet and
// washes the wheel and the sink a little. HOST,
// 14 s into each phase: its own value against the one before. T+108, every peer: its values, which must be the same on all three.
bool SurfWashMode() { return ArmIs("surfwash"); }

namespace {

enum Thing { kSink, kShower, kToiletSeat, kWindow, kLooseWheel, kThings };
struct ThingRow { const wchar_t* cls; const wchar_t* field; const wchar_t* upd; const char* name; };
constexpr ThingRow kRows[kThings] = {{L"sink_C", L"clean", L"upd", "sink"},
                                     {L"prop_shower_C", L"clean", L"upd", "shower"},
                                     {L"toilet_C", L"clean", L"upd", "toilet"},
                                     {L"baseWindow_C", L"clean", L"setClean", "window"},
                                     {L"prop_atvWheel_C", L"dirt", L"updDirt", "wheel"}};
void* g_thing[kThings] = {};

float ValueOf(int i) { return g_thing[i] && R::IsLive(g_thing[i]) ? AwFloat(g_thing[i], kRows[i].field) : -1.f; }

void SetValue(int i, float v) {
    if (!g_thing[i] || !SetFloat(g_thing[i], kRows[i].field, v)) return;
    ue_wrap::component_calls::CallParamlessNamed(g_thing[i], kRows[i].upd);
}

// The wheel the host made: the one as dirty as it made it.
void* DirtyWheel() {
    for (void* w : R::FindObjectsByClass(kRows[kLooseWheel].cls))
        if (R::IsLive(w) && AwFloat(w, L"dirt") >= 0.9f) return w;
    return nullptr;
}

// The base's toilet, and the sink, the shower and the window nearest it.
bool FindFixtures() {
    if (g_thing[kToiletSeat]) return true;
    void* const toilet = ue_wrap::keyed_objects::Resolve(L"basebathroomtoilet1");
    ue_wrap::FVector at{};
    if (!toilet || !E::TryGetActorLocation(toilet, at)) return false;
    g_thing[kToiletSeat] = toilet;
    for (const int i : {kSink, kShower, kWindow}) {
        g_thing[i] = WireNearest(kRows[i].cls, at);
        ue_wrap::FVector p{};
        if (g_thing[i]) E::TryGetActorLocation(g_thing[i], p);
        UE_LOGI("[SWASH] the %s: '%ls' at (%.0f,%.0f,%.0f), value %.3f", kRows[i].name,
                g_thing[i] ? R::ToString(R::NameOf(g_thing[i])).c_str() : L"(none)", p.X, p.Y, p.Z, ValueOf(i));
    }
    return true;
}

bool CentreOf(int i, ue_wrap::FVector& c) {
    ue_wrap::FVector half{};
    return g_thing[i] && E::GetActorBounds(g_thing[i], true, c, half);
}

// A checked floor within a sponge's reach of the thing, from where the view meets the thing first.
bool StandAt(void* me, int i, int skip = 0) {
    ue_wrap::FVector c{}, mine{};
    if (!CentreOf(i, c) || !E::TryGetActorLocation(me, mine)) return false;
    const char* why = "";
    std::wstring what;
    for (const float down : {0.f, 60.f, 120.f})
        for (float r = 70.f; r <= 170.f; r += 25.f)
            for (int k = 0; k < 12; ++k) {
                const float w = static_cast<float>(k) * 0.5236f;
                ue_wrap::FVector to{};
                if (coop::director::CheckedStand(me, {c.X + r * std::cos(w), c.Y + r * std::sin(w), c.Z - down}, c.Z - down, nullptr, &to, &why) &&
                    AwSees(me, {to.X, to.Y, to.Z + 64.f}, {c.X, c.Y, c.Z - 30.f}, g_thing[i], &what) && skip-- <= 0 &&
                    E::TeleportTo(me, to, ue_wrap::FRotator{}))
                    return true;
            }
    UE_LOGW("[SWASH] no place by the %s at (%.0f,%.0f,%.0f): %s; the last line met '%ls'", kRows[i].name, c.X, c.Y, c.Z, why, what.c_str());
    return false;
}

// The thing's own cleanSponge, as a sponge calls it, with no sponge.
bool CleanBare(void* thing, void* me) {
    ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(thing), L"cleanSponge"));
    return f.valid() && f.Set<float>(L"clean", 20.f) && (!me || f.Set<void*>(L"player", me)) && ue_wrap::Call(thing, f);
}

bool UseToilet(void* me) {
    SetFloat(me, L"pooped", 0.f);
    return Press(g_thing[kToiletSeat], me, 4);
}

}  // namespace

void SurfWashStep(coop::net::Session& session, bool host, uint64_t t) {
    static uint64_t s_t0 = 0, s_nextLook = 0, s_nextUse = 0, s_nextStroke = 0, s_nextSay = 0, s_born = 0;
    static int s_phase = -1, s_strokes = 0, s_uses = 0, s_bad = 0, s_did = 0;
    static float s_before = -1.f;
    static bool s_checked = true, s_firing = false, s_stood = false;
    static void* s_wheel = nullptr;
    auto& reg = coop::players::Registry::Get();
    void* const me = reg.Local();
    if (!me || t < 5000u || !FindFixtures()) return;
    const uint8_t slot = host ? 0 : reg.LocalPeerId();
    if (host && !s_born) {
        if (!session.IsSlotWorldReady(1)) return;
        if (!session.IsSlotWorldReady(2)) {
            if (t < s_nextUse || s_uses >= 8) return;
            if (!s_uses) SetValue(kToiletSeat, 1.f);
            s_nextUse = t + 6000u;
            ++s_uses;
            UseToilet(me);
            UE_LOGI("[SWASH] host: toilet use %d, slot 2 connected %d: clean %.3f", s_uses, session.IsSlotConnected(2) ? 1 : 0, ValueOf(kToiletSeat));
            return;
        }
        ue_wrap::FVector mine{};
        E::TryGetActorLocation(me, mine);
        s_wheel = SpawnStamped(kRows[kLooseWheel].cls, {mine.X + 120.f, mine.Y, mine.Z + 20.f});
        s_born = t;
        UE_LOGI("[SWASH] host: slot 2 is ready after %d uses, the toilet at %.3f; a wheel made (ok=%d)", s_uses, ValueOf(kToiletSeat), s_wheel ? 1 : 0);
        return;
    }
    if (!s_t0) {
        if (t < s_nextLook || (host && t < s_born + 8000u)) return;
        s_nextLook = t + 500u;
        if (host) {
            g_thing[kLooseWheel] = s_wheel;
            SetValue(kLooseWheel, 0.95f);
            coop::prop_act_state::Changed(s_wheel);
        } else if (!(g_thing[kLooseWheel] = DirtyWheel())) {
            return;
        }
        s_t0 = t;
        UE_LOGI("[SWASH] slot %u: T starts; the toilet here %.3f", static_cast<unsigned>(slot), ValueOf(kToiletSeat));
        SetValue(kSink, 0.1f);
        SetValue(kShower, 0.1f);
        SetValue(kWindow, 1.f);
    }
    const uint64_t T = t - s_t0;
    auto aim = [&](int i, float side) {
        ue_wrap::FVector eye{}, c{};
        if (CentreOf(i, c) && E::ReadMainPlayerCameraLocation(me, eye))
            E::SetControlRotation(E::GetController(me), coop::director::LookAt(eye, {c.X + side, c.Y + side, c.Z}));
    };
    // The five washes, 16 s each from T+4.
    const int phase = T >= 4000u && T < 84000u ? static_cast<int>((T - 4000u) / 16000u) : -1;
    const uint64_t in = phase >= 0 ? (T - 4000u) % 16000u : 0;
    if (phase >= 0 && phase != s_phase) {
        s_phase = phase;
        s_before = ValueOf(phase);
        s_checked = s_stood = s_firing = false;
        s_strokes = 0;
        if (slot == 1) {
            const bool washer = phase == kLooseWheel;
            s_stood = StandAt(me, phase);
            const bool held = washer ? coop::dev::drill_hand::TakeIntoHandNow(L"rifle_4", L"prop_waterShooter_C")
                                     : coop::dev::drill_hand::TakeIntoHandNow(L"sponge", L"prop_sponge_C");
            SetFloat(coop::hand_item::LocalHandActor(), washer ? L"level" : L"strength", washer ? 6.f : 30.f);
            UE_LOGI("[SWASH] slot 1: by the %s (ok=%d), its tool in hand (ok=%d), value here %.3f", kRows[phase].name, s_stood ? 1 : 0, held ? 1 : 0,
                    ValueOf(phase));
        }
    }
    if (phase >= 0 && slot == 1 && s_stood && in >= 3000u && in < 11000u) {
        aim(phase, phase == kLooseWheel ? 0.f : s_strokes % 2 ? 5.f : -5.f);
        if (phase == kLooseWheel) {
            if (!s_firing) AwHand(me, L"playerHandUse_LMB");
            s_firing = true;
        } else if (T >= s_nextStroke) {
            s_nextStroke = T + 700u;
            ++s_strokes;
            SetFloat(coop::hand_item::LocalHandActor(), L"power", 1.f);  // each stroke dries it
            void* const seen = E::ReadMainPlayerHitActor(me);
            if (s_strokes % 4 == 0 && std::fabs(ValueOf(phase) - s_before) < 0.001f) {
                const bool moved = StandAt(me, phase, s_strokes);
                UE_LOGI("[SWASH] slot 1: %d strokes took nothing, its view on '%ls'; moved %d", s_strokes, seen ? R::ClassNameOf(seen).c_str() : L"(nothing)",
                        moved ? 1 : 0);
            } else {
                AwHand(me, L"playerHandUse_LMB");
            }
        }
    }
    if (phase >= 0 && !s_checked && in >= 14000u) {
        s_checked = true;
        if (s_firing) AwHand(me, L"playerHandRelease_LMB");
        const float now = ValueOf(phase);
        const bool ok = std::fabs(now - s_before) > 0.05f;
        if (slot <= 1)
            UE_LOGI("[SWASH] %s: slot 1's wash of the %s: %.3f -> %.3f here%s", host ? "host" : "slot 1", kRows[phase].name, s_before, now,
                    !host ? "" : ok ? ", PASS" : ", FAIL");
        if (host && !ok) ++s_bad;
    }
    if (s_did == 0 && T >= 85000u) {
        s_did = 1;
        s_before = ValueOf(kToiletSeat);
        if (slot == 1) {
            const bool stood = StandAt(me, kToiletSeat);
            const float was = ValueOf(kToiletSeat);
            UseToilet(me);
            UE_LOGI("[SWASH] slot 1: it uses the toilet (by it %d): %.3f -> %.3f here", stood ? 1 : 0, was, ValueOf(kToiletSeat));
        }
    } else if (s_did == 1 && T >= 90000u) {
        s_did = 2;
        const float now = ValueOf(kToiletSeat);
        if (host) {
            const bool ok = now < s_before - 0.05f;
            UE_LOGI("[SWASH] host: slot 1's use of the toilet: %.3f -> %.3f, %s", s_before, now, ok ? "PASS" : "FAIL");
            if (!ok) ++s_bad;
        }
        if (slot == 1) coop::dev::drill_hand::TakeIntoHandNow(L"None", nullptr);
        if (slot == 1) aim(kToiletSeat, 0.f);
    } else if (s_did == 2 && T >= 92000u) {
        s_did = 3;
        s_before = ValueOf(kLooseWheel);
        if (slot == 1) {
            const float seat = ValueOf(kToiletSeat), wheel = ValueOf(kLooseWheel);
            const bool a = CleanBare(g_thing[kToiletSeat], me), b = CleanBare(g_thing[kLooseWheel], me);
            UE_LOGI("[SWASH] slot 1: empty-handed cleans (ran %d %d): toilet %.3f -> %.3f, wheel %.3f -> %.3f here; the host is to refuse both", a ? 1 : 0,
                    b ? 1 : 0, seat, ValueOf(kToiletSeat), wheel, ValueOf(kLooseWheel));
        }
    } else if (s_did == 3 && T >= 98000u) {
        s_did = 4;
        UE_LOGI("[SWASH] slot %u after the refusals: toilet %.3f, wheel %.3f", static_cast<unsigned>(slot), ValueOf(kToiletSeat), ValueOf(kLooseWheel));
    } else if (s_did == 4 && T >= 100000u) {
        s_did = 5;
        if (host) {
            UseToilet(me);
            const float wheel = ValueOf(kLooseWheel), sink = ValueOf(kSink);
            CleanBare(g_thing[kLooseWheel], nullptr);
            SetValue(kSink, 0.4f);
            CleanBare(g_thing[kSink], me);
            UE_LOGI("[SWASH] host: its own acts: toilet %.3f, wheel %.3f -> %.3f, sink %.3f -> 0.4 -> %.3f", ValueOf(kToiletSeat), wheel,
                    ValueOf(kLooseWheel), sink, ValueOf(kSink));
        }
    } else if (s_did == 5 && T >= 108000u) {
        s_did = 6;
        UE_LOGI("[SWASH] final slot %u: sink %.2f shower %.2f toilet %.2f window %.2f wheel %.2f", static_cast<unsigned>(slot), ValueOf(kSink),
                ValueOf(kShower), ValueOf(kToiletSeat), ValueOf(kWindow), ValueOf(kLooseWheel));
    } else if (s_did == 6 && T >= 110000u) {
        s_did = 7;
        if (host) UE_LOGI("[SWASH] verdict %s (%d of slot 1's acts did not reach the host)", s_bad ? "FAIL" : "PASS", s_bad);
        ArmDone();
    }
    if (T < s_nextSay) return;
    s_nextSay = T + 4000u;
    UE_LOGI("[SWASH] slot %u T+%llu: sink %.3f shower %.3f toilet %.3f window %.3f wheel %.3f", static_cast<unsigned>(slot),
            static_cast<unsigned long long>(T / 1000u), ValueOf(kSink), ValueOf(kShower), ValueOf(kToiletSeat), ValueOf(kWindow), ValueOf(kLooseWheel));
}

}  // namespace coop::dev::entity_probe::detail
