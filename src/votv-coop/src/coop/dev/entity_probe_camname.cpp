// src/coop/dev/entity_probe_camname.cpp -- part of entity_probe (see coop/dev/entity_probe.h): the camname arm. TEST-ONLY.

#include "entity_probe_detail.h"   // co-located private header

#include "coop/dev/drill_chat.h"
#include "coop/dev/spawn_npc.h"
#include "coop/interactables/interactable_sync.h"
#include "ue_wrap/core/asset_load.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/field_io.h"

#include <string>

namespace coop::dev::entity_probe::detail {
namespace DC = coop::dev::drill_chat;

// VOTVCOOP_ENTITY_PROBE=camname: a camera the host's own game names is so named on the guests, with no player renaming it
// (coop/interactables/camera_screen_sync). HOST, once slot 1 lives and t >= 40 s: a camera beside its player and an Omega,
// whose camera is keyed by the Omega's element id; once both have a key and 10 s more, each is given a name of the drill's
// and its own saveInit run, as a load does. Slot 1, 5 s after the word: the names its two copies hold. HOST: `rig: VERDICT
// camname`: PASS when both are the host's, INVALID when a camera never had a key or no word came in kTimeoutMs. Red:
// VOTVCOOP_CAMERA_NAMES_OFF=1 (both keep the name each machine gave them).
bool CamNameMode() {
    return ArmIs("camname");
}

namespace {

constexpr const wchar_t* kNames[2] = {L"DRILL-PLACED", L"DRILL-OMEGA"};
constexpr uint64_t kTimeoutMs = 90000;

std::string Narrow(const std::wstring& w) {
    std::string s;
    for (wchar_t c : w) s.push_back(c < 128 ? static_cast<char>(c) : '?');
    return s;
}

std::wstring NameOf(void* cam) {
    const int32_t off = cam ? R::FindPropertyOffset(R::ClassOf(cam), L"cameraName") : -1;
    return off >= 0 ? ue_wrap::field_io::ReadFStringAt(cam, off) : std::wstring();
}

// The live camera whose key is an Omega's, or null.
void* OmegaCam() {
    for (const wchar_t* cls : {L"prop_camera_bad_C", L"prop_camera_C", L"prop_camera_good_C", L"prop_camera_ultra_C"})
        for (void* o : R::FindObjectsByClass(cls))
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__") &&
                coop::interactable_sync::CameraKeyOf(o).rfind(L"kerfur:", 0) == 0)
                return o;
    return nullptr;
}

bool Rename(void* cam, const wchar_t* name) {
    const int32_t off = R::FindPropertyOffset(R::ClassOf(cam), L"cameraName");
    ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(cam), L"saveInit"));
    return off >= 0 && f.valid() && ue_wrap::field_io::WriteFStringField(cam, off, name) && ue_wrap::Call(cam, f);
}

void HostStep(coop::net::Session& session, uint64_t t) {
    static int s_step = 0;
    static uint64_t s_at = 0;
    static void* s_placed = nullptr;
    const auto end = [](const char* outcome, const std::string& why) {
        UE_LOGI("rig: VERDICT camname %s -- %s", outcome, why.c_str());
        s_step = 9;
        ArmDone();
    };
    if (s_step == 0) {
        if (t < 40000u || !session.IsSlotWorldReady(1)) return;
        void* const cls = ue_wrap::asset_load::LoadObjectByPath(L"/Game/objects/prop_camera.prop_camera_C");
        ue_wrap::FVector at{};
        if (!cls || !E::TryGetActorLocation(coop::players::Registry::Get().Local(), at)) return;
        s_placed = E::SpawnActor(cls, ue_wrap::FVector{at.X + 150.f, at.Y, at.Z});
        coop::dev::spawn_npc::SpawnKerfurOmega();
        s_at = t;
        s_step = 1;
    } else if (s_step == 1) {
        void* const omega = OmegaCam();
        const bool keyed = s_placed && R::IsLive(s_placed) && omega && !coop::interactable_sync::CameraKeyOf(s_placed).empty();
        if (!keyed) {
            if (t >= s_at + kTimeoutMs) end("INVALID", "a camera never had a key on the host");
            return;
        }
        if (t < s_at + 10000u) return;
        const bool a = Rename(s_placed, kNames[0]), b = Rename(omega, kNames[1]);
        UE_LOGI("[CAMNAME] host: named (ran %d %d)", a ? 1 : 0, b ? 1 : 0);
        DC::Say("[CAMNAME] placed " + Narrow(coop::interactable_sync::CameraKeyOf(s_placed)));
        DC::Say("[CAMNAME] omega " + Narrow(coop::interactable_sync::CameraKeyOf(omega)));
        s_at = t;
        s_step = 2;
    } else if (s_step == 2) {
        std::string got[2];
        if (!DC::SeenRestOf("[CAMNAME] c 0 ", &got[0]) || !DC::SeenRestOf("[CAMNAME] c 1 ", &got[1])) {
            if (t >= s_at + kTimeoutMs) end("INVALID", "slot 1 never said its copies' names");
            return;
        }
        const bool ok = got[0] == Narrow(kNames[0]) && got[1] == Narrow(kNames[1]);
        end(ok ? "PASS" : "FAIL", "slot 1's placed camera is '" + got[0] + "', its Omega's '" + got[1] + "'");
    }
}

void ClientStep(uint64_t t) {
    static uint64_t s_at = 0;
    static bool s_said = false;
    std::string key[2];
    if (s_said || !DC::SeenRestOf("[CAMNAME] placed ", &key[0]) || !DC::SeenRestOf("[CAMNAME] omega ", &key[1])) return;
    if (!s_at) s_at = t;
    if (t < s_at + 5000u) return;
    s_said = true;
    for (int k = 0; k < 2; ++k) {
        void* const cam = coop::interactable_sync::FindCamera(std::wstring(key[k].begin(), key[k].end()));
        const std::string name = cam ? Narrow(NameOf(cam)) : std::string("(no copy)");
        DC::Say("[CAMNAME] c " + std::to_string(k) + " " + (name.empty() ? "(unnamed)" : name));
    }
}

}  // namespace

void CamNameStep(coop::net::Session& session, bool host, uint64_t t) {
    if (host) HostStep(session, t);
    else if (coop::players::Registry::Get().LocalPeerId() == 1) ClientStep(t);
}

}  // namespace coop::dev::entity_probe::detail
