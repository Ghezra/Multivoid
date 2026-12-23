// coop/creatures/npc_montage_relay.cpp -- see coop/creatures/npc_montage_relay.h.

#include "coop/creatures/npc_montage_relay.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/creatures/erie_hunt_sync.h"
#include "coop/element/element.h"
#include "coop/element/registry.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"

#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/actors/fossilhound.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/fname_utils.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/ufunction_hook.h"
#include "ue_wrap/facts/function_row.h"

#include <atomic>
#include <cstring>
#include <cwctype>
#include <string>
#include <unordered_map>

namespace coop::npc_montage_relay {
namespace {

namespace N  = coop::net;
namespace R  = ue_wrap::reflection;
namespace EL = coop::element;

UE_FACT_FN(kRowPlayMontage, "npc_montage_relay", L"PlayMontageCallbackProxy", L"CreateProxyObjectForPlayMontage",
           Declared);

// Classes whose montages cross on a lane of their own (by a lowercase part of the class name): the Geom Octa's
// (GeomOctaEvent runs the copy's own graph), the kerfurs' pat, the wisps' attacks and tears, the Igetis, the pyramid
// and the Soltomia.
constexpr const wchar_t* kOwnLane[] = {L"geomocta", L"kerfur", L"wisp", L"igetis", L"piramid", L"soltomia"};

// What the class's graph runs on the montage's own start besides the montage, which the copy's parked graph does not:
// the fossilhound's bite (its only montage) activates its `scr` scream.
struct AfterPlay {
    const wchar_t* cls;
    bool (*run)(void* actor);
};
constexpr AfterPlay kAfterPlay[] = {
    {L"fossilhound_C", &ue_wrap::fossilhound::Scream},
};

std::atomic<N::Session*> g_session{nullptr};
bool g_hooked = false, g_refused = false;
uint32_t g_sent = 0, g_ownStopped = 0, g_played = 0, g_after = 0;

// The proxies the call returned since the last tick: read there, off the engine call the hook runs inside.
struct Pending {
    void* proxy;
    int32_t idx;
};
constexpr size_t kPendingCap = 64;
Pending g_pending[kPendingCap];
size_t g_pendingN = 0;

bool OwnLane(void* actor) {
    std::wstring n = R::ClassNameOf(actor);
    for (wchar_t& ch : n) ch = static_cast<wchar_t>(std::towlower(ch));
    for (const wchar_t* part : kOwnLane)
        if (n.find(part) != std::wstring::npos) return true;
    return false;
}

// The Npc element `actor` is, or kInvalidId.
EL::ElementId NpcEid(void* actor) {
    if (!actor || !R::IsLive(actor)) return EL::kInvalidId;
    const EL::Registry& reg = EL::Registry::Get();
    const EL::ElementId eid = reg.EidForActor(actor);
    const EL::Element* el = eid == EL::kInvalidId ? nullptr : reg.Get(eid);
    return el && el->GetType() == EL::ElementType::Npc ? eid : EL::kInvalidId;
}

void Narrow(const std::wstring& w, char* out, size_t cap) {
    size_t i = 0;
    for (; i + 1 < cap && i < w.size(); ++i) out[i] = w[i] < 128 ? static_cast<char>(w[i]) : '?';
    out[i] = 0;
}

std::wstring Widen(const char* s, size_t cap) {
    std::wstring w;
    for (size_t i = 0; i < cap && s[i]; ++i) w.push_back(static_cast<wchar_t>(static_cast<unsigned char>(s[i])));
    return w;
}

bool ClassIsNamed(void* obj, const wchar_t* name) {
    int hops = 0;
    for (void* cls = obj ? R::ClassOf(obj) : nullptr; cls && hops < 8; cls = R::SuperStructOf(cls), ++hops)
        if (R::ToString(R::NameOf(cls)) == name) return true;
    return false;
}

void OnPlayPost(void* /*context*/, void* /*source*/, void* proxy) {
    if (!proxy || g_pendingN >= kPendingCap) return;
    g_pending[g_pendingN++] = Pending{proxy, R::InternalIndexOf(proxy)};
}

// The proxy's anim instance: UPlayMontageCallbackProxy keeps it as its first member after its five delegates, a
// TWeakObjectPtr {index, serial} (PlayMontageCallbackProxy.h), checked here to be an AnimInstance.
void* AnimOf(void* proxy) {
    static int32_t s_off = -2;
    if (s_off == -2) {
        const int32_t last = R::FindPropertyOffset(R::ClassOf(proxy), L"OnNotifyEnd");
        s_off = last >= 0 ? last + 16 : -1;
    }
    if (s_off < 0) return nullptr;
    int32_t weak[2];
    std::memcpy(weak, static_cast<uint8_t*>(proxy) + s_off, sizeof(weak));
    void* const anim = R::ResolveWeakObject(weak[0], weak[1]);
    return anim && ClassIsNamed(anim, L"AnimInstance") ? anim : nullptr;
}

void* CallObj(void* self, const wchar_t* fn, void* montage = nullptr) {
    ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(self), fn));
    if (!f.valid() || (montage && !f.Set<void*>(L"Montage", montage)) || !ue_wrap::Call(self, f)) return nullptr;
    return f.Get<void*>(L"ReturnValue");
}

float CallFloat(void* self, const wchar_t* fn, void* montage) {
    ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(self), fn));
    if (!f.valid() || !f.Set<void*>(L"Montage", montage) || !ue_wrap::Call(self, f)) return 0.f;
    return f.Get<float>(L"ReturnValue");
}

void Drain(N::Session& s) {
    const size_t n = g_pendingN;
    g_pendingN = 0;
    for (size_t i = 0; i < n; ++i) {
        void* const proxy = g_pending[i].proxy;
        if (!R::IsLive(proxy) || R::InternalIndexOf(proxy) != g_pending[i].idx) continue;
        void* const anim = AnimOf(proxy);
        void* const mesh = anim ? CallObj(anim, L"GetOwningComponent") : nullptr;
        void* const owner = mesh ? R::OuterOf(mesh) : nullptr;
        if (s.role() == N::Role::Host && coop::erie_hunt_sync::OnZoneMontage(owner)) continue;   // the Erie zone's rise
        const EL::ElementId eid = NpcEid(owner);
        if (eid == EL::kInvalidId || OwnLane(owner)) continue;
        void* const montage = CallObj(anim, L"GetCurrentActiveMontage");
        if (!montage) continue;
        if (s.role() == N::Role::Client) {
            // The copy's own decision: the host's start is the one this copy plays.
            ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(anim), L"Montage_Stop"));
            const bool stopped = f.valid() && f.Set<float>(L"InBlendOutTime", 0.f) && f.Set<void*>(L"Montage", montage) &&
                                 ue_wrap::Call(anim, f);
            if (++g_ownStopped <= 3 || (g_ownStopped % 100) == 0)
                UE_LOGI("npc_montage: this copy's own montage on %ls stopped (ok=%d, #%u) -- the host's plays",
                        R::ClassNameOf(owner).c_str(), stopped ? 1 : 0, g_ownStopped);
            continue;
        }
        N::NpcMontagePayload p{};
        p.eid = eid;
        p.rate = CallFloat(anim, L"Montage_GetPlayRate", montage);
        p.start = CallFloat(anim, L"Montage_GetPosition", montage);
        Narrow(R::ToString(R::NameOf(mesh)), p.component, sizeof(p.component));
        Narrow(R::ToString(R::NameOf(montage)), p.montage, sizeof(p.montage));
        {
            ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(anim), L"Montage_GetCurrentSection"));
            if (f.valid() && f.Set<void*>(L"Montage", montage) && ue_wrap::Call(anim, f))
                Narrow(R::ToString(f.Get<R::FName>(L"ReturnValue")), p.section, sizeof(p.section));
        }
        const bool sent = s.SendReliable(N::ReliableKind::NpcMontage, &p, sizeof(p));
        if (++g_sent <= 5 || (g_sent % 100) == 0)
            UE_LOGI("npc_montage: %ls (eid %u) starts %s on %s, section %s at %.2f s (sent=%d, #%u)",
                    R::ClassNameOf(owner).c_str(), eid, p.montage, p.component, p.section, p.start, sent ? 1 : 0, g_sent);
    }
}

void* Field(void* o, const std::wstring& name) {
    const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), name.c_str()) : -1;
    void* const v = off >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(o) + off) : nullptr;
    return v && R::IsLive(v) ? v : nullptr;
}

// CLIENT: a montage by name, found once: R::FindObject walks every object (~3 ms), and a zombie horde starts dozens of
// montages a second. A cached montage is checked live before each use and looked up again if it went.
void* MontageByName(const std::wstring& name) {
    static std::unordered_map<std::wstring, ue_wrap::CachedObjRef> s_cache;
    auto it = s_cache.find(name);
    if (it != s_cache.end() && it->second.Alive()) return it->second.Get();
    void* const m = R::FindObject(name.c_str(), L"AnimMontage");
    if (m) s_cache[name].Set(m);
    return m;
}

}  // namespace

void Install(N::Session* session) { g_session.store(session, std::memory_order_release); }

void Tick() {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    if (!s) return;
    if (!g_hooked && !g_refused) {
        const ue_wrap::facts::Resolved fn = ue_wrap::facts::Resolve(kRowPlayMontage);
        if (!fn) return;
        if (!ue_wrap::ufunction_hook::InstallPostHook(fn, &OnPlayPost)) {
            g_refused = true;
            UE_LOGE("npc_montage: no post hook on CreateProxyObjectForPlayMontage -- a creature's montages play where its "
                    "graph runs alone");
            return;
        }
        g_hooked = true;
        UE_LOGI("npc_montage: a creature's montage starts are watched");
    }
    if (!s->connected()) {
        g_pendingN = 0;
        return;
    }
    Drain(*s);
}

void OnReliable(const N::NpcMontagePayload& p) {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    if (!s || s->role() != N::Role::Client) return;
    const EL::Element* el = EL::Registry::Get().Get(p.eid);
    void* const actor = el ? el->GetActor() : nullptr;
    if (!actor || !R::IsLive(actor)) return;   // no copy here yet: a start is not replayed
    const std::wstring comp = Widen(p.component, sizeof(p.component));
    void* mesh = Field(actor, comp);
    if (!mesh && comp == L"CharacterMesh0") mesh = Field(actor, L"Mesh");
    static void* s_getAnim = nullptr;
    static void* s_play = nullptr;
    static void* s_jump = nullptr;
    if (!s_getAnim)
        if (void* sk = R::FindClass(L"SkeletalMeshComponent")) s_getAnim = R::FindFunction(sk, L"GetAnimInstance");
    if (!s_play || !s_jump)
        if (void* ai = R::FindClass(L"AnimInstance")) {
            s_play = R::FindFunction(ai, L"Montage_Play");
            s_jump = R::FindFunction(ai, L"Montage_JumpToSection");
        }
    void* anim = nullptr;
    if (mesh && s_getAnim) {
        ue_wrap::ParamFrame g(s_getAnim);
        if (g.valid() && ue_wrap::Call(mesh, g)) anim = g.Get<void*>(L"ReturnValue");
    }
    void* const montage = MontageByName(Widen(p.montage, sizeof(p.montage)));
    bool played = false, jumped = false;
    if (anim && montage && s_play) {
        ue_wrap::ParamFrame f(s_play);
        if (f.valid()) {
            f.Set<void*>(L"MontageToPlay", montage);
            f.Set<float>(L"InPlayRate", p.rate > 0.f ? p.rate : 1.f);
            f.Set<float>(L"InTimeToStartMontageAt", p.start);
            played = ue_wrap::Call(anim, f);
        }
        const std::wstring section = Widen(p.section, sizeof(p.section));
        if (played && s_jump && !section.empty() && section != L"None") {
            ue_wrap::ParamFrame j(s_jump);
            if (j.valid()) {
                j.Set<R::FName>(L"SectionName", ue_wrap::fname_utils::StringToFName(section));
                j.Set<void*>(L"Montage", montage);
                jumped = ue_wrap::Call(anim, j);
            }
        }
    }
    // [dev] hound_feedback_off, the creature hit drill's fossilhound red arm: the copy bites in silence, as before.
    static const bool s_afterOff = coop::config::ResolveFlag(coop::config_registry::rows::hound_feedback_off);
    for (const AfterPlay& a : kAfterPlay)
        if (played && !s_afterOff && ClassIsNamed(actor, a.cls)) {
            const bool ran = a.run(actor);
            if (++g_after <= 5 || (g_after % 100) == 0)
                UE_LOGI("npc_montage: %ls's start companion ran here (ok=%d, #%u)", a.cls, ran ? 1 : 0, g_after);
        }
    if (++g_played <= 5 || (g_played % 100) == 0 || !played)
        UE_LOGI("npc_montage: the host's %s on %ls's %s, section %s, played here (mesh=%d anim=%d montage=%d played=%d "
                "jumped=%d)", p.montage, R::ClassNameOf(actor).c_str(), p.component, p.section, mesh ? 1 : 0,
                anim ? 1 : 0, montage ? 1 : 0, played ? 1 : 0, jumped ? 1 : 0);
}

void OnDisconnect() {
    g_pendingN = 0;
    g_session.store(nullptr, std::memory_order_release);
}

}  // namespace coop::npc_montage_relay
