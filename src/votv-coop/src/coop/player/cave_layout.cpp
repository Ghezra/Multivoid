// Snapshot both ends inside upd, before the caller destroys a split helper or a blocked candidate.
// Publish only when the outer graph returns. Its nested genSeg merely schedules the next step.
#include "coop/player/cave_layout.h"

#include "coop/creatures/served_player.h"
#include "coop/player/cave_stream.h"
#include "coop/player/cave_visit.h"
#include "ue_wrap/core/ufunction_hook.h"
#include "coop/player/players_registry.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/field_io.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/core/trace.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_pawn.h"
#include "ue_wrap/engine/engine_component.h"
#include "ue_wrap/facts/function_row.h"

#include <cmath>
#include <unordered_map>
#include <vector>

namespace coop::cave_layout {
namespace {
namespace C = cave_stream;
namespace R = ue_wrap::reflection;
namespace E = ue_wrap::engine;
namespace SG = ue_wrap::script_gate;
namespace F = ue_wrap::field_io;
namespace SP = served_player;
using ue_wrap::FVector;

UE_FACT_FN(kLocation, "cave_layout", L"Actor", L"K2_GetActorLocation", Declared);
UE_FACT_FN(kGraph, "cave_layout", L"caveSplineMaster_C", L"ExecuteUbergraph_caveSplineMaster", Declared);
UE_FACT_FN(kUpdate, "cave_layout", L"caveSplinePoint_C", L"upd", Declared);
UE_FACT_FN(kCheck, "cave_layout", L"caveSplinePoint_C", L"checkOverlap", Declared);
UE_FACT_FN(kSplit, "cave_layout", L"caveSplineSplit_C", L"spawn", Declared);
UE_FACT_FN(kSpawn0, "cave_layout", L"caveSplinePoint_C", L"spawned", Declared);
UE_FACT_FN(kSpawn1, "cave_layout", L"caveSplinePoint_coal_C", L"spawned", Declared);
UE_FACT_FN(kSpawn2, "cave_layout", L"caveSplinePoint_dark_C", L"spawned", Declared);
UE_FACT_FN(kSpawn3, "cave_layout", L"caveSplinePoint_darkbigrad_C", L"spawned", Declared);
UE_FACT_FN(kSpawn4, "cave_layout", L"caveSplinePoint_darkrad_C", L"spawned", Declared);
UE_FACT_FN(kSpawn5, "cave_layout", L"caveSplinePoint_flesh_C", L"spawned", Declared);
UE_FACT_FN(kSpawn6, "cave_layout", L"caveSplinePoint_iron_C", L"spawned", Declared);
UE_FACT_FN(kSpawn7, "cave_layout", L"caveSplinePoint_lifecrys_C", L"spawned", Declared);
UE_FACT_FN(kSpawn8, "cave_layout", L"caveSplinePoint_quartz_big_C", L"spawned", Declared);
UE_FACT_FN(kSpawn9, "cave_layout", L"caveSplinePoint_quartz_C", L"spawned", Declared);

constexpr const wchar_t* kClasses[] = {
    L"caveSplinePoint_C",
    L"caveSplinePoint_coal_C",
    L"caveSplinePoint_dark_C",
    L"caveSplinePoint_darkbigrad_C",
    L"caveSplinePoint_darkrad_C",
    L"caveSplinePoint_flesh_C",
    L"caveSplinePoint_iron_C",
    L"caveSplinePoint_lifecrys_C",
    L"caveSplinePoint_quartz_big_C",
    L"caveSplinePoint_quartz_C"
};
constexpr size_t kLimit = 32768;

struct Identity {
    R::SlotId slot;
    uint32_t id;
};
struct Graph {
    std::unordered_map<void*, Identity> identities;
    std::unordered_map<uint32_t, ue_wrap::CachedObjRef> actors;
    std::unordered_map<void*, bool> answers;
    std::vector<Piece> pending, built;
    uint32_t last = 0;
    int depth = 0, driver = -1;
    void* step = nullptr;
    FVector eye{};
    unsigned reads = 0, turns[net::kMaxPeers]{};
    unsigned overlaps = 0, suppressed = 0;
    bool valid = true;
};
Graph g;

void Reject(const char* why) {
    if (g.valid) UE_LOGW("cave_layout: %s", why);
    g.valid = false;
}

template<class T>
T Read(void* actor, const wchar_t* name) {
    const int off = R::FindPropertyOffset(R::ClassOf(actor), name);
    if (off < 0) {
        Reject("missing point field");
        return {};
    }
    return *reinterpret_cast<const T*>(static_cast<uint8_t*>(actor) + off);
}

uint32_t Id(void* actor) {
    if (!actor || !R::IsLive(actor)) return 0;
    auto& ref = g.identities[actor];
    if (!ref.id || !R::IsSlotStill(actor, ref.slot)) ref = {R::SlotOf(actor), ++g.last};
    return ref.id;
}

bool Capture(void* actor, Point& p, bool split) {
    p.id = Id(actor);
    if (p.id) g.actors[p.id].Set(actor);
    if (!p.id || !E::TryGetActorLocation(actor, p.at) || !E::TryGetActorRotation(actor, p.rotation)) return false;
    p.scale = E::GetActorScale3D(actor);
    if (split) return true;
    p.tangent = Read<float>(actor, L"tangentStrength");
    p.noSeam = Read<uint8_t>(actor, L"noSeam");
    p.noDeadEnd = Read<uint8_t>(actor, L"noDeadEnd");
    p.temporary = Read<uint8_t>(actor, L"skipColl");
    for (uint8_t i = 0; i < std::size(kClasses); ++i)
        if (R::NameEquals(R::NameOf(R::ClassOf(actor)), kClasses[i])) {
            p.variant = i;
            return g.valid;
        }
    UE_LOGW("cave_layout: unknown point %ls", R::ClassNameOf(actor).c_str());
    return false;
}

// GetPlayerCameraManager is served by a pawn. These two location reads alone take its eye,
// frozen for one continuation. The third read belongs to the active leaf.
void Camera(void*, void* source, void*) {
    if (!g.step || source != C::Master()) return;
    namespace UH = ue_wrap::ufunction_hook;
    const auto frame = UH::CurrentCallerFrame();
    if (frame.function != g.step || (frame.codeOffset != 91 && frame.codeOffset != 298)) return;
    if (auto* result = static_cast<FVector*>(UH::CurrentResult())) {
        if (g.driver >= 0) *result = g.eye;
        ++g.reads;
    }
}

SG::Verdict BeforeStep(const SG::Call& c) {
    if (c.object != C::Master()) return SG::Verdict::Run;
    if (C::IsCopy() || C::State() == C::Phase::Removing || C::State() == C::Phase::Failed)
        return SG::Verdict::Cancel;
    if (++g.depth == 1) {
        static SG::EntryReader entry;
        if (entry.Of(c) == 15) {
            g.driver = cave_visit::NextVisitor(g.eye);
            g.reads = 0;
            if (g.driver >= 0) g.step = c.function;
            if (g.driver > 0 && !SP::Serve(c.object, static_cast<uint8_t>(g.driver), SP::kPlayerCamera))
                Reject("visitor camera unavailable");
        }
    }
    return SG::Verdict::Run;
}

void Commit(const SG::Call& c) {
    if (c.object != C::Master() || !g.depth || --g.depth != 0) return;
    if (g.step) {
        if (g.reads != 2) Reject("incomplete camera pair");
        else if (++g.turns[g.driver] == 1)
            UE_LOGI("cave_layout: slot %d served at eye %.1f %.1f %.1f", g.driver, g.eye.X, g.eye.Y, g.eye.Z);
        if (g.driver > 0) SP::Unserve(c.object);
        g.step = nullptr;
        g.driver = -1;
    }
    for (auto& piece : g.pending) {
        if (g.built.size() >= kLimit) { Reject("layout full"); break; }
        if (g.built.size() < 5)
            UE_LOGI("cave_layout: commit %u -> %u split=%d blocked=%d", piece.from.id, piece.to.id,
                    piece.split, piece.blocked);
        g.built.push_back(piece);
    }
    g.pending.clear();
}

void Split(const SG::Call& c) {
    if (!g.depth || !C::Owns(c.object) || !g.valid) return;
    Piece piece{};
    piece.split = 1;
    if (!Capture(c.object, piece.from, true)) return Reject("unreadable fork");
    piece.parent = Id(Read<void*>(c.object, L"parentSegment"));
    g.pending.push_back(piece);
}

void Updated(const SG::Call& c) {
    if (!g.depth || !C::Owns(c.object) || !g.valid) return;
    void* next = Read<void*>(c.object, L"next");
    if (!next || !R::IsLive(next)) return;
    Piece piece{};
    if (!Capture(c.object, piece.from, false) || !Capture(next, piece.to, false))
        return Reject("unreadable spline");
    piece.parent = Id(Read<void*>(c.object, L"prev"));
    const int off = R::FindParamOffset(c.function, L"blocked");
    auto* blocked = off >= 0 ? SG::OutParamPtr(c, off) : nullptr;
    if (!blocked) return Reject("missing overlap result");
    piece.blocked = *blocked != 0;
    g.pending.push_back(piece);
}

SG::Verdict Overlap(const SG::Call& c) {
    if (!C::IsCopy() || !C::Owns(c.object)) return SG::Verdict::Run;
    auto it = g.answers.find(c.object);
    const int off = R::FindParamOffset(c.function, L"overlap");
    auto* out = off >= 0 ? SG::OutParamPtr(c, off) : nullptr;
    if (!out || it == g.answers.end()) Reject("copy has no overlap answer");
    else {
        *out = it->second;
        ++g.overlaps;
    }
    return SG::Verdict::Cancel;
}

SG::Verdict Suppress(const SG::Call& c) {
    if (!C::IsCopy() || !C::Owns(c.object)) return SG::Verdict::Run;
    ++g.suppressed;
    return SG::Verdict::Cancel;
}

bool Sane(const Point& p) {
    auto in = [](float f, float bound) { return std::isfinite(f) && std::abs(f) <= bound; };
    auto scale = [](float f) { return f > 0.f && f <= 100.f; };
    return p.id && p.id <= 2 * kLimit && p.variant < std::size(kClasses) &&
           p.noSeam <= 1 && p.noDeadEnd <= 1 && p.temporary <= 1 &&
           in(p.at.X, 1.e6f) && in(p.at.Y, 1.e6f) && in(p.at.Z, 1.e6f) &&
           in(p.rotation.Pitch, 360.f) && in(p.rotation.Roll, 360.f) && in(p.rotation.Yaw, 360.f) &&
           scale(p.scale.X) && scale(p.scale.Y) && scale(p.scale.Z) && in(p.tangent, 1000.f);
}

void* PointCopy(const Point& p, bool split, bool blocked) {
    auto& ref = g.actors[p.id];
    if (ref.Raw()) {
        if (ref.Alive()) g.answers[ref.Get()] = blocked;
        return ref.Get();
    }
    void* cls = ue_wrap::object_index::ClassByName(split ? L"caveSplineSplit_C" : kClasses[p.variant]);
    void* a = cls ? E::BeginDeferredSpawn(cls, p.at, p.rotation, 1, &p.scale) : nullptr;
    if (!a) return nullptr;
    C::Adopt(a);
    ref.Set(a);
    if (!split) {
        g.answers[a] = blocked;
        if (!F::WriteFloatProperty(a, L"tangentStrength", p.tangent) ||
            !F::WriteBoolProperty(a, L"noSeam", p.noSeam != 0) ||
            !F::WriteBoolProperty(a, L"noDeadEnd", p.noDeadEnd != 0) ||
            !F::WriteBoolProperty(a, L"skipColl", p.temporary != 0)) return nullptr;
    }
    if (!E::FinishDeferredSpawn(a, p.at, p.rotation, &p.scale)) return nullptr;
    return ref.Get();
}

// The host's spawn copies slot zero before it grows the branches. Running the whole
// function here would create a second, random set of branches.
bool CopyForkMaterial(void* fork, void* parent) {
    void* src = Read<void*>(parent, L"splineMesh");
    void* dst = Read<void*>(fork, L"staticMesh");
    if (!src || !dst || !R::IsLive(src) || !R::IsLive(dst) ||
        !F::WriteObjectProperty(fork, L"parentSegment", parent)) return false;
    ue_wrap::ParamFrame get(R::FindDispatchFunctionCached(R::ClassOf(src), L"GetMaterial"));
    if (!get.valid() || !get.Set<int32_t>(L"ElementIndex", 0) || !ue_wrap::Call(src, get)) return false;
    auto* mat = get.Get<void*>(L"ReturnValue");
    return mat && E::SetComponentMaterial(dst, 0, mat);
}

bool Connect(void* actor, void* next, void* prev) {
    void* fn = R::FindDispatchFunctionCached(R::ClassOf(actor), L"setSegs");
    ue_wrap::ParamFrame pf(fn);
    return fn && pf.valid() && pf.Set<void*>(L"next", next) && pf.Set<void*>(L"prev", prev) &&
           ue_wrap::Call(actor, pf);
}
}  // namespace

bool Install() {
    return ue_wrap::ufunction_hook::InstallPostHook(ue_wrap::facts::Resolve(kLocation), Camera) &&
           SG::WatchName(kGraph, 0x434c4700, BeforeStep, Commit) &&
           SG::WatchName(kSplit, 0x434c4701, nullptr, Split) &&
           SG::WatchName(kUpdate, 0x434c4702, nullptr, Updated) &&
           SG::WatchName(kSpawn0, 0x434c5300, Suppress, nullptr) &&
           SG::WatchName(kSpawn1, 0x434c5301, Suppress, nullptr) &&
           SG::WatchName(kSpawn2, 0x434c5302, Suppress, nullptr) &&
           SG::WatchName(kSpawn3, 0x434c5303, Suppress, nullptr) &&
           SG::WatchName(kSpawn4, 0x434c5304, Suppress, nullptr) &&
           SG::WatchName(kSpawn5, 0x434c5305, Suppress, nullptr) &&
           SG::WatchName(kSpawn6, 0x434c5306, Suppress, nullptr) &&
           SG::WatchName(kSpawn7, 0x434c5307, Suppress, nullptr) &&
           SG::WatchName(kSpawn8, 0x434c5308, Suppress, nullptr) &&
           SG::WatchName(kSpawn9, 0x434c5309, Suppress, nullptr) &&
           SG::WatchName(kCheck, 0x434c4703, Overlap, nullptr);
}

void Reset() {
    if (auto* master = C::Master()) SP::Unserve(master);
    g = {};
}

bool Apply(const Piece& piece) {
    if (!C::IsCopy() || C::State() != C::Phase::Ready || !g.valid ||
        piece.split > 1 || piece.blocked > 1 || piece.reserved || piece.parent > 2 * kLimit ||
        !Sane(piece.from) || g.built.size() >= kLimit ||
        (!piece.split && (!Sane(piece.to) || piece.from.id == piece.to.id))) return false;
    if (piece.split && (piece.blocked || piece.to.id)) return false;
    if (piece.parent && (!g.actors.contains(piece.parent) || piece.parent == piece.from.id ||
                         piece.parent == piece.to.id)) return false;
    void* a = PointCopy(piece.from, piece.split != 0, piece.blocked != 0);
    if (!a) return false;
    if (piece.split && piece.parent) {
        auto it = g.actors.find(piece.parent);
        void* parent = it != g.actors.end() ? it->second.Get() : nullptr;
        if (!parent || !CopyForkMaterial(a, parent)) return false;
    }
    if (!piece.split && !C::Red("geometry")) {
        void* b = PointCopy(piece.to, false, false);
        auto it = g.actors.find(piece.parent);
        void* parent = it == g.actors.end() ? nullptr : it->second.Get();
        if (!b || (piece.parent && !parent) || !Connect(a, b, parent) || !Connect(b, nullptr, a)) return false;
        void* fn = R::FindDispatchFunctionCached(R::ClassOf(a), L"upd");
        ue_wrap::ParamFrame pf(fn);
        if (!fn || !pf.valid() || !pf.Set<bool>(L"callFromPrev", true) || !ue_wrap::Call(a, pf) || !g.valid ||
            pf.Get<bool>(L"blocked") != (piece.blocked != 0)) return false;
        if (piece.blocked || piece.to.temporary) {
            g.answers.erase(b);
            if (!E::DestroyActor(b)) return false;
        }
    }
    g.built.push_back(piece);
    return true;
}

bool Centre(uint32_t id, FVector& centre) {
    auto it = g.actors.find(id);
    if (it == g.actors.end() || !it->second.Alive()) return false;
    void* spline = Read<void*>(it->second.Get(), L"spline");
    if (!spline) return false;
    void* fn = R::FindDispatchFunctionCached(R::ClassOf(spline), L"GetLocationAtTime");
    ue_wrap::ParamFrame pf(fn);
    if (!fn || !pf.valid() || !pf.Set<float>(L"Time", .5f) || !pf.Set<uint8_t>(L"CoordinateSpace", 1) ||
        !ue_wrap::Call(spline, pf)) return false;
    centre = pf.Get<FVector>(L"ReturnValue");
    return true;
}

FVector Arrival(uint8_t spot) {
    auto p = C::Start();
    p.Z += 50.f;
    if (spot) {
        const float angle = (spot - 1) * .785398163f;
        const float radius = 140.f * (1 + (spot - 1) / 8);
        p.X += std::cos(angle) * radius;
        p.Y += std::sin(angle) * radius;
    }
    return p;
}

bool Floor(uint8_t spot) {
    auto p = Arrival(spot);
    void* player = players::Registry::Get().Local();
    ue_wrap::trace::Hit h{};
    const bool ok = player && ue_wrap::trace::CapsuleDrop(player, p, E::GetActorCharacterRadius(player),
        E::GetActorCharacterHalfHeight(player), 700.f, nullptr, 0, &h) && h.blocked && !h.startInside &&
        h.normal.Z > 0.5f && C::Owns(h.actor);
    UE_LOGI("cave_layout: start %.1f %.1f %.1f floor=%d hit=%d inside=%d normal=%.2f actor=%ls",
            p.X, p.Y, p.Z, ok, h.blocked, h.startInside, h.normal.Z, h.actor ? R::ClassNameOf(h.actor).c_str() : L"none");
    return ok;
}

bool Valid() { return g.valid; }
size_t Count() { return g.built.size(); }
const Piece& At(size_t i) { return g.built[i]; }
unsigned Turns(unsigned slot) { return slot < net::kMaxPeers ? g.turns[slot] : 0; }
unsigned Overlaps() { return g.overlaps; }
unsigned Suppressed() { return g.suppressed; }

}  // namespace coop::cave_layout
