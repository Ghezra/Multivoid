// src/coop/dev/entity_probe_parked.cpp -- part of entity_probe (see coop/dev/entity_probe.h): the parked arm. TEST-ONLY.

#include "entity_probe_detail.h"   // co-located private header

#include "coop/creatures/creature_show_table.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "ue_wrap/actors/creature_look.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_component.h"

#include <cmath>
#include <cstring>
#include <iterator>
#include <string>

namespace coop::dev::entity_probe::detail {

// VOTVCOOP_ENTITY_PROBE=parked: the creatures parked with the Arirals (coop/creatures/npc_mirror_families) on every peer.
// HOST, once slots 1 and 2 are in the world and t >= 50 s: one of each in a ring 14 m about it. 20 s on, the ball's talk
// and its charging sound; 30 s, the guard lies down; 45 s, its charge. SLOT 1, 40 s after its copy of the follower stands:
// 3 m from it, then its own swing (the copy's playerSwing), whose two off the reputation the host settles. Every peer
// (`[PARKED]`): a line each time what it shows of one changes: the mesh on its arm, each skeletal mesh's montage, the audio
// components playing, the guard's pose and target. The host ends 80 s after the spawns.
bool ParkedMode() {
    return ArmIs("parked");
}

namespace {

namespace CT = coop::creature_show_table;

constexpr const wchar_t* kParked[] = {
    L"npc_arirFollower_C", L"npc_ariral_pigBeater_C", L"arirSlapper_C", L"npc_ariral_shooter_C",
    L"kavotia_C",          L"tentacleBall_C",         L"deer_C",
};
constexpr int kParkedCount = static_cast<int>(std::size(kParked));

void* At(void* obj, int32_t off) {
    void* const v = obj && off >= 0 ? *reinterpret_cast<void**>(static_cast<uint8_t*>(obj) + off) : nullptr;
    return v && R::IsLive(v) ? v : nullptr;
}

void* Got(void* obj, const wchar_t* fn) {
    ue_wrap::ParamFrame f(obj ? R::FindDispatchFunctionCached(R::ClassOf(obj), fn) : nullptr);
    return f.valid() && ue_wrap::Call(obj, f) ? f.Get<void*>(L"ReturnValue") : nullptr;
}

bool Run(void* obj, const wchar_t* fn) {
    ue_wrap::ParamFrame f(obj ? R::FindDispatchFunctionCached(R::ClassOf(obj), fn) : nullptr);
    return f.valid() && ue_wrap::Call(obj, f);
}

// What this machine shows of `creature`, as one line.
std::wstring Shown(void* creature) {
    std::wstring out = ue_wrap::creature_look::MeshOnArm(creature) ? L"mesh on arm" : L"mesh on root";
    if (const CT::Lists* const lists = CT::Of(R::ClassOf(creature)))
        for (const CT::Component& c : lists->components) {
            void* const comp = At(creature, c.offset);
            if (!comp) continue;
            const std::wstring cls = R::ClassNameOf(comp);
            if (cls.find(L"SkeletalMesh") != std::wstring::npos) {
                void* const montage = Got(Got(comp, L"GetAnimInstance"), L"GetCurrentActiveMontage");
                if (montage) out += L" | " + c.name + L" plays " + R::ToString(R::NameOf(montage));
            } else if (cls == L"AudioComponent" && ue_wrap::engine::IsAudioComponentPlaying(comp)) {
                out += L" | " + c.name + L" sounds";
            }
        }
    if (R::ClassNameOf(creature) != L"kavotia_C") return out;
    void* const anim = Got(Field(creature, L"Mesh"), L"GetAnimInstance");
    void* const aim = Field(creature, L"lookingAt");
    auto& reg = coop::players::Registry::Get();
    out += L" | laying " + std::to_wstring(BoolOf(anim, L"isLaying")) + L" shooting " +
           std::to_wstring(BoolOf(anim, L"isShooting")) + L" aims at slot " +
           (!aim ? std::wstring(L"-") : std::to_wstring(reg.IsLocal(aim) ? reg.LocalPeerId() : reg.PeerIdOfActor(aim)));
    return out;
}

// How many entries of this player's swingMelee name `creature`.
int SwingBinds(void* me, void* creature) {
    const int32_t off = me ? R::FindPropertyOffset(R::ClassOf(me), L"swingMelee") : -1;
    if (off < 0 || !creature) return -1;
    struct Bound { int32_t index, serial; R::FName fn; };
    struct List { const Bound* data; int32_t num, max; } list{};
    std::memcpy(&list, static_cast<uint8_t*>(me) + off, sizeof(list));
    int n = 0;
    for (int i = 0; list.data && i < list.num && i < 256; ++i) n += list.data[i].index == R::InternalIndexOf(creature);
    return n;
}

}  // namespace

void ParkedStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static uint64_t s_born = 0;   // HOST: the spawns; a client: its first copy of the follower
    static int s_step = 0;
    static std::wstring s_last[kParkedCount];
    void* const ball = First(L"tentacleBall_C");
    void* const guard = First(L"kavotia_C");
    void* const follower = First(L"npc_arirFollower_C");
    if (host && !s_born && t >= 50000u && session.IsSlotWorldReady(1) && session.IsSlotWorldReady(2)) {
        s_born = t;
        ue_wrap::FVector mine{};
        E::TryGetActorLocation(me, mine);
        for (int i = 0; i < kParkedCount; ++i) {
            const float a = static_cast<float>(i) * 6.2831853f / static_cast<float>(kParkedCount);
            const ue_wrap::FVector at{mine.X + 1400.f * std::cos(a), mine.Y + 1400.f * std::sin(a), mine.Z + 150.f};
            UE_LOGI("[PARKED] host: %ls spawned (ok=%d)", kParked[i], SpawnStamped(kParked[i], at) ? 1 : 0);
        }
    } else if (!host && !s_born && follower) {
        s_born = t;
        UE_LOGI("[PARKED] client: this player's swing binds of its follower copy: %d", SwingBinds(me, follower));
    }
    if (!s_born) return;
    const uint64_t on = t - s_born;
    if (host) {
        if (s_step == 0 && on >= 20000u) {
            s_step = 1;
            const int talked = Run(ball, L"talk") ? 1 : 0;
            UE_LOGI("[PARKED] host: the ball's talk (ran=%d) and its charging sound (ran=%d)", talked,
                    Run(ball, L"chargeSound") ? 1 : 0);
        } else if (s_step == 1 && on >= 30000u) {
            s_step = 2;
            UE_LOGI("[PARKED] host: the guard lies down (ran=%d)", Run(guard, L"laydown") ? 1 : 0);
        } else if (s_step == 2 && on >= 45000u) {
            s_step = 3;
            UE_LOGI("[PARKED] host: the guard's charge (ran=%d)", Run(guard, L"randCharge") ? 1 : 0);
        } else if (s_step == 3 && on >= 80000u) {
            s_step = 4;
            ArmDone();
        }
    } else if (s_step == 0 && on >= 40000u && follower && coop::players::Registry::Get().LocalPeerId() == 1) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(follower, at);
        const bool moved = E::TeleportTo(me, ue_wrap::FVector{at.X + 300.f, at.Y, at.Z + 50.f}, ue_wrap::FRotator{});
        UE_LOGI("[PARKED] slot 1: 3 m from the follower (ok=%d)", moved ? 1 : 0);
    } else if (!host && s_step == 1 && on >= 41000u && follower) {   // the follower walks, so the player goes to it again
        s_step = 2;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(follower, at);
        E::TeleportTo(me, ue_wrap::FVector{at.X + 150.f, at.Y, at.Z + 50.f}, ue_wrap::FRotator{});
        ue_wrap::FVector mine{};
        E::TryGetActorLocation(me, mine);
        const bool ran = Run(follower, L"playerSwing");
        UE_LOGI("[PARKED] slot 1: its swing %.0f cm from the follower (ran=%d)",
                std::hypot(std::hypot(mine.X - at.X, mine.Y - at.Y), mine.Z - at.Z), ran ? 1 : 0);
    }
    for (int i = 0; i < kParkedCount; ++i) {
        void* const c = First(kParked[i]);
        std::wstring now = c ? Shown(c) : L"none here";
        if (now == s_last[i]) continue;
        UE_LOGI("[PARKED] %s +%llus %ls: %ls", host ? "host" : "client", static_cast<unsigned long long>(on / 1000u), kParked[i],
                now.c_str());
        s_last[i] = std::move(now);
    }
}

}  // namespace coop::dev::entity_probe::detail
