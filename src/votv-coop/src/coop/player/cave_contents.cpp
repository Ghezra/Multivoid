// Props keep the ordinary element registry, the pickup arbiter and the mining verbs.
// Only their birth audience and the supporting instanced rock geometry are cave-specific.
#include "coop/player/cave_contents.h"

#include "coop/element/registry.h"
#include "coop/element/bind_wait.h"
#include "coop/element/class_load_wait.h"
#include "coop/net/net_clock.h"
#include "coop/props/remote_prop.h"
#include "ue_wrap/engine/engine_skel_physics.h"
#include "coop/player/cave_stream.h"
#include "coop/player/cave_visit.h"
#include "coop/player/hand_item.h"
#include "coop/player/level_visit_maps.h"
#include "coop/player/level_visit.h"
#include "coop/player/players_registry.h"
#include "coop/props/named_child.h"
#include "coop/props/prop_echo_suppress.h"
#include "coop/props/prop_act_state.h"
#include "coop/props/prop_lifecycle.h"
#include "coop/props/prop_element_tracker.h"
#include "coop/props/prop_snapshot.h"
#include "coop/props/prop_synth_key.h"
#include "ue_wrap/actors/prop.h"
#include "ue_wrap/actors/prop_flags.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/field_io.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/facts/function_row.h"
#include "ue_wrap/world/mesh_instances.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <unordered_map>
#include <vector>

namespace coop::cave_contents {
namespace {
namespace C = cave_stream;
namespace R = ue_wrap::reflection;
namespace E = ue_wrap::engine;
namespace ISM = ue_wrap::mesh_instances;
namespace SG = ue_wrap::script_gate;

UE_FACT_FN(kIgnore, "cave_contents", L"prop_C", L"ignoreSave", Declared);
UE_FACT_FN(kStalag, "cave_contents", L"stalagSpawner_C", L"UserConstructionScript", Declared);
UE_FACT_FN(kLife, "cave_contents", L"prop_lifeCrystal_C", L"ExecuteUbergraph_prop_lifeCrystal", Declared);

constexpr const wchar_t* kParts[] = {L"stalag_M", L"stalag_S", L"stalag_XS", L"stalag_L"};
constexpr size_t kMaxRows = 65536;
constexpr int kBatch = 8;
struct Packet {
    uint8_t part, count;
    uint16_t reserved;
    ue_wrap::FTransform transforms[kBatch];
};
static_assert(sizeof(Packet) <= net::kMaxReliablePayload);
// One CaveObject carries either the original prop birth or a whole number of instance transforms.
static_assert((sizeof(net::PropSpawnPayload) - offsetof(Packet, transforms)) % sizeof(ue_wrap::FTransform) != 0);
struct Row {
    ue_wrap::CachedObjRef actor;
    uint32_t eid;
    int start;
    uint8_t part, count;
};
struct Contents {
    std::deque<ue_wrap::CachedObjRef> pending;
    std::vector<Row> rows;
    std::unordered_map<void*, ue_wrap::CachedObjRef> props;
    std::unordered_map<void*, size_t> birth;
    struct Pending {
        uint64_t deadline = 0;
        bool loading = false;
        bool requested = false;
    };
    std::unordered_map<uint32_t, Pending> waiting;
    uint64_t nextExpiry = 0;
    std::unordered_map<void*, ue_wrap::CachedObjRef> drops;
    ue_wrap::CachedObjRef rocks;
    size_t meshes = 0;
    dev::BirthFilter birthFilter = nullptr;
    bool ok = true;
};
Contents g;

void Fail(const char* what) {
    if (g.ok) UE_LOGW("cave_contents: %s", what);
    g.ok = false;
}

// The game consults the same ignoreSave result before a hold or a container transfer.
// Exclude the actor only from the surface gather, including the live join capture.
SG::Verdict Gather(const SG::Call& c) {
    if (!c.callerFunction ||
        !R::NameEquals(R::NameOf(c.callerFunction), L"saveObjects") ||
        !R::NameEquals(R::NameOf(R::OuterOf(c.callerFunction)), L"mainGamemode_C") || C::Red("save"))
        return SG::Verdict::Run;
    if (!C::Owns(c.object)) {
        auto it = g.drops.find(c.object);
        if (it == g.drops.end() || !it->second.Is(c.object)) return SG::Verdict::Run;
    }
    static const int off = R::FindParamOffset(c.function, L"ignoreSave");
    auto* out = off >= 0 ? SG::OutParamPtr(c, off) : nullptr;
    if (!out) {
        Fail("unreadable save exclusion");
        return SG::Verdict::Run;
    }
    *out = true;
    return SG::Verdict::Cancel;
}

SG::Verdict Construction(const SG::Call& c) {
    return C::IsCopy() && C::Owns(c.object) ? SG::Verdict::Cancel : SG::Verdict::Run;
}

// This effect belongs to the player who struck the crystal. The continuation must still
// belong to the same local life, even if the host followed another visitor into the cave.
std::unordered_map<void*, ue_wrap::CachedObjRef> victims;
SG::Verdict Life(const SG::Call& c) {
    if (!C::Owns(c.object)) return SG::Verdict::Run;
    static SG::EntryReader entry;
    auto* me = players::Registry::Get().Local();
    if (entry.Of(c) == 242) {
        const int off = c.callerFunction ? R::FindParamOffset(c.callerFunction, L"player") : -1;
        if (cave_visit::Local() != cave_visit::Admission::In || !me || off < 0 || !c.callerLocals || *reinterpret_cast<void**>(c.callerLocals + off) != me)
            return SG::Verdict::Cancel;
        victims[c.object].Set(me);
        return SG::Verdict::Run;
    }
    auto it = victims.find(c.object);
    if (it == victims.end()) return SG::Verdict::Cancel;
    const bool valid = it->second.Is(me) && cave_visit::Local() == cave_visit::Admission::In &&
                       players::Registry::Get().SlotAlive(players::Registry::Get().LocalPeerId());
    victims.erase(it);
    return valid ? SG::Verdict::Run : SG::Verdict::Cancel;
}

bool IsResource(void* actor) {
    const auto cls = R::NameOf(R::ClassOf(actor));
    return R::NameEquals(cls, L"prop_coalVein_C") || R::NameEquals(cls, L"prop_ironVein_C") ||
           R::NameEquals(cls, L"prop_radCrystal_C") || R::NameEquals(cls, L"prop_radCrystal_quartz_C");
}

void Remember(void* actor) {
    g.props[actor].Set(actor);
}

void Enroll(void* actor) {
    if (hand_item::IsHandAxisActor(actor) || named_child::Excluded(actor)) return;
    if (auto it = g.props.find(actor); it != g.props.end() && it->second.Is(actor)) return;
    auto key = prop_synth_key::EnsureKeyForBroadcast(actor, ue_wrap::prop::GetInteractableKeyString(actor), true);
    if (key.empty() || key == L"None") return Fail("could not key a cave prop");
    auto eid = prop_lifecycle::RegisterHostPropSilent(actor);
    if (eid == element::kInvalidId) return Fail("could not register a cave prop");
    Remember(actor);
    g.birth[actor] = g.rows.size();
    g.rows.push_back({g.props[actor], eid, 0, 0, 0});
    if (g.props.size() < 3)
        UE_LOGI("cave_contents: %ls eid=%u", R::ClassNameOf(actor).c_str(), unsigned(eid));
}

void RecordRocks(void* actor) {
    ue_wrap::CachedObjRef ref;
    ref.Set(actor);
    for (uint8_t i = 0; i < std::size(kParts); ++i) {
        void* component = ISM::Component(actor, kParts[i]);
        const int count = ISM::Count(component);
        if (count < 0 || count > 4096) return Fail("invalid mesh count");
        if (count && !g.meshes)
            UE_LOGI("cave_contents: %ls instances=%d pawnResponse=%d", kParts[i], count,
                    E::GetCollisionResponseToChannel(component, 2));
        for (int j = 0; j < count; j += kBatch) {
            if (g.rows.size() >= kMaxRows) return Fail("mesh list full");
            g.rows.push_back({ref, 0, j, i, static_cast<uint8_t>((std::min)(kBatch, count-j))});
        }
        g.meshes += count;
    }
}

void* Rocks() {
    if (g.rocks.Raw()) return g.rocks.Get();
    void* cls = ue_wrap::object_index::ClassByName(L"stalagSpawner_C");
    auto at = C::Start();
    void* actor = cls ? E::BeginDeferredSpawn(cls, at, {}) : nullptr;
    if (!actor) return nullptr;
    C::Adopt(actor);
    if (!E::FinishDeferredSpawn(actor, at, {})) return nullptr;
    g.rocks.Set(actor);
    return actor;
}

bool Sane(const ue_wrap::FTransform& t) {
    const float q = t.RotX*t.RotX + t.RotY*t.RotY + t.RotZ*t.RotZ + t.RotW*t.RotW;
    return std::abs(q-1.f) < .01f && std::abs(t.TX) <= net::kMaxCoord && std::abs(t.TY) <= net::kMaxCoord &&
           std::abs(t.TZ) <= net::kMaxCoord && std::abs(t.SX) <= 100.f && std::abs(t.SY) <= 100.f &&
           std::abs(t.SZ) <= 100.f;
}
}  // namespace

bool Install() {
    return SG::WatchName(kIgnore, 0x434f5303, Gather, nullptr) &&
           SG::WatchName(kStalag, 0x434f5301, Construction, nullptr) &&
           SG::WatchName(kLife, 0x434f5302, Life, nullptr);
}

void Born(void* actor) {
    if (C::IsCopy() || !actor || !g.ok) return;
    if (!ue_wrap::prop::IsDescendantOfProp(actor) &&
        !R::NameEquals(R::NameOf(R::ClassOf(actor)), L"stalagSpawner_C")) return;
    if (g.pending.size() + g.rows.size() >= kMaxRows) return Fail("content list full");
    if (!C::Owns(actor)) g.drops[actor].Set(actor);
    g.pending.emplace_back().Set(actor);
}

void Ready() {
    for (void* a : level_visit_maps::LevelActors(C::Level())) {
        if (ue_wrap::prop::IsDescendantOfProp(a)) {
            // A parent builds and retires its own child. A local placed copy is replaced by
            // the host's birth, so its removal must never spend the host's prop by key.
            if (named_child::Excluded(a)) continue;
            if (C::IsCopy()) {
                if (!C::Red("cleanup")) prop_echo_suppress::MarkIncomingDestroy(a);
                if (!E::DestroyActor(a)) Fail("could not retire local placed prop");
            } else Born(a);
        } else if (!C::IsCopy() && R::FindPropertyOffset(R::ClassOf(a), L"skipSave") >= 0) {
            if (!ue_wrap::field_io::WriteBoolProperty(a, L"skipSave", true)) Fail("placed actor save flag");
        }
    }
}

namespace {
void Retire(uint32_t eid, const char* why) {
    if (g.waiting.erase(eid) && element::class_load_wait::Cancel("PropSpawn", eid))
        element::bind_wait::GiveUp(eid, why);
    prop_act_state::ForgetElement(eid);
    UE_LOGW("cave_contents: eid=%u unavailable (%s), keeping the visit", eid, why);
}

bool WaitForBirth(uint32_t eid, bool loading) {
    if (g.waiting.size() >= kMaxRows && !g.waiting.contains(eid)) return false;
    // The object's own deadline must fit inside admission, even when its fresh copy needs a class.
    const uint64_t deadline = net::NowMs() + (loading ? 60000 : 15000);
    if (g.waiting.empty() || deadline < g.nextExpiry) g.nextExpiry = deadline;
    auto& row = g.waiting[eid];
    row.deadline = deadline;
    row.loading = loading;
    if (!loading) row.requested = true;
    return true;
}
}  // namespace

void Tick() {
    // A cold class can take the entire spawn budget. class_load_wait owns the retry,
    // and the matching destroy or completion releases this visitor's interest.
    if (!g.waiting.empty() && net::NowMs() >= g.nextExpiry) {
        // No expiry event exists. Recompute only when the oldest deadline comes due.
        const auto now = net::NowMs();
        g.nextExpiry = now + 180000;
        for (auto it = g.waiting.begin(); it != g.waiting.end();) {
            const auto [eid, row] = *it++;
            if (now >= row.deadline) Retire(eid, row.loading ? "class load expired" : "refresh expired");
            else g.nextExpiry = (std::min)(g.nextExpiry, row.deadline);
        }
    }
    for (unsigned n = 0; n < 12 && g.ok && !g.pending.empty(); ++n) {
        auto ref = g.pending.front();
        g.pending.pop_front();
        void* a = ref.Get();
        if (!a) continue;
        g.drops.erase(a);
        if (!C::Owns(a)) {
            // Hand views are indistinguishable from drops until updateHold returns.
            if (hand_item::IsHandAxisActor(a) || named_child::Excluded(a)) continue;
            C::Adopt(a);
        }
        if (g.rows.size() >= kMaxRows) return Fail("content list full");
        if (R::NameEquals(R::NameOf(R::ClassOf(a)), L"stalagSpawner_C")) RecordRocks(a);
        else Enroll(a);
    }
}

bool Send(net::Session& s, uint8_t slot, size_t index) {
    const auto& row = g.rows[index];
    void* actor = row.actor.Get();
    if (!actor || !C::Owns(actor)) return true;
    Packet p{};
    if (row.eid) {
        if (element::LivePropActor(row.eid) != actor) return false;
        if (slot == 2 && C::Red("late") && IsResource(actor)) return true;
        if (!prop_snapshot::SendPropBirthToSlot(actor, slot)) return false;
        return prop_act_state::SendBirthStateTo(slot, actor);
    }
    p.part = row.part;
    p.count = row.count;
    void* component = ISM::Component(actor, kParts[p.part]);
    for (int i = 0; i < p.count; ++i)
        if (!ISM::Read(component, row.start + i, p.transforms[i])) return false;
    return s.SendReliableToSlot(slot, net::ReliableKind::CaveObject, &p,
        static_cast<int>(offsetof(Packet, transforms) + p.count * sizeof(ue_wrap::FTransform)));
}

bool Apply(const net::Session::ReliableMessage& msg) {
    Packet p{};
    if (msg.payloadLen < offsetof(Packet, transforms) || msg.payloadLen > sizeof(p)) return false;
    std::memcpy(&p, msg.payload, msg.payloadLen);
    if (p.reserved || p.count > kBatch || p.part >= std::size(kParts) ||
        msg.payloadLen != offsetof(Packet, transforms) + p.count * sizeof(ue_wrap::FTransform)) return false;
    if (!p.count || g.meshes + p.count > kMaxRows * kBatch) return false;
    for (int i = 0; i < p.count; ++i)
        if (!Sane(p.transforms[i])) return false;
    void* component = ISM::Component(Rocks(), kParts[p.part]);
    for (int i = 0; i < p.count; ++i) {
        if (!ISM::Add(component, p.transforms[i])) return false;
        ++g.meshes;
    }
    return true;
}

bool Waiting() { return !g.waiting.empty(); }
uint32_t PendingBirth() {
    for (const auto& [eid, pending] : g.waiting) if (pending.loading) return eid;
    return 0;
}

void CancelBirth(uint32_t eid) {
    if (g.waiting.erase(eid)) prop_act_state::ForgetElement(eid);
}

void Unavailable(uint32_t eid) {
    const auto it = g.waiting.find(eid);
    if (it != g.waiting.end() && it->second.requested && !it->second.loading)
        Retire(eid, "host could not supply the prop");
}

void Retried(const net::PropSpawnPayload& birth) {
    const auto it = g.waiting.find(birth.elementId);
    if (it == g.waiting.end() || !it->second.loading ||
        element::class_load_wait::IsParked("PropSpawn", birth.elementId)) return;
    BindBirth(birth);
}

// A bad prop is independent of the floor and layout. Ask once for the host's current
// row so the visitor keeps the passages already built.
void BindBirth(const net::PropSpawnPayload& birth, const char* rejected) {
    const uint32_t eid = birth.elementId;
    if (!element::Registry::IsAllowedHostAllocatedEid(eid)) {
        UE_LOGW("cave_contents: refused prop with invalid host id %u", eid);
        return;
    }
    if (!rejected && element::class_load_wait::IsParked("PropSpawn", eid) && !C::Red("defer")) {
        if (!WaitForBirth(eid, true)) {
            if (element::class_load_wait::Cancel("PropSpawn", eid))
                element::bind_wait::GiveUp(eid, "cave wait list full");
            return Retire(eid, "class wait list full");
        }
        if (g.waiting.size() == 1) UE_LOGI("cave_contents: waiting for class of eid=%u", eid);
        return;
    }
    if (!rejected) {
        void* actor = element::LivePropActor(eid);
        ue_wrap::FVector at{};
        if (!actor) rejected = "no live mirror";
        else if (!E::TryGetActorLocation(actor, at)) rejected = "unreadable mirror position";
        else if (!(at.Z < level_visit::kVisitFloorZ)) rejected = "mirror outside cave";
        else {
            C::Adopt(actor);
            Remember(actor);
            const auto it = g.waiting.find(eid);
            if (it != g.waiting.end()) {
                if (it->second.requested) UE_LOGI("cave_contents: refreshed eid=%u", eid);
                g.waiting.erase(it);
            }
            return;
        }
    }
    const auto it = g.waiting.find(eid);
    if (it != g.waiting.end() && it->second.requested) return Retire(eid, rejected);
    UE_LOGI("cave_contents: requesting eid=%u class=%.*s at %.1f %.1f %.1f (%s, inside=%d)", eid,
            (std::min)(int(birth.className.len), int(sizeof(birth.className.data))), birth.className.data,
            birth.locX, birth.locY, birth.locZ, rejected, cave_visit::Local() == cave_visit::Admission::In);
    if (!WaitForBirth(eid, false) || !cave_visit::RequestBirth(eid)) Retire(eid, "refresh not queued");
}

bool Resend(net::Session& s, uint8_t slot, uint32_t eid, size_t cursor) {
    void* actor = element::LivePropActor(eid);
    auto it = g.birth.find(actor);
    if (!actor || !C::Owns(actor) || it == g.birth.end() || it->second >= cursor) return false;
    const size_t index = it->second;
    if (index >= g.rows.size() || g.rows[index].eid != eid || !g.rows[index].actor.Is(actor)) return false;
    return Send(s, slot, index);
}

bool Sent(void* actor, size_t cursor) {
    auto it = g.birth.find(actor);
    return it != g.birth.end() && it->second < cursor;
}

void Forget(void* actor) {
    g.drops.erase(actor);
    g.birth.erase(actor);
    g.props.erase(actor);
    victims.erase(actor);
}

void Left() { victims.clear(); }
void Reset() {
    // An exit can precede the next Tick. Hand views have settled by then.
    for (auto& [actor, ref] : g.drops)
        if (ref.Alive() && !hand_item::IsHandAxisActor(actor) && !named_child::Excluded(actor))
            C::Adopt(actor);
    if (!g.waiting.empty() && !C::Red("cancel")) {
        element::class_load_wait::CancelIf("PropSpawn", [](uint32_t eid) { return g.waiting.contains(eid); });
        for (const auto& row : g.waiting) {
            if (row.second.loading) element::bind_wait::GiveUp(row.first, "the cave visitor left while the class was loading");
            prop_act_state::ForgetElement(row.first);
        }
    }
    if (!C::IsCopy()) {
        // Streamed-out level actors do not pass the normal destroy seam. All
        // visitors have left, so their placements have no remaining audience.
        for (const auto& [actor, ref] : g.props)
            if (ref.Alive() && R::OuterOf(actor) == C::Level())
                prop_element_tracker::UnmarkKnownKeyedProp(actor);
    } else if (!C::Red("mirror")) {
        // The host keeps these actors for other visitors and sends no destroy on our departure.
        for (const auto& [actor, ref] : g.props) {
            if (!ref.Alive()) continue;
            auto& registry = element::Registry::Get();
            const auto eid = registry.EidForActor(actor);
            if (eid != element::kInvalidId && element::LivePropActor(eid) == actor) {
                prop_act_state::ForgetElement(eid);
                remote_prop::UnregisterPropMirror(eid);
            }
        }
    }
    g = {};
    Left();
}
size_t Size() { return g.rows.size(); }
bool Healthy() { return g.ok; }
size_t Meshes() { return g.meshes; }
size_t Props() { return g.props.size(); }
size_t CountClass(const wchar_t* name) {
    size_t n = 0;
    for (const auto& [actor, ref] : g.props)
        if (ref.Alive() && R::NameEquals(R::NameOf(R::ClassOf(actor)), name)) ++n;
    return n;
}

namespace dev {
void SetBirthFilter(BirthFilter filter) { g.birthFilter = filter; }
bool Deliver(net::PropSpawnPayload& birth) { return !g.birthFilter || g.birthFilter(birth); }
void* Lamp(size_t index) {
    for (const auto& [actor, ref] : g.props)
        if (ref.Alive() && R::NameEquals(R::NameOf(R::ClassOf(actor)), L"prop_minelight_C")) {
            if (!index) return actor;
            --index;
        }
    return nullptr;
}
}  // namespace dev
}  // namespace coop::cave_contents
