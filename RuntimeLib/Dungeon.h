#pragma once

#include "Base.h"
#include "Constants.h"
#include "Drop.h"
#include "Item.h"
#include "Mob.h"

EXTERN_C_BEGIN

enum {
	RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_SPAWN = 1,
	RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_KILL = 2,
	RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_REVIVE = 3,
	RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_DELETE = 4,
	RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_CHANGE = 5,
	RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_EVENT_CALL = 6,
	RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_SOFT_DELETE = 7,
	RUNTIME_DUNGEON_TRIGGER_ACTION_TYPE_KILL_BY_LINK_MOB = 9,
};

enum {
	RUNTIME_DUNGEON_TIME_CONTROL_EVENT_SPAWN = 1,
	RUNTIME_DUNGEON_TIME_CONTROL_EVENT_DESPAWN = 2,
};

/* Painel de ondas (cont2 dungeon_timer: 4276 timer_type 1, 4338 timer_type 2). Cada etapa muda o painel quando o mob MobIndex
   faz Event (1 spawn, 2 despawn): S2C 2542 {Type 1 WAIT, 2 WAVE, 3 BOSS, 0 esconde; Interval ms}. ItemID = contador S2C 2552. */
enum {
	RUNTIME_DUNGEON_MAX_TIMER_COUNT = 64,
	RUNTIME_DUNGEON_TIMER_TYPE_HIDE = 0,
};

struct _RTDungeonTimer {
	Int32 Type;
	Int32 MobIndex;
	Int32 Event;
	Int32 Interval;
};

struct _RTDungeonTriggerData {
	Int32 DungeonID;
	Int32 TriggerID;
	Int32 TriggerType;
	Int32 TriggerNpcID;
	Int32 ActionGroupID;
	Int32 LiveMobCount;
	Int32 DeadMobCount;
	Int32 LiveMobs[RUNTIME_DUNGEON_TRIGGER_MAX_MOB_COUNT];
	Int32 DeadMobs[RUNTIME_DUNGEON_TRIGGER_MAX_MOB_COUNT];
};

struct _RTDungeonTriggerActionData {
	Int32 DungeonID;
	Int32 ActionGroupID;
	Int32 ActionType;
	Int32 TargetID;
	//Int32 SpawnInterval;
	//Int32 SpawnCount;
	Timestamp Delay;
	Bool RandomSpawn; /* EP36 TgtAction=10: spawn candidate; the group's [RandomSpawn] rule picks Min..Max of them. */
};

/* Our rule (quest_dungeon_wave_sequence.xml), not official: wave markers that no data spawns (4372). */
enum {
	RUNTIME_DUNGEON_MAX_WAVE_COUNT = 32,
	RUNTIME_DUNGEON_WAVE_SPAWN_TIMEOUT_MS = 30000,
};

struct _RTDungeonRandomSpawnRule {
	Int32 ActionGroupID;
	Int32 Min;
	Int32 Max;
};

struct _RTDungeonPendingAction {
	Timestamp DueAt;
	Int32 ActionIndex;
};

struct _RTDungeonDropItem {
	Int32 MobSpeciesID; // 0 means the dungeon's level-filtered common pool
	Int32 MinMobLevel;
	Int32 MaxMobLevel;
	Int32 MaxItemOptions;
	Int32 MinDropCount; // itens separados no chao por sorteio (XML DropCount/DropCountMax); 0 = 1 item
	Int32 MaxDropCount;
	struct _RTDropItem Item;
};

struct _RTDungeonTimeControl {
	Int32 MobIndex;
	Int32 Event;
	Int32 TimeValue;
	Bool Once;
};

#define RUNTIME_MEMORY_MAX_DUNGEON_TIME_CONTROL_COUNT 4096
#define RUNTIME_DUNGEON_MAX_GATE_CELL_COUNT 64

struct _RTDungeonGateCell {
	Int32 X;
	Int32 Y;
};

struct _RTDungeonGateControl {
	Int32 DungeonID;
	Int32 MobIndex;
	Int32 GuardMobIndexPlusOne; // zero means the gate has no explicit guard mapping
	Int32 CellCount;
	struct _RTDungeonGateCell Cells[RUNTIME_DUNGEON_MAX_GATE_CELL_COUNT];
};

/* "Difícil" (DungeonBoost.scp, EP36 server data; limits from EP42 cont3 dungeon_boost_limit): the step
   (elite base + chosen step, up to the dungeon limit) picks a level from Levels; each formula adds
   Value*level to a mob stat (ValueType 1 = absolute, 2 = percent of the base value). */
enum {
	RUNTIME_DUNGEON_BOOST_PARAM_LEVEL,
	RUNTIME_DUNGEON_BOOST_PARAM_HP,
	RUNTIME_DUNGEON_BOOST_PARAM_ATTACK_RATE,
	RUNTIME_DUNGEON_BOOST_PARAM_DEFENSE_RATE,
	RUNTIME_DUNGEON_BOOST_PARAM_DEFENSE,
	RUNTIME_DUNGEON_BOOST_PARAM_ATTACK,
	RUNTIME_DUNGEON_BOOST_PARAM_EXP,
	RUNTIME_DUNGEON_BOOST_PARAM_EVASION,
	RUNTIME_DUNGEON_BOOST_PARAM_DAMAGE_REDUCTION,
	RUNTIME_DUNGEON_BOOST_PARAM_ACCURACY,
	RUNTIME_DUNGEON_BOOST_PARAM_PENETRATION,
	RUNTIME_DUNGEON_BOOST_MAX_LEVEL_COUNT = 32,
	RUNTIME_DUNGEON_BOOST_MAX_FORMULA_COUNT = 32,
	RUNTIME_DUNGEON_BOOST_MAX_LIMIT_COUNT = 64,
};

struct _RTDungeonBoostFormula {
	Int32 Param;
	Int32 Value;
	Int32 ValueType;
};

struct _RTDungeonBoostLimit {
	Int32 DungeonID;
	Int32 Limit;
};

struct _RTDungeonBoostData {
	Int32 LevelCount;
	Int32 Levels[RUNTIME_DUNGEON_BOOST_MAX_LEVEL_COUNT];
	Int32 FormulaCount;
	struct _RTDungeonBoostFormula Formulas[RUNTIME_DUNGEON_BOOST_MAX_FORMULA_COUNT];
	Int32 LimitCount;
	struct _RTDungeonBoostLimit Limits[RUNTIME_DUNGEON_BOOST_MAX_LIMIT_COUNT];
};

struct _RTDungeonData {
	Int32 DungeonType;
	Int32 CreateType;
	Int32 EntryType;
	Int32 PlayerType;
	Int32 MaxPlayerCount;
	Int32 ObjectCount;
	RTItem EntryItem;
	UInt32 EntryItemOption;
	Int32 RemoveItem;
	Int32 EntryConditionLevel;
	Int32 EntryConditionClass[2];
	Int32 EntryWarpID;
	Int32 FailWarpNpcID;
	Int32 DeadWarpID;
	Int32 DungeonID;
	Int32 PenaltyValue;
	Int32 PatternPartCount;
	Int32 PatternPartIndices[RUNTIME_DUNGEON_MAX_PATTERN_PART_COUNT];
	Int32 Reward[8];
	Int32 SuccessWarpNpcID;
	Int32 WorldID;
	Char MapFile[MAX_PATH];
	Int32 NextDungeonID;
	Int32 WarpNpcSetID;
	Int32 UseOddCircleCount;
	Int32 UseVeradrixCount;
	Int32 IsElite;
	Int32 EliteDungeonBoost;
	Int32 MissionTimeout;
	Bool ImportedTriggers;
	Int32 StartKillMobCount;
	Int32 StartKillMobIndices[16];
	Int32 ClearConditionMobCount;
	Int32 ClearConditionMobIndices[16];
	Bool ClearConditionRequiresKill;
	Int32 RandomSpawnRuleCount;
	struct _RTDungeonRandomSpawnRule RandomSpawnRules[16];
	Int32 WaveMarkerCount;
	Int32 WaveMarkers[RUNTIME_DUNGEON_MAX_WAVE_COUNT];
	Int32 WaveGroups[RUNTIME_DUNGEON_MAX_WAVE_COUNT];
	Int32 WaveFinalMob;
	Int32 TriggerCount;
	Int32 TriggerCapacity;
	RTDungeonTriggerDataRef TriggerData;
	Int32 TriggerActionCount;
	Int32 TriggerActionCapacity;
	RTDungeonTriggerActionDataRef TriggerActionData;
	Bool SuppressCurrencyDrops;
	Int32 DropItemCount;
	Int32 DropItemCapacity;
	struct _RTDungeonDropItem* DropItems;
	Int32 TimeControlCount;
	Int32 TimeControlCapacity;
	struct _RTDungeonTimeControl* TimeControls;
	Int32 GateControlCount;
	Int32 GateControlCapacity;
	struct _RTDungeonGateControl* GateControls;
	UInt32 TimerItemID;
	Int32 TimerCount;
	struct _RTDungeonTimer Timers[RUNTIME_DUNGEON_MAX_TIMER_COUNT];
	Int32 RewardDP;
	Bool HasSpawnRotation;
};

struct _RTQuestUnitItemData {
	RTItem Item;
	Int32 Count;
	Int32 MaxCount;
};

struct _RTQuestUnitMobData {
	Int32 MobID;
	Int32 Count;
	Int32 MaxCount;
};

struct _RTQuestDungeonPatternPartData {
	Int32 ID;
	Int32 Type;
	Int32 CreateMethod;
	Int32 MissionNpcID;
	Int32 Mesh[2];
	Int32 MissionGate[2];
	Int32 MissionItemCount;
	Int32 MissionMobCount;
	struct _RTQuestUnitItemData MissionItems[RUNTIME_MAX_QUEST_COUNTER_COUNT];
	struct _RTQuestUnitMobData MissionMobs[RUNTIME_MAX_QUEST_COUNTER_COUNT];
};

struct _RTMissionDungeonPatternPartData {
	Int32 ID;
	Int32 MissionNpcID;
	Int32 MissionMobCount;
	struct _RTQuestUnitMobData MissionMobs[RUNTIME_MAX_QUEST_COUNTER_COUNT];
	struct _RTMobTable MobTable;
	Bool HasMesh; /* cont.enc pp mesh="x:y": the room is the 32x32 block of the world atlas at (MeshX, MeshY) */
	Int32 MeshX;
	Int32 MeshY;
};

Bool RTLocomotivaPilotEnabled(Void);

enum { RUNTIME_DUNGEON_ROOM_SIZE = 32 };
/* Builds the instance tiles of a mesh room: all walls except (0..31, 0..31), copied from the template atlas. */
Void RTDungeonApplyPatternPartMesh(RTRuntimeRef Runtime, RTWorldRef World, RTMissionDungeonPatternPartDataRef Part);

Bool RTDungeonStart(
	RTRuntimeRef Runtime,
	RTWorldRef World
);

Void RTDungeonWaveReset(RTWorldRef World);
/* Mob index to spawn now (next wave marker, or the final objective mob), or -1; advances the instance wave state. */
Int32 RTDungeonWaveNextSpawn(RTRuntimeRef Runtime, RTWorldRef World, RTDungeonDataRef DungeonData, Timestamp Now);

/* Bit i set = candidate i spawns; picks a random count in Min..Max (clamped to CandidateCount <= 64). */
UInt64 RTDungeonRandomSpawnMask(Int32* Seed, Int32 CandidateCount, Int32 Min, Int32 Max);

/* Boost step of a new instance: elite base (elite_dungeon_boost) + Requested clamped to the dungeon limit. */
Int32 RTDungeonBoostStep(RTRuntimeRef Runtime, RTDungeonDataRef DungeonData, Int32 Requested);
/* Scales a freshly initialized mob (after RTMobInit) for the instance boost step. */
Void RTMobApplyDungeonBoost(RTRuntimeRef Runtime, RTMobRef Mob, Int32 Step);

/* [ClearCondition]: every listed MobIdx that is spawned (or spawns by default) must be dead. */
Bool RTDungeonClearConditionMet(RTRuntimeRef Runtime, RTWorldRef World, RTDungeonDataRef DungeonData);
Bool RTDungeonCanEnd(RTRuntimeRef Runtime, RTWorldRef World);
Void RTDungeonComplete(RTRuntimeRef Runtime, RTWorldRef World);

Bool RTDungeonEnd(
	RTRuntimeRef Runtime,
	RTWorldRef World
);

Void RTDungeonFail(RTRuntimeRef Runtime, RTWorldRef World);

Void RTDungeonUpdate(
	RTRuntimeRef Runtime,
	RTWorldRef World,
	Timestamp Now
);

/* Pausar Calabouco (S2C 2137, receptor 0x14089D398): 0 = pausou, 1 = falha (msg 1516), 2 = menos de 1 min desde a ultima
   retomada (msg 1515). So solo, instancia ativa e com tempo. Pausada, a instancia nao anda (mobs, acoes, ondas); a retomada
   soma o tempo pausado ao prazo e aos temporizadores. */
enum {
	RUNTIME_DUNGEON_PAUSE_OK = 0,
	RUNTIME_DUNGEON_PAUSE_FAILED = 1,
	RUNTIME_DUNGEON_PAUSE_COOLDOWN = 2,
};
#define RUNTIME_DUNGEON_PAUSE_COOLDOWN_MS 60000

Int32 RTDungeonPause(RTRuntimeRef Runtime, RTWorldRef World, Timestamp Now);
Bool RTDungeonResume(RTRuntimeRef Runtime, RTWorldRef World, Timestamp Now);

/* Instancia guardada: solo, ativa e com tempo, o dono sai (logout/troca de canal) e ela fica 10 min reservada para ele, com o
   tempo da missao correndo; a volta pelo portao ou pelo menu reaproveita (S2C 290 = 1 e o 301 com o restante, oficial). */
#define RUNTIME_DUNGEON_HOLD_MS (10 * 60 * 1000)
/* Guarda e PAUSA (regra do usuario, 22/11): X/Y = onde o dono estava, a volta o poe ali */
Bool RTDungeonHold(RTWorldRef World, Int32 Key, Int32 X, Int32 Y, Timestamp Now);
/* Ate quando a volta vale: o menor entre o prazo da guarda e o fim do tempo da missao (0 = nao guardada) */
Timestamp RTDungeonHoldDeadline(RTWorldRef World);
RTWorldRef RTRuntimeFindHeldDungeon(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 DungeonID, Timestamp Now);
/* Entrega a instancia guardada ao personagem que voltou (dono novo, guarda desfeita) */
Void RTDungeonTakeHeld(RTRuntimeRef Runtime, RTWorldRef World, RTCharacterRef Character);
/* Guarda vencida sem ninguem dentro: a instancia fecha (equivale ao tempo esgotado) */
Bool RTDungeonExpireHold(RTRuntimeRef Runtime, RTWorldRef World, Timestamp Now);

/* Instancia em andamento do grupo do personagem para esta dungeon (NULL = nao ha, dungeon de 1 jogador, cheia ou ja concluida) */
RTWorldRef RTRuntimeFindPartyDungeon(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 DungeonID, Timestamp Now);
/* Alguem do grupo vai entrar: desfaz a guarda e a pausa */
Void RTDungeonPrepareJoin(RTRuntimeRef Runtime, RTWorldRef World);
/* Jogador que ja pagou a entrada desta instancia (NULL = ainda nao); Add inclui */
struct _RTDungeonMember* RTDungeonGetMember(RTWorldRef World, UInt32 CharacterIndex, Bool Add);

Bool RTDungeonIsPatternPartCompleted(
	RTRuntimeRef Runtime,
	RTWorldRef World
);

Bool RTDungeonStartNextPatternPart(
	RTRuntimeRef Runtime,
	RTWorldRef World
);

Bool RTDungeonTriggerEvent(
	RTRuntimeRef Runtime,
	RTWorldRef World,
	Int32 TriggerID
);

Bool RTDungeonTriggerActionGroup(
	RTRuntimeRef Runtime,
	RTWorldRef World,
	Int32 ActionGroupID
);

Bool RTDungeonTriggerNpc(
	RTRuntimeRef Runtime,
	RTWorldRef World,
	Int32 NpcID
);

Bool RTDungeonApplyTimeControl(
	RTRuntimeRef Runtime,
	RTWorldRef World,
	RTMobRef Mob,
	Int32 Event
);

/* Painel de ondas: zera no inicio (manda o contador 0), avanca pela lista quando um mob da proxima etapa faz o evento, esconde no
   fim e soma itens coletados (TimerItemID). */
Void RTDungeonTimerStart(RTRuntimeRef Runtime, RTWorldRef World);
Void RTDungeonTimerOnMobEvent(RTRuntimeRef Runtime, RTWorldRef World, RTMobRef Mob, Int32 Event);
Void RTDungeonTimerStop(RTRuntimeRef Runtime, RTWorldRef World);
Bool RTDungeonTimerAddItem(RTRuntimeRef Runtime, RTWorldRef World, UInt32 ItemID, Int32 Count);

struct _RTDungeonGateControl* RTDungeonGetGateControl(
	RTDungeonDataRef DungeonData,
	Int32 MobIndex
);

/* Index of a dungeon instance in Runtime->Dungeons, or -1. */
Int32 RTDungeonInstanceIndex(RTRuntimeRef Runtime, RTWorldRef World);

/* Test bot event log entry for a dungeon instance; no-op unless [TestBot] EventLog is open. */
Void RTDungeonEmitEvent(RTRuntimeRef Runtime, RTWorldRef World, CString Type, CString Format, ...);

Bool RTDungeonIsChaosEntranceGate(Int32 DungeonID, Int32 MobIndex);
Int32 RTDungeonChaosArenaChestSpecies(Int32 DungeonID);
Void RTDungeonFinishChaosArenaWaves(RTRuntimeRef Runtime, RTWorldRef World, RTMobRef Boss);
Bool RTDungeonChaosEntranceBlocksExit(Int32 DungeonID, Int32 FromX, Int32 ToX);
Bool RTDungeonChaosEntranceBlocksAttack(Int32 DungeonID, Int32 MobIndex, Int32 AttackerX);
Void RTDungeonApplyGateCollision(
	RTRuntimeRef Runtime,
	RTWorldRef World,
	RTMobRef Mob,
	Bool Block
);

EXTERN_C_END
