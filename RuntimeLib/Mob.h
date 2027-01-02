#pragma once

#include "Base.h"
#include "BattleSystem.h"
#include "Movement.h"

EXTERN_C_BEGIN

enum {
	RUNTIME_MOB_AGGRESSIVE_TYPE_PASSIVE,
	RUNTIME_MOB_AGGRESSIVE_TYPE_AGGRESSIVE,
	RUNTIME_MOB_AGGRESSIVE_TYPE_NATIONONLY,
};

enum {
	RUNTIME_MOB_EVENT_NONE = 0,
	RUNTIME_MOB_EVENT_SPAWN = 1,
	RUNTIME_MOB_EVENT_KILL = 2,
	RUNTIME_MOB_EVENT_DELETE = 3,
	RUNTIME_MOB_EVENT_REVIVE = 4,
	RUNTIME_MOB_MAX_EVENT_COUNT = 4,
};

enum {
	RUNTIME_MOB_ATTACK_TYPE_CONCENTRATE,
	RUNTIME_MOB_ATTACK_TYPE_SELECT,
	RUNTIME_MOB_ATTACK_TYPE_REVENGE,
	RUNTIME_MOB_ATTACK_TYPE_NONE
};

enum {
	RUNTIME_MOB_ATTACK_PATTERN_TYPE_NONE = 0,
	RUNTIME_MOB_ATTACK_PATTERN_TYPE_HP_TRIGGER = 1,
	RUNTIME_MOB_ATTACK_PATTERN_TYPE_SITUATIONAL = 2,
	RUNTIME_MOB_ATTACK_PATTERN_TYPE_BY_REACH = 3,
	RUNTIME_MOB_ATTACK_PATTERN_TYPE_SELECTIVE = 4,
};

enum {
	RUNTIME_MOB_PHASE_NONE,
	RUNTIME_MOB_PHASE_MOVE,
	RUNTIME_MOB_PHASE_FIND_PASSIVE,
	RUNTIME_MOB_PHASE_FIND_AGGRESSIVE,
	RUNTIME_MOB_PHASE_FIND_INFINITE,
	RUNTIME_MOB_PHASE_CHASE_CONCENTRATE,
	RUNTIME_MOB_PHASE_CHASE_SELECT,
	RUNTIME_MOB_PHASE_CHASE_REVENGE,
	RUNTIME_MOB_PHASE_ATTACK_CONCENTRATE,
	RUNTIME_MOB_PHASE_ATTACK_SELECT,
	RUNTIME_MOB_PHASE_ATTACK_REVENGE,

	RUNTIME_MOB_PHASE_DEAD,
	RUNTIME_MOB_PHASE_STUN,
	RUNTIME_MOB_PHASE_CHASE_DUNGEON,
	RUNTIME_MOB_PHASE_REQUEST_HELP,
	RUNTIME_MOB_PHASE_ESCAPE,

	RUNTIME_MOB_PHASE_SPAWN,
	RUNTIME_MOB_PHASE_KILL,

	RUNTIME_MOB_PHASE_COUNT
};

enum {
	RUNTIME_MOB_SUBPHASE_NEUTRAL,
	RUNTIME_MOB_SUBPHASE_AGGRESSIVE,

	RUNTIME_MOB_SUBPHASE_COUNT
};

struct _RTMobSkillData {
	Int32 PhysicalAttackMin;
	Int32 PhysicalAttackMax;
	Int32 Reach;
	Int32 Range;
	Int32 Stance;
	Int32 Distance;
	Int32 DistanceDecreased;
	Int32 Offset;
	Int32 SkillGroup;
	Bool IsDefenseSkill;
	Timestamp Interval;
};

struct _RTMobData {
	Int32 Index;
	Float32 MoveSpeed;
	Float32 ChaseSpeed;
	Float32 Radius;
	Int32 Property;
	Int32 AttackPattern;
	Int32 AggressiveType;
	Int32 Cooperate;
	Int32 Escape;
	Int32 AttackType;
	Int32 Scale;
	Int32 FindCount;
	Int32 FindInterval;
	Int32 MoveInterval;
	Int32 ChaseInterval;
	Int32 AlertRange;
	Int32 AdditionalAlertRange; // TODO: Add calculation for normal and quest dungeon!
	Int32 LimitRangeA;
	Int32 LimitRangeB;
	Int32 Level;
	Int32 HP;
	Int32 Defense;
	Int32 AttackRate;
	Int32 DefenseRate;
	Int32 HpRecharge;
	struct _RTMobSkillData DefaultSkill;
	struct _RTMobSkillData SpecialSkill;
	Int32 AttackSignal;
	Int32 Boss;
	Int32 CanAttack;
	Int32 CanMove;
	Bool IsLootChest;
	Int32 MobKind;
	Bool IsObstacle;
	UInt64 Exp;
};

struct _RTMobPhaseData {
	Int32 Move;
	Int32 Find;
	Int32 Chase;
	Int32 Attack;
	Int32 Dead;
	Int32 Stun;
};

struct _RTMobSpawnData {
	Int32 PatternPartID;
	Int32 MobSpeciesID;
	Int32 AreaX;
	Int32 AreaY;
	Int32 AreaWidth;
	Int32 AreaHeight;
	Int32 SpawnInterval;
	Int32 SpawnCount;
	Int32 SpawnDefault;
	Int32 Grade;
	Int32 Level;
	Int32 MissionGate;
	Int32 PerfectDrop;
	Int32 SpawnTriggerID;
	Int32 KillTriggerID;
	Int32 EventProperty[RUNTIME_MOB_MAX_EVENT_COUNT];
	Int32 EventMobs[RUNTIME_MOB_MAX_EVENT_COUNT];
	Int32 EventInterval[RUNTIME_MOB_MAX_EVENT_COUNT];
	Int32 Type;
	Int32 Min;
	Int32 Max;
	Int32 Authority;
	Int32 ServerMobID;
	Int32 LootDelay;
};

struct _RTMobAggroData {
	Int32 Count;
	RTEntity Entities[RUNTIME_MEMORY_MAX_MOB_AGGRO_COUNT];
	Int64 ReceivedDamage[RUNTIME_MEMORY_MAX_MOB_AGGRO_COUNT];
};

struct _RTMob {
	RTEntity ID;
	RTMobDataRef Data;
	RTEntity DropOwner;
	RTEntity KilledBy; /* quem deu o ultimo golpe (pontos da Missao de Guerra, que o apaga depois de ler) */
	struct _RTMobPhaseData PhaseData;
	Int32 Phase;
	Int32 SubPhase;
	Bool IsSpawned;
	Bool IsKilled;
	Bool IsDead;
	Bool IsInfiniteSpawn;
	Bool IsPermanentDeath;
	Bool SuppressKillTrigger; /* dungeon DELETE action: remove without firing TrgIdxKill */
	Bool IsChasing;
	Bool IsReturning;
	RTPosition Home;
	Bool IsWall;
	Bool IsAttacked;
	UInt8 WarNation; /* Missao de Guerra: nacao dona (0 neutro, 1 Capella, 2 Procyon); vai no S2C 202 +0x21 e escolhe o modelo (nation_mob_set) */
	UInt8 WarOnlyNation; /* Bau do Legado: so esta nacao o quebra; 0 = sem restricao */
	Bool NoDrop; /* nada das tabelas de drop: quem o criou solta os itens */
	Int32 WanderRadius; /* passeio em volta de Home nas areas de spawn pequenas; 0 = RUNTIME_MOB_WANDER_RADIUS */
	Int32 RemainingFindCount;
	Int32 RemainingSpawnCount;
	Timestamp SpawnTimestamp;
	Timestamp DespawnTimestamp;
	Timestamp EscapeTimestamp;
	Timestamp PhaseTimeout;
	Timestamp NextTimestamp;
	Timestamp EventSpawnTimestamp;
	Timestamp EventDespawnTimestamp;
	Int32 EventSourceMobIndex;
	Int32 EventActionType;
	Timestamp ControlUntil; // stunned/down/immobilized by a skill until then: the latest of ControlEffectUntil (RTMobApplySkillBfx)
	Timestamp ControlEffectUntil[4]; // per effect, several at once: stun, down, knock back, immobility

	RTMobSkillDataRef ActiveSkill;
	struct {
		Bool Started;
		Timestamp ImpactAt;
		UInt32 PatternID;
		Int32 Radius;
		RTPosition Origin;
	} MarkedAttack;

	Timestamp NextPhaseTimestamp;
	Int32 HPTriggerThreshold;
	Int32 BoostLevel;
	Int32 BoostAttackPercent;

	struct _RTMobSpawnData Spawn;
	struct _RTMobAggroData Aggro;
    struct _RTMovement Movement;
	struct _RTBattleAttributes Attributes;
};

struct _RTMobTable {
	Int32 Count;
    Int32 Capacity;
    struct _RTMob* Mobs;
};

RTMobRef RTMobTableAppend(RTMobTableRef Table);
Void RTMobTableCopy(RTMobTableRef Destination, RTMobTableRef Source);
Void RTMobTableDestroy(RTMobTableRef Table);

Void RTMobInit(
	RTRuntimeRef Runtime,
	RTMobRef Mob
);

Void RTMobApplyDamage(
	RTRuntimeRef Runtime,
	RTWorldRef World,
	RTMobRef Mob,
	RTEntity Source,
	Int32 Damage
);

/* Passeio do mob: ate RUNTIME_MOB_WANDER_RADIUS quadrados da posicao atual, dentro da area de spawn (oficial: 3 a 5 quadrados,
 * captura 20261107-103531). Fora da area, anda em direcao a ela. */
#define RUNTIME_MOB_WANDER_RADIUS 5
Void RTMobWanderTarget(RTMobRef Mob, Int32* Seed, Int32* X, Int32* Y);

/* Control effects of player skills on monsters. Type sent in the target record of the S2C 174 (client 0x140979A70): 2 = down
 * (official capture 20261107-103531, Golpe Letal), 3 = knock back with the new position, 4 = stun (not confirmed in a capture);
 * immobility is applied on the server only. Bosses are not affected. */
enum {
	RUNTIME_BFX_TYPE_NONE = 0,
	RUNTIME_BFX_TYPE_DOWN = 2,
	RUNTIME_BFX_TYPE_KNOCK_BACK = 3,
	RUNTIME_BFX_TYPE_STUN = 4,
};
#define RUNTIME_BFX_DOWN_DURATION_MS 1500
#define RUNTIME_BFX_KNOCK_BACK_DURATION_MS 1000
#define RUNTIME_BFX_DEFAULT_DURATION_MS 2000
#define RUNTIME_BFX_KNOCK_BACK_TILES 2

struct _RTBfxResult {
	Int32 Type;
	Int32 Duration;
	Int32 PositionX;
	Int32 PositionY;
};

/* Chance in percent (0..100) of the control effect of the skill at that level */
Int32 RTSkillBfxChance(RTCharacterSkillDataRef Skill, Int32 SkillLevel);

/* Rolls (Roll 0..99) and applies the control effect of the skill: the monster stops (movement cancelled) and does nothing until
 * the effect ends; knock back moves it away from the attacker. False when nothing happened. */
Bool RTMobApplySkillBfx(RTRuntimeRef Runtime, RTWorldRef World, RTMobRef Mob, RTCharacterSkillDataRef Skill, Int32 SkillLevel,
	Int32 AttackerX, Int32 AttackerY, Int32 Roll, Timestamp Now, struct _RTBfxResult* Result);

Bool RTMobIsControlled(RTMobRef Mob, Timestamp Now);

/* One effect still active (RUNTIME_BFX_TYPE_STUN/DOWN/KNOCK_BACK, NONE = immobility); several can be active at once */
Bool RTMobHasControl(RTMobRef Mob, Int32 Type, Timestamp Now);

Void RTMobUpdate(
	RTRuntimeRef Runtime,
	RTWorldRef World,
	RTMobRef Mob
);


Bool RTMobCanRespawn(RTMobRef Mob);

Bool RTMobIsAlive(RTMobRef Mob);

/* Missao de Guerra: Guardiao/Barreira da propria nacao (nao ataca nem recebe dano dela). Mob comum ou neutro: false. */
Bool RTMobIsWarAlly(RTMobRef Mob, Int32 Nation);


EXTERN_C_END
