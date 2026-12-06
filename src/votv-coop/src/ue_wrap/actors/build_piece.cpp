// ue_wrap/actors/build_piece.cpp -- see ue_wrap/actors/build_piece.h.

#include "ue_wrap/actors/build_piece.h"

#include "ue_wrap/core/asset_load.h"
#include "ue_wrap/core/class_resolve.h"
#include "ue_wrap/core/fname_utils.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_pawn.h"

#include <cstdint>
#include <cstring>
#include <cwchar>

namespace ue_wrap::build_piece {
namespace {

namespace R = reflection;
namespace SR = save_record;

// A buried item's record names its own class, which is no prop's: resolved in any family, as the save's own load finds it.
const class_resolve::Family& OwnClass() { return class_resolve::AnyFamily(); }

// Loot under the ground: the underground spawner's, and an item a player buried in a dirt hole.
constexpr const wchar_t* kClasses[] = {L"dirthole_item_C", L"dirthole_item_3am_C", L"dirthole_item_goreSlither_C"};

template <class T>
bool ReadField(void* obj, const wchar_t* name, T& out) {
    const int32_t off = obj ? R::FindPropertyOffset(R::ClassOf(obj), name) : -1;
    if (off < 0) return false;
    std::memcpy(&out, static_cast<const uint8_t*>(obj) + off, sizeof(out));
    return true;
}

template <class T>
bool WriteField(void* obj, const wchar_t* name, const T& v) {
    const int32_t off = obj ? R::FindPropertyOffset(R::ClassOf(obj), name) : -1;
    if (off < 0) return false;
    std::memcpy(static_cast<uint8_t*>(obj) + off, &v, sizeof(v));
    return true;
}

bool Default(void* obj) { return R::NameStartsWith(R::NameOf(obj), L"Default__"); }

void* ClassFor(const std::wstring& className) {
    if (KindOfClass(className) == Kind::None) return nullptr;
    if (void* cls = object_index::ClassByName(className.c_str())) return cls;
    const std::wstring leaf = className.substr(0, className.size() - 2);   // without _C
    if (void* cls = asset_load::LoadObjectByPath((L"/Game/objects/" + leaf + L"." + className).c_str())) return cls;
    return class_resolve::ResolveClass(className.c_str(), class_resolve::AnyFamily(), class_resolve::Load::Immediate).cls;
}

}  // namespace

// Without regard to case, as List finds the classes (object_index::ClassByName): the name's case differs between worlds
// (a save's class can read dirthole_item_c where a new game's reads dirthole_item_C).
Kind KindOfClass(const std::wstring& className) {
    for (const wchar_t* c : kClasses)
        if (_wcsicmp(className.c_str(), c) == 0) return Kind::Buried;
    return Kind::None;
}

Kind KindOf(void* actor) {
    if (!actor || !R::IsLive(actor)) return Kind::None;
    return KindOfClass(R::ToString(R::NameOf(R::ClassOf(actor))));
}

void List(std::vector<void*>& out) {
    out.clear();
    for (const wchar_t* c : kClasses) {
        void* cls = object_index::ClassByName(c);
        if (!cls) continue;
        object_index::ForEachInstance(cls, [](void* ctx, void* obj, int32_t) {
            if (R::IsLive(obj) && !Default(obj)) static_cast<std::vector<void*>*>(ctx)->push_back(obj);
        }, &out);
    }
}

std::wstring KeyOf(void* piece) {
    R::FName key{};
    return ReadField(piece, L"Key", key) ? R::ToString(key) : std::wstring();
}

bool Capture(void* piece, SR::SaveRecord& out) {
    void* fn = piece ? R::FindDispatchFunctionCached(R::ClassOf(piece), L"getData") : nullptr;
    return fn && SR::CaptureRecordVia(piece, fn, out);
}

void* Spawn(const SR::SaveRecord& r) {
    void* cls = ClassFor(r.className);
    if (!cls) return nullptr;
    const FVector loc{r.xform[4], r.xform[5], r.xform[6]};
    const FRotator rot = engine::QuatToRotator(r.xform[0], r.xform[1], r.xform[2], r.xform[3]);
    void* actor = engine::BeginDeferredSpawn(cls, loc, rot);
    if (!actor) return nullptr;
    if (!engine::FinishDeferredSpawn(actor, loc, rot)) {
        engine::DestroyActor(actor);
        return nullptr;
    }
    engine::SetActorScale3D(actor, {r.xform[7], r.xform[8], r.xform[9]});
    return actor;
}

bool Apply(void* piece, const SR::SaveRecord& r, SR::ClassLoad load) {
    void* loadFn = piece ? R::FindDispatchFunctionCached(R::ClassOf(piece), L"loadData") : nullptr;
    if (!loadFn || !SR::ApplyRecordVia(piece, loadFn, r, load, OwnClass())) return false;
    // A buried item's loadData does not run actor_save_C's, which sets the key: the record's key is written here, as the
    // save's own load gives it.
    const R::FName key = fname_utils::StringToFName(r.key);
    if (key.ComparisonIndex != 0) WriteField(piece, L"Key", key);
    return true;
}

void Park(void* piece) {
    if (KindOf(piece) == Kind::Buried && engine::IsActorTickEnabled(piece)) engine::SetActorTickEnabled(piece, false);
}

void DestroyQuiet(void* piece) {
    if (!piece || !R::IsLive(piece)) return;
    engine::DestroyActor(piece);
}

}  // namespace ue_wrap::build_piece
