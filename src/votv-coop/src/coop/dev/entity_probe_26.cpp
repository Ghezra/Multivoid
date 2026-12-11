// src/coop/dev/entity_probe_26.cpp -- part 26 of entity_probe (see coop/dev/entity_probe.h); its arms are told where each is
// defined. TEST-ONLY.

#include "entity_probe_detail.h"   // co-located private header

#include "coop/dev/drill_chat.h"
#include "coop/player/puppet_drive.h"
#include "coop/props/prop_drive_host.h"
#include "coop/props/prop_rest_park.h"
#include "coop/props/remote_prop.h"
#include "ue_wrap/core/asset_load.h"

#include <cmath>
#include <cstdlib>
#include <string>
#include <memory>
#include <unordered_set>
#include <vector>

namespace coop::dev::entity_probe::detail {

// VOTVCOOP_ENTITY_PROBE=contend: two clients (slots 1 and 2) go for one prop at once. The host leads by chat lines both clients
// read, so each step starts on both within a poll of each other, and names each prop by its element id (`contend chipper <eid>`,
// `contend box <eid>`). The whole runs in about 70 s from t = 45 s, clear of the rig save's own explosion (about 3 min 11 s
// into the host's run). A, the walk-in: a woodchipper dropped 3 m before the clients'
// midpoint; on `contend walk` each client walks straight through where it stands and 3 m on, so both bodies push it together.
// B, the grab: a box dropped there instead; on `contend aim` slot 1 walks to 1.1 m of it on the clients' side and slot 2 to the
// far side, round it, and each aims, and
// on `contend fire` both grab it. C, the bump: on `contend bump` the client without the box walks through it while the other
// holds it, and on `contend drop` the holder lets go. On each `contend log <step>` every peer logs the prop's pose
// (its step, eid and pose); each client logs its grab's outcome. Offline: the copies at each step, how many hands
// took the box (one), and no copy apart at rest. Red: client_park_rest off.
bool ContendMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "contend";
    return v;
}

namespace {

constexpr const wchar_t* kChipperPath = L"/Game/objects/woodchipper.woodchipper_C";
constexpr const wchar_t* kBoxPath = L"/Game/objects/prop_box.prop_box_C";

void LogPose(const char* who, const char* step, void* o) {
    ue_wrap::FVector at{};
    ue_wrap::FRotator rot{};
    if (!o || !R::IsLive(o) || !E::TryGetActorLocation(o, at) || !E::TryGetActorRotation(o, rot)) {
        UE_LOGI("[CONTEND] %s %s: no prop", who, step);
        return;
    }
    void* const mesh = ue_wrap::prop::GetStaticMesh(o);
    UE_LOGI("[CONTEND] %s %s eid=%u at %.2f %.2f %.2f rot %.2f %.2f %.2f sim=%d", who, step,
            coop::element::Registry::Get().EidForActor(o), at.X, at.Y, at.Z, rot.Pitch, rot.Yaw, rot.Roll,
            mesh && E::IsComponentSimulatingPhysics(mesh) ? 1 : 0);
}

// A straight walk from `from` through `through` and `pastCm` on.
std::shared_ptr<coop::director::BackgroundWalk> WalkThrough(const ue_wrap::FVector& from, const ue_wrap::FVector& through,
                                                            float pastCm) {
    const float dx = through.X - from.X, dy = through.Y - from.Y, d = std::sqrt(dx * dx + dy * dy);
    if (d < 1.f) return nullptr;
    const float k = (d + pastCm) / d;
    return coop::director::StartBackgroundWalk(ue_wrap::FVector{from.X + dx * k, from.Y + dy * k, from.Z}, 40.f, 30,
                                               /*carry=*/false, nullptr, /*straight=*/true);
}

}  // namespace

void ContendStep(coop::net::Session& session, bool host, uint64_t t) {
    namespace chat = coop::dev::drill_chat;
    auto& reg = coop::players::Registry::Get();
    void* const me = reg.Local();
    if (!me) return;
    if (host) {
        static int s_step = 0;
        static uint64_t s_at = 0;
        static ue_wrap::FVector s_c{};
        static void* s_prop = nullptr;
        const uint64_t since = s_at ? t - s_at : 0;
        if (s_step == 0) {   // both clients here: the woodchipper before their midpoint
            if (t < 45000u || !session.IsSlotWorldReady(1) || !session.IsSlotWorldReady(2)) return;
            void* const p1 = coop::puppet_drive::Puppet(1).GetActor();
            void* const p2 = coop::puppet_drive::Puppet(2).GetActor();
            void* const cls = ue_wrap::asset_load::LoadObjectByPath(kChipperPath);
            ue_wrap::FVector a{}, b{};
            if (!p1 || !p2 || !cls || !E::TryGetActorLocation(p1, a) || !E::TryGetActorLocation(p2, b)) return;
            const ue_wrap::FVector f = E::GetActorForwardVector(p1);
            s_c = ue_wrap::FVector{(a.X + b.X) / 2 + f.X * 300.f, (a.Y + b.Y) / 2 + f.Y * 300.f, a.Z};
            s_prop = E::SpawnActor(cls, ue_wrap::FVector{s_c.X, s_c.Y, s_c.Z + 80.f});
            s_at = t;
            s_step = 1;
            UE_LOGI("[CONTEND] host: a woodchipper dropped before both clients (switch %d)",
                    coop::prop_rest_park::FlagSet() ? 1 : 0);
        } else if (s_step == 1 && since >= 6000u) {
            s_step = 2;
            chat::Say("contend chipper " + std::to_string(coop::element::Registry::Get().EidForActor(s_prop)));
            LogPose("host", "A-pre", s_prop);
            chat::Say("contend log A-pre");
            chat::Say("contend walk");
        } else if (s_step == 2 && since >= 20000u) {
            s_step = 3;
            LogPose("host", "A-post", s_prop);
            chat::Say("contend log A-post");
        } else if (s_step == 3 && since >= 22000u) {   // the box instead
            s_step = 4;
            if (s_prop && R::IsLive(s_prop)) E::DestroyActor(s_prop);
            void* const cls = ue_wrap::asset_load::LoadObjectByPath(kBoxPath);
            s_prop = cls ? E::SpawnActor(cls, ue_wrap::FVector{s_c.X, s_c.Y, s_c.Z + 20.f}) : nullptr;
            UE_LOGI("[CONTEND] host: a box dropped there for the grab");
        } else if (s_step == 4 && since >= 27000u) {
            s_step = 5;
            chat::Say("contend box " + std::to_string(coop::element::Registry::Get().EidForActor(s_prop)));
            LogPose("host", "B-pre", s_prop);
            chat::Say("contend log B-pre");
            chat::Say("contend aim");
        } else if (s_step == 5 && since >= 42000u) {
            s_step = 6;
            chat::Say("contend fire");
        } else if (s_step == 6 && since >= 46000u) {
            s_step = 7;
            LogPose("host", "B-held", s_prop);
            UE_LOGI("[CONTEND] host: the box in a hand here %d", s_prop && coop::prop_drive_host::InAHand(s_prop) ? 1 : 0);
            chat::Say("contend log B-held");
            chat::Say("contend bump");
        } else if (s_step == 7 && since >= 56000u) {
            s_step = 8;
            chat::Say("contend drop");
        } else if (s_step == 8 && since >= 64000u) {
            s_step = 9;
            LogPose("host", "C-post", s_prop);
            chat::Say("contend log C-post");
        } else if (s_step == 9 && since >= 67000u) {
            s_step = 10;
            UE_LOGI("[ENTITY] done");
        }
        return;
    }
    const int slot = reg.LocalPeerId();
    if (slot != 1 && slot != 2) return;
    char who[4] = {'c', static_cast<char>('0' + slot), 0, 0};
    static std::unordered_set<std::string> s_done;
    static std::shared_ptr<coop::director::BackgroundWalk> s_walk;
    static std::unique_ptr<coop::director::AimedGrab> s_grab;
    static bool s_fired = false, s_grabSaid = false, s_holding = false;
    // The host's line names the prop's element id; read once it is seen, resolved each tick (the copy may bind later).
    static std::unordered_set<std::string> s_namedSaid;
    auto named = [&](const char* prefix) -> void* {
        std::string rest;
        const bool seen = chat::SeenRestOf(prefix, &rest);
        const unsigned long eid = seen ? std::strtoul(rest.c_str(), nullptr, 10) : 0;
        void* const actor = eid ? coop::remote_prop::ResolveLiveActorByEid(static_cast<uint32_t>(eid)) : nullptr;
        if (seen && s_namedSaid.insert(std::string(prefix) + (actor ? "+" : "-")).second)
            UE_LOGI("[CONTEND] %s: '%s' reads '%s' -> eid %lu, %s", who, prefix, rest.c_str(), eid, actor ? "bound" : "NOT bound");
        return actor;
    };
    void* const chipper = named("contend chipper ");
    void* const box = named("contend box ");
    auto once = [&](const char* line) { return chat::SeenHas(line) && s_done.insert(line).second; };
    for (const char* step : {"A-pre", "A-post", "B-pre", "B-held", "C-post"}) {
        const std::string line = std::string("contend log ") + step;
        if (once(line.c_str())) LogPose(who, step, step[0] == 'A' ? chipper : box);
    }
    ue_wrap::FVector mine{};
    E::TryGetActorLocation(me, mine);
    if (once("contend walk") && chipper) {
        ue_wrap::FVector c{};
        if (E::TryGetActorLocation(chipper, c)) s_walk = WalkThrough(mine, c, 300.f);
        UE_LOGI("[CONTEND] %s: walks through the woodchipper (walk %s)", who, s_walk ? "started" : "REFUSED");
    }
    if (once("contend aim") && box) {
        if (s_walk) coop::director::CancelBackgroundWalk(*s_walk);
        ue_wrap::FVector c{};
        if (E::TryGetActorLocation(box, c)) {
            const float dx = mine.X - c.X, dy = mine.Y - c.Y, d = std::sqrt(dx * dx + dy * dy);
            const float k = d > 1.f ? (slot == 1 ? 110.f : -110.f) / d : 0.f;
            s_walk = coop::director::StartBackgroundWalk(ue_wrap::FVector{c.X + dx * k, c.Y + dy * k, mine.Z}, 25.f, 20);
        }
        UE_LOGI("[CONTEND] %s: walks to the box to aim (walk %s)", who, s_walk ? "started" : "REFUSED");
    }
    if (s_done.count("contend aim") && !s_grab && box && s_walk && s_walk->state.load() != 0) {
        s_grab = std::make_unique<coop::director::AimedGrab>(me, box);
        s_grab->HoldAtAim();
    }
    if (s_grab && !s_grabSaid) {
        if (!s_fired && once("contend fire")) {
            s_fired = true;
            s_grab->Fire();
            UE_LOGI("[CONTEND] %s: grabs (aimed %d)", who, s_grab->Aimed() ? 1 : 0);
        }
        const coop::director::GrabState gs = s_grab->Tick();
        if (s_fired && gs != coop::director::GrabState::Working) {
            s_grabSaid = true;
            s_holding = gs == coop::director::GrabState::Grabbed && coop::director::Grabbing(me) == box;
            UE_LOGI("[CONTEND] %s grab: %s%s", who, gs == coop::director::GrabState::Grabbed ? "took it" : "failed: ",
                    gs == coop::director::GrabState::Grabbed ? "" : s_grab->Why());
        }
    }
    if (s_grabSaid && once("contend bump")) {
        s_holding = coop::director::Grabbing(me) == box;
        UE_LOGI("[CONTEND] %s: in the hand at the bump %d", who, s_holding ? 1 : 0);
        if (!s_holding && box) {
            ue_wrap::FVector c{};
            if (E::TryGetActorLocation(box, c)) s_walk = WalkThrough(mine, c, 200.f);
            UE_LOGI("[CONTEND] %s: walks through the held box (walk %s)", who, s_walk ? "started" : "REFUSED");
        }
    }
    if (once("contend drop") && box && coop::director::Grabbing(me) == box) {
        coop::director::CallOnPlayer(me, L"dropGrabObject");
        UE_LOGI("[CONTEND] %s: lets the box go", who);
    }
}


// VOTVCOOP_ENTITY_PROBE=throwland: slot 1 throws a box, three rounds, and every peer marks where it flies and rests. HOST, from
// t >= 45 s with slot 1 world-ready (slot 2 watches once it is in), each 22 s: the last round's boxes gone, a box 1 m
// before slot 1's puppet, and 4 s later `throwland box <eid>`. Slot 1 asks that box into its hand (Hold Object, the host's
// to answer), 2 s later throws it (throwHoldingProp: the hand's item is spawned anew and launched) and says
// `throwland thrown <round>`. On that line every peer
// samples the newest box (the highest element id of its prop_box_C) every frame for 3 s (its fly lines, on the machine's
// shared microsecond clock) and 10 s after logs where it rests (its rest line). Offline: the flight against the host's, and the rests
// apart. The rounds end before the rig save's own explosion (about 3 min 11 s into the host's run).
bool ThrowLandMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "throwland";
    return v;
}

namespace {

uint64_t ThrowNowUs() {
    static const uint64_t f = [] { LARGE_INTEGER q; ::QueryPerformanceFrequency(&q); return static_cast<uint64_t>(q.QuadPart); }();
    LARGE_INTEGER c;
    ::QueryPerformanceCounter(&c);
    return static_cast<uint64_t>(c.QuadPart) / f * 1000000ull + static_cast<uint64_t>(c.QuadPart) % f * 1000000ull / f;
}

// This peer's newest box: the highest element id among its live prop_box_C.
void* NewestBox(uint32_t* eidOut) {
    void* best = nullptr;
    uint32_t bestEid = 0;
    for (void* o : R::FindObjectsByClass(L"prop_box_C")) {
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__")) continue;
        const uint32_t e = coop::element::Registry::Get().EidForActor(o);
        if (e == 0xFFFFFFFFu || e <= bestEid) continue;
        best = o;
        bestEid = e;
    }
    if (eidOut) *eidOut = bestEid;
    return best;
}

void LogThrown(const char* who, const char* what, int round) {
    uint32_t eid = 0;
    void* const o = NewestBox(&eid);
    ue_wrap::FVector at{};
    if (!o || !E::TryGetActorLocation(o, at)) return;
    void* const mesh = ue_wrap::prop::GetStaticMesh(o);
    UE_LOGI("[THROWL] %s %s r%d us=%llu eid=%u at %.2f %.2f %.2f sim=%d", who, what, round,
            static_cast<unsigned long long>(ThrowNowUs()), eid, at.X, at.Y, at.Z,
            mesh && E::IsComponentSimulatingPhysics(mesh) ? 1 : 0);
}

}  // namespace

void ThrowLandStep(coop::net::Session& session, bool host, uint64_t t) {
    namespace chat = coop::dev::drill_chat;
    constexpr int kRounds = 3;
    auto& reg = coop::players::Registry::Get();
    void* const me = reg.Local();
    if (!me) return;
    const int slot = host ? 0 : reg.LocalPeerId();
    if (!host && slot != 1 && slot != 2) return;
    const char* const who = host ? "host" : (slot == 1 ? "c1" : "c2");
    // Every peer: on `throwland thrown <r>`, 3 s of flight every frame, then the rest 10 s after.
    static int s_watching = 0;
    static uint64_t s_watchFrom = 0;
    static bool s_restSaid = false;
    for (int r = 1; r <= kRounds; ++r) {
        static bool s_seen[kRounds + 1] = {};
        if (s_seen[r]) continue;
        const std::string line = "throwland thrown " + std::to_string(r);
        if (!chat::SeenHas(line)) continue;
        s_seen[r] = true;
        s_watching = r;
        s_watchFrom = ::GetTickCount64();
        s_restSaid = false;
    }
    if (s_watching) {
        const uint64_t since = ::GetTickCount64() - s_watchFrom;
        if (since < 3000) LogThrown(who, "fly", s_watching);
        else if (!s_restSaid && since >= 10000) {
            s_restSaid = true;
            LogThrown(who, "rest", s_watching);
        }
    }
    if (host) {
        static int s_round = 0;
        static uint64_t s_at = 0;
        static void* s_box = nullptr;
        static bool s_named = false;
        static bool s_ready = false;
        if (!s_ready) {
            if (t < 45000u || !session.IsSlotWorldReady(1)) return;   // slot 2 watches when it is in; a join at 200 ms can take minutes
            s_ready = true;
            s_at = t;
        }
        if (s_round < kRounds && t >= s_at + static_cast<uint64_t>(s_round) * 22000u && !s_box) {
            void* const p1 = coop::puppet_drive::Puppet(1).GetActor();
            void* const cls = ue_wrap::asset_load::LoadObjectByPath(L"/Game/objects/prop_box.prop_box_C");
            ue_wrap::FVector a{};
            if (!p1 || !cls || !E::TryGetActorLocation(p1, a)) return;
            const ue_wrap::FVector f = E::GetActorForwardVector(p1);
            s_box = E::SpawnActor(cls, ue_wrap::FVector{a.X + f.X * 100.f, a.Y + f.Y * 100.f, a.Z});
            s_named = false;
            ++s_round;
            UE_LOGI("[THROWL] host: round %d's box before slot 1 (switch %d)", s_round, coop::prop_rest_park::FlagSet() ? 1 : 0);
        }
        if (s_box && !s_named && t >= s_at + static_cast<uint64_t>(s_round - 1) * 22000u + 4000u) {
            s_named = true;
            chat::Say("throwland box " + std::to_string(coop::element::Registry::Get().EidForActor(s_box)));
        }
        if (s_box && t >= s_at + static_cast<uint64_t>(s_round) * 22000u) s_box = nullptr;   // the next round's
        if (s_round == kRounds && t >= s_at + kRounds * 22000u + 4000u) {
            static bool s_done = false;
            if (!s_done) {
                s_done = true;
                UE_LOGI("[ENTITY] done");
            }
        }
        return;
    }
    if (slot != 1) return;
    // Slot 1: each new `throwland box <eid>` is taken into the hand and thrown 2 s later.
    static std::string s_lastBox;
    static uint64_t s_heldAt = 0;
    static int s_thrown = 0;
    std::string rest;
    if (chat::SeenRestOf("throwland box ", &rest) && rest != s_lastBox) {
        s_lastBox = rest;
        void* const box = coop::remote_prop::ResolveLiveActorByEid(static_cast<uint32_t>(std::strtoul(rest.c_str(), nullptr, 10)));
        // A client's Hold Object on a shared prop is asked of the host and answered later: its own return reads false. The
        // throw comes 2 s on, once the host's answer has put the box in the hand.
        const bool ran = box && coop::dev::drive_drill_verbs::Hold(me, box);
        s_heldAt = box ? ::GetTickCount64() : 0;
        UE_LOGI("[THROWL] c1: box %s %s (collected here %d)", rest.c_str(), box ? "asked into the hand" : "NOT found", ran ? 1 : 0);
    }
    if (s_heldAt && ::GetTickCount64() >= s_heldAt + 2000) {
        s_heldAt = 0;
        const bool thrown = coop::dev::drive_drill_verbs::Throw(me);
        ++s_thrown;
        UE_LOGI("[THROWL] c1: throw %d (ran=%d)", s_thrown, thrown ? 1 : 0);
        chat::Say("throwland thrown " + std::to_string(s_thrown));
    }
}

}  // namespace coop::dev::entity_probe::detail
