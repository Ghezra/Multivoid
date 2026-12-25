// coop/world/spawn_authority.cpp -- see the header. The rows rest on these bytecode facts: the
// mushroom master arms one looping spawn timer at begin-play, and its spawn mints spawner children
// with a lifespan, so refused children are reaped by the engine independently of the refused event;
// the mushroom spawner's own looping timer materialises the food cap and self-destroys, and with
// spawn refused the lifespan reaps it; the yellow-wisp ticker spawns at a navmesh random-walk point,
// not around the player, and its product is host-mirrored, so the client must not run its own
// spawner; the sky-wisp ticker spawns the sky wisps at absolute map coordinates, so the host rolls
// and clients mirror through the birth catch and the variant allowlist; the roach master's
// summon and its three looping timer entries fire independently of its tick. The tick rows: the
// fossilhound ticker rolls in its tick, so refusing it stops the roll, and the product is host-mirrored
// (the insomniac's is each player's own, run on every peer: sdk_profile_names, kNpcAllowlist). The roach
// master's tick drives roach movement, the food-eat mutation and crush traces, which a client running
// it would diverge, so it and its summoner are refused while the roach sync drives the client
// population. The jellyfish path's spawn makes seven fish inside its graph, and the host's are
// mirrored through the spawn catch, so a client's own, its 18:00 roll's, is refused.

#include "coop/world/spawn_authority.h"

#include "coop/creatures/erie_sync.h"
#include "coop/world/world_actor_sync.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/net/session.h"
#include "coop/world/world_actor_sync.h"  // a mirrors-only row: whether the actor is a mirror
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/facts/function_row.h"

#include <atomic>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <string>

namespace coop::spawn_authority {
namespace {

namespace SG = ue_wrap::script_gate;

std::atomic<coop::net::Session*> g_session{nullptr};

// The facts rows: the body a client must not run, named by its class and its function. The function
// is spelled as the live header dump spells it; names compare without case.
UE_FACT_FN(kRowSpawnMushroomMaster, "spawn_authority", L"mushroomMaster_C", L"Spawn", Declared);
UE_FACT_FN(kRowSpawnMushroomSpawner, "spawn_authority", L"mushroomSpawner_C", L"Spawn", Declared);
UE_FACT_FN(kRowReceiveTickTickerYellowWispSpawner, "spawn_authority", L"ticker_yellowWispSpawner_C",
           L"ReceiveTick", Declared);
UE_FACT_FN(kRowReceiveTickTickerWispSpawner, "spawn_authority", L"ticker_wispSpawner_C", L"ReceiveTick",
           Declared);
UE_FACT_FN(kRowReceiveTickTickerEgSpawner, "spawn_authority", L"ticker_egSpawner_C", L"ReceiveTick", Declared);
UE_FACT_FN(kRowSpawnJellyfishPath, "spawn_authority", L"jellyfishPath_C", L"spawn", Declared);
UE_FACT_FN(kRowSummonRoachCockroachMaster, "spawn_authority", L"cockroachMaster_C", L"summonRoach", Declared);
UE_FACT_FN(kRowAddRoachTimerCockroachMaster, "spawn_authority", L"cockroachMaster_C", L"addRoachTimer",
           Declared);
UE_FACT_FN(kRowSpawnNestTimerCockroachMaster, "spawn_authority", L"cockroachMaster_C", L"spawnNestTimer",
           Declared);
UE_FACT_FN(kRowCustomEventCockroachMaster, "spawn_authority", L"cockroachMaster_C", L"CustomEvent", Declared);
UE_FACT_FN(kRowReceiveTickTickerFossilhoundSpawner, "spawn_authority", L"ticker_fossilhoundSpawner_C",
           L"ReceiveTick", Declared);
UE_FACT_FN(kRowReceiveTickCockroachMaster, "spawn_authority", L"cockroachMaster_C", L"ReceiveTick", Declared);
UE_FACT_FN(kRowReceiveTickTickerRoachSummoner, "spawn_authority", L"ticker_roachSummoner_C", L"ReceiveTick",
           Declared);
UE_FACT_FN(kRowReceiveBeginPlayVentCrawler, "spawn_authority", L"ventCrawler_C", L"ReceiveBeginPlay", Declared);
UE_FACT_FN(kRowBoxBeginOverlapVentCrawler, "spawn_authority", L"ventCrawler_C",
           L"BndEvt__ventCrawler_Box_K2Node_ComponentBoundEvent_0_ComponentBeginOverlapSignature__DelegateSignature",
           Declared);
UE_FACT_FN(kRowReceiveBeginPlayGrayTest, "spawn_authority", L"grayTest_C", L"ReceiveBeginPlay", Declared);
UE_FACT_FN(kRowSphereBeginOverlapGrayTest, "spawn_authority", L"grayTest_C",
           L"BndEvt__grayTest_Sphere_K2Node_ComponentBoundEvent_0_ComponentBeginOverlapSignature__DelegateSignature",
           Declared);
UE_FACT_FN(kRowDeacCamsGrayTest, "spawn_authority", L"grayTest_C", L"deacCams", Declared);
UE_FACT_FN(kRowDisableCamsGrayTest, "spawn_authority", L"grayTest_C", L"disableCams", Declared);
UE_FACT_FN(kRowReceiveBeginPlayEg, "spawn_authority", L"eg_C", L"ReceiveBeginPlay", Declared);
UE_FACT_FN(kRowReceiveTickEg, "spawn_authority", L"eg_C", L"ReceiveTick", Declared);
UE_FACT_FN(kRowOnLandedEg, "spawn_authority", L"eg_C", L"OnLanded", Declared);
UE_FACT_FN(kRowRetrieveEg, "spawn_authority", L"eg_C", L"retrieve", Declared);
UE_FACT_FN(kRowReceiveBeginPlayTentacleBall, "spawn_authority", L"tentacleBall_C", L"ReceiveBeginPlay",
           Declared);
UE_FACT_FN(kRowReceiveTickTentacleBall, "spawn_authority", L"tentacleBall_C", L"ReceiveTick", Declared);
UE_FACT_FN(kRowMoveTentacleBall, "spawn_authority", L"tentacleBall_C", L"move", Declared);
UE_FACT_FN(kRowSphereHitTentacleBall, "spawn_authority", L"tentacleBall_C",
           L"BndEvt__tentacleBall_Sphere_K2Node_ComponentBoundEvent_0_ComponentHitSignature__DelegateSignature",
           Declared);
UE_FACT_FN(kRowReceiveBeginPlayKavotia, "spawn_authority", L"kavotia_C", L"ReceiveBeginPlay", Declared);
UE_FACT_FN(kRowReceiveTickKavotia, "spawn_authority", L"kavotia_C", L"ReceiveTick", Declared);
UE_FACT_FN(kRowSenseKavotia, "spawn_authority", L"kavotia_C", L"Sense", Declared);
UE_FACT_FN(kRowRandChargeKavotia, "spawn_authority", L"kavotia_C", L"randCharge", Declared);
UE_FACT_FN(kRowChargeEndKavotia, "spawn_authority", L"kavotia_C", L"Timeline_0__FinishedFunc", Declared);
UE_FACT_FN(kRowReceiveBeginPlayIgetis, "spawn_authority", L"igetis_C", L"ReceiveBeginPlay", Declared);
UE_FACT_FN(kRowReceiveTickIgetis, "spawn_authority", L"igetis_C", L"ReceiveTick", Declared);
UE_FACT_FN(kRowSphereBeginOverlapIgetis, "spawn_authority", L"igetis_C",
           L"BndEvt__igetis_Sphere_K2Node_ComponentBoundEvent_0_ComponentBeginOverlapSignature__DelegateSignature",
           Declared);
UE_FACT_FN(kRowSphere1BeginOverlapIgetis, "spawn_authority", L"igetis_C",
           L"BndEvt__igetis_Sphere1_K2Node_ComponentBoundEvent_1_ComponentBeginOverlapSignature__DelegateSignature",
           Declared);
UE_FACT_FN(kRowThrowIgetis, "spawn_authority", L"igetis_C", L"throw", Declared);
UE_FACT_FN(kRowTryToDespawnNisse, "spawn_authority", L"tomtenisse_C", L"tryToDespawn", Declared);
UE_FACT_FN(kRowTimerOpenDoorsNisse, "spawn_authority", L"tomtenisse_C", L"timerOpenDoors", Declared);
UE_FACT_FN(kRowTimerVisionNisse, "spawn_authority", L"tomtenisse_C", L"timerVision", Declared);
UE_FACT_FN(kRowDoesntMoveNisse, "spawn_authority", L"tomtenisse_C", L"doesntMove", Declared);
UE_FACT_FN(kRowUpdateMoveNisse, "spawn_authority", L"tomtenisse_C", L"updateMove", Declared);
UE_FACT_FN(kRowFiretankDeploySpawnParts, "spawn_authority", L"firetankDeploy_C", L"spawnParts", Declared);
UE_FACT_FN(kRowFiretankTick, "spawn_authority", L"firetank_C", L"ReceiveTick", Declared);
UE_FACT_FN(kRowFiretankUpdate, "spawn_authority", L"firetank_C", L"Update", Declared);
UE_FACT_FN(kRowFiretankSenseUpdate, "spawn_authority", L"firetank_C", L"senseUpdate", Declared);
UE_FACT_FN(kRowFiretankFire, "spawn_authority", L"firetank_C", L"fire", Declared);
UE_FACT_FN(kRowFiretankActivate, "spawn_authority", L"firetank_C", L"Activate", Declared);
UE_FACT_FN(kRowFiretankMoveTo, "spawn_authority", L"firetank_C", L"moveTo", Declared);
UE_FACT_FN(kRowFiretankSeeBegin, "spawn_authority", L"firetank_C",
           L"BndEvt__testTank_seeZone_K2Node_ComponentBoundEvent_0_ComponentBeginOverlapSignature__DelegateSignature",
           Declared);
UE_FACT_FN(kRowFiretankSeeEnd, "spawn_authority", L"firetank_C",
           L"BndEvt__testTank_seeZone_K2Node_ComponentBoundEvent_2_ComponentEndOverlapSignature__DelegateSignature",
           Declared);
UE_FACT_FN(kRowFiretankCube, "spawn_authority", L"firetank_C",
           L"BndEvt__firetank_Cube_K2Node_ComponentBoundEvent_5_ComponentBeginOverlapSignature__DelegateSignature",
           Declared);
UE_FACT_FN(kRowFiretankCube1, "spawn_authority", L"firetank_C",
           L"BndEvt__testTank_Cube1_K2Node_ComponentBoundEvent_3_ComponentBeginOverlapSignature__DelegateSignature",
           Declared);
UE_FACT_FN(kRowFiretankBackoff, "spawn_authority", L"firetank_C",
           L"BndEvt__testTank_backoffCollide_K2Node_ComponentBoundEvent_1_ComponentHitSignature__DelegateSignature",
           Declared);
UE_FACT_FN(kRowSpawnUfoSuperFog, "spawn_authority", L"superFog_C", L"spawnUfo", Declared);
UE_FACT_FN(kRowBeginGrayEventController, "spawn_authority", L"grayEventController_C", L"begin", Declared);
UE_FACT_FN(kRowTurnedonGrayEventController, "spawn_authority", L"grayEventController_C", L"turnedon", Declared);
UE_FACT_FN(kRowSpawnGrayEventController, "spawn_authority", L"grayEventController_C", L"spawn", Declared);
UE_FACT_FN(kRowTriggerboxOverlapGrayEventController, "spawn_authority", L"grayEventController_C",
           L"BndEvt__grayEventController_triggerbox_K2Node_ComponentBoundEvent_0_ComponentBeginOverlapSignature__DelegateSignature",
           Declared);
UE_FACT_FN(kRowRunTriggerTentacleBallsFollower, "spawn_authority", L"tentacleBallsFollower_C", L"runTrigger",
           Declared);
UE_FACT_FN(kRowReceiveTickTentacleBallsFollower, "spawn_authority", L"tentacleBallsFollower_C", L"ReceiveTick",
           Declared);
UE_FACT_FN(kRowReceiveBeginPlaySuperEgger, "spawn_authority", L"superEgger_C", L"ReceiveBeginPlay", Declared);
UE_FACT_FN(kRowSpwnSuperEgger, "spawn_authority", L"superEgger_C", L"spwn", Declared);
UE_FACT_FN(kRowCustomEvent5Gamemode, "spawn_authority", L"mainGamemode_C", L"CustomEvent_5", Declared);
UE_FACT_FN(kRowReceiveTickTickerDeerSpawner, "spawn_authority", L"ticker_deerSpawner_C", L"ReceiveTick", Declared);
UE_FACT_FN(kRowReceiveTickTickerTreeSpawner, "spawn_authority", L"ticker_treeSpawner_C", L"ReceiveTick", Declared);
UE_FACT_FN(kRowReceiveTickTickerHexahiveSpawner, "spawn_authority", L"ticker_hexahiveSpawner_C", L"ReceiveTick",
           Declared);
UE_FACT_FN(kRowSpawnTickerBeehiveSpawner, "spawn_authority", L"ticker_beehiveSpawner_C", L"spawn", Declared);
UE_FACT_FN(kRowReceiveTickTickerMannequinSpawner, "spawn_authority", L"ticker_mannequinSpawner_C", L"ReceiveTick",
           Declared);
UE_FACT_FN(kRowSpawnBushTickerBushSpawning, "spawn_authority", L"ticker_bushSpawning_C", L"spawnBush", Declared);
UE_FACT_FN(kRowSphereHitMushroomSpore, "spawn_authority", L"mushroomSpore_C",
           L"BndEvt__mushroomSpore_Sphere_K2Node_ComponentBoundEvent_0_ComponentHitSignature__DelegateSignature",
           Declared);
UE_FACT_FN(kRowTrySpawnHerbOutsideChurch, "spawn_authority", L"outsideChurch_C", L"trySpawnHerb", Declared);
UE_FACT_FN(kRowFireLightningOutsideChurch, "spawn_authority", L"outsideChurch_C", L"fireLightningAtPlayer", Declared);
UE_FACT_FN(kRowReceiveTickBlackballSpawner, "spawn_authority", L"blackballSpawner_C", L"ReceiveTick", Declared);
UE_FACT_FN(kRowUfoBallGamemode, "spawn_authority", L"mainGamemode_C", L"ufo_ball", Declared);
UE_FACT_FN(kRowUfoBooGamemode, "spawn_authority", L"mainGamemode_C", L"ufo_boo", Declared);
UE_FACT_FN(kRowUfoPillGamemode, "spawn_authority", L"mainGamemode_C", L"ufo_pill", Declared);
UE_FACT_FN(kRowUfoJoelGamemode, "spawn_authority", L"mainGamemode_C", L"ufo_joel", Declared);
UE_FACT_FN(kRowUfoMidasGamemode, "spawn_authority", L"mainGamemode_C", L"ufo_midas", Declared);
UE_FACT_FN(kRowTickerBodyGamemode, "spawn_authority", L"mainGamemode_C", L"tickerBody", Declared);
UE_FACT_FN(kRowTickerFunguyGamemode, "spawn_authority", L"mainGamemode_C", L"tickerFunguy", Declared);
UE_FACT_FN(kRowGenImpostorPropsMaster, "spawn_authority", L"impostorPropsMaster_C", L"gen", Declared);
UE_FACT_FN(kRowMicrowaveWendSkull, "spawn_authority", L"prop_wendSkull_C", L"microwave", Declared);
UE_FACT_FN(kRowAttemptExplodePuffball, "spawn_authority", L"prop_puffballMature_C", L"attemptExplode", Declared);
UE_FACT_FN(kRowBeginPlayPuffBurst, "spawn_authority", L"puffballExplosion_C", L"ReceiveBeginPlay", Declared);
UE_FACT_FN(kRowBeginPlayLaser, "spawn_authority", L"doohickeyLazer_C", L"ReceiveBeginPlay", Declared);
UE_FACT_FN(kRowBeginPlayFireball, "spawn_authority", L"fireball_C", L"ReceiveBeginPlay", Declared);
UE_FACT_FN(kRowFireLasersAngryBunny, "spawn_authority", L"superHolyShitAngryBunny_C", L"fireLasers", Declared);
UE_FACT_FN(kRowSpawnTotemWendussy, "spawn_authority", L"wendussy_C", L"spawnTotem", Declared);
UE_FACT_FN(kRowDisappearWendussy, "spawn_authority", L"wendussy_C", L"disappear", Declared);
UE_FACT_FN(kRowReceiveTickBirchSpawner, "spawn_authority", L"birchSpawner_C", L"ReceiveTick", Declared);
UE_FACT_FN(kRowHittedWaspnest, "spawn_authority", L"prop_waspnest_C", L"hitted", Declared);
UE_FACT_FN(kRowBrokenBombBottle, "spawn_authority", L"prop_bombBottle_C", L"broken", Declared);
UE_FACT_FN(kRowTimerJumpFossCrys, "spawn_authority", L"prop_fossCrys_C", L"timerJump", Declared);
// The medium TV's spawner prop spawns its TV (one of two, at random) in its begin play and destroys itself: a client's copy made a
// second TV of its own beside the host's. The host's TV and the spawner's end both cross.
UE_FACT_FN(kRowBeginPlayTvSpawner, "spawn_authority", L"prop_tvSpawner_C", L"ReceiveBeginPlay", Declared);
// A goose's Rufus (an NPC mirror on a client) dies of a hard landing in its ImpactDamage: a mirror's own landing ended it on that
// client alone while the host's stood. Its death is the host's, and crosses as the NPC's destroy.
UE_FACT_FN(kRowImpactRufus, "spawn_authority", L"rufus_C", L"ImpactDamage", Declared);
// A dead deer's begin play loops a timer that, at night, mints a deer_ded_C far off: the host's crosses (an EX spawn source).
UE_FACT_FN(kRowBeginPlayDeadDeer, "spawn_authority", L"prop_deadDeer_C", L"ReceiveBeginPlay", Declared);
// A bird nest's tick lays its eggs and feathers; the host's are props that cross.
UE_FACT_FN(kRowGenEggBirdnest, "spawn_authority", L"prop_birdnest_C", L"genEgg", Declared);
// A dying dingus's song's end spawns its gibs and a blast and ends it: the host's cross.
UE_FACT_FN(kRowSongEndDingusDies, "spawn_authority", L"prop_dingusDies_C", L"BndEvt__prop_dingusDies_DUDUDUWU_DUWU_K2Node_ComponentBoundEvent_0_OnAudioFinished__DelegateSignature", Declared);
// A golden ingot's countdown ends in an Argg and its own end: the host's cross.
UE_FACT_FN(kRowTickGoldenIngot, "spawn_authority", L"prop_goldenIngot_C", L"ReceiveTick", Declared);
// The argy ritual's spawner checks its corner objects against player 0 and spawns prop_argy, destroying them: a client's
// tick spawned its own (coop/world/argy_spawner serves the host's the nearest player).
UE_FACT_FN(kRowTickArgySpawner, "spawn_authority", L"NewBlueprint11_C", L"ReceiveTick", Declared);
// A laser's damage timer (laserEmitter_C's `damaging`, armed at its begin play every damageDelay) calls addDamage on what
// its beam last held, on every copy; the host's copy's damage is the one, and a refused call never re-arms its timer. Only
// the wire laser's emitter deals any (damage 5 every 0.25 s); the laser test props' carry damage -1 and a delay of 0.
UE_FACT_FN(kRowDamagingLaser, "spawn_authority", L"laserEmitter_C", L"damaging", Declared);
// A Mimic's tick vanishes it against its machine's camera: a far client ended the one beside another player.
UE_FACT_FN(kRowTickImpostor, "spawn_authority", L"prop_impostor_C", L"ReceiveTick", Declared);
// The Erie plush's own life (its timers, its eating, its writing, its anger and its burst) is the host's copy's.
UE_FACT_FN(kRowTimerEriePlushCheese, "spawn_authority", L"prop_eriePlush_C", L"eatCheeseTimer", Declared);
UE_FACT_FN(kRowTimerEriePlushLone, "spawn_authority", L"prop_eriePlush_C", L"loneTimer", Declared);
UE_FACT_FN(kRowEatEriePlush, "spawn_authority", L"prop_eriePlush_C", L"eatCheese", Declared);
UE_FACT_FN(kRowHitEriePlush, "spawn_authority", L"prop_eriePlush_C", L"BndEvt__prop_eriePlush_StaticMesh_K2Node_ComponentBoundEvent_0_ComponentHitSignature__DelegateSignature", Declared);
UE_FACT_FN(kRowWriteEriePlush, "spawn_authority", L"prop_eriePlush_C", L"Write", Declared);
UE_FACT_FN(kRowAngerEriePlush, "spawn_authority", L"prop_eriePlush_C", L"anger", Declared);
UE_FACT_FN(kRowBurstEriePlush, "spawn_authority", L"prop_eriePlush_C", L"fuck", Declared);
// The Erie hook's hunt for cheese (its timers, its hops, its eating, its bite) is the host's copy's.
UE_FACT_FN(kRowTimerHookErie, "spawn_authority", L"prop_hook_erie_C", L"loneTimer", Declared);
UE_FACT_FN(kRowHopHookErie, "spawn_authority", L"prop_hook_erie_C", L"cheeseHop", Declared);
UE_FACT_FN(kRowEatHookErie, "spawn_authority", L"prop_hook_erie_C", L"eatCheeseClass", Declared);
UE_FACT_FN(kRowBiteHookErie, "spawn_authority", L"prop_hook_erie_C", L"hitHand", Declared);
// An Erie hold's begin play mints its Erie (alive, or dragged) and ends it: the host's cross (EX spawn sources).
UE_FACT_FN(kRowBeginPlayErieHold, "spawn_authority", L"prop_erieHold_C", L"ReceiveBeginPlay", Declared);
// An underground slither's begin play mints its gore slither and ends it: the host's crosses.
UE_FACT_FN(kRowBeginPlaySlither, "spawn_authority", L"prop_slitherUnderground_C", L"ReceiveBeginPlay", Declared);
// A Christmas tree's Krampus is the host's: each machine rolled its own (its gifts are asked of the host, nisse_sync).
UE_FACT_FN(kRowKrampusXmasTree, "spawn_authority", L"prop_xmastree_C", L"spawnKrampus", Declared);
// The skerfuro: the Kerfus possessor's roll picks a live Omega, and once no camera of its machine sees it, spawns the walking
// skerfuro and moves the Omega into the flesh room. A client's roll took its copy of the host's Omega, so its scare played
// there alone and the host's Omega never went (Ghezra/Multivoid issue 76): the roll is the host's.
UE_FACT_FN(kRowSkerfuroPossessor, "spawn_authority", L"kerfusPossessor_C", L"skerfuro", Declared);
// The world's own spawners whose rolls were each machine's: the slither field's Spawn (holes, buried slithers, a gore
// slither), the gray boars' night tick, the sugarcane's Spawn, the Furfur altar's burial tick, a fairy ring's attempt
// (it moves the ring and mints its mushrooms and its special) and the treehouse's two Ariral shooters. The host's
// cross: its props and buried items on their lanes, its creatures through the source-gated catch.
UE_FACT_FN(kRowSpawnGoreSlithers, "spawn_authority", L"goreSlithersSpawner_C", L"Spawn", Declared);
UE_FACT_FN(kRowTickGrayBoarSpawner, "spawn_authority", L"grayBoarSpawner_C", L"ReceiveTick", Declared);
UE_FACT_FN(kRowSpawnSugarcane, "spawn_authority", L"sugarcaneGrower_C", L"Spawn", Declared);
UE_FACT_FN(kRowTickFurfurAltar, "spawn_authority", L"furfurAltarSpawner_C", L"ReceiveTick", Declared);
UE_FACT_FN(kRowAttemptShroomCircle, "spawn_authority", L"shroomCircle_C", L"spawnAttempt", Declared);
UE_FACT_FN(kRowPigShooterTreehouse, "spawn_authority", L"treehouse_C", L"trySpawnPigShooter", Declared);
UE_FACT_FN(kRowTankShooterTreehouse, "spawn_authority", L"treehouse_C", L"trySpawnTankShooter", Declared);
// A buried gore slither's tick digs its hole when a pawn comes near: a client's copy of the host's buried slither dug a
// second hole beside the host's, which crosses (coop/world/dig_sync).
UE_FACT_FN(kRowTickSlitherItem, "spawn_authority", L"dirthole_item_goreSlither_C", L"ReceiveTick", Declared);
// Asmodena's Omega throws fireballs at the creatures near it on its own timer: a client's copy chose its own targets
// and threw its own. The host's throw (its montage) and blast cross.
UE_FACT_FN(kRowTimerFireballAsmodena, "spawn_authority", L"kerfurOmega_asmodena_C", L"timerFireball", Declared);
// The Erie family's own spawning bodies, which ran on every copy: the living Erie's reputation turn, its descent's white
// fire, its clip check, theft, throw, burn, bonk, regen and its end's drop; the dragged Erie's tick; the chop's end; the
// Erie zone's rise; a dug Erie's rise; the angry flesh's missile flight. The host's run and what it spawns cross.
UE_FACT_FN(kRowErieReduceRep, "spawn_authority", L"eriePlushLive_C", L"reduceRep", Declared);
UE_FACT_FN(kRowErieDescend, "spawn_authority", L"eriePlushLive_C", L"descend", Declared);
UE_FACT_FN(kRowErieCheckClip, "spawn_authority", L"eriePlushLive_C", L"checkClip", Declared);
UE_FACT_FN(kRowErieStealing, "spawn_authority", L"eriePlushLive_C", L"stealing", Declared);
UE_FACT_FN(kRowErieThrow, "spawn_authority", L"eriePlushLive_C", L"throw", Declared);
UE_FACT_FN(kRowErieFireDamage, "spawn_authority", L"eriePlushLive_C", L"fireDamage", Declared);
UE_FACT_FN(kRowErieBonked, "spawn_authority", L"eriePlushLive_C", L"bonked", Declared);
UE_FACT_FN(kRowErieRegen, "spawn_authority", L"eriePlushLive_C", L"regen", Declared);
UE_FACT_FN(kRowErieDestroyed, "spawn_authority", L"eriePlushLive_C", L"ReceiveDestroyed", Declared);
UE_FACT_FN(kRowErieDragTick, "spawn_authority", L"erieDrag_C", L"ReceiveTick", Declared);
UE_FACT_FN(kRowErieChopEnd, "spawn_authority", L"erieChop_C", L"anim_clothes__FinishedFunc", Declared);
UE_FACT_FN(kRowErieZoneTick, "spawn_authority", L"erieZone_C", L"ReceiveTick", Declared);
UE_FACT_FN(kRowErieRiseDone, "spawn_authority", L"erieRise_C", L"OnCompleted_7485A2DE4EC0D8B801273ABF7396B39B", Declared);
UE_FACT_FN(kRowErieRiseNotify, "spawn_authority", L"erieRise_C", L"OnNotifyBegin_7485A2DE4EC0D8B801273ABF7396B39B", Declared);
UE_FACT_FN(kRowMissileTick, "spawn_authority", L"artilleryMissle_C", L"ReceiveTick", Declared);
// The gamemode's locker roll mints the gore-in-a-locker scene, whose begin play spills gore and food props: a client
// rolled its own locker and spilled its own props. The host's scene and props cross.
UE_FACT_FN(kRowLockerHeadGamemode, "spawn_authority", L"mainGamemode_C", L"ticker_lockerHead", Declared);
UE_FACT_FN(kRowBeginPlayLockerCorpse, "spawn_authority", L"lockerCorpse_C", L"ReceiveBeginPlay", Declared);
// The gamemode's lake glow roll: on a full-moon night a 25% roll turns the glow on, outside those hours off. A client
// rolled its own glow; the host's crosses on the lake glow lane (coop/interactables/interactable_sync). The roll re-arms
// its own timer, so a refused client roll is never asked again.
UE_FACT_FN(kRowLakeGlowGamemode, "spawn_authority", L"mainGamemode_C", L"ticker_lakemonsert", Declared);
// The Kerfus haunting: kerfusPossessor_C's 1800-2000 s timer calls possssss, which possesses every Kerfus and may dig a
// murderfur (murderKerfuroDig_C), and manualSpawnMurderfur digs one. A client's master rolled its own possessions, which
// its Kerfus refuse there (coop/creatures/kerfus_brain), and dug its own murderfurs. The host's master rolls them; the
// Skerfuro walk (kerfuroTimer) is each player's own by design and stays.
UE_FACT_FN(kRowPossessAllKerfus, "spawn_authority", L"kerfusPossessor_C", L"possssss", Declared);
UE_FACT_FN(kRowManualMurderfur, "spawn_authority", L"kerfusPossessor_C", L"manualSpawnMurderfur", Declared);
// The murderfur's dig rises one step a 600 s timer (attemptDigout): a client's copy is the host's to raise
// (coop/creatures/murderfur_sync). The murderfur itself, a prop, hunts by physics forces from its tick, its detect timer, its
// attack sphere's overlap, a jump and three timelines' damage events: the host's crosses as a prop and its hits are
// delivered (coop/creatures/creature_hit), so a client's copy runs none of them.
UE_FACT_FN(kRowDigTimer, "spawn_authority", L"murderKerfuroDig_C", L"attemptDigout", Declared);
UE_FACT_FN(kRowMfTick, "spawn_authority", L"murderKerfur_C", L"ReceiveTick", Declared);
UE_FACT_FN(kRowMfDetect, "spawn_authority", L"murderKerfur_C", L"timer_detect", Declared);
UE_FACT_FN(kRowMfJump, "spawn_authority", L"murderKerfur_C", L"attemptJump", Declared);
UE_FACT_FN(kRowMfSphere, "spawn_authority", L"murderKerfur_C",
           L"BndEvt__murderKerfur_attackSphere_K2Node_ComponentBoundEvent_0_ComponentBeginOverlapSignature__DelegateSignature",
           Declared);
UE_FACT_FN(kRowMfDamage0, "spawn_authority", L"murderKerfur_C", L"Timeline_0__damage__EventFunc", Declared);
UE_FACT_FN(kRowMfDamage1, "spawn_authority", L"murderKerfur_C", L"Timeline_1__damage__EventFunc", Declared);
UE_FACT_FN(kRowMfDamageA, "spawn_authority", L"murderKerfur_C", L"a__damage__EventFunc", Declared);
// The flesh room's 30 s timer (spitOut) sets every prop in its sphere at (0, 0, 20000): a client's copy moved its own
// copies of the host's props and the props in its hands. The ghost car spawner mints its car on any overlap in its hour,
// on every machine; the host's box takes every player's body. The TARDIS leaves 10 s after anything enters its sphere:
// a client's copy leaves at the host's word (coop/world/screen_visit_sync).
UE_FACT_FN(kRowFleshroomSpit, "spawn_authority", L"fleshroom_C", L"spitOut", Declared);
// The world's rolls a client made apart: the green-fire puddle's (greenfireChecker_C's tick), the two 1-in-2^32 easter eggs'
// (ticker_bp7Spawner_C, ticker_tick_C), and a sky UFO's jump (timer1); the host's are made on every client
// (coop/world/world_relay_sync). A client's copy of the hill roller sounds its rumble alone: its spawn and its box run none.
UE_FACT_FN(kRowPuddleRoll, "spawn_authority", L"greenfireChecker_C", L"ReceiveTick", Declared);
UE_FACT_FN(kRowFigureRoll, "spawn_authority", L"ticker_bp7Spawner_C", L"ReceiveTick", Declared);
UE_FACT_FN(kRowErrorRoll, "spawn_authority", L"ticker_tick_C", L"ReceiveTick", Declared);
UE_FACT_FN(kRowUfoJump, "spawn_authority", L"skyUfo_C", L"timer1", Declared);
UE_FACT_FN(kRowRollerSpawn, "spawn_authority", L"hillRollerSpawner_C", L"Spawn", Declared);
UE_FACT_FN(kRowRollerBox, "spawn_authority", L"hillRollerSpawner_C",
           L"BndEvt__hillRollerSpawner_Box_K2Node_ComponentBoundEvent_1_ComponentBeginOverlapSignature__DelegateSignature",
           Declared);
UE_FACT_FN(kRowGhostcarBox, "spawn_authority", L"ghostcarSpawner_C",
           L"BndEvt__ghostcarSpawner_spawn_K2Node_ComponentBoundEvent_0_ComponentBeginOverlapSignature__DelegateSignature",
           Declared);
UE_FACT_FN(kRowRunCookier, "spawn_authority", L"cookier_C", L"Run", Declared);
UE_FACT_FN(kRowRunTriggerCookier, "spawn_authority", L"cookier_C", L"runTrigger", Declared);
UE_FACT_FN(kRowTardisSphere, "spawn_authority", L"tardis_C",
           L"BndEvt__tardis_Sphere_K2Node_ComponentBoundEvent_1_ComponentBeginOverlapSignature__DelegateSignature", Declared);
// The Halloween mode's spawners: the alien dropper's begin play (its mortar, lightning, wisps, ship and heal timers)
// and its arrival (the alien zombies and the horde), the zombie horde's waves, and the master's pumpkin count (whose
// thirteenth mints the horde). A client's mirror of the dropper descends by its timeline (coop/world/halloween_sync);
// the host's spawns cross through the catch.
UE_FACT_FN(kRowDropperBeginPlay, "spawn_authority", L"ufoAlienDropper_C", L"ReceiveBeginPlay", Declared);
UE_FACT_FN(kRowDropperArrived, "spawn_authority", L"ufoAlienDropper_C", L"Timeline_0__FinishedFunc", Declared);
UE_FACT_FN(kRowHordeBeginPlay, "spawn_authority", L"zombieHordeController_C", L"ReceiveBeginPlay", Declared);
UE_FACT_FN(kRowHordeTimer, "spawn_authority", L"zombieHordeController_C", L"spawnZombieTimer", Declared);
UE_FACT_FN(kRowHordeWave, "spawn_authority", L"zombieHordeController_C", L"initiateWave", Declared);
UE_FACT_FN(kRowHalloweenAddPumpkin, "spawn_authority", L"halloweenMaster_C", L"addPumpkin", Declared);
// The eventer's jumping alien: its begin play owns this machine's camera and arms its throw, its box shows it, and its
// throw flings props at that camera. A client's mirror runs none of them; the host's show crosses (coop/world/prank_sync)
// and its throw's props the prop lane.
UE_FACT_FN(kRowAlienJumpBeginPlay, "spawn_authority", L"alienJump_C",
           L"ReceiveBeginPlay", Declared);
UE_FACT_FN(kRowAlienJumpThrow, "spawn_authority", L"alienJump_C",
           L"throw", Declared);
UE_FACT_FN(kRowAlienJumpBox, "spawn_authority", L"alienJump_C",
           L"BndEvt__hillRollerSpawner_Box_K2Node_ComponentBoundEvent_1_ComponentBeginOverlapSignature__DelegateSignature", Declared);
// The Easter event: the zone's carrot count and its animation's explosion (which mint the ominous bunny), and the bunny's
// own spawns: its eggs and thrown items at its talk's end, its harmless blow-up when its eggs are in, and the angry
// bunny its end mints if they are not. The host's run and spawns cross; a client's egg give is asked
// (coop/world/easter_sync).
UE_FACT_FN(kRowEasterZoneTick, "spawn_authority", L"easterZone_C", L"ReceiveTick", Declared);
UE_FACT_FN(kRowEasterZoneExplode, "spawn_authority", L"easterZone_C", L"explode", Declared);
UE_FACT_FN(kRowBunnyFin, "spawn_authority", L"ominousBunny_C", L"fin", Declared);
UE_FACT_FN(kRowBunnyRepeat, "spawn_authority", L"ominousBunny_C", L"CustomEvent", Declared);
UE_FACT_FN(kRowBunnyThrow, "spawn_authority", L"ominousBunny_C", L"throwItems", Declared);
UE_FACT_FN(kRowBunnyDone, "spawn_authority", L"ominousBunny_C", L"finishTalking_eggsCollected", Declared);
UE_FACT_FN(kRowBunnyDestroyed, "spawn_authority", L"ominousBunny_C", L"ReceiveDestroyed", Declared);
// The church and the fires: the wandering church's own roll to a new place (its place is the host's,
// coop/world/prank_sync); the angry church's storm, anger, truck and player strikes and its herb's harvest; the protection
// volume's strikes on the pawns in it; the meat eater's carcass roll; the green fire spawner's roll and a green fire's
// ignite and put-out. Each ran on every copy; the host's run, strikes, fires and ends cross.
UE_FACT_FN(kRowChurchTick, "spawn_authority", L"church_C", L"ReceiveTick", Declared);
UE_FACT_FN(kRowChurchTp, "spawn_authority", L"church_C", L"tp", Declared);
UE_FACT_FN(kRowChurchStorm, "spawn_authority", L"outsideChurch_C", L"init_lightningStorm", Declared);
UE_FACT_FN(kRowChurchAngry, "spawn_authority", L"outsideChurch_C", L"setAngry", Declared);
UE_FACT_FN(kRowChurchTruck, "spawn_authority", L"outsideChurch_C", L"truckLightning", Declared);
UE_FACT_FN(kRowChurchAtPlayer, "spawn_authority", L"outsideChurch_C", L"fireLightningAtPlayer", Declared);
UE_FACT_FN(kRowChurchStrike, "spawn_authority", L"outsideChurch_C", L"lightningStrike", Declared);
UE_FACT_FN(kRowChurchHarvested, "spawn_authority", L"outsideChurch_C", L"harvestedHerb", Declared);
UE_FACT_FN(kRowStolasTick, "spawn_authority", L"stolasProtectionVolume_C", L"ReceiveTick", Declared);
UE_FACT_FN(kRowMeatEaterTick, "spawn_authority", L"meatEater_C", L"ReceiveTick", Declared);
UE_FACT_FN(kRowGreenFireSpawnerTick, "spawn_authority", L"greenFireSpawner_C", L"ReceiveTick", Declared);
UE_FACT_FN(kRowGreenFireIgnite, "spawn_authority", L"greenfire_C", L"doignite", Declared);
UE_FACT_FN(kRowGreenFireOut, "spawn_authority", L"greenfire_C", L"extinguishFire", Declared);
// The world's own movers of shared things: the wandering graffiti's move (its place is the host's,
// coop/world/prank_sync), the mannequin mover's tick (it moves the shop's mannequins while unseen) and the spooker's
// tick (it throws an unseen prop near the camera). Each ran on every copy; the host's moves cross as places and props.
UE_FACT_FN(kRowGrafMove, "spawn_authority", L"rorGraf_C", L"move", Declared);
UE_FACT_FN(kRowMannequinTpTick, "spawn_authority", L"mannequinTp_C", L"ReceiveTick", Declared);
UE_FACT_FN(kRowSpookerTick, "spawn_authority", L"spooker_C", L"ReceiveTick", Declared);
// The UFO that lifts a Firetank picks a Kerfur on its own timer and turns it into its prop: the host's pick crosses.
UE_FACT_FN(kRowKillKerfurUfoAbducter, "spawn_authority", L"ufoAbducter_C", L"killKerfur", Declared);

// One row: the facts row a client must not run, and the tag its refusal log carries. A mirrorsOnly row is refused only
// for the host's copy, and a client's own actor runs it.
struct Row {
    const ue_wrap::facts::Function* row;
    const char* tag;
    bool mirrorsOnly = false;
};
constexpr Row kRows[] = {
    {&kRowSpawnMushroomMaster,            "mushroomMaster.Spawn"},
    {&kRowSpawnMushroomSpawner,           "mushroomSpawner.Spawn"},
    // A late-game class: keyed by name, the watch holds from the class's first body, whenever it loads.
    {&kRowReceiveTickTickerYellowWispSpawner, "yellowWispSpawner.ReceiveTick"},
    // Sky wisps: world-anchored, so the host rolls; the birth catch and the variant
    // allowlist mirror the products.
    {&kRowReceiveTickTickerWispSpawner,   "wispSpawner.ReceiveTick"},
    // The night-egg ticker: the same world-anchored shape -- its tick re-arms a 60-300 s
    // interval and rolls a weighted night spawn of one eg_C at random absolute map coordinates,
    // writing gamemode->eg (ticker_egSpawner_C UG:6-44). The host rolls, the catch mirrors the
    // egg; a client's own tick would mint a second, unsynced egg.
    {&kRowReceiveTickTickerEgSpawner,     "egSpawner.ReceiveTick"},
    // The space jellyfish: the host's run is mirrored through the spawn catch.
    {&kRowSpawnJellyfishPath,             "jellyfishPath.spawn"},
    // The roach sim's entries: the ticker's cross-object call and the three looping timer
    // delegates. The roach sync drives the client population instead.
    {&kRowSummonRoachCockroachMaster,     "cockroachMaster.summonRoach"},
    {&kRowAddRoachTimerCockroachMaster,   "cockroachMaster.addRoachTimer"},
    {&kRowSpawnNestTimerCockroachMaster,  "cockroachMaster.spawnNestTimer"},
    {&kRowCustomEventCockroachMaster,     "cockroachMaster.CustomEvent"},
    // The ticks.
    {&kRowReceiveTickTickerFossilhoundSpawner, "fossilhoundSpawner.ReceiveTick"},
    {&kRowReceiveTickCockroachMaster,     "cockroachMaster.ReceiveTick"},
    {&kRowReceiveTickTickerRoachSummoner, "roachSummoner.ReceiveTick"},

    // The story-event creatures: on a client every instance is a host mirror -- the local spawn
    // paths are suppressed through the allowlist or refused below -- so their gameplay entries
    // are refused class-wide; the eventer's own verbs are event_fire_sync's. The AnimBP and the
    // host's pose stream stay; what a refused BeginPlay also set up is lost on the mirror: a
    // ball's and a gray's mesh attach to its spring arm, a ball's ambient loop. The crawler's
    // steps, vent break and burst, vent swing and door power are coop/world/vent_crawler_sync's.
    // ventCrawler_C: the whole scene is the BeginPlay body -- it binds the prop_vent_C ref,
    // plays the moveTL timeline (which itself SetActorLocations the crawl), arms the vent-bang
    // and footstep events, and ends in the door writes, the setEvent flag and K2_DestroyActor
    // (ventCrawler_C UG @2669). The box overlap is the end-of-crawl contact: a client pawn
    // touching the mirror must not open the doors locally (@2363).
    {&kRowReceiveBeginPlayVentCrawler,    "ventCrawler.ReceiveBeginPlay"},
    {&kRowBoxBeginOverlapVentCrawler,     "ventCrawler.BoxBeginOverlap"},
    // grayTest_C: BeginPlay re-attaches the mesh, waits a second and starts the wander MoveTo
    // (@1117); the 3 s loops arm from gatherTeam and step. The sphere overlap is the player
    // catch: on a mainPlayer touch it calls grayController->despawn() (@1508). disableCams is the
    // timer entry that calls deacCams (@1620), which deactivates the client's cameras, rdrone and kerfur.
    {&kRowReceiveBeginPlayGrayTest,       "grayTest.ReceiveBeginPlay"},
    {&kRowSphereBeginOverlapGrayTest,     "grayTest.SphereBeginOverlap"},
    {&kRowDeacCamsGrayTest,               "grayTest.deacCams"},
    {&kRowDisableCamsGrayTest,            "grayTest.disableCams"},
    // eg_C: BeginPlay arms the wander (@1466); the tick bobs the mesh and calls retrieve() once
    // player 0's camera is within 5000 (@15) -- refusing it costs the bob, while letting it run
    // lets a client egg leave on its own. retrieve() is the fly-away despawn whose Delay loop
    // writes rendered and setEvent (@1024, @1476). OnLanded arms check and a 10-300 s
    // retrieve (@1869).
    {&kRowReceiveBeginPlayEg,             "eg.ReceiveBeginPlay"},
    {&kRowReceiveTickEg,                  "eg.ReceiveTick"},
    {&kRowOnLandedEg,                     "eg.OnLanded"},
    {&kRowRetrieveEg,                     "eg.retrieve"},
    // tentacleBall_C: BeginPlay resolves the anim instance, starts Timeline_0 and the ambient
    // loop, and arms the 15-30 s timer and the first move (@7603). The tick is the brain:
    // proximity scans, the pindown/chase decision, the stare updates (@8872). move() is the
    // MoveTo verb it reaches (@10046); the sphere hit is the melee contact (@10314). The
    // montage-notify talk/light callbacks and step() stay -- sound and light presentation.
    {&kRowReceiveBeginPlayTentacleBall,   "tentacleBall.ReceiveBeginPlay"},
    {&kRowReceiveTickTentacleBall,        "tentacleBall.ReceiveTick"},
    {&kRowMoveTentacleBall,               "tentacleBall.move"},
    {&kRowSphereHitTentacleBall,          "tentacleBall.SphereHit"},
    // kavotia_C (rozitalHole's guards): BeginPlay arms the walk, the 1 s `sense` timer, the charge and talk timers.
    // The tick aims the anim's shoot target at `lookingAt`; `Sense` picks a pawn from this machine's (the target, the
    // walk to it); `randCharge` starts the charge timeline, whose finish spawns the kavotiaShot_C. The talk, step
    // and charge sound stay -- presentation, which a refused BeginPlay leaves unarmed on the mirror.
    {&kRowReceiveBeginPlayKavotia,        "kavotia.ReceiveBeginPlay"},
    {&kRowReceiveTickKavotia,             "kavotia.ReceiveTick"},
    {&kRowSenseKavotia,                   "kavotia.Sense"},
    {&kRowRandChargeKavotia,              "kavotia.randCharge"},
    {&kRowChargeEndKavotia,               "kavotia.Timeline_0__FinishedFunc"},
    // igetis_C (rozitalHole's overseer, a world-actor mirror): BeginPlay and the tick drive its idle and its look;
    // its two spheres are a player's approach, which starts its walk and `throw`, the capsule's take and its drop
    // into the hole.
    {&kRowReceiveBeginPlayIgetis,         "igetis.ReceiveBeginPlay"},
    {&kRowReceiveTickIgetis,              "igetis.ReceiveTick"},
    {&kRowSphereBeginOverlapIgetis,       "igetis.SphereBeginOverlap"},
    {&kRowSphere1BeginOverlapIgetis,      "igetis.Sphere1BeginOverlap"},
    {&kRowThrowIgetis,                    "igetis.throw"},
    // tomtenisse_C (a Nisse, a world-actor mirror, coop/creatures/nisse_sync): its BeginPlay arms five timers, and four
    // are refused: tryToDespawn (it ends itself once this machine's camera is 10 m off), timerOpenDoors (it opens the
    // doors within 50 cm), timerVision (its sight of this machine's pawns frightens it and drops its gift) and doesntMove;
    // with them updateMove, the walk they and its BeginPlay start. The fifth, its idle voice, stays.
    {&kRowTryToDespawnNisse,              "tomtenisse.tryToDespawn"},
    {&kRowTimerOpenDoorsNisse,            "tomtenisse.timerOpenDoors"},
    {&kRowTimerVisionNisse,               "tomtenisse.timerVision"},
    {&kRowDoesntMoveNisse,                "tomtenisse.doesntMove"},
    {&kRowUpdateMoveNisse,                "tomtenisse.updateMove"},
    // firetankDeploy_C (graystank's box, a world-actor mirror): its spawnParts, 20 s after it lands, mints the box's
    // parts (props) and the Firetank; the host's cross. firetank_C (a world-actor mirror): its begin play builds the
    // wheels and arms the timers; their bodies are refused -- Update and moveTo (the drive), senseUpdate and the
    // seeZone overlaps (the target), fire (the flame and its damage), Activate (the engine) -- with the tick, the two
    // flame cubes' overlaps (the burn) and the back-off hit. Its speech and its health noise stay.
    {&kRowFiretankDeploySpawnParts, "firetankDeploy.spawnParts"},
    {&kRowFiretankTick, "firetank.ReceiveTick"},
    {&kRowFiretankUpdate, "firetank.Update"},
    {&kRowFiretankSenseUpdate, "firetank.senseUpdate"},
    {&kRowFiretankFire, "firetank.fire"},
    {&kRowFiretankActivate, "firetank.Activate"},
    {&kRowFiretankMoveTo, "firetank.moveTo"},
    {&kRowFiretankSeeBegin, "firetank.seeZoneBegin"},
    {&kRowFiretankSeeEnd, "firetank.seeZoneEnd"},
    {&kRowFiretankCube, "firetank.CubeOverlap"},
    {&kRowFiretankCube1, "firetank.Cube1Overlap"},
    {&kRowFiretankBackoff, "firetank.backoffHit"},
    // superFog_C: a client runs its own fog while the host's stands (coop/world/weather_fog); its spawnUfo mints the
    // Thunder Wisp, which is the host's and crosses as a world-actor mirror.
    {&kRowSpawnUfoSuperFog,               "superFog.spawnUfo"},

    // The event spawners themselves: a client's copies must never mint children. The bodies that
    // hold the spawns are refused whole, so their other writes are refused with them; the creature
    // birth rule (coop/world/shared_births) stands behind.
    // grayEventController_C (level-placed on both sides): spawn() is the only body with the
    // grayTest BeginDeferred (@2617, the marker loop) -- it also plays the Audio, writes
    // isRaining=false and runs the deac-cams SphereOverlap. begin() (@3064) is the eventer's
    // entry -- the player punch, the transformer break, the car zap -- and turnedon (@3388)
    // and the triggerbox overlap (@3309) are its local activations.
    {&kRowBeginGrayEventController,       "grayEventController.begin"},
    {&kRowTurnedonGrayEventController,    "grayEventController.turnedon"},
    {&kRowSpawnGrayEventController,       "grayEventController.spawn"},
    {&kRowTriggerboxOverlapGrayEventController, "grayEventController.triggerboxOverlap"},
    // tentacleBallsFollower_C (level-placed on both sides): runTrigger is the five-ball spawn
    // loop plus the setBuddies pass and the cleanup timers (@3432). The tick moves the follow
    // marker along the spline and writes setEvent at the resume and end points (@2012); the
    // client's copy has an empty balls array and nothing to guide.
    {&kRowRunTriggerTentacleBallsFollower,  "tentacleBallsFollower.runTrigger"},
    {&kRowReceiveTickTentacleBallsFollower, "tentacleBallsFollower.ReceiveTick"},
    // superEgger_C: a client's copy is a world-actor mirror, but FinishSpawning runs its
    // BeginPlay, which builds the spawn grid and chains spwn() -- the only body with the eg_C
    // BeginDeferred (@1399, @1316). Refusing both keeps the mirror a husk.
    {&kRowReceiveBeginPlaySuperEgger,     "superEgger.ReceiveBeginPlay"},
    {&kRowSpwnSuperEgger,                 "superEgger.spwn"},
    // mainGamemode_C: the night roll. CustomEvent_5 is a one-shot timer's body, and the body is the roll AND its
    // own re-arm (eleven blocks of the graph: the 3 % night roll that mints a Geom Octa or a night egg, and the next
    // 120-300 s timer), so a client's timer simply ends here. The host rolls and the birth catch mirrors the
    // Octa and the egg; the level-placed egg roller is already a row above.
    {&kRowCustomEvent5Gamemode,           "gamemode.CustomEvent_5"},
    // The ambient UFOs: five timers of the gamemode, each a body that rolls, mints its UFO (or runs the Midas UFO)
    // and re-arms itself, so a client's timers end here. The host's UFOs cross on the world-actor lane and its Midas
    // run as a UfoEvent (coop/world/ufo_sync).
    {&kRowUfoBallGamemode,                "gamemode.ufo_ball"},
    {&kRowUfoBooGamemode,                 "gamemode.ufo_boo"},
    {&kRowUfoPillGamemode,                "gamemode.ufo_pill"},
    {&kRowUfoJoelGamemode,                "gamemode.ufo_joel"},
    {&kRowUfoMidasGamemode,               "gamemode.ufo_midas"},
    // The Body and the Mushroom Duende: two more timers of the gamemode, each rolling a random map point, minting there
    // and re-arming itself. The host's cross by the spawn catch.
    {&kRowTickerBodyGamemode,             "gamemode.tickerBody"},
    {&kRowTickerFunguyGamemode,           "gamemode.tickerFunguy"},
    // The Mimic: the level's impostor master mints a prop_impostor_C at a random map point on its looping timer's
    // handler. The host's crosses as a prop.
    {&kRowGenImpostorPropsMaster,         "impostorPropsMaster.gen"},
    // The wend skull's `microwave` rolls its ignite, whose wendigo and ten cross on the world-actor lane (its ignite is the fire
    // lane's). A mature puffball rolls its own burst on a timer (attemptExplode), and its burst's begin play throws spores; the
    // host's burst and spores cross on the world-actor lane, so a client's copy rolls and throws none.
    {&kRowMicrowaveWendSkull,             "wendSkull.microwave"},
    {&kRowAttemptExplodePuffball,         "puffballMature.attemptExplode"},
    {&kRowBeginPlayPuffBurst,             "puffballExplosion.ReceiveBeginPlay"},
    // The host's minted bodies are inert on a client's mirror where they act on the shared world. A dodecahedron's laser shoots at
    // its begin play and every 0.05 s after: it damages whatever it hits, pushes physics bodies and bounces itself. A wendussy
    // mints a totem every 30 s (spawnTotem), which crosses from the host; its vanishing in view is coop/creatures/furfur_sight's.
    // The toilet's wendussy is a client's own and leaves by disappear, so only a mirror is refused that one.
    // Its scare, its owner (player 0) and its camera reads stay the local player's own. A wasp swarm only chases and
    // stings player 0, the local player, and the dreamer and spore bodies hold no other world effect, so they run.
    {&kRowBeginPlayLaser,                 "doohickeyLazer.ReceiveBeginPlay"},
    // The angry bunny's copy keeps its shot timer on a client and fired lasers of its own at the local player, which shot
    // nothing (their begin play is refused above) but played its shot sound: the host's lasers cross and hit (creature_hit).
    {&kRowFireLasersAngryBunny,           "angryBunny.fireLasers"},
    // A fireball flies from its begin play (its physics sphere takes the Velocity) and blasts at what its tick strikes: the host's
    // crosses on the world-actor lane and its blast with the explosion capture, so a client's copy, a mirror or the shooter's
    // own held one, flies and blasts none.
    {&kRowBeginPlayFireball,              "fireball.ReceiveBeginPlay"},
    {&kRowSpawnTotemWendussy,             "wendussy.spawnTotem"},
    {&kRowDisappearWendussy,              "wendussy.disappear", /*mirrorsOnly=*/true},
    // The Killer Birch: its spawner mints the birch in its tick when its player is in its area; the host's spawner
    // reads every player's body, and its birch crosses (coop/creatures/birch_sync).
    {&kRowReceiveTickBirchSpawner,        "birchSpawner.ReceiveTick"},
    // A wasp nest: its `hitted` (a hit, a dig) wakes it and loops minting swarms while player 0 is near; the host's
    // swarms cross on the world-actor lane and its waking on the prop verb lane. The wend skull's `microwave` rolls its
    // ignite, whose wendigo crosses (its ignite is the fire lane's). A bomb bottle's `broken` mints two ground fires,
    // which cross.
    {&kRowHittedWaspnest,                 "waspnest.hitted"},
    {&kRowBrokenBombBottle,               "bombBottle.broken"},
    {&kRowBeginPlayTvSpawner,             "tvSpawner.ReceiveBeginPlay"},
    {&kRowImpactRufus,                    "rufus.ImpactDamage"},
    {&kRowBeginPlayDeadDeer, "deadDeer.ReceiveBeginPlay"},
    {&kRowGenEggBirdnest, "birdnest.genEgg"},
    {&kRowSongEndDingusDies, "dingusDies.songEnd"},
    {&kRowTickGoldenIngot, "goldenIngot.ReceiveTick"},
    {&kRowTickArgySpawner, "argySpawner.ReceiveTick"},
    {&kRowDamagingLaser, "laserEmitter.damaging"},
    {&kRowTickImpostor, "impostor.ReceiveTick"},
    {&kRowTimerEriePlushCheese, "eriePlush.eatCheeseTimer"},
    {&kRowTimerEriePlushLone, "eriePlush.loneTimer"},
    {&kRowEatEriePlush, "eriePlush.eatCheese"},
    {&kRowHitEriePlush, "eriePlush.hit"},
    {&kRowWriteEriePlush, "eriePlush.Write"},
    {&kRowAngerEriePlush, "eriePlush.anger"},
    {&kRowBurstEriePlush, "eriePlush.burst"},
    {&kRowTimerHookErie, "hookErie.loneTimer"},
    {&kRowHopHookErie, "hookErie.cheeseHop"},
    {&kRowEatHookErie, "hookErie.eatCheeseClass"},
    {&kRowBiteHookErie, "hookErie.hitHand"},
    {&kRowBeginPlayErieHold, "erieHold.ReceiveBeginPlay"},
    {&kRowBeginPlaySlither, "slitherUnderground.ReceiveBeginPlay"},
    {&kRowKrampusXmasTree, "xmastree.spawnKrampus"},
    {&kRowSkerfuroPossessor, "kerfusPossessor.skerfuro"},
    {&kRowTickGrayBoarSpawner, "grayBoarSpawner.ReceiveTick"},
    {&kRowSpawnSugarcane, "sugarcaneGrower.Spawn"},
    {&kRowTickFurfurAltar, "furfurAltarSpawner.ReceiveTick"},
    {&kRowAttemptShroomCircle, "shroomCircle.spawnAttempt"},
    {&kRowPigShooterTreehouse, "treehouse.trySpawnPigShooter"},
    {&kRowTankShooterTreehouse, "treehouse.trySpawnTankShooter"},
    {&kRowKillKerfurUfoAbducter, "ufoAbducter.killKerfur"},
    {&kRowTickSlitherItem, "slitherItem.ReceiveTick"},
    {&kRowTimerFireballAsmodena, "asmodena.timerFireball"},
    {&kRowGrafMove, "rorGraf.move"},
    {&kRowMannequinTpTick, "mannequinTp.ReceiveTick"},
    {&kRowSpookerTick, "spooker.ReceiveTick"},
    {&kRowChurchTick, "church.ReceiveTick"},
    {&kRowChurchTp, "church.tp"},
    {&kRowChurchStorm, "outsideChurch.init_lightningStorm"},
    {&kRowChurchAngry, "outsideChurch.setAngry"},
    {&kRowChurchTruck, "outsideChurch.truckLightning"},
    {&kRowChurchAtPlayer, "outsideChurch.fireLightningAtPlayer"},
    {&kRowChurchStrike, "outsideChurch.lightningStrike"},
    {&kRowChurchHarvested, "outsideChurch.harvestedHerb"},
    {&kRowStolasTick, "stolasVolume.ReceiveTick"},
    {&kRowMeatEaterTick, "meatEater.ReceiveTick"},
    {&kRowGreenFireSpawnerTick, "greenFireSpawner.ReceiveTick"},
    {&kRowGreenFireIgnite, "greenfire.doignite"},
    {&kRowGreenFireOut, "greenfire.extinguishFire"},
    {&kRowEasterZoneTick, "easterZone.ReceiveTick"},
    {&kRowEasterZoneExplode, "easterZone.explode"},
    {&kRowBunnyFin, "ominousBunny.fin"},
    {&kRowBunnyRepeat, "ominousBunny.CustomEvent"},
    {&kRowBunnyThrow, "ominousBunny.throwItems"},
    {&kRowBunnyDone, "ominousBunny.finishTalking_eggsCollected"},
    {&kRowBunnyDestroyed, "ominousBunny.ReceiveDestroyed"},
    {&kRowAlienJumpBeginPlay, "alienJump.ReceiveBeginPlay"},
    {&kRowAlienJumpThrow, "alienJump.throw"},
    {&kRowAlienJumpBox, "alienJump.box"},
    {&kRowPossessAllKerfus, "kerfusPossessor.possssss"},
    {&kRowManualMurderfur, "kerfusPossessor.manualSpawnMurderfur"},
    {&kRowDigTimer, "gap.murderfurDig.attemptDigout"},
    {&kRowMfTick, "gap.murderfur.ReceiveTick"},
    {&kRowMfDetect, "gap.murderfur.timer_detect"},
    {&kRowMfJump, "gap.murderfur.attemptJump"},
    {&kRowMfSphere, "gap.murderfur.attackSphere"},
    {&kRowMfDamage0, "gap.murderfur.Timeline_0.damage"},
    {&kRowMfDamage1, "gap.murderfur.Timeline_1.damage"},
    {&kRowMfDamageA, "gap.murderfur.a.damage"},
    {&kRowFleshroomSpit, "gap.fleshroom.spitOut"},
    {&kRowGhostcarBox, "gap.ghostcarSpawner.box"},
    {&kRowTardisSphere, "tardis.sphere"},
    // A save taken in the Cookier's walk runs it on at its load: a joiner's own Cookier would walk beside the host's copy
    // (coop/world/cookier_sync).
    {&kRowRunCookier, "cookier.run"},
    {&kRowRunTriggerCookier, "cookier.runTrigger"},
    {&kRowPuddleRoll, "gap.greenfireChecker.ReceiveTick"},
    {&kRowFigureRoll, "gap.bp7Spawner.ReceiveTick"},
    {&kRowErrorRoll, "gap.tickerTick.ReceiveTick"},
    {&kRowUfoJump, "gap.skyUfo.timer1"},
    {&kRowRollerSpawn, "gap.hillRoller.Spawn"},
    {&kRowRollerBox, "gap.hillRoller.box"},
    {&kRowDropperBeginPlay, "alienDropper.ReceiveBeginPlay"},
    {&kRowDropperArrived, "alienDropper.Timeline_0__FinishedFunc"},
    {&kRowHordeBeginPlay, "zombieHorde.ReceiveBeginPlay"},
    {&kRowHordeTimer, "zombieHorde.spawnZombieTimer"},
    {&kRowHordeWave, "zombieHorde.initiateWave"},
    {&kRowHalloweenAddPumpkin, "halloweenMaster.addPumpkin"},
    {&kRowLockerHeadGamemode, "gamemode.ticker_lockerHead"},
    {&kRowBeginPlayLockerCorpse, "lockerCorpse.ReceiveBeginPlay"},
    {&kRowLakeGlowGamemode, "gamemode.ticker_lakemonsert"},
    {&kRowErieReduceRep, "erie.reduceRep"},
    {&kRowErieDescend, "erie.descend"},
    {&kRowErieCheckClip, "erie.checkClip"},
    {&kRowErieStealing, "erie.stealing"},
    {&kRowErieThrow, "erie.throw"},
    {&kRowErieFireDamage, "erie.fireDamage"},
    {&kRowErieBonked, "erie.bonked"},
    {&kRowErieRegen, "erie.regen"},
    {&kRowErieDestroyed, "erie.ReceiveDestroyed"},
    {&kRowErieDragTick, "erieDrag.ReceiveTick"},
    {&kRowErieChopEnd, "erieChop.anim_clothes__FinishedFunc"},
    {&kRowErieZoneTick, "erieZone.ReceiveTick"},
    {&kRowErieRiseDone, "erieRise.OnCompleted"},
    {&kRowErieRiseNotify, "erieRise.OnNotifyBegin"},
    {&kRowMissileTick, "artilleryMissle.ReceiveTick"},
    // A fossil crystal's timer rolls its hop and its burial (a buried item born, the crystal gone); the host's hop
    // crosses as the prop's motion, its buried item on the build lane and its going as a prop destroy.
    {&kRowTimerJumpFossCrys,              "fossCrys.timerJump"},

    // The ambient creatures and fixtures, the host's: the deer and walking tree roll absolute map points and the npc lane
    // mirrors what the host rolled; the hexahive's field of dirt holes and the beehive's branches cross on the fixture lane.
    // The deer, tree and hexahive tickers roll in their tick; the beehive ticker's spawn is its looping timer's handler,
    // refused as the cockroach master's timer rows are.
    {&kRowReceiveTickTickerDeerSpawner,     "deerSpawner.ReceiveTick"},
    {&kRowReceiveTickTickerTreeSpawner,     "treeSpawner.ReceiveTick"},
    {&kRowReceiveTickTickerHexahiveSpawner, "hexahiveSpawner.ReceiveTick"},
    {&kRowSpawnTickerBeehiveSpawner,        "beehiveSpawner.spawn"},
    // The mannequin spawner: its tick is the only root of its graph (ubergraph entry 1788), and the walker's spawn, its
    // Delay resumes and the reap of the walkers it counts are all scheduled from that entry, in exclusive branches, so the
    // tick's row refuses every one. The host's walker, the statue's stand swap and its end cross as keyed props.
    {&kRowReceiveTickTickerMannequinSpawner, "mannequinSpawner.ReceiveTick"},
    // The orb event's spawner: its tick counts player 0's laps around it, and past maxlaps mints an npc_orborb_C on the
    // navmesh 200 m from that camera. On a client player 0 is the client, so its own tick would mint a private orb the
    // host never saw. The host's orb crosses by the birth catch and its encounter is the host's
    // (coop/creatures/orb_authority).
    {&kRowReceiveTickBlackballSpawner,       "blackballSpawner.ReceiveTick"},
    // The gore slithers' spawner: spawn() puts a dirt hole and props beside the slither it births, so
    // the birth rule alone would leave a client its own of those; the whole body is refused.
    {&kRowSpawnGoreSlithers,          "goreSlithersSpawner.spawn"},
    // The plant spawners: each product is a growingPlant_C, which the host's plant_sync sends as PlantState, so a
    // client's own would stand apart from the host's under another key. The winter bush ticker's timer entry plants
    // one bush on a random trace (ticker_bushSpawning UG @206, spawnBush). A spore's hit plants a shroom_7 at the hit
    // point on grass, dirt or gravel (mushroomSpore UG @29); a client's own hit would plant beside the host's. The
    // church's trySpawnHerb rolls the stolas herb while it rains, from its begin play and its tick (outsideChurch UG @2116).
    {&kRowSpawnBushTickerBushSpawning,    "bushSpawning.spawnBush"},
    {&kRowSphereHitMushroomSpore,         "mushroomSpore.SphereHit"},
    {&kRowTrySpawnHerbOutsideChurch,      "outsideChurch.trySpawnHerb"},
    // The church's lightning roll, which puts an analyzer around player 0 that then strikes: the host rolls it, around
    // one player it picks (coop/world/storm_target), so a client's own roll would be a second storm.
    {&kRowFireLightningOutsideChurch,     "outsideChurch.fireLightningAtPlayer"},
};
constexpr int kRowCount = static_cast<int>(std::size(kRows));
constexpr int kTagBase = 0x53410000;   // 'SA', then the row

// Refusals per row, for the log: the first and then each power of two, so a refused tick proves itself
// without a line a second. Game thread, as the gate's callbacks are.
std::uint64_t g_refused[kRowCount] = {};

SG::Verdict OnRowPre(const SG::Call& call) {
    if (!IsActiveClientSession()) return SG::Verdict::Run;
    const int row = call.tag - kTagBase;
    if (row < 0 || row >= kRowCount) return SG::Verdict::Run;
    // A client's own carried Erie (coop/creatures/erie_sync) is no copy of the host's: its tick, which lands it, runs.
    if (kRows[row].row == &kRowErieDragTick && call.object && !coop::world_actor_sync::IsMirroredActor(call.object) &&
        coop::erie_sync::CarryActive())
        return SG::Verdict::Run;
    // The materialising test is for the mirror's begin play, which runs before the mirror is noted.
    if (kRows[row].mirrorsOnly && !coop::world_actor_sync::IsMirroredActor(call.object) &&
        coop::world_actor_sync::MaterializingActor() != call.object)
        return SG::Verdict::Run;
    const std::uint64_t n = ++g_refused[row];
    if ((n & (n - 1)) == 0)
        UE_LOGI("spawn_authority[%s]: client-refuse %p (call #%llu)", kRows[row].tag, call.object,
                static_cast<unsigned long long>(n));
    return SG::Verdict::Cancel;
}

std::atomic<bool> g_watched{false};

// The drills' red arms leave rows out of the table, so a drill that reads the refusal counters must fail. The creature drill's
// arm leaves all four ambient rows out, the field drill's the hexahive's and the beehive's, the mannequin drill's (`no_row`) the
// mannequin spawner's, the mushroom drill's (`no_spawner_row`, `no_spore_row`) the mushroom spawner's spawn and the spore's hit,
// the laser drill's (`red`) the laser emitter's damage, the nisse drill's (nisse_look_off) the Nisse's five, the gaps
// drill's (entity_gaps_off) the `gap.` rows. Read once, at the install.
// the Cookier drill's (`rows`) the Cookier's two runs. Read once, at the install.
// the visitors drill's (`screen_visit_sphere_off`) the TARDIS's sphere, the strike drill's (`own_roll`) the church's
// lightning roll.
bool LeftOutByRedArm(const char* tag) {
    const bool fixtureRow = std::strcmp(tag, "hexahiveSpawner.ReceiveTick") == 0 || std::strcmp(tag, "beehiveSpawner.spawn") == 0;
    const bool creatureRow = std::strcmp(tag, "deerSpawner.ReceiveTick") == 0 || std::strcmp(tag, "treeSpawner.ReceiveTick") == 0;
    const bool mannequinRow = std::strcmp(tag, "mannequinSpawner.ReceiveTick") == 0;
    const bool mushroomSpawnerRow = std::strcmp(tag, "mushroomSpawner.Spawn") == 0;
    const bool mushroomSporeRow = std::strcmp(tag, "mushroomSpore.SphereHit") == 0;
    const bool laserRow = std::strcmp(tag, "laserEmitter.damaging") == 0;
    const bool nisseRow = std::strncmp(tag, "tomtenisse.", 11) == 0;
    const bool gapRow = std::strncmp(tag, "gap.", 4) == 0;
    static const bool gapArm = coop::config::ResolveFlag(::coop::config_registry::rows::entity_gaps_off);
    static const bool nisseArm = coop::config::ResolveFlag(::coop::config_registry::rows::nisse_look_off);
    const bool cookierRow = std::strncmp(tag, "cookier.", 8) == 0;
    static const bool cookierArm = coop::config::ResolveEnum(::coop::config_registry::rows::cookier_red) == "rows";
    const bool tardisRow = std::strcmp(tag, "tardis.sphere") == 0;
    static const bool creatureArm = coop::config::ResolveEnum(::coop::config_registry::rows::ambient_creature_red) == "no_rows";
    static const bool fieldArm = coop::config::ResolveEnum(::coop::config_registry::rows::ambient_field_red) == "no_rows";
    static const bool mannequinArm = coop::config::ResolveEnum(::coop::config_registry::rows::mannequin_drill) == "no_row";
    static const std::string mushroomArm = coop::config::ResolveEnum(::coop::config_registry::rows::mushroom_red);
    static const bool laserArm = coop::config::ResolveEnum(::coop::config_registry::rows::laser_drill) == "red";
    if (cookierArm && cookierRow) return true;
    static const bool possessorArm = coop::config::ResolveFlag(::coop::config_registry::rows::possessor_rows_off);
    if (possessorArm && std::strncmp(tag, "kerfusPossessor.", 16) == 0) return true;
    static const bool tardisArm = coop::config::ResolveFlag(::coop::config_registry::rows::screen_visit_sphere_off);
    static const bool strikeArm = coop::config::ResolveEnum(::coop::config_registry::rows::strike_red) == "own_roll";
    if (strikeArm && std::strcmp(tag, "outsideChurch.fireLightningAtPlayer") == 0) return true;
    return (creatureArm && (creatureRow || fixtureRow)) || (fieldArm && fixtureRow) || (mannequinArm && mannequinRow) ||
           (mushroomArm == "no_spawner_row" && mushroomSpawnerRow) || (mushroomArm == "no_spore_row" && mushroomSporeRow) ||
           (tardisArm && tardisRow) || (laserArm && laserRow) || (nisseArm && nisseRow) || (gapArm && gapRow);
}

}  // namespace

uint64_t RefusalCount(const char* tag) {
    for (int i = 0; i < kRowCount; ++i)
        if (std::strcmp(kRows[i].tag, tag) == 0) return g_refused[i];
    return 0;
}

// Refuse only while an active client session exists: the running flag flips true in the session
// start and false in the stop, which every disconnect path reaches; a bare role gate would bleed the
// refusal into single player after the session.
bool IsActiveClientSession() {
    auto* s = g_session.load(std::memory_order_acquire);
    return s && s->running() && s->role() == coop::net::Role::Client;
}

void Install(coop::net::Session* session) {
    g_session.store(session, std::memory_order_release);
    if (g_watched.exchange(true, std::memory_order_acq_rel)) return;
    int watched = 0;
    for (int i = 0; i < kRowCount; ++i) {
        if (LeftOutByRedArm(kRows[i].tag)) {
            UE_LOGI("spawn_authority: red arm -- the row %s is left out", kRows[i].tag);
            continue;
        }
        if (SG::WatchName(*kRows[i].row, kTagBase + i, &OnRowPre, nullptr)) {
            ++watched;
        } else {
            UE_LOGE("spawn_authority: the watch on %ls::%ls did not register -- a client runs it",
                    kRows[i].row->Class(), kRows[i].row->Name());
        }
    }
    UE_LOGI("spawn_authority: %d/%d spawner watches registered by class and name, each live once the game "
            "thread resolves its names; refused only on an active client session", watched, kRowCount);
}

}  // namespace coop::spawn_authority
