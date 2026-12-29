// coop/world/sound_relay.cpp -- see coop/world/sound_relay.h.

#include "coop/world/sound_relay.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"  // the sound drill's red arm of the send, impact_far_off
#include "coop/creatures/creature_show_table.h"  // a parked creature's own sounds cross with its shows
#include "coop/creatures/npc_mirror_brain.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/props/prop_rest_park.h"
#include "coop/props/prop_sound.h"        // ScopedSuppress2D::PlaceAt plays a cancelled sound at its actor
#include "coop/requester_feedback/requester_feedback.h"  // the slot a host-run verb is for
#include "coop/world/act_sounds.h"
#include "coop/world/sound_catalog.h"
#include "coop/world/sound_judge.h"

#include "ue_wrap/core/asset_load.h"
#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/object_path.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/core/ufunction_hook.h"
#include "ue_wrap/devices/grime.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_audio.h"
#include "ue_wrap/engine/engine_component.h"
#include "ue_wrap/engine/engine_mainplayer.h"
#include "ue_wrap/facts/function_row.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace coop::sound_relay {
namespace {

namespace R = ue_wrap::reflection;
namespace H = ue_wrap::ufunction_hook;
namespace N = coop::net;
namespace C = coop::sound_catalog;
using Verdict = ue_wrap::script_gate::Verdict;

UE_FACT_FN(kRowPlaySoundAt, "sound_relay", L"GameplayStatics", L"PlaySoundAtLocation", Dispatch);
UE_FACT_FN(kRowPlaySound2D, "sound_relay", L"GameplayStatics", L"PlaySound2D", Dispatch);
UE_FACT_FN(kRowSpawnSoundAt, "sound_relay", L"GameplayStatics", L"SpawnSoundAtLocation", Dispatch);
UE_FACT_FN(kRowDistanceTo, "sound_relay", L"Actor", L"GetDistanceTo", Declared);

constexpr uint64_t kRepeatSayMs = 10000;  // how often a repeating line is said

// The Blueprint functions whose sounds are relayed, with the class that declares each. kOwnPlayer: sent by the machine
// whose own player ran it, either role. kHostWorld: an actor that lives on the host alone, sent by the host. kGrime: a
// grime decal's own clean sound, sent by the machine that cleaned it -- grime_C::clean runs only where a sponge, a mop or a
// cleaner scrubbed it (another peer takes the clean's dirt from coop/interactables/grime_sync, not from clean). `bit` is
// the sound table's name for the caller: the sound it plays must allow it.
// kHostProp: a prop's physics impact. The host's is sent to every client, which plays it with client_park_rest on: its copy
// of a prop the host moves or rests is parked (coop/props/prop_rest_park) and strikes nothing. A client's own copy that
// simulates here (in its hand, or just let go) still plays its impacts, and a host impact landing where one just played is
// not played again. With the park off a client's copies strike for themselves, as before.
enum class From : uint8_t { kOwnPlayer, kHostWorld, kGrime, kHostProp };
struct Caller {
    const wchar_t* cls;
    const wchar_t* fn;
    From from;
    uint16_t bit;
};
constexpr Caller kCallers[] = {
    {L"mainPlayer_C", L"attack", From::kOwnPlayer, C::kAttack},   // a melee hit's impact sound
    {L"kocker_C", L"knock", From::kHostWorld, C::kKnock},         // the vent knocker's knocks (Ghezra/Multivoid#39)
    // The wandering church's bells (Ghezra/Multivoid#39): `bell` only calls the ubergraph at its bell entry, and the
    // ubergraph holds every PlaySoundAtLocation of the chime, so that is the frame the call is seen from.
    {L"church_C", L"ExecuteUbergraph_church", From::kHostWorld, C::kBell},
    {L"grime_C", L"ExecuteUbergraph_grime", From::kGrime, C::kGrime},   // a scrubbed decal's squelch (its clean's Sound)
    // The Ariral follower (Ghezra/Multivoid#63), the lantern prank's slapper among them: the punched door's impact sound
    // (SpawnSoundAtLocation), which comes from the door's surface and so stands in none of the class's own lists. Its other
    // sounds are in them and cross with its shows (coop/creatures/creature_show_host). A subclass's calls are this function's.
    {L"npc_arirFollower_C", L"ExecuteUbergraph_npc_arirFollower", From::kHostWorld, C::kArir},
    // A prop's impact sound (hitcpp, a custom event, so its frame is the component's ubergraph): the struck surface's
    // sound from the impact column, played where the game played it, after every test the game made there.
    {L"comp_physicsImpact_C", L"ExecuteUbergraph_comp_physicsImpact", From::kHostProp, C::kImpact},
    // The sparks a lightning analyzer throws over its point before it strikes; the host's roll bears it.
    {L"lightningHeightAnalyzer_C", L"ExecuteUbergraph_lightningHeightAnalyzer", From::kHostWorld, C::kSpark},
};
constexpr int kCallerCount = static_cast<int>(sizeof(kCallers) / sizeof(kCallers[0]));

std::atomic<N::Session*> g_session{nullptr};
// A placed sound's call and where its parameters lie: PlaySoundAtLocation and SpawnSoundAtLocation take the same ones.
struct PlacedFn {
    void* fn = nullptr;
    bool armed = false, failed = false;
    int32_t offSound = -1, offLoc = -1, offVol = -1, offPitch = -1;
};
PlacedFn g_play;
// SpawnSoundAtLocation returns the AudioComponent it plays through, so no pre hook takes it (a refused call would leave
// that unwritten): it is watched after the call, and the component it returns says the sound, the place, the volume
// and the pitch. On a client a host-world caller's component is stopped before it is heard.
void* g_spawnFn = nullptr;
bool g_spawnArmed = false, g_spawnFailed = false;
int32_t g_offAcSound = -1, g_offAcVol = -1, g_offAcPitch = -1;
// The function found for each listed caller, and the functions judged not to be one, each with its SlotId: a class's
// functions die with it (the church's ubergraph goes when the world is loaded anew) and another takes the address.
struct Listed {
    void* fn = nullptr;
    R::SlotId slot;
};
Listed g_callerFn[kCallerCount];
std::unordered_map<void*, R::SlotId> g_notCaller;
bool g_cancelSaid[kCallerCount] = {};
bool g_notReadySaid = false;
Counts g_counts;
std::unordered_map<uint16_t, uint32_t> g_playedOf;   // [dev] by index, how often a peer's sound played here
uint64_t g_nextRefusalSayMs[static_cast<int>(Refusal::kCount)] = {};
std::unordered_set<std::wstring> g_uncataloguedSaid;
std::unordered_set<std::wstring> g_loadFailedSaid;
std::unordered_map<std::wstring, ue_wrap::CachedObjRef> g_assets;   // path -> the loaded asset

// Impacts. The host sends at most kImpactSendPerSec a second (a pile's landing is a burst; the rest are dropped, counted).
// A client keeps where its own impacts played for kOwnImpactMs, and plays no host impact within kOwnImpactCm of one; it
// plays at most kImpactPlayPerWindow host impacts every kImpactWindowMs, as the game's own concurrency caps a burst.
constexpr uint32_t kImpactSendPerSec = 40;
constexpr uint64_t kOwnImpactMs = 500;
constexpr float kOwnImpactCm = 50.f;
constexpr uint32_t kImpactPlayPerWindow = 8;
constexpr uint64_t kImpactWindowMs = 100;
struct OwnImpact { float loc[3]; uint64_t ms; };
std::vector<OwnImpact> g_ownImpacts;
uint64_t g_impactSecond = 0, g_impactWindow = 0;
uint32_t g_impactSentThisSecond = 0, g_impactPlayedThisWindow = 0;
uint32_t g_impactSent = 0, g_impactCapped = 0, g_impactPlayed = 0, g_impactOwnSkipped = 0, g_impactBurstSkipped = 0;

void NoteOwnImpact(const float at[3]) {
    const uint64_t now = ::GetTickCount64();
    g_ownImpacts.erase(std::remove_if(g_ownImpacts.begin(), g_ownImpacts.end(),
                                      [now](const OwnImpact& o) { return now - o.ms > kOwnImpactMs; }),
                       g_ownImpacts.end());
    if (g_ownImpacts.size() < 64) g_ownImpacts.push_back({{at[0], at[1], at[2]}, now});
}

bool NearOwnImpact(const float at[3]) {
    const uint64_t now = ::GetTickCount64();
    for (const OwnImpact& o : g_ownImpacts) {
        if (now - o.ms > kOwnImpactMs) continue;
        const float dx = o.loc[0] - at[0], dy = o.loc[1] - at[1], dz = o.loc[2] - at[2];
        if (dx * dx + dy * dy + dz * dz <= kOwnImpactCm * kOwnImpactCm) return true;
    }
    return false;
}

bool SendOff() {
    static const bool s = coop::config::ResolveFlag(coop::config_registry::rows::sound_send_off);
    return s;
}

// The strike drill's red arm: a lightning analyzer's sparks are not sent.
bool SparksOff() {
    static const bool s = coop::config::ResolveEnum(::coop::config_registry::rows::strike_red) == "no_sparks";
    return s;
}

// The asset at `path`, loaded on first use and again when the engine has let it go. A path that does not load is said once.
void* Asset(const wchar_t* path) {
    ue_wrap::CachedObjRef& ref = g_assets[path];
    if (void* const o = ref.Get()) return o;
    void* const o = ue_wrap::asset_load::LoadObjectByPath(path);
    ref.Set(o);
    if (!o && g_loadFailedSaid.insert(path).second) UE_LOGW("sound_relay: '%ls' did not load -- not played", path);
    return o;
}

// The listed caller's index, or -1.
// Every Blueprint's PlaySoundAtLocation reaches the hook, so a function judged not to be a listed caller is remembered: a
// later call from it costs a hash lookup and a slot compare, not the name renders.
int CallerIndex(void* caller) {
    if (!caller) return -1;
    for (int i = 0; i < kCallerCount; ++i)
        if (g_callerFn[i].fn == caller && R::IsSlotStill(caller, g_callerFn[i].slot)) return i;
    const auto judged = g_notCaller.find(caller);
    if (judged != g_notCaller.end()) {
        if (R::IsSlotStill(caller, judged->second)) return -1;
        g_notCaller.erase(judged);
    }
    void* const owner = R::OuterOf(caller);
    for (int i = 0; i < kCallerCount; ++i) {
        if (owner && R::NameEquals(R::NameOf(caller), kCallers[i].fn) && R::NameEquals(R::NameOf(owner), kCallers[i].cls)) {
            g_callerFn[i] = {caller, R::SlotOf(caller)};
            UE_LOGI("sound_relay: %ls::%ls's sounds are relayed", kCallers[i].cls, kCallers[i].fn);
            return i;
        }
    }
    g_notCaller[caller] = R::SlotOf(caller);
    return -1;
}

// The game plays a prop's impact only within kImpactHearCm of this machine's camera (hitcpp's GetDistanceTo test), so the
// host sent none for a box landing beside a client far from it. On the HOST, inside that handler alone, GetDistanceTo
// answers with the nearest player's distance, its camera's or a client's puppet's: the impact plays here out of the
// host's hearing and is sent. Armed with client_park_rest, whose clients play the host's impacts; impact_far_off: as before.
constexpr float kImpactHearCm = 8500.f;
void* g_distFn = nullptr;
bool g_distArmed = false, g_distFailed = false;
uint32_t g_impactTestsForClient = 0;
// The clients' puppets where they stood, read at most every kPlayersReadMs: a settled pile's boxes test every frame each.
constexpr uint64_t kPlayersReadMs = 50;
uint64_t g_playersReadAt = 0;
int g_playerCount = 0;
ue_wrap::FVector g_players[coop::players::kMaxPeers];

bool FarImpactsWanted(N::Session& s) {
    static const bool off = coop::config::ResolveFlag(coop::config_registry::rows::impact_far_off);
    return !off && s.role() == N::Role::Host && coop::prop_rest_park::FlagSet();
}

void OnDistanceToPost(void* /*context*/, void* source, void* /*result*/) {
    const int i = CallerIndex(H::CurrentCallerFrame().function);
    if (i < 0 || kCallers[i].from != From::kHostProp || !source) return;
    auto* const result = static_cast<float*>(H::CurrentResult());
    if (!result || !(*result >= kImpactHearCm)) return;   // heard here already
    static R::InstanceOffset s_owner(L"owner");
    const int32_t off = s_owner.Of(source);
    void* const owner = off >= 0 ? *reinterpret_cast<void* const*>(static_cast<const char*>(source) + off) : nullptr;
    ue_wrap::FVector at{};
    if (!owner || !R::IsLive(owner) || !ue_wrap::engine::TryGetActorLocation(owner, at)) return;
    const uint64_t now = ::GetTickCount64();
    if (now - g_playersReadAt >= kPlayersReadMs) {
        g_playersReadAt = now;
        g_playerCount = 0;
        auto& reg = coop::players::Registry::Get();
        void* const local = reg.Local();
        void* bodies[coop::players::kMaxPeers + 1];
        const int n = reg.LiveBodies(bodies, coop::players::kMaxPeers + 1);
        for (int k = 0; k < n && g_playerCount < coop::players::kMaxPeers; ++k)
            if (bodies[k] != local && ue_wrap::engine::TryGetActorLocation(bodies[k], g_players[g_playerCount])) ++g_playerCount;
    }
    float best = *result;
    for (int k = 0; k < g_playerCount; ++k) {
        const ue_wrap::FVector& p = g_players[k];
        const float dx = p.X - at.X, dy = p.Y - at.Y, dz = p.Z - at.Z;
        const float d = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (d < best) best = d;
    }
    if (best >= kImpactHearCm) return;
    *result = best;
    ++g_impactTestsForClient;
    ++g_counts.impactTestsForClient;
}

// An analyzer throws fifty sparks in seven seconds, and no receiver can tell one analyzer's from another's, so each
// per-sound line of an entry a spark may play is said at most every kRepeatSayMs, the rest counted.
struct Repeat {
    uint64_t nextMs = 0;
    unsigned held = 0;
};
Repeat g_sparkPlayedHere, g_sparkSent, g_sparkPlayed;

// Whether to say `entry`'s line now; `held` is how many went unsaid since the last one said.
bool SayNow(const C::Entry& entry, Repeat& r, unsigned& held) {
    held = 0;
    if (!(entry.callers & C::kSpark)) return true;
    const uint64_t now = ::GetTickCount64();
    if (now < r.nextMs) {
        ++r.held;
        return false;
    }
    r.nextMs = now + kRepeatSayMs;
    held = r.held;
    r.held = 0;
    return true;
}

// Counts a refusal and says it, the first of its kind at once and then at most every kRepeatSayMs.
void Refuse(int senderSlot, Refusal why, unsigned index) {
    const int w = static_cast<int>(why);
    ++g_counts.refused[w];
    const uint64_t now = ::GetTickCount64();
    if (now < g_nextRefusalSayMs[w]) return;
    g_nextRefusalSayMs[w] = now + kRepeatSayMs;
    UE_LOGI("sound_relay: refused %s -- slot %d's sound index %u (%u so far)", RefusalName(why), senderSlot, index,
            g_counts.refused[w]);
}

// True when the table does not hold the sound for that caller (said once per path); the caller may then skip it by name.
bool SendSound(N::Session& s, void* sound, uint16_t bit, const float at[3], float volume, float pitch, const wchar_t* cls,
               const wchar_t* fn);
void SendIndex(N::Session& s, uint16_t index, const C::Entry& entry, uint16_t bit, const float at[3], float volume, float pitch,
               int skipSlot);

// Whether `source` is a parked creature whose own lists hold `sound`: its shows carry it to every copy.
bool ShownByCreature(void* source, void* sound) {
    void* const cls = source ? R::ClassOf(source) : nullptr;
    if (!cls || !coop::npc_mirror_brain::IsParkedClass(cls)) return false;
    const coop::creature_show_table::Lists* const lists = coop::creature_show_table::Peek(cls);
    return lists && coop::creature_show_table::AssetIndex(*lists, sound) >= 0;
}

Verdict OnPlacedPre(const PlacedFn& at, void* source, const uint8_t* parms) {
    const int i = CallerIndex(H::CurrentCallerFrame().function);
    if (i < 0) return Verdict::Run;
    N::Session* const s = g_session.load(std::memory_order_acquire);
    if (!s || !s->connected() || !source) return Verdict::Run;
    // The host's world plays its sounds on the host alone, and the host's relayed copy is the one every client hears: a
    // client's own copy of such an actor (the church is a level actor) plays nothing.
    if (kCallers[i].from == From::kHostWorld && s->role() == N::Role::Client) {
        if (!g_cancelSaid[i]) {
            g_cancelSaid[i] = true;
            UE_LOGI("sound_relay: this client's %ls::%ls sounds are cancelled -- the host's relayed sound is the one it hears",
                    kCallers[i].cls, kCallers[i].fn);
        }
        return Verdict::Cancel;
    }
    const From from = kCallers[i].from;
    if (from == From::kHostProp) {
        void* const sound = *reinterpret_cast<void* const*>(parms + at.offSound);
        float loc[3];
        std::memcpy(loc, parms + at.offLoc, sizeof(loc));
        if (s->role() == N::Role::Client) {   // a copy simulating here struck something: its own sound, kept
            ++g_counts.ownImpacts;
            NoteOwnImpact(loc);
            return Verdict::Run;
        }
        if (!sound) return Verdict::Run;
        const uint64_t second = ::GetTickCount64() / 1000;
        if (second != g_impactSecond) {
            g_impactSecond = second;
            g_impactSentThisSecond = 0;
        }
        if (g_impactSentThisSecond >= kImpactSendPerSec) {
            ++g_impactCapped;
            return Verdict::Run;
        }
        ++g_impactSentThisSecond;
        SendSound(*s, sound, kCallers[i].bit, loc, at.offVol >= 0 ? *reinterpret_cast<const float*>(parms + at.offVol) : 1.f,
                  at.offPitch >= 0 ? *reinterpret_cast<const float*>(parms + at.offPitch) : 1.f, kCallers[i].cls,
                  kCallers[i].fn);
        return Verdict::Run;
    }
    if (from == From::kOwnPlayer ? source != coop::players::Registry::Get().Local()
        : from == From::kGrime   ? !ue_wrap::grime::IsGrime(source)
                                 : s->role() != N::Role::Host)
        return Verdict::Run;
    void* const sound = *reinterpret_cast<void* const*>(parms + at.offSound);
    if (!sound || ShownByCreature(source, sound)) return Verdict::Run;
    float loc[3];
    std::memcpy(loc, parms + at.offLoc, sizeof(loc));
    SendSound(*s, sound, kCallers[i].bit, loc, at.offVol >= 0 ? *reinterpret_cast<const float*>(parms + at.offVol) : 1.f,
              at.offPitch >= 0 ? *reinterpret_cast<const float*>(parms + at.offPitch) : 1.f, kCallers[i].cls,
              kCallers[i].fn);
    return Verdict::Run;
}

Verdict OnPlaySoundAtPre(void* /*context*/, void* source, const uint8_t* parms) { return OnPlacedPre(g_play, source, parms); }
void OnSpawnSoundAtPost(void* /*context*/, void* source, void* result) {
    const int i = CallerIndex(H::CurrentCallerFrame().function);
    if (i < 0 || kCallers[i].from != From::kHostWorld) return;
    N::Session* const s = g_session.load(std::memory_order_acquire);
    void* const ac = result;  // the call's return, the AudioComponent
    if (!s || !s->connected() || !source || !ac || !R::IsLive(ac)) return;
    if (s->role() == N::Role::Client) {
        ue_wrap::ParamFrame stop(R::FindDispatchFunctionCached(R::ClassOf(ac), L"Stop"));
        if (stop.valid()) ue_wrap::Call(ac, stop);
        if (!g_cancelSaid[i]) {
            g_cancelSaid[i] = true;
            UE_LOGI("sound_relay: this client's %ls::%ls spawned sounds are stopped -- the host's relayed sound is the one "
                    "it hears", kCallers[i].cls, kCallers[i].fn);
        }
        return;
    }
    if (g_offAcSound < 0) {
        void* const cls = R::ClassOf(ac);
        g_offAcSound = R::FindPropertyOffset(cls, L"Sound");
        g_offAcVol = R::FindPropertyOffset(cls, L"VolumeMultiplier");
        g_offAcPitch = R::FindPropertyOffset(cls, L"PitchMultiplier");
        if (g_offAcSound < 0) return;
    }
    void* const sound = *reinterpret_cast<void* const*>(static_cast<const uint8_t*>(ac) + g_offAcSound);
    if (ShownByCreature(source, sound)) return;
    ue_wrap::FVector where{};
    if (!sound || !ue_wrap::engine::TryGetComponentLocation(ac, where)) return;
    const float at[3] = {where.X, where.Y, where.Z};
    const auto f = [ac](int32_t off) { return off >= 0 ? *reinterpret_cast<const float*>(static_cast<const uint8_t*>(ac) + off) : 1.f; };
    SendSound(*s, sound, kCallers[i].bit, at, f(g_offAcVol), f(g_offAcPitch), kCallers[i].cls, kCallers[i].fn);
}

// A sound this machine played for a listed caller, sent by its index when the table holds it for that caller.
bool SendSound(N::Session& s, void* sound, uint16_t bit, const float at[3], float volume, float pitch, const wchar_t* cls,
               const wchar_t* fn) {
    // Until this peer's table is built it sends nothing (the next sound tries again), and says so once.
    if (!C::Ready()) {
        ++g_counts.notReadyHere;
        if (!g_notReadySaid) {
            g_notReadySaid = true;
            UE_LOGI("sound_relay: catalogue not ready -- this peer sends no sound until its table builds (said once)");
        }
        return false;
    }
    const std::wstring path = ue_wrap::object_path::Of(sound);
    const uint16_t index = C::IndexOf(path);
    const C::Entry* const entry = C::Find(index);
    if (!entry || !(entry->callers & bit)) {
        ++g_counts.notCatalogued;
        if (g_uncataloguedSaid.insert(path).second)
            UE_LOGW("sound_relay: not catalogued: %ls from %ls::%ls is not in the sound table for that caller -- it is not "
                    "relayed", path.c_str(), cls, fn);
        return true;
    }
    SendIndex(s, index, *entry, bit, at, volume, pitch, -1);
    return false;
}

// The table's sound at `index`, played here at `at`, to every other peer: a client's to the host, the host's to every client
// but `skipSlot`.
void SendIndex(N::Session& s, uint16_t index, const C::Entry& entry, uint16_t bit, const float at[3], float volume, float pitch,
               int skipSlot) {
    ++g_counts.playedHere;
    g_counts.lastPlayedHere = index;
    const bool impact = bit == C::kImpact;   // a pile lands in dozens: counted, said at the session's end
    unsigned held = 0;
    if (!impact && SayNow(entry, g_sparkPlayedHere, held))
        UE_LOGI("sound_relay: played here index %u '%ls' (%u unsaid before it)", static_cast<unsigned>(index),
                entry.path.c_str(), held);
    if (SendOff()) {
        UE_LOGI("sound_relay: sound_send_off: index %u is not sent", static_cast<unsigned>(index));
        return;
    }
    if (SparksOff() && (entry.callers & C::kSpark)) return;
    N::SoundAtPayload p{};
    p.sound = index;
    std::memcpy(p.loc, at, sizeof(p.loc));
    p.volume = volume;
    p.pitch = pitch;
    p.catalogue = C::Digest();
    s.SendReliable(N::ReliableKind::SoundAt, &p, sizeof(p), skipSlot);
    ++g_counts.sent;
    if (impact) {
        if (++g_impactSent <= 3) UE_LOGI("sound_relay: a prop's impact sent, index %u (#%u)", static_cast<unsigned>(index), g_impactSent);
    } else if (SayNow(entry, g_sparkSent, held)) {
        UE_LOGI("sound_relay: sent index %u at (%.0f,%.0f,%.0f) (%u unsaid before it)", static_cast<unsigned>(index),
                p.loc[0], p.loc[1], p.loc[2], held);
    }
}

// An act's sound (coop/world/act_sounds) to the other peers, at the device that plays it, or at this player for its body, its
// hand's item and a thing its own act just destroyed.
void SendAct(N::Session& s, const coop::act_sounds::Row& row, void* source, bool held, float volume, float pitch, int skipSlot) {
    if (!C::Ready()) {
        ++g_counts.notReadyHere;
        return;
    }
    const uint16_t index = C::IndexOf(row.path);
    const C::Entry* const entry = C::Find(index);
    void* const me = coop::players::Registry::Get().Local();
    ue_wrap::FVector where{};
    const bool atSource = !held && ue_wrap::engine::TryGetActorLocation(source, where);
    if (!entry || (!atSource && (!me || !ue_wrap::engine::TryGetActorLocation(me, where)))) return;
    const float at[3] = {where.X, where.Y, where.Z};
    SendIndex(s, index, *entry, C::kAct, at, volume, pitch, skipSlot);
}

// A 2D sound (GameplayStatics::PlaySound2D) is heard by this machine's player alone, wherever it is. The item in this player's
// hand plays its use's sounds so (the mop's and the sponge's dip, a bucket's scoop, its water thrown out, its fuel poured, an
// effect item's fire sound), so another player never heard them. One the hand's item plays goes out placed at this player, by its
// index, when the table holds it for a hand item; the receiver plays it with the entry's attenuation (att_default, which
// the items' own placed sounds use).
void* g_fn2D = nullptr;
bool g_armed2D = false, g_install2DFailed = false;
int32_t g_off2DSound = -1, g_off2DVol = -1, g_off2DPitch = -1;

// A held item plays the same few 2D sounds again and again, most of them none of the table's: the ones the table did not
// hold for a hand item are kept by the sound and its name, so the path is built once for each, not on every play.
struct NotListed {
    void* sound = nullptr;
    R::FName name{};
};
constexpr int kNotListedKept = 8;
NotListed g_notListed[kNotListedKept];
int g_notListedNext = 0;

bool KnownNotListed(void* sound, const R::FName& name) {
    for (const NotListed& n : g_notListed)
        if (n.sound == sound && n.name.ComparisonIndex == name.ComparisonIndex && n.name.Number == name.Number) return true;
    return false;
}

int g_suppress2DDepth = 0;       // ScopedSuppress2D's live count (game thread)
int g_suppress2DCancelled = 0;   // 2D sounds cancelled under it, since the process began

// The 2D sounds cancelled under a scope, kept so the scope's owner can play them at a place. A replay plays a handful at
// most; one past the cap is cancelled and not kept.
struct CancelledSound {
    void* sound;
    float volume;
    float pitch;
};
constexpr int kKeptCancelled = 8;
CancelledSound g_kept[kKeptCancelled];
int g_keptCount = 0;

// Actors whose 2D sounds this machine must not hear (Mute2DFrom): a flesh rain the host runs for a far client.
constexpr int kMutedMax = 8;
void* g_muted[kMutedMax] = {};

bool Muted(void* source) {
    if (!source) return false;
    for (void*& m : g_muted) {
        if (m && !R::IsLive(m)) m = nullptr;
        if (m && m == source) return true;
    }
    return false;
}

Verdict OnPlaySound2DPre(void* /*context*/, void* source, const uint8_t* parms) {
    if (Muted(source)) {
        static uint32_t s_muted = 0;
        if (++s_muted <= 3 || (s_muted & (s_muted - 1)) == 0)
            UE_LOGI("sound_relay: a 2D sound of %ls not heard here -- it is another player's (#%u)", R::ClassNameOf(source).c_str(),
                    s_muted);
        return Verdict::Cancel;
    }
    if (g_suppress2DDepth > 0) {
        ++g_suppress2DCancelled;
        void* const sound = g_off2DSound >= 0 ? *reinterpret_cast<void* const*>(parms + g_off2DSound) : nullptr;
        if (sound && g_keptCount < kKeptCancelled)
            g_kept[g_keptCount++] = {sound, g_off2DVol >= 0 ? *reinterpret_cast<const float*>(parms + g_off2DVol) : 1.f,
                                     g_off2DPitch >= 0 ? *reinterpret_cast<const float*>(parms + g_off2DPitch) : 1.f};
        return Verdict::Cancel;
    }
    N::Session* const s = g_session.load(std::memory_order_acquire);
    if (!s || !s->connected() || !source) return Verdict::Run;
    void* const me = coop::players::Registry::Get().Local();
    ue_wrap::engine::MainPlayerGrabState gs{};
    if (!me) return Verdict::Run;
    const bool held = ue_wrap::engine::ReadMainPlayerGrabState(me, gs) && gs.holdingActor && gs.holdingActor == source;
    void* const sound = *reinterpret_cast<void* const*>(parms + g_off2DSound);
    // A verb the host runs for a client is that client's act: its feedback scope sends it (OnFeedbackSound).
    if (!coop::act_sounds::Off() && coop::requester_feedback::CurrentSlot() == 0xFF) {
        const coop::act_sounds::Row* const row = coop::act_sounds::Match(source, sound, held);
        if (row && coop::act_sounds::IsBody(*row) && source != me) return Verdict::Run;   // a puppet's body
        if (row) {
            SendAct(*s, *row, source, held, g_off2DVol >= 0 ? *reinterpret_cast<const float*>(parms + g_off2DVol) : 1.f,
                    g_off2DPitch >= 0 ? *reinterpret_cast<const float*>(parms + g_off2DPitch) : 1.f, -1);
            return Verdict::Run;
        }
    }
    if (!held) return Verdict::Run;
    ue_wrap::FVector where{};
    if (!sound || !ue_wrap::engine::TryGetActorLocation(me, where)) return Verdict::Run;
    const float at[3] = {where.X, where.Y, where.Z};
    const R::FName name = R::NameOf(sound);
    if (KnownNotListed(sound, name)) return Verdict::Run;
    if (SendSound(*s, sound, C::kHand, at, g_off2DVol >= 0 ? *reinterpret_cast<const float*>(parms + g_off2DVol) : 1.f,
                  g_off2DPitch >= 0 ? *reinterpret_cast<const float*>(parms + g_off2DPitch) : 1.f, L"(the hand's item)",
                  L"PlaySound2D")) {
        g_notListed[g_notListedNext] = {sound, name};
        g_notListedNext = (g_notListedNext + 1) % kNotListedKept;
    }
    return Verdict::Run;
}

void Install2DHook() {
    if (g_fn2D || g_install2DFailed) return;
    const ue_wrap::facts::Resolved fn = ue_wrap::facts::Resolve(kRowPlaySound2D);
    if (!fn) return;
    g_off2DSound = R::FindParamOffset(fn.Fn(), L"Sound");
    g_off2DVol = R::FindParamOffset(fn.Fn(), L"VolumeMultiplier");
    g_off2DPitch = R::FindParamOffset(fn.Fn(), L"PitchMultiplier");
    if (g_off2DSound < 0 || !H::InstallPreHook(fn, &OnPlaySound2DPre, /*armed=*/false)) {
        g_install2DFailed = true;
        UE_LOGE("sound_relay: no pre hook on PlaySound2D (Sound %d) -- a hand item's sounds are not relayed", g_off2DSound);
        return;
    }
    g_fn2D = fn.Fn();
}

void InstallPlaced(PlacedFn& at, const ue_wrap::facts::Function& row, H::PreNativeCallback hook, const char* name) {
    if (at.fn || at.failed) return;
    const ue_wrap::facts::Resolved fn = ue_wrap::facts::Resolve(row);
    if (!fn) return;
    at.offSound = R::FindParamOffset(fn.Fn(), L"Sound");
    at.offLoc = R::FindParamOffset(fn.Fn(), L"Location");
    at.offVol = R::FindParamOffset(fn.Fn(), L"VolumeMultiplier");
    at.offPitch = R::FindParamOffset(fn.Fn(), L"PitchMultiplier");
    if (at.offSound < 0 || at.offLoc < 0 || !H::InstallPreHook(fn, hook, /*armed=*/false)) {
        at.failed = true;
        UE_LOGE("sound_relay: no pre hook on %s (Sound %d, Location %d) -- its sounds are not relayed", name, at.offSound,
                at.offLoc);
        return;
    }
    at.fn = fn.Fn();
}

void InstallHook() {
    InstallPlaced(g_play, kRowPlaySoundAt, &OnPlaySoundAtPre, "PlaySoundAtLocation");
    if (!g_spawnFn && !g_spawnFailed) {
        const ue_wrap::facts::Resolved fn = ue_wrap::facts::Resolve(kRowSpawnSoundAt);
        if (fn) {
            if (H::InstallPostHook(fn, &OnSpawnSoundAtPost, /*armed=*/false)) g_spawnFn = fn.Fn();
            else {
                g_spawnFailed = true;
                UE_LOGE("sound_relay: no post hook on SpawnSoundAtLocation -- its sounds are not relayed");
            }
        }
    }
}

void InstallDistanceHook() {
    if (g_distFn || g_distFailed) return;
    const ue_wrap::facts::Resolved fn = ue_wrap::facts::Resolve(kRowDistanceTo);
    if (!fn) return;
    if (!H::InstallPostHook(fn, &OnDistanceToPost, /*armed=*/false)) {
        g_distFailed = true;
        UE_LOGE("sound_relay: no post hook on GetDistanceTo -- a prop's impact far from the host is not sent");
        return;
    }
    g_distFn = fn.Fn();
}

void ArmDistance(bool want) {
    if (g_distFn && want != g_distArmed && H::SetArmed(g_distFn, &OnDistanceToPost, want)) g_distArmed = want;
}

void ArmPlaced(PlacedFn& at, H::PreNativeCallback hook, bool want) {
    if (at.fn && want != at.armed && H::SetArmed(at.fn, hook, want)) at.armed = want;
}

}  // namespace

const char* RefusalName(Refusal r) {
    switch (r) {
    case Refusal::NotReady: return "catalogue not ready";
    case Refusal::Digest:   return "digest";
    case Refusal::Index:    return "index";
    case Refusal::Caller:   return "caller";
    case Refusal::NoBody:   return "nobody";
    case Refusal::Reach:    return "reach";
    case Refusal::Budget:   return "budget";
    default:                return "?";
    }
}

Counts GetCounts() { return g_counts; }

void Mute2DFrom(void* actor) {
    if (!actor) return;
    for (void*& m : g_muted)
        if (!m || !R::IsLive(m)) {
            m = actor;
            return;
        }
    g_muted[0] = actor;
}

ScopedSuppress2D::ScopedSuppress2D() : m_before(g_suppress2DCancelled), m_keptBase(g_keptCount) { ++g_suppress2DDepth; }
ScopedSuppress2D::~ScopedSuppress2D() {
    if (--g_suppress2DDepth == 0) g_keptCount = 0;
}
int ScopedSuppress2D::Cancelled() const { return g_suppress2DCancelled - m_before; }

int ScopedSuppress2D::PlaceAt(void* actor) {
    int played = 0;
    for (int i = m_keptBase; i < g_keptCount; ++i)
        if (coop::prop_sound::PlaySoundAtActor(actor, g_kept[i].sound, g_kept[i].volume, g_kept[i].pitch)) ++played;
    g_keptCount = m_keptBase;
    return played;
}

int ScopedSuppress2D::PlaceForAll(void* actor, const wchar_t* sound) {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    const bool host = s && s->connected() && s->role() == N::Role::Host;
    int played = 0;
    for (int i = m_keptBase; host && i < g_keptCount; ++i) {
        const CancelledSound& k = g_kept[i];
        const coop::act_sounds::Row* const row = coop::act_sounds::Match(actor, k.sound, /*held=*/false);
        if (!row || !R::NameEquals(R::NameOf(k.sound), sound)) continue;
        SendAct(*s, *row, actor, /*held=*/false, k.volume, k.pitch, -1);
        if (coop::prop_sound::PlaySoundAtActor(actor, k.sound, k.volume, k.pitch)) ++played;
    }
    g_keptCount = m_keptBase;
    return played;
}

void OnFeedbackSound(void* source, void* sound, float volume, float pitch, uint8_t slot) {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    if (!s || !s->connected() || !source || !R::IsLive(source) || coop::act_sounds::Off()) return;
    const coop::act_sounds::Row* const row = coop::act_sounds::Match(source, sound, /*held=*/false);
    if (!row || coop::act_sounds::IsBody(*row)) return;
    SendAct(*s, *row, source, /*held=*/false, volume, pitch, slot);
    coop::prop_sound::PlaySoundAtActor(source, sound, volume, pitch);
}

uint32_t PlayedOf(uint16_t index) {
    const auto it = g_playedOf.find(index);
    return it == g_playedOf.end() ? 0 : it->second;
}

void Install(N::Session* session) {
    g_session.store(session, std::memory_order_release);
    InstallHook();
    Install2DHook();
    InstallDistanceHook();
    const bool want = session && session->connected();
    ArmDistance(want && FarImpactsWanted(*session));
    ArmPlaced(g_play, &OnPlaySoundAtPre, want);
    if (g_spawnFn && want != g_spawnArmed && H::SetArmed(g_spawnFn, &OnSpawnSoundAtPost, want)) g_spawnArmed = want;
    if (g_fn2D && want != g_armed2D && H::SetArmed(g_fn2D, &OnPlaySound2DPre, want)) g_armed2D = want;
}

void OnSoundAt(int senderSlot, const N::SoundAtPayload& p) {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    if (!s || senderSlot < 0 || senderSlot >= N::kMaxPeers) return;
    // A client's one link is the host, whose sound is judged already; the host hears clients only, and judges each ask.
    const bool host = s->role() == N::Role::Host;
    if (host && senderSlot < 1) return;
    void* const local = coop::players::Registry::Get().Local();
    if (!local) return;
    const C::Entry* entry = nullptr;
    switch (C::Lookup(p.catalogue, p.sound, entry)) {
    case C::Resolve::Ok: break;
    case C::Resolve::NotReady: Refuse(senderSlot, Refusal::NotReady, p.sound); return;
    case C::Resolve::Digest:   Refuse(senderSlot, Refusal::Digest, p.sound); return;
    case C::Resolve::Index:    Refuse(senderSlot, Refusal::Index, p.sound); return;
    }
    if (host) {
        Refusal why{};
        if (!coop::sound_judge::Allow(*s, static_cast<uint8_t>(senderSlot), *entry, p, why)) {
            Refuse(senderSlot, why, p.sound);
            return;
        }
    }
    if (!std::isfinite(p.loc[0]) || !std::isfinite(p.loc[1]) || !std::isfinite(p.loc[2])) return;
    // A client hears the host's prop impacts: none where its own copy just struck, and no more than a burst's worth.
    const bool impact = !host && (entry->callers & C::kImpact) != 0;
    if (impact) {
        // With the rest park off every copy here simulates and strikes for itself, at its own places and times (a pile
        // played 22 of its own against the host's 18, none within reach of a host one): the host's would be heard twice.
        if (!coop::prop_rest_park::FlagSet()) {
            ++g_counts.impactsSkippedOff;
            return;
        }
        if (NearOwnImpact(p.loc)) {
            ++g_impactOwnSkipped;
            ++g_counts.impactsSkippedOwn;
            return;
        }
        const uint64_t window = ::GetTickCount64() / kImpactWindowMs;
        if (window != g_impactWindow) {
            g_impactWindow = window;
            g_impactPlayedThisWindow = 0;
        }
        if (g_impactPlayedThisWindow >= kImpactPlayPerWindow) {
            ++g_impactBurstSkipped;
            ++g_counts.impactsSkippedBurst;
            return;
        }
        ++g_impactPlayedThisWindow;
        ++g_impactPlayed;
    }
    void* const sound = Asset(entry->path.c_str());
    if (!sound) return;
    void* const att = entry->attenuation ? Asset(entry->attenuation) : nullptr;
    N::SoundAtPayload out = p;
    C::Clamp(*entry, out.volume, out.pitch);
    ue_wrap::engine::PlaySoundAtLocation(local, sound, {out.loc[0], out.loc[1], out.loc[2]}, att, out.volume, out.pitch);
    ++g_counts.played;
    ++g_playedOf[p.sound];
    if (entry->callers & C::kSpark) ++g_counts.playedSparks;
    g_counts.lastPlayed = p.sound;
    unsigned held = 0;
    if ((!impact || g_impactPlayed <= 3) && SayNow(*entry, g_sparkPlayed, held))
        UE_LOGI("sound_relay: slot %d's index %u played '%ls' at (%.0f,%.0f,%.0f) (%u unsaid before it)", senderSlot,
                static_cast<unsigned>(p.sound), entry->path.c_str(), p.loc[0], p.loc[1], p.loc[2], held);
    // The host sends a client's judged sound to every other client, with the digest and the values it played.
    if (host) s->SendReliable(N::ReliableKind::SoundAt, &out, sizeof(out), senderSlot);
}

void OnDisconnect() {
    if (g_impactSent || g_impactCapped || g_impactPlayed || g_impactOwnSkipped || g_impactBurstSkipped)
        UE_LOGI("sound_relay: session end -- prop impacts: %u sent (%u over the send cap; %u impact tests passed for a client only), %u played "
                "from the host, %u skipped as this copy's own, %u skipped in a burst", g_impactSent, g_impactCapped,
                g_impactTestsForClient, g_impactPlayed, g_impactOwnSkipped, g_impactBurstSkipped);
    g_impactSent = g_impactCapped = g_impactPlayed = g_impactOwnSkipped = g_impactBurstSkipped = g_impactTestsForClient = 0;
    g_playersReadAt = 0;
    g_playerCount = 0;
    ArmDistance(false);
    g_ownImpacts.clear();
    ArmPlaced(g_play, &OnPlaySoundAtPre, false);
    if (g_spawnFn && g_spawnArmed && H::SetArmed(g_spawnFn, &OnSpawnSoundAtPost, false)) g_spawnArmed = false;
    if (g_fn2D && g_armed2D && H::SetArmed(g_fn2D, &OnPlaySound2DPre, false)) g_armed2D = false;
    for (NotListed& n : g_notListed) n = {};   // a new world may load other sounds at these addresses
    g_notListedNext = 0;
    g_session.store(nullptr, std::memory_order_release);
}

}  // namespace coop::sound_relay
