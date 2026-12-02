// coop/creatures/zombie_sync.cpp -- see coop/creatures/zombie_sync.h.

#include "coop/creatures/zombie_sync.h"

#include "coop/element/registry.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_component.h"

#include <windows.h>

#include <cmath>
#include <cstring>
#include <unordered_map>
#include <vector>

namespace coop::zombie_sync {
namespace {

namespace E  = ue_wrap::engine;
namespace EL = coop::element;
namespace N  = coop::net;
namespace R  = ue_wrap::reflection;

constexpr uint64_t kPollMs = 100;   // the rise lifts the mesh over a few seconds: ten steps a second
constexpr float kStepCm = 2.f;      // a mesh height change below this is not told

N::Session* g_session = nullptr;
uint32_t g_told = 0, g_applied = 0;

bool IsHost() { return g_session && g_session->running() && g_session->role() == N::Role::Host; }
bool IsClient() { return g_session && g_session->connected() && g_session->role() == N::Role::Client; }

void* LiveField(void* obj, const wchar_t* name) {
    const int32_t off = obj ? R::FindPropertyOffset(R::ClassOf(obj), name) : -1;
    void* v = nullptr;
    if (off >= 0) std::memcpy(&v, static_cast<const uint8_t*>(obj) + off, sizeof(v));
    return v && R::IsLive(v) ? v : nullptr;
}
bool ReadFlag(void* obj, const wchar_t* name) {
    int32_t off = -1;
    uint8_t mask = 0;
    return obj && R::FindBoolProperty(R::ClassOf(obj), name, off, mask) && off >= 0 &&
           (static_cast<const uint8_t*>(obj)[off] & mask) != 0;
}
void WriteFlag(void* obj, const wchar_t* name, bool on) {
    int32_t off = -1;
    uint8_t mask = 0;
    if (!obj || !R::FindBoolProperty(R::ClassOf(obj), name, off, mask) || off < 0) return;
    uint8_t& b = static_cast<uint8_t*>(obj)[off];
    b = on ? static_cast<uint8_t>(b | mask) : static_cast<uint8_t>(b & ~mask);
}

// The zombie's skin list (randomZombieSkin, a TArray of skeletal meshes) and the one its body wears.
struct Skins {
    void* const* data = nullptr;
    int32_t num = 0;
};
Skins SkinList(void* zombie) {
    Skins s;
    const int32_t off = zombie ? R::FindPropertyOffset(R::ClassOf(zombie), L"randomZombieSkin") : -1;
    if (off < 0) return s;
    struct Arr {
        void* const* data;
        int32_t num, max;
    } a{};
    std::memcpy(&a, static_cast<const uint8_t*>(zombie) + off, sizeof(a));
    if (a.data && a.num > 0 && a.num <= 256) {
        s.data = a.data;
        s.num = a.num;
    }
    return s;
}
void* WornMesh(void* body) { return LiveField(body, L"SkeletalMesh"); }
int16_t SkinIndex(void* zombie, void* body) {
    const Skins s = SkinList(zombie);
    void* const worn = WornMesh(body);
    for (int32_t i = 0; worn && i < s.num; ++i)
        if (s.data[i] == worn) return static_cast<int16_t>(i);
    return -1;
}

bool SetMeshZ(void* body, float z) {
    ue_wrap::FVector at = E::GetComponentRelativeLocation(body);
    at.Z = z;
    void* const sc = R::FindClass(L"SceneComponent");
    ue_wrap::ParamFrame f(sc ? R::FindFunction(sc, L"K2_SetRelativeLocation") : nullptr);
    return f.valid() && f.Set<ue_wrap::FVector>(L"NewLocation", at) && f.Set<bool>(L"bSweep", false) &&
           f.Set<bool>(L"bTeleport", true) && ue_wrap::Call(body, f);
}

std::vector<void*>& Zombies(std::vector<void*>& out) {
    out.clear();
    void* const base = ue_wrap::object_index::IsSeeded() ? ue_wrap::object_index::ClassByName(L"npc_zombie_C") : nullptr;
    if (base)
        ue_wrap::object_index::ForEachInstanceOfKind(
            base, [](void* ctx, void* o, int32_t) { static_cast<std::vector<void*>*>(ctx)->push_back(o); }, &out);
    return out;
}

// ---- HOST ----

std::unordered_map<uint32_t, N::ZombieStatePayload> g_sent;
bool g_ready[N::kMaxPeers] = {};
uint64_t g_nextPoll = 0;

bool Same(const N::ZombieStatePayload& a, const N::ZombieStatePayload& b) {
    return a.skin == b.skin && a.hidden == b.hidden && a.rise == b.rise && std::fabs(a.meshZ - b.meshZ) < kStepCm;
}

void HostPoll() {
    const uint64_t now = ::GetTickCount64();
    bool joiner[N::kMaxPeers] = {};
    bool any = false;
    for (int slot = 1; slot < static_cast<int>(N::kMaxPeers); ++slot) {
        const bool ready = g_session->connected() && g_session->IsSlotWorldReady(slot);
        if (ready && !g_ready[slot]) any = joiner[slot] = true;
        g_ready[slot] = ready;
    }
    if (!any && now < g_nextPoll) return;
    g_nextPoll = now + kPollMs;
    static std::vector<void*> s_zombies;
    for (void* z : Zombies(s_zombies)) {
        if (!z || !R::IsLive(z) || R::NameStartsWith(R::NameOf(z), L"Default__")) continue;
        const EL::ElementId e = EL::Registry::Get().EidForActor(z);
        if (e == EL::kInvalidId) continue;
        void* const body = LiveField(z, L"Mesh");
        if (!body) continue;
        N::ZombieStatePayload p{};
        p.eid = static_cast<uint32_t>(e);
        p.skin = SkinIndex(z, body);
        p.hidden = ReadFlag(z, L"bHidden") ? 1 : 0;
        void* const anim = LiveField(z, L"anim");
        p.rise = anim && ReadFlag(anim, L"rise") ? 1 : 0;
        p.meshZ = E::GetComponentRelativeLocation(body).Z;
        for (int slot = 1; slot < static_cast<int>(N::kMaxPeers); ++slot)
            if (joiner[slot]) g_session->SendReliableToSlot(slot, N::ReliableKind::ZombieState, &p, sizeof(p));
        auto it = g_sent.find(p.eid);
        if (it != g_sent.end() && Same(it->second, p)) continue;
        if (g_session->connected() && g_session->SendReliable(N::ReliableKind::ZombieState, &p, sizeof(p))) {
            if (it == g_sent.end() || it->second.rise != p.rise || it->second.hidden != p.hidden || it->second.skin != p.skin)
                UE_LOGI("zombie_sync: HOST zombie eid %u wears skin %d, hidden %u, rising %u (mesh at %.0f) -- named to "
                        "every client",
                        p.eid, p.skin, p.hidden, p.rise, p.meshZ);
            g_sent[p.eid] = p;
            ++g_told;
        }
    }
    // Forget the zombies that ended, so the table stays the live set.
    if (g_sent.size() > s_zombies.size() + 32) {
        std::unordered_map<uint32_t, N::ZombieStatePayload> keep;
        for (void* z : s_zombies) {
            const EL::ElementId e = z ? EL::Registry::Get().EidForActor(z) : EL::kInvalidId;
            auto it = g_sent.find(static_cast<uint32_t>(e));
            if (it != g_sent.end()) keep.emplace(*it);
        }
        g_sent.swap(keep);
    }
}

// ---- CLIENT ----

struct Wanted {
    N::ZombieStatePayload p{};
    bool done = false;
};
std::unordered_map<uint32_t, Wanted> g_wanted;

void ClientApply() {
    for (auto it = g_wanted.begin(); it != g_wanted.end(); ++it) {
        Wanted& w = it->second;
        if (w.done) continue;
        void* const z = EL::LiveActorOfType(static_cast<EL::ElementId>(it->first), EL::ElementType::Npc);
        void* const body = z ? LiveField(z, L"Mesh") : nullptr;
        if (!body) continue;   // its birth not here yet
        const Skins s = SkinList(z);
        if (w.p.skin >= 0 && w.p.skin < s.num && s.data[w.p.skin] && WornMesh(body) != s.data[w.p.skin]) {
            E::SetSkeletalMesh(body, s.data[w.p.skin]);
            UE_LOGI("zombie_sync: CLIENT zombie eid %u wears the host's skin %d", it->first, w.p.skin);
        }
        if ((w.p.hidden != 0) != ReadFlag(z, L"bHidden")) E::SetActorHiddenInGame(z, w.p.hidden != 0);
        if (void* const anim = LiveField(z, L"anim"); anim && (w.p.rise != 0) != ReadFlag(anim, L"rise")) {
            WriteFlag(anim, L"rise", w.p.rise != 0);
            if (w.p.rise) UE_LOGI("zombie_sync: CLIENT zombie eid %u rises from the ground, as the host's", it->first);
        }
        if (std::fabs(E::GetComponentRelativeLocation(body).Z - w.p.meshZ) >= 1.f) SetMeshZ(body, w.p.meshZ);
        w.done = true;
        ++g_applied;
    }
}

}  // namespace

void Install(N::Session* session) { g_session = session; }

void Tick() {
    if (!g_session || !g_session->running()) return;
    if (IsHost()) HostPoll();
    else if (IsClient()) ClientApply();
}

void OnState(const N::ZombieStatePayload& p) {
    if (!IsClient() || !p.eid || p.hidden > 1 || p.rise > 1 || !std::isfinite(p.meshZ) || std::fabs(p.meshZ) > 10000.f)
        return;
    Wanted& w = g_wanted[p.eid];
    w.p = p;
    w.done = false;
}

void OnPeerLeftSlot(int slot) {
    if (slot > 0 && slot < static_cast<int>(N::kMaxPeers)) g_ready[slot] = false;
}

void OnDisconnect() {
    if (g_told || g_applied) UE_LOGI("zombie_sync: session end -- states told %u, applied %u", g_told, g_applied);
    g_told = g_applied = 0;
    g_sent.clear();
    g_wanted.clear();
    for (bool& r : g_ready) r = false;
    g_session = nullptr;
}

}  // namespace coop::zombie_sync
