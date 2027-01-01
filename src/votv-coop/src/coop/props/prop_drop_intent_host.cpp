// Host validation and creation of drops and device ejects.
#include "coop/props/prop_drop_intent.h"

#include "coop/player/level_visit.h"
#include "coop/player/cave_visit.h"
#include "coop/player/cave_stream.h"
#include "coop/player/cave_contents.h"
#include "coop/config/config.h"             // the throw arms' dev knobs
#include "coop/config/config_registry.h"
#include "coop/items/item_contents.h"        // a key another player's entry owns is refused at the drop
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/props/prop_lifecycle.h"      // IsPerPlayerPropClass (the host gate)
#include "coop/props/prop_record_awaits.h"
#include "coop/props/prop_save_data.h"
#include "coop/props/prop_drive_rules.h"    // kRestVelCmS: the floor under which a spawn is written no velocity
#include "coop/props/prop_throw.h"          // ThrowSeqFor: the throw that launched a drained place
#include "coop/props/prop_key_index.h"  // a key on the wire to a live actor
#include "coop/props/container_birth.h"           // a thrown container's birth slice
#include "ue_wrap/core/call.h"                   // ParamFrame + Call (setKey on the host re-spawn)
#include "ue_wrap/core/class_resolve.h"          // the one class lookup, lookup-only for a client's name
#include "ue_wrap/engine/engine.h"                 // BeginDeferredSpawn/FinishDeferredSpawn/SetActorScale3D
#include "ue_wrap/core/fname_utils.h"            // StringToFName
#include "ue_wrap/core/hot_path_guard.h"         // UE_ASSERT_GAME_THREAD
#include "ue_wrap/core/log.h"
#include "ue_wrap/actors/floppy_disc.h"
#include "ue_wrap/actors/notebook.h"
#include "ue_wrap/actors/prop.h"                   // the prop lineage, key, name and parity-identity accessors
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/sdk_profile.h"            // profile::name::{GameplayStaticsClass,FinishSpawningActorFn,PropSetKeyFn}
#include "ue_wrap/desk/tape_caddy.h"            // IsReelClass whitelist + the Progress birth scalar
#include "ue_wrap/desk/phys_mods.h"             // IsModuleClass whitelist
#include "ue_wrap/devices/serverbox.h"          // IsUpgradeClass whitelist
#include "coop/interactables/physmods_sync.h"   // the denied-birth reap
#include "coop/interactables/server_upgrade_sync.h"  // the refused take-out's reap
#include "coop/interactables/drive_payload_sync.h"  // NoteOwnDrive, NoteClientBrought: a drive a player brings into the world
#include "coop/interactables/drive_rack_sync.h"  // NoteClientPlaced: a drive box a client placed
#include "ue_wrap/desk/drive_chain.h"           // IsDriveClass whitelist
#include "ue_wrap/core/types.h"

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace coop::prop_drop_intent {
namespace {

namespace P  = ue_wrap::profile;
namespace R  = ue_wrap::reflection;
namespace E  = ue_wrap::engine;

// The throw arms' read of what the host gave a thrown copy at its spawn (|v| cm/s of the latest, 0 when none was written).
uint32_t g_launches = 0;
float    g_lastLaunch = 0.f;

// The consumers of the accepted births (SubscribeBirthAccepted); added once at install, game thread.
// Unbounded, as the object index keeps its listeners (Source's entity list, entitylist.h:82): a fixed table refuses its
// next consumer at boot.
std::vector<BirthAcceptedFn> g_birthSubs;

std::wstring WireToWide(const uint8_t len, const char* data, size_t cap) {
    std::wstring w;
    const size_t n = (len < cap) ? len : cap;
    w.reserve(n);
    for (size_t i = 0; i < n; ++i) w.push_back(static_cast<wchar_t>(static_cast<unsigned char>(data[i])));
    return w;
}

// Host: spawn the authoritative prop by key at the transform. Mirrors the spawn receiver's
// spawn-by-key (deferred begin, set the key, write the parity identity, finish) but does not
// mark it a mirror, so the host's own finish-spawn watcher catches it and broadcasts the
// authoritative spawn to every peer. Returns the spawned actor, or null.
void* HostSpawnPlacedProp(const coop::net::PropDropIntentPayload& p, const std::wstring& cls,
                          const std::wstring& key, uint8_t authorSlot) {
    // Host resolving a CLIENT's placed-prop class: lookup only, so a client's name never makes the host load and an
    // unknown class is an index miss.
    void* clsObj = ue_wrap::class_resolve::ResolveClass(cls.c_str(), ue_wrap::prop::PropFamily(),
                                                         ue_wrap::class_resolve::Load::LookupOnly).cls;
    if (!clsObj) {
        UE_LOGW("[PROP-DROP] HOST class '%ls' not found -- cannot spawn placed prop key='%ls'",
                cls.c_str(), key.c_str());
        return nullptr;
    }
    // The lineage gate, on the CLASS, before anything is spawned. This author is the one place a
    // client names a class the host then constructs, and the spawn-menu door widened its firing
    // set from four whitelisted lineages to the whole prop catalog -- so what the wire may name
    // has to be stated here rather than left to the callers. Prop lineage is the whole of it: the
    // parity write below already assumes it, the intent kinds are all prop lanes, and a creature
    // or event class arriving on this lane would run an unrelated begin-play on the host's world.
    // A client cannot reach this with a non-prop class through any built door; refusing is for the
    // wire, which is not a door.
    if (!ue_wrap::prop::IsClassDescendantOfProp(clsObj)) {
        UE_LOGW("[PROP-DROP] HOST refusing spawn intent from slot=%u: class '%ls' is not prop "
                "lineage (key='%ls')", authorSlot, cls.c_str(), key.c_str());
        return nullptr;
    }
    // Prop lineage is necessary and not sufficient. A per-player class (the inventory container, which
    // is one actor per peer by design) is one the host's own express refuses to broadcast. Spawned from
    // a wire intent the host would construct it and then never express it -- one silent actor per
    // packet, accumulating in its world with nothing to retire it. A client reaches it through
    // no built door; this states it for the wire, which is not a door.
    if (coop::prop_lifecycle::IsPerPlayerPropClass(cls)) {
        UE_LOGW("[PROP-DROP] HOST refusing spawn intent from slot=%u: class '%ls' is per-player "
                "-- the host would build it and never express it (key='%ls')",
                authorSlot, cls.c_str(), key.c_str());
        return nullptr;
    }
    const ue_wrap::FVector  loc{p.locX, p.locY, p.locZ};
    const ue_wrap::FRotator rot{p.rotPitch, p.rotYaw, p.rotRoll};
    if ((loc.Z < level_visit::kVisitFloorZ) != cave_visit::Inside(authorSlot)) {
        UE_LOGW("[PROP-DROP] placement outside slot %u's map", authorSlot);
        return nullptr;
    }
    void* actor = E::BeginDeferredSpawn(clsObj, loc, rot);
    if (!actor) {
        UE_LOGW("[PROP-DROP] HOST BeginDeferredSpawn('%ls') failed", cls.c_str());
        return nullptr;
    }
    // Set the key before finishing: the init inside the finish spawn's construction script mints
    // a fresh key unless one is already set, and writing our wire key first keeps the cross-peer
    // identity. The setter is resolved on the prop base class (its declaring class) and cached,
    // as the spawn receiver does: the function lookup is exact-owner with no superclass climb,
    // so a leaf-class resolve missed every subclass that does not redeclare the setter, and the
    // host spawn then auto-minted a key unequal to the client's, an identity split and a
    // host-side duplicate. Every wire class reaching here is prop lineage (the intent author
    // gates on it), so the base's setter is a valid member call on the spawned actor.
    static void* s_setKeyFn = nullptr;
    if (!s_setKeyFn) {
        if (void* propBase = R::FindClass(P::name::PropClass))
            s_setKeyFn = R::FindFunction(propBase, P::name::PropSetKeyFn);
    }
    void* setKeyFn = s_setKeyFn;
    if (setKeyFn) {
        const R::FName kf = ue_wrap::fname_utils::StringToFName(key);
        if (kf.ComparisonIndex != 0) {
            ue_wrap::ParamFrame sk(setKeyFn);
            if (!sk.SetRaw(L"Key", &kf, sizeof(kf)) || !ue_wrap::Call(actor, sk)) {
                UE_LOGW("[PROP-DROP] HOST setKey('%ls') failed on '%ls'", key.c_str(), cls.c_str());
            }
        }
    } else {
        UE_LOGW("[PROP-DROP] HOST setKey UFunction not found on '%ls' -- prop will auto-mint a Key", cls.c_str());
    }
    // The single-player parity identity (the props-table name and the static,
    // remove-without-respawn, frozen and sleep flags) before finishing: the init resolves the
    // true mesh, mass and collision from the name (empty gives the default white cube).
    if (ue_wrap::prop::IsDescendantOfProp(actor)) {
        const std::wstring nameW = WireToWide(p.propName.len, p.propName.data, sizeof(p.propName.data));
        R::FName nameRow{0, 0};
        if (!nameW.empty() && nameW != L"None") nameRow = ue_wrap::fname_utils::StringToFName(nameW);
        namespace pf = coop::net::propspawn_flags;
        ue_wrap::prop::WriteSpParityIdentity(
            actor, nameRow,
            (p.physFlags & pf::kStatic) != 0,
            (p.physFlags & pf::kRemoveWOrespawn) != 0,
            (p.physFlags & pf::kFrozen) != 0,
            (p.physFlags & pf::kSleep) != 0);
    }
    // No mirror mark: the host finish-spawn watcher must see this and broadcast it.
    // A cave drop uses the same birth, addressed to its visitors after their layout.
    if (cave_visit::Inside(authorSlot)) {
        cave_stream::Adopt(actor);
        cave_contents::Born(actor);
    }
    if (!E::FinishDeferredSpawn(actor, loc, rot)) {
        UE_LOGW("[PROP-DROP] HOST FinishDeferredSpawn('%ls') failed", cls.c_str());
        return nullptr;
    }
    // Scale is a runtime transform (the deferred begin takes location and rotation only); apply
    // it after finishing and before the next-tick drain re-reads the scale for the broadcast.
    if (p.scaleX > 0.001f || p.scaleY > 0.001f || p.scaleZ > 0.001f) {
        // Clamped, because a scale is the one field on this intent a client can make absurd with
        // no other consequence to itself: the lane reads the client's own actor, so an honest
        // value is whatever the game gave it, and the bound only has to be past anything the game
        // does. Client-scoped by the project's rule -- the host's own spawns never come through
        // here.
        constexpr float kMaxScale = 100.0f;
        auto clamp = [](float v) { return v < 0.f ? 0.f : (v > kMaxScale ? kMaxScale : v); };
        E::SetActorScale3D(actor, ue_wrap::FVector{clamp(p.scaleX), clamp(p.scaleY), clamp(p.scaleZ)});
    }
    // The thrower's velocity at the drain, already clamped by the receiver: the copy leaves the host's hand-off in
    // the arc the thrower's does. Written only above the rest floor (a place carries about zero and writes nothing)
    // and only for a body the flags leave simulating.
    {
        namespace pf = coop::net::propspawn_flags;
        const float speedSq = p.linVel[0] * p.linVel[0] + p.linVel[1] * p.linVel[1] + p.linVel[2] * p.linVel[2];
        const float rest = coop::prop_drive_rules::kRestVelCmS;
        if (p.throwSeq != 0) {
            ++g_launches;
            g_lastLaunch = 0.f;
        }
        if (speedSq > rest * rest && !(p.physFlags & (pf::kStatic | pf::kFrozen | pf::kSleep))) {
            E::SetActorRootPhysicsVelocity(actor, ue_wrap::FVector{p.linVel[0], p.linVel[1], p.linVel[2]},
                                           ue_wrap::FVector{p.angVel[0], p.angVel[1], p.angVel[2]});
            if (p.throwSeq != 0) g_lastLaunch = std::sqrt(speedSq);
            UE_LOGI("[PROP-DROP] HOST gave the spawn the thrower's velocity (%.0f,%.0f,%.0f) |v|=%.0f cm/s throw seq %u",
                    p.linVel[0], p.linVel[1], p.linVel[2], std::sqrt(speedSq), static_cast<unsigned>(p.throwSeq));
        }
    }
    // The prop's own save record, if the author's copy is already here. It usually is not -- it
    // rides behind this intent in the same FIFO -- and then it lands on this actor by Key once the
    // actor is indexed, which is what makes the store keyed by identity rather than by actor.
    // Until then this key is AWAITED: the host has just spawned a class-default copy, and
    // publishing that as canonical would overwrite the author's real state on the author's own
    // machine. The wait is set before a parked record applies, so a class gate asked from the park
    // finds the author's wait, and the record's land clears it and publishes what the host then holds.
    // A client's new drawable paper sends none: the host's own record is the one, from its birth on.
    if (!(p.birthFlags & coop::net::drop_birth::kNoRecord) || !ue_wrap::notebook::IsDrawablePaper(actor))
        coop::prop_record_awaits::ExpectRecordFor(actor, key, authorSlot);
    coop::prop_save_data::ApplyParked(actor, key);
    // A container's contents are not in its record: they come as the author's birth slice.
    coop::props::container_birth::ExpectBirthSlice(actor, authorSlot);
    return actor;
}

}  // namespace

bool SubscribeBirthAccepted(BirthAcceptedFn fn) {
    UE_ASSERT_GAME_THREAD("prop_drop_intent::SubscribeBirthAccepted");
    if (!fn) return false;
    for (size_t i = 0; i < g_birthSubs.size(); ++i)
        if (g_birthSubs[i] == fn) return true;
    g_birthSubs.push_back(fn);
    return true;
}

namespace {

// The host's apply of one intent: the bounds, the dup guard, the spawn, and the announce of an accepted birth. `source` says
// which handler took the message; the apply is the same author for both.
void ApplyIntent(coop::net::Session& session, const coop::net::PropDropIntentPayload& sent, uint8_t senderSlot,
                 BirthSource source) {
    UE_ASSERT_GAME_THREAD(source == BirthSource::ReelEject ? "prop_drop_intent::OnReelEjectIntent"
                                                           : "prop_drop_intent::OnPropDropIntent");
    if (session.role() != coop::net::Role::Host) return;   // host-authoritative (router also gates)
    // The velocity meets the throw bounds before the spawn is written it: clamped, or the intent refused when a float is not finite.
    coop::net::PropDropIntentPayload p = sent;
    if (!coop::prop_throw::JudgeDropIntent(p, senderSlot)) return;
    const std::wstring cls = WireToWide(p.className.len, p.className.data, sizeof(p.className.data));
    const std::wstring key = WireToWide(p.key.len, p.key.data, sizeof(p.key.data));
    if (key.empty() || key == L"None" || cls.empty()) {
        UE_LOGW("[PROP-DROP] HOST drop intent from slot=%u missing key/class -- dropping", senderSlot);
        return;
    }
    // A key another player's item entry owns is no item of the sender's to put into the world (the ledger says why, once).
    if (coop::item_contents::RefusesDrop(senderSlot, key)) return;
    // The duplicate guard: if the host somehow still has this key live (the grab destroy did not
    // cross), do not spawn a second one. The park-set invariant normally guarantees the host has
    // no copy here.
    if (coop::prop_key_index::Find(key)) {
        UE_LOGW("[PROP-DROP] HOST already has key='%ls' live -- skip drop-intent re-spawn (no dup)", key.c_str());
        return;
    }
    void* actor = HostSpawnPlacedProp(p, cls, key, senderSlot);
    // A data drive the client brought in: its row, which only that client has, is the one the host takes for it.
    if (actor) coop::drive_payload_sync::NoteClientBrought(actor, senderSlot);
    // A drive box the client placed (taken out of its inventory, its key parked at the pocket): the rack lane's restore.
    if (actor) coop::drive_rack_sync::NoteClientPlaced(actor, key);
    if (actor) {
        UE_LOGI("[PROP-DROP] HOST spawned client-placed prop key='%ls' cls='%ls' slot=%u at (%.1f,%.1f,%.1f) throw seq %u "
                "-- routed through the birth lane",
                key.c_str(), cls.c_str(), senderSlot, p.locX, p.locY, p.locZ, static_cast<unsigned>(p.throwSeq));
        // A thrown prop is elected its thrower's syncer where the watcher would open the birth coast, once the spawn has its
        // element id (coop/props/prop_throw.h).
        const float at[3] = {p.locX, p.locY, p.locZ};
        if (p.throwSeq != 0) coop::prop_throw::NoteMark(key, senderSlot, p.throwSeq, at);
        // The seams drill's red arm (never set): the birth is not announced.
        static const bool redSkips = coop::config::ResolveEnum(coop::config_registry::rows::seams_red) == "drop";
        if (redSkips) return;
        for (size_t i = 0; i < g_birthSubs.size(); ++i) g_birthSubs[i](senderSlot, source, key, cls, actor);
    }
}

}  // namespace

void OnPropDropIntent(coop::net::Session& session, const coop::net::PropDropIntentPayload& sent, uint8_t senderSlot) {
    ApplyIntent(session, sent, senderSlot, BirthSource::DropIntent);
}

void OnReelEjectIntent(coop::net::Session& session, const coop::net::PropDropIntentPayload& p,
                       uint8_t senderSlot) {
    UE_ASSERT_GAME_THREAD("prop_drop_intent::OnReelEjectIntent");
    if (session.role() != coop::net::Role::Host) return;
    // The client fresh-birth author, class-whitelisted: reels (the caddy eject), desk modules
    // (the socket unplug), drives, floppy discs and server upgrades (a box's take-out). Not a general
    // client-spawn door; any other class here is a protocol violation, dropped.
    const std::wstring cls = WireToWide(p.className.len, p.className.data, sizeof(p.className.data));
    // Host resolving a CLIENT's eject class: lookup only (a client's name never makes the host load).
    void* clsObj = ue_wrap::class_resolve::ResolveClass(cls.c_str(), ue_wrap::prop::PropFamily(),
                                                         ue_wrap::class_resolve::Load::LookupOnly).cls;
    const bool isReel = clsObj && ue_wrap::tape_caddy::EnsureResolved() &&
                        ue_wrap::tape_caddy::IsReelClass(clsObj);
    const bool isModule = clsObj && ue_wrap::phys_mods::EnsureResolved() &&
                          ue_wrap::phys_mods::IsModuleClass(clsObj);
    const bool isDrive = clsObj && ue_wrap::drive_chain::EnsureResolved() &&
                         ue_wrap::drive_chain::IsDriveClass(clsObj);
    const bool isDisc = clsObj && ue_wrap::floppy_disc::EnsureResolved() &&
                        ue_wrap::floppy_disc::IsDiscClass(clsObj);
    // A server box's take-out hands the player a new upgrade, born into the hand like a module.
    const bool isServerUpg = clsObj && ue_wrap::serverbox::IsUpgradeClass(clsObj);
    if (!isReel && !isModule && !isDrive && !isDisc && !isServerUpg) {
        UE_LOGW("[PROP-DROP] HOST birth intent from slot=%u rejected: class '%ls' not whitelisted",
                senderSlot, cls.c_str());
        return;
    }
    // A module birth matching a fresh unplug deny for this sender is the raced ghost that got
    // dropped before the deny landed; reap it (the physics-mods sync logs).
    if (isModule && coop::physmods_sync::HostShouldReapModuleBirth(senderSlot, clsObj)) return;
    // The same for an upgrade a refused take-out handed over (the server upgrade sync logs).
    if (isServerUpg && coop::server_upgrade_sync::HostShouldReapUpgradeBirth(senderSlot)) return;
    // Drive births are authored normally; a denied rack-take ghost is reaped when its row arrives, by the row's
    // hash (drive_payload_sync).
    // An eject is born in a hand or at a device's mouth and is never thrown: its velocity and throw sequence are
    // zeroed before the shared apply, so it is never given a velocity and never elects a syncer.
    coop::net::PropDropIntentPayload birth = p;
    for (float& v : birth.linVel) v = 0.f;
    for (float& v : birth.angVel) v = 0.f;
    birth.throwSeq = 0;
    ApplyIntent(session, birth, senderSlot, BirthSource::ReelEject);  // same author: dup-guard + HostSpawnPlacedProp
}

namespace dev {
uint32_t LaunchesApplied() { return g_launches; }
float LastAppliedLaunch() { return g_lastLaunch; }
}  // namespace dev

}  // namespace coop::prop_drop_intent
