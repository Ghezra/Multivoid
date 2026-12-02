// ue_wrap/actors/build_piece.cpp -- see ue_wrap/actors/build_piece.h.

#include "ue_wrap/actors/build_piece.h"

#include "ue_wrap/core/asset_load.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/fname_utils.h"
#include "ue_wrap/core/class_resolve.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_attach.h"
#include "ue_wrap/engine/engine_component.h"
#include "ue_wrap/engine/engine_pawn.h"

#include <cstdint>
#include <cwchar>
#include <cstring>
#include <unordered_map>

namespace ue_wrap::build_piece {
namespace {

namespace R = reflection;
namespace SR = save_record;

// A piece's record names its own class (a buried item, a wall poster, a custom wall), which is no prop's: resolved in any
// family, as the save's own load finds it.
const class_resolve::Family& OwnClass() { return class_resolve::AnyFamily(); }

struct ClassRow {
    const wchar_t* name;
    Kind kind;
};
constexpr ClassRow kClasses[] = {
    // A rug on the floor (a held rug's put), and a sticker on what it hit (a sticker sheet's press).
    {L"rug_C", Kind::Rug},
    {L"rug_c_C", Kind::Rug},
    {L"sticker_C", Kind::Sticker},
    // A string of Christmas lights, which a held spool lays (prop_xmaslights_C, prop_xmaslights_nolight_C).
    {L"xmaslight_C", Kind::Lights},
    // A faucet a faucet kit (prop_faucet_C) leaves on the ground above water.
    {L"faucet_C", Kind::Faucet},
    // Loot under the ground: the underground spawner's, and an item a player buried in a dirt hole.
    {L"dirthole_item_C", Kind::Buried},
    {L"dirthole_item_3am_C", Kind::Buried},
    {L"dirthole_item_goreSlither_C", Kind::Buried},
    // A candle a held candle's put leaves standing (prop_candle_C spawns it, its use takes it back).
    {L"candle_C", Kind::Candle},
};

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

bool WriteFlag(void* obj, const wchar_t* name, bool v) {
    int32_t off = -1;
    uint8_t mask = 0;
    if (!obj || !R::FindBoolProperty(R::ClassOf(obj), name, off, mask) || off < 0) return false;
    uint8_t& b = static_cast<uint8_t*>(obj)[off];
    b = v ? (b | mask) : (b & ~mask);
    return true;
}

bool CallNoArgs(void* obj, const wchar_t* name) {
    void* fn = obj ? R::FindDispatchFunctionCached(R::ClassOf(obj), name) : nullptr;
    if (!fn) return false;
    ParamFrame f(fn);
    return f.valid() && Call(obj, f);
}

bool Default(void* obj) { return R::NameStartsWith(R::NameOf(obj), L"Default__"); }

bool ReadFlag(void* obj, const wchar_t* name) {
    int32_t off = -1;
    uint8_t mask = 0;
    return obj && R::FindBoolProperty(R::ClassOf(obj), name, off, mask) && off >= 0 &&
           (static_cast<const uint8_t*>(obj)[off] & mask) != 0;
}

void* ClassFor(const std::wstring& className) {
    if (KindOfClass(className) == Kind::None) return nullptr;
    if (void* cls = object_index::ClassByName(className.c_str())) return cls;
    const std::wstring leaf = className.substr(0, className.size() - 2);   // without _C
    if (void* cls = asset_load::LoadObjectByPath((L"/Game/objects/" + leaf + L"." + className).c_str())) return cls;
    // A class outside /Game/objects (a rug's, a sticker's) is found through the asset registry.
    return class_resolve::ResolveClass(className.c_str(), class_resolve::AnyFamily(), class_resolve::Load::Immediate).cls;
}

}  // namespace

// Without regard to case, as List finds the classes (object_index::ClassByName): the name's case differs between worlds
// (a save's poster reads poster_c where a new game's reads poster_C), and a case-sensitive match left the host's level
// posters unsent, so a client removed them as not the host's (issue 49: the radar room's map is one).
Kind KindOfClass(const std::wstring& className) {
    for (const ClassRow& c : kClasses)
        if (_wcsicmp(className.c_str(), c.name) == 0) return c.kind;
    return Kind::None;
}

Kind KindOf(void* actor) {
    if (!actor || !R::IsLive(actor)) return Kind::None;
    return KindOfClass(R::ToString(R::NameOf(R::ClassOf(actor))));
}

void List(std::vector<void*>& out) {
    out.clear();
    for (const ClassRow& c : kClasses) {
        void* cls = object_index::ClassByName(c.name);
        if (!cls) continue;
        object_index::ForEachInstance(cls, [](void* ctx, void* obj, int32_t) {
            // A string of lights being laid is its layer's until the spool's right click finishes it (`fin`).
            if (R::IsLive(obj) && !Default(obj) && (KindOf(obj) != Kind::Lights || ReadFlag(obj, L"fin")))
                static_cast<std::vector<void*>*>(ctx)->push_back(obj);
        }, &out);
    }
}

std::wstring KeyOf(void* piece) {
    R::FName key{};
    return ReadField(piece, L"Key", key) ? R::ToString(key) : std::wstring();
}

bool Capture(void* piece, SR::SaveRecord& out) {
    void* fn = piece ? R::FindDispatchFunctionCached(R::ClassOf(piece), L"getData") : nullptr;
    if (!fn || !SR::CaptureRecordVia(piece, fn, out)) return false;
    if (KindOf(piece) == Kind::Lights) out.bools.push_back({ReadFlag(piece, L"nolight")});
    if (KindOf(piece) == Kind::Faucet) {
        out.bools = {{false}};
        out.names = {{L"None"}};
    }
    return true;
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

bool Apply(void* piece, const SR::SaveRecord& r, void* endA, void* endB, SR::ClassLoad load) {
    void* loadFn = piece ? R::FindDispatchFunctionCached(R::ClassOf(piece), L"loadData") : nullptr;
    if (!loadFn) return false;
    // A string of lights: its points are laid once, by the load on the string just made (it adds each, then finishes);
    // its nolight, the last bools group, is set first, as the spool sets it on the string it spawns.
    if (KindOf(piece) == Kind::Lights) {
        if (r.bools.empty() || r.bools.back().size() != 1) return false;
        if (ReadFlag(piece, L"fin")) {
            // A string the game's own save laid (a joiner's world) has its lights whatever its spool was: the save keeps
            // no nolight. A string without them loses its point lights here, as its tick reads none at nolight.
            if (r.bools.back()[0] && !ReadFlag(piece, L"nolight")) {
                WriteFlag(piece, L"nolight", true);
                struct Arr {
                    void** data;
                    int32_t num, max;
                };
                Arr* const lights = [&]() -> Arr* {
                    const int32_t off = R::FindPropertyOffset(R::ClassOf(piece), L"lights");
                    return off >= 0 ? reinterpret_cast<Arr*>(static_cast<uint8_t*>(piece) + off) : nullptr;
                }();
                if (lights) {
                    for (int32_t i = 0; i < lights->num; ++i)
                        if (lights->data[i] && R::IsLive(lights->data[i])) engine::DestroyComponent(lights->data[i], piece);
                    lights->num = 0;
                }
            }
            return true;
        }
        SR::SaveRecord game = r;
        WriteFlag(piece, L"nolight", game.bools.back()[0]);
        game.bools.pop_back();
        return SR::ApplyRecordVia(piece, loadFn, game, load, OwnClass());
    }
    if (KindOf(piece) == Kind::Faucet) {
        // Its loadData sets the tap and the hose key from the record, which carries neither: they stay as they are.
        const bool active = ReadFlag(piece, L"active");
        R::FName hoseKey{};
        const bool keyed = ReadField(piece, L"hose_key", hoseKey);
        if (!SR::ApplyRecordVia(piece, loadFn, r, load, OwnClass())) return false;
        WriteFlag(piece, L"active", active);
        if (keyed) WriteField(piece, L"hose_key", hoseKey);
        return true;
    }
    if (!SR::ApplyRecordVia(piece, loadFn, r, load, OwnClass())) return false;
    // A buried item's loadData does not run actor_save_C's, which sets the key: the record's key is written here, as the
    // save's own load gives it.
    if (KindOf(piece) == Kind::Buried) {
        const R::FName key = fname_utils::StringToFName(r.key);
        if (key.ComparisonIndex != 0) WriteField(piece, L"Key", key);
        return true;
    }
    // A rug's loadData restores its type, skin and custom picture; setSkin paints them on the rug already laid.
    if (KindOf(piece) == Kind::Rug) return CallNoArgs(piece, L"setSkin") || true;
    // A sticker's loadData paints it (setPoster); it is stuck to the actor its key names, as the sheet's press sticks it.
    if (KindOf(piece) == Kind::Sticker) {
        void* parent = nullptr;
        if (endA && R::IsLive(endA) && !(engine::GetAttachParentActor(piece, parent) && parent == endA))
            engine::AttachActorToActorKeepWorld(piece, endA, false);
        return true;
    }
    return true;
}

bool NailKeys(const SR::SaveRecord& r, std::wstring& a, std::wstring& b) {
    if (KindOfClass(r.className) != Kind::Sticker || r.names.empty() || r.names[0].empty()) return false;
    a = r.names[0][0];
    b.clear();
    return true;
}

void Park(void* piece) {
    switch (KindOf(piece)) {
    case Kind::Buried:
        if (engine::IsActorTickEnabled(piece)) engine::SetActorTickEnabled(piece, false);
        break;
    default:
        break;
    }
}

void DestroyQuiet(void* piece) {
    if (!piece || !R::IsLive(piece)) return;
    engine::DestroyActor(piece);
}

}  // namespace ue_wrap::build_piece
