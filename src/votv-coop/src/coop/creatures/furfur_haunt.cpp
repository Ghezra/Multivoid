// coop/creatures/furfur_haunt.cpp -- see coop/creatures/furfur_haunt.h.

#include "coop/creatures/furfur_haunt.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/creatures/furfur_sight.h"
#include "coop/creatures/served_player.h"
#include "coop/element/death_seam.h"
#include "coop/element/registry.h"
#include "coop/net/net_clock.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"
#include "coop/props/prop_act_fire_ask.h"
#include "coop/props/prop_act_kitchen.h"
#include "coop/props/prop_drop_intent.h"
#include "coop/props/prop_hold.h"
#include "coop/world/world_actor_sync.h"

#include "ue_wrap/actors/furfur.h"
#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/object_map.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/facts/function_row.h"

#include <atomic>
#include <random>
#include <vector>

UE_FACT_FN(kRowAppearWendussy, "furfur_haunt", L"wendussy_C", L"appear", Declared);
UE_FACT_FN(kRowMoveWendussy, "furfur_haunt", L"wendussy_C", L"move", Declared);
UE_FACT_FN(kRowIgniteSkull, "furfur_haunt", L"prop_wendSkull_C", L"ignite", Declared);
UE_FACT_FN(kRowMicrowaveSkull, "furfur_haunt", L"prop_wendSkull_C", L"microwave", Declared);

namespace coop::furfur_haunt {
namespace {

namespace N = coop::net;
namespace EL = coop::element;
namespace F = ue_wrap::furfur;
namespace R = ue_wrap::reflection;
namespace SG = ue_wrap::script_gate;
namespace SP = coop::served_player;

constexpr int kTagAppear = 0x46480001;     // 'FH' 1
constexpr int kTagMove = 0x46480002;       // 'FH' 2
constexpr int kTagIgnite = 0x46480003;     // 'FH' 3
constexpr int kTagMicrowave = 0x46480004;  // 'FH' 4
constexpr uint64_t kBurnMs = 60000;        // a skull's ten are met within this of its burning
constexpr float kBurnCm = 1000.f;          // and within this of it
constexpr uint64_t kMicrowaveMs = 10000;   // its microwave's roll lights it a second after the run ends
constexpr uint64_t kReleasedMs = 300000;   // the player who last let go of a skull, this long: who put it in the fire
constexpr uint64_t kFadeAgainMs = 3000;    // CLIENT: a vanishing told after its own sighting faded it
constexpr uint64_t kHoldMs = 10000;        // CLIENT: a state whose copy has not resolved waits this long
constexpr size_t kMaxHeld = 16;

std::atomic<N::Session*> g_session{nullptr};
DevCounts g_dev;

// HOST: each Furfur's player.
struct Haunt {
    uint8_t slot = 0;
    bool skull = false;
    bool own = false;       // the host's own scare (a toilet's, 03:33): nobody else's
    bool shownSinceChoose = false;
    bool forced = false;
    bool toldUnserved = false;
};
ue_wrap::ObjectMap<Haunt> g_haunts;

// HOST: who burned each wend skull, where and when (its ten are born there three seconds later).
struct Burn {
    ue_wrap::CachedObjRef skull;  // read where it lies while it lives; at its end of play its last place is kept
    ue_wrap::FVector at{};
    uint8_t slot = 0;
    uint64_t ms = 0;
};
std::vector<Burn> g_burns;
ue_wrap::ObjectMap<uint64_t> g_burned;                       // each skull's first ignite, once
ue_wrap::ObjectMap<std::pair<uint8_t, uint64_t>> g_microwaved;  // the slot whose microwave run reached it
ue_wrap::ObjectMap<std::pair<uint8_t, uint64_t>> g_released;    // the player who last let go of it

// CLIENT: the host's showing is running this copy's `appear`; when each copy last faded; states waiting for a copy.
bool g_appearing = false;
ue_wrap::ObjectMap<uint64_t> g_fadedMs;
struct Held {
    N::FurfurStatePayload p;
    uint64_t untilMs;
};
std::vector<Held> g_held;

std::mt19937& Rng() {
    static std::mt19937 rng{std::random_device{}()};
    return rng;
}

bool Off() {
    static const bool off = coop::config::ResolveFlag(coop::config_registry::rows::furfur_haunt_off);
    return off;
}
// [dev] the join arm's red: a client's copy runs its own `move` and `appear`.
bool CopyOwnOff() {
    static const bool off = coop::config::ResolveFlag(coop::config_registry::rows::furfur_copy_own_off);
    return off;
}
// [dev] the skull arm's red: a skull's burner is never named, so its ten haunt the player nearest it.
bool BurnerOff() {
    static const bool off = coop::config::ResolveFlag(coop::config_registry::rows::furfur_burner_off);
    return off;
}

N::Session* Live(N::Role role) {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    return s && s->running() && s->role() == role ? s : nullptr;
}

float Dist2(const ue_wrap::FVector& a, const ue_wrap::FVector& b) {
    return (a.X - b.X) * (a.X - b.X) + (a.Y - b.Y) * (a.Y - b.Y) + (a.Z - b.Z) * (a.Z - b.Z);
}

// A player's body here: the host's own, or a posed puppet. Null when absent.
void* BodyOf(uint8_t slot) {
    if (slot == 0) return coop::players::Registry::Get().Local();
    coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(slot);
    return rp && rp->valid() && rp->HasPose() ? rp->GetActor() : nullptr;
}

// A player a Furfur may be given: one with a living body here.
bool Haunted(uint8_t slot) { return BodyOf(slot) && coop::players::Registry::Get().SlotAlive(slot); }

uint8_t NearestSlot(const ue_wrap::FVector& at) {
    uint8_t best = 0;
    float bd = 3.4e38f;
    for (uint8_t s = 0; s < N::kMaxPeers; ++s) {
        ue_wrap::FVector b{};
        void* const body = Haunted(s) ? BodyOf(s) : nullptr;
        if (!body || !ue_wrap::engine::TryGetActorLocation(body, b)) continue;
        if (Dist2(b, at) < bd) {
            bd = Dist2(b, at);
            best = s;
        }
    }
    return best;
}

uint8_t RandomSlot() {
    uint8_t have[N::kMaxPeers];
    int n = 0;
    for (uint8_t s = 0; s < N::kMaxPeers; ++s)
        if (Haunted(s)) have[n++] = s;
    if (n == 0) return 0;
    return have[std::uniform_int_distribution<int>(0, n - 1)(Rng())];
}

// HOST: the Furfur's camera reads answer its player, and the host's screen shows it only when it haunts the host.
void Apply(void* f, Haunt& h) {
    if (SP::ServedSlot(f) != h.slot) {
        if (h.slot == 0) SP::Unserve(f);
        else if (!SP::Serve(f, h.slot, SP::kPlayerCamera) && !h.toldUnserved) {  // asked again at its next move
            h.toldUnserved = true;
            UE_LOGW("furfur_haunt: the Furfur %p's camera reads are not served yet -- it reads the host's", f);
        }
    }
    F::SetSeenHere(f, h.slot == 0);
}

// HOST: a wend skull's end of play (the death seam, by class): a skull that burned up before its ten were met leaves its last
// place, where they are born.
void OnSkullEnd(const coop::element::death_seam::ActorEnd& end) {
    for (Burn& b : g_burns) {
        if (b.skull.Raw() != end.actor || b.skull.Slot() != end.slot) continue;
        if (R::ObjectAt(end.slot.index) == end.actor) ue_wrap::engine::TryGetActorLocation(end.actor, b.at);
        b.skull.Reset();
    }
}
bool g_skullEndSubscribed = false;
uint64_t g_classSetAsked = 0;

// HOST: the skull that burned lately where a Furfur was born, or null. The Halloween master sets the same flag as a skull does
// on the one it bears by the host's player, so the flag alone names no skull.
const Burn* BurnAt(const ue_wrap::FVector& at, uint64_t now) {
    for (auto it = g_burns.rbegin(); it != g_burns.rend(); ++it) {
        if (void* const skull = it->skull.Get()) ue_wrap::engine::TryGetActorLocation(skull, it->at);
        if (now - it->ms <= kBurnMs && Dist2(it->at, at) <= kBurnCm * kBurnCm) return &*it;
    }
    return nullptr;
}

// HOST: the player who burned it, when that player is here and lives.
bool BurnerOf(const ue_wrap::FVector& at, uint64_t now, uint8_t& slot) {
    const Burn* const burn = BurnAt(at, now);
    if (!burn || !Haunted(burn->slot)) return false;
    slot = burn->slot;
    return true;
}

void Choose(void* f, Haunt& h, const char* why) {
    ue_wrap::FVector at{};
    ue_wrap::engine::TryGetActorLocation(f, at);
    const uint8_t was = h.slot;
    uint8_t burner = 0;
    const bool lit = h.skull && BurnerOf(at, N::NowMs(), burner);
    h.slot = h.own ? 0 : !h.skull ? RandomSlot() : lit ? burner : NearestSlot(at);
    if (h.skull && !lit) why = "its burner unknown: the nearest player";
    h.shownSinceChoose = false;
    Apply(f, h);
    UE_LOGI("furfur_haunt: the %s Furfur %p haunts %s%u (%s; was %u)", h.own ? "host's own" : h.skull ? "skull's" : "natural", f,
            h.slot ? "slot " : "the host ", h.slot, why, was);
}

// HOST: the record of `f`, made (and its player chosen) at the first meeting.
Haunt& Meet(void* f) {
    const auto [held, fresh] = g_haunts.Emplace(f, Haunt{});
    Haunt& h = *held;
    if (!fresh) return h;
    h.own = F::IsOneTime(f);
    ue_wrap::FVector born{};
    h.skull = F::NeedsNoRifle(f) && ue_wrap::engine::TryGetActorLocation(f, born) && BurnAt(born, N::NowMs());
    coop::world_actor_sync::HostEnroll(f);  // the level's own Furfur too: the haunted client needs a copy
    Choose(f, h, "first met");
    if (h.skull) {
        ++g_dev.skullMet;
        if (h.slot == 1) ++g_dev.skullOnSlot1;
    }
    return h;
}

void Send(void* f, uint8_t slot, bool shown) {
    N::Session* const s = Live(N::Role::Host);
    if (!s || slot == 0) return;
    const unsigned int eid = coop::world_actor_sync::HostEnroll(f);
    if (!eid) {
        UE_LOGW("furfur_haunt: the Furfur %p has no world-actor id -- slot %u is not told it %s", f, slot,
                shown ? "shows" : "vanishes");
        return;
    }
    N::FurfurStatePayload p{};
    p.eid = eid;
    p.shown = shown ? 1 : 0;
    ue_wrap::FVector at{};
    ue_wrap::FRotator rot{};
    ue_wrap::engine::TryGetActorLocation(f, at);
    ue_wrap::engine::TryGetActorRotation(f, rot);
    p.x = at.X;
    p.y = at.Y;
    p.z = at.Z;
    p.yaw = rot.Yaw;
    if (s->SendReliableToSlot(slot, N::ReliableKind::FurfurState, &p, sizeof(p))) ++(shown ? g_dev.showsSent : g_dev.hidesSent);
}

// CLIENT: a copy's own `move` or `appear`, which would place or show it by this player's camera. Only the host's showing runs
// one here. The Furfur the map itself places is every game's own beside the host's copy, so it is refused as a copy is; only
// this player's toilet's (coop/world/shared_births) runs as the game has it.
SG::Verdict ClientOwn(const SG::Call& call, bool appear) {
    if (appear && g_appearing) return SG::Verdict::Run;
    if (!IsCopy(call.object)) return SG::Verdict::Run;
    const bool placed = !coop::world_actor_sync::IsMirroredActor(call.object) &&
                        coop::world_actor_sync::MaterializingActor() != call.object;
    const bool run = CopyOwnOff();
    if (placed && g_dev.placedRefused + g_dev.placedRan == 0)
        UE_LOGI("furfur_haunt: the map's own Furfur %p on this client: its %s %s", call.object, appear ? "appear" : "move",
                run ? "runs" : "is refused");
    ++(placed ? (run ? g_dev.placedRan : g_dev.placedRefused) : (run ? g_dev.copyOwnRan : g_dev.copyOwnRefused));
    return run ? SG::Verdict::Run : SG::Verdict::Cancel;
}

SG::Verdict OnMovePre(const SG::Call& call) {
    if (Live(N::Role::Client)) return Off() ? SG::Verdict::Run : ClientOwn(call, false);
    if (!Live(N::Role::Host) || Off() || !F::IsFurfur(call.object)) return SG::Verdict::Run;
    Haunt& h = Meet(call.object);
    if (!h.own && !Haunted(h.slot) && (h.slot != 0 || Haunted(RandomSlot()))) Choose(call.object, h, "its player has no living body here");
    else if (h.shownSinceChoose && F::IsHidden(call.object) && !h.skull && !h.own && !h.forced) Choose(call.object, h, "it hid");
    else Apply(call.object, h);
    return SG::Verdict::Run;
}

SG::Verdict OnAppearPre(const SG::Call& call) {
    if (Live(N::Role::Client)) return Off() ? SG::Verdict::Run : ClientOwn(call, true);
    if (Live(N::Role::Host) && !Off() && F::IsFurfur(call.object)) Meet(call.object);
    return SG::Verdict::Run;
}

void OnAppearPost(const SG::Call& call) {
    if (!Live(N::Role::Host) || Off() || !F::IsFurfur(call.object)) return;
    coop::furfur_sight::NoteShown(call.object);
    Haunt* const h = g_haunts.Find(call.object);
    if (!h) return;
    h->shownSinceChoose = true;
    if (h->slot == 0) return;
    F::SetSeenHere(call.object, false);  // its appear woke its audio and radar point
    Send(call.object, h->slot, true);
}

// HOST: a microwave's run ends in the skull's `microwave(microwave)`, whose roll lights it a second later.
SG::Verdict OnMicrowavePre(const SG::Call& call) {
    if (!Live(N::Role::Host) || Off() || !call.object) return SG::Verdict::Run;
    static void* sFn = nullptr;
    static int32_t sOff = -1;
    if (call.function != sFn) {
        sFn = call.function;
        sOff = R::FindParamOffset(call.function, L"microwave");
    }
    void* const m = sOff >= 0 && call.locals ? *reinterpret_cast<void**>(call.locals + sOff) : nullptr;
    const uint8_t starter = m ? coop::prop_act_kitchen::MicrowaveStarter(m) : 0xFF;
    if (starter != 0xFF) g_microwaved[call.object] = {starter, N::NowMs()};
    return SG::Verdict::Run;
}

// HOST: a player let go of a skull it held or dragged.
void OnReleased(void* actor, uint8_t slot) {
    if (Live(N::Role::Host) && actor && R::ClassNameOf(actor) == L"prop_wendSkull_C") g_released[actor] = {slot, N::NowMs()};
}

// HOST: a client let go of a held skull: the host's birth of it is that player's release.
void OnBirth(uint8_t slot, coop::prop_drop_intent::BirthSource, const std::wstring&, const std::wstring& cls, void* actor) {
    if (actor && _wcsicmp(cls.c_str(), L"prop_wendSkull_C") == 0) g_released[actor] = {slot, N::NowMs()};
}

// HOST: a skull's first ignite names its burner: the client whose light the host is running, the player whose press
// started the microwave it came out of, the player holding or dragging it, the player who last let go of it (who put it in
// the fire), or else the player nearest it.
SG::Verdict OnIgnitePre(const SG::Call& call) {
    if (!Live(N::Role::Host) || Off() || !call.object) return SG::Verdict::Run;
    const uint64_t now = N::NowMs();
    if (!g_burned.Emplace(call.object, now).second) return SG::Verdict::Run;
    Burn b;
    b.ms = now;
    b.skull.Set(call.object);
    ue_wrap::engine::TryGetActorLocation(call.object, b.at);
    const char* how = "the player nearest it";
    const uint8_t lighting = coop::prop_act_fire_ask::LightingSlot();
    const uint8_t holder = coop::prop_hold::HolderSlot(call.object);
    const auto* const mw = g_microwaved.Find(call.object);
    const auto* const rel = g_released.Find(call.object);
    if (BurnerOff()) {
        b.slot = NearestSlot(b.at);
        how = "furfur_burner_off: the player nearest it";
    } else if (lighting != 0xFF) {
        b.slot = lighting;
        how = "its light";
    } else if (mw && now - mw->second < kMicrowaveMs) {
        b.slot = mw->first;
        how = "its microwave's start";
    } else if (holder != 0xFF) {
        b.slot = holder;
        how = "the player holding it";
    } else if (rel && now - rel->second < kReleasedMs && BodyOf(rel->first)) {
        b.slot = rel->first;
        how = "the player who last let go of it";
    } else {
        b.slot = NearestSlot(b.at);
    }
    g_burns.push_back(b);
    if (g_burns.size() > 16) g_burns.erase(g_burns.begin());
    UE_LOGI("furfur_haunt: a wend skull burns at %.0f %.0f %.0f -- its Furfurs haunt %s%u (%s)", b.at.X, b.at.Y, b.at.Z,
            b.slot ? "slot " : "the host ", b.slot, how);
    return SG::Verdict::Run;
}

// CLIENT: one state on its copy. False when the copy has not resolved here yet.
bool ApplyState(const N::FurfurStatePayload& p) {
    void* const f = EL::LiveActorOfType(static_cast<EL::ElementId>(p.eid), EL::ElementType::WorldActor);
    if (!f || !F::IsFurfur(f)) return false;
    const uint64_t now = N::NowMs();
    if (p.shown) {
        g_appearing = true;
        const bool ran = F::AppearAt(f, ue_wrap::FVector{p.x, p.y, p.z}, p.yaw);
        g_appearing = false;
        if (ran) ++g_dev.shown;
        g_fadedMs.Erase(f);
        UE_LOGI("furfur_haunt: the Furfur eid=%u that haunts this player shows at %.0f %.0f %.0f (ran %d)", p.eid, p.x,
                p.y, p.z, ran ? 1 : 0);
        return true;
    }
    const uint64_t* const faded = g_fadedMs.Find(f);
    if (F::IsHidden(f) || (faded && now - *faded < kFadeAgainMs)) return true;
    ue_wrap::FVector at{};
    if (F::WasSeen(f) && ue_wrap::engine::TryGetActorLocation(f, at)) coop::furfur_sight::NoteSeen(at.X, at.Y, at.Z);
    if (F::Fade(f)) ++g_dev.faded;
    g_fadedMs[f] = now;
    UE_LOGI("furfur_haunt: the Furfur eid=%u that haunts this player vanishes", p.eid);
    return true;
}

std::atomic<bool> g_watched{false};

}  // namespace

bool IsCopy(void* furfur) {
    return coop::world_actor_sync::IsMirroredActor(furfur) || !F::IsOneTime(furfur);
}

void Install(N::Session* session) {
    g_session.store(session, std::memory_order_release);
    if (g_watched.exchange(true, std::memory_order_acq_rel)) return;
    if (!SG::WatchName(kRowAppearWendussy, kTagAppear, &OnAppearPre, &OnAppearPost))
        UE_LOGE("furfur_haunt: the watch on wendussy_C::appear did not register -- a Furfur shows to every player");
    if (!SG::WatchName(kRowMoveWendussy, kTagMove, &OnMovePre, nullptr))
        UE_LOGE("furfur_haunt: the watch on wendussy_C::move did not register -- a client's copies haunt it alone");
    if (!SG::WatchName(kRowIgniteSkull, kTagIgnite, &OnIgnitePre, nullptr) ||
        !SG::WatchName(kRowMicrowaveSkull, kTagMicrowave, &OnMicrowavePre, nullptr))
        UE_LOGE("furfur_haunt: a watch on the wend skull did not register -- its Furfurs haunt the player nearest it");
    coop::prop_drop_intent::SubscribeBirthAccepted(&OnBirth);
    if (!coop::prop_hold::SubscribeReleased(&OnReleased))
        UE_LOGE("furfur_haunt: the release table is full -- a skull nobody holds as it lights haunts the player nearest it");
}

void Tick() {
    // A skull is read where it lies when a Furfur is met (BurnerOf), and its last place is kept at its end of play. The
    // seam subscribes by class name, which resolves once the class is loaded: asked again at each new class set.
    if (!Live(N::Role::Host) || g_skullEndSubscribed || ue_wrap::object_index::ClassSetVersion() == g_classSetAsked) return;
    g_classSetAsked = ue_wrap::object_index::ClassSetVersion();
    g_skullEndSubscribed =
        coop::element::death_seam::Install() && coop::element::death_seam::SubscribeClass(L"prop_wendSkull_C", &OnSkullEnd);
}

void OnMirrorMaterialized(void* actor, uint32_t eid) {
    if (g_held.empty() || !F::IsFurfur(actor)) return;
    const uint64_t now = N::NowMs();
    std::erase_if(g_held, [&](const Held& h) { return now > h.untilMs || (h.p.eid == eid && ApplyState(h.p)); });
}

void OnHostDisappear(void* furfur) {
    if (!Live(N::Role::Host) || Off()) return;
    const Haunt* const h = g_haunts.Find(furfur);
    if (h && h->slot != 0) Send(furfur, h->slot, false);
}

void TellState(void* furfur, uint8_t slot) {
    if (!Live(N::Role::Host) || slot == 0) return;
    Send(furfur, slot, HauntedSlot(furfur) == slot && !F::IsHidden(furfur));
}

void OnState(const N::FurfurStatePayload& p) {
    if (Off() || ApplyState(p)) return;
    if (g_held.size() >= kMaxHeld) g_held.erase(g_held.begin());
    g_held.push_back(Held{p, N::NowMs() + kHoldMs});
}

void NoteFaded(void* copy) { g_fadedMs[copy] = N::NowMs(); }

uint8_t HauntedSlot(void* furfur) {
    const Haunt* const h = g_haunts.Find(furfur);
    return h ? h->slot : 0;
}

void OnPeerLeft(uint8_t slot) {
    g_haunts.ForEach([slot](void* f, Haunt& h) {
        if (h.slot != slot) return;
        h.forced = false;
        Choose(f, h, "its player left");
    });
    g_released.ForEach([slot](void*, std::pair<uint8_t, uint64_t>& r) {
        if (r.first == slot) r.second = 0;   // too old to name anybody
    });
}

void DevHaunt(void* furfur, uint8_t slot) {
    if (Off()) return;
    Haunt& h = Meet(furfur);
    h.slot = slot;
    h.forced = true;
    Apply(furfur, h);
    UE_LOGI("furfur_haunt: [dev] the Furfur %p haunts slot %u", furfur, slot);
}

uint64_t DevTargets() {
    uint64_t mask = 0;
    for (uint8_t s = 0; s < N::kMaxPeers; ++s)
        if (Haunted(s)) mask |= uint64_t{1} << s;
    return mask;
}

const DevCounts& DevRead() { return g_dev; }

void OnDisconnect() {
    g_haunts.ForEach([](void* f, Haunt&) {
        SP::Unserve(f);
        F::SetSeenHere(f, true);  // the host's screen shows it again, as single player does
    });
    g_haunts.Clear();
    g_fadedMs.Clear();
    g_burns.clear();
    g_burned.Clear();
    g_microwaved.Clear();
    g_released.Clear();
    g_held.clear();
    g_appearing = false;
    g_dev = DevCounts{};
}

}  // namespace coop::furfur_haunt
