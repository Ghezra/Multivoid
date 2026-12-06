// src/coop/dev/entity_probe_20.cpp -- part 20 of entity_probe (see coop/dev/entity_probe.h); its arms are told where each is
// defined. TEST-ONLY.

#include "entity_probe_detail.h"   // co-located private header

#include "ue_wrap/desk/console_desk.h"
#include "ue_wrap/desk/phys_mods.h"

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

// VOTVCOOP_ENTITY_PROBE=radarmod: the radar's module slots (Ghezra/Multivoid issue 74). HOST 50 s: a colour module spawned and
// put in the radar's first slot by its own setUpgSlot, as a dropped module's overlap does. Slot 1, 58 s: the same on its copy,
// which a client refuses. HOST 60 s: slot 1 sent before the radar. Slot 1, 66 s: its pull of the host's module (lookAtSlot and lookAtModule set, its action 4). Every
// peer, each 3 s from 45 s (`[RADARMOD]`): the radar's four slots.
bool RadarModMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "radarmod";
    return v;
}

namespace {
void* Radar() {
    for (void* r : R::FindObjectsByClass(L"panel_radar_C"))
        if (r && R::IsLive(r) && !R::NameStartsWith(R::NameOf(r), L"Default__")) return r;
    return nullptr;
}
std::string RadarSlots(void* radar) {
    struct Arr {
        uint8_t* data;
        int32_t num, max;
    };
    const int32_t off = radar ? R::FindPropertyOffset(R::ClassOf(radar), L"upgrades") : -1;
    if (off < 0) return "unread";
    const Arr* const a = reinterpret_cast<const Arr*>(static_cast<char*>(radar) + off);
    std::string out;
    for (int32_t i = 0; i < a->num && i < 8; ++i) out += std::to_string(a->data[i]) + (i + 1 < a->num ? "," : "");
    return out;
}
// A colour module, spawned at the radar and put in its first slot by the radar's own setUpgSlot.
bool PlugColours(void* radar, const char* who) {
    void** const mesh = radar ? ProbeRef(radar, L"meshModule1") : nullptr;
    ue_wrap::FVector at{};
    if (!mesh || !*mesh || !E::TryGetActorLocation(radar, at)) return false;
    void* const module = SpawnStamped(L"prop_physModule_radarColors_C", ue_wrap::FVector{at.X, at.Y, at.Z + 80.f});
    ue_wrap::ParamFrame f(module ? R::FindDispatchFunctionCached(R::ClassOf(radar), L"setUpgSlot") : nullptr);
    const bool ran = f.valid() && f.Set<void*>(L"upgrade", module) && f.Set<void*>(L"slotComponent", *mesh) && ue_wrap::Call(radar, f);
    UE_LOGI("[RADARMOD] %s: a colour module put in the radar's first slot (ran=%d)", who, ran ? 1 : 0);
    return ran;
}
}  // namespace

void RadarModStep(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    void* const radar = Radar();
    static int s_step = 0;
    if (host && s_step == 0 && t >= 50000u) {
        s_step = 1;
        PlugColours(radar, "host");
    } else if (host && s_step == 1 && t >= 60000u && radar) {
        // Slot 1 sent to stand before the radar, as the pull's reach asks.
        s_step = 2;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(radar, at);
        const ue_wrap::FVector fwd = E::GetActorForwardVector(radar);
        coop::teleport_client::OrderToPose(session, 1, ue_wrap::FVector{at.X + fwd.X * 150.f, at.Y + fwd.Y * 150.f, at.Z + 60.f},
                                           ue_wrap::FRotator{});
        UE_LOGI("[RADARMOD] host: slot 1 sent before the radar");
    }
    if (slot1 && s_step == 0 && t >= 58000u) {
        s_step = 2;
        PlugColours(radar, "client");
    } else if (slot1 && s_step == 2 && t >= 66000u && radar) {
        s_step = 3;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(radar, at);
        int32_t off = -1;
        uint8_t mask = 0;
        if (R::FindBoolProperty(R::ClassOf(radar), L"lookAtSlot", off, mask) && off >= 0) static_cast<uint8_t*>(radar)[off] |= mask;
        const int32_t mo = R::FindPropertyOffset(R::ClassOf(radar), L"lookAtModule");
        const int32_t uo = R::FindPropertyOffset(R::ClassOf(radar), L"upgrades");
        uint8_t first = 0;
        if (uo >= 0) {
            const uint8_t* const data = *reinterpret_cast<uint8_t* const*>(static_cast<char*>(radar) + uo);
            first = data ? data[0] : 0;
        }
        if (mo >= 0) static_cast<uint8_t*>(radar)[mo] = first;
        const bool ran = ue_wrap::prop_use::CallActionOptionIndex(radar, me, nullptr, at, 4, nullptr);
        UE_LOGI("[RADARMOD] client: pulls module %u from the radar (ran=%d)", static_cast<unsigned>(first), ran ? 1 : 0);
    }
    static uint64_t s_report = 0;
    if (t < 45000u || t > 100000u || t < s_report) return;
    s_report = t + 3000u;
    static bool s_listed = false;
    if (!s_listed) {
        s_listed = true;
        for (void* r : R::FindObjectsByClass(L"panel_radar_C")) {
            ue_wrap::FVector q{};
            if (!r || !R::IsLive(r) || R::NameStartsWith(R::NameOf(r), L"Default__")) continue;
            E::TryGetActorLocation(r, q);
            UE_LOGI("[RADARMOD] a radar %p at (%.0f,%.0f,%.0f) slots %s", r, q.X, q.Y, q.Z, RadarSlots(r).c_str());
        }
    }
    UE_LOGI("[RADARMOD] %s t=%llu: radar %p slots %s", host ? "host" : (slot1 ? "client" : "client2"),
            static_cast<unsigned long long>(t / 1000u), radar, RadarSlots(radar).c_str());
    if (host && t >= 97000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=srvalert: the desk's Server Alert module sounds for every player (Ghezra/Multivoid issue 73). HOST
// 50 s: the module (byte 1) plugged into a free desk slot through the desk's own plugInModule, and the console turned on. HOST
// 60 s: the first whole server broken. The clients say whether their console's server alarm sounded (serverbox_sync's line).
bool SrvAlertMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "srvalert";
    return v;
}

void SrvAlertStep(bool host, uint64_t t) {
    namespace PM = ue_wrap::phys_mods;
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    static uint64_t s_report = 0;
    if (t >= 55000u && t <= 80000u && t >= s_report) {
        s_report = t + 3000u;
        std::vector<void*> boxes;
        ue_wrap::serverbox::ReadServers(boxes);
        int broken = 0;
        for (void* b : boxes)
            if (b && ue_wrap::serverbox::ReadIsBroken(b)) ++broken;
        UE_LOGI("[SRVALERT] %s t=%llu: broken %d of %zu", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), broken,
                boxes.size());
    }
    void* const desk = ue_wrap::console_desk::EnsureResolved() ? ue_wrap::console_desk::Instance() : nullptr;
    static bool s_on = false;
    if (!s_on && t >= 50000u && desk) {   // the console on, on every peer, as a powered desk's
        s_on = true;
        int32_t off = -1;
        uint8_t mask = 0;
        if (R::FindBoolProperty(R::ClassOf(desk), L"active_console", off, mask) && off >= 0) static_cast<uint8_t*>(desk)[off] |= mask;
    }
    if (!host) return;
    static int s_step = 0;
    if (s_step == 0 && t >= 50000u && desk && PM::EnsureResolved()) {
        s_step = 1;
        uint8_t mods[PM::kSlots] = {};
        PM::ReadArray(mods);
        int slot = -1;
        for (int i = 0; i < PM::kSlots && slot < 0; ++i)
            if (mods[i] == 0) slot = i;
        void* const cls = PM::ClassForByte(1);
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        void* const module = cls && slot >= 0 ? E::SpawnActor(cls, ue_wrap::FVector{at.X, at.Y, at.Z + 50.f}) : nullptr;
        // The desk refuses a module plugged while it runs unless cold swap is off (the physmods drill's guard).
        int32_t co = -1;
        uint8_t cm = 0;
        const bool haveCold = R::FindBoolProperty(R::ClassOf(desk), L"coldswapEnabled", co, cm) && co >= 0;
        const bool wasCold = haveCold && (static_cast<uint8_t*>(desk)[co] & cm);
        if (haveCold) static_cast<uint8_t*>(desk)[co] &= static_cast<uint8_t>(~cm);
        const bool plugged = module && PM::IsModuleAllowed(1) && PM::CallPlugInModule(desk, module, slot, me);
        if (haveCold && wasCold) static_cast<uint8_t*>(desk)[co] |= cm;
        int32_t off = -1;
        uint8_t mask = 0;
        if (R::FindBoolProperty(R::ClassOf(desk), L"active_console", off, mask) && off >= 0) static_cast<uint8_t*>(desk)[off] |= mask;
        uint8_t after[PM::kSlots] = {};
        PM::ReadArray(after);
        UE_LOGI("[SRVALERT] host: the Server Alert module into desk slot %d (plugged=%d; the array now %u,%u,%u,%u), the console on", slot,
                plugged ? 1 : 0, after[0], after[1], after[2], after[3]);
    } else if (s_step == 1 && t >= 60000u) {
        s_step = 2;
        std::vector<void*> boxes;
        ue_wrap::serverbox::ReadServers(boxes);
        bool broke = false;
        // The server breaker's own path, break_type(its type), which calls the console's Server Alert (breakServer does not).
        for (void* b : boxes) {
            if (broke || !b || ue_wrap::serverbox::ReadIsBroken(b)) continue;
            const int32_t to = R::FindPropertyOffset(R::ClassOf(b), L"type");
            ue_wrap::ParamFrame f(to >= 0 ? R::FindDispatchFunctionCached(R::ClassOf(b), L"break_type") : nullptr);
            if (f.valid() && f.Set<int32_t>(L"type", *reinterpret_cast<int32_t*>(static_cast<char*>(b) + to)) && ue_wrap::Call(b, f))
                broke = ue_wrap::serverbox::ReadIsBroken(b);   // a resistant box stays whole
        }
        UE_LOGI("[SRVALERT] host: a server broken (ok=%d)", broke ? 1 : 0);
    }
    if (t >= 80000u && s_step == 2) {
        s_step = 3;
        UE_LOGI("[ENTITY] done");
    }
}

}  // namespace coop::dev::entity_probe::detail
