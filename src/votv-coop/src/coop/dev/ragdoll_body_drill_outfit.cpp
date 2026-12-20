#include "ragdoll_body_drill_detail.h"

#include "coop/net/join_wire.h"
#include "coop/player/local_body.h"
#include "coop/player/puppet_drive.h"
#include "coop/player/remote_player.h"
#include "coop/player/skin_effects.h"
#include "coop/player/skin_outfit.h"
#include "coop/session/player_handshake.h"
#include "ue_wrap/actors/puppet.h"
#include "ue_wrap/actors/whiteboard.h"
#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_hurt_flash.h"
#include "ue_wrap/engine/engine_skel_physics.h"

namespace coop::dev::ragdoll_body_drill::detail {
namespace E = ue_wrap::engine;
namespace Pup = ue_wrap::puppet;

bool CheckDress(void* actor, void* parent, bool visible) {
    void* dress = skin_effects::OutfitComponent(actor);
    if (!dress || !parent || E::GetComponentAttachParent(dress) != parent) {
        Fail("Maid layer missing or attached to the wrong mesh");
        return false;
    }
    const int collision = E::GetComponentCollisionEnabled(dress);
    if (collision != 0) {
        Fail("Maid collision mode %d, expected NoCollision", collision);
        return false;
    }
    bool hidden = false;
    if (!E::ReadComponentHiddenInGame(dress, hidden) || hidden == visible || E::IsComponentVisible(dress) != visible) {
        Fail("Maid layer incorrectly visible");
        return false;
    }
    return true;
}

namespace {
constexpr char kGamer[] = "kerfur_gamer";
constexpr char kDressed[] = "kerfur_gamer:maid";
constexpr char kHost[] = "kerfur_omega_nc:maid";
enum class Step { Start, Base, Dress, Color, Flash, Restore, Remove, Staged };
struct State {
    Step step = Step::Start;
    std::string original;
    ue_wrap::CachedObjRef mid, cloth, face, glow;
    ue_wrap::FLinearColor before{};
};
State state;

bool MatchingGlow(const ue_wrap::FLinearColor& body) {
    void* target = E::GetTextureParameterValue(state.mid.Get(), L"ag");
    if (state.step == Step::Start) state.glow.Set(target);
    if (!target || target != state.glow.Get()) {
        Fail("Gamer lost or replaced the glow target");
        return false;
    }
    std::vector<uint8_t> pixels;
    int32_t width = 0, height = 0;
    const char* why = nullptr;
    ue_wrap::whiteboard_draw::FlushRenderThread();
    if (!ue_wrap::whiteboard_draw::ReadTargetPixels(target, pixels, width, height, &why) ||
        pixels.size() != 256 * 256 * 4) {
        Fail("Gamer glow read failed: %s (%dx%d)", why ? why : "unexpected size", width, height);
        return false;
    }
    // The centres of the two lit islands in glow1. The mask has unequal channel
    // gains, so compare the unlit and full channels of the HSV sweep in BGRA order.
    const float rgb[] = {body.B, body.G, body.R};
    for (int pixel : {10 * 256 + 43, 118 * 256 + 145}) {
        const auto* p = &pixels[pixel * 4];
        for (int channel = 0; channel < 3; ++channel) {
            if ((rgb[channel] == 0.f && p[channel] > 4) || (rgb[channel] == 2.f && p[channel] < 64)) {
                Fail("Gamer glow at (%d,%d) RGB (%d,%d,%d) differs from body (%g,%g,%g)",
                     pixel % 256, pixel / 256, p[2], p[1], p[0], body.R, body.G, body.B);
                return false;
            }
        }
        Fact("Gamer glow at (%d,%d) RGB (%d,%d,%d)", pixel % 256, pixel / 256, p[2], p[1], p[0]);
    }
    return true;
}

bool MatchingGamer(void* actor, const ue_wrap::FLinearColor& body) {
    if (!MatchingGlow(body)) return false;
    void* face = E::PuppetBodyMaterial(actor, true, 1);
    ue_wrap::FLinearColor screen{};
    if (!face || face != state.face.Get() || face != E::PuppetBodyMaterial(actor, false, 1) ||
        !E::GetVectorParameterValue(face, L"color", screen) ||
        screen.R != body.R || screen.G != body.G || screen.B != body.B) {
        Fail("Gamer face RGB (%g,%g,%g) differs from body (%g,%g,%g)",
             screen.R, screen.G, screen.B, body.R, body.G, body.B);
        return false;
    }
    return true;
}

bool Standing(void* actor) {
    return CheckDress(actor, Pup::GetMeshPlayerVisibleComponent(actor), true);
}

void StageJoin() {
    if (MySlot() == 2) {
        auto& host = puppet_drive::Puppet(0);
        auto& client = puppet_drive::Puppet(1);
        if (!host.valid() || !client.valid() || !client.HasPose() ||
            host.AppliedSkin().empty() || client.AppliedSkin().empty()) return;
        if (host.AppliedSkin() != kHost || client.AppliedSkin() != kDressed) {
            Fail("late join received host=%s client=%s", host.AppliedSkin().c_str(), client.AppliedSkin().c_str());
            return;
        }
        if (Standing(host.actor()) && Standing(client.actor())) Pass("Join and RosterRow both carried Maid");
        return;
    }
    if (state.step == Step::Start) {
        state.original = local_body::LocalSkinName();
        local_body::RequestSkin(IsHost() ? kHost : kDressed);
        state.step = Step::Dress;
    }
    if (IsHost() && state.step == Step::Dress && local_body::LocalSkinName() == kHost &&
        skin_effects::OutfitComponent(Local()) &&
        puppet_drive::Puppet(1).AppliedSkin() == kDressed && Standing(Local()) && Standing(puppet_drive::Puppet(1).actor())) {
        Fact("outfits staged for late join");
        state.step = Step::Staged;
    }
}

void Wear() {
    if (state.step == Step::Start) {
        state.original = local_body::LocalSkinName();
        local_body::RequestSkin(kGamer);
        state.step = Step::Base;
    } else if (state.step == Step::Base && Heard(Word::Go, 1)) {
        local_body::RequestSkin(kDressed);
        state.step = Step::Dress;
    } else if (state.step == Step::Dress && local_body::LocalSkinName() == kDressed &&
               skin_effects::OutfitComponent(Local()) && Standing(Local())) {
        Tell(Word::Staged, 0, 1);
        state.step = Step::Remove;
    } else if (state.step == Step::Remove && Heard(Word::Go, 2)) {
        local_body::RequestSkin(kGamer);
        state.step = Step::Staged;
    }
}

bool CheckJoinLength() {
    net::JoinFields fields;
    fields.skin = kGamer;
    fields.outfit = 1;
    fields.gameBuild = "build";
    auto bytes = net::EncodeJoin(fields);
    std::string game, build;
    const uint8_t* sha = nullptr;
    bool official = false;
    uint8_t prefs = 0, colorHas = 0;
    const auto parse = [&] {
        return net::ExtractJoinVersionFields(bytes.data(), bytes.size(), &game, nullptr, nullptr,
                                             &sha, &official, &build, &prefs, &colorHas);
    };
    if (!parse() || build != fields.gameBuild) {
        Fail("exact Join failed to decode");
        return false;
    }
    bytes.push_back(0);
    const bool acceptedTail = skin_outfit::DrillDisables("repair_join")
        ? net::DevWalkJoinWithoutTailGuard(bytes.data(), bytes.size()) : parse();
    if (acceptedTail) {
        Fail("Join accepted a trailing byte");
        return false;
    }
    bytes.resize(bytes.size() - 2);
    if (parse()) {
        Fail("Join accepted a truncated build key");
        return false;
    }
    Fact("exact Join accepted, trailing and truncated Join rejected");
    return true;
}

bool CheckFlashFaults(void* actor, void* dress, void* body) {
    void* visible = Pup::GetMeshPlayerVisibleComponent(actor);
    void* cloth = E::ComponentMaterial(dress, 0);
    std::vector<E::SavedMaterial> saved;
    if (!visible || !cloth || !body) {
        Fail("hurt flash fault requires a complete Gamer and Maid rig");
        return false;
    }
    E::SetHurtFlashDrillFault(dress, E::HurtFlashFault::Read, skin_outfit::DrillDisables("repair_read"));
    if (!E::ApplyHurtFlashMaterial(actor, saved, dress) || E::ComponentMaterial(dress, 0) != cloth ||
        E::PuppetBodyMaterial(actor, true, 0) == body || !E::RestoreHurtFlashMaterial(actor, saved)) {
        Fail("flash overwrote unreadable Maid or lost valid body slots");
        return false;
    }
    Fact("injected unreadable Maid material; flash skipped Maid and restored the body");
    if (!E::ApplyHurtFlashMaterial(actor, saved, dress) || E::PuppetBodyMaterial(actor, true, 0) == body) {
        Fail("flash did not cover the material targeted for restore failure");
        return false;
    }
    E::SetHurtFlashDrillFault(visible, E::HurtFlashFault::Restore, skin_outfit::DrillDisables("repair_restore"));
    if (E::RestoreHurtFlashMaterial(actor, saved) || saved.size() != 1 || saved.front().pin.Raw() != body ||
        E::PuppetBodyMaterial(actor, true, 0) == body || E::PuppetBodyMaterial(actor, false, 0) != body ||
        E::ComponentMaterial(dress, 0) != cloth) {
        Fail("failed flash restore lost its slot or pin, or kept already restored slots");
        return false;
    }
    if (!E::RestoreHurtFlashMaterial(actor, saved) || E::PuppetBodyMaterial(actor, true, 0) != body) {
        Fail("flash did not restore the owed material on the next attempt");
        return false;
    }
    Fact("injected flash restore refusal; retained one pinned slot and restored it on retry");
    return true;
}

void RepairTick() {
    using skin_outfit::RepairFault;
    if (!IsHost()) {
        if (state.step != Step::Start) return;
        state.original = local_body::LocalSkinName();
        state.step = Step::Staged;
        local_body::SetInitialSkin(kDressed);
        skin_outfit::SetRepairFault(RepairFault::Send);
        player_handshake::AnnounceLocalSkin(*Session(), kDressed);
        if (!player_handshake::DevLocalSkinOwed()) {
            Fail("failed announcement was dropped instead of kept for retry");
            return;
        }
        Fact("injected failed SkinChange enqueue; latest choice is owed");
        return;
    }
    auto& peer = puppet_drive::Puppet(1);
    if (peer.AppliedSkin() != kDressed) return;
    void* actor = peer.actor();
    void* body = E::PuppetBodyMaterial(actor, true, 0);
    void* target = E::GetTextureParameterValue(body, L"ag");
    void* dress = skin_effects::OutfitComponent(actor);
    if (state.step == Step::Start) {
        if (!Standing(actor) || !CheckJoinLength() || !CheckFlashFaults(actor, dress, body)) return;
        Fact("host applied retried skin announcement");
        if (!target) {
            Fail("Gamer has no target before the fault");
            return;
        }
        state.mid.Set(body);
        state.glow.Set(target);
        skin_outfit::SetRepairFault(RepairFault::Draw, actor);
        skin_effects::TickGamer();
        if (!skin_effects::NeedsReapply(actor)) {
            Fail("Gamer paint failure left the applied appearance valid");
            return;
        }
        Fact("injected Gamer target failure; applied appearance invalidated");
        state.step = Step::Base;
        return;
    }
    if (skin_effects::NeedsReapply(actor) || state.mid.Is(body)) return;
    ue_wrap::FLinearColor color{};
    if (!target || state.glow.Is(target) || !E::GetVectorParameterValue(body, L"color", color)) {
        Fail("Gamer recovery did not build a new working target and material");
        return;
    }
    state.step = Step::Start;
    state.mid.Set(body);
    state.face.Set(E::PuppetBodyMaterial(actor, true, 1));
    if (!MatchingGamer(actor, color) || !Standing(actor)) return;
    Fact("appearance convergence rebuilt Gamer MID, screen and glow target");

    skin_outfit::SetRepairFault(RepairFault::Dress, actor);
    peer.ApplySkin(kHost);
    if (skin_effects::OutfitComponent(actor) != dress || E::PuppetBodyMaterial(actor, true, 0) != body) {
        Fail("failed rig teardown lost the Maid handle or changed the body");
        return;
    }
    peer.ApplySkin(kHost);
    if (peer.AppliedSkin() != kHost || !skin_effects::OutfitComponent(actor) ||
        skin_effects::OutfitComponent(actor) == dress) {
        Fail("retry did not remove the old Maid layer and apply the new rig");
        return;
    }
    Pass("Join length, send retry, flash faults, Gamer rebuild and Maid teardown verified");
}
}  // namespace

void OutfitTick() {
    if (!Ready()) return;
    if (ArmOf() == Arm::SkinRepair) return RepairTick();
    if (ArmOf() == Arm::SkinJoin) return StageJoin();
    if (!IsHost()) return Wear();
    auto& peer = puppet_drive::Puppet(1);
    void* actor = peer.actor();
    void* dress = skin_effects::OutfitComponent(actor);
    void* body = E::PuppetBodyMaterial(actor, true, 0);
    switch (state.step) {
    case Step::Start:
        if (peer.AppliedSkin() != kGamer) return;
        state.mid.Set(body);
        state.face.Set(E::PuppetBodyMaterial(actor, true, 1));
        if (!body || !state.face.Get() || body != E::PuppetBodyMaterial(actor, false, 0) ||
            !E::GetVectorParameterValue(body, L"color", state.before) ||
            (state.before.R < 1.9f && state.before.G < 1.9f && state.before.B < 1.9f)) {
            Fail("Gamer material, screen or HSV value missing");
            return;
        }
        if (!MatchingGamer(actor, state.before)) return;
        Tell(Word::Go, 1, 1);
        state.step = Step::Dress;
        return;
    case Step::Dress:
        if (peer.AppliedSkin() != kDressed) {
            if (Heard(Word::Staged, 1)) Fail("outfit-only change did not reach host");
            return;
        }
        if (!Standing(actor)) return;
        state.cloth.Set(E::ComponentMaterial(dress, 0));
        state.step = Step::Color;
        return;
    case Step::Color: {
        ue_wrap::FLinearColor now{};
        if (!state.cloth.Get() || body != state.mid.Get() || !E::GetVectorParameterValue(body, L"color", now)) {
            Fail("outfit swap lost its dress material or replaced Gamer");
            return;
        }
        // Wait for a full channel to go dark, so a frozen first frame cannot pass.
        const bool changed = (now.R == 0.f && state.before.R == 2.f) || (now.G == 0.f && state.before.G == 2.f) ||
                             (now.B == 0.f && state.before.B == 2.f);
        if (!changed) return;
        if (!MatchingGamer(actor, now)) return;
        peer.SetVitals(0.f, peer.GetFood(), peer.GetSleep());
        state.step = Step::Flash;
        return;
    }
    case Step::Flash:
        if (!peer.IsHurtFlashing()) return;
        if (!body || body == state.mid.Get() || body != E::ComponentMaterial(dress, 0)) {
            Fail("hurt flash missed body or Maid");
            return;
        }
        state.step = Step::Restore;
        return;
    case Step::Restore: {
        if (peer.IsHurtFlashing()) return;
        ue_wrap::FLinearColor restored{};
        if (!body || body != state.mid.Get() || body != E::PuppetBodyMaterial(actor, false, 0) ||
            !E::GetVectorParameterValue(body, L"color", restored) ||
            E::ComponentMaterial(dress, 0) != state.cloth.Get() || E::PuppetBodyMaterial(actor, true, 1) != state.face.Get()) {
            Fail("flash did not restore Gamer, dress and face");
            return;
        }
        if (!MatchingGamer(actor, restored)) return;
        Tell(Word::Go, 1, 2);
        state.step = Step::Remove;
        return;
    }
    case Step::Remove:
        if (peer.AppliedSkin() != kGamer) return;
        if (dress || !body || body != state.mid.Get()) Fail("removal retained Maid or replaced Gamer");
        else Pass("Gamer RGB and ear glow verified, Maid followed, flashed, restored and detached");
        return;
    default: return;
    }
}

void OutfitReset() {
    if (!state.original.empty()) local_body::RequestSkin(state.original);
    skin_outfit::SetRepairFault(skin_outfit::RepairFault::None);
    E::SetHurtFlashDrillFault(nullptr, E::HurtFlashFault::None);
    state = State{};
}

}  // namespace coop::dev::ragdoll_body_drill::detail
