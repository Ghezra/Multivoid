// coop/props/doll_sync.cpp -- see coop/props/doll_sync.h.

#include "coop/props/doll_sync.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/element/death_seam.h"
#include "coop/element/intent_authority.h"
#include "coop/net/intent_bucket.h"
#include "coop/net/net_clock.h"
#include "coop/net/protocol.h"
#include "coop/net/refusal_tally.h"
#include "coop/net/session.h"
#include "coop/net/wire_key_util.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"
#include "coop/player/roster_ledger.h"
#include "coop/props/prop_synth_key.h"
#include "coop/requester_feedback/refusal_line.h"
#include "l10n/l10n.h"
#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/class_resolve.h"
#include "ue_wrap/facts/function_row.h"
#include "ue_wrap/core/fname_utils.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_component.h"
#include "ue_wrap/engine/engine_mainplayer.h"
#include "ue_wrap/engine/engine_pawn.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <unordered_map>
#include <vector>
#include <windows.h>

namespace coop::doll_sync {
namespace {

namespace R  = ue_wrap::reflection;
namespace E  = ue_wrap::engine;
namespace N  = coop::net;
namespace SG = ue_wrap::script_gate;
namespace OI = ue_wrap::object_index;

// The grab's start and end (the player's own functions), and what moves a doll no hand holds: a blast, a step.
UE_FACT_FN(kRowPickup, "doll_sync", L"mainPlayer_C", L"pickupObject", Declared);
UE_FACT_FN(kRowDrop, "doll_sync", L"mainPlayer_C", L"dropGrabObject", Declared);
UE_FACT_FN(kRowBlast, "doll_sync", L"ragdoll_C", L"reachedByExplosion", Declared);
UE_FACT_FN(kRowStep, "doll_sync", L"ragdoll_C", L"steppedOn", Declared);
constexpr int kTag = 0x444f4c4c;  // 'DOLL'

// The ragdolls: ragdoll_C and its kinds (corpses, body bags, the Ariral legs, the mattress, the Duende bodies, the bunny
// doll), but the player's own (playerRagdoll_C, its own lane's) and the bone-save test.
constexpr const wchar_t* kRagdoll = L"ragdoll_C";
bool Excluded(void* cls) {
    const std::wstring n = R::ToString(R::NameOf(cls));
    return n.rfind(L"playerRagdoll", 0) == 0 || n.rfind(L"ragdoll_boneTransformSaveTest", 0) == 0;
}
bool IsRagdollClass(void* cls) {
    void* const base = OI::ClassByName(kRagdoll);
    int hops = 0;
    for (void* c = cls; base && c && hops < 16; c = R::SuperStructOf(c), ++hops)
        if (c == base) return !Excluded(cls);
    return false;
}
constexpr uint8_t kHeld = 1, kGone = 2;
// A moving doll's place goes out ten times a second at most. A body falls with no event for each step, so a doll set moving
// (its birth, a drag, a blast, a step, a client's drag) is read at this rate until it has stood still for kRestMs.
constexpr uint64_t kSendMs = 100;
constexpr uint64_t kRestMs = 1500;
constexpr float kStrayCm = 30.f;           // CLIENT: a copy this far from the host's place is put there
constexpr float kReachCm = 600.f;          // HOST: a dragging client's body within this of the doll

coop::net::Session* g_session = nullptr;
uint64_t g_next = 0;
bool g_listening = false, g_endHeard = false, g_watched = false, g_seeded = false;

bool IsHost() { return g_session && g_session->role() == N::Role::Host; }
bool IsClient() { return g_session && g_session->role() == N::Role::Client; }
bool SendOff() {
    static const bool off = coop::config::ResolveFlag(coop::config_registry::rows::doll_send_off);
    return off;
}

struct Doll {
    ue_wrap::CachedObjRef obj;
    ue_wrap::FVector   at{};    // HOST: its last sent place
    ue_wrap::FRotator  rot{};
    bool               sent = false;
    bool               moving = false;  // HOST: read each kSendMs until it rests
    uint64_t           still = 0;       // HOST: when it last moved
};
std::unordered_map<std::wstring, Doll> g_dolls;   // by save key: HOST every doll; CLIENT the copies it has looked up
std::unordered_map<std::wstring, int> g_heldBy;   // HOST: a doll a client drags now, by key
// HOST: a dragger's poses at its send pace (10 a second) with slack; a doll another client drags is refused.
constexpr N::IntentBudget kBudget{20.0f, 15.0f};
coop::roster_ledger::PerSlotState<N::IntentBucket> g_bucket;
N::RefusalTally g_refusals{"doll_sync"};
std::vector<std::pair<void*, R::SlotId>> g_born;    // dolls the object index announced, keyed at the next tick
ue_wrap::CachedObjRef g_hostHeld;                  // HOST: the doll the host's own player drags
std::wstring g_dragging;                          // CLIENT: the doll this player drags
ue_wrap::CachedObjRef g_dragObj;

// A ragdoll keeps its save key in its own `key` (an FName), which the prop key reader does not know. A doll with none (a
// new one) takes a random key, which its save keeps.
R::FName* KeyField(void* doll) {
    const int32_t off = doll ? R::FindPropertyOffset(R::ClassOf(doll), L"key") : -1;
    return off >= 0 ? reinterpret_cast<R::FName*>(static_cast<char*>(doll) + off) : nullptr;
}
// The ragdoll's own setKey is empty, so the field is written.
bool SetKey(void* doll, const std::wstring& key) {
    R::FName* const f = KeyField(doll);
    const R::FName name = ue_wrap::fname_utils::StringToFName(key);
    if (!f || name.ComparisonIndex == 0) return false;
    *f = name;
    return true;
}
std::wstring KeyOf(void* doll, bool mint) {
    const R::FName* const f = KeyField(doll);
    std::wstring k = f ? R::ToString(*f) : std::wstring{};
    if ((k.empty() || k == L"None") && mint && SetKey(doll, coop::prop_synth_key::RandomKeyString())) {
        k = f ? R::ToString(*f) : std::wstring{};
        UE_LOGI("doll_sync: HOST a doll with no key took '%ls'", k.c_str());
    }
    return k.empty() || k == L"None" || k.size() >= sizeof(N::WireKey::data) ? std::wstring{} : k;
}
// A ragdoll's place is its simulating skeletal mesh's: its actor stays where it was made while the body falls.
void* MeshOf(void* doll) {
    const int32_t off = doll ? R::FindPropertyOffset(R::ClassOf(doll), L"skeletalMesh") : -1;
    void* const m = off >= 0 ? *reinterpret_cast<void* const*>(static_cast<const char*>(doll) + off) : nullptr;
    return m && R::IsLive(m) ? m : nullptr;
}
bool ReadPlace(void* doll, ue_wrap::FVector& at, ue_wrap::FRotator& rot) {
    void* const m = MeshOf(doll);
    return m && ue_wrap::engine::TryGetComponentLocation(m, at) && E::TryGetComponentWorldRotation(m, rot);
}
bool Teleport(void* doll, const ue_wrap::FVector& at, const ue_wrap::FRotator& rot) {
    void* const m = MeshOf(doll);
    static void* s_fn = nullptr;
    if (!s_fn)
        if (void* const sc = R::FindClass(L"SceneComponent")) s_fn = R::FindFunction(sc, L"K2_SetWorldLocationAndRotation");
    ue_wrap::ParamFrame f(s_fn);
    return m && f.valid() && f.Set<ue_wrap::FVector>(L"NewLocation", at) && f.Set<ue_wrap::FRotator>(L"NewRotation", rot) &&
           f.Set<bool>(L"bSweep", false) && f.Set<bool>(L"bTeleport", true) && ue_wrap::Call(m, f);
}

bool Usable(void* o) { return o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") && !Excluded(R::ClassOf(o)); }
// Every doll standing now: the seed at a session's start, and a key no entry holds yet (a client's copy it has not met).
std::vector<std::pair<void*, R::SlotId>> Walk() {
    std::vector<std::pair<void*, R::SlotId>> out;
    void* const base = OI::IsSeeded() ? OI::ClassByName(kRagdoll) : nullptr;
    if (base)
        OI::ForEachInstanceOfKind(
            base, [](void* ctx, void* o, int32_t) { static_cast<std::vector<std::pair<void*, R::SlotId>>*>(ctx)->push_back({o, R::SlotOf(o)}); },
            &out);
    out.erase(std::remove_if(out.begin(), out.end(), [](const auto& d) { return !Usable(d.first); }), out.end());
    return out;
}
Doll* Find(const std::wstring& key) {
    auto it = g_dolls.find(key);
    if (it != g_dolls.end() && it->second.obj.Alive()) return &it->second;
    for (const auto& [o, i] : Walk())
        if (KeyOf(o, false) == key) {
            Doll& d = g_dolls[key];
            d.obj.Set(o);
            return &d;
        }
    if (it != g_dolls.end() && IsClient()) g_dolls.erase(it);
    return nullptr;
}
Doll* ByObject(void* o) {
    for (auto& [k, d] : g_dolls)
        if (d.obj.Is(o)) return &d;
    return nullptr;
}
void SetMoving(Doll& d) {
    if (!d.moving) d.still = ::GetTickCount64();
    d.moving = true;
}
// A move worth a message: kMoveCm or kTurnDeg past the last sent. A client corrects its copy only past kStrayCm, so a body's
// settling twitch (a centimetre at a time, for seconds) is no message, and a rest still lands within kStrayCm.
constexpr float kMoveCm = 10.f, kTurnDeg = 5.f;
static_assert(kMoveCm < kStrayCm, "a move the host does not send must stay inside the client's correction");
bool Moved(const Doll& s, const ue_wrap::FVector& at, const ue_wrap::FRotator& rot) {
    const float dx = at.X - s.at.X, dy = at.Y - s.at.Y, dz = at.Z - s.at.Z;
    return dx * dx + dy * dy + dz * dz > kMoveCm * kMoveCm || std::fabs(rot.Yaw - s.rot.Yaw) > kTurnDeg ||
           std::fabs(rot.Pitch - s.rot.Pitch) > kTurnDeg || std::fabs(rot.Roll - s.rot.Roll) > kTurnDeg;
}
N::DollPosePayload Make(const std::wstring& key, const ue_wrap::FVector& at, const ue_wrap::FRotator& rot, uint8_t flags,
                        void* doll = nullptr) {
    N::DollPosePayload p{};
    N::WireKeyFromString(key, p.key);
    if (doll) {
        const std::wstring cls = R::ToString(R::NameOf(R::ClassOf(doll)));
        for (wchar_t ch : cls)
            if (p.cls.len < sizeof(p.cls.data)) p.cls.data[p.cls.len++] = static_cast<char>(ch);
    }
    p.x = at.X;
    p.y = at.Y;
    p.z = at.Z;
    p.pitch = rot.Pitch;
    p.yaw = rot.Yaw;
    p.roll = rot.Roll;
    p.flags = flags;
    return p;
}
// The actor goes with its body, so nothing of the doll's own pulls the body back to where the actor stood.
void Place(void* doll, const N::DollPosePayload& p) {
    E::SetActorLocation(doll, ue_wrap::FVector{p.x, p.y, p.z});
    Teleport(doll, ue_wrap::FVector{p.x, p.y, p.z}, ue_wrap::FRotator{p.pitch, p.yaw, p.roll});
}

// HOST: a doll it has not met yet, keyed now (a new one mints its key) and set moving, so its place goes out.
void Track(void* o, R::SlotId index) {
    if (!R::IsLiveAt(o, index) || !Usable(o)) return;
    const std::wstring key = KeyOf(o, true);
    if (key.empty()) return;
    Doll& d = g_dolls[key];
    if (d.obj.Is(o)) return;
    d.obj.Set(o);
    d.sent = false;
    SetMoving(d);
}

// The object index's births, on either role: only queued here (a callback may not read far or make objects).
void OnCreated(void*, void* obj, void* cls, int32_t /*index*/) {
    if (g_session && g_session->connected() && cls && IsRagdollClass(cls)) g_born.push_back({obj, R::SlotOf(obj)});
}
// HOST: a doll's end goes to every client. One whose level was streamed out is only forgotten: its birth comes again.
void OnEnd(const coop::element::death_seam::ActorEnd& e) {
    if (!IsHost()) return;
    for (auto it = g_dolls.begin(); it != g_dolls.end(); ++it) {
        if (it->second.obj.Raw() != e.actor || !(it->second.obj.Slot() == e.slot)) continue;
        if (!e.streamedOut && it->second.sent && !SendOff()) {
            const N::DollPosePayload p = Make(it->first, {}, {}, kGone);
            g_session->SendReliable(N::ReliableKind::DollPose, &p, sizeof(p));
            UE_LOGI("doll_sync: HOST doll '%ls' ended -- told every client", it->first.c_str());
        }
        g_heldBy.erase(it->first);
        if (g_hostHeld.Raw() == e.actor) g_hostHeld.Reset();
        g_dolls.erase(it);
        return;
    }
}

void* LocalGrab(const SG::Call& c) {
    if (!c.object || c.object != coop::players::Registry::Get().Local()) return nullptr;
    E::MainPlayerGrabState gs{};
    void* const held = E::ReadMainPlayerGrabState(c.object, gs) ? gs.grabbingActor : nullptr;
    return held && R::IsLive(held) && IsRagdollClass(R::ClassOf(held)) ? held : nullptr;
}
// The local player took a doll: the host streams its own doll while it holds it; a client drives its copy and sends it.
void OnPickupPost(const SG::Call& c) {
    void* const held = LocalGrab(c);
    if (!held) return;
    if (IsHost()) {
        Track(held, R::SlotOf(held));
        if (Doll* d = ByObject(held)) SetMoving(*d);
        g_hostHeld.Set(held);
    } else if (IsClient()) {
        g_dragging = KeyOf(held, false);
        g_dragObj.Set(g_dragging.empty() ? nullptr : held);
        if (!g_dragging.empty()) UE_LOGI("doll_sync: CLIENT drags doll '%ls' -- its place to the host", g_dragging.c_str());
    }
}
// Its let-go, before the grab is cleared: a client's last place goes with flags 0; the host's doll falls on, still read.
SG::Verdict OnDropPre(const SG::Call& c) {
    if (!c.object || c.object != coop::players::Registry::Get().Local()) return SG::Verdict::Run;
    if (IsHost() && g_hostHeld.Raw()) {
        if (Doll* d = ByObject(g_hostHeld.Raw())) SetMoving(*d);
        g_hostHeld.Reset();
    } else if (IsClient() && !g_dragging.empty()) {
        ue_wrap::FVector at{};
        ue_wrap::FRotator rot{};
        void* const doll = g_dragObj.Get();
        if (doll && ReadPlace(doll, at, rot) && !SendOff()) {
            const N::DollPosePayload p = Make(g_dragging, at, rot, 0, doll);
            g_session->SendReliable(N::ReliableKind::DollPose, &p, sizeof(p));
        }
        UE_LOGI("doll_sync: CLIENT let go of doll '%ls'", g_dragging.c_str());
        g_dragging.clear();
        g_dragObj.Reset();
    }
    return SG::Verdict::Run;
}
// A blast or a step moves the host's doll with no hand on it.
void OnKnockPost(const SG::Call& c) {
    if (!IsHost() || !c.object) return;
    if (Doll* d = ByObject(c.object)) SetMoving(*d);
}

void Arm() {
    if (!g_listening) g_listening = OI::AddListener({nullptr, &OnCreated, nullptr});
    if (!g_endHeard) g_endHeard = coop::element::death_seam::Install() && coop::element::death_seam::SubscribeClass(kRagdoll, &OnEnd);
    if (!g_watched)
        g_watched = SG::WatchName(kRowPickup, kTag, nullptr, &OnPickupPost) && SG::WatchName(kRowDrop, kTag, &OnDropPre, nullptr) &&
                    SG::WatchName(kRowBlast, kTag, nullptr, &OnKnockPost) && SG::WatchName(kRowStep, kTag, nullptr, &OnKnockPost);
}

void HostTick(uint64_t now) {
    if (!g_seeded && OI::IsSeeded()) {
        for (const auto& [o, i] : Walk()) Track(o, i);
        g_seeded = true;
    }
    for (const auto& [o, i] : g_born) Track(o, i);
    g_born.clear();
    for (auto& [key, d] : g_dolls) {
        if (!d.moving) continue;
        ue_wrap::FVector at{};
        ue_wrap::FRotator rot{};
        void* const doll = d.obj.Get();
        if (!doll || !ReadPlace(doll, at, rot)) continue;
        if (d.sent && !Moved(d, at, rot)) {
            if (g_hostHeld.Is(doll) || g_heldBy.count(key) || now - d.still < kRestMs) continue;
            // At rest: its place once more, for a copy that slid on by itself after the last move it was told of.
            d.moving = false;
            if (SendOff()) continue;
            const N::DollPosePayload last = Make(key, at, rot, 0, doll);
            g_session->SendReliable(N::ReliableKind::DollPose, &last, sizeof(last));
            continue;
        }
        d.still = now;
        if (SendOff()) continue;
        const N::DollPosePayload p = Make(key, at, rot, 0, doll);
        if (g_session->SendReliable(N::ReliableKind::DollPose, &p, sizeof(p))) {
            if (!d.sent)
                UE_LOGI("doll_sync: HOST %ls '%ls' at (%.0f, %.0f, %.0f) -- sent to every client", R::ClassNameOf(doll).c_str(),
                        key.c_str(), at.X, at.Y, at.Z);
            d.at = at;
            d.rot = rot;
            d.sent = true;
        }
    }
}

// CLIENT: the doll this player drags, its place to the host while it holds it.
void ClientTick() {
    g_born.clear();
    if (g_dragging.empty() || SendOff()) return;
    ue_wrap::FVector at{};
    ue_wrap::FRotator rot{};
    void* const doll = g_dragObj.Get();
    if (!doll || !ReadPlace(doll, at, rot)) return;
    const N::DollPosePayload p = Make(g_dragging, at, rot, kHeld, doll);
    g_session->SendReliable(N::ReliableKind::DollPose, &p, sizeof(p));
}

}  // namespace

void Install(coop::net::Session* session) { g_session = session; }

void Tick(coop::net::Session& session) {
    g_refusals.Flush(N::RefusalTally::Clock::now());
    if (!session.connected()) return;
    Arm();
    const uint64_t now = ::GetTickCount64();
    if (now < g_next) return;
    g_next = now + kSendMs;
    if (IsHost()) HostTick(now);
    else if (IsClient()) ClientTick();
}

void OnPose(const N::DollPosePayload& p, int senderSlot) {
    const std::wstring key = N::StringFromWireKey(p.key);
    if (key.empty()) return;
    const float v[] = {p.x, p.y, p.z, p.pitch, p.yaw, p.roll};
    for (float x : v)
        if (!std::isfinite(x) || std::fabs(x) > N::kMaxCoord) return;
    if (IsHost()) {
        // A client's drag: within reach of its body, onto the host's doll, which the host then reads and sends on.
        if (senderSlot <= 0 || senderSlot >= static_cast<int>(N::kMaxPeers) || (p.flags & kGone)) return;
        const uint8_t slot = static_cast<uint8_t>(senderSlot);
        Doll* const d = Find(key);
        const ue_wrap::FVector at{p.x, p.y, p.z};
        const auto held = g_heldBy.find(key);
        const char* why = nullptr;
        const char* line = nullptr;   // told to a player whose drag another holds or that is too far
        if (!d) why = "no such doll";
        else if (coop::players::Registry::Get().LifeOf(slot) == coop::players::PuppetLife::Dead) why = "the sender is dead";
        else if (held != g_heldBy.end() && held->second != senderSlot) why = "another player drags it", line = l10n::T("Another player is using that item.");
        else if (!coop::element::IntentTarget::ForClientIntent(*g_session, slot, kReachCm).AuthorizeSegment(at, at))
            why = "out of the sender's reach", line = l10n::T("That item is too far away.");
        else if (!g_bucket[slot].Take(kBudget, N::NowMs())) why = "past the slot's budget";
        if (why) {
            g_refusals.Note(slot, why, N::RefusalTally::Clock::now());
            return coop::refusal_line::Tell(*g_session, slot, line);
        }
        if (p.flags & kHeld) {
            if (!g_heldBy.count(key)) UE_LOGI("doll_sync: HOST slot %d drags doll '%ls'", senderSlot, key.c_str());
            g_heldBy[key] = senderSlot;
        } else {
            g_heldBy.erase(key);
        }
        Place(d->obj.Raw(), p);
        SetMoving(*d);
        return;
    }
    if (!IsClient() || senderSlot != 0) return;
    Doll* const d = Find(key);
    if (p.flags & kGone) {
        if (d) E::DestroyActor(d->obj.Raw());
        g_dolls.erase(key);
        return;
    }
    if (key == g_dragging) return;   // this player drives the doll it drags
    if (!d) {
        // The ragdoll's class loads here if this peer has none yet (a joiner with no corpse of its own); it must be one.
        namespace CR = ue_wrap::class_resolve;
        const std::wstring cls(p.cls.data, p.cls.data + (p.cls.len < sizeof(p.cls.data) ? p.cls.len : sizeof(p.cls.data)));
        const CR::Resolved r = CR::ResolveClass(cls.c_str(), CR::AnyFamily(), CR::Load::Immediate);
        if (r.state != CR::ClassState::Found || !r.cls || !IsRagdollClass(r.cls)) {
            UE_LOGW("doll_sync: CLIENT the host's '%ls' is no ragdoll class here ('%ls') -- not made", key.c_str(), cls.c_str());
            return;
        }
        const ue_wrap::FVector at{p.x, p.y, p.z};
        const ue_wrap::FRotator rot{p.pitch, p.yaw, p.roll};
        void* const made = E::BeginDeferredSpawn(r.cls, at, rot);
        if (!made || !E::FinishDeferredSpawn(made, at, rot)) {
            UE_LOGW("doll_sync: CLIENT could not make the host's doll '%ls'", key.c_str());
            return;
        }
        const bool keyed = SetKey(made, key);
        g_dolls[key].obj.Set(made);
        UE_LOGI("doll_sync: CLIENT made the host's %ls '%ls' (keyed=%d)", cls.c_str(), key.c_str(), keyed ? 1 : 0);
        return;
    }
    ue_wrap::FVector at{};
    ue_wrap::FRotator rot{};
    ReadPlace(d->obj.Raw(), at, rot);
    const float dx = p.x - at.X, dy = p.y - at.Y, dz = p.z - at.Z;
    if (dx * dx + dy * dy + dz * dz > kStrayCm * kStrayCm) {
        Place(d->obj.Raw(), p);
        static int s_said = 0;
        if (++s_said <= 6) UE_LOGI("doll_sync: CLIENT doll '%ls' put at the host's place (%.0f cm off)", key.c_str(), std::sqrt(dx * dx + dy * dy + dz * dz));
    }
}

void SendJoin(int slot) {
    if (!IsHost()) return;
    int sent = 0;
    for (const auto& [o, i] : Walk()) {
        const std::wstring key = KeyOf(o, true);
        ue_wrap::FVector at{};
        ue_wrap::FRotator rot{};
        if (key.empty() || !ReadPlace(o, at, rot)) continue;
        const N::DollPosePayload p = Make(key, at, rot, 0, o);
        if (g_session->SendReliableToSlot(slot, N::ReliableKind::DollPose, &p, sizeof(p))) ++sent;
    }
    if (sent) UE_LOGI("doll_sync: %d doll(s) sent to joiner slot %d", sent, slot);
}

void OnDisconnect() {
    for (int i = 0; i < g_bucket.size(); ++i) g_bucket[i].Reset();
    g_refusals.Clear();
    g_dolls.clear();
    g_heldBy.clear();
    g_born.clear();
    g_dragging.clear();
    g_dragObj.Reset();
    g_hostHeld.Reset();
    g_seeded = false;
    g_next = 0;
}

}  // namespace coop::doll_sync
