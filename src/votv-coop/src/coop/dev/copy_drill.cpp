// coop/dev/copy_drill.cpp -- see coop/dev/copy_drill.h.

#include "coop/dev/copy_drill.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/dev/drill_chat.h"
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
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_attach.h"

#include <windows.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace coop::dev::copy_drill {
namespace {

namespace R  = ue_wrap::reflection;
namespace E  = ue_wrap::engine;
namespace DC = coop::dev::drill_chat;
namespace RV = coop::rig_verdict;
using ue_wrap::FVector;

constexpr const char* kHead = "[COPY-DRILL] ";
constexpr int         kMax  = 20;
constexpr int         kPerLine = 4;  // the client's props per chat line

// The groups: prop classes no other drill lays.
constexpr const wchar_t* kA[] = {
    L"prop_batts_C", L"prop_crystal_C", L"prop_food_pinecone_C", L"prop_stick_C", L"prop_coal_C", L"prop_reel_C",
    L"prop_reelbox_C", L"prop_box_C", L"prop_arg2_b_C", L"prop_arg2_g_C", L"prop_arg2_r_C", L"prop_notebook_paper_C",
    L"prop_keycard_C", L"prop_passchanger_C", L"prop_computerBackPanel_BL_C",
    L"prop_computerBackPanel_TR_C", L"prop_kerfurOmega_col_gamer_C",
};
constexpr const wchar_t* kB[] = {
    L"prop_circularSaw_C", L"prop_duende_C", L"prop_flamingo_C", L"prop_screwdriver_C", L"prop_shArKnife_C",
    L"prop_timeclock_C", L"prop_canopener_C", L"prop_fertilizer_C", L"prop_poog_C", L"prop_growinator_C",
    L"prop_nail_C", L"prop_nailgun_C", L"prop_paddle_C", L"prop_gravgun_C", L"prop_erieGun_C", L"prop_fishGun_C",
    L"prop_torch_C", L"prop_corded_C",
};
constexpr const wchar_t* kC[] = {
    L"prop_arcade_C", L"prop_mannequin_C", L"prop_backpack_C", L"prop_safeDoor_C", L"prop_igp_C", L"prop_popcorn_C",
    L"prop_soos_C", L"prop_cf_egg_C", L"prop_ironOre_C", L"prop_dirtyjar_C", L"prop_gascan_big_C", L"prop_vacuum2_C",
    L"prop_yeeterDeleter_C", L"prop_wireComponent_turbine_C", L"prop_shower_C", L"prop_garbBagFold_C",
    L"prop_garbBagRoll_C", L"prop_wallAttachable_C", L"prop_wallAttachable_pryable_C", L"prop_cubicle_C",
};
struct Group {
    const char*            name;
    const wchar_t* const*  cls;
    int                    n;
};
const Group kGroups[] = {
    {"a", kA, static_cast<int>(sizeof(kA) / sizeof(kA[0]))},
    {"b", kB, static_cast<int>(sizeof(kB) / sizeof(kB[0]))},
    {"c", kC, static_cast<int>(sizeof(kC) / sizeof(kC[0]))},
};

constexpr uint64_t kBoundMs   = 120000;  // any step to its event; past it the run says INVALID
constexpr uint32_t kLandTicks = 300;    // laid to the move: landed and at rest
// The move to the client's read: a woken prop's drive crosses in a second or two; one at rest with its physics off
// is not driven, and the client's rest-sync correction (coop/props/prop_rest_sync) puts its copy right within about 35 s.
constexpr uint64_t kReadMs    = 45000;
constexpr float    kGridCm    = 180.f;  // the props' spacing, four to a row
constexpr float    kAheadCm   = 400.f;  // the grid's first row before the puppet
constexpr float    kMoveCm    = 100.f;  // the host's move of each prop
constexpr float    kMovedCm   = 60.f;   // the host's prop counts as moved past this (in plan)
constexpr float    kNearCm    = 15.f;   // a copy this near the host's prop stands where it does

const Group* TheGroup() {
    static const Group* const g = [] () -> const Group* {
        const std::string v = coop::config::ResolveEnum(::coop::config_registry::rows::copy_drill);
        for (const Group& x : kGroups)
            if (v == x.name) return &x;
        return nullptr;
    }();
    return g;
}

enum class Step : uint8_t { Arm, Land, Await, Read, Done };
Step     g_step = Step::Arm;
uint64_t g_stepMs = 0;
uint32_t g_ticks = 0;
void*    g_prop[kMax] = {};
FVector  g_was[kMax] = {};  // HOST: each prop before the move
bool     g_shared[kMax] = {};  // HOST: the prop took an element id (a class placed otherwise never does)
uint32_t g_eid[kMax] = {};  // CLIENT: the host's props, by element id

void Next(Step s) {
    g_step = s;
    g_stepMs = ::GetTickCount64();
    g_ticks = 0;
}
uint64_t Since() { return ::GetTickCount64() - g_stepMs; }
bool At(void* o, FVector& out) { return o && R::IsLive(o) && E::TryGetActorLocation(o, out); }
float Plan(const FVector& a, const FVector& b) { return std::sqrt((a.X - b.X) * (a.X - b.X) + (a.Y - b.Y) * (a.Y - b.Y)); }
float Dist(const FVector& a, const FVector& b) { return std::sqrt(Plan(a, b) * Plan(a, b) + (a.Z - b.Z) * (a.Z - b.Z)); }
std::string Short(const wchar_t* cls) {
    std::wstring w = cls;
    if (w.rfind(L"prop_", 0) == 0) w = w.substr(5);
    if (w.size() > 2 && w.compare(w.size() - 2, 2, L"_C") == 0) w.resize(w.size() - 2);
    return std::string(w.begin(), w.end());
}

void HostEnds(const Group* g, RV::Outcome o, const std::string& why) {
    UE_LOGI("%shost %s: %s", kHead, o == RV::Outcome::Pass ? "PASS" : o == RV::Outcome::Fail ? "FAIL" : "INVALID", why.c_str());
    RV::Say((std::string("copy-") + g->name).c_str(), o, "%s", why.c_str());
    Next(Step::Done);
}
void ClientSays(const std::string& what) {
    UE_LOGI("%sclient: %s", kHead, what.c_str());
    DC::Say(std::string(kHead) + "c1 " + what);
}

// The client's lines, kPerLine props each (the game cuts a chat line near 250 characters): "got<L> i:k,x,y,z;..."
// (k: 1 when its copy is of the host's class, 0 when no copy), then "exit".
void Judge(const Group* g) {
    bool    got[kMax] = {};
    int     kind[kMax] = {};
    FVector pose[kMax] = {};
    for (int l = 0; l * kPerLine < g->n; ++l) {
        std::string r;
        if (!DC::SeenRestOf(std::string(kHead) + "c1 got" + std::to_string(l) + " ", &r)) continue;
        for (const char* p = r.c_str(); *p;) {
            int i = -1, k = 0;
            FVector c{};
            if (std::sscanf(p, "%d:%d,%f,%f,%f", &i, &k, &c.X, &c.Y, &c.Z) == 5 && i >= 0 && i < kMax) {
                got[i] = true;
                kind[i] = k;
                pose[i] = c;
            }
            const char* const semi = std::strchr(p, ';');
            if (!semi) break;
            p = semi + 1;
        }
    }
    std::string bad, gone, skipped, still, unshared;
    int ok = 0, laid = 0, moved = 0;
    for (int i = 0; i < g->n; ++i) {
        if (!g_prop[i]) { skipped += (skipped.empty() ? "" : ",") + Short(g->cls[i]); continue; }
        if (!g_shared[i]) { unshared += (unshared.empty() ? "" : ",") + Short(g->cls[i]); continue; }
        ++laid;
        const bool read = got[i];
        const int k = kind[i];
        const FVector c = pose[i];
        FVector h{};
        const bool live = At(g_prop[i], h);
        if (!live && read && k == 0) { gone += (gone.empty() ? "" : ",") + Short(g->cls[i]); ++ok; continue; }
        // A class the move could not shift (bolted or wedged) still has its copy judged where the host's stands.
        if (live && Plan(h, g_was[i]) >= kMovedCm) ++moved;
        else if (live) still += (still.empty() ? "" : ",") + Short(g->cls[i]);
        char why[96] = "";
        if (!live) std::snprintf(why, sizeof why, "gone on the host, kept on the client");
        else if (!read || k == 0) std::snprintf(why, sizeof why, "no copy of its class");
        else if (Dist(h, c) > kNearCm) std::snprintf(why, sizeof why, "the copy %.0f cm off", Dist(h, c));
        if (why[0]) bad += (bad.empty() ? "" : "; ") + Short(g->cls[i]) + ": " + why;
        else ++ok;
    }
    std::string line = std::to_string(ok) + " of " + std::to_string(laid) + " laid classes copied where the host's stand, " +
                       std::to_string(moved) + " moved";
    if (!still.empty()) line += "; not moved by the host: " + still;
    if (!gone.empty()) line += "; gone on both: " + gone;
    if (!skipped.empty()) line += "; did not spawn: " + skipped;
    if (!unshared.empty()) line += "; no element id (not a shared prop when spawned): " + unshared;
    if (!bad.empty()) line += "; " + bad;
    HostEnds(g, laid > 0 && ok == laid && moved * 2 >= laid ? RV::Outcome::Pass : RV::Outcome::Fail, line);
}

void HostTick(coop::net::Session* s, const Group* g) {
    if (g_step == Step::Arm) {
        if (!coop::host_world_settle::Settled() || !s->IsSlotWorldReady(1)) return;
        if (!DC::SeenHas(std::string(kHead) + "c1 ready")) return;
        if (g_stepMs == 0) g_stepMs = ::GetTickCount64();  // the bound runs from the client's ready
        coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(1);
        FVector at{};
        if (!rp || !rp->valid() || !rp->HasPose() || !At(rp->GetActor(), at)) {
            if (Since() > kBoundMs) HostEnds(g, RV::Outcome::Invalid, "the host's puppet of slot 1 never took a pose");
            return;
        }
        const FVector f = E::GetActorForwardVector(rp->GetActor());
        const float fl = std::sqrt(f.X * f.X + f.Y * f.Y) > 0.1f ? std::sqrt(f.X * f.X + f.Y * f.Y) : 1.f;
        const float fx = f.X / fl, fy = f.Y / fl;
        int laid = 0;
        for (int i = 0; i < g->n; ++i) {
            const float ahead = kAheadCm + kGridCm * static_cast<float>(i / 4), side = kGridCm * (static_cast<float>(i % 4) - 1.5f);
            g_prop[i] = ue_wrap::item_spawn::Spawn(g->cls[i], FVector{at.X + fx * ahead - fy * side, at.Y + fy * ahead + fx * side, at.Z + 30.f});
            laid += g_prop[i] ? 1 : 0;
        }
        UE_LOGI("%shost: laid %d of %d classes (group %s) before slot 1", kHead, laid, g->n, g->name);
        if (laid == 0) { HostEnds(g, RV::Outcome::Invalid, "no class spawned"); return; }
        Next(Step::Land);
        return;
    }
    if (g_step == Step::Land) {
        if (++g_ticks < kLandTicks) return;
        static const bool red = coop::config::ResolveFlag(::coop::config_registry::rows::copy_drill_red);
        std::string line = std::string(kHead) + "host moved eids=";
        for (int i = 0; i < g->n; ++i) {
            FVector p{};
            uint32_t eid = 0;
            if (At(g_prop[i], p)) {
                g_was[i] = p;
                // The move wakes the body as a push would (a teleport alone leaves a sleeping one asleep, unsent).
                if (!red && E::SetActorLocation(g_prop[i], FVector{p.X, p.Y + kMoveCm, p.Z + 2.f}))
                    E::SetActorRootPhysicsVelocity(g_prop[i], FVector{0.f, 0.f, -1.f}, FVector{});
                eid = static_cast<uint32_t>(coop::element::Registry::Get().EidForActor(g_prop[i]));
                if (eid == static_cast<uint32_t>(coop::element::kInvalidId)) eid = 0;
                g_shared[i] = eid != 0;
            }
            line += (i ? "," : "") + std::to_string(eid);
        }
        DC::Say(line);
        Next(Step::Await);
        return;
    }
    if (g_step != Step::Await) return;
    std::string rest;
    if (DC::SeenHas(std::string(kHead) + "c1 exit")) Judge(g);
    else if (DC::SeenRestOf(std::string(kHead) + "c1 done ", &rest)) HostEnds(g, RV::Outcome::Invalid, "client: " + rest);
    else if (Since() > kBoundMs) HostEnds(g, RV::Outcome::Invalid, "the client never read its copies");
}

void ClientTick(const Group* g) {
    void* const me = coop::players::Registry::Get().Local();
    if (g_step == Step::Arm) {
        if (!coop::net_pump::HasAnnouncedWorldReady() || !me || coop::world_load_episode::InReconcileWindow()) return;
        ClientSays("ready");
        Next(Step::Read);
        return;
    }
    if (g_step != Step::Read) return;
    std::string eids;
    if (g_ticks == 0 && !DC::SeenRestOf(std::string(kHead) + "host moved eids=", &eids)) {
        if (Since() > kBoundMs * 2) {
            ClientSays("done invalid the host never moved its props");
            Next(Step::Done);
        }
        return;
    }
    if (g_ticks == 0) {
        const char* c = eids.c_str();
        for (int i = 0; i < g->n && *c; ++i) {
            g_eid[i] = static_cast<uint32_t>(std::strtoul(c, const_cast<char**>(&c), 10));
            if (*c == ',') ++c;
        }
    }
    if (++g_ticks == 1) g_stepMs = ::GetTickCount64();  // the read waits from the host's move
    if (Since() < kReadMs) return;
    std::string line;
    for (int i = 0; i < g->n; ++i) {
        void* const o = g_eid[i] ? coop::element::LiveActorOfType(static_cast<coop::element::ElementId>(g_eid[i]),
                                                                  coop::element::ElementType::Prop)
                                 : nullptr;
        FVector p{};
        const int k = At(o, p) && R::NameEquals(R::NameOf(R::ClassOf(o)), g->cls[i]) ? 1 : 0;
        char b[80];
        std::snprintf(b, sizeof b, "%s%d:%d,%.0f,%.0f,%.0f", i % kPerLine ? ";" : "", i, k, p.X, p.Y, p.Z);
        line += b;
        if (i % kPerLine == kPerLine - 1 || i == g->n - 1) {
            ClientSays("got" + std::to_string(i / kPerLine) + " " + line);
            line.clear();
        }
    }
    ClientSays("exit");
    Next(Step::Done);
}

}  // namespace

void Tick(coop::net::Session* s) {
    const Group* const g = TheGroup();
    if (!g || !s || !s->running() || !s->connected() || g_step == Step::Done) return;
    if (s->role() == coop::net::Role::Host) HostTick(s, g);
    else if (coop::players::Registry::Get().LocalPeerId() == 1) ClientTick(g);
}

void OnDisconnect() {
    if (g_step == Step::Done) return;
    g_step = Step::Arm;
    g_stepMs = 0;
    g_ticks = 0;
    for (int i = 0; i < kMax; ++i) {
        g_prop[i] = nullptr;
        g_was[i] = FVector{};
        g_shared[i] = false;
        g_eid[i] = 0;
    }
}

}  // namespace coop::dev::copy_drill
