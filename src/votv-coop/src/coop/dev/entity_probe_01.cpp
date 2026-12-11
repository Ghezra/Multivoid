// src/coop/dev/entity_probe_01.cpp -- part 1 of 19 of entity_probe (see coop/dev/entity_probe.h); its arms are told where
// each is defined. TEST-ONLY.

#include "entity_probe_detail.h"   // co-located private header

namespace coop::dev::entity_probe::detail {

constexpr const wchar_t* kAnom[] = {
    L"badSun_C",       L"hexpillar_C",       L"prop_hexpillar_C", L"log_C",             L"npc_goreSlither_C",
    L"theBody_C",      L"prop_wMannequin_C", L"prop_mannequin_C", L"prop_impostor_C",   L"npc_funguy_C",
    L"prop_duende_C",  L"tomtenisse_C",      L"eyer_C",           L"puddle_C",
    L"figura_C",       L"gost_C",            L"skerfuroWalk_C",   L"teleBooth_C",
    L"walkingTree_C",  L"goat_C",            L"centipedeHead_C",  L"npc_zombie_C",      L"npc_zombie_deer_C",
};

bool Armed() {
    static const bool v = !coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE").empty();
    return v;
}

// VOTVCOOP_ENTITY_PROBE=anom: the wiki's Anomalous list instead. Every peer, each 10 s from 30 s (`[ANOM]`): each
// class's count and points (10 m), and the classes owning an EMF, photographic or paranormal part; the host spawns
// and destroys the list's classes as above, but not the Killer Birch nor the Red Void Orb (a raw birch_C or
// npc_orborb_C ends the game, wanting its spawner's stamp). Every peer, at 45 s: the wanderers' own rolls (the log's
// and the sheet ghost's Teleport, the booth's Timer, William's lookPlace), the gamemode's tickerBody and tickerFunguy
// and the Mimic's gen, many times, as each machine's own timers would.
bool Anom() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "anom";
    return v;
}

const wchar_t* const* List() { return Anom() ? kAnom : kClasses; }

bool ListMode() {
    static const bool v = [] {
        const std::string m = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE");
        return m == "1" || m == "anom";
    }();
    return v;
}

size_t ListCount() { return Anom() ? sizeof(kAnom) / sizeof(kAnom[0]) : sizeof(kClasses) / sizeof(kClasses[0]); }

// VOTVCOOP_ENTITY_PROBE=four: the basalt pillars, Wolfgang, the Nisse and the Killer Birch on the game's own paths.
// HOST 40 s: slot 1 beside the basalt stone; CLIENT slot 1, 55 s: its own digUp of it. HOST 70 s: the pillar's `a` at
// 0.95, so its own tick spreads it; 80 s: the cave spawner's cencipede; CLIENT slot 1, 90 s: its own. HOST 100 s: a
// Christmas tree and a Nisse beside it; CLIENT slot 1, 115 s: its tree's night marked and its woken. HOST 130 s: a
// birch, stamped as its spawner does, 25 m behind the host, angry and looked away from, and slot 1 moved into it.
// Every peer, each 10 s to 300 s (`[FOUR]`): each class's count and how many are mirrors.

// VOTVCOOP_ENTITY_PROBE=lamps: a store prop's own on switch. HOST 40 s: a desk lamp, a floor lamp, a beacon, a spotlight
// head, a hot plate (powered, so its heat runs while it is on) and a tripod spotlight (its head's switch), 1.2 m apart
// and 2.5 m before the host. CLIENT slot 1, 60 s: each one's switch on its copy (its right-click, else its radial action
// 4; the plate's is action 8). HOST 80 s: each one's switch on the host's, but the plate's level is stepped (action 5)
// and its switch left on, as a slot that joins after finds it. Every peer, each 5 s to 110 s (`[LAMPS]`): each one's
// switch, and the plate's `powered` and level.
bool Lamps() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "lamps";
    return v;
}

constexpr const wchar_t* kLamps[] = {L"prop_deskLamp_C", L"prop_floorlamp_C", L"prop_beacon_C", L"prop_spotlightHead_C",
                                     L"prop_cookingPad_C", L"prop_spotlight_C"};

// The switched actor of a drill row: the tripod spotlight's is its head, a child actor (its `lighhead`).
void* Target(const wchar_t* c) {
    void* const a = First(c);
    if (!a || std::wcscmp(c, L"prop_spotlight_C") != 0) return a;
    static R::InstanceOffset s_head(L"lighhead");
    const int32_t off = s_head.Of(a);
    void* const h = off >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(a) + off) : nullptr;
    return h && R::IsLive(h) ? h : nullptr;
}

int BoolOf(void* a, const wchar_t* name) {
    int32_t off = -1;
    uint8_t mask = 0;
    if (!a || !R::FindBoolProperty(R::ClassOf(a), name, off, mask)) return -1;
    return (static_cast<const uint8_t*>(a)[off] & mask) ? 1 : 0;
}

int LevelOfPad() {
    void* const a = First(L"prop_cookingPad_C");
    static R::InstanceOffset s_power(L"power");
    const int32_t off = a ? s_power.Of(a) : -1;
    return off >= 0 ? *reinterpret_cast<const int32_t*>(static_cast<const char*>(a) + off) : -1;
}

int ActiveOf(void* a) {
    const int v = BoolOf(a, L"active");
    return v >= 0 ? v : BoolOf(a, L"isActive");
}

// The switch a player presses: the right-click where the prop has one, else its radial action 4.
bool Press(void* a, void* me, uint8_t action) {
    void* f = action ? nullptr : R::FindDispatchFunction(R::ClassOf(a), L"playerHandUse_RMB", nullptr);
    if (!f) {
        ue_wrap::ParamFrame pf(R::FindDispatchFunction(R::ClassOf(a), L"actionOptionIndex", nullptr));
        if (!pf.valid()) return false;
        pf.Set<void*>(L"player", me);
        const uint8_t act = action ? action : 4;
        pf.Set(L"action", act);
        return ue_wrap::Call(a, pf);
    }
    ue_wrap::ParamFrame pf(f);
    if (!pf.valid()) return false;
    pf.Set<void*>(L"player", me);
    return ue_wrap::Call(a, pf);
}

void LampsStep(bool host, uint64_t t) {
    static int s_step = 0;
    void* const me = coop::players::Registry::Get().Local();
    ue_wrap::FVector at{};
    ue_wrap::FRotator rot{};
    if (me) {
        E::TryGetActorLocation(me, at);
        E::TryGetActorRotation(me, rot);
    }
    const float yaw = rot.Yaw * 0.0174532925f;
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        int k = 0;
        for (const wchar_t* c : kLamps) {
            const CR::Resolved rc = CR::ResolveClass(c, CR::AnyFamily(), CR::Load::Immediate);
            const float side = (static_cast<float>(k++) - 2.f) * 120.f;
            const ue_wrap::FVector to{at.X + 250.f * std::cos(yaw) - side * std::sin(yaw),
                                      at.Y + 250.f * std::sin(yaw) + side * std::cos(yaw), at.Z};
            void* const a = rc.cls ? E::SpawnActor(rc.cls, to) : nullptr;
            int32_t off = -1;
            uint8_t mask = 0;
            if (a && std::wcscmp(c, L"prop_cookingPad_C") == 0 && R::FindBoolProperty(R::ClassOf(a), L"powered", off, mask)) {
                static_cast<uint8_t*>(a)[off] |= mask;  // as a plugged cord leaves it
                void* const upd = R::FindDispatchFunction(R::ClassOf(a), L"upd", nullptr);
                if (upd) R::CallFunction(a, upd, nullptr);
            }
            UE_LOGI("[LAMPS] host: %ls spawned=%d", c, a ? 1 : 0);
        }
    }
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    if ((slot1 && s_step == 0 && t >= 60000u) || (host && s_step == 1 && t >= 80000u)) {
        s_step = host ? 2 : 1;
        for (const wchar_t* c : kLamps) {
            const bool pad = std::wcscmp(c, L"prop_cookingPad_C") == 0;  // its switch is action 8; the host steps its level (5)
            void* const a = Target(c);
            const int before = ActiveOf(a);
            const bool ran = a && Press(a, me, pad ? (host ? 5 : 8) : 0);
            UE_LOGI("[LAMPS] %s pressed %ls: ran=%d active %d -> %d", host ? "host" : "client", c, ran ? 1 : 0, before,
                    ActiveOf(a));
        }
    }
    static uint64_t s_next = 0;
    if (t < 30000u || t > 110000u || t < s_next) return;
    s_next = t + 5000u;
    std::wstring line;
    for (const wchar_t* c : kLamps) line += std::wstring(c) + L"=" + std::to_wstring(ActiveOf(Target(c))) + L" ";
    UE_LOGI("[LAMPS] %s t=%llu: (active, -1 none) %ls pad_powered=%d pad_level=%d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), line.c_str(), BoolOf(First(L"prop_cookingPad_C"), L"powered"), LevelOfPad());
    if (t >= 105000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=churn: the smoke detector and the butter churn. HOST 40 s: one of each 2.5 m before the host;
// 45 s: the churn given 2 of milk (a full carton's 100 takes some 170 cranks) and the detector's alarm on, as its check
// finds a fire. CLIENT slot 1, 60 s: its copy's silence (action 5); 62 s to 67 s: ten cranks (action 4); 70 s: its
// copy's own alarm on, which the host refuses. HOST 80 s: the alarm on again (`[CHURN] host: the alarm on again`), so
// a slot that joins after finds it on, and the churn's butter. CLIENT slot 1, 150 s: the take (action 7). Every peer,
// each 5 s to 200 s (`[CHURN]`): the alarm's `isActive`, the churn's `speed`, `milkPercent` and `hasButter`.
bool ChurnMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "churn";
    return v;
}

bool Alarm(void* a, bool on) {
    ue_wrap::ParamFrame pf(a ? R::FindDispatchFunction(R::ClassOf(a), L"alarm", nullptr) : nullptr);
    if (!pf.valid()) return false;
    pf.Set<bool>(L"activate", on);
    return ue_wrap::Call(a, pf);
}

float FloatOf(void* a, const wchar_t* name) {
    R::InstanceOffset o(name);
    const int32_t off = a ? o.Of(a) : -1;
    return off >= 0 ? *reinterpret_cast<const float*>(static_cast<const char*>(a) + off) : -1.f;
}

void ChurnStep(bool host, uint64_t t) {
    static int s_step = 0;
    static uint64_t s_nextCrank = 0;
    static int s_cranks = 0;
    void* const me = coop::players::Registry::Get().Local();
    void* const det = First(L"prop_smokeDetec_C");
    void* const churn = First(L"prop_butterchurn_C");
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        ue_wrap::FRotator rot{};
        if (me) {
            E::TryGetActorLocation(me, at);
            E::TryGetActorRotation(me, rot);
        }
        const float yaw = rot.Yaw * 0.0174532925f;
        int k = 0;
        for (const wchar_t* c : {L"prop_smokeDetec_C", L"prop_butterchurn_C"}) {
            const CR::Resolved rc = CR::ResolveClass(c, CR::AnyFamily(), CR::Load::Immediate);
            const float side = (static_cast<float>(k++) - 0.5f) * 150.f;
            const ue_wrap::FVector to{at.X + 250.f * std::cos(yaw) - side * std::sin(yaw),
                                      at.Y + 250.f * std::sin(yaw) + side * std::cos(yaw), at.Z};
            void* const a = rc.cls ? E::SpawnActor(rc.cls, to) : nullptr;
            UE_LOGI("[CHURN] host: %ls spawned=%d", c, a ? 1 : 0);
        }
    }
    if (host && s_step == 1 && t >= 45000u) {
        s_step = 2;
        R::InstanceOffset o(L"milkPercent");  // the spawn is listed by the next frame, not its own
        const int32_t off = churn ? o.Of(churn) : -1;
        if (off >= 0) *reinterpret_cast<float*>(static_cast<char*>(churn) + off) = 2.f;
        UE_LOGI("[CHURN] host: the alarm on (ran=%d)", Alarm(det, true) ? 1 : 0);
    }
    if (host && s_step == 2 && t >= 80000u) {
        s_step = 3;
        UE_LOGI("[CHURN] host: the alarm on again (ran=%d)", Alarm(det, true) ? 1 : 0);
    }
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    if (slot1 && s_step == 0 && t >= 60000u && det) {
        s_step = 1;
        UE_LOGI("[CHURN] client: silenced its alarm copy (ran=%d)", det && Press(det, me, 5) ? 1 : 0);
        s_nextCrank = t + 2000u;
    }
    if (slot1 && s_step == 1 && churn && t >= s_nextCrank) {
        s_nextCrank = t + 500u;
        const bool ran = Press(churn, me, 4);
        UE_LOGI("[CHURN] client: crank %d (ran=%d)", ++s_cranks, ran ? 1 : 0);
        if (s_cranks >= 10) s_step = 2;
    }
    if (slot1 && s_step == 2 && t >= 70000u) {
        s_step = 3;
        UE_LOGI("[CHURN] client: its alarm copy's own on (ran=%d)", Alarm(det, true) ? 1 : 0);
    }
    if (slot1 && s_step == 3 && t >= 150000u) {
        s_step = 4;
        UE_LOGI("[CHURN] client: took the butter (ran=%d)", churn && Press(churn, me, 7) ? 1 : 0);
    }
    static uint64_t s_next = 0;
    if (t < 30000u || t > 200000u || t < s_next) return;
    s_next = t + 5000u;
    int butter = -1;
    if (churn) butter = BoolOf(churn, L"hasButter");
    UE_LOGI("[CHURN] %s t=%llu: alarm=%d churn speed=%.2f milk=%.2f butter=%d", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), det ? BoolOf(det, L"isActive") : -1, FloatOf(churn, L"speed"),
            FloatOf(churn, L"milkPercent"), butter);
    if (t >= 195000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=drone: the remote drone and the sled. HOST 40 s: one of each 2.5 m before the host, the drone's
// energy 100. CLIENT slot 1, 55 s: its copy's switch (action 8); 60 s to 66 s: `move` up, then 66 s to 72 s forward,
// a call each 100 ms as the laptop's sliders make them; 80 s: the switch again. CLIENT slot 1, 90 s: sits on the sled
// (its own playerSit, its player this one), 91 s to 95 s its forward held (moveForward) and, at 91 s,
// a shove of 6 m/s along x as a slope would give (on flat ground the push loses to friction), 96 s up (playerUnsit); HOST
// 110 s to 116 s, the same on its own, shoved back at 111 s. Every
// peer, each 2 s to 140 s (`[DRONE]`): the drone's place, `active` and `energy`, and the sled's place.
bool DroneMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "drone";
    return v;
}

bool CallWith(void* a, const wchar_t* fn, const wchar_t* p0, float v0, const wchar_t* p1 = nullptr, float v1 = 0.f,
              const wchar_t* p2 = nullptr, float v2 = 0.f) {
    ue_wrap::ParamFrame pf(a ? R::FindDispatchFunction(R::ClassOf(a), fn, nullptr) : nullptr);
    if (!pf.valid()) return false;
    pf.Set<float>(p0, v0);
    if (p1) pf.Set<float>(p1, v1);
    if (p2) pf.Set<float>(p2, v2);
    return ue_wrap::Call(a, pf);
}

bool CallPlayer(void* a, const wchar_t* fn, void* player) {
    ue_wrap::ParamFrame pf(a ? R::FindDispatchFunction(R::ClassOf(a), fn, nullptr) : nullptr);
    if (!pf.valid()) return false;
    pf.Set<void*>(L"player", player);
    return ue_wrap::Call(a, pf);
}

bool CallPressed(void* a, const wchar_t* fn, bool pressed) {
    ue_wrap::ParamFrame pf(a ? R::FindDispatchFunction(R::ClassOf(a), fn, nullptr) : nullptr);
    if (!pf.valid()) return false;
    pf.Set<bool>(L"pressed", pressed);
    return ue_wrap::Call(a, pf);
}

void DroneStep(bool host, uint64_t t) {
    static int s_step = 0;
    static uint64_t s_nextMove = 0;
    void* const me = coop::players::Registry::Get().Local();
    void* const drone = First(L"prop_rdrone_C");
    void* const sled = First(L"prop_sled_C");
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        ue_wrap::FRotator rot{};
        if (me) {
            E::TryGetActorLocation(me, at);
            E::TryGetActorRotation(me, rot);
        }
        const float yaw = rot.Yaw * 0.0174532925f;
        int k = 0;
        for (const wchar_t* c : {L"prop_rdrone_C", L"prop_sled_C"}) {
            const CR::Resolved rc = CR::ResolveClass(c, CR::AnyFamily(), CR::Load::Immediate);
            const float side = (static_cast<float>(k++) - 0.5f) * 200.f;
            const ue_wrap::FVector to{at.X + 250.f * std::cos(yaw) - side * std::sin(yaw),
                                      at.Y + 250.f * std::sin(yaw) + side * std::cos(yaw), at.Z};
            UE_LOGI("[DRONE] host: %ls spawned=%d", c, rc.cls && E::SpawnActor(rc.cls, to) ? 1 : 0);
        }
    }
    if (host && s_step == 1 && t >= 42000u && drone) {
        s_step = 2;
        const float e = FloatOf(drone, L"energy");
        R::InstanceOffset o(L"energy");  // the spawn is listed by the next frame, not its own
        const int32_t off = o.Of(drone);
        if (off >= 0) *reinterpret_cast<float*>(static_cast<char*>(drone) + off) = 100.f;
        UE_LOGI("[DRONE] host: the drone's energy %.1f -> 100", e);
    }
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    if (slot1 && s_step == 0 && t >= 55000u && drone) {
        s_step = 1;
        UE_LOGI("[DRONE] client: pressed the drone's switch (ran=%d)", Press(drone, me, 8) ? 1 : 0);
    }
    if (slot1 && s_step == 1 && t >= 60000u && t < 72000u && t >= s_nextMove) {
        s_nextMove = t + 100u;
        const bool upPhase = t < 66000u;
        CallWith(drone, L"move", L"forward", upPhase ? 0.f : 800.f, L"rot", 0.f, L"up", upPhase ? 800.f : 0.f);
    }
    if (slot1 && s_step == 1 && t >= 80000u) {
        s_step = 2;
        UE_LOGI("[DRONE] client: pressed the drone's switch again (ran=%d)", Press(drone, me, 8) ? 1 : 0);
    }
    if (slot1 && s_step == 2 && t >= 90000u && sled) {
        s_step = 3;
        UE_LOGI("[DRONE] client: sat on the sled (ran=%d)", CallPlayer(sled, L"playerSit", me) ? 1 : 0);
    }
    if (slot1 && s_step == 3 && t >= 91000u) {
        s_step = 4;
        UE_LOGI("[DRONE] client: the sled's forward held (ran=%d), shoved as a slope would (ok=%d)",
                CallPressed(sled, L"moveForward", true) ? 1 : 0,
                ue_wrap::engine::SetComponentLinearVelocity(ue_wrap::engine::RootComponentOf(sled), 600.f, 0.f, 0.f) ? 1 : 0);
    }
    if (slot1 && s_step == 4 && t >= 95000u) {
        s_step = 5;
        CallPressed(sled, L"moveForward", false);
    }
    if (host && s_step == 2 && t >= 110000u && sled) {
        s_step = 3;
        UE_LOGI("[DRONE] host: sat on the sled (ran=%d), forward held (ran=%d)", CallPlayer(sled, L"playerSit", me) ? 1 : 0,
                CallPressed(sled, L"moveForward", true) ? 1 : 0);
    }
    if (host && s_step == 3 && t >= 111000u && sled) {
        s_step = 4;
        UE_LOGI("[DRONE] host: shoved the sled (ok=%d)",
                ue_wrap::engine::SetComponentLinearVelocity(ue_wrap::engine::RootComponentOf(sled), -600.f, 0.f, 0.f) ? 1 : 0);
    }
    if (host && s_step == 4 && t >= 116000u) {
        s_step = 5;
        CallPressed(sled, L"moveForward", false);
        UE_LOGI("[DRONE] host: got off the sled (ran=%d)", CallPlayer(sled, L"playerUnsit", me) ? 1 : 0);
    }
    if (slot1 && s_step == 5 && t >= 96000u) {
        s_step = 6;
        UE_LOGI("[DRONE] client: got off the sled (ran=%d)", CallPlayer(sled, L"playerUnsit", me) ? 1 : 0);
    }
    static uint64_t s_next = 0;
    if (t < 30000u || t > 140000u || t < s_next) return;
    s_next = t + 2000u;
    ue_wrap::FVector d{}, sl{};
    if (drone) E::TryGetActorLocation(drone, d);
    if (sled) E::TryGetActorLocation(sled, sl);
    UE_LOGI("[DRONE] %s t=%llu: drone at (%.0f,%.0f,%.0f) active=%d energy=%.1f sim=%d; sled at (%.0f,%.0f,%.0f) sim=%d "
            "forward=%d", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), d.X, d.Y, d.Z,
            drone ? BoolOf(drone, L"active") : -1, FloatOf(drone, L"energy"),
            drone && ue_wrap::engine::IsActorRootSimulatingPhysics(drone) ? 1 : 0, sl.X, sl.Y, sl.Z,
            sled && ue_wrap::engine::IsActorRootSimulatingPhysics(sled) ? 1 : 0, sled ? BoolOf(sled, L"pressedForward") : -1);
    if (t >= 138000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=photo: the camera and the tape. HOST 40 s: a printer camera, a tape and an empty bottle 2.5 m before
// the host; 42 s: the bottle's health to half its full. CLIENT slot 1, 50 s: one paper pocketed; 55 s: the camera's
// click (its own player's view); 70 s: the click again, with no paper. HOST 60 s: a paper pocketed; 65 s: the click; 80 s:
// a photo of its print laid in the world. CLIENT slot 1, 90 s: the tape on the bottle; 95 s: again, at full. Every peer,
// each 5 s to 120 s (`[PHOTO]`): the gallery's and the printed pictures' lengths, the last two pictures' sizes and
// hashes, each photo copy's index with its picture's hash, the bottle's health and the tape's uses. HOST 100 s: photo 0
// (slot 1's print) laid 80 cm before it. Every peer in turn (3 s apart, by slot), once its copy of photo 0 stands, steps
// 1.2 m off its +x side, narrows its view onto it and captures its screen (coop-screenshots/, `photo-host`...).
bool PhotoMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "photo";
    return v;
}

uint32_t Fnv(const std::vector<uint8_t>& b) {
    uint32_t h = 2166136261u;
    for (uint8_t c : b) h = (h ^ c) * 16777619u;
    return h;
}

float* BottleHealth(void* a, float* full) {
    static R::InstanceOffset s_impact(L"physicsImpact");
    const int32_t off = a ? s_impact.Of(a) : -1;
    void* const comp = off >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(a) + off) : nullptr;
    if (!comp || !R::IsLive(comp)) return nullptr;
    const int32_t h = R::FindPropertyOffset(R::ClassOf(comp), L"health");
    const int32_t d = R::FindPropertyOffset(R::ClassOf(comp), L"damageData");
    void* const st = R::PropertyInnerStruct(R::ClassOf(comp), L"damageData");
    const int32_t f = st ? R::FindPropertyOffsetByPrefix(st, L"health_") : -1;
    if (h < 0 || d < 0 || f < 0) return nullptr;
    if (full) std::memcpy(full, static_cast<char*>(comp) + d + f, sizeof(float));
    return reinterpret_cast<float*>(static_cast<char*>(comp) + h);
}

bool Pocket(void* me, const wchar_t* cls) {
    const CR::Resolved rc = CR::ResolveClass(cls, CR::AnyFamily(), CR::Load::Immediate);
    ue_wrap::FVector at{};
    if (!me || !rc.cls || !E::TryGetActorLocation(me, at)) return false;
    void* const a = E::SpawnActor(rc.cls, at);
    ue_wrap::ParamFrame f(a ? R::FindDispatchFunction(R::ClassOf(me), L"putObjectInventory2", nullptr) : nullptr);
    return f.valid() && f.Set<void*>(L"inputPin", a) && f.Set<bool>(L"noNotify", false) && ue_wrap::Call(me, f);
}

void PhotoStep(bool host, uint64_t t) {
    namespace PS = ue_wrap::photo_store;
    static int s_step = 0;
    static int32_t s_hostPrint = -1;
    static int32_t s_clientPrint = 0;  // HOST: the index slot 1's print was filed at; a client finds it by its picture
    void* const me = coop::players::Registry::Get().Local();
    void* const cam = First(L"prop_digcam_print_C");
    void* const tape = First(L"prop_officetape_C");
    void* const bottle = First(L"prop_emptyBottle_C");
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        ue_wrap::FRotator rot{};
        if (me) {
            E::TryGetActorLocation(me, at);
            E::TryGetActorRotation(me, rot);
        }
        const float yaw = rot.Yaw * 0.0174532925f;
        int k = 0;
        for (const wchar_t* c : {L"prop_digcam_print_C", L"prop_officetape_C", L"prop_emptyBottle_C"}) {
            const CR::Resolved rc = CR::ResolveClass(c, CR::AnyFamily(), CR::Load::Immediate);
            const float side = (static_cast<float>(k++) - 1.f) * 120.f;
            const ue_wrap::FVector to{at.X + 250.f * std::cos(yaw) - side * std::sin(yaw),
                                      at.Y + 250.f * std::sin(yaw) + side * std::cos(yaw), at.Z};
            UE_LOGI("[PHOTO] host: %ls spawned=%d", c, rc.cls && E::SpawnActor(rc.cls, to) ? 1 : 0);
        }
    }
    if (host && s_step == 1 && t >= 42000u && bottle) {
        s_step = 2;
        float full = 0.f;
        float* const h = BottleHealth(bottle, &full);
        if (h) *h = full * 0.5f;
        UE_LOGI("[PHOTO] host: the bottle's health to %.1f of %.1f", h ? *h : -1.f, full);
    }
    if (host && s_step == 2 && t >= 60000u) {
        s_step = 3;
        UE_LOGI("[PHOTO] host: a paper pocketed (ok=%d)", Pocket(me, L"prop_notebook_paper_C") ? 1 : 0);
    }
    if (host && s_step == 3 && t >= 65000u && cam) {
        s_step = 4;
        UE_LOGI("[PHOTO] host: clicked the camera (ran=%d)", CallPlayer(cam, L"playerHandUse_LMB", me) ? 1 : 0);
    }
    if (host && s_step == 4 && t >= 70000u) {
        s_step = 5;
        s_hostPrint = PS::Count(false) - 1;
        UE_LOGI("[PHOTO] host: its print is photo %d", s_hostPrint);
    }
    if (host && s_step == 5 && t >= 80000u) {
        s_step = 6;
        const CR::Resolved rc = CR::ResolveClass(L"prop_photo_C", CR::AnyFamily(), CR::Load::Immediate);
        ue_wrap::FVector at{};
        if (me) E::TryGetActorLocation(me, at);
        at.Z += 50.f;
        void* const a = rc.cls ? E::BeginDeferredSpawn(rc.cls, at, {}) : nullptr;
        static R::InstanceOffset s_idx(L"index");
        const int32_t off = a ? s_idx.Of(a) : -1;
        if (off >= 0) *reinterpret_cast<int32_t*>(static_cast<char*>(a) + off) = s_hostPrint;
        const bool ok = a && E::FinishDeferredSpawn(a, at, {});
        if (ok) {
            void* const f = R::FindDispatchFunction(R::ClassOf(a), L"loadImage", nullptr);
            if (f) R::CallFunction(a, f, nullptr);
        }
        UE_LOGI("[PHOTO] host: photo %d laid in the world (ok=%d)", s_hostPrint, ok ? 1 : 0);
    }
    if (host && s_step == 6 && t >= 100000u) {
        s_step = 7;
        s_clientPrint = -1;   // the photo lane names no client print to a probe; its drill (photo_tape_drill) does
        const CR::Resolved rc = CR::ResolveClass(L"prop_photo_C", CR::AnyFamily(), CR::Load::Immediate);
        ue_wrap::FVector at{};
        ue_wrap::FRotator rot{};
        if (me) {
            E::TryGetActorLocation(me, at);
            E::TryGetActorRotation(me, rot);
        }
        const float yaw = rot.Yaw * 0.0174532925f;
        at.X += 80.f * std::cos(yaw);
        at.Y += 80.f * std::sin(yaw);
        void* const a = rc.cls ? E::BeginDeferredSpawn(rc.cls, at, {}) : nullptr;
        static R::InstanceOffset s_idx0(L"index");
        const int32_t off = a ? s_idx0.Of(a) : -1;
        if (off >= 0) *reinterpret_cast<int32_t*>(static_cast<char*>(a) + off) = s_clientPrint;
        const bool ok = a && E::FinishDeferredSpawn(a, at, {});
        if (ok) {
            void* const f = R::FindDispatchFunction(R::ClassOf(a), L"loadImage", nullptr);
            if (f) R::CallFunction(a, f, nullptr);
        }
        UE_LOGI("[PHOTO] host: photo %d, slot 1's print, laid before the host for the screenshots (ok=%d)", s_clientPrint,
                ok ? 1 : 0);
    }
    {
        static uint64_t s_seen = 0;
        static int s_shot = 0;
        void* zero = nullptr;
        void* all[16];
        const int found = ue_wrap::world_instances::Find(L"prop_photo_C", all, 16);
        // The screenshots' photo is the newest one laid (the highest element id), once both laid photos stand.
        uint32_t best = 0;
        for (int i = 0; i < found && found >= 2; ++i) {
            const auto eid = coop::element::Registry::Get().EidForActor(all[i]);
            if (eid != coop::element::kInvalidId && static_cast<uint32_t>(eid) > best) {
                best = static_cast<uint32_t>(eid);
                zero = all[i];
            }
        }
        // Host's copy is laid at 100 s; a client's appears with it, whatever that client's own clock reads.
        if (!zero && s_shot == 0) s_seen = 0;  // a copy seen only in passing starts nothing
        if (zero && !s_seen && (!host || t >= 100000u)) s_seen = t;
        const int slot = host ? 0 : coop::players::Registry::Get().LocalPeerId();
        const uint64_t turn = s_seen + static_cast<uint64_t>(slot) * 3000u;  // one peer at a time on the photo's face
        static ue_wrap::FVector s_home{};
        ue_wrap::FVector eye{}, at{}, body{};
        if (zero && s_seen && s_shot == 0 && t >= turn + 1000u && me && E::TryGetActorLocation(zero, at) &&
            E::TryGetActorLocation(me, body)) {
            s_shot = 1;  // 1.2 m off the photo's +x side, the side its picture faces from the host's spot
            s_home = body;
            const ue_wrap::FVector to{at.X + 120.f, at.Y, body.Z};
            UE_LOGI("[PHOTO] %s: stepped beside photo 0 (ok=%d)", host ? "host" : "client",
                    E::TeleportTo(me, to, ue_wrap::FRotator{}) ? 1 : 0);
        }
        static void* s_cam = nullptr;
        static int32_t s_fovOff = -1;
        static float s_fov = 0.f;
        if (zero && s_shot >= 1 && s_shot < 3 && t >= turn + 2000u && me && E::ReadMainPlayerCameraLocation(me, eye) &&
            E::TryGetActorLocation(zero, at)) {
            E::SetControlRotation(E::GetController(me), coop::director::LookAt(eye, at));
            if (s_shot == 1) {
                s_shot = 2;
                static R::InstanceOffset s_camO(L"camera");
                const int32_t co = s_camO.Of(me);
                s_cam = co >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(me) + co) : nullptr;
                s_fovOff = s_cam ? R::FindPropertyOffset(R::ClassOf(s_cam), L"FieldOfView") : -1;
                if (s_fovOff >= 0) std::memcpy(&s_fov, static_cast<char*>(s_cam) + s_fovOff, sizeof(float));
                UE_LOGI("[PHOTO] %s: turned to photo 0 at (%.0f,%.0f,%.0f), %.0f cm off, fov %.0f", host ? "host" : "client",
                        at.X, at.Y, at.Z, std::sqrt((eye.X - at.X) * (eye.X - at.X) + (eye.Y - at.Y) * (eye.Y - at.Y) +
                                                    (eye.Z - at.Z) * (eye.Z - at.Z)), s_fov);
            }
            if (s_fovOff >= 0) {  // a narrow view, so the photo fills the shot
                const float narrow = 16.f;
                std::memcpy(static_cast<char*>(s_cam) + s_fovOff, &narrow, sizeof(float));
            }
            if (t >= turn + 2800u) {
                s_shot = 3;
                const wchar_t* const label = slot == 0 ? L"photo-host" : slot == 1 ? L"photo-slot1" : L"photo-slot2";
                UE_LOGI("[PHOTO] %s: screenshot %ls saved=%d", host ? "host" : "client", label,
                        harness::screenshot::Capture(label) ? 1 : 0);
                if (s_fovOff >= 0) std::memcpy(static_cast<char*>(s_cam) + s_fovOff, &s_fov, sizeof(float));
                const ue_wrap::FVector home{s_home.X - 150.f, s_home.Y - 150.f * static_cast<float>(slot), s_home.Z};
                E::TeleportTo(me, home, ue_wrap::FRotator{});  // out of the next peer's view
            }
        }
    }
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    if (slot1 && s_step == 0 && t >= 50000u) {
        s_step = 1;
        UE_LOGI("[PHOTO] client: a paper pocketed (ok=%d)", Pocket(me, L"prop_notebook_paper_C") ? 1 : 0);
    }
    if (slot1 && s_step == 1 && t >= 55000u && cam) {
        s_step = 2;
        UE_LOGI("[PHOTO] client: clicked the camera (ran=%d)", CallPlayer(cam, L"playerHandUse_LMB", me) ? 1 : 0);
    }
    if (slot1 && s_step == 2 && t >= 70000u && cam) {
        s_step = 3;
        UE_LOGI("[PHOTO] client: clicked the camera with no paper (ran=%d)",
                CallPlayer(cam, L"playerHandUse_LMB", me) ? 1 : 0);
    }
    for (int i = 0; i < 2; ++i) {
        const uint64_t at = i ? 95000u : 90000u;
        if (slot1 && s_step == 3 + i && t >= at && tape && bottle) {
            s_step = 4 + i;
            static R::InstanceOffset s_prop(L"prop");
            const int32_t off = s_prop.Of(tape);
            if (off >= 0) *reinterpret_cast<void**>(static_cast<char*>(tape) + off) = bottle;
            UE_LOGI("[PHOTO] client: taped the bottle (ran=%d)", CallPlayer(tape, L"playerHandUse_LMB", me) ? 1 : 0);
        }
    }
    static uint64_t s_next = 0;
    if (t < 30000u || t > 125000u || t < s_next) return;
    s_next = t + 5000u;
    const int32_t gal = PS::Count(false), phys = PS::Count(true);
    std::vector<uint8_t> b;
    char last[160] = "";
    int len = 0;
    for (int32_t i = phys - 2 > 0 ? phys - 2 : 0; i < phys; ++i) {
        const bool ok = PS::Read(true, i, b);
        len += std::snprintf(last + len, sizeof(last) - static_cast<size_t>(len), " [%d] %zu/%08x", i, ok ? b.size() : 0,
                             ok ? Fnv(b) : 0u);
    }
    void* photos[16];
    const int n = ue_wrap::world_instances::Find(L"prop_photo_C", photos, 16);
    char copies[160] = "";
    len = 0;
    static R::InstanceOffset s_idx(L"index");
    for (int i = 0; i < n && len < 120; ++i) {
        const int32_t off = s_idx.Of(photos[i]);
        const int32_t idx = off >= 0 ? *reinterpret_cast<const int32_t*>(static_cast<const char*>(photos[i]) + off) : -1;
        const bool ok = PS::Read(true, idx, b);
        len += std::snprintf(copies + len, sizeof(copies) - static_cast<size_t>(len), " %d:%08x", idx, ok ? Fnv(b) : 0u);
    }
    float full = 0.f;
    const float* const bh = BottleHealth(bottle, &full);
    static R::InstanceOffset s_uses(L"uses");
    const int32_t uo = tape ? s_uses.Of(tape) : -1;
    UE_LOGI("[PHOTO] %s t=%llu: gallery %d, pictures %d:%s; photo copies %d:%s; bottle %.1f/%.1f; tape uses %d",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), gal, phys, last, n, copies,
            bh ? *bh : -1.f, full, uo >= 0 ? *reinterpret_cast<const int32_t*>(static_cast<const char*>(tape) + uo) : -1);
    if (t >= 118000u) UE_LOGI("[ENTITY] done");
}

}  // namespace coop::dev::entity_probe::detail
