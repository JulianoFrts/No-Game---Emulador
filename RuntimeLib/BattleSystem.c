#include "Runtime.h"
#include "Skill.h"
#include "BattleSystem.h"

// TODO: Revisit all calculation formulas to fit the original title as good as possible

Int32 CalculateLevelDifference(
	Int32 AttackerLevel,
	Int32 DefenderLevel
) {
	return AttackerLevel - DefenderLevel;
}

Int32 CalculateLevelDifferencePenalty(
	Int32 AttackerLevel,
	Int32 DefenderLevel
) {
	return (AttackerLevel - DefenderLevel) * (AttackerLevel + 30) * 1000 / (22 * AttackerLevel + 102);
}

Int32 CalculateHitRate(
	Int32 AttackRate,
	Int32 DefenseRate
) {
	if (AttackRate + DefenseRate < 1) return 100;

	return 50 + 50 * AttackRate / (AttackRate + DefenseRate);
}

static inline Int32 _CalculateFinalAttribute(
	Int32 Value,
	Int32 MaxValue,
	Int32 ResistValue,
	Int32 IgnoreResistValue
) {
	return MAX(0, MIN(Value, MaxValue) - MAX(0, ResistValue - IgnoreResistValue));
}

static inline Int32 _CalculateFinalDefense(Int32 Defense, Int32 Penetration) {
	return Defense * 10000 / (10000 + Penetration);
}

static inline Int32 _CalculateFinalMissRate(Int32 Evasion, Int32 Accuracy) {
	Int32 FinalEvasion = Evasion * 10000 / (10000 + Accuracy);
	
	return 100 - 100 * 10000 / (10000 + FinalEvasion);
}

static inline Int32 _CalculateFinalMinDamage(Int32 MinDamage, Int32 AttackRate, Int32 DefenseRate) {
	Int32 BaseRate = 100 - MinDamage;
	if (DefenseRate < 1) return BaseRate;

	Int32 AppliedAttackRate = MAX(0, AttackRate - DefenseRate);

	return MinDamage + BaseRate - BaseRate * DefenseRate / (DefenseRate + AppliedAttackRate);
}

static inline Int32 _CalculateFinalBlockRate(Int32 AttackRate, Int32 DefenseRate) {
	if (AttackRate < 1) return 0;

	Int32 AppliedDefenseRate = MAX(0, DefenseRate - AttackRate);

	return 100 - 100 * AttackRate / (AttackRate + AppliedDefenseRate);
}

Void CalculateFinalBattleAttributes(
	Int32 BattleSkillType,
	Int32 AttackerLevel,
	RTBattleAttributesRef Attacker,
	Int32 DefenderLevel,
	RTBattleAttributesRef Defender,
	RTFinalBattleAttributesRef Result
) {
	assert(BattleSkillType == RUNTIME_BATTLE_SKILL_TYPE_SWORD || BattleSkillType == RUNTIME_BATTLE_SKILL_TYPE_MAGIC);

	/* PvP-only stellar forces apply only between two characters. Keep the
	 * canonical attributes unchanged, including copies prepared for PvE. */
	struct _RTBattleAttributes PvpAttacker;
	if (Attacker->IsCharacter && Defender->IsCharacter) {
		PvpAttacker=*Attacker;
		PvpAttacker.Values[RUNTIME_ATTRIBUTE_SWORD_SKILL_AMP]+=Attacker->Values[RUNTIME_ATTRIBUTE_PVP_SKILL_AMP];
		PvpAttacker.Values[RUNTIME_ATTRIBUTE_MAGIC_SKILL_AMP]+=Attacker->Values[RUNTIME_ATTRIBUTE_PVP_SKILL_AMP];
		PvpAttacker.Values[RUNTIME_ATTRIBUTE_CRITICAL_DAMAGE]+=Attacker->Values[RUNTIME_ATTRIBUTE_PVP_CRITICAL_DAMAGE];
		Attacker=&PvpAttacker;
	}

	Int32 AttackIndex = (BattleSkillType == RUNTIME_BATTLE_SKILL_TYPE_SWORD) ? RUNTIME_ATTRIBUTE_ATTACK : RUNTIME_ATTRIBUTE_MAGIC_ATTACK;
	Int32 SkillAmpIndex = (BattleSkillType == RUNTIME_BATTLE_SKILL_TYPE_SWORD) ? RUNTIME_ATTRIBUTE_SWORD_SKILL_AMP : RUNTIME_ATTRIBUTE_MAGIC_SKILL_AMP;

	Result->Attack = Attacker->Values[AttackIndex];
	Result->CriticalRate = _CalculateFinalAttribute(
		Attacker->Values[RUNTIME_ATTRIBUTE_CRITICAL_RATE],
		Attacker->Values[RUNTIME_ATTRIBUTE_CRITICAL_RATE_MAX],
		Defender->Values[RUNTIME_ATTRIBUTE_RESIST_CRITICAL_RATE],
		Attacker->Values[RUNTIME_ATTRIBUTE_IGNORE_RESIST_CRITICAL_RATE]
	);
	Result->CriticalDamage = _CalculateFinalAttribute(
		Attacker->Values[RUNTIME_ATTRIBUTE_CRITICAL_DAMAGE],
		INT32_MAX,
		Defender->Values[RUNTIME_ATTRIBUTE_RESIST_CRITICAL_DAMAGE],
		Attacker->Values[RUNTIME_ATTRIBUTE_IGNORE_RESIST_CRITICAL_DAMAGE]
	);
	Result->SkillAmp = _CalculateFinalAttribute(
		Attacker->Values[SkillAmpIndex],
		INT32_MAX,
		Defender->Values[RUNTIME_ATTRIBUTE_RESIST_SKILL_AMP],
		Attacker->Values[RUNTIME_ATTRIBUTE_IGNORE_RESIST_SKILL_AMP]
	);
	Result->Defense = _CalculateFinalDefense(
		Defender->Values[RUNTIME_ATTRIBUTE_DEFENSE],
		_CalculateFinalAttribute(
			Attacker->Values[RUNTIME_ATTRIBUTE_PENETRATION],
			INT32_MAX,
			Defender->Values[RUNTIME_ATTRIBUTE_IGNORE_PENETRATION],
			Attacker->Values[RUNTIME_ATTRIBUTE_CANCEL_IGNORE_PENETRATION]
		)
	);
	Result->MissRate = _CalculateFinalMissRate(
		_CalculateFinalAttribute(
			Defender->Values[RUNTIME_ATTRIBUTE_EVASION],
			INT32_MAX,
			Attacker->Values[RUNTIME_ATTRIBUTE_IGNORE_EVASION],
			Defender->Values[RUNTIME_ATTRIBUTE_CANCEL_IGNORE_EVASION]
		),
		_CalculateFinalAttribute(
			Attacker->Values[RUNTIME_ATTRIBUTE_ACCURACY],
			INT32_MAX,
			Defender->Values[RUNTIME_ATTRIBUTE_IGNORE_ACCURACY],
			0
		)
	);
	Result->BlockRate = _CalculateFinalBlockRate(
		Attacker->Values[RUNTIME_ATTRIBUTE_ATTACK_RATE],
		Defender->Values[RUNTIME_ATTRIBUTE_DEFENSE_RATE]
	);
	Result->AddDamage = Attacker->Values[RUNTIME_ATTRIBUTE_ADD_DAMAGE];
	Result->AddDamage -= _CalculateFinalAttribute(
		Defender->Values[RUNTIME_ATTRIBUTE_DAMAGE_REDUCTION],
		INT32_MAX,
		Attacker->Values[RUNTIME_ATTRIBUTE_IGNORE_DAMAGE_REDUCTION],
		Defender->Values[RUNTIME_ATTRIBUTE_CANCEL_IGNORE_DAMAGE_REDUCTION]
	);
	Result->MinDamage = _CalculateFinalMinDamage(
		Attacker->Values[RUNTIME_ATTRIBUTE_MIN_DAMAGE],
		Attacker->Values[RUNTIME_ATTRIBUTE_ATTACK_RATE],
		Defender->Values[RUNTIME_ATTRIBUTE_DEFENSE_RATE]
	);

	if (BattleSkillType == RUNTIME_BATTLE_SKILL_TYPE_MAGIC) {
		Result->MinDamage = 100;
	}

	Result->NormalDamageAmp = Attacker->Values[RUNTIME_ATTRIBUTE_NORMAL_ATTACK_DAMAGE_UP];
	Result->FinalDamageAmp = Attacker->Values[RUNTIME_ATTRIBUTE_FINAL_DAMAGE_INCREASED];
	Result->FinalDamageAmp -= Defender->Values[RUNTIME_ATTRIBUTE_FINAL_DAMAGE_DECREASED];
	Result->AccumulatedRate = 100 + Result->MissRate + Result->BlockRate;
}

struct _RTBattleAttributes RTBattlePveDefender(const struct _RTBattleAttributes* Character) {
	struct _RTBattleAttributes Result = *Character;
	Result.Values[RUNTIME_ATTRIBUTE_DEFENSE] += Character->Values[RUNTIME_ATTRIBUTE_PVE_DEFENSE];
	Result.Values[RUNTIME_ATTRIBUTE_DEFENSE_RATE] += Character->Values[RUNTIME_ATTRIBUTE_PVE_EVASION];
	Result.Values[RUNTIME_ATTRIBUTE_DAMAGE_REDUCTION] += Character->Values[RUNTIME_ATTRIBUTE_PVE_DAMAGE_REDUCTION];
	Result.Values[RUNTIME_ATTRIBUTE_IGNORE_PENETRATION] += Character->Values[RUNTIME_ATTRIBUTE_PVE_IGNORE_PENETRATION];
	Result.Values[RUNTIME_ATTRIBUTE_EVASION] += Character->Values[RUNTIME_ATTRIBUTE_PVE_BLOCK];
	Result.Values[RUNTIME_ATTRIBUTE_FINAL_DAMAGE_DECREASED] += Character->Values[RUNTIME_ATTRIBUTE_PVE_FINAL_DAMAGE_DECREASED];
	Result.Values[RUNTIME_ATTRIBUTE_CANCEL_IGNORE_DAMAGE_REDUCTION] += Character->Values[RUNTIME_ATTRIBUTE_PVE_CANCEL_IGNORE_DAMAGE_REDUCTION];
	Result.Values[RUNTIME_ATTRIBUTE_CANCEL_IGNORE_PENETRATION] += Character->Values[RUNTIME_ATTRIBUTE_PVE_CANCEL_IGNORE_PENETRATION];
	Result.Values[RUNTIME_ATTRIBUTE_IGNORE_ACCURACY] += Character->Values[RUNTIME_ATTRIBUTE_PVE_IGNORE_ACCURACY];
	Result.Values[RUNTIME_ATTRIBUTE_RESIST_CRITICAL_RATE] += Character->Values[RUNTIME_ATTRIBUTE_PVE_RESIST_CRITICAL_RATE];
	Result.Values[RUNTIME_ATTRIBUTE_RESIST_CRITICAL_DAMAGE] += Character->Values[RUNTIME_ATTRIBUTE_PVE_RESIST_CRITICAL_DAMAGE];
	return Result;
}

struct _RTBattleAttributes RTBattlePveAttacker(const struct _RTBattleAttributes* Character) {
	struct _RTBattleAttributes Result = *Character;
	Result.Values[RUNTIME_ATTRIBUTE_ATTACK] += Character->Values[RUNTIME_ATTRIBUTE_PVE_ATTACK];
	Result.Values[RUNTIME_ATTRIBUTE_MAGIC_ATTACK] += Character->Values[RUNTIME_ATTRIBUTE_PVE_ATTACK];
	Result.Values[RUNTIME_ATTRIBUTE_SWORD_SKILL_AMP] += Character->Values[RUNTIME_ATTRIBUTE_PVE_SKILL_AMP];
	Result.Values[RUNTIME_ATTRIBUTE_MAGIC_SKILL_AMP] += Character->Values[RUNTIME_ATTRIBUTE_PVE_SKILL_AMP];
	Result.Values[RUNTIME_ATTRIBUTE_CRITICAL_DAMAGE] += Character->Values[RUNTIME_ATTRIBUTE_PVE_CRITICAL_DAMAGE];
	Result.Values[RUNTIME_ATTRIBUTE_PENETRATION] += Character->Values[RUNTIME_ATTRIBUTE_PVE_PENETRATION];
	Result.Values[RUNTIME_ATTRIBUTE_NORMAL_ATTACK_DAMAGE_UP] += Character->Values[RUNTIME_ATTRIBUTE_PVE_NORMAL_ATTACK_DAMAGE_UP];
	Result.Values[RUNTIME_ATTRIBUTE_ADD_DAMAGE] += Character->Values[RUNTIME_ATTRIBUTE_PVE_ADD_DAMAGE];
	Result.Values[RUNTIME_ATTRIBUTE_IGNORE_DAMAGE_REDUCTION] += Character->Values[RUNTIME_ATTRIBUTE_PVE_IGNORE_DAMAGE_REDUCTION];
	Result.Values[RUNTIME_ATTRIBUTE_ATTACK] += Character->Values[RUNTIME_ATTRIBUTE_PVE_PHYSICAL_ATTACK];
	Result.Values[RUNTIME_ATTRIBUTE_ATTACK_RATE] += Character->Values[RUNTIME_ATTRIBUTE_PVE_ATTACK_RATE];
	Result.Values[RUNTIME_ATTRIBUTE_CRITICAL_RATE] += Character->Values[RUNTIME_ATTRIBUTE_PVE_CRITICAL_RATE];
	Result.Values[RUNTIME_ATTRIBUTE_ACCURACY] += Character->Values[RUNTIME_ATTRIBUTE_PVE_ACCURACY];
	Result.Values[RUNTIME_ATTRIBUTE_FINAL_DAMAGE_INCREASED] += Character->Values[RUNTIME_ATTRIBUTE_PVE_FINAL_DAMAGE_INCREASED];
	Result.Values[RUNTIME_ATTRIBUTE_IGNORE_RESIST_CRITICAL_DAMAGE] += Character->Values[RUNTIME_ATTRIBUTE_PVE_IGNORE_RESIST_CRITICAL_DAMAGE];
	Result.Values[RUNTIME_ATTRIBUTE_IGNORE_EVASION] += Character->Values[RUNTIME_ATTRIBUTE_PVE_IGNORE_BLOCK];
	Result.Values[RUNTIME_ATTRIBUTE_IGNORE_RESIST_SKILL_AMP] += Character->Values[RUNTIME_ATTRIBUTE_PVE_IGNORE_RESIST_SKILL_AMP];
	Result.Values[RUNTIME_ATTRIBUTE_IGNORE_RESIST_CRITICAL_RATE] += Character->Values[RUNTIME_ATTRIBUTE_PVE_IGNORE_RESIST_CRITICAL_RATE];
	return Result;
}

Void RTBattleApplyMobKind(struct _RTBattleAttributes* Attacker, Int32 MobKind) {
	if (MobKind == 2 || MobKind == 5) {
		Attacker->Values[RUNTIME_ATTRIBUTE_ADD_DAMAGE] += Attacker->Values[RUNTIME_ATTRIBUTE_ELITE_ADD_DAMAGE];
	} else if (MobKind == 3) {
		Attacker->Values[RUNTIME_ATTRIBUTE_ADD_DAMAGE] += Attacker->Values[RUNTIME_ATTRIBUTE_BOSS_ADD_DAMAGE];
	}
}

Int32 RTBattleExpScale(Int32 CharacterLevel, Int32 MobLevel) {
	// Official Cabal Online Level Difference Penalty:
	// Mobs 16+ levels below attacker are Gray (Cinza) and give 0 EXP.
	Int32 LevelDiff = CharacterLevel - MobLevel;
	if (LevelDiff >= 16) return 0;
	if (LevelDiff >= 11) return 20;
	if (LevelDiff >= 7) return 50;
	if (LevelDiff >= 3) return 80;
	if (LevelDiff >= -2) return 100;
	if (LevelDiff >= -6) return 105;
	if (LevelDiff >= -14) return 110;
	return 120;
}

Void RTCalculateNormalAttackResult(
    RTRuntimeRef Runtime,
	Int32 BattleSkillType,
	Int32 AttackerLevel,
    RTBattleAttributesRef Attacker,
	Int32 DefenderLevel,
	RTBattleAttributesRef Defender,
    RTBattleResultRef Result
) {
	assert(BattleSkillType == RUNTIME_BATTLE_SKILL_TYPE_SWORD || BattleSkillType == RUNTIME_BATTLE_SKILL_TYPE_MAGIC);

	struct _RTFinalBattleAttributes Attributes = { 0 };
	CalculateFinalBattleAttributes(
		BattleSkillType,
		AttackerLevel,
		Attacker,
		DefenderLevel,
		Defender,
		&Attributes
	);

//	Int32 LevelDifference = CalculateLevelDifference(AttackerLevel, DefenderLevel);
//	Int32 LevelDifferencePenalty = CalculateLevelDifferencePenalty(AttackerLevel, DefenderLevel);

	Int32 Rate = RandomRange(&Attacker->Seed, 0, Attributes.AccumulatedRate);
	if (Rate < Attributes.CriticalRate) {
		Attributes.MinDamage = 100;

		Result->AttackType = RUNTIME_ATTACK_TYPE_CRITICAL;
	}
	/* A hit that cannot miss (BM3 Fatal) turns the miss/block results into a normal hit */
	else if (Rate < Attributes.CriticalRate + Attributes.MissRate && !Result->CannotMiss) {
		Result->AttackType = RUNTIME_ATTACK_TYPE_MISS;
		return;
	}
	else if (Rate < Attributes.CriticalRate + Attributes.MissRate + Attributes.BlockRate && !Result->CannotMiss) {
		Result->AttackType = RUNTIME_ATTACK_TYPE_BLOCK;
		return;
	}
	else {
		Result->AttackType = RUNTIME_ATTACK_TYPE_NORMAL;
	}

	// Same order as the reference (breaklee BattleSystem.c): attack with the min damage roll, skill amplification,
	// level difference (only when the defender is stronger, up to -50%), then defense as a ratio instead of a
	// subtraction. The result is not validated against official numbers yet.
	Int64 Damage = Attributes.Attack;
	Int32 DamageRate = RandomRange(&Attacker->Seed, Attributes.MinDamage, 100);
	Damage = Damage * DamageRate / 100;
	Damage = Damage * (100 + (Int64)Attributes.SkillAmp) / 100;
	Damage = Damage * MIN(100, 100 - MIN(25, DefenderLevel - AttackerLevel) * 2) / 100;
	if (Damage > 0) {
		Int64 Defense = MAX(0, Attributes.Defense);
		Int64 DefenseFactor = 10000 - (Defense * 10000) / (Defense + Damage);
		Int64 Doubled = 2 * Damage;
		Damage = (Doubled / 10000) * DefenseFactor + (Doubled % 10000) * DefenseFactor / 10000;
	}
	Damage = MAX(0, MIN(Damage, (Int64)INT32_MAX));

	if (Result->AttackType == RUNTIME_ATTACK_TYPE_CRITICAL) {
		Damage = Damage * (100 + (Int64)Attributes.CriticalDamage) / 100;
	}

	if (Result->AttackType == RUNTIME_ATTACK_TYPE_NORMAL) {
		Damage = Damage * MAX(0, 100 + (Int64)Attributes.NormalDamageAmp) / 100;
	}

	Result->AdditionalDamage = Attributes.AddDamage;
	Damage = MAX(0, Damage + Attributes.AddDamage);
	Int64 FinalFactor = MAX(0, 100 + (Int64)Attributes.FinalDamageAmp);
	const Int64 DamageLimit = (Int64)INT32_MAX * 100;
	if (FinalFactor > 0 && Damage > DamageLimit / FinalFactor) Damage = INT32_MAX;
	else Damage = Damage * FinalFactor / 100;
	// A landed hit must retain the minimum after integer percentage rounding.
	Result->TotalDamage = (Int32)MAX(1, Damage);
	Result->AppliedDamage = MIN(Result->TotalDamage, Defender->Values[RUNTIME_ATTRIBUTE_HP_CURRENT]);
	Result->IsDead = (Defender->Values[RUNTIME_ATTRIBUTE_HP_CURRENT] - Result->TotalDamage) <= 0;

	// TODO: Add damage absorb shield and other stuff

	Int64 BaseExp = ((Int64)Result->AppliedDamage * Defender->Values[RUNTIME_ATTRIBUTE_EXP]) / MAX(1, Defender->Values[RUNTIME_ATTRIBUTE_HP_MAX]) * Runtime->Config.ExpMultiplier;
	Result->BaseExp = BaseExp;
	Result->Exp = (Int32)MIN((BaseExp * RTBattleExpScale(AttackerLevel, DefenderLevel)) / 100, (Int64)INT32_MAX);
}

Void RTCalculateSkillAttackResult(
	RTRuntimeRef Runtime,
	Int32 SkillLevel,
	RTCharacterSkillDataRef Skill,
	Int32 AttackerLevel,
	RTBattleAttributesRef Attacker,
	Int32 DefenderLevel,
	RTBattleAttributesRef Defender,
	RTBattleResultRef Result
) {
	Bool IsDefenderCharacter = false; // TODO: Add entity type to battle attributes

	// TODO: Add skill data to base attributes

	// The damage type comes from the skill power data (damagetype: 1 sword, 2 magic), as in the reference
	Int32 BattleSkillType = (Skill->DamageType == 2) ? RUNTIME_BATTLE_SKILL_TYPE_MAGIC : RUNTIME_BATTLE_SKILL_TYPE_SWORD;
	if (Skill->DamageType == 0) BattleSkillType = (Skill->SkillType == RUNTIME_SKILL_TYPE_MAGIC) ? RUNTIME_BATTLE_SKILL_TYPE_MAGIC : RUNTIME_BATTLE_SKILL_TYPE_SWORD;

	// Skill power by level: (a * level + b) / 10 added to the attacker for this hit only (breaklee). The reference
	// derives the magic attack from the amplification coefficients; here the attack coefficients are used for both.
	Int32 SkillAmp = (Skill->SAmp[0] * SkillLevel + Skill->SAmp[1]) / 10;
	Int32 SkillAttack = (Skill->Atk[0] * SkillLevel + Skill->Atk[1]) / 10;
	Int32 SkillAttackRate = (Skill->SHit[0] * SkillLevel + Skill->SHit[1]) / 10;
	Int32 SkillPenetration = (Skill->SPenet[0] * SkillLevel + Skill->SPenet[1]) / 10;
	Int32 SkillCriticalDamage = (Skill->CritDmg[0] * SkillLevel + Skill->CritDmg[1]) / 10;
	Int32 AmpIndex = (BattleSkillType == RUNTIME_BATTLE_SKILL_TYPE_MAGIC) ? RUNTIME_ATTRIBUTE_MAGIC_SKILL_AMP : RUNTIME_ATTRIBUTE_SWORD_SKILL_AMP;
	Int32 AttackIndex = (BattleSkillType == RUNTIME_BATTLE_SKILL_TYPE_MAGIC) ? RUNTIME_ATTRIBUTE_MAGIC_ATTACK : RUNTIME_ATTRIBUTE_ATTACK;
	Attacker->Values[AmpIndex] += SkillAmp;
	Attacker->Values[AttackIndex] += SkillAttack;
	Attacker->Values[RUNTIME_ATTRIBUTE_ATTACK_RATE] += SkillAttackRate;
	Attacker->Values[RUNTIME_ATTRIBUTE_PENETRATION] += SkillPenetration;
	Attacker->Values[RUNTIME_ATTRIBUTE_CRITICAL_DAMAGE] += SkillCriticalDamage;

	RTCalculateNormalAttackResult(
		Runtime,
		BattleSkillType,
		AttackerLevel,
		Attacker,
		DefenderLevel,
		Defender,
		Result
	);

	Attacker->Values[AmpIndex] -= SkillAmp;
	Attacker->Values[AttackIndex] -= SkillAttack;
	Attacker->Values[RUNTIME_ATTRIBUTE_ATTACK_RATE] -= SkillAttackRate;
	Attacker->Values[RUNTIME_ATTRIBUTE_PENETRATION] -= SkillPenetration;
	Attacker->Values[RUNTIME_ATTRIBUTE_CRITICAL_DAMAGE] -= SkillCriticalDamage;

	Int32 SkillExpScale = 100;
	// Official Cabal Online: Gray mobs (16+ levels below) yield 0 Skill EXP.
	if (AttackerLevel - DefenderLevel >= 16) {
		SkillExpScale = 0;
	} else if (AttackerLevel - DefenderLevel >= 11) {
		SkillExpScale = 50;
	} else if (AttackerLevel - DefenderLevel >= 7) {
		SkillExpScale = 80;
	}

    Int32 BaseSkillExp = Result->AttackType == RUNTIME_ATTACK_TYPE_NORMAL ? Skill->SkillExp1 : Skill->SkillExp2;
    Result->SkillExpHundredths = (UInt64)MAX(0, BaseSkillExp) * SkillExpScale;
    Result->SkillExp = (Int32)(Result->SkillExpHundredths * Runtime->Config.SkillExpMultiplier / 100);
    /* Evento Queima: Bonus Tecnica EXP */
    if (Runtime->Config.EventSkillExpPercent > 0)
        Result->SkillExp = (Int32)((Int64)Result->SkillExp * (100 + Runtime->Config.EventSkillExpPercent) / 100);
}
