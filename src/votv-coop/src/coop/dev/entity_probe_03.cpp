// src/coop/dev/entity_probe_03.cpp -- part 3 of 19 of entity_probe (see coop/dev/entity_probe.h); its arms are told where
// each is defined. TEST-ONLY.

#include "entity_probe_detail.h"   // co-located private header
#include "coop/interactables/device_occupancy.h"
#include "ue_wrap/desk/device_screen.h"

namespace coop::dev::entity_probe::detail {

void RugStep(bool host, uint64_t t) {
    static int s_step = 0;
    void* const me = coop::players::Registry::Get().Local();
    coop::RemotePlayer* const hp = host ? nullptr : coop::players::Registry::Get().Puppet(0);
    void* const ref = host ? me : (hp ? hp->actor() : nullptr);
    void* const held = PicNearest(L"prop_rug_c_C", ref);
    void* const laid = PicNearest(L"rug_c_C", ref);
    const uint8_t slot = host ? 0 : static_cast<uint8_t>(coop::players::Registry::Get().LocalPeerId());
    auto before = [&](float fwd, float side) {
        ue_wrap::FVector at{};
        ue_wrap::FRotator rot{};
        E::TryGetActorLocation(me, at);
        E::TryGetActorRotation(me, rot);
        const float yaw = rot.Yaw * 0.0174532925f;
        return ue_wrap::FVector{at.X + fwd * std::cos(yaw) - side * std::sin(yaw),
                                at.Y + fwd * std::sin(yaw) + side * std::cos(yaw), at.Z - 80.f};
    };
    if (host && s_step == 0 && t >= 40000u && me) {
        s_step = 1;
        void* const a = RugSpawn(L"prop_rug_c_C", before(200.f, -150.f), L"");
        void* const b = RugSpawn(L"rug_c_C", before(250.f, 0.f), L"");
        const std::wstring stk = GmName(b, L"filenames_stickers", 0);
        void* const c = RugSpawn(L"sticker_C", before(200.f, 150.f), stk);
        UE_LOGI("[RUG] host: held rug %d, laid rug %d, sticker '%ls' %d", a ? 1 : 0, b ? 1 : 0, stk.c_str(), c ? 1 : 0);
    }
    if (slot == 1 && s_step == 0 && t >= 50000u && me && laid) {
        s_step = 1;
        void* const b = RugSpawn(L"rug_c_C", before(150.f, -100.f), L"");
        const std::wstring stk = GmName(laid, L"filenames_stickers", 1);
        void* const c = RugSpawn(L"sticker_C", before(150.f, 100.f), stk);
        UE_LOGI("[RUG] client: its own laid rug %d, sticker '%ls' %d", b ? 1 : 0, stk.c_str(), c ? 1 : 0);
    }
    std::wstring picked;
    if (slot == 1 && s_step == 1 && t >= 60000u && held) {
        s_step = 2;
        const bool ran = PicPick(held, L"filenames_rugs", L"rugs", 0, picked);
        UE_LOGI("[RUG] client: picked '%ls' for the held rug (ran=%d)", picked.c_str(), ran ? 1 : 0);
    }
    if (slot == 1 && s_step == 2 && t >= 65000u && laid) {
        s_step = 3;
        const bool ran = PicPick(laid, L"filenames_rugs", L"rugs", 1, picked);
        UE_LOGI("[RUG] client: picked '%ls' for the laid rug (ran=%d)", picked.c_str(), ran ? 1 : 0);
    }
    if (host && s_step == 1 && t >= 80000u && laid) {
        s_step = 2;
        const bool ran = PicPick(laid, L"filenames_rugs", L"rugs", 0, picked);
        UE_LOGI("[RUG] host: picked '%ls' for the laid rug (ran=%d)", picked.c_str(), ran ? 1 : 0);
    }
    static uint64_t s_next = 0;
    if (t < 35000u || t > 150000u || t < s_next) return;
    s_next = t + 5000u;
    UE_LOGI("[RUG] %s t=%llu: laid rugs %ls; stickers %ls; held rug '%ls'", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), RugList(L"rug_c_C", L"filename", false).c_str(),
            RugList(L"sticker_C", L"name", true).c_str(), PicName(held).c_str());
    if (host && t >= 140000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=atvsound: HOST 40 s: an ATV spawned; each of its engine audio components' spatialization and
// attenuation (its own override, its attenuation asset, or its sound's), logged (`[ATVSND]`).
bool AtvSoundMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "atvsound";
    return v;
}

int SndFlag(void* obj, const wchar_t* name) {
    int32_t off = -1;
    uint8_t mask = 0;
    if (!obj || !R::FindBoolProperty(R::ClassOf(obj), name, off, mask) || off < 0) return -1;
    return (static_cast<uint8_t*>(obj)[off] & mask) ? 1 : 0;
}

void* SndObj(void* obj, const wchar_t* name) {
    const int32_t off = obj ? R::FindPropertyOffset(R::ClassOf(obj), name) : -1;
    void* v = off >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(obj) + off) : nullptr;
    return v && R::IsLive(v) ? v : nullptr;
}

// An FSoundAttenuationSettings at `base`: whether it attenuates and spatializes, its falloff and its inner radius.
std::string SndSettings(void* st, const uint8_t* base) {
    if (!st || !base) return "-";
    auto boolAt = [&](const wchar_t* n) {
        int32_t off = -1;
        uint8_t mask = 0;
        return R::FindBoolProperty(st, n, off, mask) && off >= 0 ? ((base[off] & mask) ? 1 : 0) : -1;
    };
    auto floatAt = [&](const wchar_t* n) {
        const int32_t off = R::FindPropertyOffset(st, n);
        float v = -1.f;
        if (off >= 0) std::memcpy(&v, base + off, sizeof(v));
        return v;
    };
    const int32_t ext = R::FindPropertyOffset(st, L"AttenuationShapeExtents");
    float inner = -1.f;
    if (ext >= 0) std::memcpy(&inner, base + ext, sizeof(inner));
    char b[160];
    std::snprintf(b, sizeof(b), "attenuate=%d spatialize=%d falloff=%.0f cm inner=%.0f cm", boolAt(L"bAttenuate"),
                  boolAt(L"bSpatialize"), floatAt(L"FalloffDistance"), inner);
    return b;
}

void AtvSoundStep(bool host, uint64_t t) {
    static int s_step = 0;
    void* const me = coop::players::Registry::Get().Local();
    if (!host || !me) return;
    if (s_step == 0 && t >= 30000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(me, at);
        at.X += 400.f;
        const CR::Resolved rc = CR::ResolveClass(L"ATV_C", CR::AnyFamily(), CR::Load::Immediate);
        UE_LOGI("[ATVSND] an ATV spawned=%d", rc.cls && E::SpawnActor(rc.cls, at) ? 1 : 0);
    }
    void* const atv = First(L"ATV_C");
    if (s_step != 1 || t < 35000u || !atv) return;
    s_step = 2;
    for (const wchar_t* n : {L"audio_car_start_cue", L"audio_car_drive_loop", L"audio_car_drive_start",
                             L"audio_car_drive_brake", L"audio_car_turbo", L"audio_car_stop"}) {
        void* const comp = SndObj(atv, n);
        void* const sound = SndObj(comp, L"Sound");
        void* const asset = SndObj(comp, L"AttenuationSettings");
        void* const soundAsset = SndObj(sound, L"AttenuationSettings");
        const int32_t ovOff = comp ? R::FindPropertyOffset(R::ClassOf(comp), L"AttenuationOverrides") : -1;
        void* const st = comp ? R::PropertyInnerStruct(R::ClassOf(comp), L"AttenuationOverrides") : nullptr;
        const std::string ov = ovOff >= 0 ? SndSettings(st, static_cast<uint8_t*>(comp) + ovOff) : "-";
        void* const use = asset ? asset : soundAsset;
        const int32_t aOff = use ? R::FindPropertyOffset(R::ClassOf(use), L"Attenuation") : -1;
        void* const ast = use ? R::PropertyInnerStruct(R::ClassOf(use), L"Attenuation") : nullptr;
        const std::string as = aOff >= 0 ? SndSettings(ast, static_cast<uint8_t*>(use) + aOff) : "-";
        UE_LOGI("[ATVSND] %ls: comp=%d sound='%ls' spatialization=%d override=%d (override: %s); attenuation asset "
                "'%ls' from %s (%s)", n, comp ? 1 : 0, sound ? R::ToString(R::NameOf(sound)).c_str() : L"-",
                SndFlag(comp, L"bAllowSpatialization"), SndFlag(comp, L"bOverrideAttenuation"), ov.c_str(),
                use ? R::ToString(R::NameOf(use)).c_str() : L"-", asset ? "the component" : (soundAsset ? "the sound" : "none"),
                as.c_str());
    }
    UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=fill: a client's bucket fill judged by the host's water. HOST 40 s: an empty bucket upright in the
// water volume nearest the host (its bottom 15 cm under the surface, its own tick off, so only an ask fills it) and an empty
// one 3 m before the host on dry land. CLIENT slot 1, 45 s: beside the wet bucket; 55 s: its copy of it to 30 cm (the
// game's own fill as the client sees it); 65 s: back beside the dry bucket; 75 s: its copy of that to 25 cm. Every peer,
// each 5 s (`[FILL]`): both buckets' water.
bool FillMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "fill";
    return v;
}

void FillStep(coop::net::Session& session, bool host, uint64_t t) {
    static int s_step = 0;
    static ue_wrap::FVector s_wetAt{}, s_dryAt{};
    static bool s_placed = false;
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    auto nearestBucket = [&](const ue_wrap::FVector& at) -> void* {
        static void* found[64];
        const int n = ue_wrap::world_instances::Find(L"prop_bucket_C", found, 64);
        void* best = nullptr;
        float bestD = 1e18f;
        for (int i = 0; i < n; ++i) {
            ue_wrap::FVector b{};
            if (!R::IsLive(found[i]) || !E::TryGetActorLocation(found[i], b)) continue;
            const float d = (b.X - at.X) * (b.X - at.X) + (b.Y - at.Y) * (b.Y - at.Y) + (b.Z - at.Z) * (b.Z - at.Z);
            if (d < bestD) {
                bestD = d;
                best = found[i];
            }
        }
        return bestD < 300.f * 300.f ? best : nullptr;
    };
    auto height = [](void* b) {
        ue_wrap::bucket::Plain p;
        return b && ue_wrap::bucket::ReadPlain(b, p) ? p.height : -1.f;
    };
    // Where the host put them: the host logs them; a client finds the water volume and the host's start the same way.
    if (!s_placed && t >= 38000u) {
        ue_wrap::FVector at{};
        E::TryGetActorLocation(host ? me : (coop::players::Registry::Get().Puppet(0)
                                                ? coop::players::Registry::Get().Puppet(0)->actor() : nullptr), at);
        static void* vols[64];
        const int n = ue_wrap::world_instances::Find(L"waterVolume_C", vols, 64);
        float bestD = 1e18f;
        for (int i = 0; i < n; ++i) {
            const int32_t bo = R::FindPropertyOffset(R::ClassOf(vols[i]), L"Box");
            const int32_t dw = R::FindPropertyOffset(R::ClassOf(vols[i]), L"depth_w");
            void* const box = bo >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(vols[i]) + bo) : nullptr;
            ue_wrap::FVector c{};
            if (!box || dw < 0 || !E::TryGetComponentLocation(box, c)) continue;
            float surface = 0.f;
            std::memcpy(&surface, static_cast<char*>(vols[i]) + dw, sizeof(surface));
            // The largest open water within 300 m, not the nearest: the nearest in the rig save lies under the base, and a
            // player put there falls out of the world into the backrooms. bestD holds the negated area.
            const int32_t eo = R::FindPropertyOffset(R::ClassOf(box), L"BoxExtent");
            ue_wrap::FVector ext{}, scale{};
            if (eo < 0 || !E::TryGetComponentWorldScale(box, scale)) continue;
            std::memcpy(&ext, static_cast<char*>(box) + eo, sizeof(ext));
            const float area = std::fabs(ext.X * scale.X * ext.Y * scale.Y);
            const float d = (c.X - at.X) * (c.X - at.X) + (c.Y - at.Y) * (c.Y - at.Y);
            int32_t fo = -1;
            uint8_t fm = 0;
            const int frozen = R::FindBoolProperty(R::ClassOf(vols[i]), L"frozen", fo, fm)
                                   ? ((static_cast<const uint8_t*>(vols[i])[fo] & fm) ? 1 : 0) : -1;
            if (host || area > 1e7f)
                UE_LOGI("[FILL] %s: water volume %ls at (%.0f,%.0f,%.0f), surface %.0f, half extent %.0f x %.0f x %.0f, frozen %d, "
                        "%.0f m away", host ? "host" : "client", R::ClassNameOf(vols[i]).c_str(), c.X, c.Y, c.Z, surface, std::fabs(ext.X * scale.X),
                        std::fabs(ext.Y * scale.Y), std::fabs(ext.Z * scale.Z), frozen, std::sqrt(d) / 100.f);
            if (d < 30000.f * 30000.f && -area < bestD) {
                bestD = -area;
                s_wetAt = ue_wrap::FVector{c.X, c.Y, surface - 15.f};
            }
        }
        ue_wrap::FRotator rot{};
        E::TryGetActorRotation(host ? me : nullptr, rot);
        s_dryAt = ue_wrap::FVector{at.X + 300.f, at.Y, at.Z - 60.f};
        s_placed = n > 0;
        UE_LOGI("[FILL] %s: %d water volumes; the nearest's water at (%.0f,%.0f,%.0f); dry spot (%.0f,%.0f,%.0f)",
                host ? "host" : "client", n, s_wetAt.X, s_wetAt.Y, s_wetAt.Z, s_dryAt.X, s_dryAt.Y, s_dryAt.Z);
    }
    if (!s_placed) return;
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        const CR::Resolved rc = CR::ResolveClass(L"prop_bucket_C", CR::AnyFamily(), CR::Load::Immediate);
        for (int i = 0; i < 2; ++i) {
            void* const b = rc.cls ? E::SpawnActor(rc.cls, i == 0 ? s_wetAt : s_dryAt) : nullptr;
            if (!b) continue;
            E::SetActorTickEnabled(b, false);
            const int32_t mo = R::FindPropertyOffset(R::ClassOf(b), L"StaticMesh");
            void* const mesh = mo >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(b) + mo) : nullptr;
            if (mesh) E::SetComponentSimulatePhysics(mesh, false);
            ue_wrap::bucket::WritePlain(b, 0.f, 0, 0.f, false, false);
            coop::bucket_sync::MarkDirty(b);
        }
        UE_LOGI("[FILL] host: a wet and a dry bucket spawned, empty, their own ticks off");
    }
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    // The host sends slot 1 beside each bucket (a client's own teleport does not move its puppet on the host, whose body the
    // fill's reach is judged by): 44 s the wet one, 64 s the dry one.
    static int s_sent = 0;
    if (host && s_sent == 0 && t >= 44000u) {
        s_sent = 1;
        const ue_wrap::FVector to{s_wetAt.X + 150.f, s_wetAt.Y, s_wetAt.Z + 100.f};
        UE_LOGI("[FILL] host: slot 1 sent beside the wet bucket ok=%d",
                coop::teleport_client::OrderToPose(session, 1, to, ue_wrap::FRotator{}) ? 1 : 0);
    }
    if (host && s_sent == 1 && t >= 64000u) {
        s_sent = 2;
        const ue_wrap::FVector to{s_dryAt.X + 150.f, s_dryAt.Y, s_dryAt.Z + 100.f};
        UE_LOGI("[FILL] host: slot 1 sent beside the dry bucket ok=%d",
                coop::teleport_client::OrderToPose(session, 1, to, ue_wrap::FRotator{}) ? 1 : 0);
    }
    if (slot1 && s_step == 0 && t >= 45000u) s_step = 1;
    // Slot 1's dips wait for the host's send to land it beside each bucket (its clock lags the host's, so a dip by its clock
    // alone could come after the host had sent it on), then 2 s more.
    static uint64_t s_besideAt = 0;
    auto beside = [&](const ue_wrap::FVector& spot) {
        ue_wrap::FVector mine{};
        if (!E::TryGetActorLocation(me, mine)) return false;
        const float dx = mine.X - spot.X, dy = mine.Y - spot.Y;
        if (dx * dx + dy * dy > 250.f * 250.f) {
            s_besideAt = 0;
            return false;
        }
        if (!s_besideAt) s_besideAt = t;
        return t >= s_besideAt + 2000u;
    };
    if (slot1 && s_step == 1 && beside(s_wetAt)) {
        s_step = 3;
        s_besideAt = 0;
        void* const b = nearestBucket(s_wetAt);
        UE_LOGI("[FILL] client: beside the wet bucket, its copy to 30 (found=%d)",
                b && ue_wrap::bucket::WritePlain(b, 30.f, 0, 0.f, false, false) ? 1 : 0);
    }
    if (slot1 && s_step == 3 && beside(s_dryAt)) {
        s_step = 4;
        void* const b = nearestBucket(s_dryAt);
        UE_LOGI("[FILL] client: beside the dry bucket, its copy to 25 (found=%d)",
                b && ue_wrap::bucket::WritePlain(b, 25.f, 0, 0.f, false, false) ? 1 : 0);
    }
    // HOST: each frame, a drop of the wet bucket's water names what its Sphere overlaps (the game's splash takes 1-2 cm off
    // a bucket over 10 cm when anything enters the sphere).
    static float s_lastWet = -1.f;
    if (host && s_step >= 1) {
        void* const wet = nearestBucket(s_wetAt);
        const float h = height(wet);
        if (wet && s_lastWet >= 0.f && std::fabs(h - s_lastWet) > 0.01f) {
            const int32_t so = R::FindPropertyOffset(R::ClassOf(wet), L"Sphere");
            void* const sphere = so >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(wet) + so) : nullptr;
            std::wstring names;
            ue_wrap::ParamFrame f(sphere ? R::FindDispatchFunctionCached(R::ClassOf(sphere), L"GetOverlappingActors")
                                         : nullptr);
            if (f.valid() && ue_wrap::Call(sphere, f)) {
                struct Arr {
                    void** data;
                    int32_t num, max;
                };
                const Arr a = f.Get<Arr>(L"OverlappingActors");
                ue_wrap::FVector wa{};
                E::TryGetActorLocation(wet, wa);
                for (int32_t i = 0; i < a.num && a.data; ++i) {
                    if (!R::IsLive(a.data[i])) continue;
                    ue_wrap::FVector oa{};
                    E::TryGetActorLocation(a.data[i], oa);
                    const float d = std::sqrt((oa.X - wa.X) * (oa.X - wa.X) + (oa.Y - wa.Y) * (oa.Y - wa.Y) +
                                              (oa.Z - wa.Z) * (oa.Z - wa.Z));
                    names += (names.empty() ? L"" : L", ") + R::ToString(R::NameOf(R::ClassOf(a.data[i]))) +
                             (a.data[i] == wet ? L" (itself)" : L" (another, " + std::to_wstring(static_cast<int>(d)) + L" cm)");
                }
                if (a.data) R::EngineFree(a.data);
            }
            UE_LOGI("[FILL] host: the wet bucket's water went %.1f -> %.1f; its sphere overlaps [%ls]", s_lastWet, h,
                    names.c_str());
        }
        s_lastWet = h;
    }
    static uint64_t s_next = 0;
    if (t < 42000u || t > 120000u || t < s_next) return;
    s_next = t + 5000u;
    UE_LOGI("[FILL] %s t=%llu: wet bucket %.1f, dry bucket %.1f", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), height(nearestBucket(s_wetAt)), height(nearestBucket(s_dryAt)));
    if (host && t >= 110000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=mopdip: whether a client's mop gets wet from a bucket each press. HOST 40 s: a full bucket 1.5 m
// before it (its own tick on). CLIENT slot 1, 48 s: a mop in its hand; from 52 s it looks at the bucket every frame, and
// each 3 s from 55 s (ten presses) its mop is made dry (`power` 0) and pressed on the bucket through the mop's own
// playerHandUse_LMB. 2.5 s after each press (`[MOP]`): the mop's power and both copies' water.
bool MopMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "mopdip";
    return v;
}

void MopStep(bool host, uint64_t t) {
    static int s_step = 0;
    static int s_press = 0;
    static float s_before = 0.f;
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    void* const bucket = First(L"prop_bucket_C");
    auto water = [](void* b) {
        ue_wrap::bucket::Plain p;
        return b && ue_wrap::bucket::ReadPlain(b, p) ? p.height : -1.f;
    };
    static R::InstanceOffset s_holding(L"holding_actor");
    static R::InstanceOffset s_power(L"power");
    auto held = [&]() -> void* {
        const int32_t off = s_holding.Of(me);
        void* const h = off >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(me) + off) : nullptr;
        return h && R::IsLive(h) ? h : nullptr;
    };
    auto power = [&](void* mop) -> float* {
        const int32_t off = mop ? s_power.Of(mop) : -1;
        return off >= 0 ? reinterpret_cast<float*>(static_cast<char*>(mop) + off) : nullptr;
    };
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        ue_wrap::FRotator rot{};
        E::TryGetActorLocation(me, at);
        E::TryGetActorRotation(me, rot);
        const float yaw = rot.Yaw * 0.0174532925f;
        const ue_wrap::FVector to{at.X + 150.f * std::cos(yaw), at.Y + 150.f * std::sin(yaw), at.Z - 60.f};
        const CR::Resolved rc = CR::ResolveClass(L"prop_bucket_C", CR::AnyFamily(), CR::Load::Immediate);
        void* const b = rc.cls ? E::SpawnActor(rc.cls, to) : nullptr;
        if (b) {
            ue_wrap::bucket::WritePlain(b, 38.f, 0, 0.f, false, false);
            ue_wrap::bucket::CallUpd(b);
            coop::bucket_sync::MarkDirty(b);
        }
        UE_LOGI("[MOP] host: a full bucket spawned=%d", b ? 1 : 0);
    }
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    if (!slot1) {
        static uint64_t s_next = 0;
        if (host && t >= 45000u && t >= s_next && t <= 95000u) {
            s_next = t + 5000u;
            UE_LOGI("[MOP] host t=%llu: its bucket %.1f", static_cast<unsigned long long>(t / 1000u), water(bucket));
        }
        if (host && t >= 96000u && s_step == 1) {
            s_step = 2;
            UE_LOGI("[ENTITY] done");
        }
        return;
    }
    if (s_step == 0 && t >= 48000u) {
        s_step = 1;
        UE_LOGI("[MOP] client: a mop in hand ok=%d",
                coop::dev::drill_hand::TakeIntoHandNow(L"mop", L"prop_mop_C") ? 1 : 0);
    }
    // VOTVCOOP_MOPDIP_AWAY=1: the view turns from the bucket in the frame after each press and back 1.5 s later, so the
    // grant's replay of the click traces past it.
    static const bool s_away = coop::config::ReadEnv("VOTVCOOP_MOPDIP_AWAY") == "1";
    static uint64_t s_awayUntil = 0;
    ue_wrap::FVector eye{}, b{};
    if (t >= 52000u && bucket && E::TryGetActorLocation(bucket, b) && E::ReadMainPlayerCameraLocation(me, eye)) {
        ue_wrap::FRotator look = coop::director::LookAt(eye, ue_wrap::FVector{b.X, b.Y, b.Z + 20.f});
        if (t < s_awayUntil) look.Yaw += 180.f;
        E::SetControlRotation(E::GetController(me), look);
    }
    const uint64_t pressAt = 55000u + 3000u * static_cast<uint64_t>(s_press);
    if (s_press < 10 && s_step == 1 && t >= pressAt) {
        void* const mop = held();
        if (float* const pw = power(mop)) *pw = 0.f;
        s_before = water(bucket);
        const bool ran = mop && ue_wrap::bucket::CallHandUseLmb(mop, me);
        if (s_away) s_awayUntil = t + 1500u;
        UE_LOGI("[MOP] client: press %d (held %ls, ran=%d), its bucket %.1f", s_press + 1,
                mop ? R::ToString(R::NameOf(R::ClassOf(mop))).c_str() : L"nothing", ran ? 1 : 0, s_before);
        s_step = 2;
    }
    if (s_step == 2 && t >= pressAt + 2500u) {
        void* const mop = held();
        const float* const pw = power(mop);
        const float now = water(bucket);
        UE_LOGI("[MOP] client: press %d -> mop power %.2f (%s), its bucket %.1f -> %.1f (%.1f taken)", s_press + 1,
                pw ? *pw : -1.f, pw && *pw > 0.f ? "wet" : "DRY", s_before, now, s_before - now);
        ++s_press;
        s_step = 1;
    }
}

// VOTVCOOP_ENTITY_PROBE=bombbox: a client opens the Arirals' bomb box. HOST 40 s: a bomb box 2.5 m before it. CLIENT
// slot 1, 55 s: its copy opened with action 4 (the box's own actionOptionIndex, as the player's press calls it). Every
// peer, each 5 s from 42 s (`[BOMB]`): how many bomb boxes stand in its world.
bool BombMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "bombbox";
    return v;
}

void BombStep(bool host, uint64_t t) {
    static int s_step = 0;
    void* const me = coop::players::Registry::Get().Local();
    if (!me) return;
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        ue_wrap::FVector at{};
        ue_wrap::FRotator rot{};
        E::TryGetActorLocation(me, at);
        E::TryGetActorRotation(me, rot);
        const float yaw = rot.Yaw * 0.0174532925f;
        const ue_wrap::FVector to{at.X + 250.f * std::cos(yaw), at.Y + 250.f * std::sin(yaw), at.Z - 40.f};
        const CR::Resolved rc = CR::ResolveClass(L"prop_bombbox_C", CR::AnyFamily(), CR::Load::Immediate);
        UE_LOGI("[BOMB] host: a bomb box spawned=%d", rc.cls && E::SpawnActor(rc.cls, to) ? 1 : 0);
    }
    void* const box = First(L"prop_bombbox_C");
    if (!host && coop::players::Registry::Get().LocalPeerId() == 1 && s_step == 0 && t >= 55000u && box) {
        s_step = 1;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(box, at);
        UE_LOGI("[BOMB] client: opened its bomb box copy (ran=%d)",
                ue_wrap::prop_use::CallActionOptionIndex(box, me, nullptr, at, 4, nullptr) ? 1 : 0);
    }
    static uint64_t s_next = 0;
    if (t < 42000u || t > 100000u || t < s_next) return;
    s_next = t + 5000u;
    static void* found[16];
    UE_LOGI("[BOMB] %s t=%llu: %d bomb boxes", host ? "host" : "client", static_cast<unsigned long long>(t / 1000u),
            ue_wrap::world_instances::Find(L"prop_bombbox_C", found, 16));
    if (host && t >= 95000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=skinmsg: the skin change line and the host's switch for it. CLIENT slot 1, 50 s: changes its skin
// (the menu's own announce). HOST 60 s: turns chat.skin_changes off. CLIENT slot 1, 70 s: changes its skin again. Each
// peer's handshake log says whether it showed the line.
bool SkinMsgMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "skinmsg";
    return v;
}

void SkinMsgStep(coop::net::Session& session, bool host, uint64_t t) {
    static int s_step = 0;
    const auto& skins = coop::skins::Entries();
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    if (slot1 && (s_step == 0 || s_step == 1) && t >= (s_step == 0 ? 50000u : 70000u) && skins.size() >= 2) {
        const std::string& name = skins[s_step].name;
        coop::player_handshake::AnnounceLocalSkin(session, name);
        UE_LOGI("[SKIN] client: changed its skin to '%s'", name.c_str());
        ++s_step;
    }
    if (host && s_step == 0 && t >= 60000u) {
        s_step = 1;
        coop::config::SetValue(::coop::config_registry::rows::chat_skin_changes, "0");
        UE_LOGI("[SKIN] host: chat.skin_changes off");
    }
    if (host && s_step == 1 && t >= 90000u) {
        s_step = 2;
        coop::config::SetValue(::coop::config_registry::rows::chat_skin_changes, "1");
        UE_LOGI("[ENTITY] done");
    }
}

// VOTVCOOP_ENTITY_PROBE=fog: the rolling fog's density on every peer. HOST 40 s: the day-night cycle's own spawnFog.
// Every peer, each 5 s from 45 s (`[FOG]`): its fog controller's time, alpha, phase, duration and strength, and the
// cycle's thickFog that they make.
bool FogMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "fog";
    return v;
}

void FogStep(bool host, uint64_t t) {
    static int s_step = 0;
    void* const gm = ue_wrap::world_singleton::Gamemode();
    const int32_t co = gm ? R::FindPropertyOffset(R::ClassOf(gm), L"daynightCycle") : -1;
    void* const cycle = co >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(gm) + co) : nullptr;
    if (!cycle || !R::IsLive(cycle)) return;
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(cycle), L"spawnFog"));
        UE_LOGI("[FOG] host: the cycle's spawnFog ran=%d", f.valid() && ue_wrap::Call(cycle, f) ? 1 : 0);
    }
    static uint64_t s_next = 0;
    if (t < 45000u || t > 120000u || t < s_next) return;
    s_next = t + 5000u;
    auto fl = [](void* o, const wchar_t* n) {
        const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), n) : -1;
        float v = -1.f;
        if (off >= 0) std::memcpy(&v, static_cast<char*>(o) + off, sizeof(v));
        return v;
    };
    const int32_t eo = R::FindPropertyOffset(R::ClassOf(cycle), L"fogEventObject");
    void* const fog = eo >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(cycle) + eo) : nullptr;
    const bool live = fog && R::IsLive(fog);
    UE_LOGI("[FOG] %s t=%llu: thickFog %.4f; controller %d time %.3f alpha %.4f phase %.1f duration %.1f strength %.3f",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), fl(cycle, L"thickFog"), live ? 1 : 0,
            live ? fl(fog, L"time") : 0.f, live ? fl(fog, L"alpha") : 0.f, live ? fl(fog, L"fogphase") : 0.f,
            live ? fl(fog, L"duration") : 0.f, live ? fl(fog, L"strength") : 0.f);
    if (host && t >= 115000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=fridge: the basement fridge's knocks. HOST 45 s: its startKnocking (the big knock); 70 s: its
// knockamount to 3; 71 s: its knockObscurity (the quiet knock). The fridge knock lane says what each peer sent and played.
bool FridgeMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "fridge";
    return v;
}

void FridgeStep(bool host, uint64_t t) {
    static int s_step = 0;
    if (!host) return;
    void* const fridge = First(L"fridgeGlow_C");
    if (!fridge) return;
    auto call = [&](const wchar_t* fn) {
        ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(fridge), fn));
        return f.valid() && ue_wrap::Call(fridge, f);
    };
    if (s_step == 0 && t >= 45000u) {
        s_step = 1;
        UE_LOGI("[FRIDGE] host: startKnocking ran=%d", call(L"startKnocking") ? 1 : 0);
    }
    if (s_step == 1 && t >= 70000u) {   // as props pushed against its door would, a second before its timer
        s_step = 2;
        const int32_t off = R::FindPropertyOffset(R::ClassOf(fridge), L"knockamount");
        if (off >= 0) *reinterpret_cast<int32_t*>(static_cast<char*>(fridge) + off) = 3;
    }
    if (s_step == 2 && t >= 71000u) {
        s_step = 3;
        UE_LOGI("[FRIDGE] host: knockObscurity ran=%d", call(L"knockObscurity") ? 1 : 0);
    }
    if (s_step == 3 && t >= 85000u) {
        s_step = 4;
        UE_LOGI("[ENTITY] done");
    }
}

// VOTVCOOP_ENTITY_PROBE=camwatch: a camera's green light follows whoever watches it. The camera is the one of smallest
// key on every peer. HOST 44 s: slot 1 sent 1.2 m before the base laptop's screen (the host's order: a client's own
// teleport does not move its puppet). CLIENT slot 1: 50 s the laptop entered through its own action (else added to the
// viewport), its cameras tab clicked (switcherSwitched 5), the camera picked through the laptop's own setCam; 58 s its
// light button clicked; 65 s the email tab (switcherSwitched 0); 75 s the cameras tab again; 115 s the laptop left (the
// interface's exit, else taken from the viewport). camera_watch_sync looks at those events alone.
// Every peer, each 3 s from 45 s (`[CAMW]`): the camera's `spec`.
bool CamWatchMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "camwatch";
    return v;
}

void CamWatchStep(coop::net::Session& session, bool host, uint64_t t) {
    // VOTVCOOP_CAMW_SHIFT_S: every step that many seconds later (a third player joins after slot 1's window).
    static const uint64_t s_shift =
        static_cast<uint64_t>(std::atoi(coop::config::ReadEnv("VOTVCOOP_CAMW_SHIFT_S").c_str())) * 1000u;
    if (t < s_shift) return;
    t -= s_shift;
    // VOTVCOOP_CAMW_WALL=1: a placed camera is watched, not a Kerfur's.
    static const bool s_wall = coop::config::ReadEnv("VOTVCOOP_CAMW_WALL") == "1";
    static bool s_sent = false;
    if (host && !s_sent && t >= 44000u) {
        s_sent = true;
        void* const laptop = ue_wrap::laptop::Instance();
        ue_wrap::FVector at{};
        ue_wrap::FRotator rot{};
        const bool ok = laptop && E::TryGetActorLocation(laptop, at) && E::TryGetActorRotation(laptop, rot);
        const float yaw = rot.Yaw * 0.0174532925f;   // 1.2 m before its screen, standing height, facing it
        const ue_wrap::FVector to{at.X + 120.f * std::cos(yaw), at.Y + 120.f * std::sin(yaw), at.Z + 60.f};
        if (ok) coop::teleport_client::OrderToPose(session, 1, to, ue_wrap::FRotator{0.f, rot.Yaw + 180.f, 0.f});
        UE_LOGI("[CAMW] host: slot 1 sent before the base laptop at (%.0f,%.0f,%.0f) ok=%d", to.X, to.Y, to.Z, ok ? 1 : 0);
    }
    namespace SC = ue_wrap::security_camera;
    static int s_step = 0;
    static void* found[64];
    void* cam = nullptr;
    std::wstring best;
    for (const wchar_t* cls : {L"prop_camera_bad_C", L"prop_camera_C", L"prop_camera_good_C", L"prop_camera_ultra_C",
                               L"prop_camera_s_C", L"prop_camera_cursed_C"}) {
        const int n = ue_wrap::world_instances::Find(cls, found, 64);
        for (int i = 0; i < n; ++i) {
            const std::wstring k = coop::interactable_sync::CameraKeyOf(found[i]);
            static int s_listed = 0;
            if (t >= 45000u && s_listed < 12) {
                ++s_listed;
                ue_wrap::FVector at{};
                E::TryGetActorLocation(found[i], at);
                void* owner = nullptr;
                ue_wrap::engine::GetAttachParentActor(found[i], owner);
                UE_LOGI("[CAMW] %s: %ls key '%ls' at (%.0f,%.0f,%.0f) on %ls (eid %u)", host ? "host" : "client", cls,
                        k.c_str(), at.X, at.Y, at.Z, owner ? R::ToString(R::NameOf(R::ClassOf(owner))).c_str() : L"-",
                        owner ? static_cast<unsigned>(coop::element::Registry::Get().EidForActor(owner)) : 0u);
            }
            // A Kerfur's camera first (keyed by its Omega), the hardest to name; else the smallest key.
            const bool kerf = (k.rfind(L"kerfur:", 0) == 0) != s_wall, bestKerf = (best.rfind(L"kerfur:", 0) == 0) != s_wall;
            if (!k.empty() && (best.empty() || (kerf && !bestKerf) || (kerf == bestKerf && k < best))) {
                best = k;
                cam = found[i];
            }
        }
    }
    void* const w = SC::LaptopWidget();
    auto call0 = [](void* o, const wchar_t* fn) {
        ue_wrap::ParamFrame f(o ? R::FindDispatchFunctionCached(R::ClassOf(o), fn) : nullptr);
        return f.valid() && ue_wrap::Call(o, f);
    };
    auto field = [](void* o, const wchar_t* name) -> void* {
        const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), name) : -1;
        return off >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(o) + off) : nullptr;
    };
    (void)field;
    // The tab buttons' own call: switcherSwitched(5) is the cameras tab, (0) the email tab.
    auto show = [&](bool cams) {
        ue_wrap::ParamFrame f(w ? R::FindDispatchFunctionCached(R::ClassOf(w), L"switcherSwitched") : nullptr);
        return f.valid() && f.Set<int32_t>(L"index", cams ? 5 : 0) && ue_wrap::Call(w, f);
    };
    static bool s_entered = false;
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    if (slot1 && w && cam) {
        if (s_step == 0 && t >= 50000u) {
            s_step = 20;
            void* const me = coop::players::Registry::Get().Local();
            // The player's own setActiveInterface on the laptop's widget, as its use does: the claim edge follows.
            UE_LOGI("[CAMW] client: the laptop's enter (ran=%d)",
                    ue_wrap::device_screen::EnterInterface(me, w) ? 1 : 0);
        }
        if (s_step == 20 && t >= 52000u) {
            s_step = 1;
            s_entered = coop::device_occupancy::LocalHolds(L"laptop");   // the claim edge is the interface's
            // The screen shows the widget in the world; the look reads the viewport's, so it is added there too.
            ue_wrap::ParamFrame inView(R::FindDispatchFunctionCached(R::ClassOf(w), L"IsInViewport"));
            bool added = inView.valid() && ue_wrap::Call(w, inView) && inView.Get<bool>(L"ReturnValue");
            if (!added) {
                ue_wrap::ParamFrame add(R::FindDispatchFunctionCached(R::ClassOf(w), L"AddToViewport"));
                added = add.valid() && ue_wrap::Call(w, add);
            }
            UE_LOGI("[CAMW] client: the laptop entered through its action=%d", s_entered ? 1 : 0);
            ue_wrap::ParamFrame pick(R::FindDispatchFunctionCached(R::ClassOf(w), L"setCam"));
            const bool picked = pick.valid() && pick.Set<void*>(L"cam", cam) && ue_wrap::Call(w, pick);
            UE_LOGI("[CAMW] client: laptop open=%d, cameras panel=%d, picked '%ls'=%d", added ? 1 : 0, show(true) ? 1 : 0,
                    best.c_str(), picked ? 1 : 0);
        }
        if (s_step == 1 && t >= 55000u) s_step = 11;   // the host sent it before the base laptop at 44 s
        if (s_step == 11 && t >= 58000u) {   // the camera panel's light button, as the player clicks it
            s_step = 10;
            UE_LOGI("[CAMW] client: the light button clicked=%d", SC::CallLaptopLightClick(w) ? 1 : 0);
        }
        if (s_step == 10 && t >= 65000u) {
            s_step = 2;
            UE_LOGI("[CAMW] client: another panel=%d", show(false) ? 1 : 0);
        }
        if (s_step == 2 && t >= 75000u) {
            s_step = 3;
            UE_LOGI("[CAMW] client: the cameras panel again=%d", show(true) ? 1 : 0);
        }
        if (s_step == 3 && t >= 115000u) {
            s_step = 4;
            void* const me = coop::players::Registry::Get().Local();
            const bool closed = s_entered ? ue_wrap::device_screen::ForceExitInterface(me) : call0(w, L"RemoveFromParent");
            UE_LOGI("[CAMW] client: laptop closed=%d (by the interface's exit %d)", closed ? 1 : 0, s_entered ? 1 : 0);
        }
    }
    static uint64_t s_next = 0;
    if (t < 45000u || t > 130000u || t < s_next) return;
    s_next = t + 3000u;
    bool spec = false, light = false;
    const bool read = cam && SC::ReadWatched(cam, spec);
    if (cam) SC::ReadLight(cam, light);
    UE_LOGI("[CAMW] %s t=%llu: camera '%ls' watched=%d light=%d (read=%d)", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), best.c_str(), spec ? 1 : 0, light ? 1 : 0, read ? 1 : 0);
    if (host && t >= 127000u) UE_LOGI("[ENTITY] done");
}

}  // namespace coop::dev::entity_probe::detail
