#pragma once

#include "Base.h"
#include "Constants.h"

EXTERN_C_BEGIN

#pragma pack(push, 1)

enum {
    RUNTIME_ATTACK_TYPE_CRITICAL = 1,
    RUNTIME_ATTACK_TYPE_NORMAL,
    RUNTIME_ATTACK_TYPE_MISS,
    RUNTIME_ATTACK_TYPE_ABSORB,
	RUNTIME_ATTACK_TYPE_BLOCK,
};

enum {
	RUNTIME_BATTLE_SKILL_TYPE_SWORD,
	RUNTIME_BATTLE_SKILL_TYPE_MAGIC,
};

enum {
    RUNTIME_ATTRIBUTE_HP_MAX,
	RUNTIME_ATTRIBUTE_HP_CURRENT,
	RUNTIME_ATTRIBUTE_MP_MAX,
    RUNTIME_ATTRIBUTE_MP_CURRENT,
	RUNTIME_ATTRIBUTE_SP_MAX,
    RUNTIME_ATTRIBUTE_SP_CURRENT,
	RUNTIME_ATTRIBUTE_BP_MAX,
    RUNTIME_ATTRIBUTE_BP_CURRENT,
	RUNTIME_ATTRIBUTE_ATTACK,
	RUNTIME_ATTRIBUTE_MAGIC_ATTACK,
	RUNTIME_ATTRIBUTE_ATTACK_RATE,
    RUNTIME_ATTRIBUTE_CRITICAL_RATE_MAX,
	RUNTIME_ATTRIBUTE_CRITICAL_RATE,
	RUNTIME_ATTRIBUTE_CRITICAL_DAMAGE,
	RUNTIME_ATTRIBUTE_SWORD_SKILL_AMP,
	RUNTIME_ATTRIBUTE_MAGIC_SKILL_AMP,
	RUNTIME_ATTRIBUTE_ACCURACY,
	RUNTIME_ATTRIBUTE_PENETRATION,
	RUNTIME_ATTRIBUTE_ADD_DAMAGE,
	RUNTIME_ATTRIBUTE_MIN_DAMAGE,
	RUNTIME_ATTRIBUTE_IGNORE_EVASION,
	RUNTIME_ATTRIBUTE_FINAL_DAMAGE_INCREASED,
	RUNTIME_ATTRIBUTE_IGNORE_DAMAGE_REDUCTION,
	RUNTIME_ATTRIBUTE_IGNORE_RESIST_CRITICAL_RATE,
	RUNTIME_ATTRIBUTE_IGNORE_RESIST_CRITICAL_DAMAGE,
	RUNTIME_ATTRIBUTE_IGNORE_RESIST_SKILL_AMP,
	RUNTIME_ATTRIBUTE_IGNORE_RESIST_DOWN,
	RUNTIME_ATTRIBUTE_IGNORE_RESIST_KNOCK_BACK,
	RUNTIME_ATTRIBUTE_IGNORE_RESIST_STUN,
	RUNTIME_ATTRIBUTE_NORMAL_ATTACK_DAMAGE_UP,
	RUNTIME_ATTRIBUTE_CANCEL_IGNORE_PENETRATION,
	RUNTIME_ATTRIBUTE_DEFENSE,
	RUNTIME_ATTRIBUTE_DEFENSE_RATE,
	RUNTIME_ATTRIBUTE_EVASION,
	RUNTIME_ATTRIBUTE_DAMAGE_REDUCTION,
	RUNTIME_ATTRIBUTE_RESIST_CRITICAL_RATE,
	RUNTIME_ATTRIBUTE_RESIST_CRITICAL_DAMAGE,
	RUNTIME_ATTRIBUTE_RESIST_STUN,
	RUNTIME_ATTRIBUTE_RESIST_DOWN,
	RUNTIME_ATTRIBUTE_RESIST_KNOCK_BACK,
	RUNTIME_ATTRIBUTE_RESIST_UNMOVABLE,
	RUNTIME_ATTRIBUTE_RESIST_SKILL_AMP,
	RUNTIME_ATTRIBUTE_RESIST_SUPPRESSION,
	RUNTIME_ATTRIBUTE_RESIST_SILENCE,
	RUNTIME_ATTRIBUTE_IGNORE_PENETRATION,
	RUNTIME_ATTRIBUTE_IGNORE_ACCURACY,
	RUNTIME_ATTRIBUTE_CANCEL_IGNORE_DAMAGE_REDUCTION,
	RUNTIME_ATTRIBUTE_CANCEL_IGNORE_EVASION,
	RUNTIME_ATTRIBUTE_FINAL_DAMAGE_DECREASED,
	RUNTIME_ATTRIBUTE_ABSORB_RATE_HP,
	RUNTIME_ATTRIBUTE_ABSORB_LIMIT_HP,
	RUNTIME_ATTRIBUTE_AUTO_HEAL_HP,
	RUNTIME_ATTRIBUTE_ABSORB_RATE_MP,
	RUNTIME_ATTRIBUTE_ABSORB_LIMIT_MP,
	RUNTIME_ATTRIBUTE_AUTO_HEAL_MP,
	RUNTIME_ATTRIBUTE_MOVEMENT_SPEED,
	RUNTIME_ATTRIBUTE_INCREASE_BATTLE_MODE_DURATION,
	RUNTIME_ATTRIBUTE_INCREASE_AURA_MODE_DURATION,
	RUNTIME_ATTRIBUTE_BOOST_RESTORATION_HP,
	RUNTIME_ATTRIBUTE_DECREASE_BP_CONSUMPTION,

	RUNTIME_ATTRIBUTE_EXP,

	/* Only against monsters (BM2/BM3 tooltips: PVE Defesa, PVE Evasao, PVE Reducao de Danos; force effects 155, 191, 156) */
	RUNTIME_ATTRIBUTE_PVE_DEFENSE,
	RUNTIME_ATTRIBUTE_PVE_EVASION,
	RUNTIME_ATTRIBUTE_PVE_DAMAGE_REDUCTION,

	/* Tambem so contra monstros (treino da Asa, ForceWing.enc): 181 Todos os Ataques, 153 Tecnica Amp, 158 Dano Critico, 163 Perfuracao,
	   199 Dano de Ataque Normal UP, 203 Dano Adicional, 205 Ignorar Reducao de Dano, 157 Ignorar Perfuracao (defesa) */
	RUNTIME_ATTRIBUTE_PVE_ATTACK,
	RUNTIME_ATTRIBUTE_PVE_SKILL_AMP,
	RUNTIME_ATTRIBUTE_PVE_CRITICAL_DAMAGE,
	RUNTIME_ATTRIBUTE_PVE_PENETRATION,
	RUNTIME_ATTRIBUTE_PVE_NORMAL_ATTACK_DAMAGE_UP,
	RUNTIME_ATTRIBUTE_PVE_ADD_DAMAGE,
	RUNTIME_ATTRIBUTE_PVE_IGNORE_DAMAGE_REDUCTION,
	RUNTIME_ATTRIBUTE_PVE_IGNORE_PENETRATION,
	RUNTIME_ATTRIBUTE_AUTO_HEAL_SP,
	RUNTIME_ATTRIBUTE_PVP_SKILL_AMP,
	RUNTIME_ATTRIBUTE_PVP_CRITICAL_DAMAGE,

	/* So contra monstros, forcas 180-217 do Dominio Mitico/Asa. Nomes do cliente EP42: msg.enc <word id = codigo + 2091>
	   (conferido pela janela do Mitico: 194 "PVP Reducao de Dano" +6 e 204 "PVP Cancelar Ignorar Reducao de Dano" +12) */
	RUNTIME_ATTRIBUTE_PVE_PHYSICAL_ATTACK,              /* 180 PVE Ataque */
	RUNTIME_ATTRIBUTE_PVE_ATTACK_RATE,                  /* 183 PVE Precisao */
	RUNTIME_ATTRIBUTE_PVE_CRITICAL_RATE,                /* 185 PVE Taxa Critica */
	RUNTIME_ATTRIBUTE_PVE_ACCURACY,                     /* 187 PVE Acerto */
	RUNTIME_ATTRIBUTE_PVE_BLOCK,                        /* 193 PVE Bloqueio (defensor) */
	RUNTIME_ATTRIBUTE_PVE_FINAL_DAMAGE_DECREASED,       /* 197 PVE Dano Reduzido Final (defensor) */
	RUNTIME_ATTRIBUTE_PVE_FINAL_DAMAGE_INCREASED,       /* 201 PVE Dano Final UP */
	RUNTIME_ATTRIBUTE_PVE_CANCEL_IGNORE_DAMAGE_REDUCTION, /* 205 PVE Cancelar Ignorar Reducao de Dano (defensor) */
	RUNTIME_ATTRIBUTE_PVE_IGNORE_RESIST_CRITICAL_DAMAGE, /* 207 PVE Ignorar Resist Dano Critico */
	RUNTIME_ATTRIBUTE_PVE_CANCEL_IGNORE_PENETRATION,    /* 209 PVE Cancelar Ignorar Perfuracao (defensor) */
	RUNTIME_ATTRIBUTE_PVE_IGNORE_ACCURACY,              /* 211 PVE Ignorar Acerto (defensor) */
	RUNTIME_ATTRIBUTE_PVE_IGNORE_BLOCK,                 /* 213 PVE Ignorar Bloqueio */
	RUNTIME_ATTRIBUTE_PVE_IGNORE_RESIST_SKILL_AMP,      /* 215 PVE Ignorar Resist Tecnica Amp */

	/* Nomes pela tabela do cliente 0x1406D9FA0 (words 2310, 2596, 2598, 2602 e 2603) */
	RUNTIME_ATTRIBUTE_PVE_IGNORE_RESIST_CRITICAL_RATE,  /* 219 PVE Ignorar Resist Taxa Critica */
	RUNTIME_ATTRIBUTE_PVE_RESIST_CRITICAL_RATE,         /* 228 PVE Resistencia a Taxa Critica (defensor) */
	RUNTIME_ATTRIBUTE_PVE_RESIST_CRITICAL_DAMAGE,       /* 230 PVE Resistencia a Dano Critico (defensor) */
	RUNTIME_ATTRIBUTE_ELITE_ADD_DAMAGE,                 /* 234 Adicional Dano Monstro Elite */
	RUNTIME_ATTRIBUTE_BOSS_ADD_DAMAGE,                  /* 235 Monstro chefe add. Dano */
	RUNTIME_ATTRIBUTE_PARTY_EXP_PERCENT,                /* 106 Bonus de EXP em Grupo (%), so com outro membro por perto */
	RUNTIME_ATTRIBUTE_EXP_PERCENT,                      /* 107 Bonus de EXP (%) */

	RUNTIME_ATTRIBUTE_COUNT
};

struct _RTBattleStyleLevelFormulaData {
	Int32 BattleStyleIndex;
	Int32 BaseHP;
	Int32 DeltaHP;
	Int32 BaseMP;
	Int32 DeltaMP;
};

struct _RTBattleStyleClassFormulaData {
	Int32 BattleStyleIndex;
	Int32 Attack[2];
	Int32 MagicAttack[2];
	Int32 Defense[2];
	Int32 AttackRate[2];
	Int32 DefenseRate[2];
	Int32 DamageReduction[2];
	Int32 Accuracy[2];
	Int32 Penetration[2];
	Int32 AccuracyPenalty[2];
	Int32 PenetrationPenalty[2];
};

struct _RTBattleStyleSlopeData {
	Int32 Penalty;
	Int32 Slope;
	Int32 Intercept;
};

struct _RTBattleStyleSlopeFormulaData {
	Int32 SlopeID;
	Int32 SlopeCount;
	struct _RTBattleStyleSlopeData Slopes[RUNTIME_MEMORY_MAX_SLOPE_DATA_COUNT];
};

struct _RTBattleStyleStatsFormulaData {
	Int32 BattleStyleIndex;
	Int32 Attack[3];
	Int32 AttackSlopeID;
	Int32 MagicAttack[3];
	Int32 MagicAttackSlopeID;
	Int32 DamageReduction[3];
	Int32 DamageReductionSlopeID;
	Int32 Evasion[3];
	Int32 EvasionSlopeID;
	Int32 AttackRate[3];
	Int32 AttackRateSlopeID;
	Int32 DefenseRate[3];
	Int32 DefenseRateSlopeID;
	Int32 ResistCriticalRate[3];
	Int32 ResistCriticalRateSlopeID;
	Int32 ResistSkillAmp[3];
	Int32 ResistSkillAmpSlopeID;
	Int32 ResistCriticalDamage[3];
	Int32 ResistCriticalDamageSlopeID;
	Int32 ResistUnmovable[3];
	Int32 ResistUnmovableSlopeID;
	Int32 ResistStun[3];
	Int32 ResistStunSlopeID;
	Int32 ResistDown[3];
	Int32 ResistDownSlopeID;
	Int32 ResistKnockback[3];
	Int32 ResistKnockbackSlopeID;
	Int32 HP[3];
	Int32 HPSlopeID;
	Int32 MP[3];
	Int32 MPSlopeID;
	Int32 IgnorePenetration[3];
	Int32 IgnorePenetrationSlopeID;
};

struct _RTBattleStyleRankData {
	Int32 Level;
	Int32 ConditionSTR;
	Int32 ConditionDEX;
	Int32 ConditionINT;
	Int32 SkillIndex[2];
	Int32 SkillSlot[2];
};

struct _RTBattleStyleSkillRankData {
	Int32 SkillRank;
	Int32 SkillLevelExp;
};

struct _RTBattleStyleSkillFormulaData {
	Int32 BattleStyleIndex;
	Int32 SkillRankCount;
	struct _RTBattleStyleSkillRankData SkillRanks[RUNTIME_MEMORY_MAX_SKILL_RANK_DATA_COUNT];
};

struct _RTBattleStyleRankFormulaData {
	Int32 BattleStyleIndex;
	Int32 RankCount;
	struct _RTBattleStyleRankData Ranks[RUNTIME_MEMORY_MAX_BATTLE_RANK_DATA_COUNT];
};

struct _RTBattleAttributes {
	Int32 Seed;
	Timestamp AttackTimeout;
	Bool IsCharacter;
	Int32 Values[RUNTIME_ATTRIBUTE_COUNT];
};

struct _RTFinalBattleAttributes {
	Int32 Attack;
	Int32 Defense;
	Int32 CriticalDamage;
	Int32 SkillAmp;
	Int32 AddDamage;
	Int32 MinDamage;
	Int32 NormalDamageAmp;
	Int32 FinalDamageAmp;
	Int32 CriticalRate;
	Int32 MissRate;
	Int32 BlockRate;
	Int32 AccumulatedRate;
};

struct _RTBattleResult {
	Bool CannotMiss; // input: the hit never misses nor is blocked (BM3 Fatal)
	UInt8 AttackType;
	Bool IsDead;
	Int32 TotalDamage;
	Int32 AppliedDamage;
	Int32 AdditionalDamage;
	Int32 Exp;
	Int32 SkillExp;
    UInt64 SkillExpHundredths;
	Int64 BaseExp; // EXP do golpe antes da penalidade de nivel (RTBattleExpScale)
};

/* Porcentagem do EXP de monstro pela diferenca de nivel; 0 com o monstro 16 niveis ou mais abaixo */
Int32 RTBattleExpScale(Int32 CharacterLevel, Int32 MobLevel);

/* Copy of a character attacked by a monster with its PVE bonuses added to defense, defense rate (Evasao) and damage reduction */
struct _RTBattleAttributes RTBattlePveDefender(const struct _RTBattleAttributes* Character);

/* Copy of a character attacking a monster with its PVE attack bonuses (wing training) added */
struct _RTBattleAttributes RTBattlePveAttacker(const struct _RTBattleAttributes* Character);

/* Soma no atacante o dano adicional contra elite ou chefe. MobKind = mobkind do mob.enc: 1 comum, 2 e 5 elite (o cliente usa o mesmo
 * icone para os dois), 3 chefe. */
Void RTBattleApplyMobKind(struct _RTBattleAttributes* Attacker, Int32 MobKind);

Void RTCalculateNormalAttackResult(
	RTRuntimeRef Runtime,
	Int32 BattleSkillType,
	Int32 AttackerLevel,
	RTBattleAttributesRef Attacker,
	Int32 DefenderLevel,
	RTBattleAttributesRef Defender,
	RTBattleResultRef Result
);

Void RTCalculateSkillAttackResult(
	RTRuntimeRef Runtime,
	Int32 SkillLevel,
	RTCharacterSkillDataRef Skill,
	Int32 AttackerLevel,
	RTBattleAttributesRef Attacker,
	Int32 DefenderLevel,
	RTBattleAttributesRef Defender,
	RTBattleResultRef Result
);

#pragma pack(pop)

EXTERN_C_END
