// coop/player/run_end_deliver.cpp -- see coop/player/run_end_deliver.h.

#include "coop/player/run_end_deliver.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/element/registry.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/props/prop_drive_host.h"
#include "coop/props/remote_prop.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/ufunction_hook.h"
#include "ue_wrap/engine/engine_audio.h"
#include "ue_wrap/facts/function_row.h"
#include "ue_wrap/world/world_singleton.h"

#include <cstdlib>
#include <cstring>
#include <string>

namespace coop::run_end_deliver {
namespace {

namespace N  = coop::net;
namespace R  = ue_wrap::reflection;
namespace EL = coop::element;
namespace UH = ue_wrap::ufunction_hook;

UE_FACT_FN(kRowSound2D, "run_end_deliver", L"GameplayStatics", L"PlaySound2D", Declared);

N::Session* g_session = nullptr;
ue_wrap::CachedObjRef g_unwise;  // HOST: the unwise Ariral last fed a varg
int g_owner = 0;                 // HOST: the slot that fed it (0 the host)
bool g_sentThis = false;         // HOST: this ending was sent to its owner
bool g_armed = false;            // HOST: a fed varg's ending is in flight on g_unwise
void* g_soundFn = nullptr;       // HOST: PlaySound2D, its pre hook armed while a client's ending runs here
int32_t g_ctxOff = -1;
Counts g_counts;

bool Off() {
    static const bool v = coop::config::ResolveFlag(coop::config_registry::rows::run_end_deliver_off);
    return v;
}
bool IsHost() { return g_session && g_session->connected() && g_session->role() == N::Role::Host; }
bool IsClient() { return g_session && g_session->connected() && g_session->role() == N::Role::Client; }

// HOST: the unwise Ariral's sting, while its ending is a client's, is not played on the host.
ue_wrap::script_gate::Verdict OnSound2DPre(void*, void*, const uint8_t* parms) {
    void* ctx = nullptr;
    if (parms && g_ctxOff >= 0) std::memcpy(&ctx, parms + g_ctxOff, sizeof(ctx));
    if (!ctx || !g_unwise.Is(ctx) || g_owner == 0) return ue_wrap::script_gate::Verdict::Run;
    ++g_counts.silenced;
    return ue_wrap::script_gate::Verdict::Cancel;
}
void ArmSound(bool on) {
    if (g_soundFn) UH::SetArmed(g_soundFn, &OnSound2DPre, on);
}

}  // namespace

void Install(N::Session* session) {
    g_session = session;
    if (g_soundFn) return;
    const ue_wrap::facts::Resolved fn = ue_wrap::facts::Resolve(kRowSound2D);
    if (!fn.Fn() || !UH::InstallPreHook(fn, &OnSound2DPre, /*armed=*/false)) return;
    g_soundFn = fn.Fn();
    g_ctxOff = R::FindParamOffset(g_soundFn, L"WorldContextObject");
    UE_LOGI("run_end_deliver: a client's run-ending run on the host's copy is that client's (sting hook %s)",
            g_ctxOff >= 0 ? "ready" : "without its context");
}

void NoteUnwiseHit(void* unwise, void* other) {
    if (!IsHost() || !unwise || !other || R::ClassNameOf(other) != L"prop_varg_C") return;
    int slot = coop::remote_prop::DrivingSlotOf(other);
    if (slot < 0) {
        const EL::ElementId eid = EL::Registry::Get().EidForActor(other);
        slot = eid == EL::kInvalidId ? 0 : coop::prop_drive_host::ClientSyncerOf(static_cast<uint32_t>(eid));
    }
    static const int s_force = [] {
        const std::string v = coop::config::ReadEnv("VOTVCOOP_UNWISE_FEEDER");
        return v.empty() ? -1 : std::atoi(v.c_str());
    }();
    if (s_force >= 0) slot = s_force;   // the drill's stand-in for a client's throw
    if (g_armed && g_unwise.Is(unwise)) return;   // its own sprayed vargs hit it again: the first feed owns the ending
    g_armed = true;
    g_unwise.Set(unwise);
    g_owner = slot > 0 && slot < N::kMaxPeers && g_session->IsSlotReady(slot) ? slot : 0;
    g_sentThis = false;
    ArmSound(g_owner != 0 && !Off());
    UE_LOGI("run_end_deliver: HOST the unwise Ariral was fed a varg by slot %d", g_owner);
}

bool Divert(void* author) {
    if (!IsHost() || Off() || !author || g_owner == 0 || !g_unwise.Is(author)) return false;
    ++g_counts.diverted;
    if (!g_sentThis) {
        g_sentThis = true;
        N::RunEndDeliverPayload p{};
        p.kind = N::kRunEndUnwise;
        if (g_session->SendReliableToSlot(static_cast<uint8_t>(g_owner), N::ReliableKind::RunEndDeliver, &p, sizeof(p)))
            ++g_counts.sent;
        UE_LOGI("run_end_deliver: HOST the unwise Ariral's ending is slot %d's -- sent there, the host's refused unrevived",
                g_owner);
    }
    return true;
}

void Finish(void* author) {
    if (!IsHost() || !author || R::ClassNameOf(author) != L"prop_unwiseArir_C") return;
    ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(author), L"K2_DestroyActor"));
    const bool gone = f.valid() && ue_wrap::Call(author, f);
    if (gone) ++g_counts.finished;
    if (g_unwise.Is(author)) {
        g_unwise.Set(nullptr);
        g_armed = false;
        g_owner = 0;
        ArmSound(false);
    }
    UE_LOGI("run_end_deliver: HOST the unwise Ariral's ending ends its varg loop -- the Ariral is destroyed (ok=%d)", gone ? 1 : 0);
}

void OnDeliver(uint8_t kind) {
    if (!IsClient() || kind != N::kRunEndUnwise) return;
    void* unwise = nullptr;
    for (void* u : ue_wrap::object_index::InstancesOf(L"prop_unwiseArir_C"))
        if (u && R::IsLive(u) && !R::NameStartsWith(R::NameOf(u), L"Default__")) { unwise = u; break; }
    void* const ctx = unwise ? unwise : ue_wrap::world_singleton::Gamemode();
    if (void* const sting = R::FindObject(L"toomanymushrooms")) ue_wrap::engine::PlaySound2D(ctx, sting, 10.f, 2.f, 0.f, true);
    void* const cdo = R::FindClassDefaultObject(L"lib_C");
    ue_wrap::ParamFrame f(cdo ? R::FindFunction(R::ClassOf(cdo), L"End") : nullptr);
    const bool ended = f.valid() && f.Set<void*>(L"__WorldContext", ctx) && ue_wrap::Call(cdo, f);
    ++g_counts.delivered;
    UE_LOGI("run_end_deliver: CLIENT the unwise Ariral's ending is this player's (End ran=%d)", ended ? 1 : 0);
}

void OnDisconnect() {
    g_unwise.Set(nullptr);
    g_owner = 0;
    g_sentThis = false;
    g_armed = false;
    ArmSound(false);
}

Counts Read() { return g_counts; }

}  // namespace coop::run_end_deliver
