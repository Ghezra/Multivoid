// coop/dev/entity_probe_39.cpp -- the entity probe's leftover mode: the entity checks left unmeasured and their
// small fixes: Krampus's morning despawn served its target, a Kavotia's shot on a client, the Gray Invasion's Firetanks,
// a joiner's sky UFOs, a far client's rain heard only there, a puppet's dead flag, a snowball's growth asked of the host and
// a joiner's decorated snowman, the thief Nisse's own prop, a dig's tilt, and last the major error.

#include "entity_probe_detail.h"   // co-located private header
#include "coop/config/config.h"
#include "coop/dev/set_clock.h"
#include "coop/creatures/served_player.h"
#include "coop/element/registry.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"
#include "coop/session/teleport_client.h"
#include "coop/world/world_actor_sync.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/field_io.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_mainplayer.h"
#include "ue_wrap/engine/engine_physics.h"
#include "ue_wrap/world/flesh_rain.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace coop::dev::entity_probe::detail {

namespace E  = ue_wrap::engine;
namespace R  = ue_wrap::reflection;
namespace SP = coop::served_player;

// The leftover arm. HOST 45 s: slot 1 ordered 3 m off; 48 s: every sky UFO jumps (client2 joins after). Slot 1, 52 s: its
// own `dead` set, 62 s cleared. HOST 52 s: a snowman 8 m off, 54 s at stage 2 with its hat and face (a joiner's snapshot);
// 56 s: a dig 3 m from slot 1, turned (12, 40, 7), and three bulbs 50 cm apart; 60 s: a thief Nisse over the middle one; 70 s: a
// second snowman 6 m off and a snowball three times its size beside it; slot 1, 76 s: its copy's body hit by its copy of
// the snowball (the growth asked); HOST 95 s: a Kavotia 8 m before slot 1; 125 s: a Gray Invasion, its boars counted out
// and its Spawn run (its Firetanks); 130 s: the clock at 06:30, the host 300 m off, a Krampus 15 m from slot 1; 170 s: the
// host home, slot 1 200 m off; 175 s: a flesh rain (slot 1's is served it); 200 s: every peer's UFO census; 205 s: done;
// 207 s: the major error (it ends the game). Every 3 s (`[LEFT]`) each peer says what it holds.
bool AuditLeftMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "auditleft";
    return v;
}

namespace {

std::vector<void*> LLive(const wchar_t* cls) {
    std::vector<void*> v;
    for (void* o : R::FindObjectsByClass(cls))
        if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) v.push_back(o);
    return v;
}

int LBool(void* o, const wchar_t* name) {
    int32_t off = -1;
    uint8_t mask = 0;
    if (!o || !R::FindBoolProperty(R::ClassOf(o), name, off, mask) || off < 0) return -1;
    return (static_cast<uint8_t*>(o)[off] & mask) ? 1 : 0;
}

bool LSetBool(void* o, const wchar_t* name, bool v) {
    int32_t off = -1;
    uint8_t mask = 0;
    if (!o || !R::FindBoolProperty(R::ClassOf(o), name, off, mask) || off < 0) return false;
    uint8_t& b = static_cast<uint8_t*>(o)[off];
    b = static_cast<uint8_t>(v ? (b | mask) : (b & ~mask));
    return true;
}

int LInt(void* o, const wchar_t* name) {
    const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), name) : -1;
    return off >= 0 ? *reinterpret_cast<int32_t*>(static_cast<uint8_t*>(o) + off) : -1;
}

void* LObj(void* o, const wchar_t* name) {
    const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), name) : -1;
    void* const v = off >= 0 ? *reinterpret_cast<void**>(static_cast<uint8_t*>(o) + off) : nullptr;
    return v && R::IsLive(v) ? v : nullptr;
}

bool LRun(void* obj, const wchar_t* fn) {
    ue_wrap::ParamFrame f(obj ? R::FindDispatchFunctionCached(R::ClassOf(obj), fn) : nullptr);
    return f.valid() && ue_wrap::Call(obj, f);
}

void* LSlot1() {
    auto& reg = coop::players::Registry::Get();
    if (reg.LocalPeerId() == 1) return reg.Local();
    coop::RemotePlayer* const rp = reg.Puppet(1);
    return rp && rp->valid() ? rp->GetActor() : nullptr;
}

// A deferred spawn of `cls` at `at`, turned `rot`, `prep` run before its begin play.
template <class Prep>
void* LMake(const wchar_t* cls, const ue_wrap::FVector& at, const ue_wrap::FRotator& rot, Prep prep) {
    const CR::Resolved r = CR::ResolveClass(cls, CR::AnyFamily(), CR::Load::Immediate);
    void* a = r.state == CR::ClassState::Found && r.cls ? E::BeginDeferredSpawn(r.cls, at, rot) : nullptr;
    if (!a) return nullptr;
    prep(a);
    return E::FinishDeferredSpawn(a, at, rot) ? a : nullptr;
}

uint32_t EidOf(void* a) {
    const coop::element::ElementId e = a ? coop::element::Registry::Get().EidForActor(a) : coop::element::kInvalidId;
    return e == coop::element::kInvalidId ? 0u : static_cast<uint32_t>(e);
}

}  // namespace

void AuditLeftStep(coop::net::Session& session, bool host, uint64_t t) {
    static int s_did = 0, s_c = 0, s_census = 0, s_strike = 0;
    static uint64_t s_next = 0;
    static ue_wrap::FVector s_home{};
    auto& reg = coop::players::Registry::Get();
    void* const me = reg.Local();
    if (!me) return;
    void* const p1 = LSlot1();
    ue_wrap::FVector mine{}, at1{};
    E::TryGetActorLocation(me, mine);
    const bool have1 = p1 && E::TryGetActorLocation(p1, at1);
    if (host && s_did == 0 && t >= 45000u && session.IsSlotWorldReady(1)) {
        s_did = 1;
        s_home = mine;
        UE_LOGI("[LEFT] host: slot 1 ordered 3 m off (ok=%d)",
                coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{mine.X + 300.f, mine.Y, mine.Z + 50.f},
                                                   ue_wrap::FRotator{}) ? 1 : 0);
    } else if (host && s_did == 1 && t >= 48000u) {
        s_did = 2;
        int n = 0;
        for (void* u : LLive(L"skyUfo_C")) n += LRun(u, L"timer1") ? 1 : 0;
        UE_LOGI("[LEFT] host: every sky UFO jumps (%d)", n);
    } else if (host && s_did == 2 && t >= 52000u) {
        s_did = 21;
        UE_LOGI("[LEFT] host: a snowman 8 m off (ok=%d)",
                LMake(L"snowman_C", ue_wrap::FVector{s_home.X, s_home.Y + 800.f, s_home.Z}, ue_wrap::FRotator{}, [](void*) {})
                    ? 1 : 0);
    } else if (host && s_did == 21 && t >= 54000u) {
        s_did = 3;
        // Two seconds on, its element id given: its look set and told.
        const std::vector<void*> men = LLive(L"snowman_C");
        void* const sm = men.empty() ? nullptr : men[0];
        const int32_t so = sm ? R::FindPropertyOffset(R::ClassOf(sm), L"stage") : -1;
        if (so >= 0) *reinterpret_cast<int32_t*>(static_cast<uint8_t*>(sm) + so) = 2;
        LSetBool(sm, L"has_hat", true);
        LSetBool(sm, L"has_face", true);
        UE_LOGI("[LEFT] host: the snowman decorated (stage 2, hat, face; upd=%d)", sm && LRun(sm, L"upd") ? 1 : 0);
    } else if (host && s_did == 3 && t >= 56000u && have1) {
        s_did = 4;
        void* const dig = LMake(L"murderKerfuroDig_C", ue_wrap::FVector{at1.X + 300.f, at1.Y, at1.Z - 90.f},
                                ue_wrap::FRotator{12.f, 40.f, 7.f}, [](void*) {});
        int bulbs = 0;
        for (int i = 0; i < 3; ++i)
            bulbs += SpawnStamped(L"prop_wireComponent_bulb_C", ue_wrap::FVector{s_home.X + 500.f + 50.f * i, s_home.Y - 500.f, s_home.Z})
                         ? 1 : 0;
        UE_LOGI("[LEFT] host: a dig 3 m from slot 1, turned (12, 40, 7) (ok=%d); three bulbs 50 cm apart (%d)", dig ? 1 : 0,
                bulbs);
    } else if (host && s_did == 4 && t >= 60000u) {
        s_did = 5;
        void* bulbs[3] = {};
        {
            std::vector<std::pair<float, void*>> v;
            for (void* b : LLive(L"prop_wireComponent_bulb_C")) {
                ue_wrap::FVector p{};
                if (E::TryGetActorLocation(b, p) && std::fabs(p.Y - (s_home.Y - 500.f)) < 100.f) v.push_back({p.X, b});
            }
            std::sort(v.begin(), v.end());
            for (size_t i = 0; i < v.size() && i < 3; ++i) bulbs[i] = v[i].second;
        }
        ue_wrap::FVector b{};
        const bool got = bulbs[1] && E::TryGetActorLocation(bulbs[1], b);
        void* const n = got ? LMake(L"tomtenisse_C", ue_wrap::FVector{b.X, b.Y, b.Z + 25.f}, ue_wrap::FRotator{}, [&](void* a) {
            const int32_t po = R::FindPropertyOffset(R::ClassOf(a), L"pickup");
            if (po >= 0) *reinterpret_cast<void**>(static_cast<uint8_t*>(a) + po) = bulbs[1];
            LSetBool(a, L"keepgift", true);
            const float blind = 1.f;
            const int32_t vo = R::FindPropertyOffset(R::ClassOf(a), L"visionradius");
            if (vo >= 0) std::memcpy(static_cast<uint8_t*>(a) + vo, &blind, sizeof(blind));
        }) : nullptr;
        UE_LOGI("[LEFT] host: three bulbs (eids %u %u %u) and a thief Nisse over the middle one (ok=%d, holds eid %u)",
                EidOf(bulbs[0]), EidOf(bulbs[1]), EidOf(bulbs[2]), n ? 1 : 0, EidOf(LObj(n, L"giftobject")));
    } else if (host && s_did == 5 && t >= 70000u) {
        s_did = 6;
        const ue_wrap::FVector smAt{s_home.X - 600.f, s_home.Y + 400.f, s_home.Z};
        void* const sm = LMake(L"snowman_C", smAt, ue_wrap::FRotator{}, [](void*) {});
        void* const roll = LMake(L"prop_snowballRoll_C", ue_wrap::FVector{smAt.X + 200.f, smAt.Y, smAt.Z + 50.f},
                                 ue_wrap::FRotator{}, [](void*) {});
        if (roll) E::SetActorScale3D(roll, ue_wrap::FVector{3.f, 3.f, 3.f});
        UE_LOGI("[LEFT] host: a second snowman (ok=%d) and a snowball three times its size beside it (ok=%d)", sm ? 1 : 0,
                roll ? 1 : 0);
    } else if (host && s_did == 6 && t >= 95000u && have1) {
        s_did = 7;
        const ue_wrap::FVector kAt{at1.X + 800.f, at1.Y, at1.Z + 20.f};
        void* const kv = LMake(L"kavotia_C", kAt, ue_wrap::FRotator{0.f, 180.f, 0.f}, [](void*) {});
        UE_LOGI("[LEFT] host: a Kavotia 8 m before slot 1 (ok=%d)", kv ? 1 : 0);
    } else if (host && s_did == 7 && t >= 125000u) {
        s_did = 8;
        for (void* k : LLive(L"kavotia_C")) E::DestroyActor(k);
        void* const inv = SpawnStamped(L"boarInvasion_C", ue_wrap::FVector{s_home.X + 3000.f, s_home.Y, s_home.Z + 200.f});
        const int32_t bo = inv ? R::FindPropertyOffset(R::ClassOf(inv), L"boarcount") : -1;
        if (bo >= 0) *reinterpret_cast<int32_t*>(static_cast<uint8_t*>(inv) + bo) = 0;
        UE_LOGI("[LEFT] host: the Kavotia ended; a Gray Invasion (ok=%d), its Spawn run (ran=%d)", inv ? 1 : 0,
                inv && LRun(inv, L"Spawn") ? 1 : 0);
    } else if (host && s_did == 8 && t >= 130000u && have1) {
        s_did = 9;
        const bool clock = coop::dev::set_clock::ApplyTimeFraction(390.f / 1440.f);
        void* const kr = SpawnStamped(L"npc_krampus_C", ue_wrap::FVector{at1.X + 1500.f, at1.Y, at1.Z + 20.f});
        const bool away = E::SetActorLocation(me, ue_wrap::FVector{s_home.X - 30000.f, s_home.Y, s_home.Z + 3000.f});
        UE_LOGI("[LEFT] host: the clock at 06:30 (ok=%d), a Krampus 15 m from slot 1 (ok=%d), the host 300 m off (ok=%d)",
                clock ? 1 : 0, kr ? 1 : 0, away ? 1 : 0);
    } else if (host && s_did == 9 && t >= 170000u) {
        s_did = 10;
        for (void* k : LLive(L"npc_krampus_C")) E::DestroyActor(k);
        E::SetActorLocation(me, ue_wrap::FVector{s_home.X, s_home.Y, s_home.Z + 50.f});
        UE_LOGI("[LEFT] host: home; slot 1 ordered 200 m off (ok=%d)",
                coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{s_home.X + 20000.f, s_home.Y, s_home.Z + 3000.f},
                                                   ue_wrap::FRotator{}) ? 1 : 0);
    } else if (host && s_did == 10 && t >= 175000u) {
        s_did = 11;
        void* const rain = ue_wrap::flesh_rain::Begin();
        UE_LOGI("[LEFT] host: a flesh rain (ok=%d)", rain && ue_wrap::flesh_rain::Finish(rain, true) ? 1 : 0);
    } else if (host && s_did == 11 && t >= 205000u) {
        s_did = 12;
        UE_LOGI("[ENTITY] done");
    } else if (host && s_did == 12 && t >= 207000u) {
        s_did = 13;
        void* const err = LMake(L"NewBlueprint17_C", ue_wrap::FVector{}, ue_wrap::FRotator{}, [](void* a) {
            LSetBool(a, L"condition", true);
            const int32_t off = R::FindPropertyOffset(R::ClassOf(a), L"newvar_0");
            if (off >= 0) ue_wrap::field_io::WriteFStringField(a, off, L"P3O1RMcdLLwFrtP3CMxLXg");
        });
        UE_LOGI("[LEFT] host: the major error (ok=%d)", err ? 1 : 0);
    }
    // Slot 1's steps.
    if (reg.LocalPeerId() == 1) {
        if (s_c == 0 && t >= 52000u) {
            s_c = 1;
            UE_LOGI("[LEFT] slot 1: its own dead set (ok=%d)", E::WriteMainPlayerDead(me, true) ? 1 : 0);
        } else if (s_c == 1 && t >= 62000u) {
            s_c = 2;
            UE_LOGI("[LEFT] slot 1: its own dead cleared (ok=%d)", E::WriteMainPlayerDead(me, false) ? 1 : 0);
        } else if (s_c == 2 && t >= 76000u) {
            std::vector<void*> men = LLive(L"snowman_C"), rolls = LLive(L"prop_snowballRoll_C");
            void* sm = nullptr;
            for (void* m : men)
                if (LInt(m, L"stage") == 0) sm = m;
            if (sm && !rolls.empty()) {
                s_c = 3;
                E::SetActorScale3D(rolls[0], ue_wrap::FVector{3.f, 3.f, 3.f});   // as the host's: the growth test reads it here
                ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(sm),
                    L"BndEvt__snowman_body_K2Node_ComponentBoundEvent_0_ComponentHitSignature__DelegateSignature"));
                UE_LOGI("[LEFT] slot 1: its snowman copy hit by its snowball copy (ran=%d)",
                        f.valid() && f.Set<void*>(L"OtherActor", rolls[0]) && ue_wrap::Call(sm, f) ? 1 : 0);
            }
        }
        if (s_strike < 2 && t >= (s_strike == 0 ? 100000u : 106000u)) {
            // 100 s: its copy of the decorated snowman struck hard by the host's puppet (not asked); 106 s: by its own body
            // (asked, the host breaks it).
            void* sm = nullptr;
            for (void* m : LLive(L"snowman_C"))
                if (LInt(m, L"stage") == 2) sm = m;
            coop::RemotePlayer* const hp = reg.Puppet(0);
            void* const striker = s_strike == 0 ? (hp && hp->valid() ? hp->GetActor() : nullptr) : me;
            void* const fn = sm ? R::FindDispatchFunctionCached(R::ClassOf(sm), L"impactDamageCPP") : nullptr;
            ue_wrap::ParamFrame f(fn);
            const bool ran = fn && striker && f.valid() && f.Set<float>(L"damage", 100000.f) &&
                             f.Set<void*>(L"actor", striker) && f.Set<ue_wrap::FVector>(L"impact", ue_wrap::FVector{0.f, 0.f, -5000.f}) &&
                             ue_wrap::Call(sm, f);
            UE_LOGI("[LEFT] slot 1: its decorated snowman copy struck by %s (ran=%d)", s_strike == 0 ? "the host's puppet" : "its own body",
                    ran ? 1 : 0);
            ++s_strike;
        }
    }
    // HOST, 74 s: the snowball put back 1.5 m from the plain snowman and stilled, so the host's judge of slot 1's ask
    // (76 s) reads it within reach; 78 s: how far it stands.
    static int s_hold = 0;
    if (host && s_hold < 2 && t >= (s_hold == 0 ? 74000u : 78000u)) {
        void* sm = nullptr;
        for (void* m : LLive(L"snowman_C"))
            if (LInt(m, L"stage") == 0) sm = m;
        const std::vector<void*> rolls = LLive(L"prop_snowballRoll_C");
        ue_wrap::FVector a{}, b{};
        if (sm && !rolls.empty() && E::TryGetActorLocation(sm, a)) {
            if (s_hold == 0) {
                E::StopActorSimulating(rolls[0]);
                E::SetActorLocation(rolls[0], ue_wrap::FVector{a.X + 150.f, a.Y, a.Z + 60.f});
            }
            E::TryGetActorLocation(rolls[0], b);
            UE_LOGI("[LEFT] host: the snowball %.0f cm from the plain snowman (%s)",
                    std::sqrt((a.X - b.X) * (a.X - b.X) + (a.Y - b.Y) * (a.Y - b.Y) + (a.Z - b.Z) * (a.Z - b.Z)),
                    s_hold == 0 ? "put back" : "at the ask");
        }
        ++s_hold;
    }
    if (s_census == 0 && t >= 200000u) {
        s_census = 1;
        std::vector<std::pair<float, float>> at;
        for (void* u : LLive(L"skyUfo_C")) {
            ue_wrap::FVector p{};
            if (E::TryGetActorLocation(u, p)) at.push_back({p.X, p.Y});
        }
        std::sort(at.begin(), at.end());
        std::string s;
        char b[64];
        for (const auto& a : at) {
            std::snprintf(b, sizeof(b), "(%.0f, %.0f) ", a.first, a.second);
            s += b;
        }
        UE_LOGI("[LEFT-UFO] %s%u: %zu UFOs at %s", host ? "host" : "slot ", host ? 0u : static_cast<unsigned>(reg.LocalPeerId()),
                at.size(), s.c_str());
    }
    if (t < 48000u || t > 206000u || t < s_next) return;
    s_next = t + 3000u;
    const std::vector<void*> krs = LLive(L"npc_krampus_C");
    const std::vector<void*> men = LLive(L"snowman_C");
    std::string snow;
    for (void* m : men) {
        char b[160];
        ue_wrap::FVector ml{};
        E::TryGetActorLocation(m, ml);
        std::snprintf(b, sizeof(b), "[stage %d hat %d face %d eid %u at (%.0f, %.0f) %ls] ", LInt(m, L"stage"), LBool(m, L"has_hat"),
                      LBool(m, L"has_face"), EidOf(m), ml.X, ml.Y, R::ToString(R::NameOf(m)).c_str());
        snow += b;
    }
    const std::vector<void*> digs = LLive(L"murderKerfuroDig_C");
    ue_wrap::FRotator dr{};
    const bool haveDr = !digs.empty() && E::TryGetActorRotation(digs[0], dr);
    uint32_t thiefEid = 0;
    for (void* n : LLive(L"tomtenisse_C"))
        if (void* g = LObj(n, L"giftobject")) thiefEid = EidOf(g);
    float health = -1.f;
    if (!host) ue_wrap::vitals::Read(ue_wrap::vitals::Field::Health, &health);
    UE_LOGI("[LEFT] %s%u t=%llu: krampus %zu mode %d served %u | firetanks %zu | kavotia %zu | my health %.1f | puppet 1 dead %d | "
            "snowmen %s| dig turn (%.0f, %.0f, %.0f) | thief holds eid %u",
            host ? "host" : "slot ", host ? 0u : static_cast<unsigned>(reg.LocalPeerId()), static_cast<unsigned long long>(t / 1000u),
            krs.size(), krs.empty() ? -1 : static_cast<int>(static_cast<uint8_t*>(krs[0])[R::FindPropertyOffset(R::ClassOf(krs[0]), L"mode")]),
            krs.empty() || !host ? 99u : SP::ServedSlot(krs[0]), LLive(L"firetank_C").size(), LLive(L"kavotia_C").size(), health,
            host && p1 ? LBool(p1, L"dead") : -1, snow.c_str(), haveDr ? dr.Pitch : 0.f, haveDr ? dr.Yaw : 0.f, haveDr ? dr.Roll : 0.f,
            thiefEid);
}

}  // namespace coop::dev::entity_probe::detail
