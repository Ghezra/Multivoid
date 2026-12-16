// coop/dev/holder_drill.cpp -- see coop/dev/holder_drill.h.

#include "coop/dev/holder_drill.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/dev/drill_chat.h"
#include "coop/dev/drill_hand.h"
#include "coop/dev/prop_birth_key_probe.h"
#include "coop/element/element.h"
#include "coop/element/registry.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"
#include "coop/session/host_world_settle.h"
#include "coop/session/net_pump.h"
#include "coop/session/rig_verdict.h"
#include "coop/session/world_load_episode.h"

#include "ue_wrap/actors/item_spawn.h"
#include "ue_wrap/actors/prop_gather.h"
#include "ue_wrap/actors/prop_use.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_mainplayer.h"
#include "ue_wrap/engine/engine_pawn.h"

#include <windows.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cwctype>
#include <string>
#include <unordered_set>
#include <vector>

namespace coop::dev::holder_drill {
namespace {

namespace R  = ue_wrap::reflection;
namespace E  = ue_wrap::engine;
namespace DC = coop::dev::drill_chat;
namespace RV = coop::rig_verdict;
namespace PB = coop::dev::prop_birth_key_probe;
using ue_wrap::FVector;

constexpr const char* kVerdict   = "holder";
constexpr const char* kHead      = "[HOLDER] ";
constexpr const char* kGhost     = "not-a-place-nor-whitelisted-birth";
constexpr uint64_t    kBoundMs   = 60000;  // any arm's step to its event; past it the arm says INVALID
constexpr uint32_t    kSeenTicks = 60;     // the copy or the hand to the use: it has begun play here
constexpr uint32_t    kUseTicks  = 240;    // the use to the read: what it does has run and crossed
constexpr float       kNearCm    = 1500.f; // the shared props counted, around the client's puppet
constexpr float       kMovedCm   = 5.f;    // the host's player this far from where it stood has been moved
constexpr float       kTurnedDeg = 1.f;    // or its view this far turned

enum class Press : uint8_t { Rmb, Lmb, Hold, Act };
struct Arm {
    const wchar_t* cls;
    Press          press;
    uint8_t        action;  // Act: the action number
    bool           world;   // the host lays it and the client uses its copy; else it goes into the client's hand
};
// The own-player items: tools whose use acts on their holder, and world props whose use acts on the user.
// The joint (boof) and the good Erie charm are on no spawn row, so they are left out.
const Arm kArms[] = {
    {L"prop_arirPhone_C", Press::Act, 4, true},       {L"prop_donut_C", Press::Act, 4, true},
    {L"prop_heater_C", Press::Act, 0, true},          {L"prop_saltLamp_C", Press::Act, 4, true},
    {L"prop_controllerVibroTest_C", Press::Act, 4, true}, {L"prop_gdetec_C", Press::Act, 4, true},
    {L"prop_binocular_C", Press::Rmb, 0, false},      {L"prop_dumbell_C", Press::Rmb, 0, false},
    {L"prop_slab_C", Press::Rmb, 0, false},           {L"prop_thermometer_C", Press::Lmb, 0, false},
    {L"prop_umbrella_C", Press::Rmb, 0, false},       {L"prop_map_C", Press::Rmb, 0, false},
    {L"prop_ruler_C", Press::Rmb, 0, false},          {L"prop_handradar_C", Press::Rmb, 0, false},
    {L"prop_cigar_C", Press::Rmb, 0, false},
    {L"prop_cancermeds_C", Press::Rmb, 0, false},     {L"prop_medkit_C", Press::Rmb, 0, false},
    {L"prop_snowball_C", Press::Lmb, 0, false},       {L"prop_waterCan_C", Press::Lmb, 0, false},
    {L"prop_vidcam_C", Press::Rmb, 0, false},         {L"prop_scissors_C", Press::Hold, 0, false},
    {L"prop_inator_C", Press::Lmb, 0, false},
};
constexpr int kN = static_cast<int>(sizeof(kArms) / sizeof(kArms[0]));

std::string Short(int i) {
    const std::wstring w = kArms[i].cls;
    return std::string(w.begin() + 5, w.end() - 2);  // past "prop_", before "_C"
}

// ---- shared ----------------------------------------------------------------------------------------
enum class Step : uint8_t { Start, Lay, Bind, Ready, Use, Read, Done };
Step     g_step = Step::Start;
uint64_t g_stepMs = 0;
uint32_t g_ticks = 0;
int      g_arm = 0;
void*    g_prop = nullptr;

void Next(Step s) {
    g_step = s;
    g_stepMs = ::GetTickCount64();
    g_ticks = 0;
}
bool Expired() { return ::GetTickCount64() - g_stepMs > kBoundMs; }
bool At(void* o, FVector& out) { return o && R::IsLive(o) && E::TryGetActorLocation(o, out); }
std::string Tag(const char* who, int i) { return std::string(kHead) + who + " arm " + std::to_string(i) + " "; }

bool CallPlayer(void* a, const wchar_t* fn) {
    void* const me = coop::players::Registry::Get().Local();
    ue_wrap::ParamFrame f(a && me ? R::FindDispatchFunctionCached(R::ClassOf(a), fn) : nullptr);
    return f.valid() && f.Set<void*>(L"player", me) && ue_wrap::Call(a, f);
}
// The arm's use by this machine's player: on the world copy, or on what the hand holds.
bool Use(const Arm& a, void* copy) {
    void* const me = coop::players::Registry::Get().Local();
    if (a.world) {
        FVector at{};
        At(copy, at);
        return me && copy && ue_wrap::prop_use::CallActionOptionIndex(copy, me, nullptr, at, a.action, nullptr);
    }
    if (a.press == Press::Hold) return true;
    E::MainPlayerGrabState g{};
    if (!me || !E::ReadMainPlayerGrabState(me, g) || !g.holdingActor) return false;
    return CallPlayer(g.holdingActor, a.press == Press::Rmb ? L"playerHandUse_RMB" : L"playerHandUse_LMB");
}

// ---- the host --------------------------------------------------------------------------------------
struct Seen {
    FVector  at{};
    float    yaw = 0.f, pitch = 0.f;
    std::unordered_set<uint32_t> shared;  // the shared props near the client's puppet, the arm's own copy left out
};
Seen     g_seen{};
FVector  g_center{};
int      g_pass = 0;
std::string g_fails, g_invalids;

bool ReadSeen(Seen& out) {
    void* const me = coop::players::Registry::Get().Local();
    if (!At(me, out.at)) return false;
    const ue_wrap::FRotator r = E::GetControlRotation(E::GetController(me));
    out.yaw = r.Yaw;
    out.pitch = r.Pitch;
    struct Ctx {
        FVector c;
        void* skip;
        std::unordered_set<uint32_t>* ids;
    } ctx{g_center, g_prop, &out.shared};
    static void* s_base = nullptr;
    if (!s_base) s_base = ue_wrap::object_index::ClassByName(L"prop_C");
    if (!s_base) return false;
    ue_wrap::object_index::ForEachInstanceOfKind(s_base, [](void* p, void* o, int32_t) {
        Ctx& c = *static_cast<Ctx*>(p);
        FVector q{};
        if (o == c.skip || !At(o, q)) return;
        const auto eid = coop::element::Registry::Get().EidForActor(o);
        if (eid == coop::element::kInvalidId) return;
        const float dx = q.X - c.c.X, dy = q.Y - c.c.Y, dz = q.Z - c.c.Z;
        if (dx * dx + dy * dy + dz * dz <= kNearCm * kNearCm) c.ids->insert(static_cast<uint32_t>(eid));
    }, &ctx);
    return true;
}
float Turn(float a, float b) {
    float d = std::fabs(a - b);
    while (d > 360.f) d -= 360.f;
    return d > 180.f ? 360.f - d : d;
}

void ArmEnds(int i, RV::Outcome o, const std::string& why) {
    UE_LOGI("%sarm %d (%s) %s: %s", kHead, i, Short(i).c_str(),
            o == RV::Outcome::Pass ? "PASS" : o == RV::Outcome::Fail ? "FAIL" : "INVALID", why.c_str());
    if (o == RV::Outcome::Pass) ++g_pass;
    std::string& list = o == RV::Outcome::Fail ? g_fails : g_invalids;
    if (o != RV::Outcome::Pass) list += (list.empty() ? "" : "; ") + Short(i) + ": " + why;
    if (g_prop && R::IsLive(g_prop)) E::DestroyActor(g_prop);
    g_prop = nullptr;
    ++g_arm;
    Next(Step::Lay);
}

void HostTick(coop::net::Session* s) {
    if (g_arm >= kN && g_step != Step::Done) {
        const std::string why = std::to_string(g_pass) + " of " + std::to_string(kN) + " arm(s) stayed on their user" +
                                (g_fails.empty() ? "" : "; FAIL " + g_fails) + (g_invalids.empty() ? "" : "; INVALID " + g_invalids);
        const RV::Outcome o = !g_fails.empty() ? RV::Outcome::Fail : !g_invalids.empty() ? RV::Outcome::Invalid : RV::Outcome::Pass;
        UE_LOGI("%shost %s", kHead, why.c_str());
        RV::Say(kVerdict, o, "%s", why.c_str());
        Next(Step::Done);
        return;
    }
    const Arm& a = kArms[g_arm < kN ? g_arm : 0];
    switch (g_step) {
    case Step::Start: {
        if (!coop::host_world_settle::Settled() || !s->IsSlotWorldReady(1)) return;
        if (!DC::SeenHas(std::string(kHead) + "c1 ready")) return;
        if (g_stepMs == 0) g_stepMs = ::GetTickCount64();
        coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(1);
        if (!rp || !rp->valid() || !rp->HasPose() || !At(rp->GetActor(), g_center)) {
            if (Expired()) { g_arm = kN; g_invalids = "the host's puppet of slot 1 never took a pose"; }
            return;
        }
        Next(Step::Lay);
        return;
    }
    case Step::Lay: {
        coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(1);
        if (rp && rp->valid()) At(rp->GetActor(), g_center);
        if (!a.world) {
            DC::Say(Tag("host", g_arm) + "hand");
            Next(Step::Ready);
            return;
        }
        const FVector f = rp && rp->valid() ? E::GetActorForwardVector(rp->GetActor()) : FVector{1.f, 0.f, 0.f};
        g_prop = ue_wrap::item_spawn::Spawn(a.cls, FVector{g_center.X + f.X * 120.f, g_center.Y + f.Y * 120.f, g_center.Z + 20.f});
        if (!g_prop) { ArmEnds(g_arm, RV::Outcome::Invalid, "it did not spawn"); return; }
        Next(Step::Bind);
        return;
    }
    case Step::Bind: {
        const auto eid = R::IsLive(g_prop) ? coop::element::Registry::Get().EidForActor(g_prop) : coop::element::kInvalidId;
        if (eid == coop::element::kInvalidId) {
            if (Expired()) ArmEnds(g_arm, RV::Outcome::Invalid, "its copy never took an element id");
            return;
        }
        DC::Say(Tag("host", g_arm) + "eid=" + std::to_string(static_cast<uint32_t>(eid)));
        Next(Step::Ready);
        return;
    }
    case Step::Ready: {
        std::string rest;
        if (DC::SeenRestOf(Tag("c1", g_arm) + "done ", &rest)) { ArmEnds(g_arm, RV::Outcome::Invalid, "client: " + rest); return; }
        if (!DC::SeenHas(Tag("c1", g_arm) + "set")) {
            if (Expired()) ArmEnds(g_arm, RV::Outcome::Invalid, "the client never readied its use");
            return;
        }
        g_seen = Seen{};
        if (!ReadSeen(g_seen)) { ArmEnds(g_arm, RV::Outcome::Invalid, "the host could not read its player"); return; }
        // Dev red: the first world arm's copy used by the host's own player too, as the client uses its own.
        static const bool red = coop::config::ResolveFlag(::coop::config_registry::rows::holder_drill_red);
        if (red && a.world && g_arm == 0) UE_LOGI("%shost: [red] its own use of the copy ran=%d", kHead, Use(a, g_prop) ? 1 : 0);
        DC::Say(Tag("host", g_arm) + "go");
        Next(Step::Read);
        return;
    }
    case Step::Read: {
        std::string rest;
        if (DC::SeenRestOf(Tag("c1", g_arm) + "done ", &rest)) { ArmEnds(g_arm, RV::Outcome::Invalid, "client: " + rest); return; }
        if (!DC::SeenRestOf(Tag("c1", g_arm) + "used ", &rest)) {
            if (Expired()) ArmEnds(g_arm, RV::Outcome::Invalid, "the client never said its use ended");
            return;
        }
        Seen now{};
        if (!ReadSeen(now)) { ArmEnds(g_arm, RV::Outcome::Invalid, "the host could not read its player"); return; }
        int ghosts = -1, inWorld = 0;
        std::sscanf(rest.c_str(), "ghosts=%d world=%d", &ghosts, &inWorld);
        const float moved = std::sqrt((now.at.X - g_seen.at.X) * (now.at.X - g_seen.at.X) +
                                      (now.at.Y - g_seen.at.Y) * (now.at.Y - g_seen.at.Y) +
                                      (now.at.Z - g_seen.at.Z) * (now.at.Z - g_seen.at.Z));
        const float turned = std::fmax(Turn(now.yaw, g_seen.yaw), Turn(now.pitch, g_seen.pitch));
        // A shared prop born by the client during the use; one that ended is the world's own churn, not the use's.
        int born = 0;
        for (const uint32_t e : now.shared) born += g_seen.shared.count(e) ? 0 : 1;
        char why[240];
        std::snprintf(why, sizeof(why), "host moved %.0f cm, turned %.1f deg; shared props born by it %d; client ghosts %d, in its world %d",
                      moved, turned, born, ghosts, inWorld);
        const bool ok = moved < kMovedCm && turned < kTurnedDeg && born == 0 && ghosts == 0 && inWorld == 1 && s->IsSlotWorldReady(1);
        ArmEnds(g_arm, ok ? RV::Outcome::Pass : RV::Outcome::Fail, why);
        return;
    }
    default:
        return;
    }
}

// ---- the client ------------------------------------------------------------------------------------
int g_ghosts0 = 0;

bool TakeHand(const Arm& a) {
    void* const me = coop::players::Registry::Get().Local();
    std::wstring needle = a.cls + 5;
    needle.resize(needle.size() - 2);
    for (wchar_t& c : needle) c = static_cast<wchar_t>(std::towlower(c));
    std::vector<std::wstring> names;
    if (!me || !ue_wrap::prop_gather::ListNames(names)) return false;
    for (const std::wstring& n : names) {
        std::wstring low = n;
        for (wchar_t& c : low) c = static_cast<wchar_t>(std::towlower(c));
        if (low.find(needle) == std::wstring::npos && needle.find(low) == std::wstring::npos) continue;
        coop::dev::drill_hand::TakeIntoHandNow(n.c_str(), a.cls);
        E::MainPlayerGrabState g{};
        if (E::ReadMainPlayerGrabState(me, g) && g.holdingActor && R::IsLive(g.holdingActor) &&
            R::NameEquals(R::NameOf(R::ClassOf(g.holdingActor)), a.cls)) {
            UE_LOGI("%sclient: the hand holds %ls (row %ls)", kHead, a.cls, n.c_str());
            return true;
        }
    }
    std::wstring like;
    for (const std::wstring& n : names) {
        std::wstring low = n;
        for (wchar_t& c : low) c = static_cast<wchar_t>(std::towlower(c));
        if (low.find(needle.substr(0, 4)) != std::wstring::npos) like += n + L" ";
    }
    UE_LOGI("%sclient: no row put %ls in the hand; rows like it: %ls", kHead, a.cls, like.c_str());
    return false;
}

void ClientSays(const std::string& what) {
    UE_LOGI("%sclient: %s", kHead, what.c_str());
    DC::Say(std::string(kHead) + "c1 " + what);
}
void ClientArmEnds(const std::string& why) {
    ClientSays("arm " + std::to_string(g_arm) + " done " + why);
    coop::dev::drill_hand::TakeIntoHandNow(L"None", nullptr);
    ++g_arm;
    g_prop = nullptr;
    Next(Step::Lay);
}

void ClientTick() {
    if (g_arm >= kN) { Next(Step::Done); return; }
    const Arm& a = kArms[g_arm];
    switch (g_step) {
    case Step::Start:
        if (!coop::net_pump::HasAnnouncedWorldReady() || !coop::players::Registry::Get().Local() ||
            coop::world_load_episode::InReconcileWindow())
            return;
        if (!PB::IsEnabled()) { ClientSays("done invalid prop_birth_key_probe is off on the client"); g_arm = kN; return; }
        ClientSays("ready");
        Next(Step::Lay);
        return;
    case Step::Lay: {
        std::string rest;
        if (!DC::SeenRestOf(Tag("host", g_arm), &rest)) {
            if (Expired()) ClientArmEnds("the host never laid the arm");
            return;
        }
        if (a.world) {
            if (rest.rfind("eid=", 0) != 0) return;
            g_prop = coop::element::LiveActorOfType(static_cast<coop::element::ElementId>(std::strtoul(rest.c_str() + 4, nullptr, 10)),
                                                    coop::element::ElementType::Prop);
            if (!g_prop) {
                if (Expired()) ClientArmEnds("no copy of the host's item came");
                return;
            }
        }
        if (++g_ticks < kSeenTicks) return;
        if (!a.world && !TakeHand(a)) { ClientArmEnds("the hand never held the item"); return; }
        ClientSays("arm " + std::to_string(g_arm) + " set");
        Next(Step::Ready);
        return;
    }
    case Step::Ready:
        if (!DC::SeenHas(Tag("host", g_arm) + "go")) {
            if (Expired()) ClientArmEnds("the host never said go");
            return;
        }
        g_ghosts0 = PB::ExitCount(kGhost);
        if (!Use(a, g_prop)) { ClientArmEnds("the use did not run"); return; }
        Next(Step::Use);
        return;
    case Step::Use: {
        if (++g_ticks < kUseTicks) return;
        char line[96];
        std::snprintf(line, sizeof(line), "used ghosts=%d world=%d", PB::ExitCount(kGhost) - g_ghosts0,
                      coop::net_pump::HasAnnouncedWorldReady() && coop::players::Registry::Get().Local() ? 1 : 0);
        ClientSays("arm " + std::to_string(g_arm) + " " + line);
        coop::dev::drill_hand::TakeIntoHandNow(L"None", nullptr);
        ++g_arm;
        g_prop = nullptr;
        Next(Step::Lay);
        return;
    }
    default:
        return;
    }
}

}  // namespace

void Tick(coop::net::Session* s) {
    static const bool on = coop::config::ResolveFlag(::coop::config_registry::rows::holder_drill);
    if (!on || !s || !s->running() || !s->connected() || g_step == Step::Done) return;
    if (s->role() == coop::net::Role::Host) HostTick(s);
    else if (coop::players::Registry::Get().LocalPeerId() == 1) ClientTick();
}

void OnDisconnect() {
    if (g_step == Step::Done) return;
    g_step = Step::Start;
    g_stepMs = 0;
    g_ticks = 0;
    g_arm = 0;
    g_prop = nullptr;
    g_pass = 0;
    g_fails.clear();
    g_invalids.clear();
}

}  // namespace coop::dev::holder_drill
