// coop/dev/roll_drill_forged.cpp -- the roll drill's forged and record arms: requests the guest sends past its own checks,
// each refused with nothing changed on either peer, and a lay whose record never lands; see coop/dev/roll_drill.h. A lay at
// a place spends the host's mark on the dropped roll, so each leg drops a roll of its own. The drill's thread.

#include "roll_drill_detail.h"

#include "building_state_drill_detail.h"  // LayOwn

#include "coop/player/hand_item.h"
#include "coop/props/prop_record_awaits.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/world/economy.h"
#include "ue_wrap/world/game_rules.h"
#include "ue_wrap/world/votv_lib.h"
#include "ue_wrap/world/world_singleton.h"

#include <limits>
#include <sstream>

namespace coop::dev::roll_drill::detail {
namespace {

namespace E  = ue_wrap::engine;
namespace RA = coop::roll_act;
namespace BD = coop::dev::building_state_drill::detail;
namespace GR = ue_wrap::game_rules;
namespace N  = coop::net;
using ue_wrap::FVector;

constexpr float kAwayCm = 2000.f;  // past the host's reach and its pose slack
constexpr float kMidAirCm = 120.f;
constexpr int kReach = static_cast<int>(N::PropActReason::Reach);
constexpr int kRefused = static_cast<int>(N::PropActReason::WrongFamily);  // a family's own refusal

// The guest's own roll, dropped by the game's drop and taken by the host, which marks it for this guest.
bool Dropped(bool rug, bool custom, Staged& roll, uint32_t& eid) {
    if (!IntoGuestHand(rug, custom, roll) || !Cmd("drop")) return false;
    if (TU::Poll("the host's prop of the guest's drop", kStepS, [&] {
            eid = EidOf(H().birth.Get());
            return eid != 0 && PropActor(eid) != nullptr;
        }))
        return true;
    TU::Invalid("the host never took the guest's drop");
    return false;
}

// The floor point the guest looks at.
bool FloorAhead(FVector& out) {
    bool found = false;
    TU::OnGT([&] { found = FloorAt(H().feet, H().yaw, 100.f, out); });
    if (!found) TU::Invalid("no floor before the guest");
    return found;
}

std::string LayAt(uint32_t eid, const FVector& at, float pitch, float yaw) {
    return TU::Text("send %d %u %d 0 6 %.2f %.2f %.2f %.2f %.2f 0", static_cast<int>(N::PropActFamily::Roll), eid,
                    static_cast<int>(RA::kOpLayAt), at.X, at.Y, at.Z, pitch, yaw);
}

// The words of the host's checks, as its refusal lines say them (coop/building/roll_act.cpp).
constexpr const char* kNoSurface  = "nothing at the place to lay it on";
constexpr const char* kNotDropped = "not a roll this sender has just dropped";
constexpr const char* kRuleOff    = "Custom Content is off";

// The host's answer is a refusal: an ask's for `reason`, or the tool's when that is -1, by the check that says `why`.
bool Refused(const coop::roll_act::dev::Counts& base, int reason, const char* why) {
    Decision d;
    if (!Decided(base, d)) return false;
    if (d.laid || d.took) {
        TU::Fail(d.laid ? "laid" : "taken up");
        return false;
    }
    if (d.reason != reason) {
        TU::Fail("refused, reason %d, expected %d", d.reason, reason);
        return false;
    }
    if (d.why != why) {
        TU::Fail("refused as '%hs', expected '%hs'", d.why.c_str(), why);
        return false;
    }
    return true;
}

// `request` is sent, refused for `reason` by the check that says `why`, and both worlds stand as before it.
bool Forged(const std::string& request, int reason, const char* why) {
    World before, after;
    if (!Look(before)) return false;
    const coop::roll_act::dev::Counts base = Snapshot();
    if (!Cmd(request) || !Refused(base, reason, why)) return false;
    Settle();
    if (!Look(after)) return false;
    if (after.host != before.host || after.guest != before.guest) {
        TU::Fail("the world changed: host '%hs' from '%hs', guest '%hs' from '%hs'", after.host.c_str(), before.host.c_str(),
                 after.guest.c_str(), before.guest.c_str());
        return false;
    }
    return true;
}

// The host's saved and running Custom Content rule.
bool SetCustomContent(bool on) {
    bool set = false;
    TU::OnGT([&] {
        void* const save = ue_wrap::economy::SaveSlotPtr();
        set = save && GR::WriteSavedRule(save, "customContent", on ? "1" : "0") == GR::WriteResult::Written &&
              GR::ApplySavedToProcess(ue_wrap::world_singleton::GameInstance(), save) >= 0;
    });
    return set;
}

// With the rule off: the request, then the properties tool's press setting the same roll active.
bool RefusedRuleOff(uint32_t eid, const FVector& at) {
    bool reads = true;
    TU::OnGT([&] { reads = ue_wrap::votv_lib::CustomContent(PropActor(eid), false); });
    if (reads) {
        TU::Invalid("the host's Custom Content rule did not go off");
        return false;
    }
    if (!Forged(LayAt(eid, at, 0.f, H().yaw), kRefused, kRuleOff) || !Cmd("item toolgun prop_toolgun_C")) return false;
    if (!TU::Poll("the guest's toolgun on the host", kStepS, [] { return coop::hand_item::HeldClassIs(1, L"prop_toolgun_C"); })) {
        TU::Invalid("the host never saw the toolgun in the guest's hand");
        return false;
    }
    std::string place, lines;
    World before, after;
    const coop::roll_act::dev::Counts base = Snapshot();
    if (!Cmd("prop " + std::to_string(eid), place) || !Cmd("look " + place) || !Cmd("lines", lines) || !Look(before) ||
        !Cmd("toolpress " + std::to_string(eid)) || !Refused(base, -1, kRuleOff) || !Cmd("oneline " + lines) || !Look(after))
        return false;
    bool lives = false;
    TU::OnGT([&] { lives = PropActor(eid) != nullptr; });
    if (!lives || after.host != before.host || after.guest != before.guest) {
        TU::Fail("the tool's press changed the world: roll there %d, host '%hs' from '%hs', guest '%hs' from '%hs'",
                 lives ? 1 : 0, after.host.c_str(), before.host.c_str(), after.guest.c_str(), before.guest.c_str());
        return false;
    }
    return Cmd("empty");
}

}  // namespace

bool LegAway(std::string& facts) {
    Staged roll;
    uint32_t eid = 0;
    if (!Dropped(true, false, roll, eid)) return false;
    const FVector out = Ahead(H().feet, H().yaw, kAwayCm);
    if (!Forged(LayAt(eid, {out.X, out.Y, out.Z - 90.f}, 0.f, H().yaw), kReach, "")) return false;
    facts = "a place 2000 uu away is out of reach";
    return true;
}

bool LegMidAir(std::string& facts) {
    Staged roll;
    uint32_t eid = 0;
    FVector floor{};
    if (!Dropped(true, false, roll, eid) || !FloorAhead(floor)) return false;
    if (!Forged(LayAt(eid, {floor.X, floor.Y, floor.Z + kMidAirCm}, 0.f, H().yaw), kRefused, kNoSurface)) return false;
    facts = "a place 120 uu above the floor is refused";
    return true;
}

bool LegHostRoll(std::string& facts) {
    Staged roll;
    FVector floor{};
    if (!SpawnHostRoll(true, false, 0.f, 150.f, roll) || !Cmd("see " + std::to_string(roll.eid)) || !FloorAhead(floor))
        return false;
    if (!Forged(LayAt(roll.eid, floor, 0.f, H().yaw), kRefused, kNotDropped)) return false;
    facts = "a roll the host put down is not the guest's to lay at a place";
    return true;
}

bool LegAgain(std::string& facts) {
    Staged roll;
    uint32_t eid = 0;
    FVector floor{};
    if (!Dropped(true, false, roll, eid) || !FloorAhead(floor)) return false;
    if (!Forged(LayAt(eid, {floor.X, floor.Y, floor.Z + kMidAirCm}, 0.f, H().yaw), kRefused, kNoSurface) ||
        !Forged(LayAt(eid, floor, 0.f, H().yaw), kRefused, kNotDropped))
        return false;
    facts = "after a refused place the same drop lays nothing at a good one";
    return true;
}

bool LegRuleOff(std::string& facts) {
    Staged roll;
    uint32_t eid = 0;
    FVector floor{};
    if (!Dropped(true, true, roll, eid) || !FloorAhead(floor)) return false;
    if (!SetCustomContent(false)) {
        TU::Invalid("the host's Custom Content rule could not be written");
        return false;
    }
    const bool refused = RefusedRuleOff(eid, floor);
    if (!SetCustomContent(true) && refused) {
        TU::Invalid("the host's Custom Content rule could not be put back");
        return false;
    }
    if (!refused) return false;
    facts = "with Custom Content off the request and the tool's active lay nothing";
    return true;
}

bool LegHerePoster(std::string& facts) {
    Staged roll;
    uint32_t eid = 0;
    if (!Dropped(false, false, roll, eid)) return false;
    if (!Forged(TU::Text("send %d %u %d 0 0", static_cast<int>(N::PropActFamily::Roll), eid, static_cast<int>(RA::kOpLayHere)),
                kRefused, "a poster has no lay from the floor"))
        return false;
    facts = "a poster roll has no lay from the floor";
    return true;
}

bool LegNan(std::string& facts) {
    Staged roll;
    uint32_t eid = 0;
    FVector floor{};
    if (!Dropped(true, false, roll, eid) || !FloorAhead(floor)) return false;
    // In the turn: a place that is not a number is out of reach before the family looks at it.
    if (!Forged(LayAt(eid, floor, 0.f, std::numeric_limits<float>::quiet_NaN()), kRefused, "a place that is not finite")) return false;
    facts = "a turn that is not a number is refused";
    return true;
}

bool LegTilted(std::string& facts) {
    Staged roll;
    uint32_t eid = 0;
    FVector floor{};
    if (!Dropped(true, false, roll, eid) || !FloorAhead(floor)) return false;
    if (!Forged(LayAt(eid, floor, 30.f, H().yaw), kRefused, "a tilted rug")) return false;
    facts = "a rug tilted 30 degrees is refused";
    return true;
}

bool LegJunk(std::string& facts) {
    Staged roll;
    if (!SpawnHostRoll(true, false, 0.f, 100.f, roll)) return false;
    ue_wrap::CachedObjRef rug;
    std::string why;
    TU::OnGT([&] { rug.Set(BD::rug::LayOwn(roll.actor.Get(), false, why)); });
    uint32_t eid = 0;
    if (!TU::Poll("the host's own rug with its element id", kStepS, [&] {
            eid = EidOf(rug.Get());
            return eid != 0;
        })) {
        TU::Invalid("the host's own lay did not work: %hs", why.c_str());
        return false;
    }
    if (!Cmd("pwait " + std::to_string(eid)) ||
        !Forged(TU::Text("send %d %u %d 1 0", static_cast<int>(N::PropActFamily::Piece), eid, static_cast<int>(RA::kOpTake)),
                kRefused, "a malformed ask"))
        return false;
    facts = "a take-up with bytes after its op is refused and the rug stands";
    return true;
}

bool LegRecord(std::string& facts) {
    if (!EnsurePictures()) return false;
    Staged roll, two;
    PressInfo press;
    std::string lines;
    if (!IntoGuestHand(true, true, roll) || !Cmd("pick 0 " + Hex(H().picture)) || !Aim("aim floor 100", nullptr) ||
        !Cmd("lines", lines))
        return false;
    const coop::roll_act::dev::Counts base = Snapshot();
    Decision d;
    if (!Press(press) || !Decided(base, d)) return false;
    bool owed = false;
    uint32_t eid = 0;
    TU::OnGT([&] {
        owed = coop::prop_record_awaits::StillAwaited(roll.key);
        eid = EidOf(H().birth.Get());
    });
    if (!owed) {
        TU::Invalid("the host had the roll's record: drop_record_withheld is not 1 on the guest");
        return false;
    }
    if (d.laid) {
        TU::Fail("laid with the default picture");
        return false;
    }
    if (d.reason != kRefused || d.why != "the roll's record never landed" || !eid) {
        TU::Fail("refused, reason %d as '%hs', and the roll's eid %u", d.reason, d.why.c_str(), eid);
        return false;
    }
    if (!Cmd("prop " + std::to_string(eid)) || !Cmd("oneline " + lines)) return false;
    PressInfo next;
    if (!IntoGuestHand(true, false, two) || !Aim("aim floor 100", nullptr) || !Press(next) ||
        !Cmd(TU::Text("again %u %u", next.drops, next.swallowed)))
        return false;
    facts = "refused after the wait for the record, the roll stays, one line, the next press is taken";
    return true;
}

}  // namespace coop::dev::roll_drill::detail
