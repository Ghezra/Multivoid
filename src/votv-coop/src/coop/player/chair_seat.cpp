// coop/player/chair_seat.cpp -- a player sitting on a chair, on every peer. See the header.

#include "coop/player/chair_seat.h"
#include "ue_wrap/actors/puppet.h"

#include "coop/comms/chat_feed.h"
#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/element/element.h"
#include "coop/element/intent_authority.h"
#include "coop/net/intent_bucket.h"
#include "coop/net/net_clock.h"
#include "coop/net/protocol.h"
#include "coop/net/refusal_tally.h"
#include "coop/net/session.h"
#include "coop/player/local_streams.h"
#include "coop/player/players_registry.h"
#include "coop/player/puppet_seat.h"
#include "coop/player/remote_player.h"
#include "coop/props/prop_element_tracker.h"
#include "coop/props/remote_prop.h"

#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/sdk_profile.h"
#include "ue_wrap/actors/prop_flags.h"
#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/devices/atv.h"
#include "ue_wrap/devices/atv_passenger_seat.h"
#include "ue_wrap/devices/sit_prop.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_attach.h"
#include "ue_wrap/engine/engine_mainplayer.h"
#include "ue_wrap/world/world_instances.h"

#include "coop/requester_feedback/refusal_line.h"
#include "l10n/l10n.h"

#include <cmath>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <string>
#include <unordered_set>

namespace coop::chair_seat {
namespace {

std::unordered_set<void*> g_posed;   // the puppets whose AnimBP holds the seat pose, by actor; identity alone

namespace N = coop::net;
namespace R = ue_wrap::reflection;
namespace E = ue_wrap::engine;
namespace P = ue_wrap::profile;
using ue_wrap::FRotator;
using ue_wrap::FVector;

constexpr int kSlots = coop::players::kMaxPeers;
constexpr uint32_t kNone = 0xFFFFFFFFu;
// How far a sitter's body may be from the chair it says it sat on: the game's own use reach is 2.5 m, and the stream
// lags.
constexpr float kReachCm = 500.f;
// HOST: a sender's sits at a hand's pace.
constexpr N::IntentBudget kBudget{4.0f, 2.0f};
N::IntentBucket g_bucket[N::kMaxPeers];
N::RefusalTally g_refusals{"chair_seat"};
// How far below the sitter's capsule its body goes: the seat pose draws the body that far above its actor, as the ATV
// seat measures (ue_wrap/devices/atv_passenger_seat: the body 145 cm under the sitter's capsule).
constexpr float kBodyDropCm = 145.f;
// And how far ahead of it, along the seat's facing: the seat pose draws the hips that far behind its actor (seen on the
// rig, a body 80 cm back of an office chair's seat).
constexpr float kBodyAheadCm = 80.f;
constexpr float kAimAheadCm = 80.f;  // a sitter's capsule sits this far in front of its cushion's box
constexpr float kAimUpCm = -25.f;    // and this far below it, on the cushion's own surface
// A player put at a cushion who is not seated on its prop this long after is put back where the press found him. A wait,
// not an event: the game seats a frame after the press (sit_probe's sofa), and a sit it refuses raises nothing, so the
// press's own POST cannot tell a refusal from a sit still to come.
constexpr auto kAimSitWait = std::chrono::milliseconds(1000);

N::Session* g_session = nullptr;
uint32_t g_seat[kSlots];   // HOST: the chair each slot sits on, kNone when none
uint8_t  g_seatBox[kSlots]; // HOST: which of that chair's own sit boxes
uint8_t  g_shownSeat[kSlots]; // ...and the one this peer draws that body at
uint32_t g_shown[kSlots];  // every peer: the chair each other slot's body sits on here
void* g_mySeat = nullptr;  // the chair this peer's own player sat on, as last seen; compared, never dereferenced
int g_mySeatIdx = -1;      // ...and which of its boxes, so a move between cushions is an edge too
// A player put at the cushion he aimed at: the prop and cushion the game's sit should seat him on (the edge files that
// cushion, not the one nearest his body, which on the sit's first frame is still where he stood), and for a standing
// one where he stood, to put him back if the game does not seat him.
struct AimSit {
    void* prop = nullptr;   // compared, never dereferenced
    int seat = -1;
    bool putBack = false;
    FVector from{};
    FRotator facing{};
    std::chrono::steady_clock::time_point until{};
};
AimSit g_aimSit;
uint32_t g_myEid = kNone;
// The chair this peer's player sits on, frozen here while it sits, and the flags it had: the sitter's own body would
// otherwise push its copy over where no other copy feels it. The laptop's own seat does the same (stabilizeSeat).
ue_wrap::CachedObjRef g_frozen;
bool g_frozenWasStatic = false;

void Unfreeze() {
    if (void* chair = g_frozen.Get()) ue_wrap::prop::CallSetPropProps(chair, g_frozenWasStatic, false, false, false);
    g_frozen.Reset();
}

void Freeze(void* chair) {
    Unfreeze();
    if (!chair || ue_wrap::prop::IsFrozen(chair)) return;
    g_frozenWasStatic = ue_wrap::prop::IsStatic(chair);
    if (ue_wrap::prop::CallSetPropProps(chair, g_frozenWasStatic, true, false, false)) g_frozen.Set(chair);
}

void ResetTables() {
    for (int i = 0; i < kSlots; ++i) { g_seat[i] = g_shown[i] = kNone; g_seatBox[i] = g_shownSeat[i] = 0; }
    g_mySeat = nullptr;
    g_aimSit = AimSit{};
    g_mySeatIdx = -1;
    g_myEid = kNone;
}

std::wstring KeyOf(uint32_t eid) { return std::wstring(coop::puppet_seat::kChairKeyPrefix) + std::to_wstring(eid); }

// [dev] sofa_seat_off, the sit probe's sofa red arm: a seat is the prop alone, every sitter on its first box.
bool OneSeatPerProp() {
    static const bool v = coop::config::ResolveFlag(::coop::config_registry::rows::sofa_seat_off);
    return v;
}

// Which of `prop`'s own boxes a place is: 0 under the red arm.
int SeatAt(void* prop, const FVector& where) {
    return OneSeatPerProp() ? 0 : ue_wrap::sit_prop::BoxIndexAt(prop, where);
}

uint32_t EidOf(void* chair) {
    coop::element::ElementId eid = coop::prop_element_tracker::GetPropElementIdForActor(chair);
    if (eid == coop::element::kInvalidId) eid = coop::remote_prop::ResolveMirrorEidByActor(chair);
    return eid == coop::element::kInvalidId ? kNone : static_cast<uint32_t>(eid);
}

void* ObjField(void* obj, const wchar_t* name) {
    const int32_t off = obj ? R::FindPropertyOffset(R::ClassOf(obj), name) : -1;
    return off < 0 ? nullptr : *reinterpret_cast<void**>(static_cast<uint8_t*>(obj) + off);
}

bool IsBox(void* obj) { return obj && R::ClassNameOf(obj) == L"sitBox_C"; }

// The sit box on `chair`: a sitBox_C attached to it. First down the chair's own components' attach children, where a
// child another actor owns names that actor; then, should none be found there, among every box.
void* BoxOf(void* chair) {
    void* stack[32];
    int top = 0, visited = 0;
    if (void* root = E::RootComponentOf(chair)) stack[top++] = root;
    while (top > 0 && visited++ < 64) {
        const uint8_t* comp = static_cast<const uint8_t*>(stack[--top]);
        void* const* children = *reinterpret_cast<void* const* const*>(comp + P::off::USceneComponent_AttachChildren);
        const int32_t num = *reinterpret_cast<const int32_t*>(comp + P::off::USceneComponent_AttachChildren + 8);
        if (!children || num <= 0 || num > 256) continue;
        for (int32_t i = 0; i < num; ++i) {
            void* child = children[i];
            if (!child || !R::IsLive(child)) continue;
            void* owner = R::OuterOf(child);
            if (owner == chair) { if (top < 32) stack[top++] = child; }
            else if (IsBox(owner)) return owner;
        }
    }
    static void* boxes[1024];
    const int32_t n = ue_wrap::world_instances::Find(L"sitBox_C", boxes, 1024);
    for (int32_t i = 0; i < n; ++i) {
        void* parent = nullptr;
        if (E::GetAttachParentActor(boxes[i], parent) && parent == chair) return boxes[i];
    }
    return nullptr;
}

// `v` turned by `r`, the engine's rotation matrix.
FVector Rotate(const FRotator& r, const FVector& v) {
    constexpr float kRad = 0.01745329252f;
    const float sp = std::sin(r.Pitch * kRad), cp = std::cos(r.Pitch * kRad);
    const float sy = std::sin(r.Yaw * kRad), cy = std::cos(r.Yaw * kRad);
    const float sr = std::sin(r.Roll * kRad), cr = std::cos(r.Roll * kRad);
    const FVector x{cp * cy, cp * sy, sp};
    const FVector y{sr * sp * cy - cr * sy, sr * sp * sy + cr * cy, -sr * cp};
    const FVector z{-(cr * sp * cy + sr * sy), cy * sr - cr * sp * sy, cr * cp};
    return FVector{v.X * x.X + v.Y * y.X + v.Z * z.X, v.X * x.Y + v.Y * y.Y + v.Z * z.Y, v.X * x.Z + v.Y * y.Z + v.Z * z.Z};
}

// puppet_seat's chair resolver: the chair under the key and where a body sits on it. The game's sit puts the sitter's
// capsule at the box's transform of its `sitting` component's `location`, turned as the box is.
bool ResolveChair(const std::wstring& key, uint8_t seatIndex, void*& chair, int32_t& chairIdx, FVector& loc, FRotator& rot) {
    const std::wstring digits = key.substr(std::wcslen(coop::puppet_seat::kChairKeyPrefix));
    if (digits.empty()) return false;
    chair = coop::remote_prop::ResolveLiveActorByEid(static_cast<uint32_t>(std::wcstoul(digits.c_str(), nullptr, 10)));
    // The seat the sitter took, not the prop's first box: a sofa carries one box per cushion.
    void* box = chair ? ue_wrap::sit_prop::BoxAt(chair, static_cast<int>(seatIndex)) : nullptr;
    if (!box && chair) box = BoxOf(chair);   // a one-box prop, or a seat index past its boxes
    FVector boxAt{};
    FRotator boxRot{};
    if (!box || !E::TryGetActorLocation(box, boxAt) || !E::TryGetActorRotation(box, boxRot)) {
        UE_LOGW("chair_seat: %ls resolves to no seat (chair %p, box %p)", key.c_str(), chair, box);
        return false;
    }
    FVector local{};
    if (void* comp = ObjField(box, L"sitting")) {
        const int32_t off = R::FindPropertyOffset(R::ClassOf(comp), L"location");
        if (off >= 0) std::memcpy(&local, static_cast<uint8_t*>(comp) + off, sizeof(local));
    }
    const FVector d = Rotate(boxRot, local);
    const float yaw = boxRot.Yaw * 0.01745329252f;
    loc = FVector{boxAt.X + d.X + std::cos(yaw) * kBodyAheadCm, boxAt.Y + d.Y + std::sin(yaw) * kBodyAheadCm,
                  boxAt.Z + d.Z - kBodyDropCm};
    rot = FRotator{0.f, boxRot.Yaw, 0.f};
    chairIdx = R::InternalIndexOf(chair);
    return true;
}

// Shows `slot`'s seat on this peer: its body on the chair's own box for that seat, or standing.
void Show(int slot, uint32_t eid, int seat) {
    if (slot < 0 || slot >= kSlots || slot == coop::players::Registry::Get().LocalPeerId()) return;
    if (g_shown[slot] == eid && g_shownSeat[slot] == static_cast<uint8_t>(seat)) return;
    if (g_shown[slot] != kNone) coop::puppet_seat::Clear(static_cast<uint8_t>(slot), KeyOf(g_shown[slot]), g_shownSeat[slot]);
    g_shown[slot] = eid;
    g_shownSeat[slot] = static_cast<uint8_t>(seat);
    if (eid != kNone) coop::puppet_seat::Set(static_cast<uint8_t>(slot), KeyOf(eid), static_cast<uint8_t>(seat));
}

void Send(uint8_t op, int slot, uint32_t eid, int seat, int to) {
    if (!g_session) return;
    N::ChairSeatPayload p{};
    p.eid = eid;
    p.op = op;
    p.slot = static_cast<uint8_t>(slot);
    p.seat = static_cast<uint8_t>(seat);
    if (to >= 0) g_session->SendReliableToSlot(to, N::ReliableKind::ChairSeatState, &p, sizeof(p));
    else g_session->SendReliable(N::ReliableKind::ChairSeatState, &p, sizeof(p));
}

void StandMeUp(const char* why) {
    void* me = coop::players::Registry::Get().Local();
    void* on = nullptr;
    if (!me || !E::ReadMainPlayerSittingOn(me, on) || !on || ue_wrap::atv::IsAtv(on)) return;
    const bool ran = ue_wrap::atv_passenger_seat::Unsit(me);
    UE_LOGI("chair_seat: this player is stood up (%s, ran=%d)", why, ran ? 1 : 0);
}

// HOST: files `slot`'s seat and tells every peer. A seat is a chair AND one of its own boxes, so two players share a
// sofa's cushions and only the same cushion is refused.
void File(int slot, uint32_t eid, int seat) {
    if (g_seat[slot] == eid && g_seatBox[slot] == static_cast<uint8_t>(seat)) return;
    if (g_seat[slot] != kNone) Send(N::kChairSeatStand, slot, g_seat[slot], g_seatBox[slot], -1);
    g_seat[slot] = eid;
    g_seatBox[slot] = static_cast<uint8_t>(seat);
    if (eid != kNone) Send(N::kChairSeatSit, slot, eid, seat, -1);
    Show(slot, eid, seat);
}

// HOST: a sit refused or ended by the seat taken: the seat goes and the sitter stands.
void GetUp(int slot, uint32_t eid, const char* why) {
    UE_LOGI("chair_seat: HOST slot %d off chair eid=%u (%s)", slot, eid, why);
    if (g_seat[slot] == eid) File(slot, kNone, 0);
    if (slot == coop::players::Registry::Get().LocalPeerId()) StandMeUp(why);
    else Send(N::kChairSeatGetUp, slot, eid, 0, slot);
}

// HOST: whether a player other than `slot` has `chair` in hand.
bool HeldByOther(void* chair, int slot) {
    // Any drive by another slot counts: a prop that moves under a sitter stands him up, a lift and a push alike, so a
    // carried chair never carries its sitter with it.
    if (coop::remote_prop::DrivingSlotOf(chair, slot) >= 0) return true;
    return slot != coop::players::Registry::Get().LocalPeerId() && coop::local_streams::LastHeldActor() == chair;
}

// HOST: a client's refused sit, told to it: it pressed the chair and is stood up again.
void TellRefused(int slot, const char* line) {
    if (g_session && slot > 0 && slot != coop::players::Registry::Get().LocalPeerId())
        coop::refusal_line::Tell(*g_session, static_cast<uint8_t>(slot), line);
}

// HOST: judges `slot`'s sit on chair `eid`.
void Judge(int slot, uint32_t eid, int seat) {
    void* chair = coop::remote_prop::ResolveLiveActorByEid(eid);
    if (!chair) { GetUp(slot, eid, "no such chair here"); return; }
    for (int i = 0; i < kSlots; ++i)
        if (i != slot && g_seat[i] == eid && g_seatBox[i] == static_cast<uint8_t>(seat)) {
            GetUp(slot, eid, "the seat is taken");
            TellRefused(slot, l10n::T("Another player is using that item."));
            return;
        }
    if (HeldByOther(chair, slot)) {
        GetUp(slot, eid, "the chair is in another's hand");
        TellRefused(slot, l10n::T("Another player is using that item."));
        return;
    }
    if (slot != coop::players::Registry::Get().LocalPeerId()) {
        const uint8_t s = static_cast<uint8_t>(slot);
        const char* why = nullptr;
        const bool dead = coop::players::Registry::Get().LifeOf(s) == coop::players::PuppetLife::Dead;
        if (dead) why = "the sender is dead";
        else if (!g_session || !coop::element::IntentTarget::ForClientIntent(*g_session, s, kReachCm).Authorize(chair))
            why = "out of reach";
        if (why) {
            g_refusals.Note(s, why, N::RefusalTally::Clock::now());
            GetUp(slot, eid, why);
            if (!dead) TellRefused(slot, l10n::T("That item is too far away."));
            return;
        }
    }
    UE_LOGI("chair_seat: HOST slot %d sits on chair eid=%u seat %d", slot, eid, seat);
    File(slot, eid, seat);
}

}  // namespace

// Whether a slot other than `exceptSlot` holds that seat: the host's own table on the host, the last state on a
// client (the host's word arrives as ChairSeatState).
bool SeatTaken(uint32_t eid, int seat, int exceptSlot) {
    for (int i = 0; i < kSlots; ++i)
        if (i != exceptSlot && g_seat[i] == eid && g_seatBox[i] == static_cast<uint8_t>(seat)) return true;
    return false;
}

uint32_t EidOfProp(void* prop) { return EidOf(prop); }

// A use press aimed at a sofa's own sit box: the player sits on THAT box (the game seats him on the nearest one),
// and a cushion another player holds refuses here, before the sit -- so nothing is stood up and nothing is clipped.
bool OnAimSit(void* player, void* aimed) {
    if (!player || !aimed || !R::IsLive(aimed) || !ue_wrap::sit_prop::IsSitBox(aimed)) return false;
    void* prop = ue_wrap::sit_prop::PropOfBox(aimed);
    if (!prop || ue_wrap::atv::IsAtv(prop)) return false;      // the ATV's passenger lane owns that box
    if (OneSeatPerProp() || ue_wrap::sit_prop::BoxCount(prop) < 2) return false;   // a one-seat chair: the game's own sit
    FVector at{};
    if (!E::TryGetActorLocation(aimed, at)) return false;
    const int seat = SeatAt(prop, at);
    const uint32_t eid = EidOf(prop);
    if (eid == kNone) return false;
    void* me = coop::players::Registry::Get().Local();
    if (!me) return false;
    // A press on the cushion he already sits on is the game's own stand-up: leave it. Any other press is a move,
    // and the claim decides it exactly as it decides a sit.
    void* on = nullptr;
    if (E::ReadMainPlayerSittingOn(me, on) && on && !ue_wrap::atv::IsAtv(on) && on == prop &&
        seat == g_mySeatIdx)
        return false;
    if (SeatTaken(eid, seat, coop::players::Registry::Get().LocalPeerId())) {
        coop::chat_feed::Push(std::string(l10n::T("That seat is taken.")), coop::chat_feed::Keep::Transient);
        UE_LOGI("chair_seat: seat %d of eid=%u is another's -- the press was refused before the sit", seat, eid);
        return true;   // swallow the press: no sit, so no stand-up and no clip
    }
    // Aim at a cushion, sit on it. The game seats the box nearest to the player, so he is put at the front of the
    // cushion he aimed at and the press then goes through untouched: the game's own sit does the seating, with the
    // `sitting` offset its own path applies (calling sit ourselves skips it and lands the capsule in the cushion).
    FVector boxAt{};
    FRotator boxRot{};
    if (!E::TryGetActorLocation(aimed, boxAt) || !E::TryGetActorRotation(aimed, boxRot)) return false;
    constexpr float kRad = 0.01745329252f;
    const float yaw = boxRot.Yaw * kRad;
    const FVector front{boxAt.X + std::cos(yaw) * kAimAheadCm, boxAt.Y + std::sin(yaw) * kAimAheadCm,
                        boxAt.Z + kAimUpCm};
    // He is put there outright: the seated spot overlaps the cushion, so the engine's overlap-checked teleport refuses
    // it, and the game's sit places his capsule itself. If the game then refuses the sit, Tick puts a standing player
    // back where he stood, so a refused sit leaves no one inside the sofa or a wall behind it.
    FVector from{};
    FRotator facing{};
    const bool seated = on && !ue_wrap::atv::IsAtv(on);
    if (!E::TryGetActorLocation(player, from) || !E::TryGetActorRotation(player, facing)) return false;
    if (!E::SetActorLocation(player, front)) return false;
    g_aimSit = AimSit{prop, seat, !seated, from, facing, std::chrono::steady_clock::now() + kAimSitWait};
    UE_LOGI("chair_seat: aimed seat %d of %d on eid=%u -- this player is put at the cushion (%.1f,%.1f,%.1f)", seat,
            ue_wrap::sit_prop::BoxCount(prop), eid, front.X, front.Y, front.Z);
    return false;   // the game's own sit keeps the press and seats him there
}

void Install(N::Session* session) {
    if (g_session != session) ResetTables();
    g_session = session;
    coop::puppet_seat::SetChairResolver(&ResolveChair);
}

void Tick() {
    g_refusals.Flush(N::RefusalTally::Clock::now());
    N::Session* s = g_session;
    if (!s || !s->running() || !s->connected()) return;
    const bool host = s->role() == N::Role::Host;
    const int me = coop::players::Registry::Get().LocalPeerId();

    // This peer's own sit and stand edges.
    void* local = coop::players::Registry::Get().Local();
    void* on = nullptr;
    if (local && E::ReadMainPlayerSittingOn(local, on) && on && ue_wrap::atv::IsAtv(on)) on = nullptr;
    // This peer's own seat is the prop it sits on AND the box along it: a seated player who moves to another cushion
    // keeps the same prop, so an edge keyed on the prop alone never reports it and no peer hears of the new cushion.
    int seat = g_mySeatIdx;
    if (on && g_aimSit.prop && on == g_aimSit.prop) {
        seat = g_aimSit.seat;   // the cushion the press aimed at
        g_aimSit = AimSit{};
    } else if (on && (on != g_mySeat || seat < 0)) {
        FVector here{};
        if (E::TryGetActorLocation(local, here)) seat = SeatAt(on, here);
    }
    const uint32_t eid = on ? EidOf(on) : kNone;
    if (g_aimSit.prop && std::chrono::steady_clock::now() >= g_aimSit.until) {
        if (g_aimSit.putBack) {
            const bool back = local && E::TeleportTo(local, g_aimSit.from, g_aimSit.facing);
            UE_LOGI("chair_seat: the aimed sit did not seat this player -- put back where the press found him (ran=%d)",
                    back ? 1 : 0);
        }
        g_aimSit = AimSit{};
    }
    if (on != g_mySeat || eid != g_myEid || (eid != kNone && seat != g_mySeatIdx)) {
        if (on && on != g_mySeat) Freeze(on);
        if (!on) Unfreeze();
        const uint32_t was = g_myEid;
        const int wasSeat = g_mySeatIdx;
        g_mySeat = on;
        g_myEid = eid;
        g_mySeatIdx = seat;
        if (eid != kNone) {
            if (host) {
                Judge(me, eid, seat);
            } else {
                N::ChairSeatPayload p{};
                p.eid = eid;
                p.op = N::kChairSeatSit;
                p.seat = static_cast<uint8_t>(seat);
                s->SendReliable(N::ReliableKind::ChairSeatIntent, &p, sizeof(p));
                UE_LOGI("chair_seat: this player sat on chair eid=%u seat %d -- told the host", eid, seat);
            }
        } else if (was != kNone) {
            if (host) {
                File(me, kNone, 0);
            } else {
                N::ChairSeatPayload p{};
                p.eid = was;
                p.op = N::kChairSeatStand;
                p.seat = static_cast<uint8_t>(wasSeat);
                s->SendReliable(N::ReliableKind::ChairSeatIntent, &p, sizeof(p));
                UE_LOGI("chair_seat: this player got up from chair eid=%u seat %d -- told the host", was, wasSeat);
            }
        }
    }

    // HOST: a chair another player takes in hand stands its sitter up.
    if (!host) return;
    for (int i = 0; i < kSlots; ++i) {
        if (g_seat[i] == kNone) continue;
        void* chair = coop::remote_prop::ResolveLiveActorByEid(g_seat[i]);
        if (!chair) GetUp(i, g_seat[i], "the chair is gone");
        else if (HeldByOther(chair, i)) GetUp(i, g_seat[i], "another player took the chair");
    }
}

void OnIntent(int slot, const N::ChairSeatPayload& p) {
    if (slot <= 0 || slot >= kSlots) return;
    if (p.op == N::kChairSeatSit) {
        if (!g_bucket[slot].Take(kBudget, N::NowMs())) {
            g_refusals.Note(static_cast<uint8_t>(slot), "past the slot's budget", N::RefusalTally::Clock::now());
            GetUp(slot, p.eid, "past the slot's budget");
            TellRefused(slot, l10n::T("That can't be done right now."));
            return;
        }
        Judge(slot, p.eid, p.seat);
    }
    else if (p.op == N::kChairSeatStand && g_seat[slot] == p.eid) {
        UE_LOGI("chair_seat: HOST slot %d got up from chair eid=%u", slot, p.eid);
        File(slot, kNone, 0);
    }
}

void OnState(const N::ChairSeatPayload& p) {
    if (p.slot >= kSlots) return;
    if (p.op == N::kChairSeatSit) { g_seat[p.slot] = p.eid; g_seatBox[p.slot] = p.seat; Show(p.slot, p.eid, p.seat); }
    else if (p.op == N::kChairSeatStand) {
        if (g_shown[p.slot] == p.eid) Show(p.slot, kNone, 0);
        if (g_seat[p.slot] == p.eid) { g_seat[p.slot] = kNone; g_seatBox[p.slot] = 0; }   // the claim goes too
    }
    else if (p.op == N::kChairSeatGetUp && p.slot == coop::players::Registry::Get().LocalPeerId()) {
        // The host's seat for this player is gone; the next sit edge asks again.
        g_mySeat = nullptr;
        g_mySeatIdx = -1;
        g_myEid = kNone;
        Unfreeze();
        StandMeUp("the host's word");
    }
}

void SendJoin(int slot) {
    for (int i = 0; i < kSlots; ++i)
        if (g_seat[i] != kNone && i != slot) Send(N::kChairSeatSit, i, g_seat[i], g_seatBox[i], slot);
}

void OnPeerLeft(int slot) {
    if (slot < 0 || slot >= kSlots) return;
    if (g_session && g_session->role() == N::Role::Host && g_seat[slot] != kNone) File(slot, kNone, 0);
    g_seat[slot] = kNone;   // a client's copy of the claim goes with the peer
    g_seatBox[slot] = 0;
    g_shown[slot] = kNone;  // puppet_seat::Forget drops the body's seat
}

void OnDisconnect() {
    for (N::IntentBucket& b : g_bucket) b.Reset();
    g_refusals.Clear();
    Unfreeze();
    ResetTables();
    ue_wrap::sit_prop::Forget();
}

bool PuppetPose(void* actor, bool seatOwned, bool seatedBit) {
    const bool chair = !seatOwned && seatedBit;
    const bool pose = g_posed.count(actor) != 0;
    if (seatOwned) g_posed.erase(actor);
    else if (chair != pose && ue_wrap::puppet::SetOnAtv(actor, chair)) {
        if (chair) g_posed.insert(actor);
        else g_posed.erase(actor);
    }
    return chair;
}

void ForgetPose(void* actor) { g_posed.erase(actor); }

ue_wrap::FVector SeatedBodyAt(ue_wrap::FVector at, float yawDeg) {
    constexpr float kDropCm = 145.f, kAheadCm = 80.f;
    const float yawRad = yawDeg * 0.01745329252f;
    at.X += std::cos(yawRad) * kAheadCm;
    at.Y += std::sin(yawRad) * kAheadCm;
    at.Z -= kDropCm;
    return at;
}

}  // namespace coop::chair_seat
