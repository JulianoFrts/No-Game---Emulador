#include "Mob.h"
#include "Movement.h"
#include "Runtime.h"

Void RTMobInit(
	RTRuntimeRef Runtime,
	RTMobRef Mob
) {
	assert(Mob && Mob->Data);

	Mob->Attributes.Seed = Mob->ID.Serial;
	Mob->Attributes.IsCharacter=false;
	Mob->Attributes.AttackTimeout = 0;
	memset(Mob->Attributes.Values, 0, sizeof(Mob->Attributes.Values));
	Mob->Attributes.Values[RUNTIME_ATTRIBUTE_MOVEMENT_SPEED] = Mob->Data->MoveSpeed;
	Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] = Mob->Data->HP;
	Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = Mob->Data->HP;
	Mob->Attributes.Values[RUNTIME_ATTRIBUTE_ATTACK_RATE] = Mob->Data->AttackRate;
	Mob->Attributes.Values[RUNTIME_ATTRIBUTE_DEFENSE] = Mob->Data->Defense;
	Mob->Attributes.Values[RUNTIME_ATTRIBUTE_DEFENSE_RATE] = Mob->Data->DefenseRate;
	Mob->Attributes.Values[RUNTIME_ATTRIBUTE_EXP] = Mob->Data->Exp;
	Mob->BoostLevel = 0;
	Mob->BoostAttackPercent = 0;
	Mob->HPTriggerThreshold = ((Int64)Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] * 300) / 1000;
	Mob->ActiveSkill = &Mob->Data->DefaultSkill;
	memset(&Mob->MarkedAttack, 0, sizeof(Mob->MarkedAttack));
}

Bool RTMobCanMove(RTMobRef Mob) {
	return Mob->Data->CanMove;
}

Bool RTMobCanAttack(RTMobRef Mob) {
	/* Static @ATTACKCONC mobs (Attack 0, unmovable FindCount) are floor traps/turrets: EP36 Mobs.scp gives them canatk 0
	   yet they hit (4096 corridor splashes, species 1009, Reach 4). */
	if (!Mob->Data->CanAttack && Mob->Data->AttackType == 0 && !Mob->Data->CanMove) return true;
	return Mob->Data->CanAttack;
}

Bool RTMobCanRespawn(RTMobRef Mob) {
	if (!Mob->Spawn.SpawnDefault) {
		return false;
	}

	if (Mob->IsPermanentDeath) {
		return false;
	}

	/* Mission gates spawn once with the instance; RTWorldDespawnMob marks them IsPermanentDeath, so they never return. */
	return Mob->IsInfiniteSpawn || Mob->RemainingSpawnCount > 0;
}

Bool RTMobIsAlive(RTMobRef Mob) {
	if (!Mob->IsSpawned) {
		return false;
	}

    if (Mob->IsKilled) {
        return false;
    }

	return Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] > 0;
}

Bool RTMobIsWarAlly(RTMobRef Mob, Int32 Nation) {
	if (Mob && Mob->WarOnlyNation) return Mob->WarOnlyNation != Nation;
	return Mob && Mob->WarNation && Mob->WarNation == Nation;
}

Bool RTMobIsUnmovable(RTMobRef Mob) {
	return false;
}

Bool RTMobIsAggressive(RTMobRef Mob) {
	return !(Mob->Data->AggressiveType == RUNTIME_MOB_AGGRESSIVE_TYPE_PASSIVE);
}

Void RTMobUpdateActiveSkill(
	RTRuntimeRef Runtime,
	RTWorldRef World,
	RTMobRef Mob,
	Int32 TargetDistance
) {
	if (Mob->Data->AttackPattern == RUNTIME_MOB_ATTACK_PATTERN_TYPE_NONE) {
		Mob->ActiveSkill = &Mob->Data->DefaultSkill;
	}

	if (Mob->Data->AttackPattern == RUNTIME_MOB_ATTACK_PATTERN_TYPE_HP_TRIGGER) {
		if (Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] < Mob->HPTriggerThreshold) {
			Mob->ActiveSkill = &Mob->Data->SpecialSkill;
		}
	}

	if (Mob->Data->AttackPattern == RUNTIME_MOB_ATTACK_PATTERN_TYPE_SITUATIONAL) {
		// Situational patterns are not implemented: use the default attack instead of aborting the channel
		Mob->ActiveSkill = &Mob->Data->DefaultSkill;
	}

	if (Mob->Data->AttackPattern == RUNTIME_MOB_ATTACK_PATTERN_TYPE_BY_REACH) {
		if (Mob->Data->SpecialSkill.Reach >= TargetDistance) {
			Mob->ActiveSkill = &Mob->Data->SpecialSkill;
		}
		else if (Mob->Data->DefaultSkill.Reach >= TargetDistance) {
			Mob->ActiveSkill = &Mob->Data->DefaultSkill;
		}
	}

	if (Mob->Data->AttackPattern == RUNTIME_MOB_ATTACK_PATTERN_TYPE_SELECTIVE) {
		RTDataMobAttackIndexRef AttackIndex = RTRuntimeDataMobAttackIndexGet(Runtime->Context, Mob->Data->Index);
		if (!AttackIndex || AttackIndex->MobAttackLinkCount < 1) {
			Int32 Random = RandomRange(&World->Seed, 0, INT32_MAX);
			if (Random > INT32_MAX / 2) {
				Mob->ActiveSkill = &Mob->Data->SpecialSkill;
			}
			else {
				Mob->ActiveSkill = &Mob->Data->DefaultSkill;
			}
		}
	}
}

static UInt32 RTMobResolveAttackVisual(
	RTRuntimeRef Runtime, RTWorldRef World, RTMobRef Mob, Int32 Distance
) {
	if (!Runtime->Context) return 0;
	RTDataMobAttackIndexRef AttackIndex = RTRuntimeDataMobAttackIndexGet(Runtime->Context, Mob->Data->Index);
	if (!AttackIndex) return 0;

	UInt32 AttackIDs[sizeof(AttackIndex->MobAttackLinkList) / sizeof(*AttackIndex->MobAttackLinkList)];
	Int32 Count = 0;
	for (Int32 Index = 0; Index < AttackIndex->MobAttackLinkCount; Index++) {
		Int32 AttackID = AttackIndex->MobAttackLinkList[Index].MobAttackID;
		if (AttackID <= 0) continue;
		RTDataMobAttackRef Attack = RTRuntimeDataMobAttackGet(Runtime->Context, AttackID);
		if (!Attack || Attack->MobAttackDataCount < 1) continue;
		RTDataMobAttackDataRef Pattern = &Attack->MobAttackDataList[0];
		/* Types 1 and 2 appear in EP42 attack notifications against characters.
		   The display selection is independent of mobserver.dat's normal skill selector. */
		if (Pattern->AttackType != 1 && Pattern->AttackType != 2) continue;
		Int32 Reach = Pattern->Reach > 0 ? Pattern->Reach : Pattern->Range;
		if (Distance <= Reach + (Mob->Data->Scale >> 1)) AttackIDs[Count++] = Attack->ID;
	}
	return Count ? AttackIDs[RandomRange(&World->Seed, 0, Count - 1)] : 0;
}

RTEntity RTMobGetMaxAggroTarget(
	RTRuntimeRef Runtime,
	RTWorldRef World,
	RTMobRef Mob
) {
	Int32 MaxAggroIndex = -1;
	Int32 Index = 0;

	Int32 SpawnCenterX = Mob->Spawn.AreaX + (Mob->Spawn.AreaWidth >> 1);
	Int32 SpawnCenterY = Mob->Spawn.AreaY + (Mob->Spawn.AreaHeight >> 1);
	Int32 MaxSpawnSpan = (Mob->Spawn.AreaWidth > Mob->Spawn.AreaHeight) ? Mob->Spawn.AreaWidth : Mob->Spawn.AreaHeight;
	Int32 MaxLeashDistance = (MaxSpawnSpan >> 1) + 24;

	while (Index < Mob->Aggro.Count) {
		RTCharacterRef Character = RTRuntimeGetCharacter(Runtime, Mob->Aggro.Entities[Index]);
		Bool DropAggro = false;

		if (!Character || Character->Info.Position.WorldID != World->WorldIndex ||
			!RTCharacterIsAlive(Runtime, Character) || RTCharacterIsGMInvisible(Character)) {
			DropAggro = true;
		}
		else if (RTWorldIsTileColliding(Runtime, World, Character->Movement.PositionCurrent.X, Character->Movement.PositionCurrent.Y, RUNTIME_WORLD_TILE_TOWN)) {
			DropAggro = true;
		}
		else {
			Int32 DistanceFromSpawn = RTCalculateDistance(
				Mob->Movement.PositionCurrent.X, Mob->Movement.PositionCurrent.Y,
				SpawnCenterX, SpawnCenterY
			);
			Int32 DistanceToCharacter = RTMovementDistance(&Mob->Movement, &Character->Movement);
			if (DistanceFromSpawn > MaxLeashDistance || DistanceToCharacter > (MaxLeashDistance + 10)) {
				DropAggro = true;
			}
		}

		if (DropAggro) {
			Int32 TailLength = Mob->Aggro.Count - Index - 1;
			if (TailLength > 0) {
				memmove(&Mob->Aggro.Entities[Index], &Mob->Aggro.Entities[Index + 1], TailLength * sizeof(RTEntity));
				memmove(&Mob->Aggro.ReceivedDamage[Index], &Mob->Aggro.ReceivedDamage[Index + 1], TailLength * sizeof(Int64));
			}

			Mob->Aggro.Count -= 1;
			continue;
		}

		if (MaxAggroIndex < 0) {
			MaxAggroIndex = Index;
		}
		else if (Mob->Aggro.ReceivedDamage[MaxAggroIndex] < Mob->Aggro.ReceivedDamage[Index]) {
			MaxAggroIndex = Index;
		}

		Index += 1;
	}

	if (MaxAggroIndex < 0) {
		if (Mob->IsChasing) {
			Mob->IsChasing = false;
			Mob->IsReturning = RTMobCanMove(Mob);
			Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX];
		}
		return kEntityNull;
	}

	return Mob->Aggro.Entities[MaxAggroIndex];
}

Void RTMobCancelMovement(
	RTRuntimeRef Runtime,
	RTWorldRef World,
	RTMobRef Mob
) {
	if (Mob->Movement.IsMoving) {
		Mob->Movement.PositionEnd.X = Mob->Movement.PositionCurrent.X;
		Mob->Movement.PositionEnd.Y = Mob->Movement.PositionCurrent.Y;
		RTMovementEndDeadReckoning(Runtime, &Mob->Movement);

        RTEventData EventData = { 0 };
        EventData.MobMovementEnd.PositionCurrentX = Mob->Movement.PositionCurrent.X;
        EventData.MobMovementEnd.PositionCurrentY = Mob->Movement.PositionCurrent.Y;

		RTRuntimeBroadcastEventData(
			Runtime,
			(Mob->IsChasing) ? RUNTIME_EVENT_MOB_CHASE_END : RUNTIME_EVENT_MOB_MOVEMENT_END,
			World,
			kEntityNull,
			Mob->ID,
			Mob->Movement.PositionCurrent.X,
			Mob->Movement.PositionCurrent.Y,
            EventData
		);
	}
}

Void RTMobApplyDamage(
	RTRuntimeRef Runtime,
	RTWorldRef World,
	RTMobRef Mob,
	RTEntity Source,
	Int32 Damage
) {
	if (RTMandaratLegacyIsPortalMarker(World, Mob) ||
		RTMandaratLegacyIsVisualPortal(World, Mob) ||
		RTMandaratLegacyIsHazardMob(World, Mob) ||
		RTMandaratLegacyIsPoisonTrap(World, Mob)) return;
	if (Damage > 0 && Source.EntityType == RUNTIME_ENTITY_TYPE_CHARACTER) {
		RTCharacterRef Attacker = RTRuntimeGetCharacter(Runtime, Source);
		/* So a vida que o monstro tinha: o excesso do ultimo golpe nao conta */
		Int64 HPBefore = MAX(0, Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT]);
		if (Attacker) Attacker->WarCounters.DamageDealt += MIN((Int64)Damage, HPBefore);
		if (HPBefore > 0 && Damage >= HPBefore) Mob->KilledBy = Source;
	}
	Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] -= Damage;
	Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = MAX(0, Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT]);
	
	if (Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] == 0) {
		if (Mob->IsSpawned && Damage > 0) Mob->IsKilled = true;
		Mob->Aggro.Count = 0;
		memset(&Mob->Aggro.Entities, 0, sizeof(Mob->Aggro.Entities));
		RTMobCancelMovement(Runtime, World, Mob);
		return;
	}

	if (Source.EntityType == RUNTIME_ENTITY_TYPE_CHARACTER) {
		RTCharacterRef SourceChar = RTRuntimeGetCharacter(Runtime, Source);
		if (!RTCharacterIsGMInvisible(SourceChar)) {
			Bool Found = false;
			for (Int32 Index = 0; Index < Mob->Aggro.Count; Index += 1) {
				if (Mob->Aggro.Entities[Index].Serial == Source.Serial) {
					Mob->Aggro.ReceivedDamage[Index] += Damage;
					Found = true;
					break;
				}
			}

			if (!Found && Mob->Aggro.Count < RUNTIME_MEMORY_MAX_MOB_AGGRO_COUNT) {
				Mob->Aggro.Entities[Mob->Aggro.Count] = Source;
				Mob->Aggro.ReceivedDamage[Mob->Aggro.Count] = Damage;
				Mob->Aggro.Count += 1;
			}
		}
	}
}

static Void RTMobRollAttackPower(RTWorldRef World, RTMobRef Mob, RTMobSkillDataRef Skill) {
	Mob->Attributes.Values[RUNTIME_ATTRIBUTE_ATTACK] = RandomRange(
		&World->Seed, 
		Skill->PhysicalAttackMin,
		Skill->PhysicalAttackMax
	);
	if (Mob->BoostAttackPercent > 0) {
		Mob->Attributes.Values[RUNTIME_ATTRIBUTE_ATTACK] += Mob->Attributes.Values[RUNTIME_ATTRIBUTE_ATTACK] * Mob->BoostAttackPercent / 100;
	}
}

/* Golpe recebido por quem protege: vai como um ataque so dele. Como segundo alvo do ataque ao protegido, o cliente nao baixava o
   proprio HP nem mostrava a morte (30/12: morto no servidor e andando na tela). */
static Void RTMobNotifyGuardHit(
	RTRuntimeRef Runtime, RTWorldRef World, RTMobRef Mob, RTCharacterRef Guard, const struct _RTBattleResult* Result
) {
	RTEventData Hit = { 0 };
	Hit.MobAttack.MobHP = Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT];
	Hit.MobAttack.IsDefaultSkill = Mob->ActiveSkill != &Mob->Data->SpecialSkill;
	Hit.MobAttack.ResultCount = 1;
	Hit.MobAttack.Results[0].Entity = Guard->ID;
	Hit.MobAttack.Results[0].Result = Result->AttackType;
	Hit.MobAttack.Results[0].IsDead = Result->IsDead;
	Hit.MobAttack.Results[0].AppliedDamage = Result->AppliedDamage;
	Hit.MobAttack.Results[0].TargetHP = Guard->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT];
	RTRuntimeBroadcastEventData(Runtime, RUNTIME_EVENT_MOB_ATTACK, World, Mob->ID, Guard->ID,
		Guard->Movement.PositionCurrent.X, Guard->Movement.PositionCurrent.Y, Hit);
	/* Longe do monstro o cliente pode nao conhecer o atacante: o HP vai tambem sozinho */
	if (!Result->IsDead) RTCharacterNotifyData(Runtime, Guard, RUNTIME_CHARACTER_DATA_TYPE_HP);
}

static Void RTMobApplyAttackResult(
	RTRuntimeRef Runtime, RTWorldRef World, RTMobRef Mob, RTCharacterRef Character, RTEventData* EventData
) {
	struct _RTBattleResult Result = { 0 };
	if (RTCharacterIsGMGod(Character)) {
		Result.AttackType = RUNTIME_ATTACK_TYPE_MISS;
		Result.AppliedDamage = 0;
		Result.TotalDamage = 0;
		Result.IsDead = false;
	} else {
        /* Defensive mercenaries assist only the mob that most recently attacked their owner. */
        Character->LastMobAttackerForMercenary = Mob->ID;
        Character->LastMobAttackForMercenaryAt = GetMonotonicMilliseconds();
		/* Juramento da Protecao: quem protege leva o golpe no lugar, com a propria defesa */
		RTCharacterRef Guard = Runtime->OnDamageGuard ? Runtime->OnDamageGuard(Runtime, Character) : NULL;
		RTCharacterRef Victim = Guard ? Guard : Character;
		/* The PVE bonuses (BM2/BM3) only count against monsters */
		struct _RTBattleAttributes Defender = RTBattlePveDefender(&Victim->Attributes);
		RTCalculateNormalAttackResult(
			Runtime,
			RUNTIME_BATTLE_SKILL_TYPE_SWORD,
			Mob->Data->Level + Mob->BoostLevel,
			&Mob->Attributes,
			Victim->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level,
			&Defender,
			&Result
		);
		RTCharacterApplyDamage(Runtime, Victim, Mob->ID, Result.AppliedDamage);
		if (Guard) {
			if (Result.AppliedDamage > 0) {
				Result.IsDead = Guard->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] == 0;
				RTMobNotifyGuardHit(Runtime, World, Mob, Guard, &Result);
			}
			/* No protegido o golpe aparece com dano 0 */
			Result.AppliedDamage = 0;
			Result.TotalDamage = 0;
			Result.IsDead = false;
		}
	}

	Int32 Index = EventData->MobAttack.ResultCount++;
	EventData->MobAttack.Results[Index].Entity = Character->ID;
	EventData->MobAttack.Results[Index].Result = Result.AttackType;
	EventData->MobAttack.Results[Index].IsDead = Result.IsDead;
	EventData->MobAttack.Results[Index].AppliedDamage = Result.AppliedDamage;
	EventData->MobAttack.Results[Index].TargetHP = Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT];
}

Void RTMobAttackTarget(
	RTRuntimeRef Runtime,
	RTWorldRef World,
	RTMobRef Mob,
	RTCharacterRef Character
) {
	RTMobRollAttackPower(World, Mob, Mob->ActiveSkill);
	RTEventData EventData = { 0 };
	RTMobApplyAttackResult(Runtime, World, Mob, Character, &EventData);
	Mob->NextTimestamp = GetMonotonicMilliseconds() + Mob->ActiveSkill->Interval;

	EventData.MobAttack.MobHP = Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT];
	EventData.MobAttack.IsDefaultSkill = Mob->ActiveSkill != &Mob->Data->SpecialSkill;
	EventData.MobAttack.PatternAttackID = RTMobResolveAttackVisual(Runtime, World, Mob,
		RTMovementDistance(&Mob->Movement, &Character->Movement));
	RTRuntimeBroadcastEventData(
		Runtime,
		RUNTIME_EVENT_MOB_ATTACK,
		World,
		Mob->ID,
		Character->ID,
		Mob->Movement.PositionCurrent.X,
		Mob->Movement.PositionCurrent.Y,
		EventData
	);
}

static Bool RTMobStartMandaratMarkedAttack(RTRuntimeRef Runtime, RTWorldRef World, RTMobRef Mob, Timestamp Now) {
	Int32 BossIndex = World->Mandarat.BossMobIndex;
	if (!World->Mandarat.Enabled || World->Mandarat.RoomKind != RUNTIME_MANDARAT_ROOM_BOSS ||
		BossIndex < 0 || BossIndex >= World->MobTable.Count || Mob != &World->MobTable.Mobs[BossIndex] ||
		Mob->MarkedAttack.Started || Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] > Mob->HPTriggerThreshold ||
		!Runtime->Context) return false;

	RTDataMobAttackIndexRef Attacks = RTRuntimeDataMobAttackIndexGet(Runtime->Context, Mob->Data->Index);
	if (!Attacks) return false;
	for (Int32 Index = 0; Index < Attacks->MobAttackLinkCount; Index++) {
		Int32 AttackID = Attacks->MobAttackLinkList[Index].MobAttackID;
		if (AttackID <= 0) continue;
		RTDataMobAttackRef Attack = RTRuntimeDataMobAttackGet(Runtime->Context, AttackID);
		if (!Attack || Attack->MobAttackDataCount < 1) continue;
		RTDataMobAttackDataRef Pattern = &Attack->MobAttackDataList[0];
		if (Pattern->AttackType != 15 || Pattern->RangeType != 6 || Pattern->RangeMark <= 0 ||
			Pattern->RangeMarkDelay <= 0 || Pattern->Range <= 0 || Pattern->Range >= RUNTIME_WORLD_SIZE) continue;

		Mob->MarkedAttack.Started = true;
		Mob->MarkedAttack.ImpactAt = Now + (Timestamp)Pattern->RangeMarkDelay;
		Mob->MarkedAttack.PatternID = Attack->ID;
		Mob->MarkedAttack.Radius = Pattern->Range;
		Mob->MarkedAttack.Origin = Mob->Movement.PositionCurrent;
		RTRuntimeBroadcastEventData(Runtime, RUNTIME_EVENT_MANDARAT_MARKED_ATTACK_WARNING,
			World, Mob->ID, kEntityNull, Mob->MarkedAttack.Origin.X, Mob->MarkedAttack.Origin.Y, (RTEventData){ 0 });
		return true;
	}
	return false;
}

static Void RTMobResolveMandaratMarkedAttack(RTRuntimeRef Runtime, RTWorldRef World, RTMobRef Mob, Timestamp Now) {
	Mob->MarkedAttack.ImpactAt = 0;
	Mob->NextTimestamp = MAX(Mob->NextTimestamp, Now + (Timestamp)MAX(1, Mob->Data->SpecialSkill.Interval));
	RTPosition Origin = Mob->MarkedAttack.Origin;
	Int32 Radius = Mob->MarkedAttack.Radius;
	RTMobRollAttackPower(World, Mob, &Mob->Data->SpecialSkill);

	RTEventData EventData = { 0 };
	EventData.MobAttack.MobHP = Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT];
	EventData.MobAttack.PatternAttackID = Mob->MarkedAttack.PatternID;
	for (Int32 Index = 0; Index < World->CharacterCount &&
		EventData.MobAttack.ResultCount < RUNTIME_MOB_MAX_ATTACK_RESULT_COUNT; Index++) {
		RTCharacterRef Character = RTRuntimeGetCharacter(Runtime, World->Characters[Index]);
		if (Character->Info.Position.WorldID != World->WorldIndex ||
			!RTCharacterIsAlive(Runtime, Character) || RTCharacterIsGMInvisible(Character)) continue;

		RTMovementUpdateDeadReckoning(Runtime, &Character->Movement);
		RTPosition Position = Character->Movement.PositionCurrent;
		Int32 DX = Position.X - Origin.X, DY = Position.Y - Origin.Y;
		if (DX * DX + DY * DY > Radius * Radius ||
			!RTWorldTraceMovement(Runtime, World, Origin.X, Origin.Y, Position.X, Position.Y,
				NULL, NULL, RUNTIME_WORLD_TILE_WALL, 0)) continue;

		RTMobApplyAttackResult(Runtime, World, Mob, Character, &EventData);
	}
	if (EventData.MobAttack.ResultCount > 0) {
		RTRuntimeBroadcastEventData(Runtime, RUNTIME_EVENT_MOB_ATTACK, World, Mob->ID,
			kEntityNull, Origin.X, Origin.Y, EventData);
	}
}

static Int32 MobWanderAxis(Int32* Seed, Int32 Current, Int32 AreaBegin, Int32 AreaEnd) {
	Int32 Low = MAX(AreaBegin, Current - RUNTIME_MOB_WANDER_RADIUS);
	Int32 High = MIN(AreaEnd, Current + RUNTIME_MOB_WANDER_RADIUS);
	if (Low <= High) return RandomRange(Seed, Low, High);
	/* Fora da area: um passo de ate RUNTIME_MOB_WANDER_RADIUS em direcao a ela */
	return (Current < AreaBegin) ? MIN(AreaBegin, Current + RUNTIME_MOB_WANDER_RADIUS) : MAX(AreaEnd, Current - RUNTIME_MOB_WANDER_RADIUS);
}

Void RTMobWanderTarget(RTMobRef Mob, Int32* Seed, Int32* X, Int32* Y) {
	Int32 BeginX = Mob->Spawn.AreaX, EndX = Mob->Spawn.AreaX + Mob->Spawn.AreaWidth;
	Int32 BeginY = Mob->Spawn.AreaY, EndY = Mob->Spawn.AreaY + Mob->Spawn.AreaHeight;
	/* Point spawns (Width/Height 1, most dungeon mobs) roam around their home like the official 3-5 tile walks,
	   instead of shuffling between two tiles. */
	if (Mob->Spawn.AreaWidth < RUNTIME_MOB_WANDER_RADIUS && Mob->Spawn.AreaHeight < RUNTIME_MOB_WANDER_RADIUS) {
		Int32 Radius = Mob->WanderRadius > 0 ? Mob->WanderRadius : RUNTIME_MOB_WANDER_RADIUS;
		BeginX = Mob->Home.X - Radius; EndX = Mob->Home.X + Radius;
		BeginY = Mob->Home.Y - Radius; EndY = Mob->Home.Y + Radius;
	}
	*X = MobWanderAxis(Seed, Mob->Movement.PositionCurrent.X, BeginX, EndX);
	*Y = MobWanderAxis(Seed, Mob->Movement.PositionCurrent.Y, BeginY, EndY);
}

Int32 RTSkillBfxChance(RTCharacterSkillDataRef Skill, Int32 SkillLevel) {
	if (!Skill || Skill->BfxForceID <= 0) return 0;
	Int64 Chance = ((Int64)Skill->BfxPower[0] * SkillLevel + Skill->BfxPower[1]) / 10;
	return (Int32)MAX(0, MIN(100, Chance));
}

static Int32 MobControlSlot(Int32 Type) {
	return Type == RUNTIME_BFX_TYPE_STUN ? 0 : Type == RUNTIME_BFX_TYPE_DOWN ? 1 : Type == RUNTIME_BFX_TYPE_KNOCK_BACK ? 2 : 3;
}

Bool RTMobHasControl(RTMobRef Mob, Int32 Type, Timestamp Now) {
	return Mob && Mob->ControlEffectUntil[MobControlSlot(Type)] > Now;
}

Bool RTMobIsControlled(RTMobRef Mob, Timestamp Now) {
	return Mob && Mob->ControlUntil > Now;
}

Bool RTMobApplySkillBfx(RTRuntimeRef Runtime, RTWorldRef World, RTMobRef Mob, RTCharacterSkillDataRef Skill, Int32 SkillLevel,
	Int32 AttackerX, Int32 AttackerY, Int32 Roll, Timestamp Now, struct _RTBfxResult* Result) {
	if (Result) memset(Result, 0, sizeof(*Result));
	if (!Mob || !Mob->Data || !Skill || Skill->BfxForceID <= 0 || Mob->Data->Boss) return false;
	if (Roll >= RTSkillBfxChance(Skill, SkillLevel)) return false;

	Int64 Duration = (Int64)Skill->BfxDuration[0] * SkillLevel + Skill->BfxDuration[1];
	struct _RTBfxResult Local = { 0 };
	switch (Skill->BfxForceID) {
	case 62: /* RUNTIME_FORCE_EFFECT_STUN */ Local.Type = RUNTIME_BFX_TYPE_STUN; break;
	case 64: /* DOWN */ Local.Type = RUNTIME_BFX_TYPE_DOWN; if (Duration <= 0) Duration = RUNTIME_BFX_DOWN_DURATION_MS; break;
	case 65: /* KNOCK_BACK */ Local.Type = RUNTIME_BFX_TYPE_KNOCK_BACK; if (Duration <= 0) Duration = RUNTIME_BFX_KNOCK_BACK_DURATION_MS; break;
	case 66: case 86: /* IMMOBILITY */ Local.Type = RUNTIME_BFX_TYPE_NONE; break; /* 86: Imobilizar da Carga (skill.enc) */
	default: return false;
	}
	/* Objeto fixo (portao, Insignia, Barreira da Missao de Guerra) nao sai do lugar */
	if (Local.Type == RUNTIME_BFX_TYPE_KNOCK_BACK && !Mob->Data->CanMove) return false;
	if (Duration <= 0) Duration = RUNTIME_BFX_DEFAULT_DURATION_MS;
	Local.Duration = (Int32)MIN(Duration, 60000);

	if (World) RTMobCancelMovement(Runtime, World, Mob);
	if (Local.Type == RUNTIME_BFX_TYPE_KNOCK_BACK) {
		Int32 X = Mob->Movement.PositionCurrent.X, Y = Mob->Movement.PositionCurrent.Y;
		/* Integer math only: the container glibc is older than the build one (libm GLIBC_2.43 broke the WorldSvr start) */
		Int32 DX = X - AttackerX, DY = Y - AttackerY;
		if (DX == 0 && DY == 0) DX = 1;
		Int32 Length = 1;
		while ((Int64)(Length + 1) * (Length + 1) <= (Int64)DX * DX + (Int64)DY * DY) Length += 1;
		Int32 StepX = (2 * DX * RUNTIME_BFX_KNOCK_BACK_TILES + (DX >= 0 ? Length : -Length)) / (2 * Length);
		Int32 StepY = (2 * DY * RUNTIME_BFX_KNOCK_BACK_TILES + (DY >= 0 ? Length : -Length)) / (2 * Length);
		Int32 TargetX = MAX(0, MIN(RUNTIME_WORLD_SIZE - 1, X + StepX));
		Int32 TargetY = MAX(0, MIN(RUNTIME_WORLD_SIZE - 1, Y + StepY));
		Int32 EndX = X, EndY = Y;
		if (World && World->Tiles) {
			RTWorldTraceMovement(Runtime, World, X, Y, TargetX, TargetY, &EndX, &EndY, Mob->Movement.CollisionMask, Mob->Movement.IgnoreMask);
		}
		Mob->Movement.PositionBegin.X = Mob->Movement.PositionCurrent.X = Mob->Movement.PositionEnd.X = EndX;
		Mob->Movement.PositionBegin.Y = Mob->Movement.PositionCurrent.Y = Mob->Movement.PositionEnd.Y = EndY;
		Mob->Movement.IsMoving = false;
		Mob->Movement.IsDeadReckoning = false;
		Local.PositionX = EndX;
		Local.PositionY = EndY;
	}

	/* Each effect keeps its own end; a shorter one never cuts another, the monster waits for the latest */
	Timestamp* EffectUntil = &Mob->ControlEffectUntil[MobControlSlot(Local.Type)];
	if (*EffectUntil < Now + Local.Duration) *EffectUntil = Now + Local.Duration;
	if (Mob->ControlUntil < *EffectUntil) Mob->ControlUntil = *EffectUntil;
	if (Mob->NextTimestamp < Mob->ControlUntil) Mob->NextTimestamp = Mob->ControlUntil; /* RTMobUpdate waits: no move, no attack */
	if (Result) *Result = Local;
	return true;
}

/* EP42 idle mobs pause ~2.5-5s+ between short walks (FindInterval + jitter) rather than looping nonstop every 500ms MoveInterval. */
static inline Timestamp RTMobIdleWanderDelayMs(RTMobRef Mob, Int32* Seed) {
    Timestamp Base = MAX(Mob->Data->MoveInterval, MAX(2500, Mob->Data->FindInterval));
    Int32 Jitter = Seed ? (Int32)RandomRange(Seed, 0, 2500) : 0;
    return Base + (Timestamp)Jitter;
}

Void RTMobUpdate(
	RTRuntimeRef Runtime,
	RTWorldRef World,
	RTMobRef Mob
) {
	if (RTMandaratLegacyIsPortalMarker(World, Mob) ||
		RTMandaratLegacyIsVisualPortal(World, Mob) ||
		RTMandaratLegacyIsHazardMob(World, Mob) ||
		RTMandaratLegacyIsPoisonTrap(World, Mob)) {
		if (Mob->Spawn.SpawnDefault && !Mob->IsSpawned && !Mob->IsKilled) RTWorldSpawnMob(Runtime, World, Mob);
		return;
	}
	Timestamp Timestamp = GetMonotonicMilliseconds();
	if (Mob->EventSpawnTimestamp > 0) {
		if (Mob->EventSpawnTimestamp > Timestamp) return;

		Int32 SourceMobIndex = Mob->EventSourceMobIndex;
		Int32 EventType = Mob->EventActionType;
		Int32 TargetMobIndex = Mob->ID.EntityIndex;
		Mob->EventSpawnTimestamp = 0;
		Mob->EventSourceMobIndex = 0;
		Mob->EventActionType = 0;
		const Char* Result = "target_unavailable";
		if (Mob->IsPermanentDeath) Result = "target_permanent_death";
		else if (RTMobIsAlive(Mob)) Result = "target_already_alive";
		else {
			Mob->Aggro.Count = 0;
			Mob->DropOwner = kEntityNull;
			Mob->IsKilled = false;
			Mob->NextTimestamp = Timestamp;
			Mob->ControlUntil = 0;
			memset(Mob->ControlEffectUntil, 0, sizeof(Mob->ControlEffectUntil));
			RTWorldSpawnMob(Runtime, World, Mob);
			Result = Mob->IsSpawned ? "spawned" : "spawn_blocked";
		}
		if (World->DungeonID > 0) {
			LogMessageFormat(LOG_LEVEL_CONNECTION,
				"Dungeon mob event completed: dungeon=%d world=%d source_mob=%d target_mob=%d event=%d result=%s",
				World->DungeonID, World->WorldIndex, SourceMobIndex,
				TargetMobIndex, EventType, Result);
		}
		return;
	}
	if (Mob->EventDespawnTimestamp > 0 && Mob->EventDespawnTimestamp <= Timestamp) {
		Int32 SourceMobIndex = Mob->EventSourceMobIndex;
		Int32 EventType = Mob->EventActionType;
		Int32 TargetMobIndex = Mob->ID.EntityIndex;
		Mob->EventDespawnTimestamp = 0;
		Mob->EventSourceMobIndex = 0;
		Mob->EventActionType = 0;
		const Char* Result = "target_already_despawned";
		if (Mob->IsSpawned) {
			Mob->MarkedAttack.ImpactAt = 0;
			Mob->NextTimestamp = Timestamp + MAX(0, Mob->Spawn.SpawnInterval);
			RTWorldDespawnMob(Runtime, World, Mob);
			Result = "despawned";
		}
		if (World->DungeonID > 0) {
			LogMessageFormat(LOG_LEVEL_CONNECTION,
				"Dungeon mob event completed: dungeon=%d world=%d source_mob=%d target_mob=%d event=%d result=%s",
				World->DungeonID, World->WorldIndex, SourceMobIndex,
				TargetMobIndex, EventType, Result);
		}
		return;
	}
	/* A morte e processada antes da espera do NextTimestamp: um mob renascido por gatilho de calabouco herdava o NextTimestamp
	   da morte anterior (+SpwnInterval, 100 min nas Hexias da Venomarakia, 22/11) e ficava com HP 0 sem morrer, sem disparar o
	   gatilho de morte e mantendo a imunidade do chefe */
	if (!RTMobIsAlive(Mob) && Mob->IsSpawned) {
		Mob->MarkedAttack.ImpactAt = 0;
		Mob->IsSpawned = false;
		Mob->NextTimestamp = Timestamp + Mob->Spawn.SpawnInterval;
		return RTWorldDespawnMob(Runtime, World, Mob);
	}

	if (Mob->MarkedAttack.ImpactAt > 0) {
		if (!RTMobIsAlive(Mob) || Mob->ControlUntil > Timestamp) {
			Mob->MarkedAttack.ImpactAt = 0;
			Mob->NextTimestamp = MAX(Mob->NextTimestamp, Mob->ControlUntil);
		} else if (Timestamp >= Mob->MarkedAttack.ImpactAt) {
			RTMobResolveMandaratMarkedAttack(Runtime, World, Mob, Timestamp);
		}
		return;
	}

	if (Timestamp < Mob->NextTimestamp && !Mob->Movement.IsMoving) {
		return;
	}

	if (!RTMobIsAlive(Mob)) {
		if (RTMobCanRespawn(Mob)) {
			Mob->Aggro.Count = 0;
			memset(&Mob->Aggro.Entities, 0, sizeof(Mob->Aggro.Entities));

			Mob->IsKilled = false;
			Mob->IsSpawned = true;
			Mob->RemainingSpawnCount = MAX(0, Mob->RemainingSpawnCount - 1);
			Mob->NextTimestamp = Timestamp;
			return RTWorldSpawnMob(Runtime, World, Mob);
		}

		return;
	}

	RTPosition PreviousPosition = Mob->Movement.PositionCurrent;
	RTMovementUpdateDeadReckoning(Runtime, &Mob->Movement);

	if (Mob->Movement.IsMoving) {
        if (!RTWorldTraceMovement(Runtime, World, PreviousPosition.X, PreviousPosition.Y,
                Mob->Movement.PositionCurrent.X, Mob->Movement.PositionCurrent.Y, NULL, NULL,
                Mob->Movement.CollisionMask, Mob->Movement.IgnoreMask)) {
            Mob->Movement.PositionCurrent = PreviousPosition;
            RTMobCancelMovement(Runtime, World, Mob);
            Mob->NextTimestamp = Timestamp + MAX(100, Mob->Data->MoveInterval);
            return;
        }
        if (Mob->Movement.PositionCurrent.X == Mob->Movement.PositionEnd.X &&
			Mob->Movement.PositionCurrent.Y == Mob->Movement.PositionEnd.Y) {
			RTMovementEndDeadReckoning(Runtime, &Mob->Movement);
            
            RTEventData EventData = { 0 };
            EventData.MobMovementEnd.PositionCurrentX = Mob->Movement.PositionCurrent.X;
            EventData.MobMovementEnd.PositionCurrentY = Mob->Movement.PositionCurrent.Y;

			RTRuntimeBroadcastEventData(
				Runtime,
				(Mob->IsChasing) ? RUNTIME_EVENT_MOB_CHASE_END : RUNTIME_EVENT_MOB_MOVEMENT_END,
				World,
				kEntityNull,
				Mob->ID,
				Mob->Movement.PositionCurrent.X,
				Mob->Movement.PositionCurrent.Y,
                EventData
			);
		} else {
			return;
		}

		if (Mob->IsChasing) {
			Mob->NextTimestamp = Timestamp + Mob->Data->ChaseInterval;
		}
		else if (Mob->IsReturning) {
			Mob->NextTimestamp = Timestamp + Mob->Data->MoveInterval;
		}
		else {
			Mob->NextTimestamp = Timestamp + RTMobIdleWanderDelayMs(Mob, &World->Seed);
		}

		return;
	}

	RTEntity Target = Mob->IsReturning ? kEntityNull : RTMobGetMaxAggroTarget(Runtime, World, Mob);
	if (!Mob->IsReturning && !Target.Serial && Mob->RemainingFindCount > 0) {
		if (RTMobIsAggressive(Mob)) {
			RTCharacterRef NearbyCharacter = NULL;
			Int32 MinDistance = Mob->Data->AlertRange;

			// TODO: Don't be insane and replace this ridiculous iteration with a spatial hashing solution...
			for (Int32 Index = 0; Index < World->CharacterCount; Index += 1) {
				RTEntity Entity = World->Characters[Index];
				RTCharacterRef Character = RTRuntimeGetCharacter(Runtime, Entity);
				assert(Character);
				if (RTCharacterIsGMInvisible(Character) || RTMobIsWarAlly(Mob, Character->Nation)) {
					continue;
				}

				Int32 LevelDifference = Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level - Mob->Data->Level;
				if (LevelDifference > RUNTIME_MOB_MAX_FIND_LEVEL_DIFFERENCE) {
					continue;
				}

				if (RTWorldIsTileColliding(Runtime, World, Character->Movement.PositionCurrent.X, Character->Movement.PositionCurrent.Y, RUNTIME_WORLD_TILE_TOWN)) {
					continue;
				}

				Int32 SpawnCenterX = Mob->Spawn.AreaX + (Mob->Spawn.AreaWidth >> 1);
				Int32 SpawnCenterY = Mob->Spawn.AreaY + (Mob->Spawn.AreaHeight >> 1);
				Int32 MaxSpawnSpan = (Mob->Spawn.AreaWidth > Mob->Spawn.AreaHeight) ? Mob->Spawn.AreaWidth : Mob->Spawn.AreaHeight;
				Int32 MaxLeashDistance = (MaxSpawnSpan >> 1) + 24;

				Int32 DistanceToSpawn = RTCalculateDistance(
					Character->Movement.PositionCurrent.X, Character->Movement.PositionCurrent.Y,
					SpawnCenterX, SpawnCenterY
				);
				if (DistanceToSpawn > MaxLeashDistance) {
					continue;
				}

				Int32 Distance = RTMovementDistance(&Mob->Movement, &Character->Movement);
				if (Distance > MinDistance) {
					continue;
				}

				Bool IsReachable = RTWorldTraceMovement(
					Runtime,
					World,
					Mob->Movement.PositionCurrent.X,
					Mob->Movement.PositionCurrent.Y,
					Character->Movement.PositionCurrent.X,
					Character->Movement.PositionCurrent.Y,
					NULL,
					NULL,
					Mob->Movement.CollisionMask,
					Mob->Movement.IgnoreMask
				);

				if (!IsReachable) {
					continue;
				}

				MinDistance = Distance;
				NearbyCharacter = Character;
			}

			if (NearbyCharacter) {
				assert(Mob->Aggro.Count < RUNTIME_MEMORY_MAX_MOB_AGGRO_COUNT);

				Mob->Aggro.Entities[Mob->Aggro.Count] = NearbyCharacter->ID;
				Mob->Aggro.ReceivedDamage[Mob->Aggro.Count] = 0;
				Mob->Aggro.Count += 1;
				Mob->RemainingFindCount = Mob->Data->FindCount;
				return;
			}
		}

		Mob->RemainingFindCount = MAX(0, Mob->RemainingFindCount - 1);
		Mob->NextTimestamp = Timestamp + Mob->Data->FindInterval;
		return;
	}

	Int32 TargetPositionX = -1;
	Int32 TargetPositionY = -1;

	if (Target.Serial && RTMobCanAttack(Mob)) {
		RTCharacterRef Character = RTRuntimeGetCharacter(Runtime, Target);
		assert(Character);

		Int32 Distance = RTMovementDistance(&Mob->Movement, &Character->Movement);
		RTMobUpdateActiveSkill(Runtime, World, Mob, Distance);

		if (Distance <= Mob->ActiveSkill->Distance &&
            RTWorldTraceMovement(Runtime, World, Mob->Movement.PositionCurrent.X, Mob->Movement.PositionCurrent.Y,
                Character->Movement.PositionCurrent.X, Character->Movement.PositionCurrent.Y,
                NULL, NULL, Mob->Movement.CollisionMask, Mob->Movement.IgnoreMask)) {
			if (RTMobStartMandaratMarkedAttack(Runtime, World, Mob, Timestamp)) return;
			RTMobAttackTarget(Runtime, World, Mob, Character);
			return;
		}
		else {
			TargetPositionX = Character->Movement.PositionCurrent.X;
			TargetPositionY = Character->Movement.PositionCurrent.Y;
		}
	}

	/* Guardiao da Tierra Gloriosa: volta a procurar inimigos depois de cada passeio. Quem anda nunca chega ao fim desta funcao, onde a
	   contagem e refeita, e assim ele so reagia a quem o atacasse. */
	if (Mob->WarNation && !Target.Serial) Mob->RemainingFindCount = Mob->Data->FindCount;

	if (RTMobCanMove(Mob) && !RTMobIsUnmovable(Mob)) {
		if (TargetPositionX < 0 || TargetPositionY < 0) {
			/* Passeio curto perto da posicao atual (antes: qualquer ponto da area, longe e com curvas -> "teleporte" no cliente) */
			if (Mob->IsReturning) {
                TargetPositionX = Mob->Home.X;
                TargetPositionY = Mob->Home.Y;
            } else {
                RTMobWanderTarget(Mob, &World->Seed, &TargetPositionX, &TargetPositionY);
            }
			Mob->Attributes.Values[RUNTIME_ATTRIBUTE_MOVEMENT_SPEED] = Mob->Data->MoveSpeed;
			Mob->Movement.Speed = Mob->Data->MoveSpeed;
			Mob->IsChasing = false;
		}
		else {
			Mob->Attributes.Values[RUNTIME_ATTRIBUTE_MOVEMENT_SPEED] = Mob->Data->ChaseSpeed;
			Mob->Movement.Speed = Mob->Data->ChaseSpeed;
			Mob->IsChasing = true;
		}

		if (TargetPositionX == Mob->Movement.PositionCurrent.X && TargetPositionY == Mob->Movement.PositionCurrent.Y) {
			Mob->IsReturning = false;
			if (!Mob->IsChasing) {
				Mob->NextTimestamp = Timestamp + RTMobIdleWanderDelayMs(Mob, &World->Seed);
			}
			return;
		}

		Mob->Movement.PositionBegin.X = Mob->Movement.PositionCurrent.X;
		Mob->Movement.PositionBegin.Y = Mob->Movement.PositionCurrent.Y;
		Mob->Movement.PositionEnd.X = TargetPositionX;
		Mob->Movement.PositionEnd.Y = TargetPositionY;

		Bool PathFound = RTMovementFindPath(
			Runtime,
			World,
			&Mob->Movement
		);

		if (PathFound) {
			/* So o primeiro trecho reto: o cliente recebe inicio e fim e anda em linha reta; o resto fica para o proximo ciclo */
			RTMovementKeepFirstSegment(&Mob->Movement);
		}
		else {
			if (Mob->Movement.WaypointCount != 2) {
                Mob->NextTimestamp = Timestamp + MAX(250, Mob->Data->MoveInterval);
                return;
            }
		}

		if (Mob->Movement.WaypointCount < 2) return;

		Int32 MaxSegment = Mob->IsChasing ? 8 : RUNTIME_MOB_WANDER_RADIUS;
		Int32 DX = Mob->Movement.Waypoints[1].X - Mob->Movement.Waypoints[0].X;
		Int32 DY = Mob->Movement.Waypoints[1].Y - Mob->Movement.Waypoints[0].Y;
        Int32 Span = MAX(ABS(DX), ABS(DY));
        if (Span > MaxSegment) {
            Mob->Movement.Waypoints[1].X = Mob->Movement.PositionBegin.X + DX * MaxSegment / Span;
            Mob->Movement.Waypoints[1].Y = Mob->Movement.PositionBegin.Y + DY * MaxSegment / Span;
        }

        RTWorldTraceMovement(Runtime, World, Mob->Movement.PositionBegin.X, Mob->Movement.PositionBegin.Y,
            Mob->Movement.Waypoints[1].X, Mob->Movement.Waypoints[1].Y,
            &Mob->Movement.PositionEnd.X, &Mob->Movement.PositionEnd.Y,
            Mob->Movement.CollisionMask, Mob->Movement.IgnoreMask);
        Mob->Movement.Waypoints[1] = Mob->Movement.PositionEnd;
		if (Mob->Movement.Waypoints[0].X == Mob->Movement.Waypoints[1].X &&
			Mob->Movement.Waypoints[0].Y == Mob->Movement.Waypoints[1].Y) {
			return;
		}

		RTMovementStartDeadReckoning(Runtime, &Mob->Movement);
        
        RTEventData EventData = { 0 };
        EventData.MobMovementBegin.TickCount = Mob->Movement.TickCount;
        EventData.MobMovementBegin.PositionBeginX = Mob->Movement.PositionBegin.X;
        EventData.MobMovementBegin.PositionBeginY = Mob->Movement.PositionBegin.Y;
        EventData.MobMovementBegin.PositionEndX = Mob->Movement.PositionEnd.X;
        EventData.MobMovementBegin.PositionEndY = Mob->Movement.PositionEnd.Y;
        
		RTRuntimeBroadcastEventData(
			Runtime,
			(Mob->IsChasing) ? RUNTIME_EVENT_MOB_CHASE_BEGIN : RUNTIME_EVENT_MOB_MOVEMENT_BEGIN,
			World,
			kEntityNull,
			Mob->ID,
			Mob->Movement.PositionCurrent.X,
			Mob->Movement.PositionCurrent.Y,
            EventData
		);

		if (Mob->IsChasing) {
			Mob->NextTimestamp = Timestamp + Mob->Data->ChaseInterval;
		}
		else if (Mob->IsReturning) {
			Mob->NextTimestamp = Timestamp + Mob->Data->MoveInterval;
		}
		else {
			Mob->NextTimestamp = Timestamp + RTMobIdleWanderDelayMs(Mob, &World->Seed);
		}

		return;
	}

	Mob->RemainingFindCount = Mob->Data->FindCount;
}

static Void RTMobDropCharacterAggroInWorld(
	RTRuntimeRef Runtime,
	RTWorldRef World,
	RTCharacterRef Character
) {
	if (!Runtime || !World || !Character) return;

	for (Int32 MobIndex = 0; MobIndex < World->MobTable.Count; MobIndex += 1) {
		RTMobRef Mob = &World->MobTable.Mobs[MobIndex];
		Bool Removed = false;
		Int32 Index = 0;
		while (Index < Mob->Aggro.Count) {
			if (Mob->Aggro.Entities[Index].Serial == Character->ID.Serial) {
				Int32 TailLength = Mob->Aggro.Count - Index - 1;
				if (TailLength > 0) {
					memmove(&Mob->Aggro.Entities[Index], &Mob->Aggro.Entities[Index + 1], TailLength * sizeof(RTEntity));
					memmove(&Mob->Aggro.ReceivedDamage[Index], &Mob->Aggro.ReceivedDamage[Index + 1], TailLength * sizeof(Int64));
				}
				Mob->Aggro.Count -= 1;
				Removed = true;
				continue;
			}
			Index += 1;
		}

		if (Removed && Mob->Aggro.Count == 0 && Mob->IsChasing) {
			Mob->IsChasing = false;
			Mob->IsReturning = RTMobCanMove(Mob);
			Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX];
			RTMobCancelMovement(Runtime, World, Mob);
			Mob->NextTimestamp = GetMonotonicMilliseconds();
		}
	}
}

Void RTCharacterDropMobAggro(
	RTRuntimeRef Runtime,
	RTCharacterRef Character
) {
	if (!Runtime || !Character) return;

	RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);
	if (World) RTMobDropCharacterAggroInWorld(Runtime, World, Character);
}
