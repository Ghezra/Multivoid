// coop/props/child_prop_break.cpp -- see coop/props/child_prop_break.h.

#include "coop/props/child_prop_break.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/element/portable_identity.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/net/intent_bucket.h"
#include "coop/net/refusal_tally.h"
#include "coop/net/wire_key_util.h"
#include "coop/player/hit_judge.h"
#include "coop/player/puppet_drive.h"
#include "coop/player/remote_player.h"
#include "coop/player/slot_count.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/actors/prop.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_pawn.h"
#include "ue_wrap/facts/function_row.h"

#include <windows.h>

#include <cmath>
#include <string>
#include <utility>
#include <vector>

namespace coop::child_prop_break {
namespace {

namespace N  = coop::net;
namespace R  = ue_wrap::reflection;
namespace E  = ue_wrap::engine;
namespace SG = ue_wrap::script_gate;

// A prop's break: its `broken` (every class's, an impact's lethal hit) and its physicsImpact's fireDamage, which runs the
// fire's `broken_fire` and then destroys the owner. The fire verb is read at the component's entry, since the reference
// holds no any-class row of `broken_fire`.
UE_FACT_FN(kRowBroken, "child_prop_break", nullptr, L"broken", AnyClass);
UE_FACT_FN(kRowFire, "child_prop_break", L"comp_physicsImpact_C", L"fireDamage", Declared);
constexpr int kTag = 0x43504231;  // 'CPB1'

N::Session* g_session = nullptr;
bool g_installed = false;
std::vector<std::pair<std::wstring, std::wstring>> g_broken;  // HOST: this session's, class and wire key
constexpr N::IntentBudget kHitBudget{4.f, 2.f};             // HOST: a sender's swings at child props, 4 then 2 a second
N::IntentBucket g_hitBucket[coop::players::kMaxPeers];
N::RefusalTally g_refusals{"child_prop_break"};

// The live child prop of `cls` with the portable wire key `key` on this machine, or null. A one-off walk of that class.
void* FindChild(const std::wstring& cls, const std::wstring& key) {
    for (void* o : ue_wrap::object_index::InstancesOf(cls.c_str()))
        if (o && R::IsLive(o) && E::IsChildActor(o) && coop::element::PortableWireKey(o) == key) return o;
    return nullptr;
}

bool Off() {
    // [dev] the door drill's red: the host tells no one.
    static const bool s = coop::config::ResolveFlag(::coop::config_registry::rows::child_prop_break_off);
    return s;
}

void Send(const std::wstring& cls, const std::wstring& key, int toSlot) {
    N::ChildPropBreakPayload p{};
    N::WireKeyFromString(cls, p.cls);
    N::WireKeyFromString(key, p.key);
    if (toSlot < 0) g_session->SendReliable(N::ReliableKind::ChildPropBreak, &p, sizeof(p));
    else g_session->SendReliableToSlot(toSlot, N::ReliableKind::ChildPropBreak, &p, sizeof(p));
}

bool Hosting() { return !Off() && g_session && g_session->connected() && g_session->role() == N::Role::Host; }

void Broke(const std::wstring& cls, const std::wstring& key) {
    g_broken.emplace_back(cls, key);
    Send(cls, key, -1);
    UE_LOGI("child_prop_break: host: %ls %ls broke -- the clients told", cls.c_str(), key.c_str());
}

// A live child-actor prop's class and portable key; false (said once a class) when it has no portable key.
bool Named(void* o, std::wstring& cls, std::wstring& key) {
    if (!o || !R::IsLive(o) || !E::IsChildActor(o) || !ue_wrap::prop::IsDescendantOfProp(o)) return false;
    key = coop::element::PortableWireKey(o);
    cls = R::ClassNameOf(o);
    if (key.empty() || cls.size() > 31) {
        UE_LOGW("child_prop_break: host: a %ls broke with no portable key -- the clients keep theirs", cls.c_str());
        return false;
    }
    return true;
}

void OnBrokenPost(const SG::Call& c) {
    std::wstring cls, key;
    if (Hosting() && Named(c.object, cls, key)) Broke(cls, key);
}

// fireDamage: the owner is named at the entry, while its parent chain still reads, and sent once the body destroyed it.
void* g_fireOwner = nullptr;
std::wstring g_fireCls, g_fireKey;
SG::Verdict OnFirePre(const SG::Call& c) {
    g_fireOwner = nullptr;
    void* const owner = c.object ? R::OuterOf(c.object) : nullptr;
    if (Hosting() && Named(owner, g_fireCls, g_fireKey)) g_fireOwner = owner;
    return SG::Verdict::Run;
}
void OnFirePost(const SG::Call& /*c*/) {
    void* const owner = g_fireOwner;
    g_fireOwner = nullptr;
    if (owner && !R::IsLive(owner)) Broke(g_fireCls, g_fireKey);
}

}  // namespace

void Install(N::Session* session) {
    g_session = session;
    if (g_installed) return;
    g_installed = SG::WatchName(kRowBroken, kTag, nullptr, &OnBrokenPost) &&
                  SG::WatchName(kRowFire, kTag, &OnFirePre, &OnFirePost);
    if (!g_installed) UE_LOGE("child_prop_break: a watch did not register -- a host break leaves the child prop on the clients");
    if (Off()) UE_LOGI("child_prop_break: red arm -- the host tells no one");
}

bool AskHit(void* prop, float damage, const ue_wrap::FVector& hitLoc) {
    if (Off() || !g_session || !g_session->connected() || g_session->role() != N::Role::Client) return false;
    if (!prop || !ue_wrap::prop::IsDescendantOfProp(prop)) return false;
    const std::wstring key = coop::element::PortableWireKey(prop);
    const std::wstring cls = R::ClassNameOf(prop);
    if (key.empty() || cls.size() > 31 || !std::isfinite(damage)) return false;
    N::ChildPropHitAskPayload p{};
    N::WireKeyFromString(cls, p.cls);
    N::WireKeyFromString(key, p.key);
    p.damage = damage;
    p.hitLoc[0] = hitLoc.X; p.hitLoc[1] = hitLoc.Y; p.hitLoc[2] = hitLoc.Z;
    g_session->SendReliable(N::ReliableKind::ChildPropHitAsk, &p, sizeof(p));
    UE_LOGI("child_prop_break: client: a swing at %ls %ls asked of the host (%.1f)", cls.c_str(), key.c_str(), damage);
    return true;
}

void OnHitAsk(int senderSlot, const N::ChildPropHitAskPayload& p) {
    if (!g_session || g_session->role() != N::Role::Host || senderSlot < 1 || senderSlot >= coop::players::kMaxPeers) return;
    // No tick of its own: the window closes at the next ask, or is summed at the session's end.
    const auto tnow = N::RefusalTally::Clock::now();
    g_refusals.Flush(tnow);
    const uint8_t from = static_cast<uint8_t>(senderSlot);
    if (!g_hitBucket[senderSlot].Take(kHitBudget, ::GetTickCount64())) return g_refusals.Note(from, "past the slot's budget", tnow);
    const std::wstring cls = N::StringFromWireKey(p.cls);
    const std::wstring key = N::StringFromWireKey(p.key);
    const ue_wrap::FVector hit{p.hitLoc[0], p.hitLoc[1], p.hitLoc[2]};
    if (!std::isfinite(p.damage) || p.damage <= 0.f || !std::isfinite(hit.X) || !std::isfinite(hit.Y) || !std::isfinite(hit.Z)) {
        return g_refusals.Note(from, "bad numbers", tnow);
    }
    void* const prop = key.rfind(L"mv_", 0) == 0 ? FindChild(cls, key) : nullptr;
    if (!prop) {
        return g_refusals.Note(from, "no such prop here", tnow);
    }
    coop::RemotePlayer& rp = coop::puppet_drive::Puppet(static_cast<uint8_t>(senderSlot));
    ue_wrap::FVector eye{};
    if (!rp.valid() || !rp.HasPose() || !rp.TryGetEyePosition(eye)) {
        return g_refusals.Note(from, "no eye", tnow);
    }
    float damage = 0.f;
    const char* why = nullptr;
    if (!coop::hit_judge::JudgeHit(senderSlot, eye, rp.GetLatestAimDirection(), hit, prop, &coop::hit_judge::NearOrigin, p.damage,
                                     damage, why)) {
        return g_refusals.Note(from, why ? why : "the hit judge refused", tnow);
    }
    ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(prop), L"addDamage"));
    const bool ran = f.valid() && f.Set<float>(L"damage", damage) && ue_wrap::Call(prop, f);
    UE_LOGI("child_prop_break: host: slot %d's swing at %ls %ls landed (%.1f, ran=%d)", senderSlot, cls.c_str(), key.c_str(),
            damage, ran ? 1 : 0);
}

void OnBreak(const N::ChildPropBreakPayload& p) {
    const std::wstring cls = N::StringFromWireKey(p.cls);
    const std::wstring key = N::StringFromWireKey(p.key);
    if (cls.empty() || key.rfind(L"mv_", 0) != 0) {
        UE_LOGW("child_prop_break: client: a break with no class or no portable key -- dropped");
        return;
    }
    // A one-off walk of that class's live actors, at the break the host announced.
    if (void* o = FindChild(cls, key)) {
        E::DestroyActor(o);
        UE_LOGI("child_prop_break: client: %ls %ls gone, the host's break", cls.c_str(), key.c_str());
        return;
    }
    UE_LOGI("child_prop_break: client: no %ls %ls here (already gone)", cls.c_str(), key.c_str());
}

void OnPeerWorldReady(uint8_t slot) {
    if (Off() || !g_session || g_session->role() != N::Role::Host) return;
    for (const auto& b : g_broken) Send(b.first, b.second, slot);
    if (!g_broken.empty())
        UE_LOGI("child_prop_break: host: slot %u told of %zu broken child prop(s)", static_cast<unsigned>(slot), g_broken.size());
}

void OnDisconnect() {
    g_broken.clear();
    for (auto& b : g_hitBucket) b.Reset();
    g_refusals.Flush(N::RefusalTally::Clock::now() + N::RefusalTally::kWindow);
    g_refusals.Clear();
}

}  // namespace coop::child_prop_break
