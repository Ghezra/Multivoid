// coop/creatures/furfur_haunt.cpp -- see coop/creatures/furfur_haunt.h.

#include "coop/creatures/furfur_haunt.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/creatures/furfur_sight.h"
#include "coop/creatures/served_player.h"
#include "coop/element/registry.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"
#include "coop/props/prop_act_fire_ask.h"
#include "coop/props/prop_act_kitchen.h"
#include "coop/props/prop_drop_intent.h"
#include "coop/props/prop_hold.h"
#include "coop/world/ambient_births.h"
#include "coop/world/world_actor_sync.h"

#include "ue_wrap/actors/furfur.h"
#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/object_map.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/facts/function_row.h"

#include <atomic>
#include <chrono>
#include <random>
#include <vector>

UE_FACT_FN(kRowAppearWendussy, "furfur_haunt", L"wendussy_C", L"appear", Declared);
UE_FACT_FN(kRowMoveWendussy, "furfur_haunt", L"wendussy_C", L"move", Declared);
UE_FACT_FN(kRowIgniteSkull, "furfur_haunt", L"prop_wendSkull_C", L"ignite", Declared);
UE_FACT_FN(kRowMicrowaveSkull, "furfur_haunt", L"prop_wendSkull_C", L"microwave", Declared);

namespace coop::furfur_haunt {
namespace {

namespace AB = coop::ambient_births;
namespace N = coop::net;
namespace F = ue_wrap::furfur;
namespace R = ue_wrap::reflection;
namespace SG = ue_wrap::script_gate;
namespace SP = coop::served_player;

constexpr int kTagAppear = 0x46480001;  // 'FH' 1
constexpr int kTagMove = 0x46480002;    // 'FH' 2
constexpr int kTagIgnite = 0x46480003;  // 'FH' 3
constexpr int kTagMicrowave = 0x46480004;  // 'FH' 4
constexpr long long kBurnMs = 60000;     // a skull's ten are met within this of its burning
constexpr float kBurnCm = 1000.f;        // and within this of it
constexpr long long kMicrowaveMs = 10000;  // its microwave's roll lights it a second after the run ends
constexpr long long kHandledMs = 300000;   // who handled a skull last, this long: who put it in the fire
constexpr long long kFadeAgainMs = 3000;  // CLIENT: a vanishing told after its own sighting faded it

std::atomic<N::Session*> g_session{nullptr};
DevCounts g_dev;

// HOST: each Furfur's player.
struct Haunt {
    uint8_t slot = 0;
    bool skull = false;
    bool hid = false;  // it ran its `disappear` since it was last given a player
    bool forced = false;
    int applied = -1;  // the slot the host's view was last set for
    bool toldUnserved = false;
};
ue_wrap::ObjectMap<Haunt> g_haunts;
std::vector<AB::Event> g_births;

// HOST: who burned each wend skull, where and when (its ten are born there seconds later), and who microwaved one.
struct Burn {
    ue_wrap::CachedObjRef skull;  // read when a Furfur is met: its ten are born where it lies then, a second before it ends
    ue_wrap::FVector at{};        // where it burned, and lay when last read
    uint8_t slot = 0;
    long long ms = 0;
};
std::vector<Burn> g_burns;
ue_wrap::ObjectMap<long long> g_burned;  // each skull's first ignite, once
ue_wrap::ObjectMap<std::pair<uint8_t, long long>> g_microwaved;
ue_wrap::ObjectMap<std::pair<uint8_t, long long>> g_handled;  // the player who last let go of each skull

// CLIENT: the host's showing is running this copy's `appear`; when each copy last faded.
bool g_appearing = false;
ue_wrap::ObjectMap<long long> g_fadedMs;

std::mt19937& Rng() {
    static std::mt19937 rng{std::random_device{}()};
    return rng;
}

bool Off() {
    static const bool off = coop::config::ResolveFlag(coop::config_registry::rows::furfur_haunt_off);
    return off;
}

long long NowMs() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

N::Session* Live(N::Role role) {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    return s && s->running() && s->role() == role ? s : nullptr;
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
        const float d = (b.X - at.X) * (b.X - at.X) + (b.Y - at.Y) * (b.Y - at.Y) + (b.Z - at.Z) * (b.Z - at.Z);
        if (d < bd) {
            bd = d;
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
        else if (!SP::Serve(f, h.slot, SP::kPlayerCamera) && !h.toldUnserved) {  // asked again at its next try at a place
            h.toldUnserved = true;
            UE_LOGW("furfur_haunt: the Furfur %p's camera reads are not served yet -- it reads the host's", f);
        }
    }
    if (h.applied != h.slot && F::SetSeenHere(f, h.slot == 0)) h.applied = h.slot;
}

// HOST: the player who burned the skull a Furfur was born at, when one burned there lately and that player lives here.
bool BurnerOf(const ue_wrap::FVector& at, long long now, uint8_t& slot) {
    for (auto it = g_burns.rbegin(); it != g_burns.rend(); ++it) {
        if (void* const skull = it->skull.Get()) ue_wrap::engine::TryGetActorLocation(skull, it->at);
        const float dx = it->at.X - at.X, dy = it->at.Y - at.Y, dz = it->at.Z - at.Z;
        if (now - it->ms > kBurnMs || dx * dx + dy * dy + dz * dz > kBurnCm * kBurnCm) continue;
        if (!Haunted(it->slot)) return false;
        slot = it->slot;
        return true;
    }
    return false;
}

void Choose(void* f, Haunt& h, const char* why) {
    ue_wrap::FVector at{};
    ue_wrap::engine::TryGetActorLocation(f, at);
    const uint8_t was = h.slot;
    uint8_t burner = 0;
    const bool lit = h.skull && BurnerOf(at, NowMs(), burner);
    h.slot = !h.skull ? RandomSlot() : lit ? burner : NearestSlot(at);
    if (h.skull && !lit) why = "its burner unknown: the nearest player";
    Apply(f, h);
    UE_LOGI("furfur_haunt: the %s Furfur %p haunts %s%u (%s; was %u)", h.skull ? "skull's" : "natural", f,
            h.slot ? "slot " : "the host ", h.slot, why, was);
}

void SendState(void* f, uint8_t slot, bool shown) {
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

// HOST: a Furfur born or standing at the start: enrolled (the haunted client needs a copy) and given its player, once.
void Meet(void* f) {
    if (!F::IsFurfur(f)) return;
    const auto [h, fresh] = g_haunts.Emplace(f, Haunt{});
    if (!fresh) return;
    coop::world_actor_sync::HostEnroll(f);
    h->skull = F::IsSkullBorn(f);
    Choose(f, *h, "first met");
}

// HOST: `move` is each try at a place, by its player's camera, and runs only while it is hidden: the natural one that hid
// since its last player gets another here, and a serve refused before is asked again.
void BeforeMove(void* f) {
    if (!F::IsFurfur(f)) return;
    Haunt* const held = g_haunts.Find(f);
    if (!held) return Meet(f);
    Haunt& h = *held;
    const bool hidden = F::IsHidden(f);
    if (!Haunted(h.slot) && (h.slot != 0 || Haunted(RandomSlot()))) Choose(f, h, "its player has no living body here");
    else if (h.hid && hidden && !h.skull && !h.forced) Choose(f, h, "it hid");
    else Apply(f, h);
    if (hidden) h.hid = false;
}

SG::Verdict OnMovePre(const SG::Call& call) {
    // CLIENT: a copy never places itself; the host's showing places it.
    if (Live(N::Role::Client) && !Off()) return SG::Verdict::Cancel;
    if (Live(N::Role::Host)) {
        ++g_dev.moves;
        if (!Off()) BeforeMove(call.object);
    }
    return SG::Verdict::Run;
}

SG::Verdict OnAppearPre(const SG::Call&) {
    if (!Live(N::Role::Client) || Off()) return SG::Verdict::Run;
    return g_appearing ? SG::Verdict::Run : SG::Verdict::Cancel;
}

void OnAppearPost(const SG::Call& call) {
    if (!Live(N::Role::Host)) return;
    coop::furfur_sight::OnHostAppear(call.object);
    if (Off() || !F::IsFurfur(call.object)) return;
    const Haunt* const h = g_haunts.Find(call.object);
    if (!h || h->slot == 0) return;
    F::SetSeenHere(call.object, false);  // its appear woke its audio and radar point
    SendState(call.object, h->slot, true);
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
    if (starter != 0xFF) g_microwaved[call.object] = {starter, NowMs()};
    return SG::Verdict::Run;
}

bool IsSkull(void* actor) { return actor && R::ClassNameOf(actor) == L"prop_wendSkull_C"; }

// HOST: a player let go of a skull it held or dragged.
void OnReleased(void* actor, uint8_t slot) {
    if (Live(N::Role::Host) && IsSkull(actor)) g_handled[actor] = {slot, NowMs()};
}

// HOST: who has a skull in hand now, or who last let go of it within kHandledMs; 0xFF for nobody.
uint8_t HandlerOf(void* skull, long long now) {
    const uint8_t holder = coop::prop_hold::HolderSlot(skull);
    if (holder != 0xFF) return holder;
    const auto* const last = g_handled.Find(skull);
    return last && now - last->second < kHandledMs ? last->first : 0xFF;
}

// HOST: a client let go of a held skull: the host's birth of it is that player's handling.
void OnBirth(uint8_t slot, coop::prop_drop_intent::BirthSource, const std::wstring&, const std::wstring& cls, void* actor) {
    if (actor && _wcsicmp(cls.c_str(), L"prop_wendSkull_C") == 0) g_handled[actor] = {slot, NowMs()};
}

// HOST: a skull's first ignite names its burner: the client whose light the host is running, the player whose press
// started the microwave it came out of, the player who last held or dragged it (who put it in the fire), or else the
// player nearest it.
SG::Verdict OnIgnitePre(const SG::Call& call) {
    if (!Live(N::Role::Host) || Off() || !call.object) return SG::Verdict::Run;
    const long long now = NowMs();
    if (!g_burned.Emplace(call.object, now).second) return SG::Verdict::Run;
    Burn b;
    b.ms = now;
    b.skull.Set(call.object);
    ue_wrap::engine::TryGetActorLocation(call.object, b.at);
    const char* how = "the player nearest it";
    const uint8_t lighting = coop::prop_act_fire_ask::LightingSlot();
    const auto* const mw = g_microwaved.Find(call.object);
    const uint8_t handler = HandlerOf(call.object, now);
    if (lighting != 0xFF) {
        b.slot = lighting;
        how = "its light";
    } else if (mw && now - mw->second < kMicrowaveMs) {
        b.slot = mw->first;
        how = "its microwave's start";
    } else if (handler != 0xFF && BodyOf(handler)) {
        b.slot = handler;
        how = "the player who handled it last";
    } else {
        b.slot = NearestSlot(b.at);
    }
    g_burns.push_back(b);
    if (g_burns.size() > 16) g_burns.erase(g_burns.begin());
    UE_LOGI("furfur_haunt: a wend skull burns at %.0f %.0f %.0f -- its Furfurs haunt %s%u (%s)", b.at.X, b.at.Y, b.at.Z,
            b.slot ? "slot " : "the host ", b.slot, how);
    return SG::Verdict::Run;
}

std::atomic<bool> g_watched{false};

}  // namespace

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
    g_births.clear();
    AB::Drain(AB::Bit(AB::Class::Furfur), g_births);
    if (!Live(N::Role::Host) || Off()) return;
    for (const AB::Event& e : g_births)
        if (e.kind == AB::Kind::Birth && R::IsLiveByIndex(e.obj, e.index)) Meet(e.obj);
}

void OnPeerGone(uint8_t slot) {
    if (slot == 0 || !Live(N::Role::Host) || Off()) return;
    // Its puppet is gone by now, so no choice falls on it.
    g_haunts.ForEach([slot](void* f, Haunt& h) {
        if (h.slot == slot && F::IsFurfur(f)) Choose(f, h, "its player left");
    });
}

void OnHostDisappear(void* furfur) {
    if (!Live(N::Role::Host) || Off()) return;
    Haunt* const h = g_haunts.Find(furfur);
    if (!h) return;
    h->hid = true;
    if (h->slot != 0) SendState(furfur, h->slot, false);
}

void OnState(const N::FurfurStatePayload& p) {
    if (Off()) return;
    void* const f = coop::element::LiveActorOfType(p.eid, coop::element::ElementType::WorldActor);
    if (!f || !F::IsFurfur(f)) {
        UE_LOGW("furfur_haunt: the host's Furfur eid=%u has no copy here -- its %s is not seen", p.eid,
                p.shown ? "showing" : "vanishing");
        return;
    }
    const long long now = NowMs();
    if (p.shown) {
        g_appearing = true;
        const bool ran = F::AppearAt(f, ue_wrap::FVector{p.x, p.y, p.z}, p.yaw);
        g_appearing = false;
        if (ran) ++g_dev.shown;
        g_fadedMs.Erase(f);
        UE_LOGI("furfur_haunt: the Furfur eid=%u that haunts this player shows at %.0f %.0f %.0f (ran %d)", p.eid, p.x,
                p.y, p.z, ran ? 1 : 0);
        return;
    }
    const long long* const faded = g_fadedMs.Find(f);
    if (F::IsHidden(f) || (faded && now - *faded < kFadeAgainMs)) return;
    ue_wrap::FVector at{};
    if (F::WasSeen(f) && ue_wrap::engine::TryGetActorLocation(f, at)) coop::furfur_sight::NoteSeen(at.X, at.Y, at.Z);
    if (F::Fade(f)) ++g_dev.faded;
    g_fadedMs[f] = now;
    UE_LOGI("furfur_haunt: the Furfur eid=%u that haunts this player vanishes", p.eid);
}

void NoteFaded(void* copy) { g_fadedMs[copy] = NowMs(); }

uint8_t HauntedSlot(void* furfur) {
    const Haunt* const h = g_haunts.Find(furfur);
    return h ? h->slot : 0;
}

void DevHaunt(void* furfur, uint8_t slot) {
    Haunt& h = g_haunts[furfur];
    h.slot = slot;
    h.forced = true;
    Apply(furfur, h);
    UE_LOGI("furfur_haunt: [dev] the Furfur %p haunts slot %u", furfur, slot);
}

DevCounts DevRead() { return g_dev; }

uint64_t DevTargets() {
    uint64_t mask = 0;
    for (uint8_t s = 0; s < N::kMaxPeers; ++s)
        if (Haunted(s)) mask |= uint64_t{1} << s;
    return mask;
}

uint8_t DevHandler(void* skull) { return HandlerOf(skull, NowMs()); }

void OnDisconnect() {
    g_haunts.Clear();
    g_births.clear();
    g_fadedMs.Clear();
    g_burns.clear();
    g_burned.Clear();
    g_microwaved.Clear();
    g_handled.Clear();
    g_appearing = false;
}

}  // namespace coop::furfur_haunt
