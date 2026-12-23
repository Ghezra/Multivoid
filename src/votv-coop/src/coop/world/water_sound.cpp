// coop/world/water_sound.cpp -- see coop/world/water_sound.h.

#include "coop/world/water_sound.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/net/session.h"
#include "coop/player/hand_carry.h"

#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/core/ufunction_hook.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_audio.h"
#include "ue_wrap/facts/function_row.h"

#include <windows.h>

#include <cstring>
#include <unordered_map>

namespace coop::water_sound {
namespace {

namespace R = ue_wrap::reflection;
namespace sg = ue_wrap::script_gate;

UE_FACT_FN(kRowPlaySound2D, "water_sound", L"GameplayStatics", L"PlaySound2D", Declared);

// The classes whose 2D sounds are water's: each plays wade, splash, pour or flush sounds through PlaySound2D (the 0.9.0n
// scripts, read off each class's calls).
const wchar_t* const kWaterClasses[] = {
    L"prop_bucket_C", L"sink_C", L"prop_sponge_C", L"prop_waterCan_C", L"prop_waterShooter_C", L"prop_fishGun_C",
    L"toilet_C", L"prop_shower_C", L"faucet_C",
};

coop::net::Session* g_session = nullptr;
bool g_installed = false;
int32_t g_offSound = -1, g_offVolume = -1, g_offPitch = -1, g_offWco = -1;
std::unordered_map<void*, bool> g_isWater;  // by class: read once, a pointer compare after
Counts g_counts{};

bool IsWater(void* obj) {
    void* const cls = R::ClassOf(obj);
    if (!cls) return false;
    if (auto it = g_isWater.find(cls); it != g_isWater.end()) return it->second;
    const std::wstring name = R::ClassNameOf(obj);
    bool water = false;
    for (const wchar_t* w : kWaterClasses) water = water || name == w;
    g_isWater.emplace(cls, water);
    return water;
}

void* Attenuation() {
    // Held by slot and serial, since the collector may take it. The search walks the object array: at most once in 5 s.
    static ue_wrap::CachedObjRef s_att;
    static uint64_t s_nextFindMs = 0;
    if (void* const held = s_att.Get()) return held;
    const uint64_t now = ::GetTickCount64();
    if (now < s_nextFindMs) return nullptr;
    s_nextFindMs = now + 5000;
    s_att.Set(R::FindObject(L"att_default", L"SoundAttenuation"));
    return s_att.Get();
}

sg::Verdict OnSound2DPre(void* /*context*/, void* /*source*/, const uint8_t* parms) {
    if (!g_session || !g_session->running() || !g_session->connected() || !parms) return sg::Verdict::Run;
    // The item is the call's world context: every water item passes Self.
    void* source = nullptr;
    std::memcpy(&source, parms + g_offWco, sizeof(source));
    if (!source) return sg::Verdict::Run;
    if (!R::IsLive(source) || !IsWater(source)) return sg::Verdict::Run;
    // water_sound_off, the bucket sound arm's red: every water sound stays 2D, as before.
    static const bool s_off = coop::config::ResolveFlag(coop::config_registry::rows::water_sound_off);
    if (s_off) return sg::Verdict::Run;
    if (source == coop::hand_carry::LocalHeld()) {
        ++g_counts.inHand;
        return sg::Verdict::Run;
    }
    void* sound = nullptr;
    float volume = 1.f, pitch = 1.f;
    std::memcpy(&sound, parms + g_offSound, sizeof(sound));
    std::memcpy(&volume, parms + g_offVolume, sizeof(volume));
    std::memcpy(&pitch, parms + g_offPitch, sizeof(pitch));
    ue_wrap::FVector at{};
    void* const att = Attenuation();
    if (!sound || !att || !ue_wrap::engine::TryGetActorLocation(source, at)) return sg::Verdict::Run;
    ue_wrap::engine::PlaySoundAtLocation(source, sound, at, att, volume, pitch);
    if (++g_counts.placed <= 3)
        UE_LOGI("water_sound: %ls's 2D sound played at its place (%.0f, %.0f, %.0f)", R::ClassNameOf(source).c_str(), at.X,
                at.Y, at.Z);
    return sg::Verdict::Cancel;
}

}  // namespace

void Install(coop::net::Session* session) {
    g_session = session;
    if (g_installed) return;
    g_installed = true;
    const ue_wrap::facts::Resolved fn = ue_wrap::facts::Resolve(kRowPlaySound2D);
    if (!fn) return;
    g_offSound = R::FindParamOffset(fn.Fn(), L"Sound");
    g_offVolume = R::FindParamOffset(fn.Fn(), L"VolumeMultiplier");
    g_offPitch = R::FindParamOffset(fn.Fn(), L"PitchMultiplier");
    g_offWco = R::FindParamOffset(fn.Fn(), L"WorldContextObject");
    if (g_offSound < 0 || g_offVolume < 0 || g_offPitch < 0 || g_offWco < 0 ||
        !ue_wrap::ufunction_hook::InstallPreHook(fn, &OnSound2DPre, /*armed=*/true)) {
        UE_LOGE("water_sound: no pre hook on PlaySound2D (offsets %d/%d/%d) -- a bucket's sounds stay 2D for everyone",
                g_offSound, g_offVolume, g_offPitch);
        return;
    }
    UE_LOGI("water_sound: the water items' 2D sounds play at their place in a session");
}

Counts GetCounts() { return g_counts; }

}  // namespace coop::water_sound
