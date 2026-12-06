// src/harness/autotest/autotest_atv_passenger_03.cpp -- part 3 of 3 of autotest_atv_passenger (see harness/autotest.h); its arms are told where
// each is defined. TEST-ONLY.

#include "autotest_atv_passenger_detail.h"   // co-located private header

#include "ue_wrap/devices/atv_passenger_seat.h"

namespace harness::autotest::detail {

void RunClient() {
    bool ready = false;
    for (int i = 0; i < 480 && !ready; ++i) {
        OnGameThread([&] { ready = coop::net_pump::HasAnnouncedWorldReady(); });
        if (!ready) ::Sleep(500);
    }
    ::Sleep(10000);
    Write("client_ready", "x");
    std::string key;
    if (!Await("atv_key", &key)) return;
    Find find{std::wstring(key.begin(), key.end())};
    for (int i = 0; i < 300 && !find.actor; ++i) {
        OnGameThread([&] {
            if (A::EnsureResolved()) A::ForEachAtv(&ByKey, &find);
        });
        if (!find.actor) ::Sleep(100);
    }
    g_atv = find.actor;
    g_key = find.key;
    if (!g_atv) {
        UE_LOGW("atv-passenger: VERDICT ABORT -- the client never had the ATV keyed '%hs'", key.c_str());
        return;
    }
    ::Sleep(2000);
    Write("client_found", "x");
    RunSteps();
}

// The view sweep (VOTVCOOP_ATV_PASSENGER_MODE=view, the host alone, midday): the host takes the passenger seat at each
// of a row of places and shoots its own view; `atv-passenger: VIEW` logs each place and the eye in the ATV's frame.
void RunViewSweep() {
    ::Sleep(25000);
    OnGameThread([] {
        coop::dev::set_clock::ApplyTimeFraction(0.5f);
        if (A::EnsureResolved()) A::ForEachAtv(&FirstAtv, &g_atv);
    });
    if (!g_atv) { UE_LOGW("atv-passenger: VIEW no ATV"); return; }
    Settle();
    const float places[][2] = {{-60.f, 160.f}, {-60.f, 170.f}, {-80.f, 160.f}};
    for (const auto& pl : places) {
        OnGameThread([] {
            ue_wrap::FVector at{};
            ue_wrap::FRotator rot{};
            if (!A::GetRootTransform(g_atv, at, rot)) return;
            const float yaw = (rot.Yaw + 90.f) * 0.01745329252f;
            E::TeleportTo(Me(), {at.X + std::cos(yaw) * 200.f, at.Y + std::sin(yaw) * 200.f, at.Z + 60.f},
                          ue_wrap::FRotator{0.f, rot.Yaw - 90.f, 0.f});
        });
        ::Sleep(1500);
        void* box = nullptr;
        bool sat = false;
        OnGameThread([&] {
            PS::SetSeatOffsetsForDrill(pl[0], pl[1]);
            box = PS::SpawnSitBox(g_atv);
            if (box) PS::Sit(Me(), g_atv, box);
            void* on = nullptr;
            sat = E::ReadMainPlayerSittingOn(Me(), on) && on == g_atv;
            if (sat) E::SetActorRootCollisionEnabled(Me(), 1);
        });
        ::Sleep(4000);
        OnGameThread([&] {
            ue_wrap::FVector atv{}, cam = E::GetCameraLocation();
            ue_wrap::FRotator rot{};
            E::TryGetActorLocation(g_atv, atv);
            E::TryGetActorRotation(g_atv, rot);
            const float c = std::cos(-rot.Yaw * 0.01745329252f), sn = std::sin(-rot.Yaw * 0.01745329252f);
            const float dx = cam.X - atv.X, dy = cam.Y - atv.Y;
            UE_LOGI("atv-passenger: VIEW ahead=%.0f up=%.0f sat=%d eye=(%.0f,%.0f,%.0f)", pl[0], pl[1], sat ? 1 : 0,
                    dx * c - dy * sn, dx * sn + dy * c, cam.Z - atv.Z);
        });
        wchar_t label[64];
        std::swprintf(label, 64, L"view-ahead%d-up%d", static_cast<int>(pl[0]), static_cast<int>(pl[1]));
        harness::screenshot::Capture(label);
        OnGameThread([&] {
            PS::Unsit(Me());
            E::SetActorRootCollisionEnabled(Me(), 3);
            if (box) E::DestroyActor(box);
        });
        ::Sleep(1500);
    }
    UE_LOGI("atv-passenger: DONE");
}

// A third peer's watch (VOTVCOOP_ATV_PASSENGER_WATCH=1): the ATV the host names, sampled every 50 ms; each second
// with the ATV moving logs `atv-passenger: WATCH` with the most the driver's body (slot 0) and the passenger's (slot 1)
// stood off their places in that second.
void RunWatcher() {
    bool ready = false;
    for (int i = 0; i < 960 && !ready; ++i) {
        OnGameThread([&] { ready = coop::net_pump::HasAnnouncedWorldReady(); });
        if (!ready) ::Sleep(500);
    }
    std::string key;
    if (!Await("atv_key", &key, 600)) return;
    UE_LOGI("atv-passenger: WATCH started on '%hs'", key.c_str());
    ue_wrap::FVector last{};
    bool haveLast = false;
    for (;;) {
        Find find{std::wstring(key.begin(), key.end())};   // the actor each second: a join may replace it
        OnGameThread([&] { if (A::EnsureResolved()) A::ForEachAtv(&ByKey, &find); });
        if (find.actor != g_atv) haveLast = false;
        g_atv = find.actor;
        float worstDrv = 0.f, worstPass = 0.f, moved = 0.f;
        for (int i = 0; i < 20; ++i) {
            OnGameThread([&] {
                if (!g_atv || !R::IsLive(g_atv)) return;
                ue_wrap::FVector at{}, seat{}, body{};
                ue_wrap::FRotator r{};
                E::TryGetActorLocation(g_atv, at);
                if (haveLast) moved += Dist(at, last);
                last = at;
                haveLast = true;
                auto& reg = coop::players::Registry::Get();
                coop::RemotePlayer* d = reg.Puppet(0);
                coop::RemotePlayer* p = reg.Puppet(1);
                if (d && d->valid() && E::TryGetActorLocation(d->GetActor(), body) && A::GetSeatTransform(g_atv, seat, r))
                    worstDrv = (std::max)(worstDrv, Dist(body, seat));
                if (p && p->valid() && E::TryGetActorLocation(p->GetActor(), body) && PS::BodyTransform(g_atv, seat, r))
                    worstPass = (std::max)(worstPass, Dist(body, seat));
            });
            ::Sleep(50);
        }
        if (moved > 20.f)
            UE_LOGI("atv-passenger: WATCH moved=%.0fcm/s driverOff=%.0f passengerOff=%.0f", moved, worstDrv, worstPass);
    }
}

}  // namespace harness::autotest::detail
