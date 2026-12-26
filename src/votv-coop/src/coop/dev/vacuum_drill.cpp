// coop/dev/vacuum_drill.cpp -- see coop/dev/vacuum_drill.h. The row, the tick, and what a peer reads and does with its
// vacuum.

#include "coop/dev/vacuum_drill.h"

#include "vacuum_drill_detail.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/dev/director/director.h"
#include "coop/dev/drill_chat.h"
#include "coop/dev/drill_hand.h"
#include "coop/element/registry.h"
#include "coop/net/session.h"
#include "coop/player/hand_item.h"
#include "coop/props/prop_act_request.h"

#include "ue_wrap/actors/inventory.h"
#include "ue_wrap/actors/item_spawn.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_mainplayer.h"
#include "ue_wrap/engine/engine_pawn.h"

#include <chrono>
#include <cmath>
#include <optional>

namespace coop::dev::vacuum_drill {
namespace detail {
namespace {

namespace R  = ue_wrap::reflection;
namespace E  = ue_wrap::engine;
namespace DC = coop::dev::drill_chat;
using ue_wrap::FVector;

constexpr const wchar_t* kVacuumRow = L"vacuum";
constexpr const wchar_t* kVacuumCls = L"prop_vacuum_C";
constexpr float kFarCm = 60.f;

}  // namespace

Arm TheArm() {
    static const Arm arm = [] {
        const std::string v = coop::config::ResolveEnum(::coop::config_registry::rows::vacuum_drill);
        if (v == "run") return Arm::Run;
        if (v == "alone") return Arm::Alone;
        return Arm::Off;
    }();
    return arm;
}

uint64_t NowMs() {
    using namespace std::chrono;
    return static_cast<uint64_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

void Say(const std::string& word) { DC::Say(kHead + word); }
bool Heard(const char* word) { return DC::SeenHas(std::string(kHead) + word); }
bool HeardRest(const char* word, std::string* rest) { return DC::SeenRestOf(std::string(kHead) + word, rest); }

void* Thing(uint32_t eid) { return coop::element::LivePropActor(eid); }

float Dist(const FVector& a, const FVector& b) {
    const float x = a.X - b.X, y = a.Y - b.Y, z = a.Z - b.Z;
    return std::sqrt(x * x + y * y + z * z);
}

int Records() {
    ue_wrap::inventory::LivePersonalStore store;
    if (!ue_wrap::inventory::ReadLivePersonalStore(store)) return -1;
    int n = 0;
    for (const auto& r : store.records)
        if (r.className == kThingClass) ++n;
    return n;
}

void* SpawnBefore(void* body) {
    FVector at{};
    ue_wrap::FRotator rot{};
    if (!body || !E::TryGetActorLocation(body, at) || !E::TryGetActorRotation(body, rot)) return nullptr;
    const float yaw = rot.Yaw / 57.29578f;
    const FVector spot{at.X + 150.f * std::cos(yaw), at.Y + 150.f * std::sin(yaw), at.Z - 40.f};
    return ue_wrap::item_spawn::Spawn(kThingClass, spot);
}

bool TakeVacuum() {
    return ue_wrap::item_spawn::LoadedClass(kVacuumCls) && coop::dev::drill_hand::TakeIntoHandNow(kVacuumRow, kVacuumCls);
}

bool VacuumInHand() {
    void* const v = coop::hand_item::LocalHandActor();
    return v && R::ClassNameOf(v) == kVacuumCls;
}

void EmptyHand() { coop::dev::drill_hand::TakeIntoHandNow(L"None", nullptr); }

float AimAt(void* me, void* thing) {
    FVector at{}, eye{};
    if (!E::TryGetActorLocation(thing, at) || !E::ReadMainPlayerCameraLocation(me, eye)) return -1.f;
    const float d = Dist(at, eye);
    void* const ctrl = d > kFarCm ? E::GetController(me) : nullptr;
    if (ctrl) E::SetControlRotation(ctrl, coop::director::LookAt(eye, at));
    return d;
}

bool Use(void* me, const wchar_t* fn) {
    void* const v = coop::hand_item::LocalHandActor();
    ue_wrap::ParamFrame f(v ? R::FindDispatchFunctionCached(R::ClassOf(v), fn) : nullptr);
    return f.valid() && f.Set<void*>(L"player", me) && ue_wrap::Call(v, f);
}

}  // namespace detail

void Tick(coop::net::Session* s) {
    const detail::Arm arm = detail::TheArm();
    if (arm == detail::Arm::Off || !s) return;
    const bool host = s->role() == coop::net::Role::Host;
    // The arm of a host alone has no peer connected; the other is between connected peers.
    if (arm == detail::Arm::Alone) {
        if (host && s->running()) detail::AloneTick();
    } else if (s->connected()) {
        if (host) detail::HostTick(*s);
        else detail::GuestTick();
    }
}

void OnDisconnect() {
    if (detail::TheArm() == detail::Arm::Off) return;
    coop::prop_act_request::dev::OnlyAsk(std::nullopt);
    detail::HostReset();
    detail::GuestReset();
}

}  // namespace coop::dev::vacuum_drill
