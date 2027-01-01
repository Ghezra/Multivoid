// One host stream, one order of completed pieces and an independent cursor per visitor.
#include "coop/player/cave_visit.h"

#include "coop/element/registry.h"
#include "coop/net/intent_bucket.h"
#include "coop/net/net_clock.h"
#include "coop/player/cave_contents.h"
#include "coop/player/cave_door.h"
#include "coop/player/cave_layout.h"
#include "coop/player/cave_stream.h"
#include "coop/player/level_visit.h"
#include "coop/player/level_visit_maps.h"
#include "coop/player/level_visit_sky.h"
#include "coop/player/level_visit_cave.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"
#include "coop/player/roster_ledger.h"
#include "coop/player/sleep_sync.h"
#include "coop/props/prop_act_host.h"
#include "coop/props/prop_snapshot.h"
#include "coop/props/remote_prop.h"
#include "coop/session/teleport_client.h"
#include "ue_wrap/core/kismet_timer.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_mainplayer.h"
#include "ue_wrap/engine/engine_pawn.h"

#include <array>
#include <cmath>
#include <cstring>

namespace coop::cave_visit {
namespace {
namespace C = cave_stream;
namespace L = cave_layout;
using K = net::ReliableKind;
using S = net::Session;
enum class Op : uint8_t { Enter, Loaded, Leave, Open, Place, Refuse, Present, Gone, Kick, Eaten, Arrived, Refresh, Unavailable };
// Both directions echo the attempt. Ordered pieces are bracketed by Open / Loaded
// on Default, so even a quick return cannot apply the previous visitor's tail.
struct Notice { Op op; uint8_t slot; uint16_t attempt; };
static_assert(sizeof(Notice) == 4);
// A refresh names just one already sent prop in this visit. Success is the ordinary
// ordered birth and state. A missing or refused row gets an explicit answer.
struct BirthNotice { Notice visit; uint32_t eid; };
static_assert(sizeof(BirthNotice) == 8);
uint16_t attempt = 0;
enum class Phase { None, Loading, Copying, Placing, In };
struct Member {
    Phase phase = Phase::None;
    uint32_t generation = 0;
    uint8_t spot = 0;
    uint16_t attempt = 0;
    bool sleeping = false;
    net::IntentBucket refresh;
    size_t sent = 0, objects = 0;
    size_t piecesEnd = 0, objectsEnd = 0;
    uint64_t since = 0;
    ue_wrap::FVector home{}, forward{};
};
std::array<Member, net::kMaxPeers> members;
roster_ledger::PerSlotState<net::IntentBucket> entries;
S* session = nullptr;
int previous = -1;
bool available = false;
bool ambience = false;
Admission local = Admission::Idle;
bool opened = false, ready = false;
uint64_t requestAt = 0;
uint8_t arrival = 0;

bool Host(const S& s) { return s.role() == net::Role::Host; }
void* Player() { return players::Registry::Get().Local(); }

bool Ask(S& s, Op op) {
    Notice ask{op, 0, attempt};
    if (s.SendReliable(K::CaveIntent, &ask, sizeof(ask))) return true;
    UE_LOGW("cave_visit: could not send request %u", unsigned(op));
    return false;
}

bool Tell(S& s, int slot, Op op, uint8_t who = 0) {
    Notice m{op, who, members[slot].attempt};
    if (s.SendReliableToSlot(slot, K::CaveMember, &m, sizeof(m))) return true;
    UE_LOGW("cave_visit: could not send notice %u to slot %d", unsigned(op), slot);
    return false;
}

bool Occupied() {
    for (auto& m : members) if (m.phase != Phase::None) return true;
    return false;
}

void Presence(uint8_t who, bool present) {
    for (uint8_t i = 1; i < net::kMaxPeers; ++i) {
        if ((members[i].phase != Phase::In && members[i].phase != Phase::Placing) || i == who ||
            members[i].generation != session->peerGenerationForSlot(i)) continue;
        Tell(*session, i, present ? Op::Present : Op::Gone, who);
    }
}

void Release(int slot) {
    if (members[slot].phase == Phase::In) {
        Presence(static_cast<uint8_t>(slot), false);
        if (slot) {
            prop_act_host::LeaveCave(static_cast<uint8_t>(slot));
            remote_prop::EndDriveForPut(slot);
        }
    }
    members[slot] = {};
    if (!Occupied()) {
        previous = -1;
        C::Close();
    }
}

void Refuse(S& s, int slot, const char* why) {
    UE_LOGI("cave_visit: slot %d refused (%s)", slot, why);
    if (slot) Tell(s, slot, Op::Refuse);
    else local = Admission::Refused;
    if (members[slot].phase != Phase::None) Release(slot);
}

void Admit(S& s, uint8_t slot, uint16_t request) {
    auto& m = members[slot];
    if (m.phase != Phase::None) {
        if (m.generation == s.peerGenerationForSlot(slot)) {
            if (m.attempt != request && slot) {
                Notice refusal{Op::Refuse, 0, request};
                if (!s.SendReliableToSlot(slot, K::CaveMember, &refusal, sizeof(refusal)))
                    UE_LOGW("cave_visit: could not reject overlapping entry for slot %u", slot);
            }
            return;
        }
        Release(slot);
    }
    m.attempt = request;
    auto& reg = players::Registry::Get();
    auto* body = slot ? reg.Puppet(slot) : nullptr;
    if (!available || !reg.SlotAlive(slot) || (slot && !entries[slot].Take({2.f, 0.5f}, net::NowMs())) ||
        (slot && level_visit::Visiting() && local == Admission::Idle) ||
        (slot && (!s.IsSlotWorldReady(slot) || !body || !body->HasPose() || net::NowMs() - body->LastPoseMs() > 1500 || !body->TryGetLocation(m.home))) ||
        (!slot && !ue_wrap::engine::TryGetActorLocation(Player(), m.home)) ||
        !cave_door::Allowed(s, slot, m.home))
        return Refuse(s, slot, "admission");
    m.forward = ue_wrap::engine::GetActorForwardVector(body ? body->GetActor() : Player());
    if (!C::Open(Player()) && !C::Red("load")) return Refuse(s, slot, "load");
    m.phase = slot ? Phase::Loading : Phase::Copying;
    m.generation = s.peerGenerationForSlot(slot);
    m.since = net::NowMs();
    if (slot && !Tell(s, slot, Op::Open)) Release(slot);
}

// Freeze both ends together. Appends while this slot drains wait for the next slice,
// so a growing graph cannot starve its objects. Each birth reads the current state.
// Already sent births hear subsequent changes on the same ordered lane.
bool Drain(S& s, uint8_t slot, Member& m) {
    if (m.sent == m.piecesEnd && m.objects == m.objectsEnd) {
        m.piecesEnd = L::Count();
        m.objectsEnd = cave_contents::Size();
    }
    for (int n = 0; n < 6 && m.sent < m.piecesEnd; ++n) {
        const auto& piece = L::At(m.sent);
        if (!s.SendReliableToSlot(slot, K::CaveLayout, &piece, sizeof(piece))) {
            Refuse(s, slot, "layout send");
            return false;
        }
        ++m.sent;
    }
    if (m.sent != m.piecesEnd) return false;
    for (int n = 0; n < 8 && m.objects < m.objectsEnd; ++n) {
        const bool fault = m.objects == 1 && C::Drill("partial");
        if (fault) UE_LOGI("cave_visit: injecting second send failure after first birth");
        const bool sent = !fault && cave_contents::Send(s, slot, m.objects);
        if (!sent && !C::Red("partial")) {
            Refuse(s, slot, "content send");
            return false;
        }
        ++m.objects;
    }
    return m.objects == m.objectsEnd;
}

void Arrived(uint8_t slot) {
    auto& m = members[slot];
    m.phase = Phase::In;
    Presence(slot, true);
    UE_LOGI("cave_visit: slot %u admitted with %zu pieces", slot, L::Count());
}

void Abort(const char* why) {
    UE_LOGW("cave_visit: %s", why);
    local = Admission::Refused;
    ready = false;
}
}  // namespace

void Install(S& s) {
    session = &s;
    available = cave_door::Install(s);
    sleep_sync::SubscribePeerRest([](int slot, net::SleepPeerState state) {
        if (state != net::SleepPeerState::Awake) Sleep(slot);
    });
}

bool Request(S& s) {
    if (local != Admission::Idle) return false;
    requestAt = net::NowMs();
    local = Admission::Waiting;
    ++attempt;
    if (!attempt) ++attempt;
    if (Host(s)) Admit(s, 0, attempt);
    else if (!Ask(s, Op::Enter)) local = Admission::Refused;
    return local == Admission::Waiting;
}

void Receive(S& s, const S::ReliableMessage& msg) {
    const int slot = msg.senderPeerSlot;
    if ((msg.kind == K::CaveIntent || msg.kind == K::CaveMember) && msg.payloadLen == sizeof(BirthNotice)) {
        BirthNotice row{};
        std::memcpy(&row, msg.payload, sizeof(row));
        if (row.visit.slot || !row.visit.attempt || !element::Registry::IsAllowedHostAllocatedEid(row.eid)) return;
        if (msg.kind == K::CaveMember) {
            if (!Host(s) && slot == 0 && Receiving() && row.visit.op == Op::Unavailable && row.visit.attempt == attempt)
                cave_contents::Unavailable(row.eid);
            return;
        }
        if (!Host(s) || slot <= 0 || slot >= net::kMaxPeers || row.visit.op != Op::Refresh) return;
        auto& m = members[slot];
        if (m.phase == Phase::None || m.phase == Phase::Loading || m.attempt != row.visit.attempt ||
            m.generation != s.peerGenerationForSlot(slot) || !s.IsSlotWorldReady(slot)) return;
        if (m.refresh.Take({8.f, 2.f}, net::NowMs()) &&
            cave_contents::Resend(s, static_cast<uint8_t>(slot), row.eid, m.objects)) return;
        row.visit.op = Op::Unavailable;
        if (!s.SendReliableToSlot(slot, K::CaveMember, &row, sizeof(row)))
            UE_LOGW("cave_visit: failed to answer refresh for eid=%u slot=%d", row.eid, slot);
        return;
    }
    if (msg.kind == K::CaveIntent) {
        if (!Host(s) || slot <= 0 || slot >= net::kMaxPeers || msg.payloadLen != sizeof(Notice)) return;
        auto& m = members[slot];
        Notice ask{};
        std::memcpy(&ask, msg.payload, sizeof(ask));
        if (!ask.attempt || ask.slot) return;
        if (ask.op == Op::Enter) return Admit(s, static_cast<uint8_t>(slot), ask.attempt);
        if (m.phase == Phase::None || ask.attempt != m.attempt ||
            m.generation != s.peerGenerationForSlot(slot)) return;
        if (ask.op == Op::Leave) return Release(slot);
        if (ask.op == Op::Loaded && m.phase == Phase::Loading) m.phase = Phase::Copying;
        if (ask.op == Op::Arrived && m.phase == Phase::Placing) Arrived(static_cast<uint8_t>(slot));
        return;
    }
    if (Host(s) || slot != 0 || local == Admission::Idle || local == Admission::Refused) return;
    if (msg.kind == K::CaveMember) {
        if (msg.payloadLen != sizeof(Notice)) return Abort("invalid membership length");
        Notice n{};
        std::memcpy(&n, msg.payload, sizeof(n));
        if (!n.attempt || n.attempt != attempt) return;
        if (n.op != Op::Present && n.op != Op::Gone && n.op != Op::Place && n.slot)
            return Abort("invalid notice field");
        if ((n.op == Op::Present || n.op == Op::Gone) && opened) {
            if (n.slot >= net::kMaxPeers || n.slot == players::Registry::Get().LocalPeerId())
                return Abort("invalid visitor");
            members[n.slot].phase = n.op == Op::Present ? Phase::In : Phase::None;
            return;
        }
        if ((n.op == Op::Kick || n.op == Op::Eaten) && local == Admission::In) {
            level_visit_cave::Wake(n.op == Op::Eaten);
            return;
        }
        if (n.op == Op::Open && local == Admission::Waiting && !opened) {
            opened = C::Open(Player(), true);
            if (!opened) Abort("static entrance unavailable");
            return;
        }
        if (n.op == Op::Refuse) {
            ready = false;
            local = Admission::Refused;
            return;
        }
        if (n.op == Op::Place && ready && local == Admission::Waiting) {
            if (n.slot > 24 || !L::Count() || !L::Floor(n.slot)) return Abort("no floor at client entrance");
            arrival = n.slot;
            local = Admission::Place;
            return;
        }
        return Abort("unexpected visit notice");
    }
    if (!Receiving()) return;
    if (msg.kind == K::CaveObject) {
        if (!cave_contents::Apply(msg)) Abort("content apply failed");
        return;
    }
    if (msg.kind == K::CaveLayout && msg.payloadLen == sizeof(L::Piece)) {
        L::Piece p{};
        std::memcpy(&p, msg.payload, sizeof(p));
        if (!L::Apply(p)) return Abort("could not build passage");
        if (L::Count() <= 4) UE_LOGI("cave_visit: copy %u -> %u blocked=%d", p.from.id, p.to.id, p.blocked);
        return;
    }
    Abort("invalid layout length");
}

bool Receiving() { return ready && opened && local != Admission::Refused; }

bool RequestBirth(uint32_t eid) {
    if (!session || !Receiving() || Host(*session)) return false;
    if (C::Red("birth")) {
        Abort("could not bind cave prop");
        return false;
    }
    const BirthNotice request{{Op::Refresh, 0, attempt}, eid};
    return session->SendReliable(K::CaveIntent, &request, sizeof(request));
}

bool HasBirth(int slot, void* actor) {
    if (slot <= 0 || slot >= net::kMaxPeers) return false;
    const auto& m = members[slot];
    return m.phase != Phase::None && session && m.generation == session->peerGenerationForSlot(slot) &&
           cave_contents::Sent(actor, m.objects);
}

void Tick(S& s) {
    const auto state = C::State();
    if (state == C::Phase::Ready) cave_contents::Tick();
    const bool failed = state == C::Phase::Failed || state == C::Phase::Removing || state == C::Phase::Empty || !L::Valid() || !cave_contents::Healthy();
    if (!Host(s)) {
        if ((local == Admission::Waiting || local == Admission::Place) && net::NowMs() - requestAt > 180000) return Abort("admission timed out");
        if (!opened || local == Admission::Refused) return;
        if (failed) return Abort("client stream lost");
        if (!ready && state == C::Phase::Ready && !(ready = Ask(s, Op::Loaded))) Abort("ready failed");
        return;
    }
    if (!Occupied()) return;
    // Limit all visitors together as well as each slice. The first slot rotates so a
    // large late join cannot leave every subsequent guest behind its backlog.
    static uint8_t first = 0;
    unsigned drains = 0;
    first = static_cast<uint8_t>((first + 1) % net::kMaxPeers);
    for (unsigned offset = 0; offset < net::kMaxPeers; ++offset) {
        const uint8_t i = static_cast<uint8_t>((first + offset) % net::kMaxPeers);
        auto& m = members[i];
        if (m.phase == Phase::None) continue;
        if (i && (!s.IsSlotWorldReady(i) || m.generation != s.peerGenerationForSlot(i))) { Release(i); continue; }
        if (i && players::Registry::Get().LifeOf(i) == players::PuppetLife::Dead) {
            if (m.phase == Phase::In) Release(i);
            else Refuse(s, i, "died during entry");
            continue;
        }
        if (failed || (m.phase != Phase::In && net::NowMs() - m.since > 180000)) {
            Refuse(s, i, "stream failed");
            continue;
        }
        if (state != C::Phase::Ready || m.phase == Phase::Loading || m.phase == Phase::Placing) continue;
        if (!L::Count()) { Refuse(s, i, "missing entrance fork"); continue; }
        if (i && (m.phase == Phase::Copying || m.sent < L::Count() || m.objects < cave_contents::Size())) {
            if (prop_snapshot::HasSnapshotFor(i) || drains >= 2) continue;
            ++drains;
            if (!Drain(s, i, m)) continue;
        }
        if (m.phase == Phase::Copying) {
            if (i) {
                for (uint8_t j = 0; j < net::kMaxPeers; ++j)
                    if (Inside(j) && !Tell(s, i, Op::Present, j)) { Refuse(s, i, "membership"); break; }
                if (m.phase == Phase::None) continue;
            }
            // Reserve an arrival for concurrent entries until each body has actually arrived.
            for (; m.spot <= 24; ++m.spot) {
                bool reserved = false;
                for (uint8_t j = 0; j < net::kMaxPeers; ++j)
                    if (members[j].spot == m.spot && (members[j].phase == Phase::Placing ||
                        (Inside(j) && (j ? !level_visit::SlotBelow(j) : local != Admission::In)))) reserved = true;
                if (!reserved && L::Floor(m.spot)) break;
            }
            if (m.spot > 24 || (i && !Tell(s, i, Op::Place, m.spot))) {
                Refuse(s, i, "entrance floor or placement");
                continue;
            }
            if (!i) {
                arrival = m.spot;
                local = Admission::Place;
            }
            m.phase = Phase::Placing;
        }
    }
}

void Leave(S& s) {
    if (local == Admission::Idle) return;
    if (Host(s)) Release(0);
    else {
        if (s.running()) Ask(s, Op::Leave);
        members = {};
        if (opened) C::Close();
    }
    local = Admission::Idle;
    opened = ready = false;
}

void Disconnect(int slot) {
    if (slot <= 0 || slot >= net::kMaxPeers) return;
    if (session && Host(*session) && members[slot].phase != Phase::None) Release(slot);
    else members[slot] = {};
}

void Reset() {
    StopAmbience();
    cave_door::Clear();
    previous = -1;
    members = {};
    local = Admission::Idle;
    opened = ready = false;
    C::Close();
    session = nullptr;
}

ue_wrap::FVector Arrival() { return L::Arrival(arrival); }
Admission Local() { return local; }
bool CanPlace(void* me) {
    auto& reg = players::Registry::Get();
    if ((!me || !reg.SlotAlive(reg.LocalPeerId())) && !C::Red("alive")) {
        Abort("visitor lost during entry");
        return false;
    }
    return local == Admission::Place && !cave_contents::Waiting();
}

bool MoveHome(void* me, const ue_wrap::FVector& where) {
    // The revive path uses the same game teleport and verifies the actual destination.
    auto atHome = [&] {
        ue_wrap::FVector at{};
        return me && ue_wrap::engine::TryGetActorLocation(me, at) &&
               std::hypot(at.X - where.X, at.Y - where.Y, at.Z - where.Z) <= 200.f;
    };
    if (!me || C::Red("return")) return false;
    if (level_visit_maps::Teleport(me, where) && atHome()) return true;
    UE_LOGW("cave_visit: home move missed, requesting the session's placement");
    const auto rot = ue_wrap::engine::GetCameraRotation();
    if (teleport_client::ApplyLocally({where.X, where.Y, where.Z, rot.Pitch, rot.Yaw, rot.Roll}) && atHome())
        return true;
    UE_LOGE("cave_visit: failed to place visitor back on the surface");
    cave_door::Refused();
    return false;
}

bool MoveInside(void* me, const ue_wrap::FVector& where) {
    ue_wrap::FVector at{};
    level_visit_maps::HoldFallRescue(me);
    level_visit_sky::Hide(C::Level());
    if (level_visit_maps::Teleport(me, where) && ue_wrap::engine::TryGetActorLocation(me, at) &&
        std::hypot(at.X - where.X, at.Y - where.Y, at.Z - where.Z) <= 100.f) return true;
    UE_LOGW("cave_visit: visitor did not reach the entrance");
    level_visit_sky::Show();
    level_visit_maps::ReleaseFallRescue(me);
    cave_door::Refused();
    return false;
}

void Placed() {
    local = Admission::In;
    void* script = C::Script();
    ambience = true;
    if (!script || !ue_wrap::kismet_timer::Set(script, L"tuAmb", 1.f, true) ||
        !ue_wrap::kismet_timer::Set(script, L"ambientSound", 60.f, true)) {
        UE_LOGW("cave_visit: could not arm visitor ambience");
        local = Admission::Refused;
        return;
    }
    if (Host(*session)) Arrived(0);
    else if (!Ask(*session, Op::Arrived)) Abort("could not confirm arrival");
}

void StopAmbience() {
    cave_contents::Left();
    ue_wrap::engine::MainPlayerGrabState grab{};
    if (void* me = Player(); ambience && me && ue_wrap::engine::ReadMainPlayerGrabState(me, grab) &&
        C::Owns(grab.grabbingActor) && !ue_wrap::engine::ReleaseMainPlayerGrabIfHolding(me, grab.grabbingActor))
        UE_LOGW("cave_visit: could not release local grab");
    if (!ambience) return;
    level_visit_cave::TakeSleep(true);
    ambience = false;
    if (void* script = C::Script()) {
        const bool depth = ue_wrap::kismet_timer::Clear(script, L"tuAmb");
        const bool sound = ue_wrap::kismet_timer::Clear(script, L"ambientSound");
        if (!depth || !sound) UE_LOGW("cave_visit: could not release visitor timers");
    }
}

bool Together(int slot) { return local == Admission::In && Inside(slot); }

bool Eyes(int slot, ue_wrap::FVector& eye) {
    if (!Inside(slot) || !players::Registry::Get().SlotAlive(static_cast<uint8_t>(slot))) return false;
    if (!slot) {
        if (local != Admission::In) return false;
        eye = ue_wrap::engine::GetCameraLocation();
        return eye.Z < level_visit::kVisitFloorZ;
    }
    if (C::Drill("hardening_sleep") && sleep_sync::PeerState(slot) != net::SleepPeerState::Awake) return false;
    auto* body = players::Registry::Get().Puppet(static_cast<uint8_t>(slot));
    return session && session->IsSlotWorldReady(slot) &&
           session->peerGenerationForSlot(slot) == members[slot].generation &&
           body && body->HasPose() && net::NowMs() - body->LastPoseMs() <= 1500 &&
           body->TryGetEyePosition(eye) && eye.Z < level_visit::kVisitFloorZ;
}

int NextVisitor(ue_wrap::FVector& eye) {
    if (C::Red("rotate")) previous = -1;
    for (int n = 1; n <= net::kMaxPeers; ++n) {
        int i = (previous + n) % net::kMaxPeers;
        if (!Eyes(i, eye)) continue;
        previous = i;
        return i;
    }
    return -1;
}

void Sleep(int slot) {
    if (!session || !Host(*session) || !Inside(slot) || members[slot].sleeping) return;
    ue_wrap::FVector eye{};
    if (!Eyes(slot, eye) || !C::Script())
        return Refuse(*session, slot, "sleep without a live visitor");
    const bool eaten = level_visit_cave::Eaten(C::Script(), eye.Z) && !C::Red("eaten");
    const auto home = members[slot].home;
    if (slot) {
        if (!Tell(*session, slot, eaten ? Op::Eaten : Op::Kick)) return Refuse(*session, slot, "sleep delivery");
    } else level_visit_cave::Wake(eaten);
    if (!eaten && !C::Red("breather")) {
        const auto& forward = members[slot].forward;
        level_visit_cave::SpawnBehind({home.X - 25.f * forward.X, home.Y - 25.f * forward.Y, home.Z});
    }
    if (slot) Release(slot);
    else members[0].sleeping = true;
}
bool Inside(int slot) { return slot >= 0 && slot < net::kMaxPeers && members[slot].phase == Phase::In; }
}  // namespace coop::cave_visit
