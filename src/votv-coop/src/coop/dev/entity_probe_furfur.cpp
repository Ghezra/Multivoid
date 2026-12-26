// src/coop/dev/entity_probe_furfur.cpp -- part of entity_probe (see coop/dev/entity_probe.h): the Furfur's arms. TEST-ONLY.

#include "entity_probe_detail.h"   // co-located private header

#include "coop/creatures/furfur_haunt.h"
#include "coop/creatures/furfur_sight.h"
#include "coop/creatures/served_player.h"
#include "coop/dev/drill_hand.h"
#include "coop/player/puppet_drive.h"
#include "coop/props/prop_act_kitchen.h"
#include "coop/session/teleport_client.h"
#include "coop/world/world_actor_sync.h"
#include "ue_wrap/actors/furfur.h"
#include "ue_wrap/actors/prop_use.h"
#include "ue_wrap/actors/sleep.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/engine/engine_component.h"
#include "ue_wrap/engine/engine_pawn.h"

#include <cmath>

namespace coop::dev::entity_probe::detail {

namespace {

int CountLive(const wchar_t* cls) {
    int n = 0;
    for (void* o : R::FindObjectsByClass(cls)) n += o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__");
    return n;
}

}  // namespace

// VOTVCOOP_ENTITY_PROBE=furfur: a client's sighting of the Furfur. HOST 40 s: slot 1 sent 80 m off, a wendussy_C 10 m
// before it, left hidden here. Slot 1, from 44 s: its view on its copy; 48 s: its copy's appear; 56 s: its copy's
// disappear run, if its own sight test has not. Slot 1, 80 s: its nightmare's dream. Every peer, each 2 s (`[FURFUR]`):
// the Furfur nearest it, hidden or not, the props within 5 m of it, and furfur_sight's counters. Green: the copy fades
// on slot 1, the host drops the bones there and they cross, slot 1 dreams dream_wend_C; red (furfur_sight_off): the
// copy stays shown and no bones drop. VOTVCOOP_FURFUR_HOST_SHOWN=1: the host's Furfur is shown too (its appear at 47 s,
// its own sight test held off), so slot 1's sighting runs the host's own disappear.
bool FurfurMode() {
    return ArmIs("furfur");
}

namespace {
void* FirstFurfur(const ue_wrap::FVector& at) {
    void* best = nullptr;
    float bd = 1e30f;
    for (void* o : R::FindObjectsByClass(L"wendussy_C")) {
        ue_wrap::FVector q{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
        const float d = (q.X - at.X) * (q.X - at.X) + (q.Y - at.Y) * (q.Y - at.Y);
        if (d < bd) {
            bd = d;
            best = o;
        }
    }
    return best;
}
bool RunOn(void* o, const wchar_t* fn) {
    ue_wrap::ParamFrame f(o ? R::FindDispatchFunctionCached(R::ClassOf(o), fn) : nullptr);
    return f.valid() && ue_wrap::Call(o, f);
}
ue_wrap::FVector g_ffLast{};
}  // namespace

void FurfurStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    static int s_h = 0, s_c = 0;
    ue_wrap::FVector at{};
    E::TryGetActorLocation(me, at);
    if (host && s_h == 0 && t >= 40000u && session.IsSlotWorldReady(1)) {
        s_h = 1;
        const ue_wrap::FVector off{at.X + 8000.f, at.Y, at.Z + 30.f};
        coop::teleport_client::OrderToPose(session, 1, off, ue_wrap::FRotator{});
        void* const ff = SpawnStamped(L"wendussy_C", ue_wrap::FVector{off.X + 1000.f, off.Y, off.Z});
        UE_LOGI("[FURFUR] host: slot 1 sent to %.0f %.0f %.0f; a Furfur (ok=%d, element %u)", off.X, off.Y, off.Z,
                ff ? 1 : 0, ff ? coop::world_actor_sync::HostEnroll(ff) : 0u);
    }
    void* const ff = FirstFurfur(at);
    ue_wrap::FVector fa{};
    const bool haveFf = ff && E::TryGetActorLocation(ff, fa);
    if (haveFf) g_ffLast = fa;
    static const bool hostShown = coop::config::ReadEnv("VOTVCOOP_FURFUR_HOST_SHOWN") == "1";
    static int s_hs = 0;
    if (host && hostShown && s_h == 1 && t >= 44000u && t < 60000u) {
        if (void* const ctrl = E::GetController(me)) E::SetControlRotation(ctrl, ue_wrap::FRotator{0.f, 180.f, 0.f});
        if (s_hs == 0 && t >= 47000u && ff) {
            s_hs = 1;
            coop::furfur_sight::DevHoldOwnSight(true);
            UE_LOGI("[FURFUR] host: its own copy's appear (ran=%d)", RunOn(ff, L"appear") ? 1 : 0);
        }
    }
    if (slot1 && s_c == 0 && t >= 48000u && ff) {
        s_c = 1;
        UE_LOGI("[FURFUR] slot 1: its copy's appear (ran=%d)", RunOn(ff, L"appear") ? 1 : 0);
    }
    if (slot1 && s_c < 3 && haveFf && t >= 44000u && t < 60000u) {
        const ue_wrap::FVector cam = E::GetCameraLocation();
        const float dx = fa.X - cam.X, dy = fa.Y - cam.Y, dz = fa.Z + 100.f - cam.Z;
        const float yaw = std::atan2(dy, dx) * 57.2957795f;
        const float pitch = std::atan2(dz, std::sqrt(dx * dx + dy * dy)) * 57.2957795f;
        if (void* const ctrl = E::GetController(me)) E::SetControlRotation(ctrl, ue_wrap::FRotator{pitch, yaw, 0.f});
    }
    if (slot1 && s_c == 1 && t >= 56000u) {
        s_c = 2;
        const bool shown = ff && !ue_wrap::furfur::IsHidden(ff);
        const uint32_t sent = coop::furfur_sight::DevRead().sent;
        UE_LOGI("[FURFUR] slot 1: its own sight test sent %u; its copy shown %d -- disappear run (ran=%d)", sent,
                shown ? 1 : 0, sent == 0 && shown && RunOn(ff, L"disappear") ? 1 : 0);
    }
    if (slot1 && s_c == 2 && t >= 80000u) {
        s_c = 3;
        void* const d = coop::furfur_sight::TakeDream();
        UE_LOGI("[FURFUR] slot 1: its nightmare's dream %ls (began=%d)", d ? R::ToString(R::NameOf(d)).c_str() : L"none",
                ue_wrap::sleep::BeginNightmare(d) ? 1 : 0);
    }
    static uint64_t s_next = 0;
    if (t < 44000u || t > 100000u || t < s_next) return;
    s_next = t + 2000u;
    int bones = 0;
    for (void* o : R::FindObjectsByClass(L"prop_C")) {
        ue_wrap::FVector q{};
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") && E::TryGetActorLocation(o, q) &&
            (q.X - g_ffLast.X) * (q.X - g_ffLast.X) + (q.Y - g_ffLast.Y) * (q.Y - g_ffLast.Y) < 500.f * 500.f)
            ++bones;
    }
    const auto c = coop::furfur_sight::DevRead();
    UE_LOGI("[FURFUR] %s t=%llu: furfurs %d, hidden %d at %.0f %.0f %.0f, seen here %d; props within 5 m %d, totems %d; "
            "sent %u vanished %u boned %u totems %u refused %u", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u),
            CountLive(L"wendussy_C"), haveFf && ue_wrap::furfur::IsHidden(ff) ? 1 : 0, g_ffLast.X, g_ffLast.Y, g_ffLast.Z,
            haveFf && ue_wrap::furfur::WasSeen(ff) ? 1 : 0, bones, CountLive(L"prop_wtotem_1_C"), c.sent, c.vanished,
            c.boned, c.totems, c.refused);
    if (host && t >= 96000u) ArmDone();
}


// VOTVCOOP_ENTITY_PROBE=furfurhaunt: a Furfur haunts one player, seen by it alone. HOST 40 s: slot 1 sent 80 m off.
// VOTVCOOP_FURFUR_DRILL=natural (the default): a wendussy_C 10 m past slot 1, made to haunt slot 1 at 42 s, its appear
// at 47 s. =skull: slot 1 takes a wend skull into its hand at 44 s and drops it at 48 s; the host sets it alight at
// once the host has it as slot 1's, so its ten haunt slot 1 whoever stands nearest; 15 s later they step 15 m off it.
// =microwave: slot 1 starts a powered microwave the host put beside it; the skull's own `microwave` then runs with it.
// =microwaverun: the skull stands inside the microwave's box when slot 1 starts it, and the run itself microwaves it.
// =far: as natural, the Furfur 80 m past slot 1, past the 50 m its dream reaches; the host's own sight held.
// =random: the map's own Furfur picks a player each time it hides; its tries are made each 8 s and always taken, and
// each peer's view turns on its own shown copy. Slot 1, 44 s to
// 100 s: its view on its nearest shown copy. Slot 1, 104 s: its nightmare's dream. Every peer, each 2 s
// (`[FURFUR-H]`): the Furfurs here, those shown, those shown and drawn, the props within 5 m of the last one shown, the
// totems, and the haunt's and the sight's counters. Green: only slot 1 has one shown and drawn, the host's is shown but
// not drawn; it vanishes and its bones and totem cross; slot 1 dreams dream_wend_C. Red (furfur_haunt_off): the host
// draws it, slot 1's copy never shows.
bool FurfurHauntMode() {
    return ArmIs("furfurhaunt");
}

namespace {
bool MeshDrawn(void* f) {
    const int32_t off = R::FindPropertyOffset(R::ClassOf(f), L"skeletalMesh");
    void* const mesh = off >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(f) + off) : nullptr;
    if (!mesh || !R::IsLive(mesh)) return false;
    ue_wrap::ParamFrame fr(R::FindDispatchFunctionCached(R::ClassOf(mesh), L"IsVisible"));
    return fr.valid() && ue_wrap::Call(mesh, fr) && fr.Get<bool>(L"ReturnValue");
}
ue_wrap::FVector g_fhLast{};
ue_wrap::FVector g_fhSlot1{};
// HOST: a Furfur moves only once its player stands 5 m from it, and a teleport can drop slot 1 through the world: the
// ten haunting slot 1 step 15 m off instead, as slot 1 walking away would leave them.
void StepOffSlot1() {
    int n = 0;
    for (void* o : R::FindObjectsByClass(L"wendussy_C")) {
        ue_wrap::FVector q{};
        if (!o || !R::IsLive(o) || coop::furfur_haunt::HauntedSlot(o) != 1 || !E::TryGetActorLocation(o, q)) continue;
        E::SetActorLocation(o, ue_wrap::FVector{q.X, q.Y + 1500.f, q.Z});
        ++n;
    }
    UE_LOGI("[FURFUR-H] host: %d Furfurs haunting slot 1 stepped 15 m from it", n);
}
// HOST: a skull slot 1 last held.
void* SlotOnesSkull() {
    for (void* o : R::FindObjectsByClass(L"prop_wendSkull_C"))
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") && coop::furfur_haunt::DevHandler(o) == 1)
            return o;
    return nullptr;
}
}  // namespace

void FurfurHauntStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    static const bool skull = coop::config::ReadEnv("VOTVCOOP_FURFUR_DRILL") == "skull";
    static const bool roam = coop::config::ReadEnv("VOTVCOOP_FURFUR_DRILL") == "random";
    static const bool microRun = coop::config::ReadEnv("VOTVCOOP_FURFUR_DRILL") == "microwaverun";
    static const bool micro = microRun || coop::config::ReadEnv("VOTVCOOP_FURFUR_DRILL") == "microwave";
    static int s_h = 0, s_c = 0;
    static void* s_ff = nullptr;
    static void* s_skull = nullptr;
    ue_wrap::FVector at{};
    E::TryGetActorLocation(me, at);
    // =random: the map's own Furfur, left to pick its players; only its tries made more often.
    static int s_r = 0;
    if (roam && host && s_r == 0 && t >= 40000u && session.IsSlotWorldReady(1)) {
        s_r = 1;
        int n = 0;
        for (void* o : R::FindObjectsByClass(L"wendussy_C")) {
            if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || ue_wrap::furfur::IsSkullBorn(o)) continue;
            const int32_t co = R::FindPropertyOffset(R::ClassOf(o), L"chance");
            const int32_t dl = R::FindPropertyOffset(R::ClassOf(o), L"delay");
            if (co >= 0) *reinterpret_cast<float*>(static_cast<char*>(o) + co) = 1.f;
            if (dl >= 0) *reinterpret_cast<float*>(static_cast<char*>(o) + dl) = 8.f;
            ++n;
        }
        // With a rifle in the world the game shows it from 18 h to 6 h alone.
        int rifles = 0;
        for (void* o : R::FindObjectsByClass(L"prop_rifle_C"))
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) {
                E::DestroyActor(o);
                ++rifles;
            }
        UE_LOGI("[FURFUR-H] host: %d natural Furfur(s) try each 8 s, every try taken; %d rifle(s) removed", n, rifles);
    }
    if (!micro && !roam && host && s_h == 0 && t >= 40000u && session.IsSlotWorldReady(1)) {
        s_h = 1;
        if (skull) {  // at slot 1's own spot: the game places a Furfur only where its player's view is blocked
            coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(1);
            if (rp && rp->valid()) E::TryGetActorLocation(rp->GetActor(), g_fhSlot1);
            UE_LOGI("[FURFUR-H] host: slot 1 at %.0f %.0f %.0f takes the skull", g_fhSlot1.X, g_fhSlot1.Y, g_fhSlot1.Z);
        } else {
            const ue_wrap::FVector off{at.X + 8000.f, at.Y, at.Z + 30.f};
            coop::teleport_client::OrderToPose(session, 1, off, ue_wrap::FRotator{});
            static const bool farArm = coop::config::ReadEnv("VOTVCOOP_FURFUR_DRILL") == "far";
            s_ff = SpawnStamped(L"wendussy_C", ue_wrap::FVector{off.X + (farArm ? 8000.f : 1000.f), off.Y, off.Z});
            UE_LOGI("[FURFUR-H] host: slot 1 sent to %.0f %.0f %.0f; a Furfur (ok=%d, element %u)", off.X, off.Y, off.Z,
                    s_ff ? 1 : 0, s_ff ? coop::world_actor_sync::HostEnroll(s_ff) : 0u);
        }
    }
    if (host && s_h == 1 && t >= 42000u) {
        s_h = 2;
        if (s_ff && R::IsLive(s_ff)) coop::furfur_haunt::DevHaunt(s_ff, 1);
    }
    if (host && s_h == 2 && (skull ? t >= 50000u && SlotOnesSkull() : t >= 47000u)) {
        s_h = 3;
        if (skull) {
            // The skull slot 1 dropped, set alight as a fire would: no light and no microwave name its burner.
            s_skull = SlotOnesSkull();
            ue_wrap::FVector q{};
            float bd = 0.f;
            if (s_skull && E::TryGetActorLocation(s_skull, q))
                bd = (q.X - g_fhSlot1.X) * (q.X - g_fhSlot1.X) + (q.Y - g_fhSlot1.Y) * (q.Y - g_fhSlot1.Y);
            bool ok = false;
            if (s_skull) {
                ue_wrap::ParamFrame fr(R::FindDispatchFunctionCached(R::ClassOf(s_skull), L"ignite"));
                ok = fr.valid() && fr.Set<float>(L"fuel", 60.f) && ue_wrap::Call(s_skull, fr);
            }
            UE_LOGI("[FURFUR-H] host: the skull slot 1 dropped (%.0f cm off) burns (ran=%d)", s_skull ? std::sqrt(bd) : -1.f,
                    ok ? 1 : 0);
        } else if (s_ff && R::IsLive(s_ff)) {
            // =far: the host's own sight held, so slot 1's own view spots it on screen at 80 m.
            if (coop::config::ReadEnv("VOTVCOOP_FURFUR_DRILL") == "far") coop::furfur_sight::DevHoldOwnSight(true);
            const bool ran = RunOn(s_ff, L"appear");
            UE_LOGI("[FURFUR-H] host: its Furfur's appear (ran=%d), haunting slot %u: shown %d, drawn here %d", ran ? 1 : 0,
                    coop::furfur_haunt::HauntedSlot(s_ff), ue_wrap::furfur::IsHidden(s_ff) ? 0 : 1, MeshDrawn(s_ff) ? 1 : 0);
        }
    }
    // A Furfur moves only once its player stands 5 m from it: the skull's ten are born at the skull, so slot 1 walks off.
    static uint64_t s_burnT = 0;
    if (host && skull && s_h == 3 && !s_burnT) s_burnT = t;
    if (host && skull && s_h == 3 && t >= s_burnT + 15000u) {
        s_h = 4;
        StepOffSlot1();
    }
    // Slot 1 takes the skull into its hand and lets it go: the host's birth of it names slot 1 its last handler.
    static int s_l = 0;
    if (slot1 && skull && s_l == 0 && t >= 44000u) {
        s_l = 1;
        UE_LOGI("[FURFUR-H] slot 1: a skull in its hand (ok=%d)",
                coop::dev::drill_hand::TakeIntoHandNow(L"animalhead_0", L"prop_wendSkull_C") ? 1 : 0);
    }
    if (slot1 && skull && s_l == 1 && t >= 48000u) {
        s_l = 2;
        void* const fn = R::FindDispatchFunctionCached(R::ClassOf(me), L"simulateDrop");
        ue_wrap::ParamFrame fr(fn);
        UE_LOGI("[FURFUR-H] slot 1: its drop (ran=%d)",
                fn && fr.valid() && fr.Set<bool>(L"dontCollect", true) && ue_wrap::Call(me, fr) ? 1 : 0);
    }
    // =microwave: slot 1 starts a microwave beside it; the host then runs the skull's own `microwave` with it, a call a
    // second until the skull's roll (one in ten) sets it alight, so its ten haunt slot 1 whoever stands nearest.
    static int s_m = 0, s_mc = 0, s_mCalls = 0;
    static void* s_mw = nullptr;
    static uint64_t s_mNext = 0, s_mBurnT = 0;
    coop::RemotePlayer* const rp1 = host ? coop::players::Registry::Get().Puppet(1) : nullptr;
    if (micro && host && s_m == 0 && t >= 40000u && session.IsSlotWorldReady(1) && rp1 && rp1->valid() && rp1->HasPose() &&
        E::TryGetActorLocation(rp1->GetActor(), g_fhSlot1)) {
        s_m = 1;
        s_mw = SpawnStamped(L"prop_microwave_C", ue_wrap::FVector{g_fhSlot1.X + 150.f, g_fhSlot1.Y, g_fhSlot1.Z});
        int32_t off = -1;
        uint8_t mask = 0;
        if (s_mw && R::FindBoolProperty(R::ClassOf(s_mw), L"powered", off, mask) && off >= 0)
            static_cast<uint8_t*>(s_mw)[off] |= mask;  // as a cord would
        UE_LOGI("[FURFUR-H] host: a powered microwave 1.5 m from slot 1 at %.0f %.0f %.0f (ok=%d)", g_fhSlot1.X,
                g_fhSlot1.Y, g_fhSlot1.Z, s_mw ? 1 : 0);
    }
    // =microwaverun: the skull inside the microwave's box once it stands, so its own run microwaves it.
    static uint64_t s_mwT = 0;
    if (microRun && host && s_m == 1 && s_mw && !s_skull) {
        if (!s_mwT) s_mwT = t;
        const int32_t bo = R::FindPropertyOffset(R::ClassOf(s_mw), L"Box");
        void* const box = bo >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(s_mw) + bo) : nullptr;
        ue_wrap::FVector in{};
        if (t >= s_mwT + 2000u && box && E::TryGetComponentLocation(box, in)) {
            s_skull = SpawnStamped(L"prop_wendSkull_C", in);
            UE_LOGI("[FURFUR-H] host: a skull inside the microwave's box at %.0f %.0f %.0f (ok=%d)", in.X, in.Y, in.Z,
                    s_skull ? 1 : 0);
        }
    }
    if (microRun && host && s_mw && t >= s_mNext && s_m >= 1 && s_m < 3) {
        s_mNext = t + 2000u;
        const int32_t oo = R::FindPropertyOffset(R::ClassOf(s_mw), L"objectsInside");
        const int32_t n = oo >= 0 ? *reinterpret_cast<int32_t*>(static_cast<char*>(s_mw) + oo + 8) : -1;
        int32_t ao = -1, to = R::FindPropertyOffset(R::ClassOf(s_mw), L"time");
        uint8_t am = 0;
        const bool active = R::FindBoolProperty(R::ClassOf(s_mw), L"active", ao, am) && ao >= 0 &&
                            (static_cast<uint8_t*>(s_mw)[ao] & am);
        UE_LOGI("[FURFUR-H] host: the microwave %s, %.1f s left, %d inside; the skull %s", active ? "runs" : "is off",
                to >= 0 ? *reinterpret_cast<float*>(static_cast<char*>(s_mw) + to) : -1.f, n,
                s_skull && R::IsLive(s_skull) ? "stands" : "is gone");
        if (s_m == 2 && (!s_skull || !R::IsLive(s_skull) || t >= s_mBurnT + 120000u)) {
            s_m = 3;
            s_mBurnT = t;
        }
    }
    if (micro && host && s_m == 1 && s_mw && coop::prop_act_kitchen::MicrowaveStarter(s_mw) == 1) {
        s_m = 2;
        s_mBurnT = t;
        if (!microRun)
            s_skull = SpawnStamped(L"prop_wendSkull_C", ue_wrap::FVector{g_fhSlot1.X + 150.f, g_fhSlot1.Y + 100.f, g_fhSlot1.Z});
        UE_LOGI("[FURFUR-H] host: slot 1 started the microwave%s (ok=%d)", microRun ? " with the skull inside" : "; a skull beside it",
                s_skull ? 1 : 0);
    }
    if (micro && !microRun && host && s_m == 2 && t >= s_mNext) {
        s_mNext = t + 1500u;
        if (!s_skull || !R::IsLive(s_skull) || s_mCalls >= 60) {
            s_m = 3;
            s_mBurnT = t;
            UE_LOGI("[FURFUR-H] host: the skull's microwave run %d times; the skull %s", s_mCalls,
                    s_skull && R::IsLive(s_skull) ? "still stands" : "burned and is gone");
        } else {
            ue_wrap::ParamFrame fr(R::FindDispatchFunctionCached(R::ClassOf(s_skull), L"microwave"));
            if (fr.valid() && fr.Set<void*>(L"microwave", s_mw) && ue_wrap::Call(s_skull, fr)) ++s_mCalls;
        }
    }
    if (micro && host && s_m == 3 && t >= s_mBurnT + 15000u) {
        s_m = 4;
        StepOffSlot1();
    }
    if (micro && slot1 && s_mc < (microRun ? 10 : 3) &&
        t >= (microRun ? 50000u : 46000u) + (microRun ? 7000u : 4000u) * static_cast<uint64_t>(s_mc)) {
        ++s_mc;
        void* mw = nullptr;
        float md = 1e30f;
        for (void* o : R::FindObjectsByClass(L"prop_microwave_C")) {
            ue_wrap::FVector q{};
            if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
            const float d = (q.X - at.X) * (q.X - at.X) + (q.Y - at.Y) * (q.Y - at.Y);
            if (d < md) { md = d; mw = o; }
        }
        ue_wrap::FVector q{};
        bool ok = false;
        if (mw && E::TryGetActorLocation(mw, q)) {
            int32_t off = -1;
            uint8_t mask = 0;
            if (R::FindBoolProperty(R::ClassOf(mw), L"powered", off, mask) && off >= 0) static_cast<uint8_t*>(mw)[off] |= mask;
            ok = ue_wrap::prop_use::CallActionOptionIndex(mw, me, nullptr, q, 8, nullptr);
        }
        UE_LOGI("[FURFUR-H] slot 1: its start of the microwave %.0f cm off (ran=%d)", mw ? std::sqrt(md) : -1.f, ok ? 1 : 0);
    }
    // Every Furfur here: the nearest shown one, and the counts.
    int all = 0, shown = 0, drawn = 0, haunting1 = 0;
    void* nearF = nullptr;
    float nd = 1e30f;
    for (void* o : R::FindObjectsByClass(L"wendussy_C")) {
        ue_wrap::FVector q{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
        ++all;
        if (host && coop::furfur_haunt::HauntedSlot(o) == 1) ++haunting1;
        if (ue_wrap::furfur::IsHidden(o)) continue;
        ++shown;
        if (MeshDrawn(o)) ++drawn;
        const float d = (q.X - at.X) * (q.X - at.X) + (q.Y - at.Y) * (q.Y - at.Y);
        if (d < nd) {
            nd = d;
            nearF = o;
            g_fhLast = q;
        }
    }
    if ((slot1 || roam) && nearF && t >= 44000u && t < (roam ? 380000u : skull || micro ? 260000u : 100000u)) {
        const ue_wrap::FVector cam = E::GetCameraLocation();
        const float dx = g_fhLast.X - cam.X, dy = g_fhLast.Y - cam.Y, dz = g_fhLast.Z + 100.f - cam.Z;
        const float yaw = std::atan2(dy, dx) * 57.2957795f;
        const float pitch = std::atan2(dz, std::sqrt(dx * dx + dy * dy)) * 57.2957795f;
        if (void* const ctrl = E::GetController(me)) E::SetControlRotation(ctrl, ue_wrap::FRotator{pitch, yaw, 0.f});
    }
    if (slot1 && s_c == 0 && t >= (roam ? 384000u : skull || micro ? 204000u : 104000u)) {
        s_c = 1;
        void* const d = coop::furfur_sight::TakeDream();
        UE_LOGI("[FURFUR-H] slot 1: its nightmare's dream %ls (began=%d)", d ? R::ToString(R::NameOf(d)).c_str() : L"none",
                ue_wrap::sleep::BeginNightmare(d) ? 1 : 0);
    }
    static uint64_t s_next = 0;
    if (t < 44000u || t > 420000u || t < s_next) return;
    s_next = t + 2000u;
    int bones = 0;
    for (void* o : R::FindObjectsByClass(L"prop_C")) {
        ue_wrap::FVector q{};
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") && E::TryGetActorLocation(o, q) &&
            (q.X - g_fhLast.X) * (q.X - g_fhLast.X) + (q.Y - g_fhLast.Y) * (q.Y - g_fhLast.Y) < 500.f * 500.f)
            ++bones;
    }
    const auto h = coop::furfur_haunt::DevRead();
    const auto c = coop::furfur_sight::DevRead();
    UE_LOGI("[FURFUR-H] %s t=%llu: furfurs %d (haunting slot 1: %d), shown %d, drawn %d, last at %.0f %.0f %.0f; props "
            "within 5 m %d, totems %d; shows sent %u hides sent %u shown %u faded %u moves %u cam %llu; seen sent %u "
            "vanished %u boned %u; here at %.0f %.0f %.0f",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), all, haunting1, shown, drawn, g_fhLast.X,
            g_fhLast.Y, g_fhLast.Z, bones, CountLive(L"prop_wtotem_1_C"), h.showsSent, h.hidesSent, h.shown, h.faded,
            h.moves, coop::served_player::DevCameraAnswers(), c.sent, c.vanished, c.boned, at.X, at.Y, at.Z);
    if (host && t >= (roam ? 406000u : skull || micro ? 226000u : 126000u)) ArmDone();
}

}  // namespace coop::dev::entity_probe::detail
