// ue_wrap/cooked/live_skeleton.cpp -- see ue_wrap/cooked/live_skeleton.h.

#include "ue_wrap/cooked/live_skeleton.h"

#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/types.h"

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace ue_wrap::live_skeleton {
namespace {

namespace R = ue_wrap::reflection;
namespace mesh_package = ue_wrap::skeletal_mesh_package;

constexpr uint8_t kComponentSpace = 2, kParentBoneSpace = 3;   // ERelativeTransformSpace
constexpr int32_t kBonesMax = 1024;   // a count past it is a wrong read, not a skeleton

struct Functions {
    void* count = nullptr;       // SkinnedMeshComponent::GetNumBones
    void* name = nullptr;        // SkinnedMeshComponent::GetBoneName
    void* parent = nullptr;      // SkinnedMeshComponent::GetParentBone
    void* transform = nullptr;   // SceneComponent::GetSocketTransform
};

// Looked up on the first use and kept: engine classes, there from the start. Null when one is missing.
const Functions* Lookup() {
    static Functions fns;
    static bool tried = false;
    static bool all = false;
    if (!tried) {
        tried = true;
        void* const skinned = R::FindClass(L"SkinnedMeshComponent");
        void* const scene = R::FindClass(L"SceneComponent");
        if (skinned && scene) {
            fns.count = R::FindFunction(skinned, L"GetNumBones");
            fns.name = R::FindFunction(skinned, L"GetBoneName");
            fns.parent = R::FindFunction(skinned, L"GetParentBone");
            fns.transform = R::FindFunction(scene, L"GetSocketTransform");
        }
        all = fns.count && fns.name && fns.parent && fns.transform;
        if (!all) UE_LOGW("live_skeleton: a bone function is missing");
    }
    return all ? &fns : nullptr;
}

bool SameName(const R::FName& a, const R::FName& b) {
    return a.ComparisonIndex == b.ComparisonIndex && a.Number == b.Number;
}

bool Ascii(const R::FName& name, std::string& out) {
    const std::wstring wide = R::ToString(name);
    out.clear();
    out.reserve(wide.size());
    for (const wchar_t c : wide) {
        if (c <= 0 || c > 127) return false;
        out.push_back(static_cast<char>(c));
    }
    return !out.empty();
}

bool Finite(const mesh_package::Bone& bone) {
    for (const float v : bone.rotation)
        if (!std::isfinite(v)) return false;
    for (const float v : bone.place)
        if (!std::isfinite(v)) return false;
    for (const float v : bone.scale)
        if (!std::isfinite(v)) return false;
    return true;
}

bool Read(void* component, const Functions& f, mesh_package::SkeletonData& out) {
    ParamFrame count(f.count);
    if (!Call(component, count)) return false;
    const int32_t bones = count.Get<int32_t>(L"ReturnValue");
    if (bones <= 0 || bones > kBonesMax) return false;
    std::vector<R::FName> names;
    names.reserve(static_cast<size_t>(bones));
    out.reserve(static_cast<size_t>(bones));
    for (int32_t i = 0; i < bones; ++i) {
        ParamFrame name(f.name);
        if (!name.Set<int32_t>(L"BoneIndex", i) || !Call(component, name)) return false;
        const R::FName bone = name.Get<R::FName>(L"ReturnValue");
        for (const R::FName& seen : names)
            if (SameName(seen, bone)) return false;

        ParamFrame parent(f.parent);
        if (!parent.Set<R::FName>(L"BoneName", bone) || !Call(component, parent)) return false;
        const R::FName up = parent.Get<R::FName>(L"ReturnValue");
        int at = -1;
        for (int32_t j = 0; j < i; ++j)
            if (SameName(names[static_cast<size_t>(j)], up)) at = j;
        // The first bone has no parent (NAME_None); every other one names a bone that stands before it.
        if (i == 0 ? (up.ComparisonIndex != 0 || up.Number != 0) : at < 0) return false;

        ParamFrame transform(f.transform);
        const uint8_t space = i == 0 ? kComponentSpace : kParentBoneSpace;
        FTransform t{};
        if (!transform.Set<R::FName>(L"InSocketName", bone) || !transform.Set<uint8_t>(L"TransformSpace", space) ||
            !Call(component, transform) || !transform.GetRaw(L"ReturnValue", &t, static_cast<int32_t>(sizeof(t))))
            return false;

        mesh_package::Bone made;
        if (!Ascii(bone, made.name)) return false;
        made.parent = at;
        made.rotation = {t.RotX, t.RotY, t.RotZ, t.RotW};
        made.place = {t.TX, t.TY, t.TZ};
        made.scale = {t.SX, t.SY, t.SZ};
        if (!Finite(made)) return false;
        names.push_back(bone);
        out.push_back(std::move(made));
    }
    return true;
}

}  // namespace

bool ReadSkeleton(void* skinnedMeshComponent, mesh_package::SkeletonData& out) {
    out.clear();
    const Functions* const f = Lookup();
    if (!skinnedMeshComponent || !f) return false;
    if (Read(skinnedMeshComponent, *f, out)) return true;
    out.clear();
    return false;
}

}  // namespace ue_wrap::live_skeleton
