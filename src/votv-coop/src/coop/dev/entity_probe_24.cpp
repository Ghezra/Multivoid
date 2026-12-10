// src/coop/dev/entity_probe_24.cpp -- part 24 of entity_probe (see coop/dev/entity_probe.h); its arms are told where each is
// defined. TEST-ONLY.

#include "entity_probe_detail.h"   // co-located private header

#include "coop/items/atm_intent.h"
#include "ue_wrap/devices/atm.h"
#include "ue_wrap/engine/engine_component.h"
#include "ue_wrap/engine/engine_mainplayer.h"
#include "ue_wrap/world/economy.h"

#include <cmath>
#include <vector>

namespace coop::dev::entity_probe::detail {

// VOTVCOOP_ENTITY_PROBE=atm: a client's ATM withdrawal and deposit are the host's (coop/items/atm_intent). HOST, once slot 1
// lives and t >= 45 s: 5000 points added to its balance, then slot 1 sent before the nearest ATM. Slot 1, at the ATM: its
// screen counts two of the bill priced 100 and its own button runs (count, its own debit, the ATM's withdraw); 15 s later
// it holds the nearest bill of the screen's list and uses it on the ATM. `[ATM]` lines; slot 1's verdict at 60 s after
// it arrived: a withdrawal and a deposit asked and the bill spent. HOST, 100 s after the send, the verdict: a withdrawal
// run and a deposit paid, and the balance is the start less the withdrawal plus the deposit. Red: atm_intent_off (the
// lane is off: the client's withdrawal runs on its own copy, the host runs none).
bool AtmMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "atm";
    return v;
}

namespace {

void* NearestAtm(const ue_wrap::FVector& from) {
    void* best = nullptr;
    float bestCm2 = 1e12f;
    for (void* o : R::FindObjectsByClass(L"atm_C")) {
        ue_wrap::FVector at{};
        if (!ue_wrap::atm::IsAtm(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, at)) continue;
        const float d2 = (at.X - from.X) * (at.X - from.X) + (at.Y - from.Y) * (at.Y - from.Y) + (at.Z - from.Z) * (at.Z - from.Z);
        if (d2 < bestCm2) {
            bestCm2 = d2;
            best = o;
        }
    }
    for (const wchar_t* cls : {L"atm_stationary_C", L"atm_wall_C"}) {
        for (void* o : R::FindObjectsByClass(cls)) {
            ue_wrap::FVector at{};
            if (R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, at)) continue;
            const float d2 = (at.X - from.X) * (at.X - from.X) + (at.Y - from.Y) * (at.Y - from.Y) + (at.Z - from.Z) * (at.Z - from.Z);
            if (d2 < bestCm2) {
                bestCm2 = d2;
                best = o;
            }
        }
    }
    return best;
}

// The nearest prop within 4 m of `atm` whose prop name is one of the screen's bills.
void* NearestBill(void* atm) {
    std::vector<ue_wrap::atm::Bill> bills;
    ue_wrap::FVector at{};
    if (!ue_wrap::atm::ReadScreenBills(ue_wrap::atm::Screen(atm), bills, coop::net::kAtmMaxBills) || !E::TryGetActorLocation(atm, at))
        return nullptr;
    void* best = nullptr;
    float bestCm2 = 400.f * 400.f;
    std::vector<void*> props = R::FindObjectsByClass(L"prop_physmoney_C");
    for (void* o : R::FindObjectsByClass(L"prop_C")) props.push_back(o);
    for (void* o : props) {
        ue_wrap::FVector p{};
        if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, p)) continue;
        const int32_t off = R::FindPropertyOffset(R::ClassOf(o), L"name");
        if (off < 0) continue;
        const std::wstring name = R::ToString(*reinterpret_cast<const R::FName*>(static_cast<uint8_t*>(o) + off));
        bool listed = false;
        for (const auto& b : bills) listed = listed || _wcsicmp(R::ToString(b.name).c_str(), name.c_str()) == 0;
        const float d2 = (p.X - at.X) * (p.X - at.X) + (p.Y - at.Y) * (p.Y - at.Y) + (p.Z - at.Z) * (p.Z - at.Z);
        if (listed && d2 < bestCm2) {
            bestCm2 = d2;
            best = o;
        }
    }
    return best;
}

}  // namespace

void AtmStep(coop::net::Session& session, bool host, uint64_t t) {
    auto& reg = coop::players::Registry::Get();
    void* const me = reg.Local();
    if (!me) return;
    if (host) {
        static int s_step = 0;
        static uint64_t s_at = 0;
        static int32_t s_start = 0;
        if (s_step == 0 && t >= 45000u && session.IsSlotWorldReady(1)) {
            ue_wrap::FVector mine{};
            E::TryGetActorLocation(me, mine);
            void* const atm = NearestAtm(mine);
            ue_wrap::FVector at{};
            if (!atm || !E::TryGetActorLocation(atm, at)) {
                UE_LOGW("[ATM] host: no ATM in this world -- INVALID");
                s_step = 9;
                return;
            }
            ue_wrap::economy::AddPoints(5000);
            ue_wrap::economy::ReadPoints(&s_start);
            // The stand is out from the bill slot (withdraw_loc), on the side away from the ATM: its forward can face a wall.
            ue_wrap::FVector slot = at;
            const int32_t os = R::FindPropertyOffset(R::ClassOf(atm), L"withdraw_loc");
            void* const comp = os >= 0 ? *reinterpret_cast<void* const*>(static_cast<uint8_t*>(atm) + os) : nullptr;
            if (comp) E::TryGetComponentLocation(comp, slot);
            float fx = slot.X - at.X, fy = slot.Y - at.Y;
            const float fl = std::sqrt(fx * fx + fy * fy);
            if (fl < 1.f) {
                const ue_wrap::FVector f = E::GetActorForwardVector(atm);
                fx = f.X;
                fy = f.Y;
            } else {
                fx /= fl;
                fy /= fl;
            }
            const ue_wrap::FVector stand{slot.X + fx * 100.f, slot.Y + fy * 100.f, at.Z + 20.f};
            const float yaw = std::atan2(-fy, -fx) * 57.29578f;
            UE_LOGI("[ATM] host: the bill slot at (%.0f,%.0f,%.0f), the stand at (%.0f,%.0f,%.0f)", slot.X, slot.Y, slot.Z, stand.X,
                    stand.Y, stand.Z);
            s_step = 1;
            s_at = t;
            UE_LOGI("[ATM] host: the ATM %ls at (%.0f,%.0f,%.0f), balance %d; slot 1 sent before it (ok=%d)",
                    R::ToString(R::NameOf(R::ClassOf(atm))).c_str(), at.X, at.Y, at.Z, s_start,
                    coop::teleport_client::OrderToPose(session, 1, stand, ue_wrap::FRotator{0.f, yaw, 0.f}) ? 1 : 0);
        } else if (s_step == 1 && t >= s_at + 100000u) {
            s_step = 2;
            int32_t now = 0;
            ue_wrap::economy::ReadPoints(&now);
            const auto c = coop::atm_intent::Read();
            const int32_t expect = s_start - c.withdrawnPoints + c.depositedPoints;
            const bool pass = c.withdrawsRun >= 1 && c.depositsPaid >= 1 && now == expect;
            UE_LOGI("[ATM] verdict %s -- withdrawals run %u (%d points), deposits paid %u (%d points), balance %d from %d (expected %d)",
                    pass ? "PASS" : "FAIL", c.withdrawsRun, c.withdrawnPoints, c.depositsPaid, c.depositedPoints, now, s_start, expect);
            UE_LOGI("[ENTITY] done");
        }
        return;
    }
    if (reg.LocalPeerId() != 1) return;
    static int s_step = 0;
    static uint64_t s_at = 0;
    static ue_wrap::CachedObjRef s_atm;
    ue_wrap::FVector mine{};
    if (!E::TryGetActorLocation(me, mine)) return;
    if (s_step == 0) {
        if (t < 45000u) return;
        void* const atm = NearestAtm(mine);
        ue_wrap::FVector at{};
        if (!atm || !E::TryGetActorLocation(atm, at)) return;
        const float dx = at.X - mine.X, dy = at.Y - mine.Y, dz = at.Z - mine.Z;
        if (dx * dx + dy * dy + dz * dz > 250.f * 250.f) return;
        s_atm.Set(atm);
        s_step = 1;
        s_at = t;
        UE_LOGI("[ATM] slot 1: before the ATM");
        return;
    }
    void* const atm = s_atm.Get();
    if (!atm) return;
    if (s_step == 1 && t >= s_at + 3000u) {
        s_step = 2;
        s_at = t;
        void* const screen = ue_wrap::atm::Screen(atm);
        std::vector<ue_wrap::atm::Bill> bills;
        int32_t pick = -1;
        if (ue_wrap::atm::ReadScreenBills(screen, bills, coop::net::kAtmMaxBills))
            for (size_t i = 0; i < bills.size() && pick < 0; ++i) {
                int32_t cost = 0;
                if (ue_wrap::atm::BillCost(screen, static_cast<int32_t>(i), cost) && cost == 100) pick = static_cast<int32_t>(i);
            }
        std::vector<int32_t> counts(bills.size(), 0);
        if (pick >= 0) counts[static_cast<size_t>(pick)] = 2;
        int32_t before = 0;
        ue_wrap::economy::ReadPoints(&before);
        const bool wrote = pick >= 0 && ue_wrap::atm::WriteScreenCounts(screen, counts, coop::net::kAtmMaxBills);
        // The screen's button withdraws through its own `atm`, which the game sets as a player opens the screen at an ATM.
        if (screen) {
            const int32_t oa = R::FindPropertyOffset(R::ClassOf(screen), L"atm");
            if (oa >= 0) *reinterpret_cast<void**>(static_cast<uint8_t*>(screen) + oa) = atm;
        }
        ue_wrap::ParamFrame f(screen ? R::FindDispatchFunctionCached(R::ClassOf(screen),
                                           L"BndEvt__ui_atm_Button_56_K2Node_ComponentBoundEvent_0_OnButtonClickedEvent__DelegateSignature")
                                     : nullptr);
        const bool pressed = wrote && f.valid() && ue_wrap::Call(screen, f);
        UE_LOGI("[ATM] slot 1: two of bill %d counted (screen %d, %zu types, wrote %d), the screen's button pressed %d, balance before %d",
                pick, screen ? 1 : 0, bills.size(), wrote ? 1 : 0, pressed ? 1 : 0, before);
        return;
    }
    if (s_step == 2 && t >= s_at + 15000u) {
        void* const bill = NearestBill(atm);
        if (!bill) {
            if (t >= s_at + 30000u) {
                s_step = 4;
                UE_LOGW("[ATM] slot 1: no bill near the ATM to put back in");
            }
            return;
        }
        s_step = 3;
        s_at = t;
        UE_LOGI("[ATM] slot 1: holds a bill (taken=%d)", coop::dev::drive_drill_verbs::Hold(me, bill) ? 1 : 0);
        return;
    }
    if (s_step == 3 && t >= s_at + 3000u) {
        s_step = 4;
        s_at = t;
        E::MainPlayerGrabState hand{};
        void* held = E::ReadMainPlayerGrabState(me, hand) ? hand.holdingActor : nullptr;
        const int32_t off = held ? R::FindPropertyOffset(R::ClassOf(held), L"name") : -1;
        const R::FName name = off >= 0 ? *reinterpret_cast<const R::FName*>(static_cast<uint8_t*>(held) + off) : R::FName{};
        ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(atm), L"playerUsedOn"));
        const bool used = held && f.valid() && f.Set<void*>(L"player", me) && f.Set<void*>(L"holdObject", held) &&
                          f.Set<R::FName>(L"holdPropName", name) && ue_wrap::Call(atm, f);
        UE_LOGI("[ATM] slot 1: the held bill '%ls' used on the ATM (ran=%d)", R::ToString(name).c_str(), used ? 1 : 0);
        return;
    }
    if (s_step == 4 && t >= s_at + 20000u) {
        s_step = 5;
        int32_t points = 0;
        ue_wrap::economy::ReadPoints(&points);
        const auto c = coop::atm_intent::Read();
        const bool pass = c.withdrawsAsked >= 1 && c.depositsAsked >= 1 && c.billsSpent >= 1;
        UE_LOGI("[ATM] slot 1 verdict %s -- withdrawals asked %u, deposits asked %u, bills spent %u, refused %u, balance here %d",
                pass ? "PASS" : "FAIL", c.withdrawsAsked, c.depositsAsked, c.billsSpent, c.depositsRefused, points);
    }
}

}  // namespace coop::dev::entity_probe::detail
