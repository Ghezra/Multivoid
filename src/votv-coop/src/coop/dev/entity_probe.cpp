// coop/dev/entity_probe.cpp -- [dev] the wiki's extraterrestrials on every peer (VOTVCOOP_ENTITY_PROBE=1 on every
// peer). HOST: from 35 s, every 20 s the next class of the list is loaded and spawned 30 m before its player, and
// destroyed 12 s on (`[ENTITY] host: spawn`, `destroy`). Every peer, each 4 s (`[ENTITY]`): its live count of each
// class of the list that has one, so a class the host spawned and a client never counted, or kept, is seen.
// VOTVCOOP_ENTITY_PROBE=real: the game's own spawns instead -- 35 s the super fog as its event spawns it (its own
// spawnUfo mints the Thunder Wisp), 75 s the signal screen's spawn_trifo (the TriFO).

#include "coop/dev/entity_probe.h"
#include "entity_probe_detail.h"   // co-located private header: the arms (entity_probe_01.cpp .. entity_probe_19.cpp)

namespace coop::dev::entity_probe {
using namespace detail;


void Tick(coop::net::Session* session) {
    if (!Armed() || !session || !session->running() || !session->connected()) return;
    const bool host = session->role() == coop::net::Role::Host;
    const uint64_t now = ::GetTickCount64();
    if (!g_startAt) {
        g_startAt = now;
        UE_LOGI("[ENTITY] probe armed");
    }
    const uint64_t t = now - g_startAt;
    if (host) {
        // The list's spawn and destroy belong to the list's own values (1, anom): every other arm sets its own scene, and the
        // list's creatures 30 m before the host walked into it (a tentacle ball blew up about 3 min 11 s into each run).
        if (Real()) RealStep(t);
        else if (ListMode()) HostStep(now, t);
    }
    if (Lamps()) {
        LampsStep(host, t);
        return;
    }
    if (ChurnMode()) {
        ChurnStep(host, t);
        return;
    }
    if (DroneMode()) {
        DroneStep(host, t);
        return;
    }
    if (PhotoMode()) {
        PhotoStep(host, t);
        return;
    }
    if (PourMode()) {
        PourStep(host, t);
        return;
    }
    if (AtvMode()) {
        AtvStep(host, t);
        return;
    }
    if (GasMode()) {
        GasStep(host, t);
        return;
    }
    if (PicMode()) {
        PicStep(host, t);
        return;
    }
    if (ZipMode()) {
        ZipStep(host, t);
        return;
    }
    if (GrimeMode()) {
        GrimeStep(host, t);
        return;
    }
    if (RugMode()) {
        RugStep(host, t);
        return;
    }
    if (AtvSoundMode()) {
        AtvSoundStep(host, t);
        return;
    }
    if (FillMode()) {
        FillStep(*session, host, t);
        return;
    }
    if (MopMode()) {
        MopStep(host, t);
        return;
    }
    if (BombMode()) {
        BombStep(host, t);
        return;
    }
    if (SkinMsgMode()) {
        SkinMsgStep(*session, host, t);
        return;
    }
    if (FogMode()) {
        FogStep(host, t);
        return;
    }
    if (FridgeMode()) {
        FridgeStep(host, t);
        return;
    }
    if (CamWatchMode()) {
        CamWatchStep(*session, host, t);
        return;
    }
    if (SndPathMode()) {
        SndPathStep(host, t);
        return;
    }
    if (CamAimMode()) {
        CamAimStep(host, t);
        return;
    }
    if (UiDumpMode()) {
        UiDumpStep(host, t);
        return;
    }
    if (BagPileMode()) {
        BagPileStep(host, t);
        return;
    }
    if (DiscListMode()) {
        DiscListStep(host, t);
        return;
    }
    if (CamScreenMode()) {
        CamScreenStep(host, t);
        return;
    }
    if (BagSelectMode()) {
        BagSelectStep(*session, host, t);
        return;
    }
    if (QuitGameMode()) {
        QuitGameStep(host, t);
        return;
    }
    if (SoapMode()) {
        SoapStep(host, t);
        return;
    }
    if (ForkMode()) {
        ForkStep(host, t);
        return;
    }
    if (PosterPutMode()) {
        PosterPutStep(host, t);
        return;
    }
    if (KfixMode()) {
        KfixStep(host, t);
        return;
    }
    if (FogEyesMode()) {
        FogEyesStep(host, t);
        return;
    }
    if (SkerfMode()) {
        SkerfStep(host, t);
        return;
    }
    if (SrvAlertMode()) {
        SrvAlertStep(host, t);
        return;
    }
    if (RadarModMode()) {
        RadarModStep(*session, host, t);
        return;
    }
    if (FeedMode()) {
        FeedStep(host, t);
        return;
    }
    if (FeedStayMode()) {
        FeedStayStep(*session, host, t);
        return;
    }
    if (DeadTargetMode()) {
        DeadTargetStep(*session, host, t);
        return;
    }
    if (BagRealMode()) {
        BagRealStep(*session, host, t);
        return;
    }
    if (RockThrowMode()) {
        RockThrowStep(*session, host, t);
        return;
    }
    if (DetectMode()) {
        DetectStep(*session, host, t);
        return;
    }
    if (PinnedMode()) {
        PinnedStep(*session, host, t);
        return;
    }
    if (NailHeldMode()) {
        NailHeldStep(*session, host, t);
        return;
    }
    if (LiftItemsMode()) {
        LiftItemsStep(*session, host, t);
        return;
    }
    if (ThrowLandMode()) {
        ThrowLandStep(*session, host, t);
        return;
    }
    if (ContendMode()) {
        ContendStep(*session, host, t);
        return;
    }
    if (WalkPushMode()) {
        WalkPushStep(*session, host, t);
        return;
    }
    if (StackGrabMode()) {
        StackGrabStep(*session, host, t);
        return;
    }
    if (PileWatchMode()) {
        PileWatchStep(*session, host, t);
        return;
    }
    if (PileFallMode()) {
        PileFallStep(*session, host, t);
        return;
    }
    if (ParkRestMode()) {
        ParkRestStep(*session, host, t);
        return;
    }
    if (AtmMode()) {
        AtmStep(*session, host, t);
        return;
    }
    if (AwardMode()) {
        AwardStep(*session, host, t);
        return;
    }
    if (BadSunDeathMode()) {
        BadSunDeathStep(*session, host, t);
        return;
    }
    if (RakeMode()) {
        RakeStep(host, t);
        return;
    }
    if (SprayMode()) {
        SprayStep(host, t);
        return;
    }
    if (SwitchMode()) {
        SwitchStep(*session, host, t);
        return;
    }
    if (ChargeMode()) {
        ChargeStep(*session, host, t);
        return;
    }
    if (ToolsMode()) {
        ToolsStep(*session, host, t);
        return;
    }
    if (FishMode()) {
        FishStep(*session, host, t);
        return;
    }
    if (PooMode()) {
        PooStep(*session, host, t);
        return;
    }
    if (UsedOnMode()) {
        UsedOnStep(*session, host, t);
        return;
    }
    if (HostActMode()) {
        HostActStep(*session, host, t);
        return;
    }
    if (LeftoverMode()) {
        LeftoverStep(*session, host, t);
        return;
    }
    if (CompostMode()) {
        CompostStep(*session, host, t);
        return;
    }
    if (GroupAMode()) {
        GroupAStep(*session, host, t);
        return;
    }
    if (GroupBMode()) {
        GroupBStep(*session, host, t);
        return;
    }
    if (GroupCMode()) {
        GroupCStep(*session, host, t);
        return;
    }
    if (GroupDMode()) {
        GroupDStep(*session, host, t);
        return;
    }
    if (GroupEMode()) {
        GroupEStep(*session, host, t);
        return;
    }
    if (GroupFMode()) {
        GroupFStep(*session, host, t);
        return;
    }
    if (GroupGMode()) {
        GroupGStep(*session, host, t);
        return;
    }
    if (GroupRMode()) {
        GroupRStep(*session, host, t);
        return;
    }
    if (GroupKMode()) {
        GroupKStep(*session, host, t);
        return;
    }
    if (GroupVMode()) {
        GroupVStep(*session, host, t);
        return;
    }
    if (GroupXMode()) {
        GroupXStep(*session, host, t);
        return;
    }
    if (GroupNMode()) {
        GroupNStep(*session, host, t);
        return;
    }
    if (GroupWMode()) {
        GroupWStep(*session, host, t);
        return;
    }
    if (GroupYMode()) {
        GroupYStep(*session, host, t);
        return;
    }
    if (GroupZMode()) {
        GroupZStep(*session, host, t);
        return;
    }
    if (GroupQMode()) {
        GroupQStep(*session, host, t);
        return;
    }
    if (GroupJMode()) {
        GroupJStep(*session, host, t);
        return;
    }
    if (SeatsMode()) {
        SeatsStep(*session, host, t);
        return;
    }
    if (PhysgunMode()) {
        PhysgunStep(*session, host, t);
        return;
    }
    if (Births2Mode()) {
        Births2Step(*session, host, t);
        return;
    }
    if (StatesMode()) {
        StatesStep(*session, host, t);
        return;
    }
    if (Tools2Mode()) {
        Tools2Step(*session, host, t);
        return;
    }
    if (BowlsMode()) {
        BowlsStep(*session, host, t);
        return;
    }
    if (MiscMode()) {
        MiscStep(*session, host, t);
        return;
    }
    if (GunsMode()) {
        GunsStep(*session, host, t);
        return;
    }
    if (StarsMode()) {
        StarsStep(*session, host, t);
        return;
    }
    if (RemoteMode()) {
        RemoteStep(*session, host, t);
        return;
    }
    if (ShotgunsMode()) {
        ShotgunsStep(*session, host, t);
        return;
    }
    if (SonicMode()) {
        SonicStep(*session, host, t);
        return;
    }
    if (DiscsMode()) {
        DiscsStep(*session, host, t);
        return;
    }
    if (DartMode()) {
        DartStep(*session, host, t);
        return;
    }
    if (EvilErieMode()) {
        EvilErieStep(*session, host, t);
        return;
    }
    if (BunnyMode()) {
        BunnyStep(*session, host, t);
        return;
    }
    if (SpawnersMode()) {
        SpawnersStep(host, t);
        return;
    }
    if (BuildAskMode()) {
        BuildAskStep(*session, host, t);
        return;
    }
    if (OmegaHoldMode()) {
        OmegaHoldStep(*session, host, t);
        return;
    }
    if (ErieMode()) {
        ErieStep(*session, host, t);
        return;
    }
    if (HalloweenMode()) {
        HalloweenStep(*session, host, t);
        return;
    }
    if (PrankMode()) {
        PrankStep(host, t);
        return;
    }
    if (EasterMode()) {
        EasterStep(*session, host, t);
        return;
    }
    if (ChurchMode()) {
        ChurchStep(host, t);
        return;
    }
    if (ApparMode()) {
        ApparStep(host, t);
        return;
    }
    if (HuntMode()) {
        HuntStep(*session, host, t);
        return;
    }
    if (KrampusHitMode()) {
        KrampusHitStep(*session, host, t);
        return;
    }
    if (WispVarMode()) {
        WispVarStep(*session, host, t);
        return;
    }
    if (HillRollMode()) {
        HillRollStep(*session, host, t);
        return;
    }
    if (ZSwingMode()) {
        ZSwingStep(*session, host, t);
        return;
    }
    if (FakeLmaosMode()) {
        FakeLmaosStep(*session, host, t);
        return;
    }
    if (SnowmanMode()) {
        SnowmanStep(*session, host, t);
        return;
    }
    if (DeerHuntMode()) {
        DeerHuntStep(*session, host, t);
        return;
    }
    if (FleshRainMode()) {
        FleshRainStep(*session, host, t);
        return;
    }
    if (XmasGiftsMode()) {
        XmasGiftsStep(*session, host, t);
        return;
    }
    if (MadnessMode()) {
        MadnessStep(*session, host, t);
        return;
    }
    if (Hunt5Mode()) {
        Hunt5Step(*session, host, t);
        return;
    }
    if (NisseMode()) {
        NisseStep(*session, host, t);
        return;
    }
    if (P5Mode()) {
        P5Step(*session, host, t);
        return;
    }
    if (GapsMode()) {
        GapsStep(*session, host, t);
        return;
    }
    if (OpenMode()) {
        OpenStep(*session, host, t);
        return;
    }
    if (PartialsMode()) {
        PartialsStep(*session, host, t);
        return;
    }
    if (SharedMode()) {
        SharedStep(*session, host, t);
        return;
    }
    if (AuditLeftMode()) {
        AuditLeftStep(*session, host, t);
        return;
    }
    if (ArirShipMode()) {
        ArirShipStep(*session, host, t);
        return;
    }
    if (WispZapMode()) {
        WispZapStep(*session, host, t);
        return;
    }
    if (KrampusFireMode()) {
        KrampusFireStep(*session, host, t);
        return;
    }
    if (BirchGazeMode()) {
        BirchGazeStep(*session, host, t);
        return;
    }
    if (RufusGrabMode()) {
        RufusGrabStep(*session, host, t);
        return;
    }
    if (RufusMode()) {
        RufusStep(*session, host, t);
        return;
    }
    if (LakeGlowMode()) {
        LakeGlowStep(*session, host, t);
        return;
    }
    if (LockerHeadMode()) {
        LockerHeadStep(*session, host, t);
        return;
    }
    if (BedFireMode()) {
        BedFireStep(*session, host, t);
        return;
    }
    if (SleepEvMode()) {
        SleepEvStep(*session, host, t);
        return;
    }
    if (FurfurMode()) {
        FurfurStep(*session, host, t);
        return;
    }
    if (SnowRollMode()) {
        SnowRollStep(*session, host, t);
        return;
    }
    if (NestFeedMode()) {
        NestFeedStep(*session, host, t);
        return;
    }
    if (SkullzoneMode()) {
        SkullzoneStep(*session, host, t);
        return;
    }
    if (FurfurHauntMode()) {
        FurfurHauntStep(*session, host, t);
        return;
    }
    if (BunnyHitMode()) {
        BunnyHitStep(*session, host, t);
        return;
    }
    if (NestHuntMode()) {
        NestHuntStep(*session, host, t);
        return;
    }
    if (PlankMode()) {
        PlankStep(*session, host, t);
        return;
    }
    if (PaperMode()) {
        PaperStep(*session, host, t);
        return;
    }
    if (DollMode()) {
        DollStep(*session, host, t);
        return;
    }
    if (BoomMode()) {
        BoomStep(*session, host, t);
        return;
    }
    if (PropGunMode()) {
        PropGunStep(host, t);
        return;
    }
    if (SparkMode()) {
        SparkStep(host, t);
        return;
    }
    if (StrutMode()) {
        StrutStep(host, t);
        return;
    }
    if (GlueMode()) {
        GlueStep(host, t);
        return;
    }
    if (CircuitMode()) {
        CircuitStep(*session, host, t);
        return;
    }
    if (CarryFillMode()) {
        CarryFillStep(*session, host, t);
        return;
    }
    if (RitualMode()) {
        RitualStep(*session, host, t);
        return;
    }
    if (PartsMode()) {
        PartsStep(*session, host, t);
        return;
    }
    if (Batch6Mode()) {
        Batch6Step(*session, host, t);
        return;
    }
    if (Batch5Mode()) {
        Batch5Step(*session, host, t);
        return;
    }
    if (Batch4Mode()) {
        Batch4Step(*session, host, t);
        return;
    }
    if (Batch3Mode()) {
        Batch3Step(*session, host, t);
        return;
    }
    if (ArirMode()) {
        ArirStep(*session, host, t);
        return;
    }
    if (SpawnsMode()) {
        SpawnsStep(*session, host, t);
        return;
    }
    if (JointMode()) {
        JointStep(*session, host, t);
        return;
    }
    if (WireMode()) {
        WireStep(*session, host, t);
        return;
    }
    if (PgunMode()) {
        PgunStep(host, t);
        return;
    }
    if (GunMode()) {
        GunStep(host, t);
        return;
    }
    if (FlameMode()) {
        FlameStep(host, t);
        return;
    }
    if (ChiveMode()) {
        ChiveStep(host, t);
        return;
    }
    if (VendMode()) {
        VendStep(*session, host, t);
        return;
    }
    if (MbloodMode()) {
        MbloodStep(host, t);
        return;
    }
    if (KcamMode()) {
        KcamStep(host, t);
        return;
    }
    if (KrepMode()) {
        KrepStep(*session, host, t);
        return;
    }
    if (CraftMode()) {
        CraftStep(host, t);
        return;
    }
    if (HoseFaucetMode()) {
        HoseFaucetStep(host, t);
        return;
    }
    if (SkeleMode()) {
        SkeleStep(*session, host, t);
        return;
    }
    if (XmasMode()) {
        XmasStep(host, t);
        return;
    }
    if (ChipCueMode()) {
        ChipCueStep(host, t);
        return;
    }
    if (Catalog()) {
        static bool s_dumped = false;
        if (host && !s_dumped && t >= 20000u) {
            s_dumped = true;
            DumpTable(L"list_store");
            DumpTable(L"list_props");
            UE_LOGI("[ENTITY] done");
        }
        return;
    }
    if (Scrap()) {
        ScrapStep(*session, host, t);
        return;
    }
    if (Four()) {
        FourStep(*session, host, t);
        return;
    }
    if (Anom()) {
        static bool s_driven = false;
        if (!s_driven && t >= 45000u) {
            s_driven = true;
            Drive();
        }
        const uint64_t end = 80000u + ListCount() * 20000u + 20000u;
        if (t >= 30000u && now >= g_nextLog && t <= end) {
            g_nextLog = now + (t < 80000u ? 10000u : 4000u);
            if (t < 80000u) Census(host, t);
            else {
                std::wstring line;
                for (size_t i = 0; i < ListCount(); ++i)
                    if (const size_t n = LiveCount(List()[i])) line += std::wstring(List()[i]) + L"=" + std::to_wstring(n) + L" ";
                UE_LOGI("[ENTITY] %s t=%llu: %ls", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u),
                        line.c_str());
            }
        }
        static bool s_adone = false;
        if (!s_adone && t >= end + 2000u) {
            s_adone = true;
            Census(host, t);
            UE_LOGI("[ENTITY] done");
        }
        return;
    }
    if (t >= 30000u && now >= g_nextLog && t <= 35000u + kCount * 20000u + 20000u) {
        g_nextLog = now + 4000u;
        std::wstring line;
        for (const wchar_t* c : kClasses)
            if (const size_t n = LiveCount(c)) line += std::wstring(c) + L"=" + std::to_wstring(n) + L" ";
        if (const size_t n = LiveCount(L"superFog_C")) line += L"superFog_C=" + std::to_wstring(n) + L" ";
        UE_LOGI("[ENTITY] %s t=%llu: %ls", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u),
                line.c_str());
    }
    static bool s_done = false;
    if (!s_done && t >= 35000u + kCount * 20000u + 22000u) {
        s_done = true;
        UE_LOGI("[ENTITY] done");
    }
}

}  // namespace coop::dev::entity_probe
