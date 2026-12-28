// coop/dev/entity_probe.cpp -- [dev] the wiki's extraterrestrials on every peer (VOTVCOOP_ENTITY_PROBE=1 on every
// peer). HOST: from 35 s, every 20 s the next class of the list is loaded and spawned 30 m before its player, and
// destroyed 12 s on (`[ENTITY] host: spawn`, `destroy`). Every peer, each 4 s (`[ENTITY]`): its live count of each
// class of the list that has one, so a class the host spawned and a client never counted, or kept, is seen.
// VOTVCOOP_ENTITY_PROBE=real: the game's own spawns instead -- 35 s the super fog as its event spawns it (its own
// spawnUfo mints the Thunder Wisp), 75 s the signal screen's spawn_trifo (the TriFO).
// A list (VOTVCOOP_ENTITY_PROBE=soap,flame,seats) runs its arms one after another in one session, each on its own clock
// from 0. The host ends an arm at its own end (an arm's `[ENTITY] done`, or kArmCap): it logs the arm done by name,
// empties its hand, orders every client beside the spot where the first arm found the host, and sends the next arm's
// word on the drill marker lane (kEntitySeq); 3 s on it destroys the props, creatures and event actors born during
// the arm and moves itself back to that spot. A client empties its hand at the word and starts the next arm the host's
// arm length after its own last start (see Advance). After the last, `[ENTITY] done`. An arm named twice runs once
// (its steps are one-shot statics). A client that joins after the first arm's end runs from the first arm until the
// host's next word.

#include "coop/dev/entity_probe.h"
#include "coop/dev/drill_marker.h"
#include "entity_probe_detail.h"   // co-located private header: the arms (entity_probe_01.cpp .. entity_probe_40.cpp)

namespace coop::dev::entity_probe {
namespace detail {
namespace {

namespace DM = coop::dev::drill_marker;
namespace EL = coop::element;

constexpr uint64_t kArmCap = 600000u;   // an arm with no end of its own by then is ended by the host
constexpr uint64_t kClearAfter = 3000u; // the leftovers are destroyed this long after the arm's end
constexpr EL::ElementType kCleared[] = {EL::ElementType::Prop, EL::ElementType::Npc, EL::ElementType::WorldActor};
// The host's word: the next arm's 1-based index in the low 8 bits, the ended arm's length in 100 ms above them.
constexpr uint32_t kIdxBits = 8;
constexpr size_t kMaxArms = (1u << kIdxBits) - 2;

struct Seq {
    std::vector<std::string> arms;  // the list's arms in order, each once
    size_t idx = 0;                 // the running arm
    bool over = false;              // past the last arm
    bool armDone = false;           // the running arm said its end
};

Seq& S() {
    static Seq s = [] {
        Seq q;
        const std::string env = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE");
        size_t at = 0;
        while (at <= env.size()) {
            size_t comma = env.find(',', at);
            if (comma == std::string::npos) comma = env.size();
            std::string a = env.substr(at, comma - at);
            a.erase(0, a.find_first_not_of(' '));
            a.erase(a.find_last_not_of(' ') + 1);
            if (a.empty()) {
            } else if (q.arms.size() == kMaxArms) {
                UE_LOGW("[ENTITY] the list is past %zu arms; %s and the rest are dropped", kMaxArms, a.c_str());
                break;
            } else if (std::find(q.arms.begin(), q.arms.end(), a) == q.arms.end()) {
                q.arms.push_back(a);
            } else {
                UE_LOGW("[ENTITY] the list names %s twice; it runs once", a.c_str());
            }
            at = comma + 1;
        }
        return q;
    }();
    return s;
}

bool Sequence() { return S().arms.size() > 1; }

struct Home {
    ue_wrap::FVector at{};
    ue_wrap::FRotator rot{}, view{};
    bool have = false;
};
Home g_home;
std::set<EL::ElementId> g_before;                         // HOST: the cleared kinds' ids live at the arm's start
std::vector<EL::Registry::ActorIdPair> g_leftover;        // HOST: born during the ended arm, destroyed at g_clearAt
uint64_t g_clearAt = 0;

// The host's own elements of the cleared kinds, live now.
std::vector<EL::Registry::ActorIdPair> HostLive() {
    std::vector<EL::Registry::ActorIdPair> all, part;
    for (const EL::ElementType k : kCleared) {
        EL::Registry::Get().SnapshotActorsByType(k, part);
        for (const auto& p : part)
            if (!p.mirror && EL::Registry::IsHostId(p.id) && R::IsLiveByIndex(p.actor, p.internalIdx)) all.push_back(p);
    }
    return all;
}

void NoteBefore() {
    g_before.clear();
    for (const auto& p : HostLive()) g_before.insert(p.id);
}

void EmptyHand() {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    coop::director::CallOnPlayer(me, L"dropGrabObject");
    coop::dev::drill_hand::TakeIntoHandNow(L"None", nullptr);
}

// HOST: the ended arm's leftovers noted; slot k sent k x (23 cm back, 25 cm right) of home, where a join at the host
// leaves slot 1 (the rig: (-1068,552) by (-1044,576)), so no body stands on the host's spot when it moves there at
// HostClear (one there pushes the host aside, 2.5 m on the rig).
void HostReset(coop::net::Session& session, uint64_t now) {
    if (g_spawned && R::IsLive(g_spawned)) E::DestroyActor(g_spawned);
    EmptyHand();
    g_leftover.clear();
    for (const auto& p : HostLive())
        if (!g_before.count(p.id)) g_leftover.push_back(p);
    g_clearAt = now + kClearAfter;
    if (!g_home.have) return;
    const float yaw = g_home.rot.Yaw * 3.14159265f / 180.f;
    const float dx = -23.f * std::cos(yaw) - 25.f * std::sin(yaw), dy = -23.f * std::sin(yaw) + 25.f * std::cos(yaw);
    int ordered = 0;
    for (uint8_t slot = 1; slot < coop::net::kMaxPeers; ++slot)
        if (coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(slot); rp && rp->valid()) {
            const float k = static_cast<float>(slot);
            const ue_wrap::FVector at{g_home.at.X + k * dx, g_home.at.Y + k * dy, g_home.at.Z};
            ordered += coop::teleport_client::OrderToPose(session, slot, at, g_home.rot) ? 1 : 0;
        }
    UE_LOGI("[ENTITY] host: %d clients ordered beside home; %zu leftovers to clear", ordered, g_leftover.size());
}

// HOST, kClearAfter on: the leftovers destroyed and the host back home.
void HostClear() {
    int n = 0;
    for (const auto& p : g_leftover)
        if (R::IsLiveByIndex(p.actor, p.internalIdx) && E::DestroyActor(p.actor)) ++n;
    UE_LOGI("[ENTITY] host: cleared %d of the %zu the arm left", n, g_leftover.size());
    g_leftover.clear();
    NoteBefore();
    void* const me = coop::players::Registry::Get().Local();
    if (!g_home.have || !me) return;
    const bool moved = E::TeleportTo(me, g_home.at, g_home.rot);
    E::SetControlRotation(E::GetController(me), g_home.view);
    UE_LOGI("[ENTITY] host: back home (%.0f,%.0f,%.0f) (ok=%d)", g_home.at.X, g_home.at.Y, g_home.at.Z, moved ? 1 : 0);
}

// The running arm ends and `next` starts (past the last: the list is over), `start` its clock's 0: the host's now; a
// client's own last start plus the host's arm length, so a client keeps the lag behind the host its join gave the first
// arm (an arm's client steps are timed for that lag, ~10-20 s on the rig) and waits out any rest of it.
void Advance(coop::net::Session& session, bool host, size_t next, uint64_t now, uint64_t start, bool capped) {
    Seq& s = S();
    UE_LOGI("[ENTITY] done %s%s", s.arms[s.idx].c_str(), capped ? " (no end of its own; ended at the cap)" : "");
    if (host) HostReset(session, now);
    else EmptyHand();
    s.idx = next;
    s.armDone = false;
    if (host) {
        const uint64_t len = std::min<uint64_t>((now - g_startAt) / 100u, (1u << (32 - kIdxBits)) - 1u);
        DM::Send(session, DM::Tag::kEntitySeq, static_cast<uint32_t>(len << kIdxBits) | static_cast<uint32_t>(next + 1));
    }
    if (next >= s.arms.size()) {
        s.over = true;
        UE_LOGI("[ENTITY] done");
        return;
    }
    g_startAt = start;
    g_nextLog = 0;
    g_next = 0;
    g_spawned = nullptr;
    g_spawnedAt = 0;
    UE_LOGI("[ENTITY] arm %s (%zu of %zu)%s", s.arms[next].c_str(), next + 1, s.arms.size(),
            start > now ? (" in " + std::to_string((start - now) / 1000u) + " s").c_str() : "");
}

// A list's step, before the running arm's: false once the list is over.
bool SeqStep(coop::net::Session& session, bool host, uint64_t now) {
    Seq& s = S();
    static bool s_began = false;
    if (!s_began) {
        s_began = true;
        DM::Enable();
        UE_LOGI("[ENTITY] a list of %zu arms; arm %s (1 of %zu)", s.arms.size(), s.arms[0].c_str(), s.arms.size());
        if (host) NoteBefore();
    }
    if (host && !g_home.have)
        if (void* const me = coop::players::Registry::Get().Local(); me && E::TryGetActorLocation(me, g_home.at)) {
            E::TryGetActorRotation(me, g_home.rot);
            g_home.view = E::GetControlRotation(E::GetController(me));
            g_home.have = true;
        }
    if (host && g_clearAt && now >= g_clearAt) {   // after the last arm too
        g_clearAt = 0;
        HostClear();
    }
    if (s.over) return false;
    if (host) {
        const bool capped = now - g_startAt >= kArmCap;
        if (s.armDone || capped) Advance(session, true, s.idx + 1, now, now, capped && !s.armDone);
    } else {
        static uint32_t s_seen = 0;
        if (const uint32_t c = DM::Count(DM::Tag::kEntitySeq); c != s_seen) {
            s_seen = c;
            const uint32_t token = DM::Last(DM::Tag::kEntitySeq);
            const uint32_t next = token & ((1u << kIdxBits) - 1u);
            const uint64_t len = static_cast<uint64_t>(token >> kIdxBits) * 100u;
            if (next > s.idx + 1) Advance(session, false, next - 1, now, g_startAt + len, false);
        }
    }
    return !s.over;
}

}  // namespace

bool ArmIs(const char* name) {
    const Seq& s = S();
    return !s.over && s.idx < s.arms.size() && s.arms[s.idx] == name;
}

void ArmDone() {
    if (Sequence()) S().armDone = true;
    else UE_LOGI("[ENTITY] done");
}

}  // namespace detail

using namespace detail;

void Tick(coop::net::Session* session) {
    if (!Armed() || !session || !session->running() || !session->connected()) return;
    const bool host = session->role() == coop::net::Role::Host;
    const uint64_t now = ::GetTickCount64();
    if (!g_startAt) {
        g_startAt = now;
        UE_LOGI("[ENTITY] probe armed");
    }
    if (Sequence() && (!SeqStep(*session, host, now) || now < g_startAt)) return;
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
    if (SuperPhysMode()) {
        SuperPhysStep(*session, host, t);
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
    if (ActSoundMode()) {
        ActSoundStep(*session, host, t);
        return;
    }
    if (AtvLookMode()) {
        AtvLookStep(host, t);
        return;
    }
    if (CamTurnMode()) {
        CamTurnStep(*session, host, t);
        return;
    }
    if (ParkedMode()) {
        ParkedStep(*session, host, t);
        return;
    }
    if (BreakerMode()) {
        BreakerStep(*session, host, t);
        return;
    }
    if (NailHammerMode()) {
        NailHammerStep(*session, host, t);
        return;
    }
    if (CamNameMode()) {
        CamNameStep(*session, host, t);
        return;
    }
    if (CreepMode()) {
        CreepStep(*session, host, t);
        return;
    }
    if (NailGroundMode()) {
        NailGroundStep(*session, host, t);
        return;
    }
    if (CrateShakeMode()) {
        CrateShakeStep(*session, host, t);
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
    if (AtvWashMode()) {
        AtvWashStep(*session, host, t);
        return;
    }
    if (SurfWashMode()) {
        SurfWashStep(*session, host, t);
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
    if (KrampusTreeMode()) {
        KrampusTreeStep(*session, host, t);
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
            ArmDone();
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
            ArmDone();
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
        ArmDone();
    }
}

}  // namespace coop::dev::entity_probe
