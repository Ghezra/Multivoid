// Bind the actual door press across the save and latent travel. Only the inner loadLevel is cancelled.
#include "coop/player/cave_door.h"
#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/element/intent_authority.h"
#include "coop/net/net_clock.h"
#include "coop/notice/hint_feed.h"
#include "coop/player/level_visit.h"
#include "coop/player/cave_stream.h"
#include "coop/player/players_registry.h"
#include "l10n/l10n.h"
#include "coop/world/cave_rock_sync.h"
#include "ue_wrap/core/field_io.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_pawn.h"
#include "ue_wrap/world/active_events.h"
#include "ue_wrap/world/world_instances.h"

#include <cmath>

namespace coop::cave_door {
namespace {
namespace R = ue_wrap::reflection;
namespace SG = ue_wrap::script_gate;
UE_FACT_FN(kDoor, "cave_door", L"subAreaTransition_C", L"actionName", Declared);
net::Session* current = nullptr;
ue_wrap::CachedObjRef door, user;
uint64_t at = 0;
bool installed = false;

bool Entrance(void* actor) {
    if (!actor || !R::NameEquals(R::NameOf(R::ClassOf(actor)), L"subAreaTransition_C")) return false;
    int off = R::FindPropertyOffset(R::ClassOf(actor), L"subArea");
    return off >= 0 && R::NameEquals(*reinterpret_cast<const R::FName*>(static_cast<uint8_t*>(actor) + off), L"sl_caves");
}

SG::Verdict Press(const SG::Call& c) {
    if (!current || !current->running() || !Entrance(c.object)) return SG::Verdict::Run;
    int p = R::FindParamOffset(c.function, L"player");
    int n = R::FindParamOffset(c.function, L"name");
    if (!c.locals || p < 0 || n < 0) {
        UE_LOGW("cave_door: unreadable entrance action");
        Refused();
        return SG::Verdict::Cancel;
    }
    if (_wcsicmp(ue_wrap::field_io::ReadFStringAt(c.locals,n).c_str(), L"Enter")) return SG::Verdict::Run;
    void* who = *reinterpret_cast<void**>(c.locals + p);
    if (!who || !players::Registry::Get().IsLocal(who)) return SG::Verdict::Cancel;
    if (level_visit::Visiting()) { Refused(); return SG::Verdict::Cancel; }
    door.Set(c.object);
    user.Set(who);
    at = net::NowMs();
    return SG::Verdict::Run;
}

bool DirectDrill() {
    static const auto mode = config::ResolveEnum(config_registry::rows::level_visit_drill);
    static const bool legacy = (mode == "host" || mode == "client" || mode == "alone") &&
        config::ResolveEnum(config_registry::rows::level_visit_start) == "call" &&
        config::ResolveString(config_registry::rows::level_visit_map) == "sl_caves";
    return legacy || mode.starts_with("hardening_") || mode == "passage" || mode == "branches" ||
           mode == "mine" || mode == "reenter" ||
           mode == "partial" || mode == "loadfail" || mode == "rest" || mode == "lethal" || mode == "exit";
}
}  // namespace

bool Install(net::Session& session) {
    current = &session;
    if (!SG::IsInstalled()) return false;
    static bool tried = false;
    if (!tried) {
        tried = true;
        installed = SG::WatchName(kDoor, 0x43445631, Press, nullptr);
        if (!installed) UE_LOGW("cave_door: entrance watch unavailable");
    }
    return installed;
}

void Clear() { door.Reset(); user.Reset(); at = 0; }

bool Consume(void* actor) {
    const bool match = installed && door.Is(actor) && user.Is(players::Registry::Get().Local()) &&
                       net::NowMs() - at <= 10000;
    Clear();
    return match || (DirectDrill() && actor && players::Registry::Get().IsLocal(actor));
}

bool Allowed(net::Session& session, uint8_t slot, const ue_wrap::FVector& home) {
    // The internal-call drill has no door on either peer. Only the host can select this drill.
    if (DirectDrill()) return true;
    int32_t events = 0;
    if (!ue_wrap::active_events::ReadCount(events) || events > 0 ||
        !(std::abs(home.X) <= 90000 && std::abs(home.Y) <= 90000 && std::abs(home.Z) <= 90000) ||
        (!cave_rock_sync::Open() && !cave_stream::Red("rock"))) return false;
    void* doors[32];
    const int n = ue_wrap::world_instances::Find(L"subAreaTransition_C", doors, 32);
    for (int i = 0; i < n; ++i) {
        void* d = doors[i];
        if (!Entrance(d)) continue;
        if (!slot) {
            ue_wrap::FVector pos{};
            if (!ue_wrap::engine::TryGetActorLocation(d, pos) ||
                !(std::hypot(home.X - pos.X, home.Y - pos.Y, home.Z - pos.Z) <= 350.f)) continue;
        }
        if (slot && !element::IntentTarget::ForClientIntent(session, slot, 350.f).Authorize(d)) continue;
        // This entrance takes no item. A different requirement cannot be granted from a client's word.
        const int off = R::FindPropertyOffset(R::ClassOf(d), L"requiredItems");
        if (off < 0 || reinterpret_cast<const ue_wrap::field_io::TArrayView*>(static_cast<uint8_t*>(d)+off)->num)
            continue;
        return true;
    }
    return false;
}

void Refused() {
    hint_feed::Say(l10n::T("The cave is unavailable right now."), hint_feed::Kind::Refusal);
}
}  // namespace coop::cave_door
