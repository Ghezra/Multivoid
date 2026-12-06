// src/coop/dev/entity_probe_20.cpp -- part 20 of entity_probe (see coop/dev/entity_probe.h); its arms are told where each is
// defined. TEST-ONLY.

#include "entity_probe_detail.h"   // co-located private header

namespace coop::dev::entity_probe::detail {

// VOTVCOOP_ENTITY_PROBE=skerf: the skerfuro (Ghezra/Multivoid issue 76). HOST 40 s: an Omega spawned. Every peer, 50 s: the
// Kerfus possessor's own skerfuro, which a client refuses. HOST 52 s: its view turned away, so the Omega it picked goes
// unseen and the event runs. Every peer, each 3 s from 45 s (`[SKERF]`): the live Omegas' places and each possessor's pick.
bool SkerfMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "skerf";
    return v;
}

void SkerfStep(bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static int s_step = 0;
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        coop::dev::spawn_npc::SpawnKerfurOmega();
        UE_LOGI("[SKERF] host: an Omega spawned");
    }
    static bool s_rolled = false;
    if (!s_rolled && t >= 50000u) {
        s_rolled = true;
        int ran = 0, n = 0;
        for (void* p : R::FindObjectsByClass(L"kerfusPossessor_C")) {
            if (!p || !R::IsLive(p) || R::NameStartsWith(R::NameOf(p), L"Default__")) continue;
            ++n;
            ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(p), L"skerfuro"));
            if (f.valid() && ue_wrap::Call(p, f)) ++ran;
        }
        UE_LOGI("[SKERF] %s: skerfuro called on %d of %d possessor(s)", host ? "host" : "client", ran, n);
    }
    if (host && s_step == 1 && t >= 52000u) {
        s_step = 2;
        void* const ctl = E::GetController(me);
        ue_wrap::FRotator r = ctl ? E::GetControlRotation(ctl) : ue_wrap::FRotator{};
        r.Yaw += 180.f;
        r.Pitch = 80.f;
        if (ctl) E::SetControlRotation(ctl, r);
        UE_LOGI("[SKERF] host: looks away (ok=%d)", ctl ? 1 : 0);
    }
    static uint64_t s_report = 0;
    if (t < 45000u || t > 120000u || t < s_report) return;
    s_report = t + 3000u;
    std::string out;
    for (void* o : R::FindObjectsByClass(L"kerfurOmega_C")) {
        ue_wrap::FVector q{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, q)) continue;
        char b[96];
        std::snprintf(b, sizeof(b), " %p(%.0f,%.0f,%.0f)", o, q.X, q.Y, q.Z);
        out += b;
    }
    std::string picks;
    for (void* p : R::FindObjectsByClass(L"kerfusPossessor_C")) {
        if (!p || !R::IsLive(p) || R::NameStartsWith(R::NameOf(p), L"Default__")) continue;
        void* const* const pick = ProbeRef(p, L"kerfuOm");
        char b[48];
        std::snprintf(b, sizeof(b), " %p", pick ? *pick : nullptr);
        picks += b;
    }
    UE_LOGI("[SKERF] %s t=%llu: Omegas%s; possessor picks%s", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u),
            out.c_str(), picks.c_str());
    if (host && t >= 117000u) UE_LOGI("[ENTITY] done");
}

}  // namespace coop::dev::entity_probe::detail
