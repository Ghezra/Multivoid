// src/coop/dev/entity_probe_21.cpp -- part 21 of entity_probe (see coop/dev/entity_probe.h); its arms are told where each is
// defined. TEST-ONLY.

#include "entity_probe_detail.h"   // co-located private header

#include "coop/world/dig_sync.h"
#include "ue_wrap/core/trace.h"
#include "ue_wrap/engine/engine_pawn.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace coop::dev::entity_probe::detail {

// VOTVCOOP_ENTITY_PROBE=dig2: the shovel's own dig and a bury, on a client (coop/world/dig_sync). HOST, once slot 1 lives and
// t >= 45 s: slot 1 sent onto the nearest diggable ground (grass, dirt, sand or gravel by a downward trace) within 40 m of the
// dig drill's spot, which is concrete. Slot 1, once it lands there: a shovel in hand, looking down, then its own shovel notify
// `dig` (the montage's, mainPlayer_C::OnNotifyBegin_810D...), so its dig is the game's own from the notify on; 6 s later its use
// of that hole with the shovel in hand (neither a fill nor a bury: the hole must stand); 6 s later a shrimp pack in hand and
// its use of the hole, a bury. Every peer, each 2 s (`[DIG2]`): the holes and buried items within 10 m of the spot. HOST,
// 90 s after the order, the verdict: the dig made a hole on the host, the bury ended it and left one more buried item there.
// Red: dig_use_off (the client's use is its own).
// (A held dirt ball's fill is the same use by the host; the probe has no item name to put a dirt ball in a hand.)
bool Dig2Mode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "dig2";
    return v;
}

namespace {

const ue_wrap::FVector kNear{2130.f, 2245.f, 6194.f};   // the dig drill's ground, which is concrete: diggable ground is near
ue_wrap::FVector g_spot = kNear;                         // the diggable point the host found (every peer's after the order)

// HOST: the nearest point within 40 m of kNear whose ground, traced straight down, is one the shovel digs (grass, dirt, sand
// or gravel), 1 m above it. False when none is found.
bool FindGround(void* ctx, ue_wrap::FVector& out) {
    const uint8_t types[1] = {0};
    float bestD = 1e18f;
    bool found = false;
    for (int dx = -13; dx <= 13; ++dx)
        for (int dy = -13; dy <= 13; ++dy) {
            const ue_wrap::FVector a{kNear.X + dx * 300.f, kNear.Y + dy * 300.f, kNear.Z + 2000.f};
            const ue_wrap::FVector b{a.X, a.Y, kNear.Z - 3000.f};
            ue_wrap::trace::Hit hit{};
            if (!ue_wrap::trace::LineHitForObjects(ctx, a, b, types, 1, nullptr, 0, &hit) || !hit.blocked || !hit.physMaterial) continue;
            const std::wstring m = R::ToString(R::NameOf(hit.physMaterial));
            if (m != L"grass" && m != L"dirt" && m != L"sand" && m != L"gravel") continue;
            const float d = static_cast<float>(dx * dx + dy * dy);
            if (d < bestD) {
                bestD = d;
                out = ue_wrap::FVector{hit.point.X, hit.point.Y, hit.point.Z + 100.f};
                found = true;
            }
        }
    return found;
}

std::vector<void*> Near(const wchar_t* cls, float within) {
    std::vector<void*> out;
    for (void* o : R::FindObjectsByClass(cls)) {
        ue_wrap::FVector p{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, p)) continue;
        if ((p.X - g_spot.X) * (p.X - g_spot.X) + (p.Y - g_spot.Y) * (p.Y - g_spot.Y) < within * within) out.push_back(o);
    }
    return out;
}

// The dig notify's own trace, read before it runs: arm(0)'s start and end and what a WorldStatic/WorldDynamic trace
// between them hits, with its physical material (the notify digs only into sand, dirt, gravel or grass).
void LogArmTrace(void* me) {
    ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(me), L"arm"));
    if (!f.valid() || !f.Set<float>(L"customLength", 0.f) || !ue_wrap::Call(me, f)) {
        UE_LOGI("[DIG2] slot 1: arm() did not run");
        return;
    }
    const ue_wrap::FVector a = f.Get<ue_wrap::FVector>(L"start"), b = f.Get<ue_wrap::FVector>(L"end");
    const uint8_t types[2] = {0, 1};
    ue_wrap::trace::Hit hit{};
    const bool ok = ue_wrap::trace::LineHitForObjects(me, a, b, types, 2, nullptr, 0, &hit);
    UE_LOGI("[DIG2] slot 1: arm trace (%.0f,%.0f,%.0f) -> (%.0f,%.0f,%.0f): ok=%d blocked=%d actor %ls at (%.0f,%.0f,%.0f), "
            "material %ls", a.X, a.Y, a.Z, b.X, b.Y, b.Z, ok ? 1 : 0, hit.blocked ? 1 : 0,
            hit.actor ? R::ClassNameOf(hit.actor).c_str() : L"none", hit.point.X, hit.point.Y, hit.point.Z,
            hit.physMaterial ? R::ToString(R::NameOf(hit.physMaterial)).c_str() : L"none");
}

// The buried items near the spot whose item is `name` (dirthole_item_C's `name`).
// The names of the buried items near the spot, comma-separated.
std::wstring BuriedNames() {
    std::wstring out;
    for (void* o : Near(L"dirthole_item_C", 1000.f)) {
        const int32_t off = R::FindPropertyOffset(R::ClassOf(o), L"name");
        out += (out.empty() ? L"" : L", ") + (off >= 0 ? R::ToString(*reinterpret_cast<R::FName*>(static_cast<char*>(o) + off)) : L"?");
    }
    return out;
}

size_t BuriedNamed(const wchar_t* name) {
    size_t n = 0;
    for (void* o : Near(L"dirthole_item_C", 1000.f)) {
        const int32_t off = R::FindPropertyOffset(R::ClassOf(o), L"name");
        if (off >= 0 && R::ToString(*reinterpret_cast<R::FName*>(static_cast<char*>(o) + off)) == name) ++n;
    }
    return n;
}

// A prop class's item name: its class default's `name`, the row its hand item is made from.
std::wstring ItemNameOf(const wchar_t* cls) {
    CR::ResolveClass(cls, CR::AnyFamily(), CR::Load::Immediate);   // a class not loaded yet has no default to read
    void* const cdo = R::FindClassDefaultObject(cls);
    const int32_t off = cdo ? R::FindPropertyOffset(R::ClassOf(cdo), L"name") : -1;
    return off >= 0 ? R::ToString(*reinterpret_cast<R::FName*>(static_cast<char*>(cdo) + off)) : std::wstring();
}

bool Notify(void* me, const wchar_t* name) {
    LogArmTrace(me);
    ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(me), L"OnNotifyBegin_810D1C624C726801D77BDDB22791052F"));
    return f.valid() && f.Set<R::FName>(L"NotifyName", ue_wrap::fname_utils::StringToFName(name)) && ue_wrap::Call(me, f);
}

bool UseOn(void* target, void* me) {
    ue_wrap::ParamFrame f(target ? R::FindDispatchFunctionCached(R::ClassOf(target), L"playerUsedOn") : nullptr);
    return f.valid() && f.Set<void*>(L"player", me) && ue_wrap::Call(target, f);
}

}  // namespace

void Dig2Step(coop::net::Session& session, bool host, uint64_t t) {
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    auto& reg = coop::players::Registry::Get();
    static int s_hostStep = 0;
    static uint64_t s_sentAt = 0;
    if (host && s_hostStep == 0 && t >= 45000u && reg.SlotAlive(1)) {
        s_hostStep = 1;
        s_sentAt = t;
        const bool found = FindGround(me, g_spot);
        UE_LOGI("[DIG2] host: diggable ground %s at (%.0f,%.0f,%.0f); slot 1 sent there (ok=%d)", found ? "found" : "NOT found",
                g_spot.X, g_spot.Y, g_spot.Z, coop::teleport_client::OrderToPose(session, 1, g_spot, ue_wrap::FRotator{}) ? 1 : 0);
    }
    // The state every peer reports, and the host's verdict marks.
    static int s_maxHoles = 0, s_sawHoles = 0;
    static size_t s_buriedAtStart = static_cast<size_t>(-1);
    const size_t holes = Near(L"dirthole_C", 1000.f).size();
    const size_t buried = Near(L"dirthole_item_C", 1000.f).size();
    if (s_buriedAtStart == static_cast<size_t>(-1) && s_hostStep >= 1) s_buriedAtStart = buried;
    s_maxHoles = (std::max)(s_maxHoles, static_cast<int>(holes));
    static size_t s_lastHoles = 0;
    if (holes > s_lastHoles) ++s_sawHoles;
    s_lastHoles = holes;

    const bool slot1 = !host && reg.LocalPeerId() == 1;
    static int s_step = 0;
    static uint64_t s_at = 0;
    static int s_holesBeforeBury = -1;
    if (slot1) {
        ue_wrap::FVector mine{};
        E::TryGetActorLocation(me, mine);
        // Sent by the host: its place jumps; the spot is where it lands (the host's ground search is the host's alone).
        static ue_wrap::FVector s_first{};
        static bool s_haveFirst = false, s_moved = false;
        if (!s_haveFirst && t >= 20000u) { s_first = mine; s_haveFirst = true; }
        if (s_haveFirst && !s_moved &&
            (mine.X - s_first.X) * (mine.X - s_first.X) + (mine.Y - s_first.Y) * (mine.Y - s_first.Y) > 2000.f * 2000.f) {
            s_moved = true;
            g_spot = mine;
        }
        const bool there = s_moved;
        auto lookDown = [&] {
            ue_wrap::FRotator rot = E::GetControlRotation(E::GetController(me));
            rot.Pitch = -70.f;
            E::SetControlRotation(E::GetController(me), rot);
        };
        auto copyHole = [] {
            const std::vector<void*> h = Near(L"dirthole_C", 1000.f);
            return h.empty() ? nullptr : h.front();
        };
        if (s_step == 0 && there && t >= 30000u) {
            s_step = 1;
            s_at = t;
            UE_LOGI("[DIG2] slot 1: a shovel in hand (ok=%d)", coop::dev::drill_hand::TakeIntoHandNow(L"shovel", L"prop_shovel_C") ? 1 : 0);
            lookDown();   // a frame before the notify: its trace runs along the camera manager's own forward
        } else if (s_step == 1 && t >= s_at + 2000u) {
            s_step = 2;
            s_at = t;
            UE_LOGI("[DIG2] slot 1: its shovel's dig notify (ran=%d)", Notify(me, L"dig") ? 1 : 0);
        } else if (s_step == 2 && t >= s_at + 6000u) {
            s_step = 3;
            s_at = t;
            void* const h = copyHole();
            UE_LOGI("[DIG2] slot 1: its use of the hole with the shovel in hand, which neither fills nor buries (hole=%d ran=%d)",
                    h ? 1 : 0, h && UseOn(h, me) ? 1 : 0);
        } else if (s_step == 3 && t >= s_at + 6000u) {
            s_step = 4;
            s_at = t;
            s_holesBeforeBury = static_cast<int>(Near(L"dirthole_C", 1000.f).size());
            UE_LOGI("[DIG2] slot 1: a shrimp pack in hand (ok=%d); holes standing %d",
                    coop::dev::drill_hand::TakeIntoHandNow(L"shrimp", L"prop_food_shrimp_C") ? 1 : 0, s_holesBeforeBury);
        } else if (s_step == 4 && t >= s_at + 2000u) {
            s_step = 5;
            s_at = t;
            void* const h = copyHole();
            UE_LOGI("[DIG2] slot 1: its use of the hole with the shrimp pack, a bury (hole=%d ran=%d)", h ? 1 : 0,
                    h && UseOn(h, me) ? 1 : 0);
        }
    }

    static uint64_t s_next = 0;
    if (t < 30000u || t < s_next) return;
    s_next = t + 2000u;
    UE_LOGI("[DIG2] %s t=%llu: holes %zu, buried items %zu (shrimp packs %zu) within 10 m of the spot", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), holes, buried, BuriedNamed(L"shrimp"));
    if (host && s_hostStep == 1 && t >= s_sentAt + 90000u) {
        // The dig made a hole on the host; a use with the shovel left it; the bury ended it and left one more buried item (a
        // buried prop is kept as itself, so its `name` is None) than the spot held when slot 1 arrived.
        // The bury must be the host's own use (a client's own bury reaches the host too, as a buried item it relays).
        const uint32_t taken = coop::dig_sync::HostUsesTaken();
        const bool pass = s_sawHoles >= 1 && holes == 0 && buried > s_buriedAtStart && taken >= 1;
        UE_LOGI("[DIG2] verdict %s -- holes appeared %d time(s), %zu left; buried items %zu, %zu at the start (%ls); the host's "
                "own uses that took %u", pass ? "PASS" : "FAIL", s_sawHoles, holes, buried, s_buriedAtStart, BuriedNames().c_str(),
                taken);
        UE_LOGI("[ENTITY] done");
        s_hostStep = 99;
    }
}

}  // namespace coop::dev::entity_probe::detail
