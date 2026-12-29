// coop/props/velocity_stick.cpp -- see coop/props/velocity_stick.h.

#include "coop/props/velocity_stick.h"

#include "prop_drive_rows.h"  // FindByEid: whose row drives the prop on the host
#include "coop/config/config.h"
#include "coop/element/element.h"
#include "coop/element/registry.h"
#include "coop/element/intent_authority.h"
#include "coop/net/intent_bucket.h"
#include "coop/net/net_clock.h"
#include "coop/net/protocol.h"
#include "coop/net/refusal_tally.h"
#include "coop/net/session.h"
#include "coop/net/wire_key_util.h"
#include "coop/player/roster_ledger.h"
#include "coop/props/prop_key_index.h"
#include "coop/props/prop_sound.h"
#include "coop/props/prop_syncer.h"
#include "coop/props/remote_prop.h"
#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/core/object_map.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/actors/prop.h"
#include "ue_wrap/actors/prop_events.h"
#include "ue_wrap/actors/prop_flags.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_attach.h"
#include "ue_wrap/engine/engine_audio.h"
#include "ue_wrap/facts/function_row.h"

#include <cmath>
#include <cstring>
#include <string>

namespace coop::velocity_stick {
namespace {

namespace N  = coop::net;
// HOST: a driver's stick asks at a throw's pace. No tick of its own: flushed at each ask.
constexpr N::IntentBudget kBudget{4.0f, 2.0f};
coop::roster_ledger::PerSlotState<N::IntentBucket> g_bucket;
N::RefusalTally g_refusals{"velocity_stick"};
namespace R  = ue_wrap::reflection;
namespace E  = ue_wrap::engine;
namespace SG = ue_wrap::script_gate;

UE_FACT_FN(kRowHit, "velocity_stick", L"velocityStuck_C", L"Hit", Declared);
UE_FACT_FN(kRowUber, "velocity_stick", L"velocityStuck_C", L"ExecuteUbergraph_velocityStuck", Declared);
UE_FACT_FN(kRowAwake, "velocity_stick", L"prop_C", L"awakeUnfreeze", Declared);
constexpr int kTag = 0x56535431;   // 'VST1'

// A client's stick lies this near the host's copy of the prop: a thrown blade the client runs is ahead of the host's
// copy by its rows' delay at most (a 15 m/s throw at 200 ms is 300 cm).
constexpr float kAskNearCm = 600.f;

N::Session* g_session = nullptr;
bool g_installed = false;
bool g_applying = false;                  // our own apply runs the game's verbs: their watches pass it through
ue_wrap::ObjectMap<bool> g_stuck;         // props stuck by velocityStuck, as this peer last saw or made them
// Components whose Hit ran here and has not committed yet: only their ubergraph's frozen prop is a stick made here. A
// prop loaded stuck from the save is frozen too (measured: the host told nine sticks at load, a client asked of them).
ue_wrap::ObjectMap<bool> g_hitRan;
ue_wrap::CachedObjRef g_stickCue;               // the component's stick_cue, found once

bool IsHost() { return g_session && g_session->role() == N::Role::Host; }

// The component's prop (its `prop` field, set by its Init from the owner) and the actor it struck (`oac`).
void* ObjectField(void* obj, const wchar_t* name) {
    if (!obj) return nullptr;
    const int32_t off = R::FindPropertyOffset(R::ClassOf(obj), name);
    if (off < 0) return nullptr;
    void* const v = *reinterpret_cast<void**>(static_cast<uint8_t*>(obj) + off);
    return v && R::IsLive(v) ? v : nullptr;
}

void* StickCue() {
    if (void* const held = g_stickCue.Get()) return held;
    g_stickCue.Reset();
    for (void* o : ue_wrap::object_index::InstancesOf(L"SoundCue"))
        if (o && R::IsLive(o) && R::ToString(R::NameOf(o)) == L"stick_cue") { g_stickCue.Set(o); break; }
    return g_stickCue.Get();
}

N::VelocityStickPayload Build(void* prop, bool stuck, void* struck) {
    N::VelocityStickPayload p{};
    N::WireKeyFromString(ue_wrap::prop::GetInteractableKeyString(prop), p.key);
    const coop::element::ElementId e = coop::element::Registry::Get().EidForActor(prop);
    p.eid = e == coop::element::kInvalidId ? 0u : static_cast<uint32_t>(e);
    p.stuck = stuck ? 1 : 0;
    ue_wrap::FVector at{};
    ue_wrap::FRotator rot{};
    E::TryGetActorLocation(prop, at);
    E::TryGetActorRotation(prop, rot);
    p.x = at.X; p.y = at.Y; p.z = at.Z;
    p.pitch = rot.Pitch; p.yaw = rot.Yaw; p.roll = rot.Roll;
    if (struck && ue_wrap::prop::IsDescendantOfProp(struck)) {
        const std::wstring k = ue_wrap::prop::GetInteractableKeyString(struck);
        if (!k.empty() && k != L"None") N::WireKeyFromString(k, p.struckKey);
    }
    return p;
}

void* Resolve(const N::WireKey& key, uint32_t eid) {
    const std::wstring k = N::StringFromWireKey(key);
    void* a = k.empty() ? nullptr : coop::prop_key_index::Find(k);
    if (!a && eid) a = coop::remote_prop::ResolveLiveActorByEid(eid);
    return a;
}

// Makes this copy's stick the payload's: frozen at its pose, hung from the struck prop's copy, stick_cue played. An
// unstick runs the prop's own awakeUnfreeze (frozen and sleep off, detached, init).
void Apply(void* prop, const N::VelocityStickPayload& p) {
    g_applying = true;
    if (p.stuck) {
        E::SetActorLocation(prop, ue_wrap::FVector{p.x, p.y, p.z});
        E::SetActorRotation(prop, ue_wrap::FRotator{p.pitch, p.yaw, p.roll});
        if (!ue_wrap::prop::IsFrozen(prop))
            ue_wrap::prop::CallBaseSetPropProps(prop, ue_wrap::prop::IsStatic(prop), true, ue_wrap::prop::IsSleeping(prop));
        const std::wstring sk = N::StringFromWireKey(p.struckKey);
        if (void* const struck = sk.empty() ? nullptr : coop::prop_key_index::Find(sk))
            E::AttachActorToActorKeepWorld(prop, struck, false);
        if (void* const cue = StickCue()) E::PlaySoundAtLocation(prop, cue, ue_wrap::FVector{p.x, p.y, p.z},
                                                                 coop::prop_sound::NearFieldAttenuation());
        g_stuck.Emplace(prop, true);
    } else {
        if (ue_wrap::prop::IsFrozen(prop)) ue_wrap::prop::CallAwakeUnfreeze(prop);
        g_stuck.Erase(prop);
    }
    g_applying = false;
}

// The client that drives `prop` on the host (its throw's row, its push), 0 if the host does.
uint8_t ClientDriverOf(void* prop) {
    const coop::element::ElementId e = coop::element::Registry::Get().EidForActor(prop);
    if (e == coop::element::kInvalidId) return 0;
    const coop::prop_drive_host::Driven* const d = coop::prop_drive_host::FindByEid(static_cast<uint32_t>(e));
    return d ? d->syncer : 0;
}

// Hit's pre: on a client, a copy this client does not author never sticks itself (the host's stick comes as
// VelocityStick); on the host, a copy a client's row drives waits for that client's ask.
SG::Verdict OnHitPre(const SG::Call& c) {
    if (!g_session || g_applying) return SG::Verdict::Run;
    void* const prop = ObjectField(c.object, L"prop");
    if (!prop) return SG::Verdict::Run;
    const bool runs = IsHost() ? ClientDriverOf(prop) == 0
                               : coop::prop_syncer::AuthorsActorHere(prop) || coop::remote_prop::IsOwnedHere(prop);
    if (!runs) return SG::Verdict::Cancel;
    g_hitRan.Emplace(c.object, true);
    return SG::Verdict::Run;
}

// The ubergraph's post: the stick commits three latent frames after the Hit, and `dd` frees it, both in this body.
// A stuck prop not yet known is a stick made here; a known one no longer frozen was freed here.
void OnUberPost(const SG::Call& c) {
    if (!g_session || g_applying) return;
    void* const prop = ObjectField(c.object, L"prop");
    if (!prop) return;
    const bool frozen = ue_wrap::prop::IsFrozen(prop);
    const bool known = g_stuck.Find(prop) != nullptr;
    if (frozen == known) return;
    if (frozen && !g_hitRan.Find(c.object)) return;   // frozen, but by no Hit of this peer's: loaded stuck
    if (frozen) g_hitRan.Erase(c.object);
    void* const struck = frozen ? ObjectField(c.object, L"oac") : nullptr;
    const N::VelocityStickPayload p = Build(prop, frozen, struck);
    if (frozen) g_stuck.Emplace(prop, true);
    else g_stuck.Erase(prop);
    if (IsHost()) {
        g_session->SendReliable(N::ReliableKind::VelocityStick, &p, sizeof(p));
        UE_LOGI("[VSTICK] host: eid=%u %s at (%.0f,%.0f,%.0f)%s", p.eid, frozen ? "stuck" : "freed", p.x, p.y, p.z,
                p.struckKey.len ? " on a prop" : "");
    } else if (frozen) {
        g_session->SendReliable(N::ReliableKind::VelocityStickAsk, &p, sizeof(p));
        UE_LOGI("[VSTICK] client: eid=%u stuck here, asked of the host", p.eid);
    }
}

// awakeUnfreeze's post on the host: a grab freed a stuck prop; every copy is told.
void OnAwakePost(const SG::Call& c) {
    if (!IsHost() || g_applying || !c.object || !g_stuck.Find(c.object)) return;
    g_stuck.Erase(c.object);
    const N::VelocityStickPayload p = Build(c.object, false, nullptr);
    g_session->SendReliable(N::ReliableKind::VelocityStick, &p, sizeof(p));
    UE_LOGI("[VSTICK] host: eid=%u freed (awakeUnfreeze)", p.eid);
}

}  // namespace

void Install(N::Session* session) {
    g_session = session;
    if (g_installed) return;
    // [dev] VOTVCOOP_VSTICK_OFF=1, the red arm of the stick drill: no watch, each copy sticks on its own as before.
    static const bool off = coop::config::ReadEnv("VOTVCOOP_VSTICK_OFF") == "1";
    if (off) {
        g_installed = true;
        UE_LOGI("[VSTICK] off (VOTVCOOP_VSTICK_OFF): each copy sticks on its own");
        return;
    }
    g_installed = SG::WatchName(kRowHit, kTag, &OnHitPre, nullptr) && SG::WatchName(kRowUber, kTag, nullptr, &OnUberPost) &&
                  SG::WatchName(kRowAwake, kTag, nullptr, &OnAwakePost);
    if (!g_installed) UE_LOGW("velocity_stick: a watch did not register; a blade's stick stays each copy's own");
}

void OnStick(const N::VelocityStickPayload& p, uint8_t senderSlot, bool ask) {
    if (!g_session) return;
    void* const prop = Resolve(p.key, p.eid);
    if (!prop) return;
    const float c[6] = {p.x, p.y, p.z, p.pitch, p.yaw, p.roll};
    for (float v : c)
        if (!std::isfinite(v)) return;
    if (!ask) {   // CLIENT: the host's stick or unstick
        Apply(prop, p);
        return;
    }
    // HOST: a client's stick, taken when that client drives the prop and its stick lies near the host's copy. No reach
    // to the sender's body: a thrown prop sticks where it lands, far from its thrower.
    const auto tnow = N::RefusalTally::Clock::now();
    g_refusals.Flush(tnow);
    if (senderSlot < 1 || senderSlot >= N::kMaxPeers) return;
    ue_wrap::FVector at{};
    E::TryGetActorLocation(prop, at);
    const float dx = p.x - at.X, dy = p.y - at.Y, dz = p.z - at.Z;
    const bool drives = ClientDriverOf(prop) == senderSlot;
    const bool isNear = dx * dx + dy * dy + dz * dz <= kAskNearCm * kAskNearCm;
    const bool paced = p.stuck && drives && isNear && g_bucket[senderSlot].Take(kBudget, N::NowMs());
    if (paced && !ue_wrap::prop::IsFrozen(prop)) {
        Apply(prop, p);
        g_session->SendReliable(N::ReliableKind::VelocityStick, &p, sizeof(p), senderSlot);
        UE_LOGI("[VSTICK] host: eid=%u stuck as slot %u asked", p.eid, static_cast<unsigned>(senderSlot));
        return;
    }
    // Refused: the asker is answered with the host's own state of the prop.
    const N::VelocityStickPayload mine = Build(prop, ue_wrap::prop::IsFrozen(prop), nullptr);
    g_session->SendReliableToSlot(senderSlot, N::ReliableKind::VelocityStick, &mine, sizeof(mine));
    g_refusals.Note(senderSlot, !p.stuck ? "an unstick asked" : !drives ? "the sender does not drive it"
                                  : !isNear ? "the stick lies far from the host's copy"
                                  : !paced ? "past the slot's budget" : "the prop is frozen", tnow);
}

void OnDisconnect() {
    for (int i = 0; i < g_bucket.size(); ++i) g_bucket[i].Reset();
    g_refusals.Clear();
    g_stuck.Clear();
    g_hitRan.Clear();
    g_stickCue.Reset();
}

}  // namespace coop::velocity_stick
