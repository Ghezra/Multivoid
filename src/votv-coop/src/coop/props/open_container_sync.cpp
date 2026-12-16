// coop/props/open_container_sync.cpp -- see coop/props/open_container_sync.h.

#include "coop/props/open_container_sync.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/element/bind_wait.h"
#include "coop/element/element.h"
#include "coop/element/registry.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/engine/engine_attach.h"
#include "ue_wrap/facts/function_row.h"

#include <algorithm>
#include <cstring>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace coop::open_container_sync {
namespace {

namespace R = ue_wrap::reflection;
namespace E = ue_wrap::engine;
namespace EL = coop::element;
namespace N = coop::net;

namespace sg = ue_wrap::script_gate;

// The container's own seam: its gather calls checkPickup after each prop it glues, and its let-go after it empties.
UE_FACT_FN(kRowCheckPickup, "open_container_sync", L"prop_openContainer_C", L"checkPickup", Declared);
constexpr int kTag = 0x4F430001;  // 'OC' 1
constexpr uint16_t kStateKind = static_cast<uint16_t>(coop::net::ReliableKind::OpenContainerState);
coop::net::Session* g_session = nullptr;
bool g_watched = false, g_settled = false;

uint32_t EidOf(void* actor) {
    const EL::ElementId e = EL::Registry::Get().EidForActor(actor);
    return e == EL::kInvalidId ? 0u : static_cast<uint32_t>(e);
}
void* ActorOf(uint32_t eid) { return eid ? EL::LiveActorOfType(static_cast<EL::ElementId>(eid), EL::ElementType::Prop) : nullptr; }

// The container's `itemsInside` (a TArray of actors): each live one's element id, sorted, at most the payload's room.
std::vector<uint32_t> GluedOf(void* container) {
    std::vector<uint32_t> out;
    const int32_t off = R::FindPropertyOffset(R::ClassOf(container), L"itemsInside");
    if (off < 0) return out;
    struct Arr {
        void** data;
        int32_t num;
        int32_t max;
    };
    const Arr* const a = reinterpret_cast<const Arr*>(static_cast<const char*>(container) + off);
    if (!a->data || a->num <= 0 || a->num > 4096) return out;
    for (int32_t i = 0; i < a->num && out.size() < N::kOpenContainerItems; ++i) {
        void* const item = a->data[i];
        void* parent = nullptr;
        // A prop it let go of stays listed until its next gather: only one still attached to it is glued.
        if (!item || !R::IsLive(item) || !E::GetAttachParentActor(item, parent) || parent != container) continue;
        if (const uint32_t e = EidOf(item)) out.push_back(e);
    }
    std::sort(out.begin(), out.end());
    return out;
}

N::OpenContainerStatePayload Make(uint32_t eid, const std::vector<uint32_t>& items) {
    N::OpenContainerStatePayload p{};
    p.containerEid = eid;
    p.count = static_cast<uint16_t>(items.size());
    for (size_t i = 0; i < items.size(); ++i) p.items[i] = items[i];
    return p;
}

void ForEachContainer(void (*fn)(void* ctx, void* obj, int32_t), void* ctx) {
    static void* s_base = nullptr;
    if (!s_base) s_base = ue_wrap::object_index::ClassByName(L"prop_openContainer_C");
    if (s_base) ue_wrap::object_index::ForEachInstanceOfKind(s_base, fn, ctx);
}

// ---- the host ----------------------------------------------------------------------------------
std::unordered_map<uint32_t, std::vector<uint32_t>> g_sent;
std::unordered_map<uint32_t, void*> g_dirty;  // containers whose checkPickup ran since the last frame, by eid

void OnCheckPickupPost(const sg::Call& c) {
    if (!g_session || g_session->role() != N::Role::Host || !g_session->connected() || !c.object) return;
    if (const uint32_t eid = EidOf(c.object)) g_dirty[eid] = c.object;
}

// Every live container's glued props, as they stand now: a joiner's world-ready reads them, so a container glued
// before the session (its save's glueInside) or between joins is named too.
void Refresh() {
    std::vector<void*> all;
    ForEachContainer([](void* ctx, void* obj, int32_t) { static_cast<std::vector<void*>*>(ctx)->push_back(obj); }, &all);
    g_sent.clear();
    for (void* c : all) {
        if (!c || !R::IsLive(c) || R::NameStartsWith(R::NameOf(c), L"Default__")) continue;
        if (const uint32_t eid = EidOf(c)) {
            std::vector<uint32_t> items = GluedOf(c);
            if (!items.empty()) g_sent[eid] = std::move(items);
        }
    }
}

// Each container whose glue changed this frame: its glued props, sent when they differ from what was sent.
void HostSendDirty(N::Session& s) {
    for (const auto& [eid, c] : g_dirty) {
        if (!R::IsLive(c) || EidOf(c) != eid) {
            g_sent.erase(eid);
            continue;
        }
        std::vector<uint32_t> items = GluedOf(c);
        auto it = g_sent.find(eid);
        if (it == g_sent.end() ? items.empty() : it->second == items) continue;
        const N::OpenContainerStatePayload p = Make(eid, items);
        if (!s.SendReliable(N::ReliableKind::OpenContainerState, &p, sizeof(p))) continue;
        UE_LOGI("open_container_sync: HOST container eid=%u holds %zu glued prop(s) -- sent to every peer", eid, items.size());
        g_sent[eid] = std::move(items);
    }
    g_dirty.clear();
}

// ---- the client --------------------------------------------------------------------------------
// Each container's glued props as the host last named them, and the copies this machine attached to it.
std::unordered_map<uint32_t, std::vector<uint32_t>> g_want;
std::unordered_map<uint32_t, std::unordered_set<uint32_t>> g_attached;

// Glues the copies the host named; returns the eids (container or item) with no actor here.
std::vector<uint32_t> Apply(uint32_t containerEid) {
    void* const c = ActorOf(containerEid);
    if (!c) return {containerEid};
    std::vector<uint32_t> missing;
    const std::vector<uint32_t>& want = g_want[containerEid];
    std::unordered_set<uint32_t>& have = g_attached[containerEid];
    for (auto it = have.begin(); it != have.end();) {
        if (std::find(want.begin(), want.end(), *it) != want.end()) {
            ++it;
            continue;
        }
        void* const item = ActorOf(*it);
        void* parent = nullptr;
        if (item && E::GetAttachParentActor(item, parent) && parent == c) {
            E::DetachActorFromParent(item);
            UE_LOGI("open_container_sync: CLIENT eid=%u let go of by container eid=%u", *it, containerEid);
        }
        it = have.erase(it);
    }
    for (uint32_t e : want) {
        if (have.count(e)) continue;
        void* const item = ActorOf(e);
        if (!item) {
            missing.push_back(e);
            continue;
        }
        void* parent = nullptr;
        if (!(E::GetAttachParentActor(item, parent) && parent == c)) {
            E::SetActorSimulatePhysics(item, false);
            if (!E::AttachActorToActorKeepWorld(item, c, false)) continue;
        }
        have.insert(e);
        UE_LOGI("open_container_sync: CLIENT eid=%u glued to container eid=%u", e, containerEid);
    }
    return missing;
}

void ReplayState(const uint8_t* bytes, size_t n, int) {
    if (n != sizeof(N::OpenContainerStatePayload)) return;
    N::OpenContainerStatePayload p{};
    std::memcpy(&p, bytes, sizeof p);
    OnState(p);
}

}  // namespace

void Install(coop::net::Session* session) {
    g_session = session;
    if (!g_watched && !(g_watched = sg::WatchName(kRowCheckPickup, kTag, nullptr, &OnCheckPickupPost)))
        UE_LOGE("open_container_sync: the gate took no watch on checkPickup");
}

void Tick(coop::net::Session& session) {
    if (!g_settled) {
        sg::ResolvePendingNames();
        g_settled = g_watched && sg::NameWatchSettled(kRowCheckPickup, kTag);
        if (g_settled && !sg::NameWatchLive(kRowCheckPickup, kTag))
            UE_LOGE("open_container_sync: no watch on checkPickup -- an open container's glue stays the host's alone");
    }
    if (session.connected() && session.role() == N::Role::Host && !g_dirty.empty()) HostSendDirty(session);
}

void OnState(const coop::net::OpenContainerStatePayload& p) {
    if (!g_session || g_session->role() != N::Role::Client || p.count > N::kOpenContainerItems) return;
    // Dev red of the sibling drill, never set: the host's glue is not applied here.
    static const bool applyOff = coop::config::ResolveFlag(::coop::config_registry::rows::open_container_apply_off);
    if (applyOff) return;
    g_want[p.containerEid].assign(p.items, p.items + p.count);
    // A copy whose bind was deferred takes the state again when it binds; one never marked is not coming.
    for (const uint32_t e : Apply(p.containerEid)) {
        if (EL::bind_wait::IsDeferred(e)) EL::bind_wait::Hold(e, kStateKind, 0, &ReplayState, &p, sizeof p, true);
        else UE_LOGW("open_container_sync: CLIENT eid=%u of container eid=%u has no copy here", e, p.containerEid);
    }
}

void SendJoin(int slot) {
    if (!g_session || g_session->role() != N::Role::Host) return;
    Refresh();
    int sent = 0;
    for (const auto& [eid, items] : g_sent) {
        if (items.empty()) continue;
        const N::OpenContainerStatePayload p = Make(eid, items);
        if (g_session->SendReliableToSlot(slot, N::ReliableKind::OpenContainerState, &p, sizeof(p))) ++sent;
    }
    if (sent) UE_LOGI("open_container_sync: %d container(s) with glued props sent to joiner slot %d", sent, slot);
}

void OnDisconnect() {
    g_sent.clear();
    g_want.clear();
    g_attached.clear();
    g_dirty.clear();
}

}  // namespace coop::open_container_sync
