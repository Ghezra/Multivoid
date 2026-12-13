// coop/props/snowball_scale.cpp -- see coop/props/snowball_scale.h.

#include "coop/props/snowball_scale.h"

#include "coop/config/config.h"
#include "coop/element/element.h"
#include "coop/element/registry.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/net/wire_key_util.h"
#include "coop/props/prop_key_index.h"
#include "coop/props/remote_prop.h"
#include "ue_wrap/actors/prop.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/facts/function_row.h"

#include <chrono>
#include <cmath>
#include <string>
#include <unordered_map>

namespace coop::snowball_scale {
namespace {

namespace N  = coop::net;
namespace R  = ue_wrap::reflection;
namespace E  = ue_wrap::engine;
namespace SG = ue_wrap::script_gate;
using Clock = std::chrono::steady_clock;

UE_FACT_FN(kRowHit, "snowball_scale", L"prop_snowballRoll_C",
           L"BndEvt__prop_snowballRoll_StaticMesh_K2Node_ComponentBoundEvent_0_ComponentHitSignature__DelegateSignature",
           Declared);
UE_FACT_FN(kRowAction, "snowball_scale", L"prop_snowballRoll_C", L"actionOptionIndex", Declared);
constexpr int kTag = 0x534E5331;   // 'SNS1'
constexpr auto kGap = std::chrono::milliseconds(200);

struct Sent {
    ue_wrap::FVector scale{};
    Clock::time_point at{};
    bool dirty = false;
};

N::Session* g_session = nullptr;
bool g_installed = false;
bool g_off = false;
std::unordered_map<void*, Sent> g_sent;   // HOST: per snowball, the size last sent
ue_wrap::FVector g_before{};              // CLIENT: the size before this hit
void* g_hitOn = nullptr;

bool IsHost() { return g_session && g_session->role() == N::Role::Host; }

bool Same(const ue_wrap::FVector& a, const ue_wrap::FVector& b) {
    return std::fabs(a.X - b.X) < 0.002f && std::fabs(a.Y - b.Y) < 0.002f && std::fabs(a.Z - b.Z) < 0.002f;
}

SG::Verdict OnHitPre(const SG::Call& c) {
    if (g_off || IsHost() || !g_session || !g_session->connected()) return SG::Verdict::Run;
    g_hitOn = c.object;
    g_before = E::GetActorScale3D(c.object);
    return SG::Verdict::Run;
}

void MarkDirty(void* ball) {
    if (!ball || !R::IsLive(ball)) return;
    Sent& s = g_sent[ball];
    if (!s.dirty && s.at == Clock::time_point{}) s.scale = ue_wrap::FVector{1.f, 1.f, 1.f};
    s.dirty = true;
}

void OnHitPost(const SG::Call& c) {
    if (g_off || !g_session || !g_session->connected()) return;
    if (IsHost()) {
        MarkDirty(c.object);
        return;
    }
    if (c.object != g_hitOn) return;
    g_hitOn = nullptr;
    if (!Same(E::GetActorScale3D(c.object), g_before)) E::SetActorScale3D(c.object, g_before);
}

void OnActionPost(const SG::Call& c) {
    if (g_off || !IsHost() || !g_session->connected()) return;
    MarkDirty(c.object);
}

void Send(void* ball, const ue_wrap::FVector& scale) {
    N::SnowballScalePayload p{};
    N::WireKeyFromString(ue_wrap::prop::GetInteractableKeyString(ball), p.key);
    const coop::element::ElementId e = coop::element::Registry::Get().EidForActor(ball);
    p.eid = e == coop::element::kInvalidId ? 0u : static_cast<uint32_t>(e);
    p.sx = scale.X; p.sy = scale.Y; p.sz = scale.Z;
    g_session->SendReliable(N::ReliableKind::SnowballScale, &p, sizeof(p));
}

}  // namespace

void Install(N::Session* session) {
    g_session = session;
    if (g_installed) return;
    g_off = coop::config::ReadEnv("VOTVCOOP_SNOWSCALE_OFF") == "1";  // [dev] the red arm of the scale drill
    const bool hit = SG::WatchName(kRowHit, kTag, &OnHitPre, &OnHitPost);
    const bool act = SG::WatchName(kRowAction, kTag, nullptr, &OnActionPost);
    g_installed = hit && act;
    if (!g_installed) UE_LOGW("snowball_scale: a watch did not register; a client's snowball keeps the size it was born with");
    if (g_off) UE_LOGW("snowball_scale: OFF (VOTVCOOP_SNOWSCALE_OFF)");
}

void Tick() {
    if (g_off || !g_session || !g_session->connected() || !IsHost() || g_sent.empty()) return;
    const Clock::time_point now = Clock::now();
    for (auto it = g_sent.begin(); it != g_sent.end();) {
        void* const ball = it->first;
        Sent& s = it->second;
        if (!R::IsLive(ball)) {
            it = g_sent.erase(it);
            continue;
        }
        if (s.dirty && now - s.at >= kGap) {
            s.dirty = false;
            const ue_wrap::FVector scale = E::GetActorScale3D(ball);
            if (!Same(scale, s.scale)) {
                s.scale = scale;
                s.at = now;
                Send(ball, scale);
                UE_LOGI("[SNOWSCALE] host: a snowball at %.3f -- the clients told", scale.X);
            }
        }
        ++it;
    }
}

void OnScale(const N::SnowballScalePayload& p) {
    if (g_off) return;
    const std::wstring k = N::StringFromWireKey(p.key);
    void* ball = k.empty() ? nullptr : coop::prop_key_index::Find(k);
    if (!ball && p.eid) ball = coop::remote_prop::ResolveLiveActorByEid(p.eid);
    const auto ok = [](float v) { return std::isfinite(v) && v > 0.01f && v < 100.f; };
    if (!ball || !ok(p.sx) || !ok(p.sy) || !ok(p.sz)) {
        UE_LOGW("[SNOWSCALE] client: eid=%u not applied (%s)", p.eid, ball ? "bad scale" : "no copy");
        return;
    }
    E::SetActorScale3D(ball, ue_wrap::FVector{p.sx, p.sy, p.sz});
    UE_LOGI("[SNOWSCALE] client: eid=%u at %.3f, the host's", p.eid, p.sx);
}

void OnDisconnect() {
    g_sent.clear();
    g_hitOn = nullptr;
}

}  // namespace coop::snowball_scale
