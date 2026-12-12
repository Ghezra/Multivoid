// src/coop/dev/entity_probe_02.cpp -- part 2 of 19 of entity_probe (see coop/dev/entity_probe.h); its arms are told where
// each is defined. TEST-ONLY.

#include "entity_probe_detail.h"   // co-located private header

#include "coop/props/bucket_pour.h"

namespace coop::dev::entity_probe::detail {

// VOTVCOOP_ENTITY_PROBE=pour: a client's tipped bucket over a stain. Every peer, 35 s: the cleanable decal nearest the
// host's spot with a process of 50 or more (each peer finds the same one). HOST 40 s: a water bucket 1.2 m off, filled.
// CLIENT slot 1, 50 s: to 1.6 m off the bucket, 52 s on: its grab (the director's aimed grab), then 6 s of its view on the
// decal and the bucket held turned over 60 cm above it, then let go. Every peer, each 2 s to 120 s (`[POUR]`): the decal's process, the
// bucket's water, the pour blobs standing and the lane's counts.
bool PourMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "pour";
    return v;
}

constexpr const wchar_t* kStains[] = {L"grime_dusty_C", L"grime_blood_C", L"grime_blood2_C",
                                      L"grime_blood2_drip_C", L"grime_coffee_C", L"grime_grainy_C", L"grime_oil_C",
                                      L"grime_poo_C",         L"grime_beer_C"};

// The cleanable decal nearest `at` with a process of at least `min` (nullptr when none within 8 m).
void* NearestStain(const ue_wrap::FVector& at, float min) {
    void* best = nullptr;
    float bestD = 800.f * 800.f;
    void* found[64];
    for (const wchar_t* c : kStains) {
        const int n = ue_wrap::world_instances::Find(c, found, 64);
        for (int i = 0; i < n; ++i) {
            float process = 0.f;
            bool cleanable = false;
            ue_wrap::FVector p{};
            if (!ue_wrap::grime::ReadProcess(found[i], process) || process < min ||
                !ue_wrap::grime::ReadIsCleanable(found[i], cleanable) || !cleanable || !E::TryGetActorLocation(found[i], p))
                continue;
            const float d = (p.X - at.X) * (p.X - at.X) + (p.Y - at.Y) * (p.Y - at.Y) + (p.Z - at.Z) * (p.Z - at.Z);
            if (d < bestD) {
                bestD = d;
                best = found[i];
            }
        }
    }
    return best;
}

void PourStep(bool host, uint64_t t) {
    static int s_step = 0;
    static ue_wrap::FVector s_stain{};
    static bool s_have = false;
    static std::unique_ptr<coop::director::AimedGrab> s_grab;
    static uint64_t s_grabbedAt = 0;
    void* const me = coop::players::Registry::Get().Local();
    void* const bucket = First(L"prop_bucket_C");
    if (!s_have && t >= 35000u) {
        s_have = true;  // the host's spot: every peer joined at the host and the decals are the save's
        const ue_wrap::FVector spot{-1044.f, 576.f, 6651.f};
        void* const d = NearestStain(spot, 50.f);
        float process = -1.f;
        if (d && E::TryGetActorLocation(d, s_stain)) ue_wrap::grime::ReadProcess(d, process);
        else s_have = false;
        ue_wrap::FVector centre{};
        float half = -1.f;
        if (d) ue_wrap::grime::ReadBox(d, centre, half);
        UE_LOGI("[POUR] %s: the stain %ls at (%.0f,%.0f,%.0f), process %.1f, its box %.0f cm across about (%.0f,%.0f,%.0f)",
                host ? "host" : "client", d ? R::ClassNameOf(d).c_str() : L"(none)", s_stain.X, s_stain.Y, s_stain.Z,
                process, 2.f * half, centre.X, centre.Y, centre.Z);
    }
    if (host && s_step == 0 && t >= 40000u && s_have) {
        s_step = 1;
        const CR::Resolved rc = CR::ResolveClass(L"prop_bucket_C", CR::AnyFamily(), CR::Load::Immediate);
        const ue_wrap::FVector to{s_stain.X + 120.f, s_stain.Y, s_stain.Z + 15.f};  // beside it: a landing splash cleans
        UE_LOGI("[POUR] host: the bucket spawned=%d", rc.cls && E::SpawnActor(rc.cls, to) ? 1 : 0);
    }
    if (host && s_step == 1 && t >= 42000u && bucket) {
        s_step = 2;
        ue_wrap::bucket::Plain w;
        if (ue_wrap::bucket::ReadPlain(bucket, w)) {
            ue_wrap::bucket::WritePlain(bucket, w.maxHeight, 0, 0.f, false, false);
            static R::InstanceOffset s_interp(L"height_interp");  // eased to the same, so the tick sees no change to pour
            const int32_t off = s_interp.Of(bucket);
            if (off >= 0) *reinterpret_cast<float*>(static_cast<char*>(bucket) + off) = w.maxHeight;
        }
        coop::bucket_sync::MarkDirty(bucket);
        UE_LOGI("[POUR] host: the bucket filled to %.1f", w.maxHeight);
    }
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    if (slot1 && s_step == 0 && t >= 50000u && bucket && me) {
        s_step = 1;
        ue_wrap::FVector b{}, body{};
        E::TryGetActorLocation(bucket, b);
        E::TryGetActorLocation(me, body);
        const ue_wrap::FVector to{b.X + 160.f, b.Y, body.Z};
        UE_LOGI("[POUR] client: stepped 1.6 m off the bucket (ok=%d)", E::TeleportTo(me, to, ue_wrap::FRotator{}) ? 1 : 0);
    }
    if (slot1 && s_step == 1 && t >= 52000u && bucket && me) {
        if (!s_grab) s_grab = std::make_unique<coop::director::AimedGrab>(me, bucket);
        const coop::director::GrabState gs = s_grab->Tick();
        if (gs != coop::director::GrabState::Working) {
            s_step = gs == coop::director::GrabState::Grabbed ? 2 : 9;
            s_grabbedAt = t;
            ue_wrap::FVector b{}, body{};
            E::TryGetActorLocation(bucket, b);
            E::TryGetActorLocation(me, body);
            UE_LOGI("[POUR] client: the grab %s (%s); bucket at (%.0f,%.0f,%.0f), body at (%.0f,%.0f,%.0f)",
                    gs == coop::director::GrabState::Grabbed ? "took the bucket" : "failed",
                    gs == coop::director::GrabState::Grabbed ? "" : s_grab->Why(), b.X, b.Y, b.Z, body.X, body.Y,
                    body.Z);
        }
    }
    if (slot1 && s_step == 2 && bucket && me) {
        ue_wrap::FVector eye{};
        if (E::ReadMainPlayerCameraLocation(me, eye))
            E::SetControlRotation(E::GetController(me), coop::director::LookAt(eye, s_stain));
        if (t >= s_grabbedAt + 1500u) {
            ue_wrap::FRotator over{};
            over.Roll = 160.f;  // turned over over the stain: the rim below the base
            E::SetActorLocation(bucket, ue_wrap::FVector{s_stain.X, s_stain.Y, s_stain.Z + 60.f});
            E::SetActorRotation(bucket, over);
        }
        if (t >= s_grabbedAt + 7500u) {
            s_step = 3;
            coop::director::CallOnPlayer(me, L"dropGrabObject");
            UE_LOGI("[POUR] client: let the bucket go");
        }
    }
    static uint64_t s_next = 0;
    if (t < 30000u || t > 125000u || t < s_next) return;
    s_next = t + 2000u;
    float process = -1.f;
    if (s_have) {
        void* const d = NearestStain(s_stain, 0.f);
        ue_wrap::FVector p{};
        if (d && E::TryGetActorLocation(d, p) && std::fabs(p.X - s_stain.X) < 5.f && std::fabs(p.Y - s_stain.Y) < 5.f)
            ue_wrap::grime::ReadProcess(d, process);
    }
    ue_wrap::bucket::Plain w;
    const bool hasW = bucket && ue_wrap::bucket::ReadPlain(bucket, w);
    void* blobs[64];
    const int nb = ue_wrap::world_instances::Find(L"prop_sponge_bucketPour_C", blobs, 64);
    const coop::bucket_pour::Counts c = coop::bucket_pour::GetCounts();
    UE_LOGI("[POUR] %s t=%llu: stain process %.1f; bucket water %.1f; blobs standing %d; asked %u spawned %u refused %u",
            host ? "host" : "client", static_cast<unsigned long long>(t / 1000u), process, hasW ? w.height : -1.f, nb,
            c.asked, c.spawned, c.refused);
    if (t >= 118000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=atv: a remote driver's body on the ATV. HOST 40 s: an ATV 4 m before the host. CLIENT slot 1,
// 55 s on: sits in it (the game's own seat verb), 10 s on its throttle down 4 s, 20 s on gets off. The host and slot 2, once
// slot 1 is seated there: each logs slot 1's
// body against the seat and `sitarrow`, looks at the seat from where it stands and captures
// its screen (coop-screenshots/, `atv-host`, `atv-slot2`).
bool AtvMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "atv";
    return v;
}

void AtvStep(bool host, uint64_t t) {
    static int s_step = 0;
    static coop::dev::atv_seat::SitTry s_try;
    static uint64_t s_seatedAt = 0;
    static ue_wrap::FVector s_look{};
    void* const me = coop::players::Registry::Get().Local();
    void* const atv = First(L"ATV_C");
    if (host && s_step == 0 && t >= 40000u && me) {
        s_step = 1;
        ue_wrap::FVector at{};
        ue_wrap::FRotator rot{};
        E::TryGetActorLocation(me, at);
        E::TryGetActorRotation(me, rot);
        const float yaw = rot.Yaw * 0.0174532925f;
        const CR::Resolved rc = CR::ResolveClass(L"ATV_C", CR::AnyFamily(), CR::Load::Immediate);
        const ue_wrap::FVector to{at.X + 400.f * std::cos(yaw), at.Y + 400.f * std::sin(yaw), at.Z};
        UE_LOGI("[ATV] host: an ATV spawned=%d", rc.cls && E::SpawnActor(rc.cls, to) ? 1 : 0);
    }
    const uint8_t mySlot = host ? 0 : static_cast<uint8_t>(coop::players::Registry::Get().LocalPeerId());
    static uint64_t s_satAt = 0;
    if (mySlot == 1 && s_step < 2 && t >= 55000u && atv && me) {
        s_step = 1;
        if (coop::dev::atv_seat::TrySit(me, atv, s_try)) {
            s_step = 2;
            s_satAt = t;
            UE_LOGI("[ATV] client: the seat verb finished (seated=%d)",
                    coop::atv_sync::ActorSeatedBy(1) == atv ? 1 : 0);
        }
    }
    // The driver's throttle held 4 s from 10 s after the seat, then up; 20 s after it the driver gets off.
    if (mySlot == 1 && atv && s_satAt) {
        if (s_step == 2 && t >= s_satAt + 10000u) {
            s_step = 3;
            UE_LOGI("[ATV] client: throttle down (the driver's own key; its sound on the others is atv_engine's)");
        }
        if (s_step == 3 && t >= s_satAt + 14000u) {
            s_step = 4;
            UE_LOGI("[ATV] client: throttle up");
        }
        if (s_step == 4 && t >= s_satAt + 20000u) {
            s_step = 5;
            UE_LOGI("[ATV] client: got off (ran=%d)", ue_wrap::atv::Dismount(atv) ? 1 : 0);
        }
    }
    if (mySlot != 1 && atv && me && coop::atv_sync::ActorSeatedBy(1) == atv) {
        if (!s_seatedAt) s_seatedAt = t;
        coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(1);
        void* const body = rp ? rp->actor() : nullptr;
        ue_wrap::FVector root{}, b{}, seat{}, sit{};
        ue_wrap::FRotator rot{}, seatRot{};
        if (t >= s_seatedAt + 2000u && s_step < 10 && body && ue_wrap::atv::GetRootTransform(atv, root, rot) &&
            E::TryGetActorLocation(body, b) && ue_wrap::atv::GetSeatTransform(atv, seat, seatRot) &&
            ue_wrap::atv::GetSitArrowLocation(atv, sit)) {
            s_step = 10;
            UE_LOGI("[ATV] %s: slot 1's body (%.0f,%.0f,%.0f), the seat (%.0f,%.0f,%.0f), sitarrow (%.0f,%.0f,%.0f); body - "
                    "seat (%.0f,%.0f,%.0f), body above sitarrow %.0f cm",
                    host ? "host" : "client", b.X, b.Y, b.Z, seat.X, seat.Y, seat.Z, sit.X, sit.Y, sit.Z, b.X - seat.X,
                    b.Y - seat.Y, b.Z - seat.Z, b.Z - sit.Z);
            s_look = ue_wrap::FVector{seat.X, seat.Y, seat.Z + 30.f};
        }
        ue_wrap::FVector eye{};
        if (s_step == 10 && t >= s_seatedAt + 3500u && E::ReadMainPlayerCameraLocation(me, eye)) {
            E::SetControlRotation(E::GetController(me), coop::director::LookAt(eye, s_look));
            if (t >= s_seatedAt + 5000u) {
                s_step = 11;
                const wchar_t* const label = host ? L"atv-host" : L"atv-slot2";
                UE_LOGI("[ATV] %s: screenshot %ls saved=%d", host ? "host" : "client", label,
                        harness::screenshot::Capture(label) ? 1 : 0);
            }
        }
    }
    if (host && t >= 140000u && s_step != 99) {
        s_step = 99;
        UE_LOGI("[ENTITY] done");
    }
}

// VOTVCOOP_ENTITY_PROBE=gas: the cremator's valve and a gas can's fuel. HOST 40 s: the cremator's fuel to 60 and an empty
// gas can at its nozzle (`gascanAlign1`). CLIENT slot 1, 55 s: its copy's valve pressed (the host's reach check off) (lookingAt_valve set, action 4);
// 75 s: pressed again; 85 s: 5 of its can copy's fuel spent. Every peer, each 2 s to 120 s (`[GAS]`): the cremator's fuel
// and valve and the can's fuel.
bool GasMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "gas";
    return v;
}

bool PressValve(void* c, void* me) {
    for (const auto& f : {std::make_pair(L"lookingAt_valve", true), std::make_pair(L"lookingAt_handle", false)}) {
        int32_t off = -1;
        uint8_t mask = 0;
        if (!R::FindBoolProperty(R::ClassOf(c), f.first, off, mask) || off < 0) return false;
        uint8_t& b = *(static_cast<uint8_t*>(c) + off);
        b = f.second ? static_cast<uint8_t>(b | mask) : static_cast<uint8_t>(b & ~mask);
    }
    return Press(c, me, ue_wrap::cremator::kPressAction);
}

void GasStep(bool host, uint64_t t) {
    static int s_step = 0;
    void* const me = coop::players::Registry::Get().Local();
    void* const c = First(L"cremator_C");
    static R::InstanceOffset s_amount(L"amount");
    static R::InstanceOffset s_align(L"gascanAlign1");
    ue_wrap::FVector nozzle{};
    {
        const int32_t off = c ? s_align.Of(c) : -1;
        void* const comp = off >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(c) + off) : nullptr;
        if (comp) E::TryGetComponentLocation(comp, nozzle);
    }
    void* can = nullptr;  // the can nearest the nozzle
    {
        void* all[64];
        const int n = ue_wrap::world_instances::Find(L"prop_gascan_C", all, 64);
        float best = 300.f * 300.f;
        for (int i = 0; i < n; ++i) {
            ue_wrap::FVector a{};
            if (!E::TryGetActorLocation(all[i], a)) continue;
            const float d = (a.X - nozzle.X) * (a.X - nozzle.X) + (a.Y - nozzle.Y) * (a.Y - nozzle.Y) +
                            (a.Z - nozzle.Z) * (a.Z - nozzle.Z);
            if (d < best) {
                best = d;
                can = all[i];
            }
        }
    }
    auto amount = [&](void* a) -> float* {
        const int32_t off = a ? s_amount.Of(a) : -1;
        return off >= 0 ? reinterpret_cast<float*>(static_cast<char*>(a) + off) : nullptr;
    };
    if (host && s_step == 0 && t >= 40000u && c) {
        s_step = 1;
        ue_wrap::cremator::WriteGasAmount(c, 60.f);
        ue_wrap::FVector at = nozzle;
        const bool where = nozzle.X != 0.f || nozzle.Y != 0.f;
        at.Z += 5.f;
        const CR::Resolved rc = CR::ResolveClass(L"prop_gascan_C", CR::AnyFamily(), CR::Load::Immediate);
        void* const a = where && rc.cls ? E::BeginDeferredSpawn(rc.cls, at, {}) : nullptr;
        if (float* const am = amount(a)) *am = 0.f;
        const bool ok = a && E::FinishDeferredSpawn(a, at, {});
        UE_LOGI("[GAS] host: the cremator's fuel to 60; an empty can at its nozzle (%.0f,%.0f,%.0f) spawned=%d", at.X,
                at.Y, at.Z, ok ? 1 : 0);
    }
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    if (slot1 && c && me) {
        if (s_step == 0 && t >= 55000u) {
            s_step = 1;
            UE_LOGI("[GAS] client: pressed the cremator's valve (ran=%d)", PressValve(c, me) ? 1 : 0);
        }
        if (s_step == 1 && t >= 75000u) {
            s_step = 2;
            UE_LOGI("[GAS] client: pressed the cremator's valve again (ran=%d)", PressValve(c, me) ? 1 : 0);
        }
        if (s_step == 2 && t >= 85000u && can) {
            s_step = 3;
            float* const am = amount(can);
            if (am) *am = *am > 5.f ? *am - 5.f : 0.f;
            UE_LOGI("[GAS] client: spent 5 of its can copy's fuel (%.1f left)", am ? *am : -1.f);
        }
    }
    static uint64_t s_next = 0;
    if (t < 30000u || t > 125000u || t < s_next) return;
    s_next = t + 2000u;
    float gas = -1.f;
    bool pouring = false;
    if (c) {
        ue_wrap::cremator::ReadGasAmount(c, gas);
        ue_wrap::cremator::ReadPouring(c, pouring);
    }
    const float* const am = amount(can);
    UE_LOGI("[GAS] %s t=%llu: cremator fuel %.1f valve %s; can fuel %.1f", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), gas, pouring ? "open" : "shut", am ? *am : -1.f);
    if (t >= 118000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=picture: a custom picture's pick on a frame, a held poster and a wall poster. HOST 40 s: a
// frame (prop_picture_h_C), a held custom poster (prop_poster_C_C) and a wall poster (poster_C, custom) before it.
// CLIENT slot 1, 55, 60 and 65 s: picks, on its copies nearest the host, the gamemode's first frame picture, first poster
// and second poster (each piece's intComs_texturePickerApply, as the picker's apply calls it). HOST 80 s: picks the
// second frame picture on its frame. Every peer, each 5 s to 140 s (`[PIC]`): the three pieces' file names.
// VOTVCOOP_PIC_FRAME names another frame class (prop_picture_s_C, _t_C, _v_C).
bool PicMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "picture";
    return v;
}

void* PicNearest(const wchar_t* cls, void* ref) {
    static void* found[64];
    ue_wrap::FVector at{}, b{};
    if (!ref || !E::TryGetActorLocation(ref, at)) return nullptr;
    const int n = ue_wrap::world_instances::Find(cls, found, 64);
    void* best = nullptr;
    float bestD = 1e18f;
    for (int i = 0; i < n; ++i) {
        if (!R::IsLive(found[i]) || !E::TryGetActorLocation(found[i], b)) continue;
        const float d = (b.X - at.X) * (b.X - at.X) + (b.Y - at.Y) * (b.Y - at.Y) + (b.Z - at.Z) * (b.Z - at.Z);
        if (d < bestD) {
            bestD = d;
            best = found[i];
        }
    }
    return best;
}

// The gamemode's `names`[i] and `texs`[i] (its picker lists), handed to the piece's apply as the picker does.
bool PicPick(void* piece, const wchar_t* names, const wchar_t* texs, int i, std::wstring& picked) {
    static R::InstanceOffset s_gm(L"gamemode");
    const int32_t go = piece ? s_gm.Of(piece) : -1;
    void* const gm = go >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(piece) + go) : nullptr;
    if (!gm || !R::IsLive(gm)) return false;
    const int32_t no = R::FindPropertyOffset(R::ClassOf(gm), names), to = R::FindPropertyOffset(R::ClassOf(gm), texs);
    if (no < 0 || to < 0) return false;
    struct Arr {
        void* data;
        int32_t num, max;
    };
    const Arr* const na = reinterpret_cast<const Arr*>(static_cast<char*>(gm) + no);
    const Arr* const ta = reinterpret_cast<const Arr*>(static_cast<char*>(gm) + to);
    if (i >= na->num || i >= ta->num) return false;
    const R::FName name = static_cast<const R::FName*>(na->data)[i];
    void* const tex = static_cast<void* const*>(ta->data)[i];
    picked = R::ToString(name);
    ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(piece), L"intComs_texturePickerApply"));
    if (!f.valid()) return false;
    f.Set<void*>(L"texture", tex);
    f.Set<int32_t>(L"index", i);
    f.Set<R::FName>(L"pickedfilename", name);
    return ue_wrap::Call(piece, f);
}

std::wstring PicName(void* piece) {
    static R::InstanceOffset s_fn(L"filename");
    const int32_t off = piece ? s_fn.Of(piece) : -1;
    return off >= 0 ? R::ToString(*reinterpret_cast<R::FName*>(static_cast<char*>(piece) + off)) : L"-";
}

const wchar_t* PicFrameClass() {
    static const std::wstring c = [] {
        const std::string v = coop::config::ReadEnv("VOTVCOOP_PIC_FRAME");
        return v.empty() ? std::wstring(L"prop_picture_h_C") : std::wstring(v.begin(), v.end());
    }();
    return c.c_str();
}

// The gamemode's picker lists for that frame: prop_picture_<x>_C reads filenames_pics<x> and pics_<x>.
const wchar_t* PicFrameNames() {
    static const std::wstring n = [] {
        const std::wstring c = PicFrameClass();
        return L"filenames_pics" + c.substr(13, c.size() - 15);
    }();
    return n.c_str();
}

const wchar_t* PicFrameTexs() {
    static const std::wstring n = [] {
        const std::wstring c = PicFrameClass();
        return L"pics_" + c.substr(13, c.size() - 15);
    }();
    return n.c_str();
}

void PicStep(bool host, uint64_t t) {
    static int s_step = 0;
    void* const me = coop::players::Registry::Get().Local();
    coop::RemotePlayer* const hp = host ? nullptr : coop::players::Registry::Get().Puppet(0);
    void* const ref = host ? me : (hp ? hp->actor() : nullptr);
    void* const frame = PicNearest(PicFrameClass(), ref);
    void* const held = PicNearest(L"prop_poster_C_C", ref);
    void* const wall = PicNearest(L"poster_C", ref);
    if (host && s_step == 0 && t >= 40000u && me) {
        s_step = 1;
        ue_wrap::FVector at{};
        ue_wrap::FRotator rot{};
        E::TryGetActorLocation(me, at);
        E::TryGetActorRotation(me, rot);
        const float yaw = rot.Yaw * 0.0174532925f;
        int k = 0;
        for (const wchar_t* c : {PicFrameClass(), L"prop_poster_C_C", L"poster_C"}) {
            const CR::Resolved rc = CR::ResolveClass(c, CR::AnyFamily(), CR::Load::Immediate);
            const float side = (static_cast<float>(k++) - 1.f) * 120.f;
            const ue_wrap::FVector to{at.X + 250.f * std::cos(yaw) - side * std::sin(yaw),
                                      at.Y + 250.f * std::sin(yaw) + side * std::cos(yaw), at.Z};
            void* const a = rc.cls ? E::BeginDeferredSpawn(rc.cls, to, {}) : nullptr;
            int32_t off = -1;
            uint8_t mask = 0;
            if (a && R::FindBoolProperty(R::ClassOf(a), L"custom", off, mask) && off >= 0)
                *(static_cast<uint8_t*>(a) + off) |= mask;
            UE_LOGI("[PIC] host: %ls spawned=%d", c, a && E::FinishDeferredSpawn(a, to, {}) ? 1 : 0);
        }
    }
    const bool slot1 = !host && coop::players::Registry::Get().LocalPeerId() == 1;
    std::wstring picked;
    if (slot1 && s_step == 0 && t >= 55000u && frame) {
        s_step = 1;
        const bool ran = PicPick(frame, PicFrameNames(), PicFrameTexs(), 0, picked);
        UE_LOGI("[PIC] client: picked '%ls' for its frame (ran=%d)", picked.c_str(), ran ? 1 : 0);
    }
    if (slot1 && s_step == 1 && t >= 60000u && held) {
        s_step = 2;
        const bool ran = PicPick(held, L"filenames_posters", L"posters", 0, picked);
        UE_LOGI("[PIC] client: picked '%ls' for its held poster (ran=%d)", picked.c_str(), ran ? 1 : 0);
    }
    if (slot1 && s_step == 2 && t >= 65000u && wall) {
        s_step = 3;
        const bool ran = PicPick(wall, L"filenames_posters", L"posters", 1, picked);
        UE_LOGI("[PIC] client: picked '%ls' for its wall poster (ran=%d)", picked.c_str(), ran ? 1 : 0);
    }
    if (host && s_step == 1 && t >= 80000u && frame) {
        s_step = 2;
        const bool ran = PicPick(frame, PicFrameNames(), PicFrameTexs(), 1, picked);
        UE_LOGI("[PIC] host: picked '%ls' for its frame (ran=%d)", picked.c_str(), ran ? 1 : 0);
    }
    static uint64_t s_next = 0;
    if (t < 30000u || t > 145000u || t < s_next) return;
    s_next = t + 5000u;
    UE_LOGI("[PIC] %s t=%llu: frame '%ls', held poster '%ls', wall poster '%ls'", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), PicName(frame).c_str(), PicName(held).c_str(),
            PicName(wall).c_str());
    if (t >= 140000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=zipcheck: HOST 30 s: each floppy class's default readWrites, and a spawned one's record run
// through the bound a client's put of it meets (floppy_disc::DiscLeafOk against prop_floppyDisc_C's default).
bool ZipMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "zipcheck";
    return v;
}

void ZipStep(bool host, uint64_t t) {
    static bool s_done = false;
    if (!host || s_done || t < 30000u) return;
    s_done = true;
    void* const me = coop::players::Registry::Get().Local();
    ue_wrap::FVector at{};
    if (me) E::TryGetActorLocation(me, at);
    at.X += 200.f;
    int32_t base = -1;
    ue_wrap::floppy_disc::ReadDefaultReadWrites(ue_wrap::object_index::ClassByName(L"prop_floppyDisc_C"), base);
    for (const wchar_t* c : {L"prop_floppyDisc_C", L"prop_floppyDisc_Wh_C", L"prop_floppyDisc_R_C", L"prop_floppyDisc_B_C",
                             L"prop_floppyDisc_Bl_C", L"prop_floppyDisc_G_C", L"prop_floppyDisc_O_C",
                             L"prop_floppyDisc_Y_C"}) {
        void* const cdo = R::FindClassDefaultObject(c);
        const int32_t off = cdo ? R::FindPropertyOffset(R::ClassOf(cdo), L"readWrites") : -1;
        const int32_t def = off >= 0 ? *reinterpret_cast<const int32_t*>(static_cast<const char*>(cdo) + off) : -1;
        const CR::Resolved rc = CR::ResolveClass(c, CR::AnyFamily(), CR::Load::Immediate);
        void* const a = rc.cls ? E::SpawnActor(rc.cls, at) : nullptr;
        ue_wrap::save_record::SaveRecord rec;
        const bool cap = a && ue_wrap::save_record::CaptureRecord(a, rec);
        const char* why = "";
        int32_t own = -1;
        ue_wrap::floppy_disc::ReadDefaultReadWrites(rc.cls, own);
        const bool ok = cap && ue_wrap::floppy_disc::DiscLeafOk(rec, own, &why);
        UE_LOGI("[ZIP] %ls: default readWrites %d (bound %d, the old bound %d); disc class %d; record captured %d, ints %d, readWrites %d, "
                "strings %d; a client's put passes %d (%s)",
                c, def, own, base, rc.cls && ue_wrap::floppy_disc::IsDiscClass(rc.cls) ? 1 : 0, cap ? 1 : 0,
                static_cast<int>(rec.ints.size()), !rec.ints.empty() && !rec.ints[0].empty() ? rec.ints[0][0] : -99,
                static_cast<int>(rec.strings.size()), ok ? 1 : 0, ok ? "ok" : why);
        at.Y += 40.f;
    }
    UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=grime: the bay window's dirt. HOST 40 s: its window's dirtify run six times. CLIENT slot 1,
// 50 s: its own dirtify run (refused). HOST 65 s: a sponge no one holds spawned; 70 s: the window's own cleanAtPoint
// with it, five dabs at the window's middle, which the stroke lane cannot send (as a thrown sponge's). Every peer, each
// 10 s from 35 s: its window's picture's size and hash, the picture written beside the log (`grime-<slot>.jpg`).
bool GrimeMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "grime";
    return v;
}

uint32_t GrimeFnv(const std::vector<uint8_t>& b) {
    uint32_t h = 2166136261u;
    for (uint8_t c : b) h = (h ^ c) * 16777619u;
    return h;
}

void GrimeStep(bool host, uint64_t t) {
    static int s_step = 0;
    static uint64_t s_next = 35000;
    void* const me = coop::players::Registry::Get().Local();
    void* const win = coop::window_draw_stream::Window();
    const uint8_t slot = host ? 0 : static_cast<uint8_t>(coop::players::Registry::Get().LocalPeerId());
    auto call = [&](const wchar_t* fn) {
        ue_wrap::ParamFrame f(R::FindDispatchFunctionCached(R::ClassOf(win), fn));
        return f.valid() && ue_wrap::Call(win, f);
    };
    if (!win) return;
    if (host && s_step == 0 && t >= 40000u) {
        s_step = 1;
        int ran = 0;
        for (int i = 0; i < 6; ++i) ran += call(L"dirtify") ? 1 : 0;
        UE_LOGI("[GRIME] host: its window's dirtify run %d times", ran);
    }
    if (slot == 1 && s_step == 0 && t >= 50000u) {
        s_step = 1;
        UE_LOGI("[GRIME] client: its window's dirtify run (ran=%d)", call(L"dirtify") ? 1 : 0);
    }
    static void* s_sponge = nullptr;
    if (host && s_step == 1 && t >= 65000u) {
        s_step = 2;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(win, at);
        at.Z -= 300.f;
        const CR::Resolved rc = CR::ResolveClass(L"prop_sponge_C", CR::AnyFamily(), CR::Load::Immediate);
        s_sponge = rc.cls ? E::SpawnActor(rc.cls, at) : nullptr;
        UE_LOGI("[GRIME] host: a sponge spawned=%d", s_sponge ? 1 : 0);
    }
    if (host && s_step == 2 && t >= 70000u && s_sponge && R::IsLive(s_sponge)) {
        s_step = 3;
        ue_wrap::FVector at{};
        E::TryGetActorLocation(win, at);
        void* const fn = R::FindDispatchFunctionCached(R::ClassOf(win), L"cleanAtPoint");
        const int32_t pw = R::FindPropertyOffset(R::ClassOf(s_sponge), L"power");
        int ran = 0;
        for (int i = 0; i < 5; ++i) {
            if (pw >= 0) *reinterpret_cast<float*>(static_cast<char*>(s_sponge) + pw) = 100.f;
            ue_wrap::ParamFrame f(fn);
            f.Set<void*>(L"sponge", s_sponge);
            f.Set<ue_wrap::FVector>(L"location", ue_wrap::FVector{at.X + 40.f * i, at.Y, at.Z});
            ran += f.valid() && ue_wrap::Call(win, f) ? 1 : 0;
        }
        UE_LOGI("[GRIME] host: the window's cleanAtPoint run %d times with an unheld sponge", ran);
    }
    if (t < s_next || t > 150000u) return;
    s_next = t + 10000u;
    std::vector<uint8_t> pic;
    const bool ok = ue_wrap::window_canvas::ReadPicture(win, pic);
    UE_LOGI("[GRIME] %s t=%llu: its window's picture read=%d, %zu bytes, hash %08x", host ? "host" : "client",
            static_cast<unsigned long long>(t / 1000u), ok ? 1 : 0, pic.size(), GrimeFnv(pic));
    // Each peer's newest picture beside its log (`grime-<slot>.jpg`), to be compared by eye.
    if (ok) {
        char name[32];
        std::snprintf(name, sizeof(name), "grime-%u.jpg", static_cast<unsigned>(slot));
        if (FILE* f = std::fopen(name, "wb")) {
            std::fwrite(pic.data(), 1, pic.size(), f);
            std::fclose(f);
        }
    }
    if (host && t >= 140000u) UE_LOGI("[ENTITY] done");
}

// VOTVCOOP_ENTITY_PROBE=rugs: rugs and stickers laid, and their custom pictures. HOST 40 s: a held custom rug
// (prop_rug_c_C), a laid custom rug (rug_c_C) and a sticker (sticker_C, the gamemode's first sticker) before it. CLIENT
// slot 1, 50 s: its own laid rug and sticker beside its body. Slot 1, 60 s and 65 s: picks the first custom rug picture
// on the held rug and the second on the laid rug nearest the host's body. HOST 80 s: picks the first on that rug. Every
// peer, each 5 s from 35 s (`[RUG]`): its laid rugs and stickers, their pictures, and the held rug's.
bool RugMode() {
    static const bool v = coop::config::ReadEnv("VOTVCOOP_ENTITY_PROBE") == "rugs";
    return v;
}

// The gamemode's `names` list's `i`th entry, as a string.
std::wstring GmName(void* piece, const wchar_t* names, int i) {
    static R::InstanceOffset s_gm(L"gamemode");
    const int32_t go = piece ? s_gm.Of(piece) : -1;
    void* const gm = go >= 0 ? *reinterpret_cast<void**>(static_cast<char*>(piece) + go) : nullptr;
    const int32_t no = gm ? R::FindPropertyOffset(R::ClassOf(gm), names) : -1;
    if (no < 0) return L"";
    struct Arr {
        R::FName* data;
        int32_t num, max;
    };
    const Arr* const a = reinterpret_cast<const Arr*>(static_cast<char*>(gm) + no);
    return i < a->num ? R::ToString(a->data[i]) : L"";
}

void* RugSpawn(const wchar_t* cls, const ue_wrap::FVector& at, const std::wstring& sticker) {
    const CR::Resolved rc = CR::ResolveClass(cls, CR::AnyFamily(), CR::Load::Immediate);
    void* const a = rc.cls ? E::BeginDeferredSpawn(rc.cls, at, {}) : nullptr;
    if (a && !sticker.empty()) {
        const int32_t off = R::FindPropertyOffset(R::ClassOf(a), L"name");
        if (off >= 0) ue_wrap::field_io::WriteFStringField(a, off, sticker);
    }
    return a && E::FinishDeferredSpawn(a, at, {}) ? a : nullptr;
}

std::wstring RugList(const wchar_t* cls, const wchar_t* field, bool fstr) {
    static void* found[64];
    const int n = ue_wrap::world_instances::Find(cls, found, 64);
    std::wstring out = std::to_wstring(n) + L"[";
    for (int i = 0; i < n; ++i) {
        const int32_t off = R::FindPropertyOffset(R::ClassOf(found[i]), field);
        std::wstring v = L"-";
        if (off >= 0) v = fstr ? ue_wrap::field_io::ReadFStringAt(found[i], off)
                               : R::ToString(*reinterpret_cast<R::FName*>(static_cast<char*>(found[i]) + off));
        out += (i ? L"," : L"") + v;
    }
    return out + L"]";
}

}  // namespace coop::dev::entity_probe::detail
