// src/coop/dev/entity_probe_04.cpp -- part 4 of 19 of entity_probe (see coop/dev/entity_probe.h); its arms are told where
// each is defined. TEST-ONLY.

#include "entity_probe_detail.h"   // co-located private header

namespace coop::dev::entity_probe::detail {

// VOTVCOOP_ENTITY_PROBE=sndpath: HOST 30 s: the Ariral follower's and the door's classes loaded; every loaded sound whose
// name holds "alien", "slap", "hack" or "punch" said with its object path (`[SND]`).
bool SndPathMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "sndpath";
    return v;
}

void SndPathStep(bool host, uint64_t t) {
    static bool s_done = false;
    if (!host || s_done || t < 30000u) return;
    s_done = true;
    for (const wchar_t* c : {L"npc_arirFollower_C", L"arirSlapper_C", L"door_C"})
        UE_LOGI("[SND] class %ls loaded=%d", c, CR::ResolveClass(c, CR::AnyFamily(), CR::Load::Immediate).cls ? 1 : 0);
    for (const wchar_t* cls : {L"SoundCue", L"SoundWave"})
        for (void* o : R::FindObjectsByClass(cls)) {
            if (!o) continue;
            std::wstring n = R::ToString(R::NameOf(o));
            std::wstring low = n;
            for (wchar_t& ch : low) ch = static_cast<wchar_t>(towlower(ch));
            if (low.find(L"alien") != std::wstring::npos || low.find(L"slap") != std::wstring::npos ||
                low.find(L"hack") != std::wstring::npos || low.find(L"punch") != std::wstring::npos || low == L"eat" ||
                low == L"swing" || low.find(L"argemus") != std::wstring::npos || low.find(L"kerfur2meow") != std::wstring::npos)
                UE_LOGI("[SND] %ls %ls", cls, ue_wrap::object_path::Of(o).c_str());
        }
    UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=camaim: a camera turned by one player points the same way on every peer. The camera is the
// one of smallest key. CLIENT slot 1: 50 s setAngle(30, -10, 60) on its copy; 60 s ten addAngle(2, 0, 0), one a tick.
// HOST: 75 s setAngle(-20, 5, 80). Every peer, each 5 s from 45 s to 100 s (`[CAMA]`): the camera's rot_x, rot_y, zoom.
bool CamAimMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "camaim";
    return v;
}

void CamAimStep(bool host, uint64_t t) {
    namespace SC = ue_wrap::security_camera;
    static int s_step = 0, s_adds = 0;
    void* cam = nullptr;
    std::wstring best;
    for (const wchar_t* cls : {L"prop_camera_bad_C", L"prop_camera_C", L"prop_camera_good_C", L"prop_camera_ultra_C"}) {
        static void* found[64];
        const int n = ue_wrap::world_instances::Find(cls, found, 64);
        for (int i = 0; i < n; ++i) {
            const std::wstring k = coop::interactable_sync::CameraKeyOf(found[i]);
            if (!k.empty() && (best.empty() || k < best)) {
                best = k;
                cam = found[i];
            }
        }
    }
    auto angle = [&](const wchar_t* fn, float x, float y, float z) {
        ue_wrap::ParamFrame f(cam ? R::FindDispatchFunctionCached(R::ClassOf(cam), fn) : nullptr);
        return f.valid() && f.Set<float>(L"rot_x", x) && f.Set<float>(L"rot_y", y) && f.Set<float>(L"zoom", z) &&
               ue_wrap::Call(cam, f);
    };
    auto field = [&](const wchar_t* name) {
        const int32_t off = cam ? R::FindPropertyOffset(R::ClassOf(cam), name) : -1;
        return off >= 0 ? *reinterpret_cast<const float*>(static_cast<const char*>(cam) + off) : -999.f;
    };
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    if (cam && slot1 && s_step == 0 && t >= 50000u) {
        s_step = 1;
        UE_LOGI("[CAMA] client: setAngle(30, -10, 60) on '%ls'=%d", best.c_str(), angle(L"setAngle", 30.f, -10.f, 60.f) ? 1 : 0);
    }
    if (cam && slot1 && s_step == 1 && t >= 60000u && s_adds < 10) {
        ++s_adds;
        const bool ok = angle(L"addAngle", 2.f, 0.f, 0.f);
        if (s_adds == 10) UE_LOGI("[CAMA] client: ten addAngle(2, 0, 0), the last=%d", ok ? 1 : 0);
    }
    if (cam && host && s_step == 0 && t >= 75000u) {
        s_step = 1;
        UE_LOGI("[CAMA] host: setAngle(-20, 5, 80) on '%ls'=%d", best.c_str(), angle(L"setAngle", -20.f, 5.f, 80.f) ? 1 : 0);
    }
    // Both at once: slot 1 from 100 s turns the camera by -1 a tick for sixty ticks; the host, from 100 s, takes the
    // camera's rot_x and starts turning it by +1 a tick for sixty ticks the moment slot 1's turn arrives (rot_x below
    // what it took), so the two turns overlap. 8 s after each starts it says where the camera points (`final`), and
    // slot 2 at 140 s: the three must agree.
    static int s_both = 0, s_bothTicks = 0;
    static uint64_t s_bothAt = 0;
    static float s_base = 0.f;
    if (cam && (host || slot1) && t >= 100000u) {
        if (s_both == 0 && host && s_base == 0.f) s_base = field(L"rot_x") + 1000.f;   // +1000: taken
        const bool go = slot1 ? true : (s_base != 0.f && field(L"rot_x") < s_base - 1000.f - 0.5f);
        if (s_both == 0 && go) {
            s_both = 1;
            s_bothAt = t;
            UE_LOGI("[CAMA] %s: turning at once from rot_x=%.1f", host ? "host" : "client", field(L"rot_x"));
        }
        if (s_both == 1 && s_bothTicks < 60) {
            ++s_bothTicks;
            angle(L"addAngle", host ? 1.f : -1.f, 0.f, 0.f);
        }
        if (s_both == 1 && t >= s_bothAt + 8000u) {
            s_both = 2;
            UE_LOGI("[CAMA] %s final: camera '%ls' rot_x=%.1f rot_y=%.1f zoom=%.1f", host ? "host" : "client",
                    best.c_str(), field(L"rot_x"), field(L"rot_y"), field(L"zoom"));
        }
        if (host && s_both == 2 && t >= s_bothAt + 60000u) {
            s_both = 3;
            UE_LOGI("[CAMA] host final again: rot_x=%.1f", field(L"rot_x"));
            UE_LOGI("[ENTITY] done");
        }
    }
    if (cam && !host && !slot1 && t >= 100000u) {
        static bool s_said = false;
        static uint64_t s_at = 0;
        if (!s_at) s_at = t + 20000u;
        if (!s_said && t >= s_at) {
            s_said = true;
            UE_LOGI("[CAMA] client2 final: camera '%ls' rot_x=%.1f rot_y=%.1f zoom=%.1f", best.c_str(), field(L"rot_x"),
                    field(L"rot_y"), field(L"zoom"));
        }
    }
    static uint64_t s_next = 0;
    if (t < 45000u || t > 100000u || t < s_next) return;
    s_next = t + 5000u;
    UE_LOGI("[CAMA] %s t=%llu: camera '%ls' rot_x=%.1f rot_y=%.1f zoom=%.1f", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), best.c_str(), field(L"rot_x"), field(L"rot_y"), field(L"zoom"));
}

// VOTVCOOP_ENTITY_PROBE=uidump: HOST 40 s: every loaded widget or Blueprint class whose name holds one of
// VOTVCOOP_UIDUMP_MATCH's comma-separated words, its functions as text, one file per class into VOTVCOOP_UIDUMP_DIR
// (`[UID]`). Widgets are WidgetBlueprintGeneratedClass, which the class dump's every-class walk does not list.
bool UiDumpMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "uidump";
    return v;
}

void UiDumpStep(bool host, uint64_t t) {
    static bool s_done = false;
    if (!host || s_done || t < 40000u) return;
    s_done = true;
    const std::string dir = coop::config::ReadEnv("VOTVCOOP_UIDUMP_DIR");
    std::vector<std::wstring> words;
    {
        std::stringstream ss(coop::config::ReadEnv("VOTVCOOP_UIDUMP_MATCH"));
        std::string w;
        while (std::getline(ss, w, ',')) words.emplace_back(w.begin(), w.end());
    }
    size_t n = 0;
    for (const wchar_t* kind : {L"WidgetBlueprintGeneratedClass", L"BlueprintGeneratedClass"})
        for (void* cls : R::FindObjectsByClass(kind)) {
            const std::wstring name = R::ToString(R::NameOf(cls));
            std::wstring low = name;
            for (wchar_t& ch : low) ch = static_cast<wchar_t>(towlower(ch));
            bool hit = false;
            for (const std::wstring& w : words) hit = hit || (!w.empty() && low.find(w) != std::wstring::npos);
            if (!hit || dir.empty()) continue;
            std::ofstream out(dir + "/" + std::string(name.begin(), name.end()) + ".txt", std::ios::binary | std::ios::trunc);
            for (const R::ObjectRef& o : R::ChildObjectsOf(cls)) {
                if (o.className != L"Function") continue;
                const ue_wrap::script_fingerprint::Result fr = ue_wrap::script_fingerprint::Of(o.object);
                out << "=== " << std::string(o.name.begin(), o.name.end()) << '\n' << fr.text << '\n';
            }
            ++n;
            UE_LOGI("[UID] %ls %ls", kind, ue_wrap::object_path::Of(cls).c_str());
        }
    UE_LOGI("[UID] %zu class(es) written", n);
    UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=bagpile: a chip pile the host bags is gone on every peer. HOST 60 s: the three chip piles
// nearest its player and the three farthest are destroyed as a garbage bag's use destroys the pile it hit
// (K2_DestroyActor), their places logged (`[BAGP] host bagged`). Every peer, each 15 s from 40 s: every chip pile by
// place (`[BAGP]`), so a bagged place still listed on a peer is a pile left there.
bool BagPileMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "bagpile";
    return v;
}

void BagPileStep(bool host, uint64_t t) {
    static int s_step = 0;
    auto piles = [] {
        std::vector<void*> out;
        for (void* o : R::FindObjectsByClass(L"actorChipPile_C"))
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) out.push_back(o);
        return out;
    };
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        void* const me = coop::players::Registry::Get().Local();
        ue_wrap::FVector mine{};
        if (!me || !ue_wrap::engine::TryGetActorLocation(me, mine)) return;
        std::vector<std::pair<float, void*>> byDist;
        for (void* pile : piles()) {
            ue_wrap::FVector at{};
            if (!ue_wrap::engine::TryGetActorLocation(pile, at)) continue;
            const float d = std::sqrt((at.X - mine.X) * (at.X - mine.X) + (at.Y - mine.Y) * (at.Y - mine.Y));
            byDist.emplace_back(d, pile);
        }
        std::sort(byDist.begin(), byDist.end());
        std::vector<void*> pick;
        for (size_t i = 0; i < byDist.size() && i < 3; ++i) pick.push_back(byDist[i].second);
        for (size_t i = byDist.size(); i > 3 && i > byDist.size() - 3; --i) pick.push_back(byDist[i - 1].second);
        UE_LOGI("[BAGP] host: %zu chip piles, %zu picked", byDist.size(), pick.size());
        for (void* pile : pick) {
            ue_wrap::FVector at{};
            ue_wrap::engine::TryGetActorLocation(pile, at);
            ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(pile), L"K2_DestroyActor"));
            const bool ok = f.valid() && ue_wrap::Call(pile, f);
            UE_LOGI("[BAGP] host bagged (%.0f,%.0f,%.0f) ok=%d", at.X, at.Y, at.Z, ok ? 1 : 0);
        }
    }
    static uint64_t s_next = 0;
    if (t < 40000u || t < s_next) return;
    s_next = t + 15000u;
    size_t n = 0;
    std::string where;
    for (void* pile : piles()) {
        ue_wrap::FVector at{};
        if (!ue_wrap::engine::TryGetActorLocation(pile, at)) continue;
        char buf[48];
        std::snprintf(buf, sizeof(buf), " (%.0f,%.0f,%.0f)", at.X, at.Y, at.Z);
        where += buf;
        ++n;
    }
    UE_LOGI("[BAGP] %s t=%llu: %zu chip piles:%s", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), n,
            where.substr(0, 3000).c_str());
    if (host && t >= 150000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=disclist: every peer, each 10 s from 40 s to 240 s: every floppy disc (prop_floppyDisc_C and
// its children) by name, place, whether it simulates and what it is attached to (`[DISC]`). For the Omega's get_reports
// with a client's disc (Ghezra/Multivoid issue 53), beside the serve drill's leg D.
bool DiscListMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "disclist";
    return v;
}

void DiscListStep(bool host, uint64_t t) {
    static uint64_t s_next = 0;
    if (t < 40000u || t > 600000u || t < s_next) return;
    s_next = t + 10000u;
    size_t n = 0;
    for (const wchar_t* cls : {L"prop_floppyDisc_C", L"prop_floppyDisc_B_C", L"prop_floppyDisc_Bl_C", L"prop_floppyDisc_G_C",
                               L"prop_floppyDisc_O_C", L"prop_floppyDisc_R_C", L"prop_floppyDisc_Wh_C", L"prop_floppyDisc_Y_C"})
        for (void* o : R::FindObjectsByClass(cls)) {
            if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__")) continue;
            ue_wrap::FVector at{};
            ue_wrap::engine::TryGetActorLocation(o, at);
            void* const root = ue_wrap::engine::RootComponentOf(o);
            void* owner = nullptr;
            ue_wrap::engine::GetAttachParentActor(o, owner);
            UE_LOGI("[DISC] %s t=%llu %ls '%ls' at (%.0f,%.0f,%.0f) sim=%d attached=%ls", host ? "host" : "client",
                    static_cast<unsigned long long>(t / 1000u), cls, R::ToString(R::NameOf(o)).c_str(), at.X, at.Y,
                    at.Z, root && ue_wrap::engine::IsComponentSimulatingPhysics(root) ? 1 : 0,
                    owner ? R::ToString(R::NameOf(owner)).c_str() : L"-");
            ++n;
        }
    UE_LOGI("[DISC] %s t=%llu: %zu disc(s)", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), n);
}

// VOTVCOOP_ENTITY_PROBE=camscreen: a camera renamed and a TV set to it by a client show on every peer. The camera is the
// one of smallest key. CLIENT slot 1: 50 s a camera slot of its laptop (uicomp_camSlot_C) given that camera, its name
// box committed with "ENTRANCE-CAM" through the slot's own commit event; 60 s the first TV (prop_tv2_C or a child)
// bound to the camera by that name and set as a security screen, as the TV's search box does. HOST: 40 s a prop_tv2_C
// spawned beside its player; 75 s the first TV set back from security. Every peer, each 5 s
// from 45 s to 100 s (`[CAMS]`): the camera's name, and each TV's isSecurity and bound camera.
bool CamScreenMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "camscreen";
    return v;
}

void CamScreenStep(bool host, uint64_t t) {
    static int s_step = 0;
    void* cam = nullptr;
    std::wstring best;
    for (const wchar_t* cls : {L"prop_camera_bad_C", L"prop_camera_C", L"prop_camera_good_C", L"prop_camera_ultra_C"}) {
        static void* found[64];
        const int n = ue_wrap::world_instances::Find(cls, found, 64);
        for (int i = 0; i < n; ++i) {
            const std::wstring k = coop::interactable_sync::CameraKeyOf(found[i]);
            if (!k.empty() && (best.empty() || k < best)) {
                best = k;
                cam = found[i];
            }
        }
    }
    auto nameOf = [](void* c) {
        const int32_t off = c ? R::FindPropertyOffset(R::ClassOf(c), L"cameraName") : -1;
        return off >= 0 ? ue_wrap::field_io::ReadFStringAt(c, off) : std::wstring(L"?");
    };
    std::vector<void*> tvs;
    for (const wchar_t* cls : {L"prop_tv2_C", L"prop_tv2_floor_C", L"prop_tv2_floor1_C", L"prop_tv_plasma_C", L"prop_minitv_C",
                               L"prop_tv2_kerfur_C", L"prop_tv2_erie_C"})
        for (void* o : R::FindObjectsByClass(cls))
            if (o && R::IsLive(o) && !R::NameStartsWith(R::NameOf(o), L"Default__")) tvs.push_back(o);
    static int s_hostStep = 0;
    if (host && s_hostStep == 0 && t >= 40000u) {
        s_hostStep = 1;
        void* const me = coop::players::Registry::Get().Local();
        ue_wrap::FVector at{};
        void* const cls = CR::ResolveClass(L"prop_tv2_C", CR::AnyFamily(), CR::Load::Immediate).cls;
        void* tv = nullptr;
        if (me && cls && ue_wrap::engine::TryGetActorLocation(me, at)) tv = ue_wrap::engine::SpawnActor(cls, {at.X + 150.f, at.Y, at.Z});
        UE_LOGI("[CAMS] host: a TV spawned beside its player %p", tv);
    }
    if (host && s_hostStep == 1 && t >= 75000u && !tvs.empty()) {
        s_hostStep = 2;
        ue_wrap::ParamFrame g(R::FindDispatchFunctionCached(R::ClassOf(tvs[0]), L"setAsSecurity"));
        UE_LOGI("[CAMS] host: the first TV set back from security=%d",
                g.valid() && g.Set<bool>(L"isSecurity", false) && ue_wrap::Call(tvs[0], g) ? 1 : 0);
    }
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    // The laptop opened on its cameras panel first, so its camera slots are built.
    static bool s_opened = false;
    if (cam && slot1 && !s_opened && t >= 46000u) {
        s_opened = true;
        void* const w = ue_wrap::security_camera::LaptopWidget();
        auto fieldOf = [](void* o, const wchar_t* name) -> void* {
            const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), name) : -1;
            return off >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(o) + off) : nullptr;
        };
        ue_wrap::ParamFrame add(w ? R::FindDispatchFunctionCached(R::ClassOf(w), L"AddToViewport") : nullptr);
        const bool added = add.valid() && ue_wrap::Call(w, add);
        void* const sw = fieldOf(w, L"switcher");
        ue_wrap::ParamFrame f(sw ? R::FindDispatchFunctionCached(R::ClassOf(sw), L"SetActiveWidget") : nullptr);
        const bool shown = f.valid() && f.Set<void*>(L"Widget", fieldOf(w, L"canvas_cams")) && ue_wrap::Call(sw, f);
        ue_wrap::ParamFrame gen(w ? R::FindDispatchFunctionCached(R::ClassOf(w), L"genCams") : nullptr);
        const bool built = gen.valid() && ue_wrap::Call(w, gen);
        UE_LOGI("[CAMS] client: laptop open=%d, cameras panel=%d, genCams=%d", added ? 1 : 0, shown ? 1 : 0, built ? 1 : 0);
    }
    if (cam && slot1 && s_step == 0 && t >= 50000u) {
        s_step = 1;
        void* slot = nullptr;
        size_t slots = 0;
        for (void* o : R::FindObjectsByClass(L"uicomp_camSlot_C")) {
            if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__")) continue;
            ++slots;
            const int32_t co = R::FindPropertyOffset(R::ClassOf(o), L"cam");
            void* const c = co >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(o) + co) : nullptr;
            if (!slot || c == cam) slot = o;
        }
        UE_LOGI("[CAMS] client: %zu camera slot(s) built", slots);
        bool ok = false;
        if (slot) {
            const int32_t off = R::FindPropertyOffset(R::ClassOf(slot), L"cam");
            if (off >= 0) *reinterpret_cast<void**>(static_cast<char*>(slot) + off) = cam;
            ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(slot),
                L"BndEvt__umg_camSlot_EditableTextBox_342_K2Node_ComponentBoundEvent_2_OnEditableTextBoxCommittedEvent__DelegateSignature"));
            uint8_t text[ue_wrap::ftext_utils::kFTextSize] = {};
            // The commit reads the box's own text, as a player's typing leaves it: typed in first.
            const int32_t boxOff = R::FindPropertyOffset(R::ClassOf(slot), L"EditableTextBox_342");
            void* const box = boxOff >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(slot) + boxOff) : nullptr;
            ue_wrap::ParamFrame set(box ? R::FindDispatchFunctionCached(R::ClassOf(box), L"SetText") : nullptr);
            const bool typed = set.valid() && ue_wrap::ftext_utils::MintFText(L"ENTRANCE-CAM", text) &&
                               set.SetRaw(L"InText", text, sizeof(text)) && ue_wrap::Call(box, set);
            UE_LOGI("[CAMS] client: typed into the name box=%d", typed ? 1 : 0);
            ok = off >= 0 && f.valid() && ue_wrap::ftext_utils::MintFText(L"ENTRANCE-CAM", text) &&
                 f.SetRaw(L"Text", text, sizeof(text)) && f.Set<uint8_t>(L"CommitMethod", 1) && ue_wrap::Call(slot, f);
        }
        UE_LOGI("[CAMS] client: camera slot %p, '%ls' renamed by its commit=%d", slot, best.c_str(), ok ? 1 : 0);
    }
    if (cam && slot1 && s_step == 1 && t >= 60000u) {
        s_step = 2;
        bool valid = false, set = false;
        if (!tvs.empty()) {
            ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(tvs[0]), L"bindCamera"));
            const R::FName fname = ue_wrap::fname_utils::StringToFName(nameOf(cam));
            if (f.valid() && f.SetRaw(L"name", &fname, sizeof(fname)) && ue_wrap::Call(tvs[0], f)) valid = f.Get<bool>(L"validCamera");
            ue_wrap::ParamFrame g(R::FindDispatchFunctionCached(R::ClassOf(tvs[0]), L"setAsSecurity"));
            set = g.valid() && g.Set<bool>(L"isSecurity", valid) && ue_wrap::Call(tvs[0], g);
        }
        UE_LOGI("[CAMS] client: %zu TV(s); the first bound to '%ls' valid=%d set=%d", tvs.size(), nameOf(cam).c_str(),
                valid ? 1 : 0, set ? 1 : 0);
    }
    static uint64_t s_next = 0;
    if (t < 45000u || t > 100000u || t < s_next) return;
    s_next = t + 5000u;
    std::wstring tvLine;
    for (void* tv : tvs) {
        int32_t off = -1;
        uint8_t mask = 0;
        const bool sec = R::FindBoolProperty(R::ClassOf(tv), L"isSecurity", off, mask) && (static_cast<const uint8_t*>(tv)[off] & mask);
        const int32_t boff = R::FindPropertyOffset(R::ClassOf(tv), L"bindedCamera");
        void* const b = boff >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(tv) + boff) : nullptr;
        tvLine += L" [" + R::ToString(R::NameOf(tv)) + L" sec=" + (sec ? L"1" : L"0") + L" cam=" +
                  (b && R::IsLive(b) ? coop::interactable_sync::CameraKeyOf(b) : std::wstring(L"-")) + L"]";
    }
    UE_LOGI("[CAMS] %s t=%llu: camera '%ls' named '%ls'; TVs:%ls", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), best.c_str(), nameOf(cam).c_str(), tvLine.c_str());
    if (host && t >= 95000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=bagselect: how soon a client can look at and take a trash bag, against a resting floppy disc
// (Ghezra/Multivoid issue 45). HOST: 70 s a garbage bag spawned 1.5 m in front of its player (it falls and coasts);
// 90 s one dropped 60 cm above the surface of the largest open water within 300 m (the nearest lies under the base), and 8 s
// later slot 1 sent beside it where it floats (a client's own teleport does not move its puppet on the host). CLIENT slot 1,
// for each new bag and once for the floppy disc nearest it: stands 1.2 m from it (the dropped bag and the disc; the floating
// bag once the host's send lands it within 3 m), aims at it, and logs the milliseconds until its look-at names it and until a
// press of use (once the game shows it as looked at, at most 3 s) takes it into its hand, or that it never did within 8 s
// (`[BAGS]`).
bool BagSelectMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "bagselect";
    return v;
}

void BagSelectStep(coop::net::Session& session, bool host, uint64_t t) {
    namespace E = ue_wrap::engine;
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    ue_wrap::FVector mine{};
    E::TryGetActorLocation(me, mine);
    static int s_hostPhase = 0;
    if (host) {
        auto spawnBag = [&](const ue_wrap::FVector& at, const char* what) {
            void* const cls = CR::ResolveClass(L"prop_garbageBag_C", CR::AnyFamily(), CR::Load::Immediate).cls;
            void* const bag = cls ? E::SpawnActor(cls, at) : nullptr;
            UE_LOGI("[BAGS] host: a bag %s at (%.0f,%.0f,%.0f) %p", what, at.X, at.Y, at.Z, bag);
        };
        if (s_hostPhase == 0 && t >= 70000u) {
            s_hostPhase = 1;
            const ue_wrap::FRotator rot = E::GetCameraRotation();
            const float yaw = rot.Yaw * 3.14159265f / 180.f;
            spawnBag({mine.X + 150.f * std::cos(yaw), mine.Y + 150.f * std::sin(yaw), mine.Z + 40.f}, "dropped in front");
        }
        if (s_hostPhase == 1 && t >= 80000u) {
            s_hostPhase = 4;
            const ue_wrap::FRotator rot = E::GetCameraRotation();
            const float yaw = rot.Yaw * 3.14159265f / 180.f;
            void* const cls = CR::ResolveClass(L"prop_floppyDisc_R_C", CR::AnyFamily(), CR::Load::Immediate).cls;
            const ue_wrap::FVector at{mine.X + 150.f * std::cos(yaw), mine.Y + 150.f * std::sin(yaw), mine.Z + 80.f};
            void* const disc = cls ? E::SpawnActor(cls, at) : nullptr;
            UE_LOGI("[BAGS] host: a floppy disc dropped in front at (%.0f,%.0f,%.0f) %p", at.X, at.Y, at.Z, disc);
        }
        static void* s_floater = nullptr;
        if (s_hostPhase == 4 && t >= 90000u) {
            s_hostPhase = 5;
            static void* found[64];
            const int n = ue_wrap::world_instances::Find(L"waterVolume_C", found, 64);
            float bestArea = 0.f;
            ue_wrap::FVector bestAt{};
            for (int i = 0; i < n; ++i) {
                const int32_t bo = R::FindPropertyOffset(R::ClassOf(found[i]), L"Box");
                const int32_t dw = R::FindPropertyOffset(R::ClassOf(found[i]), L"depth_w");
                void* const box = bo >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(found[i]) + bo) : nullptr;
                const int32_t eo = box ? R::FindPropertyOffset(R::ClassOf(box), L"BoxExtent") : -1;
                ue_wrap::FVector c{}, ext{}, scale{};
                if (!box || dw < 0 || eo < 0 || !E::TryGetComponentLocation(box, c) || !E::TryGetComponentWorldScale(box, scale))
                    continue;
                float surface = 0.f;
                std::memcpy(&surface, static_cast<char*>(found[i]) + dw, sizeof(surface));
                std::memcpy(&ext, static_cast<char*>(box) + eo, sizeof(ext));
                const float area = std::fabs(ext.X * scale.X * ext.Y * scale.Y);
                const float d = (c.X - mine.X) * (c.X - mine.X) + (c.Y - mine.Y) * (c.Y - mine.Y);
                if (d < 30000.f * 30000.f && area > bestArea) {
                    bestArea = area;
                    bestAt = ue_wrap::FVector{c.X, c.Y, surface};
                }
            }
            UE_LOGI("[BAGS] host: %d water volume(s); the largest within 300 m has its surface at (%.0f,%.0f,%.0f)", n, bestAt.X,
                    bestAt.Y, bestAt.Z);
            if (bestArea > 0.f) {
                void* const cls = CR::ResolveClass(L"prop_garbageBag_C", CR::AnyFamily(), CR::Load::Immediate).cls;
                const ue_wrap::FVector at{bestAt.X, bestAt.Y, bestAt.Z + 60.f};
                s_floater = cls ? E::SpawnActor(cls, at) : nullptr;
                UE_LOGI("[BAGS] host: a bag dropped above the water at (%.0f,%.0f,%.0f) %p", at.X, at.Y, at.Z, s_floater);
            }
        }
        if (s_hostPhase == 5 && t >= 98000u) {
            s_hostPhase = 2;
            ue_wrap::FVector bag{};
            if (s_floater && R::IsLive(s_floater) && E::TryGetActorLocation(s_floater, bag))
                UE_LOGI("[BAGS] host: the bag floats at (%.0f,%.0f,%.0f); slot 1 sent beside it ok=%d", bag.X, bag.Y, bag.Z,
                        coop::teleport_client::OrderToPose(session, 1, {bag.X + 90.f, bag.Y, bag.Z + 40.f},
                                                           ue_wrap::FRotator{0.f, 180.f, 0.f}) ? 1 : 0);
        }
        if (t >= 150000u && s_hostPhase == 2) {
            s_hostPhase = 3;
            UE_LOGI("[ENTITY] done");
        }
        return;
    }
    if (coop::players::Registry::Get().LocalPeerId() != 1 || t < 50000u) return;
    // The target being measured, and when it was first aimed at.
    static void* s_target = nullptr;
    static const char* s_what = "";
    static uint64_t s_aimAt = 0, s_lookMs = 0;
    static std::set<void*> s_seen;
    static void* s_retry = nullptr;
    static uint64_t s_retryAt = 0;
    static bool s_discDone = false;
    static bool s_waitReach = false;
    auto standBy = [&](void* target) {
        ue_wrap::FVector at{};
        if (!E::TryGetActorLocation(target, at)) return;
        const float dx = mine.X - at.X, dy = mine.Y - at.Y, d = std::sqrt(dx * dx + dy * dy);
        const ue_wrap::FVector to{at.X + (d > 1.f ? dx / d : 1.f) * 120.f, at.Y + (d > 1.f ? dy / d : 0.f) * 120.f, at.Z + 60.f};
        E::TeleportTo(me, to, {0.f, 0.f, 0.f});
    };
    // The save's own bags, as the drill first finds them, are not the drill's.
    static bool s_baseline = false;
    if (!s_baseline) {
        s_baseline = true;
        for (void* o : R::FindObjectsByClass(L"prop_garbageBag_C")) s_seen.insert(o);
        for (void* o : R::FindObjectsByClass(L"prop_floppyDisc_R_C")) s_seen.insert(o);
    }
    if (!s_target) {
        // A new bag the host spawned, else (once) the nearest floppy disc.
        for (void* o : R::FindObjectsByClass(L"prop_garbageBag_C")) {
            if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || s_seen.count(o)) continue;
            s_seen.insert(o);
            ue_wrap::FVector at{};
            E::TryGetActorLocation(o, at);
            const float d = std::sqrt((at.X - mine.X) * (at.X - mine.X) + (at.Y - mine.Y) * (at.Y - mine.Y));
            s_target = o;
            s_what = d > 600.f ? "the bag in the water" : "the dropped bag";
            if (d <= 600.f) standBy(o);   // the floating bag is reached by the host's send
            break;
        }
        // The rested retry of the dropped disc.
        if (!s_target && s_retry && ::GetTickCount64() >= s_retryAt) {
            if (R::IsLive(s_retry)) {
                s_target = s_retry;
                s_what = "the dropped floppy disc, rested";
                standBy(s_retry);
            }
            s_retry = nullptr;
        }
        // A floppy disc the host just dropped, coasting.
        if (!s_target)
            for (void* o : R::FindObjectsByClass(L"prop_floppyDisc_R_C")) {
                if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || s_seen.count(o)) continue;
                s_seen.insert(o);
                s_target = o;
                s_what = "the dropped floppy disc";
                standBy(o);
                break;
            }
        // The control: a bag of the save's own, at rest, which no coast parks.
        static bool s_restDone = false;
        if (!s_target && s_discDone && !s_restDone) {
            s_restDone = true;
            void* best = nullptr;
            float bestD = 1e30f;
            for (void* o : R::FindObjectsByClass(L"prop_garbageBag_C")) {
                ue_wrap::FVector at{};
                if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, at)) continue;
                const float d = (at.X - mine.X) * (at.X - mine.X) + (at.Y - mine.Y) * (at.Y - mine.Y);
                if (d < bestD && d > 1.f) { bestD = d; best = o; }
            }
            if (best) {
                s_target = best;
                s_what = "a resting bag of the save's";
                standBy(best);
            }
        }
        if (!s_target && !s_discDone && t >= 60000u) {
            s_discDone = true;
            void* best = nullptr;
            float bestD = 1e30f;
            for (const wchar_t* cls : {L"prop_floppyDisc_R_C", L"prop_floppyDisc_G_C", L"prop_floppyDisc_Y_C"})
                for (void* o : R::FindObjectsByClass(cls)) {
                    ue_wrap::FVector at{};
                    if (!o || !R::IsLive(o) || R::NameStartsWith(R::NameOf(o), L"Default__") || !E::TryGetActorLocation(o, at)) continue;
                    const float d = (at.X - mine.X) * (at.X - mine.X) + (at.Y - mine.Y) * (at.Y - mine.Y);
                    if (d < bestD) { bestD = d; best = o; }
                }
            if (best) {
                s_target = best;
                s_what = "the floppy disc";
                standBy(best);
            }
        }
        if (!s_target) return;
        s_aimAt = ::GetTickCount64();
        s_waitReach = true;
        s_lookMs = 0;
        ue_wrap::FVector at{}, now{};
        E::TryGetActorLocation(s_target, at);
        E::TryGetActorLocation(me, now);
        UE_LOGI("[BAGS] client: aiming at %s at (%.0f,%.0f,%.0f) from (%.0f,%.0f,%.0f), parked by the coast=%d", s_what, at.X,
                at.Y, at.Z, now.X, now.Y, now.Z, coop::prop_drive_stream::IsParked(s_target) ? 1 : 0);
    }
    const uint64_t now = ::GetTickCount64();
    // The floating bag: no aim until the host's send has put this player within 3 m of it; the clock starts there.
    if (s_waitReach) {
        ue_wrap::FVector at{};
        if (!R::IsLive(s_target) || !E::TryGetActorLocation(s_target, at)) return;
        const float dx = mine.X - at.X, dy = mine.Y - at.Y;
        if (dx * dx + dy * dy > 300.f * 300.f) return;
        s_waitReach = false;
        s_aimAt = now;
        UE_LOGI("[BAGS] client: within reach of %s at (%.0f,%.0f,%.0f), parked by the coast=%d", s_what, at.X, at.Y, at.Z,
                coop::prop_drive_stream::IsParked(s_target) ? 1 : 0);
    }
    static std::unique_ptr<coop::director::AimedGrab> s_grab;
    static void* s_grabFor = nullptr;
    // A player looks before pressing: the aim is held ten ticks, so the game's own look-at has run on it.
    static int s_aimedTicks = 0;
    if (s_grabFor != s_target) {
        s_grab = std::make_unique<coop::director::AimedGrab>(me, s_target);
        s_grab->HoldAtAim();
        s_grabFor = s_target;
        s_aimedTicks = 0;
    }
    const coop::director::GrabState gstate = s_grab->Tick();
    if (!s_lookMs && s_grab->Aimed()) {
        s_lookMs = now - s_aimAt + 1;
        UE_LOGI("[BAGS] client: the trace took %s after %llu ms", s_what, static_cast<unsigned long long>(s_lookMs - 1));
    }
    // A player presses once the game shows the prop as looked at (its look flag, on this prop): the press waits for it, at
    // least 10 ticks of aim and at most 3 s.
    int32_t lo = -1;
    uint8_t lm = 0;
    const bool looking = R::FindBoolProperty(R::ClassOf(me), L"isLookingAt", lo, lm) && (static_cast<const uint8_t*>(me)[lo] & lm);
    const bool shown = looking && E::ReadMainPlayerLookAtActor(me) == s_target;
    // A floating bag bobs and drifts: until the game shows it, the aim follows its bounds centre, as a player's eye does.
    if (s_grab->Aimed() && s_aimedTicks >= 0 && !shown) {
        ue_wrap::FVector c{}, ext{};
        if (E::GetActorBounds(s_target, /*onlyColliding=*/true, c, ext)) {
            const ue_wrap::FVector cam = E::GetCameraLocation();
            const float dx = c.X - cam.X, dy = c.Y - cam.Y, dz = c.Z - cam.Z;
            const ue_wrap::FRotator r{std::atan2(dz, std::sqrt(dx * dx + dy * dy)) * 57.29578f, std::atan2(dy, dx) * 57.29578f, 0.f};
            E::SetControlRotation(E::GetController(me), r);
        }
    }
    if (s_grab->Aimed() && s_aimedTicks >= 0 && ++s_aimedTicks >= 10 && (shown || now - s_aimAt > 3000u)) {
        s_aimedTicks = -1;   // pressed
        // What the game's use reads at the press: the player's look flag, and the body it looks at.
        void* const root = E::RootComponentOf(s_target);
        const int32_t smo = R::FindPropertyOffset(R::ClassOf(s_target), L"StaticMesh");
        void* const sm = smo >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(s_target) + smo) : nullptr;
        void* const la = E::ReadMainPlayerLookAtActor(me);
        if (std::strcmp(s_what, "the bag in the water") == 0) {
            const ue_wrap::FVector cam = E::GetCameraLocation();
            ue_wrap::FVector bag{};
            E::TryGetActorLocation(s_target, bag);
            UE_LOGI("[BAGS] client: at the water press -- camera (%.0f,%.0f,%.0f), the bag (%.0f,%.0f,%.0f), %.0f cm apart; "
                    "screenshot=%d", cam.X, cam.Y, cam.Z, bag.X, bag.Y, bag.Z,
                    std::sqrt((cam.X - bag.X) * (cam.X - bag.X) + (cam.Y - bag.Y) * (cam.Y - bag.Y) + (cam.Z - bag.Z) * (cam.Z - bag.Z)),
                    harness::screenshot::Capture(L"bag-water-press") ? 1 : 0);
        }
        void* const hc = E::ReadMainPlayerHitComponent(me);
        UE_LOGI("[BAGS] client: at the press -- lookAtActor %ls, hit component %ls of %ls", la ? R::ClassNameOf(la).c_str() : L"none",
                hc ? R::ClassNameOf(hc).c_str() : L"none", E::ReadMainPlayerHitActor(me) ? R::ClassNameOf(E::ReadMainPlayerHitActor(me)).c_str() : L"none");
        UE_LOGI("[BAGS] client: at the press -- isLookingAt=%d lookAtActor is it=%d root simulates=%d StaticMesh simulates=%d "
                "parked=%d", looking ? 1 : 0, la == s_target ? 1 : 0,
                root && E::IsComponentSimulatingPhysics(root) ? 1 : 0, sm && E::IsComponentSimulatingPhysics(sm) ? 1 : 0,
                coop::prop_drive_stream::IsParked(s_target) ? 1 : 0);
        s_grab->Fire();
    }
    if (gstate != coop::director::GrabState::Working || now - s_aimAt > 8000u) {
        const bool held = gstate == coop::director::GrabState::Grabbed;
        UE_LOGI("[BAGS] client: %s %s after %llu ms (trace took it: %s%s%s)", s_what, held ? "taken into the hand" : "NOT taken",
                static_cast<unsigned long long>(now - s_aimAt), s_lookMs ? "yes" : "NO", held ? "" : "; ",
                held ? "" : (s_grab->Why() ? s_grab->Why() : "timed out"));
        if (held) ue_wrap::engine::ReleaseMainPlayerGrabIfHolding(me, s_target);
        // A dropped disc that was not taken is tried once more once it has rested, which tells a coast's park from
        // anything else about the copy.
        if (!held && std::strcmp(s_what, "the dropped floppy disc") == 0) {
            s_retry = s_target;
            s_retryAt = now + 6000u;
        }
        s_target = nullptr;
        s_grabFor = nullptr;
        s_grab.reset();
    }
}

// VOTVCOOP_ENTITY_PROBE=quitgame: HOST 150 s (after both clients have joined): KismetSystemLibrary::QuitGame, as the
// game's ending does last (lib_C::End, Ghezra/Multivoid issue 10), logged before and after (`[QUIT]`). The runner
// says whether the host's process went away.
bool QuitGameMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "quitgame";
    return v;
}

void QuitGameStep(bool host, uint64_t t) {
    static bool s_done = false;
    if (!host || s_done || t < 150000u) return;
    s_done = true;
    void* const lib = R::FindClass(L"KismetSystemLibrary");
    void* const fn = lib ? R::FindFunction(lib, L"QuitGame") : nullptr;
    void* const cdo = R::FindClassDefaultObject(L"KismetSystemLibrary");
    void* const me = coop::players::Registry::Get().Local();
    UE_LOGI("[QUIT] host: QuitGame as the ending does (fn=%p)", fn);
    ue_wrap::ParamFrame f(fn);
    const bool ok = f.valid() && f.Set<void*>(L"WorldContextObject", me) && f.Set<uint8_t>(L"QuitPreference", 0) &&
                    f.Set<bool>(L"bIgnorePlatformRestrictions", true) && cdo && ue_wrap::Call(cdo, f);
    UE_LOGI("[QUIT] host: QuitGame returned (ok=%d)", ok ? 1 : 0);
}

}  // namespace coop::dev::entity_probe::detail
