// ue_wrap/core/object_map.h -- a map from a UObject to a value, for a lane that keeps something about each of a few
// objects across ticks. A raw pointer as the key would let an object born at a dead one's address inherit its value; here
// the key is held as a CachedObjRef, so a dead object's entry, or one whose slot a successor took, reads as absent and is
// dropped where it is met. The dead are also swept as the map grows, so it stays the size of what lives. Game thread.

#pragma once

#include "ue_wrap/core/cached_obj_ref.h"

#include <cstddef>
#include <unordered_map>
#include <utility>

namespace ue_wrap {

template <typename V>
class ObjectMap {
public:
    // The value held for `p`, which the caller holds fresh; null when none is.
    V* Find(void* p) {
        const auto it = map_.find(p);
        if (it == map_.end()) return nullptr;
        if (it->second.ref.Is(p)) return &it->second.value;
        map_.erase(it);
        return nullptr;
    }

    // The value held for an address kept since an earlier tick, which is never read: null unless its object is live still and
    // of the running world.
    V* FindKept(void* p) {
        const auto it = map_.find(p);
        return it != map_.end() && it->second.ref.Alive() ? &it->second.value : nullptr;
    }

    // Hold `value` for the live object `p`, unless one is held already. The value held, and whether it is this one.
    std::pair<V*, bool> Emplace(void* p, V value) {
        if (V* const held = Find(p)) return {held, false};
        if (map_.size() >= sweepAt_) {
            DropDead();
            sweepAt_ = map_.size() * 2 < kMinSweep ? kMinSweep : map_.size() * 2;
        }
        Entry& e = map_[p];
        e.ref.Set(p);
        e.value = std::move(value);
        return {&e.value, true};
    }

    // The value held for the live object `p`, a default one when none was.
    V& operator[](void* p) { return *Emplace(p, V{}).first; }

    // Forget `p`: an address, never read, so a dead object's is allowed.
    void Erase(void* p) { map_.erase(p); }

    void DropDead() { std::erase_if(map_, [](const auto& kv) { return !kv.second.ref.Is(kv.first); }); }

    // `fn(void* object, V& value)` for each live object of the running world. It must not add to or erase from the map.
    template <typename Fn>
    void ForEach(Fn&& fn) {
        for (auto& [p, e] : map_)
            if (e.ref.Alive()) fn(p, e.value);
    }

    // The same, dropping the entry where `fn` returns true. It must not add to or erase from the map itself.
    template <typename Fn>
    void EraseIf(Fn&& fn) {
        std::erase_if(map_, [&](auto& kv) { return kv.second.ref.Alive() && fn(kv.first, kv.second.value); });
    }

    // The entries held, a dead object's not yet dropped among them.
    std::size_t Size() const { return map_.size(); }
    bool Empty() const { return map_.empty(); }
    void Clear() {
        map_.clear();
        sweepAt_ = kMinSweep;
    }

private:
    static constexpr std::size_t kMinSweep = 32;
    struct Entry {
        CachedObjRef ref;
        V value{};
    };
    std::unordered_map<void*, Entry> map_;
    std::size_t sweepAt_ = kMinSweep;
};

}  // namespace ue_wrap
