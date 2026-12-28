// src/coop/dev/entity_probe_detail.h -- IMPLEMENTATION-PRIVATE (src tree, not include/): what the entity_probe files share -- the
// includes, the types and the state every arm reads, and each function another file calls. Game thread.

#pragma once

#include "coop/interactables/atv_spawn_ask.h"
#include "coop/dev/entity_probe.h"
#include "coop/config/config.h"
#include "coop/element/element.h"
#include "coop/element/registry.h"
#include "atv_seat.h"
#include "coop/dev/director/aim_fan.h"
#include "coop/dev/director/aimed_grab.h"
#include "coop/props/prop_drive_stream.h"
#include "coop/interactables/atv_sync.h"
#include "coop/interactables/interactable_sync.h"
#include "coop/dev/director/director.h"
#include "drive_drill_verbs.h"
#include "coop/dev/drill_hand.h"
#include "ue_wrap/actors/miner.h"
#include "ue_wrap/devices/power_control.h"
#include "coop/dev/event_trigger.h"
#include "coop/player/hand_item.h"
#include "coop/interactables/grime_judge.h"
#include "coop/config/config_registry.h"
#include "coop/player/skin_registry.h"
#include "coop/session/player_handshake.h"
#include "coop/props/bucket_pour.h"
#include "coop/props/bucket_sync.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"
#include "coop/props/photo_sync.h"
#include "coop/session/teleport_client.h"
#include "coop/world/world_actor_sync.h"
#include "harness/screenshot.h"
#include "ue_wrap/core/call.h"
#include "ue_wrap/core/class_resolve.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/types.h"
#include "ue_wrap/engine/engine.h"
#include "ue_wrap/engine/engine_attach.h"
#include "ue_wrap/engine/hit_result.h"
#include "coop/props/wire_sync.h"
#include "coop/props/joint_sync.h"
#include "coop/props/arir_gun_sync.h"
#include "ue_wrap/core/sdk_profile_names.h"
#include "ue_wrap/engine/engine_mainplayer.h"
#include "ue_wrap/engine/engine_physics.h"
#include "ue_wrap/engine/engine_component.h"
#include "ue_wrap/actors/bucket.h"
#include "ue_wrap/actors/vitals.h"
#include "ue_wrap/actors/prop_use.h"
#include "ue_wrap/devices/serverbox.h"
#include "ue_wrap/actors/prop_fire.h"
#include "ue_wrap/engine/engine_physics.h"
#include "ue_wrap/actors/ground_hose.h"
#include "ue_wrap/core/asset_load.h"
#include "ue_wrap/devices/appliance.h"
#include "ue_wrap/devices/atv.h"
#include "ue_wrap/devices/cremator.h"
#include "ue_wrap/devices/laptop.h"
#include "ue_wrap/devices/security_camera.h"
#include "ue_wrap/core/fname_utils.h"
#include "ue_wrap/core/trace.h"
#include "ue_wrap/core/object_path.h"
#include "ue_wrap/core/ftext_utils.h"
#include "ue_wrap/core/field_io.h"
#include "ue_wrap/core/script_fingerprint.h"
#include "ue_wrap/actors/floppy_disc.h"
#include "ue_wrap/core/field_io.h"
#include "ue_wrap/devices/window_canvas.h"
#include "coop/interactables/window_draw_stream.h"
#include "ue_wrap/core/object_index.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/facts/function_row.h"
#include "coop/dev/spawn_npc.h"
#include "ue_wrap/actors/save_record.h"
#include "ue_wrap/actors/photo_store.h"
#include "ue_wrap/devices/grime.h"
#include "ue_wrap/actors/prop.h"
#include "ue_wrap/actors/swinger.h"
#include "ue_wrap/actors/spawner_stamp.h"
#include "ue_wrap/engine/data_table.h"
#include "ue_wrap/engine/engine_pawn.h"
#include "ue_wrap/world/world_instances.h"
#include "coop/props/craft_sync.h"
#include "coop/props/detector_sync.h"
#include "coop/props/flame_sync.h"
#include "coop/world/explosion_sync.h"
#include "coop/voice/repeater_voice.h"
#include "coop/dev/nail_act.h"
#include "ue_wrap/world/economy.h"
#include "ue_wrap/world/world_singleton.h"
#include "coop/world/event_fire_sync.h"
#include <windows.h>
#include <cmath>
#include <cstdint>
#include <algorithm>
#include <cstdio>
#include <atomic>
#include <cstring>
#include <cwchar>
#include <functional>
#include <map>
#include <memory>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace coop::dev::entity_probe::detail {

namespace R = ue_wrap::reflection;
namespace E = ue_wrap::engine;
namespace CR = ue_wrap::class_resolve;
constexpr const wchar_t* kClasses[] = {
    L"npc_ariral_pigBeater_C", L"npc_ariral_shooter_C", L"arirSlapper_C",  L"npc_arirFollower_C", L"antibreather_C",
    L"antibreather_angry_C",   L"tentacleBall_C",       L"kavotia_C",      L"igetis_C",           L"fossilhound_C",
    L"grayTest_C",             L"grayboar_C",           L"grayboar_overcharged_C", L"firetank_C",  L"geomOcta_C",
    L"theEvil_C",              L"ufo_ballfo_C",         L"ufo_boofo_C",    L"ufo_joel_C",         L"ufo_pillfo_C",
    L"ufo_trifo_C",            L"jellyfish_C",          L"HoelUfo_C",      L"soltomiaCleaning_C", L"piramid2_C",
};
constexpr size_t kCount = sizeof(kClasses) / sizeof(kClasses[0]);
constexpr const wchar_t* kParts[] = {L"comp_emf_C", L"comp_photographic_C", L"comp_paranormal_C"};
bool Armed();
// The arm running now is `name`: VOTVCOOP_ENTITY_PROBE itself, or the current arm of a list (`soap,flame`).
bool ArmIs(const char* name);
// An arm's end: alone, the `[ENTITY] done` line; in a list, the host's word that the next arm starts (entity_probe.cpp).
void ArmDone();
bool Anom();
const wchar_t* const* List();
size_t ListCount();
bool Lamps();
void* First(const wchar_t* cls);
int BoolOf(void* a, const wchar_t* name);
bool Press(void* a, void* me, uint8_t action = 0);
void LampsStep(bool host, uint64_t t);
bool ChurnMode();
void ChurnStep(bool host, uint64_t t);
bool DroneMode();
bool CallPlayer(void* a, const wchar_t* fn, void* player);
void DroneStep(bool host, uint64_t t);
bool PhotoMode();
void PhotoStep(bool host, uint64_t t);
bool PourMode();
void* NearestStain(const ue_wrap::FVector& at, float min);
void PourStep(bool host, uint64_t t);
bool AtvMode();
void AtvStep(bool host, uint64_t t);
bool GasMode();
void GasStep(bool host, uint64_t t);
bool PicMode();
void* PicNearest(const wchar_t* cls, void* ref);
bool PicPick(void* piece, const wchar_t* names, const wchar_t* texs, int i, std::wstring& picked);
std::wstring PicName(void* piece);
void PicStep(bool host, uint64_t t);
bool ZipMode();
void ZipStep(bool host, uint64_t t);
bool GrimeMode();
void GrimeStep(bool host, uint64_t t);
bool RugMode();
std::wstring GmName(void* piece, const wchar_t* names, int i);
void* RugSpawn(const wchar_t* cls, const ue_wrap::FVector& at, const std::wstring& sticker);
std::wstring RugList(const wchar_t* cls, const wchar_t* field, bool fstr);
void RugStep(bool host, uint64_t t);
bool AtvSoundMode();
void AtvSoundStep(bool host, uint64_t t);
bool FillMode();
void FillStep(coop::net::Session& session, bool host, uint64_t t);
bool MopMode();
void MopStep(bool host, uint64_t t);
bool BombMode();
void BombStep(bool host, uint64_t t);
bool SkinMsgMode();
void SkinMsgStep(coop::net::Session& session, bool host, uint64_t t);
bool FogMode();
void FogStep(bool host, uint64_t t);
bool FridgeMode();
void FridgeStep(bool host, uint64_t t);
bool CamWatchMode();
void CamWatchStep(coop::net::Session& session, bool host, uint64_t t);
bool SndPathMode();
void SndPathStep(bool host, uint64_t t);
bool CamAimMode();
void CamAimStep(bool host, uint64_t t);
bool UiDumpMode();
void UiDumpStep(bool host, uint64_t t);
bool BagPileMode();
void BagPileStep(bool host, uint64_t t);
bool DiscListMode();
void DiscListStep(bool host, uint64_t t);
bool CamScreenMode();
void CamScreenStep(bool host, uint64_t t);
bool BagSelectMode();
void BagSelectStep(coop::net::Session& session, bool host, uint64_t t);
bool QuitGameMode();
void QuitGameStep(bool host, uint64_t t);
bool PgunMode();
void PgunStep(bool host, uint64_t t);
bool GunMode();
void GunStep(bool host, uint64_t t);
bool FlameMode();
void FlameStep(bool host, uint64_t t);
bool ChiveMode();
void ChiveStep(bool host, uint64_t t);
bool VendMode();
void VendStep(coop::net::Session& session, bool host, uint64_t t);
bool MbloodMode();
void MbloodStep(bool host, uint64_t t);
bool KcamMode();
void KcamStep(bool host, uint64_t t);
bool KrepMode();
inline std::atomic<uint32_t> g_krepTasks{0}, g_krepMoves{0}, g_krepDone{0};
template <typename T>
T KrepField(void* o, const wchar_t* name) {
    const int32_t off = o ? R::FindPropertyOffset(R::ClassOf(o), name) : -1;
    T v{};
    if (off >= 0) std::memcpy(&v, static_cast<char*>(o) + off, sizeof(T));
    return v;
}
int32_t KrepArrayNum(void* o, const wchar_t* name);
void KrepLog(const char* what, void* o);
void KrepStep(coop::net::Session& session, bool host, uint64_t t);
bool CraftMode();
void CraftStep(bool host, uint64_t t);
bool HoseFaucetMode();
void HoseFaucetStep(bool host, uint64_t t);
bool SkeleMode();
void SkeleStep(coop::net::Session& session, bool host, uint64_t t);
bool SoapMode();
void SoapStep(bool host, uint64_t t);
bool XmasMode();
void XmasStep(bool host, uint64_t t);
bool ChipCueMode();
void ChipCueStep(bool host, uint64_t t);
bool Catalog();
void DumpTable(const wchar_t* name);
bool Scrap();
bool Four();
bool Real();
bool RunOn(const wchar_t* cls, const wchar_t* fn);
void RealStep(uint64_t t);
inline uint64_t g_startAt = 0, g_nextLog = 0;
inline size_t g_next = 0;
inline void* g_spawned = nullptr;
inline uint64_t g_spawnedAt = 0;
size_t LiveCount(const wchar_t* cls);
void* Field(void* obj, const wchar_t* name);
void Drive();
void Census(bool host, uint64_t t);
void* First(const wchar_t* cls);
bool SetBool(void* obj, const wchar_t* name, bool v);
bool SetFloat(void* obj, const wchar_t* name, float v);
void* SpawnStamped(const wchar_t* name, const ue_wrap::FVector& at);
bool WireMode();
void* WireNearest(const wchar_t* cls, const ue_wrap::FVector& at, int skip = 0);
void* WireDraw(void* a, void* b);
bool WireLit(void* bulb);
void WireStep(coop::net::Session& session, bool host, uint64_t t);
bool JointMode();
void JointStep(coop::net::Session& session, bool host, uint64_t t);
bool SpawnsMode();
void SpawnsStep(coop::net::Session& session, bool host, uint64_t t);
bool ArirMode();
void ArirStep(coop::net::Session& session, bool host, uint64_t t);
bool Batch3Mode();
void Batch3Step(coop::net::Session& session, bool host, uint64_t t);
bool Batch4Mode();
void Batch4Step(coop::net::Session& session, bool host, uint64_t t);
bool Batch5Mode();
void Batch5Step(coop::net::Session& session, bool host, uint64_t t);
bool Batch6Mode();
void Batch6Step(coop::net::Session& session, bool host, uint64_t t);
bool PartsMode();
void PartsStep(coop::net::Session& session, bool host, uint64_t t);
bool RitualMode();
void RitualStep(coop::net::Session& session, bool host, uint64_t t);
bool CarryFillMode();
void CarryFillStep(coop::net::Session& session, bool host, uint64_t t);
// VOTVCOOP_ENTITY_PROBE=circuit: every logic part and every display part on a host battery. HOST 40 s: a battery, the
// seventeen logic parts each with a bulb beside it, and the six display parts, 3 m before it; every client beside them;
// 45 s: a wire from the battery to each logic part and each display part, and from each logic part to its bulb. Every
// peer, each 2 s from 50 s (`[CIRCUIT]`): which of the seventeen bulbs and six display parts it shows on (1) or off (0),
// in the one order, so the host's line and each client's line compare character by character.
constexpr const wchar_t* kCircuitLogic[] = {L"capacitor", L"delay", L"delayInit", L"delayInv", L"flipflop", L"gateAnd",
                                            L"gateOr", L"not", L"reader", L"route", L"sequence", L"wireless", L"binary",
                                            L"switch", L"pulsar", L"pendulum", L"laserReceiver"};
constexpr const wchar_t* kCircuitShow[] = {L"pixel", L"polarized", L"polarizedRef", L"piezo", L"laser", L"laserSensor"};
constexpr int kCircuitLogicN = 17, kCircuitShowN = 6;
std::wstring CircuitClass(const wchar_t* part);
bool CircuitMode();
void CircuitStep(coop::net::Session& session, bool host, uint64_t t);
void* GlueFrozen(const wchar_t* cls, const ue_wrap::FVector& at);
bool GlueMode();
void GlueStep(bool host, uint64_t t);
bool StrutMode();
void StrutStep(bool host, uint64_t t);
bool SparkMode();
void SparkStep(bool host, uint64_t t);
bool PropGunMode();
void PropGunStep(bool host, uint64_t t);
bool BoomMode();
void BoomStep(coop::net::Session& session, bool host, uint64_t t);
bool SwitchMode();
void SwitchStep(coop::net::Session& session, bool host, uint64_t t);
bool ToolsMode();
int ToolsNear(const wchar_t* sub, const ue_wrap::FVector& at);
void ToolsStep(coop::net::Session& session, bool host, uint64_t t);
bool FishMode();
void FishStep(coop::net::Session& session, bool host, uint64_t t);
bool PooMode();
void PooStep(coop::net::Session& session, bool host, uint64_t t);
bool UsedOnMode();
void UsedOnStep(coop::net::Session& session, bool host, uint64_t t);
bool HostActMode();
void HostActStep(coop::net::Session& session, bool host, uint64_t t);
bool LeftoverMode();
void LeftoverStep(coop::net::Session& session, bool host, uint64_t t);
bool CompostMode();
void CompostStep(coop::net::Session& session, bool host, uint64_t t);
bool GroupAMode();
int GroupACount(const wchar_t* cls, const ue_wrap::FVector& at);
void GroupAStep(coop::net::Session& session, bool host, uint64_t t);
bool GroupBMode();
void GroupBStep(coop::net::Session& session, bool host, uint64_t t);
bool GroupCMode();
void GroupCStep(coop::net::Session& session, bool host, uint64_t t);
bool GroupDMode();
void GroupDStep(coop::net::Session& session, bool host, uint64_t t);
bool GroupEMode();
void GroupEStep(coop::net::Session& session, bool host, uint64_t t);
bool GroupFMode();
void GroupFStep(coop::net::Session& session, bool host, uint64_t t);
bool GroupGMode();
void GroupGStep(coop::net::Session& session, bool host, uint64_t t);
bool GroupRMode();
void GroupRStep(coop::net::Session& session, bool host, uint64_t t);
bool GroupKMode();
void GroupKStep(coop::net::Session& session, bool host, uint64_t t);
bool GroupVMode();
void GroupVStep(coop::net::Session& session, bool host, uint64_t t);
bool GroupXMode();
void GroupXStep(coop::net::Session& session, bool host, uint64_t t);
bool GroupNMode();
void GroupNStep(coop::net::Session& session, bool host, uint64_t t);
bool GroupWMode();
void GroupWStep(coop::net::Session& session, bool host, uint64_t t);
bool GroupYMode();
void GroupYStep(coop::net::Session& session, bool host, uint64_t t);
bool GroupZMode();
void GroupZStep(coop::net::Session& session, bool host, uint64_t t);
bool GroupQMode();
std::wstring RowOfClass(const wchar_t* cls);
void GroupQStep(coop::net::Session& session, bool host, uint64_t t);
bool GroupJMode();
void GroupJStep(coop::net::Session& session, bool host, uint64_t t);
bool SeatsMode();
void SeatsStep(coop::net::Session& session, bool host, uint64_t t);
bool PhysgunMode();
void PhysgunStep(coop::net::Session& session, bool host, uint64_t t);
bool Births2Mode();
void Births2Step(coop::net::Session& session, bool host, uint64_t t);
bool StatesMode();
void StatesStep(coop::net::Session& session, bool host, uint64_t t);
bool Tools2Mode();
void* Tools2NearestOf(const wchar_t* cls, const ue_wrap::FVector& at, float within);
void Tools2Step(coop::net::Session& session, bool host, uint64_t t);
bool BowlsMode();
void BowlsStep(coop::net::Session& session, bool host, uint64_t t);
bool MiscMode();
void MiscStep(coop::net::Session& session, bool host, uint64_t t);
bool GunsMode();
void GunsStep(coop::net::Session& session, bool host, uint64_t t);
bool StarsMode();
void StarsStep(coop::net::Session& session, bool host, uint64_t t);
bool RemoteMode();
void RemoteStep(coop::net::Session& session, bool host, uint64_t t);
bool ShotgunsMode();
void ShotgunsStep(coop::net::Session& session, bool host, uint64_t t);
bool SonicMode();
void SonicStep(coop::net::Session& session, bool host, uint64_t t);
bool DiscsMode();
void DiscsStep(coop::net::Session& session, bool host, uint64_t t);
bool DartMode();
void DartStep(coop::net::Session& session, bool host, uint64_t t);
bool EvilErieMode();
void EvilErieStep(coop::net::Session& session, bool host, uint64_t t);
bool BunnyMode();
void BunnyStep(coop::net::Session& session, bool host, uint64_t t);
bool SpawnersMode();
void SpawnersStep(bool host, uint64_t t);
bool BuildAskMode();
bool BaskCall(void* obj, const wchar_t* fn, const std::function<void(ue_wrap::ParamFrame&)>& set = {});
template <class T>
bool BaskWrite(void* obj, const wchar_t* name, const T& v) {
    const int32_t off = obj ? R::FindPropertyOffset(R::ClassOf(obj), name) : -1;
    if (off < 0) return false;
    std::memcpy(static_cast<uint8_t*>(obj) + off, &v, sizeof(v));
    return true;
}
void BuildAskStep(coop::net::Session& session, bool host, uint64_t t);
bool OmegaHoldMode();
void OmegaHoldStep(coop::net::Session& session, bool host, uint64_t t);
bool ErieMode();
void ErieStep(coop::net::Session& session, bool host, uint64_t t);
bool PlankMode();
void PlankStep(coop::net::Session& session, bool host, uint64_t t);
bool PaperMode();
void PaperStep(coop::net::Session& session, bool host, uint64_t t);
bool DollMode();
void DollStep(coop::net::Session& session, bool host, uint64_t t);
bool HalloweenMode();
void HalloweenStep(coop::net::Session& session, bool host, uint64_t t);
bool PrankMode();
void PrankStep(bool host, uint64_t t);
bool EasterMode();
void EasterStep(coop::net::Session& session, bool host, uint64_t t);
bool ChurchMode();
void ChurchStep(bool host, uint64_t t);
bool ApparMode();
void ApparStep(bool host, uint64_t t);
bool HuntMode();
void HuntStep(coop::net::Session& session, bool host, uint64_t t);
bool KrampusHitMode();
void KrampusHitStep(coop::net::Session& session, bool host, uint64_t t);
bool WispVarMode();
void WispVarStep(coop::net::Session& session, bool host, uint64_t t);
bool HillRollMode();
void HillRollStep(coop::net::Session& session, bool host, uint64_t t);
bool ZSwingMode();
void ZSwingStep(coop::net::Session& session, bool host, uint64_t t);
bool RufusMode();
bool KrampusFireMode();
void KrampusFireStep(coop::net::Session& session, bool host, uint64_t t);
bool KrampusTreeMode();
void KrampusTreeStep(coop::net::Session& session, bool host, uint64_t t);
bool WispZapMode();
bool FakeLmaosMode();
void FakeLmaosStep(coop::net::Session& session, bool host, uint64_t t);
bool SnowmanMode();
void SnowmanStep(coop::net::Session& session, bool host, uint64_t t);
bool ArirShipMode();
void ArirShipStep(coop::net::Session& session, bool host, uint64_t t);
bool DeerHuntMode();
void DeerHuntStep(coop::net::Session& session, bool host, uint64_t t);
bool FleshRainMode();
void FleshRainStep(coop::net::Session& session, bool host, uint64_t t);
bool XmasGiftsMode();
bool MadnessMode();
void MadnessStep(coop::net::Session& session, bool host, uint64_t t);
bool Hunt5Mode();   // entity_probe_33.cpp
void Hunt5Step(coop::net::Session& session, bool host, uint64_t t);
bool NisseMode();   // entity_probe_34.cpp
void NisseStep(coop::net::Session& session, bool host, uint64_t t);
bool P5Mode();      // entity_probe_35.cpp
void P5Step(coop::net::Session& session, bool host, uint64_t t);
bool GapsMode();    // entity_probe_36.cpp
bool OpenMode();    // entity_probe_37.cpp
bool PartialsMode();    // entity_probe_38.cpp
bool AuditLeftMode();   // entity_probe_39.cpp
void AuditLeftStep(coop::net::Session& session, bool host, uint64_t t);
bool SharedMode();      // entity_probe_40.cpp
void SharedStep(coop::net::Session& session, bool host, uint64_t t);
void PartialsStep(coop::net::Session& session, bool host, uint64_t t);
void OpenStep(coop::net::Session& session, bool host, uint64_t t);
void GapsStep(coop::net::Session& session, bool host, uint64_t t);
void XmasGiftsStep(coop::net::Session& session, bool host, uint64_t t);
void WispZapStep(coop::net::Session& session, bool host, uint64_t t);
bool BirchGazeMode();
bool BirchKillMode();
void BirchGazeStep(coop::net::Session& session, bool host, uint64_t t);
bool RufusGrabMode();
void RufusGrabStep(coop::net::Session& session, bool host, uint64_t t);
void RufusStep(coop::net::Session& session, bool host, uint64_t t);
bool LakeGlowMode();
void LakeGlowStep(coop::net::Session& session, bool host, uint64_t t);
bool LockerHeadMode();
void LockerHeadStep(coop::net::Session& session, bool host, uint64_t t);
bool BedFireMode();
void BedFireStep(coop::net::Session& session, bool host, uint64_t t);
bool SleepEvMode();
void SleepEvStep(coop::net::Session& session, bool host, uint64_t t);
void SleepEvLate(coop::net::Session& session, bool host, bool slot1, uint64_t t, const ue_wrap::FVector& at);
bool FurfurMode();
void FurfurStep(coop::net::Session& session, bool host, uint64_t t);
bool SnowRollMode();
void SnowRollStep(coop::net::Session& session, bool host, uint64_t t);
bool NestFeedMode();
void NestFeedStep(coop::net::Session& session, bool host, uint64_t t);
bool SkullzoneMode();
void SkullzoneStep(coop::net::Session& session, bool host, uint64_t t);
bool FurfurHauntMode();
bool BunnyHitMode();
bool NestHuntMode();
void NestHuntStep(coop::net::Session& session, bool host, uint64_t t);
void BunnyHitStep(coop::net::Session& session, bool host, uint64_t t);
void FurfurHauntStep(coop::net::Session& session, bool host, uint64_t t);
bool ChargeMode();
void ChargeStep(coop::net::Session& session, bool host, uint64_t t);
bool SprayMode();
void SprayStep(bool host, uint64_t t);
bool RakeMode();
void RakeStep(bool host, uint64_t t);
bool FeedMode();
void* FeedObj(void* o, const wchar_t* n);
int FeedFlag(void* o, const wchar_t* n);
std::wstring FeedMontage(void* follower);
void FeedStep(bool host, uint64_t t);
bool FeedStayMode();
bool DeadTargetMode();
bool BadSunDeathMode();
bool BagRealMode();
void BagRealStep(coop::net::Session& session, bool host, uint64_t t);
bool SuperPhysMode();
void SuperPhysStep(coop::net::Session& session, bool host, uint64_t t);
bool RockThrowMode();
void RockThrowStep(coop::net::Session& session, bool host, uint64_t t);
bool DetectMode();
void DetectStep(coop::net::Session& session, bool host, uint64_t t);
bool PinnedMode();
void PinnedStep(coop::net::Session& session, bool host, uint64_t t);
bool NailHeldMode();
void NailHeldStep(coop::net::Session& session, bool host, uint64_t t);
bool ParkRestMode();
bool PileFallMode();
bool PileWatchMode();
bool WalkPushMode();
bool ContendMode();
bool ListMode();
bool ThrowLandMode();
bool LiftItemsMode();
void LiftItemsStep(coop::net::Session& session, bool host, uint64_t t);
void ThrowLandStep(coop::net::Session& session, bool host, uint64_t t);
void ContendStep(coop::net::Session& session, bool host, uint64_t t);
void WalkPushStep(coop::net::Session& session, bool host, uint64_t t);
bool StackGrabMode();
void StackGrabStep(coop::net::Session& session, bool host, uint64_t t);
bool CrateShakeMode();
bool CamTurnMode();
bool ActSoundMode();
void ActSoundStep(coop::net::Session& session, bool host, uint64_t t);
bool AtvLookMode();
void AtvLookStep(bool host, uint64_t t);
void CamTurnStep(coop::net::Session& session, bool host, uint64_t t);
// HOST: the light breaker on from 20 s, which powers the base PC. CLIENT: from 40 s the walk to the PC and its enter on page
// `tab`: 0 under way, 1 in, -1 refused. In entity_probe_breaker.cpp.
void PowerThePc(void* me, uint64_t t);
int EnterPcOn(coop::net::Session& session, void* me, uint64_t t, int tab);
bool ParkedMode();
void ParkedStep(coop::net::Session& session, bool host, uint64_t t);
bool BreakerMode();
void BreakerStep(coop::net::Session& session, bool host, uint64_t t);
bool NailHammerMode();
void NailHammerStep(coop::net::Session& session, bool host, uint64_t t);
bool CamNameMode();
void CamNameStep(coop::net::Session& session, bool host, uint64_t t);
bool AtvWashMode();
void AtvWashStep(coop::net::Session& session, bool host, uint64_t t);
float AwFloat(void* o, const wchar_t* name);
bool AwSees(void* me, const ue_wrap::FVector& eye, const ue_wrap::FVector& targetAt, void* target, std::wstring* what);
bool AwHand(void* me, const wchar_t* fn);
bool SurfWashMode();
void SurfWashStep(coop::net::Session& session, bool host, uint64_t t);
bool CreepMode();
void CreepStep(coop::net::Session& session, bool host, uint64_t t);
bool NailGroundMode();
void NailGroundStep(coop::net::Session& session, bool host, uint64_t t);
void CrateShakeStep(coop::net::Session& session, bool host, uint64_t t);
void PileWatchStep(coop::net::Session& session, bool host, uint64_t t);
void PileFallStep(coop::net::Session& session, bool host, uint64_t t);
void ParkRestStep(coop::net::Session& session, bool host, uint64_t t);
bool AtmMode();
void AtmStep(coop::net::Session& session, bool host, uint64_t t);
bool AwardMode();
void AwardStep(coop::net::Session& session, bool host, uint64_t t);
void BadSunDeathStep(coop::net::Session& session, bool host, uint64_t t);
void DeadTargetStep(coop::net::Session& session, bool host, uint64_t t);
void FeedStayStep(coop::net::Session& session, bool host, uint64_t t);
bool ForkMode();
void ForkStep(bool host, uint64_t t);
bool PosterPutMode();
void PosterPutStep(bool host, uint64_t t);
bool KfixMode();
void KfixStep(bool host, uint64_t t);
bool FogEyesMode();
void FogEyesStep(bool host, uint64_t t);
bool SkerfMode();
void SkerfStep(bool host, uint64_t t);
bool SrvAlertMode();
void SrvAlertStep(bool host, uint64_t t);
bool RadarModMode();
void RadarModStep(coop::net::Session& session, bool host, uint64_t t);
void** ProbeRef(void* o, const wchar_t* n);   // entity_probe_18.cpp
void ScrapStep(coop::net::Session& session, bool host, uint64_t t);
void FourStep(coop::net::Session& session, bool host, uint64_t t);
void HostStep(uint64_t now, uint64_t t);

}  // namespace coop::dev::entity_probe::detail
