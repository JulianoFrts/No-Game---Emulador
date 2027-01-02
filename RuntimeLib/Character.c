#include "Character.h"
#include "ForceWing.h"
#include "MercenaryEffects.h"
#include "MercenaryFamiliarity.h"
#include "BlessingBeadProfile.h"
#include "Inventory.h"
#include "PremiumBonus.h"
#include "Runtime.h"
#include "SkillEnhancedData.h"
#include "SpecialSkill.h"

Void RTCharacterInitialize(
	RTRuntimeRef Runtime, 
	RTCharacterRef Character,
	RTCharacterInfoRef Info,
	RTCharacterEquipmentInfoRef EquipmentInfo,
	RTCharacterInventoryInfoRef InventoryInfo,
	RTCharacterSkillSlotInfoRef SkillSlotInfo,
	RTCharacterQuickSlotInfoRef QuickSlotInfo,
	RTCharacterQuestSlotInfoRef QuestSlotInfo,
	RTCharacterQuestFlagInfoRef QuestFlagInfo
) {
	Character->SyncMask = 0;
	Character->SyncPriority = 0;
    Character->CombatDashTolerance = 0;
    Character->DungeonEntryItemSlotIndex = -1;
    Character->DungeonEntryItemSerial = 0;
    Character->DungeonEntryItemOptions = 0;
    Character->DungeonEntryItemDurationSerial = 0;
    Character->GMFlags = 0;
    Character->GMDungeonVisitor = false;
    Character->IsGuildRepresentative = false;
    Character->GuildRepresentativeCharIndex = 0;
    Character->NextBPRecoveryTimestamp = 0;
    Character->LastBPSavedEpoch = 0;
    Character->GuildTreasureBPRevision = 0;
    Character->LastBPSavedValue = 0;
    Character->GuildTreasurePendingKey = 0;
    Character->GuildTreasurePendingCompletionID[0] = 0;
    Character->GuildTreasurePendingDungeonID = 0;
    Character->GuildTreasurePendingBPUse = 0;
    Character->GuildTreasurePendingGoldBoxPoint = 0;
    memset(&Character->LegacyTicket, 0, sizeof(Character->LegacyTicket));
    memset(Character->WardrobeVisualIDs, 0, sizeof(Character->WardrobeVisualIDs));
    Character->PremiumServiceType=0;
    Character->PremiumExpPercent=0;
    Character->PremiumSkillExpPercent=0;
    Character->PremiumGPS=false;
    Character->PremiumExpiredAt=0;
    Character->PremiumDropRatePercent=0;
    Character->PremiumWarExpPercent=0;
    Character->NationRewardPercent=0;
    Character->PremiumAXPPercent=0;
    Character->PremiumForceWingExpPercent=0;
    Character->PremiumInventoryTabs=0;
    Character->PremiumWarehouseTabs=0;
    Character->PremiumRemoteWarehouse=false;
    Character->PremiumRemoteShop=false;
    Character->PremiumAgentShopSlots=0;
    Character->PremiumAgentShopQuantity=0;
    Character->PremiumRequestAmitySlots=0;
    Character->PremiumDungeonPlayTimeSeconds=0;
    Character->PlatinumBuffGrade=0;
    Character->PlatinumBuffExpiredAt=0;
    Character->PlatinumBuffSkillID=0;
    Character->GemGPSExpiredAt=0;
    Character->GemPointCount=0;
    Character->DeathBuffsEnded=false;
    Character->RevivedInPlace=false;
    Character->ReviveBroadcastPending=false;
    Character->BlessingBeadCount=0;
    memset(Character->BlessingBeads, 0, sizeof(Character->BlessingBeads));
    memset(&Character->SyncState, 0, sizeof(Character->SyncState));
	Character->SyncTimestamp = GetMonotonicMilliseconds();

	memcpy(&Character->Info, Info, sizeof(struct _RTCharacterInfo));
	memcpy(&Character->EquipmentInfo, EquipmentInfo, sizeof(struct _RTCharacterEquipmentInfo));
	memcpy(&Character->InventoryInfo, InventoryInfo, sizeof(struct _RTCharacterInventoryInfo));
	memcpy(&Character->SkillSlotInfo, SkillSlotInfo, sizeof(struct _RTCharacterSkillSlotInfo));
	memcpy(&Character->QuickSlotInfo, QuickSlotInfo, sizeof(struct _RTCharacterQuickSlotInfo));
	memcpy(&Character->QuestSlotInfo, QuestSlotInfo, sizeof(struct _RTCharacterQuestSlotInfo));
	memcpy(&Character->QuestFlagInfo, QuestFlagInfo, sizeof(struct _RTCharacterQuestFlagInfo));
	memset(&Character->TemporaryInventoryInfo, 0, sizeof(struct _RTCharacterInventoryInfo));
	memset(&Character->RecoveryInfo, 0, sizeof(struct _RTCharacterRecoveryInfo));
	memset(&Character->OverlordData, 0, sizeof(Character->OverlordData));
	memset(&Character->ForceWingInfo, 0, sizeof(Character->ForceWingInfo));
	memset(&Character->MythInfo, 0, sizeof(Character->MythInfo));
	memset(&Character->MeritInfo, 0, sizeof(Character->MeritInfo));
	memset(&Character->HonorMedalInfo, 0, sizeof(Character->HonorMedalInfo));
	memset(&Character->StellarLinkInfo, 0, sizeof(Character->StellarLinkInfo));
	memset(&Character->MercenaryInfo, 0, sizeof(Character->MercenaryInfo));
	memset(&Character->MercenaryActive, 0, sizeof(Character->MercenaryActive));
	Character->CollectionForceCount = 0;
	Character->TitleForceCount = 0;
	memset(Character->TitleSlots, 0, sizeof(Character->TitleSlots));
	Character->EventPassEffectSkillID = 0;
	memset(&Character->AwakenedAuraInfo, 0, sizeof(Character->AwakenedAuraInfo));
	Character->AwakenedAuraModeTimestamp = 0;
	Character->AwakenedAuraLastNotifyTimestamp = 0;
	Character->AwakenedAuraLastSaveTimestamp = 0;
	RTAnimaMasteryInitDefault(&Character->AnimaMasteryInfo);

	// A stackable item never has a quantity below 1: wrapped (negative) stacks are removed when the character loads and
	// an empty stack (0, e.g. granted without a quantity) counts as one unit, otherwise the client ignores the item
	// (dungeon entry items do nothing when clicked).
	for (Int32 Index = (Int32)Character->InventoryInfo.Count - 1; Index >= 0; Index--) {
		RTItemSlotRef Slot = &Character->InventoryInfo.Slots[Index];
		RTItemDataRef ItemData = RTRuntimeGetItemDataByIndex(Runtime, Slot->Item.ID);
		if (!ItemData || ItemData->MaxStackSize <= 1) continue;
		Bool IsQuest = ItemData->ItemType == RUNTIME_ITEM_TYPE_QUEST_S || ItemData->ItemType == RUNTIME_ITEM_TYPE_QUEST_N;
		Bool IsOptionScroll = RTItemTypeHasLowCount(ItemData->ItemType);

		if (IsQuest) {
			if (RTQuestItemGetCount(Slot->ItemOptions) == 0) {
				Slot->ItemOptions = (Slot->ItemOptions & ~0x7FULL) | 1;
				Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
				Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
			}
			continue;
		}

		if (IsOptionScroll) {
			if ((Slot->ItemOptions & 0x7FULL) == 0) {
				Slot->ItemOptions = (Slot->ItemOptions & ~0x7FULL) | 1;
				Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
				Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
			}
			/* Pocao tipo 27 sem valor (tooltip +0): o valor vai acima dos 7 bits da quantidade */
			UInt64 Normalized = RTItemNormalizeOptions(ItemData, Slot->ItemOptions);
			if (Normalized != Slot->ItemOptions) {
				Slot->ItemOptions = Normalized;
				Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
				Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
			}
			continue;
		}

		/* Opcoes com outro dado alem da quantidade passam de INT32_MAX sem estarem corrompidas: item de evento (999 Rudolphs = 999 << 22 | id,
		   105 pilhas foram apagadas aqui), presente de evento e elixir com valor acima dos 16 bits da quantidade */
		if (RTItemTypeHasEventCount(ItemData->ItemType) || ItemData->ItemType == RUNTIME_ITEM_TYPE_EVENT_LOTTERY) continue;
		if (RTItemStackCountMask(ItemData->ItemType) != UINT64_MAX && Slot->ItemOptions != 0) continue;

		if (Slot->ItemOptions == 0) {
			Slot->ItemOptions = 1;
			Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
			Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
			continue;
		}
		if (Slot->ItemOptions >= 1 && Slot->ItemOptions <= INT32_MAX) continue;
		/* Quantidade negativa em 32 ou 64 bits; entre os dois as opcoes sao outro dado (Pedra Divina de Selamento) */
		if (Slot->ItemOptions > UINT32_MAX && Slot->ItemOptions <= INT64_MAX) continue;

		RTInventoryClearSlot(Runtime, &Character->InventoryInfo, Slot->SlotIndex);
		Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
		Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
	}

	RTCharacterInitializeAttributes(Runtime, Character);
	RTMovementInitialize(
		Runtime,
		&Character->Movement,
		Info->Position.X,
		Info->Position.Y,
		RUNTIME_MOVEMENT_SPEED_BASE,
		RTCharacterIsGMWall(Character) ? 0 : RUNTIME_WORLD_TILE_WALL
	);
}

/* EP42 native resource formulas: 0x1405047b8 (HP), 0x14050486c (MP),
 * 0x1405b5334 (rank.enc char_newhp). The client adds these rank terms to
 * the base values in INITIALIZE; its current-resource notifications are totals. */
Int32 RTCharacterResourceRankBonus(
	RTRuntimeRef Runtime,
	RTCharacterRef Character,
	Bool IsHP
) {
	if (Character->ClientVersion != 681) return 0;
	Int64 SkillRank = Character->Info.Skill.Rank;
	Int64 Bonus = (SkillRank + 1) * SkillRank * 15 / 2 - 15;
	Int64 BattleRank = Character->Info.Style.BattleRank;
	if (IsHP && BattleRank >= 8 && Runtime->Context) {
		Int32 BattleStyle = Character->Info.Style.BattleStyle | (Character->Info.Style.ExtendedBattleStyle << 3);
		RTDataCharacterNewHPRef Formula = RTRuntimeDataCharacterNewHPGet(Runtime->Context, BattleStyle);
		if (Formula) Bonus += ((5 * BattleRank - 14) * BattleRank + 9) * Formula->Delta / 500;
	}
	/* Passive skills (skill_main type 4, the "Reforçar" and "Comum em Classes" lists) add flat HP (codes 1/60) and MP (code 2)
	   that the client sums on its own: a mage with skill 300 at level 2 shows exactly 133 more HP than the rank terms alone,
	   and the "transcendence type" ranks (Skill_Enhanced.enc) add theirs by overlord level (Iron Skin 3/3 = +20, Domain of the
	   Warrior 9/9 = +500). */
	for (UInt32 Index = 0; Index < Character->SkillSlotInfo.Count && Index < RUNTIME_CHARACTER_MAX_SKILL_SLOT_COUNT; Index++) {
		const struct _RTSkillSlot* Slot = &Character->SkillSlotInfo.Skills[Index];
		RTCharacterSkillDataRef Skill = RTRuntimeGetCharacterSkillDataByID(Runtime, Slot->ID);
		if (!Skill) continue;
		for (Int32 Value = 0; Value < Skill->ValueCount; Value++) {
			const struct _RTSkillValueData* Effect = &Skill->Values[Value];
			if (Skill->SkillType != 4) continue;
			Int32 Code = RTCanonicalForceCode(Effect->ForceID);
			if (IsHP ? (Code == 1 || Code == 60) : (Code == 2)) Bonus += ((Int64)Effect->Value[0] * Slot->Level + Effect->Value[1]) / 10;
		}

		/* Transcendence type of the skill: only the effect of the highest rank reached by the overlord level counts */
		if (Skill->SkillType != 4) continue;
		Int32 BattleStyle = Character->Info.Style.BattleStyle | (Character->Info.Style.ExtendedBattleStyle << 3);
		Int32 OverlordLevel = Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Level;
		Int32 BestRank = 0;
		Int64 BestValue = 0;
		for (size_t Row = 0; Row < sizeof(kRTSkillEnhancedRows) / sizeof(kRTSkillEnhancedRows[0]); Row++) {
			const struct _RTSkillEnhancedRow* Enhanced = &kRTSkillEnhancedRows[Row];
			if (Enhanced->SkillID != Slot->ID || Enhanced->BattleStyle != BattleStyle || Enhanced->OverlordLevel > OverlordLevel) continue;
			Int32 Code = RTCanonicalForceCode(Enhanced->Code);
			if (!(IsHP ? (Code == 1 || Code == 60) : (Code == 2))) continue;
			if (Enhanced->Rank > BestRank) { BestRank = Enhanced->Rank; BestValue = Enhanced->Value / 10; }
		}
		Bonus += BestValue;
	}
	/* Arcane Wing (normal grade, window "Asa Arcana"): +1 HP, all attacks and defense per wing level (level 100 shows +100 each) */
	if (IsHP) Bonus += Character->Info.Level[RUNTIME_CHARACTER_LEVEL_FORCEWING].Level;
	return (Int32)MAX(INT32_MIN, MIN(INT32_MAX, Bonus));
}

/* SP limit per battle rank 1..21 (reference: breaklee ServerData/Character/StyleMastery.xml, SpiritPointLimit).
 * Rank 1 has no SP. Not yet compared against an official EP42 capture. */
Int32 RTCharacterSPLimitForRank(Int32 BattleRank) {
	static const Int32 Limits[22] = { 0, 0, 5000, 10000, 15000, 20000, 25000, 25000, 25000, 25000, 25000, 25000, 25000, 25000, 25000, 25000, 25000, 25000, 25000, 30000, 35000, 35000 };
	if (BattleRank < 1) return 0;
	return Limits[MIN(BattleRank, 21)];
}

/* HP (1) ou MP (2) somado por uma tecnica de nivel 1 que o servidor concede: efeito do Passe ou Buff Platinum */
static Int32 RTCharacterGrantedSkillForce(RTRuntimeRef Runtime, Int32 SkillID, Int32 ForceID) {
	RTCharacterSkillDataRef Skill = SkillID > 0 ? RTRuntimeGetCharacterSkillDataByID(Runtime, SkillID) : NULL;
	Int32 Total = 0;
	for (Int32 Index = 0; Skill && Index < Skill->ValueCount; Index++) {
		if (Skill->Values[Index].ForceID == ForceID) Total += (Skill->Values[Index].Value[0] + Skill->Values[Index].Value[1]) / 10;
	}
	return Total;
}

/* Soma todos os efeitos dessa tecnica, com a mesma formula das tecnicas passivas */
static Void RTCharacterApplyGrantedSkill(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 SkillID) {
	RTCharacterSkillDataRef Skill = SkillID > 0 ? RTRuntimeGetCharacterSkillDataByID(Runtime, SkillID) : NULL;
	if (!Skill) return;
	Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] += RTCharacterGrantedSkillForce(Runtime, SkillID, 1);
	Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_MAX] += RTCharacterGrantedSkillForce(Runtime, SkillID, 2);
	for (Int32 Index = 0; Index < Skill->ValueCount; Index++) {
		const struct _RTSkillValueData* Effect = &Skill->Values[Index];
		if (Effect->ForceID == 1 || Effect->ForceID == 2) continue;
		RTApplyForceEffect(Character->Attributes.Values, Effect->ForceID, (Effect->Value[0] + Effect->Value[1]) / 10);
	}
}

Void RTCharacterInitializeAttributes(
	RTRuntimeRef Runtime,
	RTCharacterRef Character
) {
	/* Bot da Tierra Gloriosa: os atributos sao fixos; o buff de um jogador cairia aqui e trocaria a vida dele pela da classe */
	if (Character->IsWarBot) return;
	Character->Attributes.IsCharacter=true;
	memset(Character->Attributes.Values, 0, sizeof(Character->Attributes.Values));

	Int32 BattleStyleIndex = Character->Info.Style.BattleStyle | (Character->Info.Style.ExtendedBattleStyle << 3);

	// Battle Style Level Formula 

	RTBattleStyleLevelFormulaDataRef LevelFormula = RTRuntimeGetBattleStyleLevelFormulaData(Runtime, BattleStyleIndex);
	
	Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] = LevelFormula->BaseHP + LevelFormula->DeltaHP * (Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level - 1) / 10;
	Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_MAX] = LevelFormula->BaseMP + LevelFormula->DeltaMP * (Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level - 1) / 10;
	Character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_MAX] = RTCharacterSPLimitForRank(Character->Info.Style.BattleRank);
	Character->Attributes.Values[RUNTIME_ATTRIBUTE_BP_MAX] = RUNTIME_CHARACTER_BP_MAX;

	Character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT] = MAX(0, MIN(
		Character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_MAX],
		Character->Info.Resource.DiffSP
	));

	if (Character->IsGuildRepresentative) {
		Character->Attributes.Values[RUNTIME_ATTRIBUTE_BP_CURRENT] = MAX(0, MIN(
			RUNTIME_CHARACTER_BP_MAX,
			RUNTIME_CHARACTER_BP_MAX - Character->Info.Resource.DiffBP
		));
	} else {
		Character->Attributes.Values[RUNTIME_ATTRIBUTE_BP_CURRENT] = 0;
	}

	// Battle Style Class Formula 

	RTBattleStyleClassFormulaDataRef ClassFormula = RTRuntimeGetBattleStyleClassFormulaData(Runtime, BattleStyleIndex);

	struct { Int32 AttributeIndex; Int32* Values; } ClassFormulaIndices[] = {
		{ RUNTIME_ATTRIBUTE_ATTACK, ClassFormula->Attack },
		{ RUNTIME_ATTRIBUTE_MAGIC_ATTACK, ClassFormula->MagicAttack },
		{ RUNTIME_ATTRIBUTE_DEFENSE, ClassFormula->Defense },
		{ RUNTIME_ATTRIBUTE_ATTACK_RATE, ClassFormula->AttackRate },
		{ RUNTIME_ATTRIBUTE_DEFENSE_RATE, ClassFormula->DefenseRate },
		{ RUNTIME_ATTRIBUTE_DAMAGE_REDUCTION, ClassFormula->DamageReduction },
		{ RUNTIME_ATTRIBUTE_ACCURACY, ClassFormula->Accuracy },
		{ RUNTIME_ATTRIBUTE_PENETRATION, ClassFormula->Penetration },
		// TODO: Verify if class_hitpenel, class_penetpenel are really ment to be used as ignore or as character self penalty
		{ RUNTIME_ATTRIBUTE_IGNORE_ACCURACY, ClassFormula->AccuracyPenalty },
		{ RUNTIME_ATTRIBUTE_IGNORE_PENETRATION, ClassFormula->PenetrationPenalty },
	};

	Int32 ClassFormulaIndexCount = sizeof(ClassFormulaIndices) / sizeof(ClassFormulaIndices[0]);
	for (Int32 Index = 0; Index < ClassFormulaIndexCount; Index++) {
		Character->Attributes.Values[ClassFormulaIndices[Index].AttributeIndex] += (
			Character->Info.Style.BattleRank * ClassFormulaIndices[Index].Values[0] + ClassFormulaIndices[Index].Values[1]
		);
	}

	// Battle Style Stats Formula 

	RTBattleStyleStatsFormulaDataRef StatsFormula = RTRuntimeGetBattleStyleStatsFormulaData(Runtime, BattleStyleIndex);

	struct { Int32 AttributeIndex; Int32* Values; Int32 SlopeID; } StatsFormulaIndices[] = {
		{ RUNTIME_ATTRIBUTE_ATTACK, StatsFormula->Attack, StatsFormula->AttackSlopeID },
		{ RUNTIME_ATTRIBUTE_MAGIC_ATTACK, StatsFormula->MagicAttack, StatsFormula->MagicAttackSlopeID },
		{ RUNTIME_ATTRIBUTE_DAMAGE_REDUCTION, StatsFormula->DamageReduction, StatsFormula->DamageReductionSlopeID },
		{ RUNTIME_ATTRIBUTE_EVASION, StatsFormula->Evasion, StatsFormula->EvasionSlopeID },
		{ RUNTIME_ATTRIBUTE_ATTACK_RATE, StatsFormula->AttackRate, StatsFormula->AttackRateSlopeID },
		{ RUNTIME_ATTRIBUTE_DEFENSE_RATE, StatsFormula->DefenseRate, StatsFormula->DefenseRateSlopeID },
		{ RUNTIME_ATTRIBUTE_RESIST_CRITICAL_RATE, StatsFormula->ResistCriticalRate, StatsFormula->ResistCriticalRateSlopeID },
		{ RUNTIME_ATTRIBUTE_RESIST_SKILL_AMP, StatsFormula->ResistSkillAmp, StatsFormula->ResistSkillAmpSlopeID },
		{ RUNTIME_ATTRIBUTE_RESIST_CRITICAL_DAMAGE, StatsFormula->ResistCriticalDamage, StatsFormula->ResistCriticalDamageSlopeID },
		{ RUNTIME_ATTRIBUTE_RESIST_UNMOVABLE, StatsFormula->ResistUnmovable, StatsFormula->ResistUnmovableSlopeID },
		{ RUNTIME_ATTRIBUTE_RESIST_STUN, StatsFormula->ResistStun, StatsFormula->ResistStunSlopeID },
		{ RUNTIME_ATTRIBUTE_RESIST_DOWN, StatsFormula->ResistDown, StatsFormula->ResistDownSlopeID },
		{ RUNTIME_ATTRIBUTE_RESIST_KNOCK_BACK, StatsFormula->ResistKnockback, StatsFormula->ResistKnockbackSlopeID },
		{ RUNTIME_ATTRIBUTE_HP_MAX, StatsFormula->HP, StatsFormula->HPSlopeID },
		{ RUNTIME_ATTRIBUTE_MP_MAX, StatsFormula->MP, StatsFormula->MPSlopeID },
		{ RUNTIME_ATTRIBUTE_IGNORE_PENETRATION, StatsFormula->IgnorePenetration, StatsFormula->IgnorePenetrationSlopeID },
	};

	Int32 StatsFormulaIndexCount = sizeof(StatsFormulaIndices) / sizeof(StatsFormulaIndices[0]);
	Int32 StatsIndices[] = {
		RUNTIME_CHARACTER_STAT_STR,
		RUNTIME_CHARACTER_STAT_DEX,
		RUNTIME_CHARACTER_STAT_INT,
	};
	Int32 StatsIndexCount = sizeof(StatsIndices) / sizeof(StatsIndices[0]);
	Int32 EffectiveStats[3];
	Timestamp NowMs = GetMonotonicMilliseconds();
	for (Int32 i=0;i<StatsIndexCount;i++) EffectiveStats[i]=(Int32)MIN((Int64)INT32_MAX,
		(Int64)Character->Info.Stat[i]+RTStellarLinkStatBonus(Runtime->Context,&Character->StellarLinkInfo,StatsIndices[i])+
		RTStellarForceStatBonus(Runtime,&Character->StellarForceInfo,StatsIndices[i],NowMs)+
		RTCharacterSoulAbilityStatBonus(Runtime,Character,StatsIndices[i]));
	for (Int32 Index = 0; Index < StatsFormulaIndexCount; Index++) {
		Int32 AttributeValue = 0;

		for (Int32 StatsIndex = 0; StatsIndex < StatsIndexCount; StatsIndex++) {
			if (StatsFormulaIndices[Index].Values[StatsIndex] > 0) {
				RTBattleStyleSlopeDataRef SlopeData = RTRuntimeGetBattleStyleSlopeData(
					Runtime,
					StatsFormulaIndices[Index].SlopeID,
					EffectiveStats[StatsIndex]
				);

				AttributeValue += EffectiveStats[StatsIndex] * SlopeData->Slope + SlopeData->Intercept;
			}
		}

		Character->Attributes.Values[StatsFormulaIndices[Index].AttributeIndex] += AttributeValue / 1000;
	}

	Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] += RTCharacterResourceRankBonus(Runtime, Character, true);
	Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_MAX] += RTCharacterResourceRankBonus(Runtime, Character, false);
	Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] += RTEquipmentResourceBonus(Runtime, Character, true);
	Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_MAX] += RTEquipmentResourceBonus(Runtime, Character, false);
	if (Character->ClientVersion == 681) {
		Character->Attributes.Values[RUNTIME_ATTRIBUTE_CRITICAL_RATE] = 5;
		Character->Attributes.Values[RUNTIME_ATTRIBUTE_CRITICAL_RATE_MAX] = 50;
		Character->Attributes.Values[RUNTIME_ATTRIBUTE_CRITICAL_DAMAGE] = 20;
		RTEquipmentApplyCombatAttributes(Runtime, Character);
		if (Character->ForceWingInfo.Info.Grade > 0) {
			RTCharacterApplyForceWingAttributes(Runtime, Character);
		} else {
			Int32 WingLevel = Character->Info.Level[RUNTIME_CHARACTER_LEVEL_FORCEWING].Level;
			Character->Attributes.Values[RUNTIME_ATTRIBUTE_ATTACK] += WingLevel;
			Character->Attributes.Values[RUNTIME_ATTRIBUTE_MAGIC_ATTACK] += WingLevel;
			Character->Attributes.Values[RUNTIME_ATTRIBUTE_DEFENSE] += WingLevel;
		}
		/* Diagnostico 17/11: Dano Adicional de 287560 em todo golpe (nao existe no oficial); mostra quanto cada etapa soma */
		Int64 AddDmgSteps[8] = { 0 };
		Int32 AddDmgStep = 0;
		#define ADD_DMG_MARK() do { if (AddDmgStep < 8) AddDmgSteps[AddDmgStep++] = Character->Attributes.Values[RUNTIME_ATTRIBUTE_ADD_DAMAGE] + \
			Character->Attributes.Values[RUNTIME_ATTRIBUTE_PVE_ADD_DAMAGE]; } while (0)
		ADD_DMG_MARK();
		RTCharacterApplyOverlordMasteryAttributes(Runtime, Character);
		ADD_DMG_MARK();
		RTCharacterApplyMythAttributes(Runtime, Character);
		ADD_DMG_MARK();
		RTCharacterApplyMeritAttributes(Runtime, Character);
		ADD_DMG_MARK();
		RTCharacterApplySoulAbilityAttributes(Runtime, Character);
		ADD_DMG_MARK();
		RTCharacterApplyHonorMedalAttributes(Runtime, Character);
		RTStellarLinkApplyAttributes(Runtime->Context, &Character->StellarLinkInfo, Character->Attributes.Values);
		RTStellarForceApplyAttributes(Runtime, &Character->StellarForceInfo, Character->Attributes.Values, NowMs);
		RTMercenaryApplyAllAttributes(Runtime->Context, &Character->MercenaryActive, &Character->MercenaryReceived, Character->Attributes.Values, NowMs);
		RTMercenaryApplyFamiliarityAttributes(Runtime->Context, &Character->MercenaryInfo, Character->Attributes.Values);
		ADD_DMG_MARK();
		for (Int32 Index = 0; Index < Character->CollectionForceCount && Index < RUNTIME_CHARACTER_MAX_COLLECTION_FORCES; Index++) {
			Int32 ForceID = Character->CollectionForces[Index].ForceID, Value = Character->CollectionForces[Index].Value;
			if (!Value) continue;
			if (ForceID == 1) Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] += Value;
			else if (ForceID == 2) Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_MAX] += Value;
			else RTApplyForceEffect(Character->Attributes.Values, ForceID, Value);
		}
		for (Int32 Index = 0; Index < Character->TitleForceCount && Index < RUNTIME_CHARACTER_MAX_TITLE_FORCES; Index++) {
			Int32 ForceID = Character->TitleForces[Index].ForceID, Value = Character->TitleForces[Index].Value;
			if (ForceID == 1) Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] += Value;
			else if (ForceID == 2) Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_MAX] += Value;
			else RTApplyForceEffect(Character->Attributes.Values, ForceID, Value);
		}
		RTDispatchStatBuffApply(&Character->DispatchInfo, Character->Attributes.Values);
		if (RTCharacterQuestFlagIsSet(Character, RUNTIME_ALTAR_QUEST_ID)) {
			RTAltarBonusApply(&Character->AltarInfo, Character->Attributes.Values);
		}
		/* Efeito especial do Passe (skill.enc skill_value 701-703) e Buff Platinum (581-586) */
		RTCharacterApplyGrantedSkill(Runtime, Character, Character->EventPassEffectSkillID);
		RTCharacterApplyGrantedSkill(Runtime, Character, Character->PlatinumBuffSkillID);
		RTAwakenedAuraApplyAttributes(Runtime, Character);
		RTAnimaMasteryApplyAttributes(Runtime, Character);
		ADD_DMG_MARK();
		RTBuffListApply(&Character->BuffList, Character->Attributes.Values);
		ADD_DMG_MARK();
		#undef ADD_DMG_MARK
		LogMessageFormat(LOG_LEVEL_ERROR, "ADD_DAMAGE steps: base+equip+wing=%lld overlord=%lld myth=%lld merit=%lld soul=%lld medal=%lld collection=%lld buffs=%lld",
			(long long)AddDmgSteps[0], (long long)AddDmgSteps[1], (long long)AddDmgSteps[2], (long long)AddDmgSteps[3],
			(long long)AddDmgSteps[4], (long long)AddDmgSteps[5], (long long)AddDmgSteps[6], (long long)AddDmgSteps[7]);
	} else {
		RTAnimaMasteryApplyAttributes(Runtime, Character);
		RTBuffListApply(&Character->BuffList, Character->Attributes.Values);
	}

	if (Character->ClientVersion == 681) {
		// Diagnostic: compare with the client's character window (attack, accuracy, amp, critical rate/damage, hit, penetration)
		LogMessageFormat(
			LOG_LEVEL_INFO,
			"Combat attributes: atk=%d matk=%d def=%d accuracy=%d sword_amp=%d magic_amp=%d crit_rate=%d crit_rate_max=%d crit_dmg=%d attack_rate=%d penetration=%d evasion=%d str=%d dex=%d int=%d rank=%d",
			(Int32)Character->Attributes.Values[RUNTIME_ATTRIBUTE_ATTACK],
			(Int32)Character->Attributes.Values[RUNTIME_ATTRIBUTE_MAGIC_ATTACK],
			(Int32)Character->Attributes.Values[RUNTIME_ATTRIBUTE_DEFENSE],
			(Int32)Character->Attributes.Values[RUNTIME_ATTRIBUTE_ACCURACY],
			(Int32)Character->Attributes.Values[RUNTIME_ATTRIBUTE_SWORD_SKILL_AMP],
			(Int32)Character->Attributes.Values[RUNTIME_ATTRIBUTE_MAGIC_SKILL_AMP],
			(Int32)Character->Attributes.Values[RUNTIME_ATTRIBUTE_CRITICAL_RATE],
			(Int32)Character->Attributes.Values[RUNTIME_ATTRIBUTE_CRITICAL_RATE_MAX],
			(Int32)Character->Attributes.Values[RUNTIME_ATTRIBUTE_CRITICAL_DAMAGE],
			(Int32)Character->Attributes.Values[RUNTIME_ATTRIBUTE_ATTACK_RATE],
			(Int32)Character->Attributes.Values[RUNTIME_ATTRIBUTE_PENETRATION],
			(Int32)Character->Attributes.Values[RUNTIME_ATTRIBUTE_EVASION],
			(Int32)Character->Info.Stat[RUNTIME_CHARACTER_STAT_STR],
			(Int32)Character->Info.Stat[RUNTIME_CHARACTER_STAT_DEX],
			(Int32)Character->Info.Stat[RUNTIME_CHARACTER_STAT_INT],
			(Int32)Character->Info.Style.BattleRank
		);
	}

	/* Restore saved deficits after every maximum contribution has been applied. */
	if (RTCharacterIsGMGod(Character)) {
		Character->Attributes.Values[RUNTIME_ATTRIBUTE_RESIST_STUN] = MAX(Character->Attributes.Values[RUNTIME_ATTRIBUTE_RESIST_STUN], 10000);
		Character->Attributes.Values[RUNTIME_ATTRIBUTE_RESIST_DOWN] = MAX(Character->Attributes.Values[RUNTIME_ATTRIBUTE_RESIST_DOWN], 10000);
		Character->Attributes.Values[RUNTIME_ATTRIBUTE_RESIST_KNOCK_BACK] = MAX(Character->Attributes.Values[RUNTIME_ATTRIBUTE_RESIST_KNOCK_BACK], 10000);
		Character->Attributes.Values[RUNTIME_ATTRIBUTE_RESIST_UNMOVABLE] = MAX(Character->Attributes.Values[RUNTIME_ATTRIBUTE_RESIST_UNMOVABLE], 10000);
		Character->Attributes.Values[RUNTIME_ATTRIBUTE_RESIST_SUPPRESSION] = MAX(Character->Attributes.Values[RUNTIME_ATTRIBUTE_RESIST_SUPPRESSION], 10000);
		Character->Attributes.Values[RUNTIME_ATTRIBUTE_RESIST_SILENCE] = MAX(Character->Attributes.Values[RUNTIME_ATTRIBUTE_RESIST_SILENCE], 10000);
	}
	Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = MAX(0, MIN(
		Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX],
		Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] - Character->Info.Resource.DiffHP));
	Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT] = MAX(0, MIN(
		Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_MAX],
		Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_MAX] - Character->Info.Resource.DiffMP));
}

Int32 RTCharacterInitializeResourceBase(RTRuntimeRef Runtime, RTCharacterRef Character, Bool IsHP) {
	/* O cliente soma sozinho o Passe (S2C 3003), o Buff Platinum (S2C 2767), o HP do Altar (0x14051C23C) e os titulos (0x140519B30) */
	Int32 Granted = 0, Titles = 0;
	for (Int32 Index = 0; Index < Character->TitleForceCount && Index < RUNTIME_CHARACTER_MAX_TITLE_FORCES; Index++) {
		if (Character->TitleForces[Index].ForceID == (IsHP ? 1 : 2)) Titles += Character->TitleForces[Index].Value;
	}
	if (Character->ClientVersion == 681) {
		Granted = RTCharacterGrantedSkillForce(Runtime, Character->EventPassEffectSkillID, IsHP ? 1 : 2) +
			RTCharacterGrantedSkillForce(Runtime, Character->PlatinumBuffSkillID, IsHP ? 1 : 2);
	}
	return Character->Attributes.Values[IsHP ? RUNTIME_ATTRIBUTE_HP_MAX : RUNTIME_ATTRIBUTE_MP_MAX] -
		RTCharacterResourceRankBonus(Runtime, Character, IsHP) - RTEquipmentResourceBonus(Runtime, Character, IsHP) - Granted - Titles -
		(IsHP ? RTCharacterAltarForce(Character, 1) : 0);
}

Int32 RTCharacterAltarForce(RTCharacterRef Character, Int32 ForceCode) {
	return RTCharacterQuestFlagIsSet(Character, RUNTIME_ALTAR_QUEST_ID) ? RTAltarBonusForce(&Character->AltarInfo, ForceCode) : 0;
}

Void RTCharacterRefreshEquipmentAttributes(RTRuntimeRef Runtime, RTCharacterRef Character) {
	Int32 PreviousHP = Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT];
	Int32 PreviousMP = Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT];
	RTCharacterInitializeAttributes(Runtime, Character);
	Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = MAX(0, MIN(PreviousHP, Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX]));
	Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT] = MAX(0, MIN(PreviousMP, Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_MAX]));
	Character->Info.Resource.DiffHP = Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] - Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT];
	Character->Info.Resource.DiffMP = Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_MAX] - Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT];
	Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
	Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
}

Bool RTCharacterIsAlive(
	RTRuntimeRef Runtime,
	RTCharacterRef Character
) {
    return Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] > 0;
}

Bool RTCharacterIsUnmovable(
	RTRuntimeRef Runtime,
	RTCharacterRef Character
) {
	return false;
}

Bool RTCharacterReviveInPlace(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 Percent, Bool KeepBuffs) {
	if (RTCharacterIsAlive(Runtime, Character)) return false;
	RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);
	if (World && World->Mandarat.Enabled) return false;

	Int32* Values = Character->Attributes.Values;
	Percent = MAX(1, MIN(100, Percent));
	Int64 HP = MAX((Int64)1, (Int64)Values[RUNTIME_ATTRIBUTE_HP_MAX] * Percent / 100);
	Int64 MP = (Int64)Values[RUNTIME_ATTRIBUTE_MP_MAX] * Percent / 100;
	Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = (Int32)HP;
	Values[RUNTIME_ATTRIBUTE_MP_CURRENT] = (Int32)MAX(MP, (Int64)Values[RUNTIME_ATTRIBUTE_MP_CURRENT]);
	Character->Info.Resource.DiffHP = Values[RUNTIME_ATTRIBUTE_HP_MAX] - Values[RUNTIME_ATTRIBUTE_HP_CURRENT];
	Character->Info.Resource.DiffMP = Values[RUNTIME_ATTRIBUTE_MP_MAX] - Values[RUNTIME_ATTRIBUTE_MP_CURRENT];
	Character->DeathBuffsEnded = !KeepBuffs;
	Character->RevivedInPlace = true;
	Character->ReviveBroadcastPending = true;
	Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
	Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
	return true;
}

static Bool RTCharacterDungeonSegmentClear(
    RTRuntimeRef Runtime, RTWorldRef World, RTCharacterRef Character,
    Int32 FromX, Int32 FromY, Int32 ToX, Int32 ToY
) {
    if (RTCharacterIsGMWall(Character)) return true;
    if (!World || !World->Tiles || !World->Active || World->Type == RUNTIME_WORLD_TYPE_GLOBAL) return true;
    return RTWorldTraceMovement(Runtime, World, FromX, FromY, ToX, ToY, NULL, NULL,
        Character->Movement.CollisionMask, Character->Movement.IgnoreMask);
}

static Bool RTCharacterChaosEntranceBlocksExit(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 FromX, Int32 ToX) {
    if (RTCharacterIsGMWall(Character)) return false;
    if (FromX >= ToX) return false;
    RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);
    return World && RTDungeonChaosEntranceBlocksExit(World->DungeonID, FromX, ToX);
}

Bool RTCharacterMovementBegin(
	RTRuntimeRef Runtime,
	RTCharacterRef Character,
	Int32 WorldID,
	Int32 PositionBeginX,
	Int32 PositionBeginY,
	Int32 PositionCurrentX,
	Int32 PositionCurrentY,
	Int32 PositionEndX,
	Int32 PositionEndY
) {
	if (!RTCharacterIsAlive(Runtime, Character)) return false;
	if (RTCharacterIsUnmovable(Runtime, Character)) return false;
	if (Character->Info.Position.WorldID != WorldID) return false;
    if (RTCharacterChaosEntranceBlocksExit(Runtime, Character, Character->Movement.PositionCurrent.X, PositionBeginX) ||
        RTCharacterChaosEntranceBlocksExit(Runtime, Character, PositionBeginX, PositionCurrentX) ||
        RTCharacterChaosEntranceBlocksExit(Runtime, Character, PositionCurrentX, PositionEndX)) return false;

    RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);
    if (!RTCharacterDungeonSegmentClear(Runtime, World, Character, Character->Movement.PositionCurrent.X,
            Character->Movement.PositionCurrent.Y, PositionBeginX, PositionBeginY) ||
        !RTCharacterDungeonSegmentClear(Runtime, World, Character, PositionBeginX, PositionBeginY,
            PositionCurrentX, PositionCurrentY)) return false;

	Int32 DeltaStartX = Character->Movement.PositionBegin.X - PositionBeginX;
	Int32 DeltaStartY = Character->Movement.PositionBegin.Y - PositionBeginY;
	Int32 DeltaCurrentX = Character->Movement.PositionCurrent.X - PositionBeginX;
	Int32 DeltaCurrentY = Character->Movement.PositionCurrent.Y - PositionBeginY;
	Int32 PositionChunkX = Character->Movement.PositionCurrent.X >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT;
	Int32 PositionChunkY = Character->Movement.PositionCurrent.Y >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT;

	if ((Character->Movement.IsMoving) ||
		(!RTCharacterIsGM(Character) && (
			DeltaStartX * DeltaStartX > RUNTIME_MOVEMENT_MAX_ERROR_TOLERANCE ||
			DeltaStartY * DeltaStartY > RUNTIME_MOVEMENT_MAX_ERROR_TOLERANCE ||
			DeltaCurrentX * DeltaCurrentX > RUNTIME_MOVEMENT_MAX_ERROR_TOLERANCE ||
			DeltaCurrentY * DeltaCurrentY > RUNTIME_MOVEMENT_MAX_ERROR_TOLERANCE))) {
		return false;
	}

	Int32 ChunkDeltaX = (PositionCurrentX >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT) - PositionChunkX;
	Int32 ChunkDeltaY = (PositionCurrentY >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT) - PositionChunkY;

	if (!RTCharacterIsGM(Character) && (ChunkDeltaX < -1 || ChunkDeltaX > 1 ||
		ChunkDeltaY < -1 || ChunkDeltaY > 1)) {
		return false;
	}

	// TODO: Check if PositionCurrent means the position the character stops after collision tracement

	Character->Movement.PositionBegin.X -= DeltaStartX;
	Character->Movement.PositionBegin.Y -= DeltaStartY;
	Character->Movement.PositionCurrent.X -= DeltaCurrentX;
	Character->Movement.PositionCurrent.Y -= DeltaCurrentY;
	Character->Movement.PositionEnd.X = PositionEndX;
	Character->Movement.PositionEnd.Y = PositionEndY;
	Character->Movement.Waypoints[0].X = PositionBeginX;
	Character->Movement.Waypoints[0].Y = PositionBeginY;
	Character->Movement.Waypoints[1].X = PositionCurrentX;
	Character->Movement.Waypoints[1].Y = PositionCurrentY;
	Character->Movement.WaypointCount = 2;

	RTMovementStartDeadReckoning(Runtime, &Character->Movement);

	Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
	Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;

	if (ChunkDeltaX != 0 || ChunkDeltaY != 0) {
		RTRuntimeBroadcastEvent(
			Runtime,
			RUNTIME_EVENT_CHARACTER_CHUNK_UPDATE,
			World,
			kEntityNull,
			Character->ID,
			PositionCurrentX,
			PositionCurrentY
		);
	}

	return true;
}

Bool RTCharacterMovementChange(
	RTRuntimeRef Runtime,
	RTCharacterRef Character,
	Int32 WorldID,
	Int32 PositionBeginX,
	Int32 PositionBeginY,
	Int32 PositionCurrentX,
	Int32 PositionCurrentY,
	Int32 PositionEndX,
	Int32 PositionEndY
) {
	if (!RTCharacterIsAlive(Runtime, Character)) return false;
	if (RTCharacterIsUnmovable(Runtime, Character)) return false;
    if (Character->Info.Position.WorldID != WorldID) return false;
    if (RTCharacterChaosEntranceBlocksExit(Runtime, Character, Character->Movement.PositionCurrent.X, PositionBeginX) ||
        RTCharacterChaosEntranceBlocksExit(Runtime, Character, PositionBeginX, PositionCurrentX) ||
        RTCharacterChaosEntranceBlocksExit(Runtime, Character, PositionCurrentX, PositionEndX)) return false;

	if (PositionBeginX < 0 || PositionBeginX >= RUNTIME_WORLD_SIZE ||
		PositionBeginY < 0 || PositionBeginY >= RUNTIME_WORLD_SIZE ||
		PositionEndX < 0 || PositionEndX >= RUNTIME_WORLD_SIZE ||
		PositionEndY < 0 || PositionEndY >= RUNTIME_WORLD_SIZE ||
		PositionCurrentX < 0 || PositionCurrentX >= RUNTIME_WORLD_SIZE ||
		PositionCurrentY < 0 || PositionCurrentY >= RUNTIME_WORLD_SIZE) {
		return false;
	}

    RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);
    if (!Character->Movement.IsMoving) {
        if (!RTWorldTraceMovement(Runtime, World, Character->Movement.PositionCurrent.X,
                Character->Movement.PositionCurrent.Y, PositionBeginX, PositionBeginY,
                NULL, NULL, Character->Movement.CollisionMask, Character->Movement.IgnoreMask) ||
            !RTWorldTraceMovement(Runtime, World, PositionBeginX, PositionBeginY,
                PositionCurrentX, PositionCurrentY, NULL, NULL,
                Character->Movement.CollisionMask, Character->Movement.IgnoreMask)) return false;
        return RTCharacterMovementBegin(Runtime, Character, WorldID,
            PositionBeginX, PositionBeginY, PositionCurrentX, PositionCurrentY, PositionEndX, PositionEndY);
    }
    if (!RTCharacterDungeonSegmentClear(Runtime, World, Character, Character->Movement.PositionCurrent.X,
            Character->Movement.PositionCurrent.Y, PositionBeginX, PositionBeginY) ||
        !RTCharacterDungeonSegmentClear(Runtime, World, Character, PositionBeginX, PositionBeginY,
            PositionCurrentX, PositionCurrentY)) return false;

    RTPositionRef WaypointA = &Character->Movement.Waypoints[0];
    RTPositionRef WaypointB = &Character->Movement.Waypoints[1];
	Int32 DeltaX = WaypointB->X - WaypointA->X;
	Int32 DeltaY = WaypointB->Y - WaypointA->Y;
	Int32 AbsDeltaX = (DeltaX < 0) ? -DeltaX : DeltaX;
	Int32 AbsDeltaY = (DeltaY < 0) ? -DeltaY : DeltaY;

	Int32 DeltaStartX, DeltaStartY;
	if (AbsDeltaX >= AbsDeltaY) {
		if (AbsDeltaX == 0) {
			AbsDeltaX = 1;
		}

		Int32 OffsetX = (DeltaX > 0) ? (PositionBeginX - WaypointA->X) : (WaypointA->X - PositionBeginX);
		Int32 OffsetY = (AbsDeltaY * OffsetX + (AbsDeltaX >> 1)) / AbsDeltaX;

		if (DeltaY < 0)
			OffsetY = -OffsetY;

		DeltaStartX = WaypointA->X + OffsetX * DeltaX / AbsDeltaX - PositionBeginX;
		DeltaStartY = WaypointA->Y + OffsetY - PositionBeginY;
	}
	else {
		Int32 OffsetY = (DeltaY > 0) ? (PositionBeginY - WaypointA->Y) : (WaypointA->Y - PositionBeginY);
		Int32 OffsetX = (AbsDeltaX * OffsetY + (AbsDeltaY >> 1)) / AbsDeltaY;

		if (DeltaX < 0)
			OffsetX = -OffsetX;

		DeltaStartX = WaypointA->X + OffsetX - PositionBeginX;
		DeltaStartY = WaypointA->Y + OffsetY * DeltaY / AbsDeltaY - PositionBeginY;
	}

	if (!RTCharacterIsGM(Character) && (
		DeltaStartX * DeltaStartX > RUNTIME_MOVEMENT_MAX_ERROR_TOLERANCE ||
		DeltaStartY * DeltaStartY > RUNTIME_MOVEMENT_MAX_ERROR_TOLERANCE)) {
		return false;
	}

	Int32 PositionChunkX = Character->Movement.PositionCurrent.X >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT;
	Int32 PositionChunkY = Character->Movement.PositionCurrent.Y >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT;
	Int32 DeltaChunkX = (PositionCurrentX >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT) - PositionChunkX;
	Int32 DeltaChunkY = (PositionCurrentY >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT) - PositionChunkY;

	if (!RTCharacterIsGM(Character) && (DeltaChunkX < -1 || DeltaChunkX > 1 ||
		DeltaChunkY < -1 || DeltaChunkY > 1)) {
		return false;
	}

	WaypointA->X = PositionBeginX;
	WaypointA->Y = PositionBeginY;
	WaypointB->X = PositionCurrentX;
	WaypointB->Y = PositionCurrentY;
	Character->Movement.WaypointCount = 2;
	Character->Movement.PositionBegin.X = PositionBeginX;
	Character->Movement.PositionBegin.Y = PositionBeginY;
	Character->Movement.PositionCurrent.X = PositionBeginX;
	Character->Movement.PositionCurrent.Y = PositionBeginY;
	Character->Movement.PositionEnd.X = PositionEndX;
	Character->Movement.PositionEnd.Y = PositionEndY;

	RTMovementStartDeadReckoning(Runtime, &Character->Movement);

	Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
	Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;

	if (DeltaChunkX != 0 || DeltaChunkY != 0) {
		RTRuntimeBroadcastEvent(
			Runtime,
			RUNTIME_EVENT_CHARACTER_CHUNK_UPDATE,
			World,
			kEntityNull,
			Character->ID,
			PositionCurrentX,
			PositionCurrentY
		);
	}

	return true;
}

Bool RTCharacterMovementEnd(
	RTRuntimeRef Runtime,
	RTCharacterRef Character,
	Int32 PositionX,
	Int32 PositionY
) {
	if (!RTCharacterIsAlive(Runtime, Character)) return false;
	if (RTCharacterIsUnmovable(Runtime, Character)) return false;
    if (RTCharacterChaosEntranceBlocksExit(Runtime, Character,
        Character->Movement.PositionCurrent.X, PositionX)) return false;
	/* Combat can finish a walk before its queued stop reaches the server. */
	if (!Character->Movement.IsMoving) {
		return !Character->Movement.IsDeadReckoning &&
			Character->Movement.PositionCurrent.X==PositionX && Character->Movement.PositionCurrent.Y==PositionY &&
			Character->Movement.PositionBegin.X==PositionX && Character->Movement.PositionBegin.Y==PositionY &&
			Character->Movement.PositionEnd.X==PositionX && Character->Movement.PositionEnd.Y==PositionY;
	}

    RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);
    if (!RTCharacterDungeonSegmentClear(Runtime, World, Character, Character->Movement.PositionCurrent.X,
            Character->Movement.PositionCurrent.Y, PositionX, PositionY)) return false;

	RTPositionRef WaypointA = &Character->Movement.Waypoints[0];
	RTPositionRef WaypointB = &Character->Movement.Waypoints[1];
	Int32 DeltaX = WaypointB->X - WaypointA->X;
	Int32 DeltaY = WaypointB->Y - WaypointA->Y;
	Int32 AbsDeltaX = (DeltaX < 0) ? -DeltaX : DeltaX;
	Int32 AbsDeltaY = (DeltaY < 0) ? -DeltaY : DeltaY;

	Int32 DeltaStartX, DeltaStartY;
	if (AbsDeltaX >= AbsDeltaY) {
		if (AbsDeltaX == 0) {
			AbsDeltaX = 1;
		}

		Int32 OffsetX = (DeltaX > 0) ? (PositionX - WaypointA->X) : (WaypointA->X - PositionX);
		Int32 OffsetY = (AbsDeltaY * OffsetX + (AbsDeltaX >> 1)) / AbsDeltaX;

		if (DeltaY < 0) {
			OffsetY = -OffsetY;
		}

		DeltaStartX = WaypointA->X + OffsetX * DeltaX / AbsDeltaX - PositionX;
		DeltaStartY = WaypointA->Y + OffsetY - PositionY;
	}
	else {
		Int32 OffsetY = (DeltaY > 0) ? (PositionY - WaypointA->Y) : (WaypointA->Y - PositionY);
		Int32 OffsetX = (AbsDeltaX * OffsetY + (AbsDeltaY >> 1)) / AbsDeltaY;

		if (DeltaX < 0) {
			OffsetX = -OffsetX;
		}

		DeltaStartX = WaypointA->X + OffsetX - PositionX;
		DeltaStartY = WaypointA->Y + OffsetY * DeltaY / AbsDeltaY - PositionY;
	}

	if (!RTCharacterIsGM(Character) && (
		DeltaStartX * DeltaStartX > RUNTIME_MOVEMENT_MAX_ERROR_TOLERANCE ||
		DeltaStartY * DeltaStartY > RUNTIME_MOVEMENT_MAX_ERROR_TOLERANCE)) {
		return false;
	}

	Int32 OldChunkX = Character->Movement.PositionCurrent.X >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT;
	Int32 OldChunkY = Character->Movement.PositionCurrent.Y >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT;
	Int32 NewChunkX = PositionX >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT;
	Int32 NewChunkY = PositionY >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT;

	Character->Movement.PositionBegin.X = PositionX;
	Character->Movement.PositionBegin.Y = PositionY;
	Character->Movement.PositionCurrent.X = PositionX;
	Character->Movement.PositionCurrent.Y = PositionY;
	Character->Movement.PositionEnd.X = PositionX;
	Character->Movement.PositionEnd.Y = PositionY;

	RTMovementEndDeadReckoning(Runtime, &Character->Movement);

	Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
	Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;

	if (OldChunkX != NewChunkX || OldChunkY != NewChunkY) {
		RTRuntimeBroadcastEvent(
			Runtime,
			RUNTIME_EVENT_CHARACTER_CHUNK_UPDATE,
			World,
			kEntityNull,
			Character->ID,
			PositionX,
			PositionY
		);
	}

	return true;
}

Bool RTCharacterApplyCombatDash(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 X, Int32 Y,
    Int32 LandingX, Int32 LandingY, Int32 Reach) {
    if (!Character) return false;
    Int32 CurrentX = Character->Movement.PositionCurrent.X, CurrentY = Character->Movement.PositionCurrent.Y;
    if (X < 0 || Y < 0 || X >= RUNTIME_WORLD_SIZE || Y >= RUNTIME_WORLD_SIZE) return false;
    Int32 DX = X - CurrentX, DY = Y - CurrentY;
    Int32 Distance = MAX(ABS(DX), ABS(DY));
    Int32 Limit = MAX(1, Reach);
    if (!Distance || Distance > Limit + 2) return false;

    // The target's tile may be occupied. Stop one tile short or before a wall.
    Int32 Steps = MIN(Distance - 1, Limit);
    Int32 EndX = CurrentX + DX * Steps / Distance, EndY = CurrentY + DY * Steps / Distance;
    // EP42 sends the animation landing independently of the attacked mob's tile.
    if (LandingX >= 0 && LandingY >= 0 && LandingX < RUNTIME_WORLD_SIZE && LandingY < RUNTIME_WORLD_SIZE &&
        RTCalculateDistance(CurrentX, CurrentY, LandingX, LandingY) <= Limit + 1 &&
        RTCalculateDistance(X, Y, LandingX, LandingY) <= Distance &&
        LandingX >= MIN(CurrentX, X) - 1 && LandingX <= MAX(CurrentX, X) + 1 &&
        LandingY >= MIN(CurrentY, Y) - 1 && LandingY <= MAX(CurrentY, Y) + 1) {
        EndX = LandingX;
        EndY = LandingY;
    }
    RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);
    RTWorldTraceMovement(Runtime, World, CurrentX, CurrentY, EndX, EndY, &EndX, &EndY,
        Character->Movement.CollisionMask, Character->Movement.IgnoreMask);
    Character->CombatDashTolerance = MIN(Limit * 2, 64);
    Bool Moved = RTCharacterPrepareCombatPosition(Runtime, Character, EndX, EndY);
    // The client can snap to a neighbouring tile when its attack animation lands.
    Character->CombatDashTolerance = Moved ? 4 : 0;
    return Moved;
}

Bool RTCharacterResyncPosition(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 X, Int32 Y) {
    if (!Character || !RTCharacterIsAlive(Runtime, Character) || RTCharacterIsUnmovable(Runtime, Character)) return false;
    if (X < 0 || Y < 0 || X >= RUNTIME_WORLD_SIZE || Y >= RUNTIME_WORLD_SIZE) return false;
    RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);
    if (!World) return false;
    RTMovementUpdateDeadReckoning(Runtime, &Character->Movement);
    Int32 CurrentX = Character->Movement.PositionCurrent.X, CurrentY = Character->Movement.PositionCurrent.Y;
    if (CurrentX < 0 || CurrentY < 0 || CurrentX >= RUNTIME_WORLD_SIZE || CurrentY >= RUNTIME_WORLD_SIZE) return false;
    Int64 DX = (Int64)X - CurrentX, DY = (Int64)Y - CurrentY;
    if (!RTCharacterIsGM(Character) && DX * DX + DY * DY > (Int64)RUNTIME_MOVEMENT_RESYNC_MAX_DISTANCE * RUNTIME_MOVEMENT_RESYNC_MAX_DISTANCE) return false;
    if (RTCharacterChaosEntranceBlocksExit(Runtime, Character, CurrentX, X)) return false;
    if ((X != CurrentX || Y != CurrentY) &&
        !RTCharacterIsGMWall(Character) &&
        World->Tiles &&
        !RTWorldTraceMovement(Runtime, World, CurrentX, CurrentY, X, Y, NULL, NULL,
            Character->Movement.CollisionMask, Character->Movement.IgnoreMask) &&
        !RTWorldHasWalkablePath(Runtime, World, CurrentX, CurrentY, X, Y,
            Character->Movement.CollisionMask, Character->Movement.IgnoreMask)) {
        return false;
    }
    Bool ChunkChanged = (X >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT) != (CurrentX >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT) ||
        (Y >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT) != (CurrentY >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT);
    Character->Movement.PositionBegin.X = Character->Movement.PositionCurrent.X = Character->Movement.PositionEnd.X = X;
    Character->Movement.PositionBegin.Y = Character->Movement.PositionCurrent.Y = Character->Movement.PositionEnd.Y = Y;
    Character->Movement.Waypoints[0].X = Character->Movement.Waypoints[1].X = X;
    Character->Movement.Waypoints[0].Y = Character->Movement.Waypoints[1].Y = Y;
    Character->Movement.WaypointCount = 0;
    RTMovementEndDeadReckoning(Runtime, &Character->Movement);
    Character->Movement.IsMoving = false;
    Character->Info.Position.X = X;
    Character->Info.Position.Y = Y;
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
    if (ChunkChanged) RTRuntimeBroadcastEvent(Runtime, RUNTIME_EVENT_CHARACTER_CHUNK_UPDATE, World, kEntityNull, Character->ID, X, Y);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "Character position resynced: character=%d world=%d server=(%d,%d) client=(%d,%d)",
        (Int32)Character->CharacterIndex, World->WorldIndex, CurrentX, CurrentY, X, Y);
    return true;
}

Bool RTCharacterPrepareCombatPosition(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 X, Int32 Y) {
    if (!Character || !RTCharacterIsAlive(Runtime,Character) || RTCharacterIsUnmovable(Runtime,Character)) return false;
    if (X<0 || Y<0 || X>=RUNTIME_WORLD_SIZE || Y>=RUNTIME_WORLD_SIZE) return false;
    RTMovementUpdateDeadReckoning(Runtime,&Character->Movement);
    Int32 CurrentX=Character->Movement.PositionCurrent.X,CurrentY=Character->Movement.PositionCurrent.Y;
    if (CurrentX<0 || CurrentY<0 || CurrentX>=RUNTIME_WORLD_SIZE || CurrentY>=RUNTIME_WORLD_SIZE) return false;
    /* Six tiles only reconcile an existing walk. A stationary character does
     * not gain a six-tile teleport on every skill request. */
    Int32 Tolerance=(Character->Movement.IsMoving || Character->Movement.IsDeadReckoning)?6:1;
    /* Andando, mas a estimativa ja chegou ao fim do trecho conhecido (falta a atualizacao do proximo trecho): o cliente pode
     * estar adiante ate o que daria para andar desde entao. Limite pela velocidade e pelo tempo, com o traco de colisao abaixo;
     * sem isso todo golpe virava "Miss" ate o fim da caminhada (20/11, canal 5: server=(121,126) client=(148..160,127)). */
    if (Character->Movement.IsMoving && !Character->Movement.IsDeadReckoning) {
        Float32 Walked=Character->Movement.Speed*(Float32)(GetMonotonicMilliseconds()-Character->Movement.TickCount)/1000.0f-Character->Movement.Base;
        Int32 Ahead=Walked>0 ? (Int32)Walked+2 : 0;
        if (Ahead>RUNTIME_COMBAT_MAX_STALE_WALK) Ahead=RUNTIME_COMBAT_MAX_STALE_WALK;
        if (Ahead>Tolerance) Tolerance=Ahead;
    }
    /* One request after a dash skill may land farther (RTCharacterApplyCombatDash) */
    if (Character->CombatDashTolerance>Tolerance) Tolerance=Character->CombatDashTolerance;
    Character->CombatDashTolerance=0;
    Int64 DX=(Int64)X-CurrentX,DY=(Int64)Y-CurrentY;
    /* Walking: Euclidean bound. Stationary: one tile in any direction, the diagonal neighbour included (the client snaps to
     * the adjacent tile, e.g. (110,129) against (111,130) during the Tecnica Combo; the squared bound refused it). */
    Bool TooFar=(Tolerance==1)?(DX<-1 || DX>1 || DY<-1 || DY>1):(DX*DX+DY*DY>(Int64)Tolerance*Tolerance);
    if (TooFar) return false;
    RTWorldRef World=RTRuntimeGetWorldByCharacter(Runtime,Character);
    if (!World) return false;
    if (RTDungeonChaosEntranceBlocksExit(World->DungeonID, CurrentX, X)) return false;
    /* Attack packets often repeat the server's exact current tile. There is no
     * movement path to validate in that case; tracing a zero-distance update
     * can reject a character already standing on a tile the client allows. */
    if ((X != CurrentX || Y != CurrentY) &&
        (!World->Tiles || !RTWorldTraceMovement(Runtime,World,CurrentX,CurrentY,X,Y,NULL,NULL,
            Character->Movement.CollisionMask,Character->Movement.IgnoreMask))) return false;
    if (Character->Movement.IsMoving && RTCharacterMovementEnd(Runtime,Character,X,Y)) return true;
    /* Small collision-avoidance corrections need not lie exactly on the old
     * waypoint segment; the bound and world collision trace above still apply. */
    Character->Movement.PositionBegin.X=Character->Movement.PositionCurrent.X=Character->Movement.PositionEnd.X=X;
    Character->Movement.PositionBegin.Y=Character->Movement.PositionCurrent.Y=Character->Movement.PositionEnd.Y=Y;
    RTMovementEndDeadReckoning(Runtime,&Character->Movement);
    Character->SyncMask|=RUNTIME_CHARACTER_SYNC_INFO;
    Character->SyncPriority|=RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
    if ((CurrentX>>RUNTIME_WORLD_CHUNK_SIZE_EXPONENT)!=(X>>RUNTIME_WORLD_CHUNK_SIZE_EXPONENT) ||
        (CurrentY>>RUNTIME_WORLD_CHUNK_SIZE_EXPONENT)!=(Y>>RUNTIME_WORLD_CHUNK_SIZE_EXPONENT))
        RTRuntimeBroadcastEvent(Runtime,RUNTIME_EVENT_CHARACTER_CHUNK_UPDATE,World,kEntityNull,Character->ID,X,Y);
    return true;
}

Bool RTCharacterMovementChangeWaypoints(
	RTRuntimeRef Runtime,
	RTCharacterRef Character,
	Int32 PositionCurrentX,
	Int32 PositionCurrentY,
	Int32 PositionNextX,
	Int32 PositionNextY
) {
	if (!RTCharacterIsAlive(Runtime, Character)) return false;
	if (RTCharacterIsUnmovable(Runtime, Character)) return false;
	if (!(Character->Movement.IsMoving)) return false;
    if (RTCharacterChaosEntranceBlocksExit(Runtime, Character, Character->Movement.PositionCurrent.X, PositionCurrentX) ||
        RTCharacterChaosEntranceBlocksExit(Runtime, Character, PositionCurrentX, PositionNextX)) return false;

    RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);
    if (!RTCharacterDungeonSegmentClear(Runtime, World, Character, Character->Movement.PositionCurrent.X,
            Character->Movement.PositionCurrent.Y, PositionCurrentX, PositionCurrentY) ||
        !RTCharacterDungeonSegmentClear(Runtime, World, Character, PositionCurrentX, PositionCurrentY,
            PositionNextX, PositionNextY)) return false;

	Int32 DeltaX = PositionNextX - PositionCurrentX;
	Int32 DeltaY = PositionNextY - PositionCurrentY;
	Int32 AbsDeltaX = (DeltaX >= 0) ? DeltaX : -DeltaX;
	Int32 AbsDeltaY = (DeltaY >= 0) ? DeltaY : -DeltaY;

	if (AbsDeltaX < 0 || AbsDeltaX >= RUNTIME_MOVEMENT_MAX_DISTANCE_LENGTH ||
		AbsDeltaY < 0 || AbsDeltaY >= RUNTIME_MOVEMENT_MAX_DISTANCE_LENGTH) {
		return false;
	}

	RTPositionRef WaypointA = &Character->Movement.Waypoints[0];
	RTPositionRef WaypointB = &Character->Movement.Waypoints[1];

	WaypointA->X = PositionCurrentX;
	WaypointA->Y = PositionCurrentY;
	WaypointB->X = PositionNextX;
	WaypointB->Y = PositionNextY;
	Character->Movement.WaypointCount = 2;

	RTMovementRestartDeadReckoning(Runtime, &Character->Movement);

	Character->Movement.PositionCurrent.X = PositionCurrentX;
	Character->Movement.PositionCurrent.Y = PositionCurrentY;

	Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
	Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;

	return true;
}

Bool RTCharacterMovementChangePosition(
	RTRuntimeRef Runtime,
	RTCharacterRef Character,
	Int32 PositionCurrentX,
	Int32 PositionCurrentY
) {
	if (!RTCharacterIsAlive(Runtime, Character))
		return false;
	if (RTCharacterIsUnmovable(Runtime, Character)) 
		return false;
    if (RTCharacterChaosEntranceBlocksExit(Runtime, Character,
        Character->Movement.PositionCurrent.X, PositionCurrentX)) return false;
    RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);
    if (!RTCharacterDungeonSegmentClear(Runtime, World, Character, Character->Movement.PositionCurrent.X,
            Character->Movement.PositionCurrent.Y, PositionCurrentX, PositionCurrentY)) return false;
	if (!(Character->Movement.IsMoving)) {
		Int32 DX = Character->Movement.PositionCurrent.X - PositionCurrentX;
		Int32 DY = Character->Movement.PositionCurrent.Y - PositionCurrentY;
		if ((DX * DX + DY * DY) <= RUNTIME_MOVEMENT_MAX_ERROR_TOLERANCE) {
			Character->Movement.PositionCurrent.X = PositionCurrentX;
			Character->Movement.PositionCurrent.Y = PositionCurrentY;
			return true;
		}
		return false;
	}

	if (PositionCurrentX >= RUNTIME_MOVEMENT_MAX_ERROR_TOLERANCE ||
		PositionCurrentY >= RUNTIME_MOVEMENT_MAX_ERROR_TOLERANCE) {
		return false;
	}

	RTPositionRef WaypointA = &Character->Movement.Waypoints[0];
	RTPositionRef WaypointB = &Character->Movement.Waypoints[1];
	Int32 DeltaX = WaypointB->X - WaypointA->X;
	Int32 DeltaY = WaypointB->Y - WaypointA->Y;
	Int32 AbsDeltaX = (DeltaX < 0) ? -DeltaX : DeltaX;
	Int32 AbsDeltaY = (DeltaY < 0) ? -DeltaY : DeltaY;
	Int32 DeltaStartX = 0;
	Int32 DeltaStartY = 0;

	if (AbsDeltaX >= AbsDeltaY) {
		if (!AbsDeltaX) { 
			AbsDeltaX = 1;
		}

		Int32 OffsetX = (DeltaX > 0) ? (PositionCurrentX - WaypointA->X) : (WaypointA->X - PositionCurrentX);
		Int32 OffsetY = (AbsDeltaY * OffsetX + (AbsDeltaX >> 1)) / AbsDeltaX;

		if (DeltaY < 0) {
			OffsetY = -OffsetY;
		}

		DeltaStartX = WaypointA->X + OffsetX * DeltaX / AbsDeltaX - PositionCurrentX;
		DeltaStartY = WaypointA->Y + OffsetY - PositionCurrentY;
	} 
	else {
		Int32 OffsetY = (DeltaY > 0) ? (PositionCurrentY - WaypointA->Y) : (WaypointA->Y - PositionCurrentY);
		Int32 OffsetX = (AbsDeltaX * OffsetY + (AbsDeltaY >> 1)) / AbsDeltaY;

		if (DeltaX < 0) {
			OffsetX = -OffsetX;
		}

		DeltaStartX = WaypointA->X + OffsetX - PositionCurrentX;
		DeltaStartY = WaypointA->Y + OffsetY * DeltaY / AbsDeltaY - PositionCurrentY;
	}

	if (DeltaStartY * DeltaStartY > RUNTIME_MOVEMENT_MAX_ERROR_TOLERANCE ||
		DeltaStartX * DeltaStartX > RUNTIME_MOVEMENT_MAX_ERROR_TOLERANCE) {
		return false;
	}

	Int32 PositionChunkX = Character->Movement.PositionCurrent.X >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT;
	Int32 PositionChunkY = Character->Movement.PositionCurrent.Y >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT;
	Int32 DeltaChunkX = (PositionCurrentX >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT) - PositionChunkX;
	Int32 DeltaChunkY = (PositionCurrentY >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT) - PositionChunkY;

	if (DeltaChunkX == 0 && DeltaChunkY == 0) {
		return true;
	}

	if (DeltaChunkX < -1 || DeltaChunkX > 1 || DeltaChunkY < -1 || DeltaChunkY > 1) {
		return false;
	}

	Character->Movement.PositionCurrent.X = PositionCurrentX;
	Character->Movement.PositionCurrent.Y = PositionCurrentY;

	Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
	Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;

	RTRuntimeBroadcastEvent(
		Runtime,
		RUNTIME_EVENT_CHARACTER_CHUNK_UPDATE,
		World,
		kEntityNull,
		Character->ID,
		Character->Movement.PositionCurrent.X,
		Character->Movement.PositionCurrent.Y
	);

	return true;
}

Void RTCharacterQuestFlagClear(
	RTCharacterRef Character,
	Int32 QuestIndex
) {
	assert(0 <= QuestIndex && QuestIndex < RUNTIME_CHARACTER_QUEST_FLAG_SIZE * RUNTIME_CHARACTER_MAX_QUEST_FLAG_COUNT);

	Character->QuestFlagInfo.Flags[QuestIndex / RUNTIME_CHARACTER_QUEST_FLAG_SIZE] &= ~(1 << (QuestIndex % RUNTIME_CHARACTER_QUEST_FLAG_SIZE));

	Character->SyncMask |= RUNTIME_CHARACTER_SYNC_QUESTFLAG;
	Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
}

Void RTCharacterQuestFlagSet(
	RTCharacterRef Character,
	Int32 QuestIndex
) {
	assert(0 <= QuestIndex && QuestIndex < RUNTIME_CHARACTER_QUEST_FLAG_SIZE * RUNTIME_CHARACTER_MAX_QUEST_FLAG_COUNT);

	Character->QuestFlagInfo.Flags[QuestIndex / RUNTIME_CHARACTER_QUEST_FLAG_SIZE] |= (1 << (QuestIndex % RUNTIME_CHARACTER_QUEST_FLAG_SIZE));

	Character->SyncMask |= RUNTIME_CHARACTER_SYNC_QUESTFLAG;
	Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
}

Bool RTCharacterQuestFlagIsSet(
	RTCharacterRef Character,
	Int32 QuestIndex
) {
	assert(0 <= QuestIndex && QuestIndex < RUNTIME_CHARACTER_QUEST_FLAG_SIZE * RUNTIME_CHARACTER_MAX_QUEST_FLAG_COUNT);

	return (Character->QuestFlagInfo.Flags[QuestIndex / RUNTIME_CHARACTER_QUEST_FLAG_SIZE] & (1 << (QuestIndex % RUNTIME_CHARACTER_QUEST_FLAG_SIZE))) > 0;
}

Bool RTCharacterQuestBegin(
	RTRuntimeRef Runtime,
	RTCharacterRef Character,
	Int32 QuestIndex,
	Int32 SlotIndex
) {
 	if (SlotIndex < 0 || SlotIndex >= RUNTIME_CHARACTER_MAX_QUEST_SLOT_COUNT) return false;
	const Bool Treasure = RTQuestIsDungeonTreasure(QuestIndex);
	if (!Treasure && RTCharacterQuestFlagIsSet(Character, QuestIndex)) return false;

	/* Bau da dungeon: reinicia no proprio slot a missao que sobrou; sem sobra, entra no fim da lista (o slot do cliente pode estar
	   ocupado por outra missao no servidor). */
	Bool Restart = false;
	if (Treasure) {
		SlotIndex = Character->QuestSlotInfo.Count;
		for (Int32 Index = 0; Index < Character->QuestSlotInfo.Count; Index++) {
			if (Character->QuestSlotInfo.QuestSlot[Index].QuestIndex == QuestIndex) {
				SlotIndex = Index;
				Restart = true;
				break;
			}
		}
		if (SlotIndex >= RUNTIME_CHARACTER_MAX_QUEST_SLOT_COUNT) return false;
	} else {
		/* A lista do servidor e compacta e a do cliente guarda buracos: depois de entregar ou desistir de uma missao os slots deixam de
		   bater (30/12: missao recusada por slot ocupado). A nova entra sempre no fim; as outras acoes acham a missao pelo ID. */
		for (Int32 Index = 0; Index < Character->QuestSlotInfo.Count; Index++) {
			if (Character->QuestSlotInfo.QuestSlot[Index].QuestIndex == QuestIndex) return false;
		}
		SlotIndex = Character->QuestSlotInfo.Count;
		if (SlotIndex >= RUNTIME_CHARACTER_MAX_QUEST_SLOT_COUNT) return false;
	}

	RTQuestSlotRef QuestSlot = &Character->QuestSlotInfo.QuestSlot[SlotIndex];
	if (!Restart && Character->QuestSlotInfo.Count > SlotIndex && QuestSlot->QuestIndex > 0) return false;

	// TODO: Check if quest is already in progress!
	RTQuestDataRef Quest = RTRuntimeGetQuestByIndex(Runtime, QuestIndex);
	if (!Quest) return false;

	if (Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level < Quest->Condition.Level ||
		Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level > Quest->Condition.MaxLevel ||
		Character->Info.Honor.Rank < Quest->Condition.MinHonorRank ||
		Character->Info.Honor.Rank > Quest->Condition.MaxHonorRank ||
		Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Level < Quest->Condition.MinOverlordLevel ||
		Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Level > Quest->Condition.MaxOverlordLevel) {
		return false;
	}

	/* Nation_Type: 255 qualquer, 1 so Capella, 2 so Procyon (72 de cada no Quest.scp EP36). GM (3) faz todas. O 0 (3 missoes no EP36)
	   fica livre ate confirmar se quer dizer "so Sem Nacao". */
	if ((Quest->Condition.NationType == 1 || Quest->Condition.NationType == 2) && Character->Nation != 3 &&
		Character->Nation != Quest->Condition.NationType) {
		return false;
	}

	/* related_qid nao e pre-requisito: nas 136 missoes que o usam ele aponta a gemea da outra nacao (3454 Capella <-> 3455 Procyon).
	   Exigir a gemea travava todas as missoes de nacao; o cliente (0x140A6A668) tambem nao a confere. */

	Int32 BattleStyleIndex = Character->Info.Style.BattleStyle | (Character->Info.Style.ExtendedBattleStyle << 3);
	if (Quest->Condition.Class[0] > 0 &&
		(BattleStyleIndex < 1 || BattleStyleIndex > 30 ||
		 (Quest->Condition.Class[0] & (1 << (BattleStyleIndex - 1))) == 0)) {
		return false;
	}
	if (Quest->Condition.Class[1] > 0 && Quest->Condition.Class[1] < 31 &&
		Character->Info.Style.BattleRank < Quest->Condition.Class[1]) {
		return false;
	}

	if (Restart) QuestSlot->NpcActionIndex = 0;

	if (Quest->QuestBeginNpcIndex >= 0) {
		assert(Quest->QuestBeginNpcIndex < Quest->NpcSet.Count);
		RTQuestNpcDataRef QuestNpc = &Quest->NpcSet.Npcs[Quest->QuestBeginNpcIndex];

		Int32 NextOrder = -1;
		for (Int32 i = 0; i < Quest->NpcSet.Count; i++) {
			Int32 Order = Quest->NpcSet.Npcs[i].NpcActionOrder;
			if (Order > QuestNpc->NpcActionOrder) {
				if (NextOrder == -1 || Order < NextOrder) {
					NextOrder = Order;
				}
			}
		}

		if (NextOrder != -1) {
			QuestSlot->NpcActionIndex = (UInt16)NextOrder;
		} else {
			QuestSlot->NpcActionIndex = (UInt16)QuestNpc->NpcActionOrder;
		}
	}
    
	/* TODO: Check conditions for following fields...
	Int32 Class[2];
	Int32 Skill[2];
	Int32 Item[3];
	Int32 Rank;
	Int32 RankType;
	Int32 NationType;
	*/

	QuestSlot->QuestIndex = Quest->ID;
	memset(QuestSlot->Counter, 0, sizeof(UInt8) * RUNTIME_MAX_QUEST_COUNTER_COUNT);

	if (!Restart) Character->QuestSlotInfo.Count += 1;

	Character->SyncMask |= RUNTIME_CHARACTER_SYNC_QUESTSLOT;
	Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;

	return true;
}

static Bool QuestClearRejected(Int32 QuestIndex, Int32 SlotIndex, CString Reason) {
    LogMessageFormat(LOG_LEVEL_ERROR, "QUEST_CLEAR rejected: quest=%d slot=%d reason=%s",
        QuestIndex, SlotIndex, Reason);
    return false;
}

static UInt32 QuestItemBaseID(UInt32 ItemID) {
	return (ItemID & (UInt32)RUNTIME_ITEM_MASK_INDEX) & ~0x8000u;
}

static Bool QuestItemSlotMatches(RTItemSlotRef Slot, UInt32 BaseID, Int32 Option) {
	if (!Slot || QuestItemBaseID((UInt32)Slot->Item.ID) != BaseID) return false;
	if (Option == 0) return true;
	UInt64 QuestOption = RTQuestItemGetOptions(Slot->ItemOptions);
	return Slot->ItemOptions == (UInt64)Option || QuestOption == (UInt64)Option;
}

static Bool QuestSlotUsesUnshiftedOption(RTItemDataRef Data, RTItemSlotRef Slot, Int32 Option) {
	if (Option == 0 || Slot->ItemOptions != (UInt64)Option) return false;
	if (!Data) return true;
	return RTQuestItemGetOptions(Slot->ItemOptions) != (UInt64)Option;
}

static Int64 QuestItemSlotCount(RTRuntimeRef Runtime, RTItemSlotRef Slot, Int32 Option) {
	RTItemDataRef Data = RTRuntimeGetItemDataByIndex(Runtime, Slot->Item.ID);
	if (Data && Data->MaxStackSize <= 1) return 1;
	if (QuestSlotUsesUnshiftedOption(Data, Slot, Option)) return 1;
	Bool QuestStack = Data && (Data->ItemType == RUNTIME_ITEM_TYPE_QUEST_S || Data->ItemType == RUNTIME_ITEM_TYPE_QUEST_N);
	return QuestStack ? MAX(1, (Int64)RTQuestItemGetCount(Slot->ItemOptions)) : MAX(1, (Int64)Slot->ItemOptions);
}

static Int64 QuestConsumeSlotUnits(RTRuntimeRef Runtime, RTCharacterRef Character, RTItemSlotRef Slot, Int32 Option, Int64 Take) {
	Int64 Count = QuestItemSlotCount(Runtime, Slot, Option);
	Int64 Removed = MIN(Count, Take);
	if (Removed >= Count) {
		RTInventoryClearSlot(Runtime, &Character->InventoryInfo, Slot->SlotIndex);
	} else {
		RTItemDataRef Data = RTRuntimeGetItemDataByIndex(Runtime, Slot->Item.ID);
		Bool QuestStack = !QuestSlotUsesUnshiftedOption(Data, Slot, Option) && Data && (Data->ItemType == RUNTIME_ITEM_TYPE_QUEST_S || Data->ItemType == RUNTIME_ITEM_TYPE_QUEST_N);
		if (QuestStack) {
			Slot->ItemOptions = RTQuestItemOptions(RTQuestItemGetOptions(Slot->ItemOptions), (UInt64)(Count - Removed));
		} else {
			Slot->ItemOptions = (UInt64)(Count - Removed);
		}
	}
	return Removed;
}

/* Itens da missao no inventario: mesmo item base (sem a marca 0x8000 dos drops de quest) e mesma opcao/quest do pedido. Item de quest
   (tipo 18/19) conta pelos 7 bits baixos das opcoes; os outros pela pilha. Take > 0 remove essa quantidade e devolve o que tirou. */
static Int64 QuestMissionItemUnits(RTRuntimeRef Runtime, RTCharacterRef Character, RTQuestMissionDataRef Mission, Int64 Take) {
	UInt32 BaseID = QuestItemBaseID((UInt32)Mission->Value[0]);
	Int64 Units = 0;
	for (Int32 Index = Character->InventoryInfo.Count - 1; Index >= 0; Index--) {
		RTItemSlotRef Slot = &Character->InventoryInfo.Slots[Index];
		if (!QuestItemSlotMatches(Slot, BaseID, Mission->Value[1])) continue;
		if (Take <= 0) {
			Units += QuestItemSlotCount(Runtime, Slot, Mission->Value[1]);
			continue;
		}
		Units += QuestConsumeSlotUnits(Runtime, Character, Slot, Mission->Value[1], Take - Units);
		if (Units >= Take) break;
	}
	return Units;
}

static Bool QuestGiveNpcItem(RTRuntimeRef Runtime, RTCharacterRef Character, RTQuestNpcDataRef QuestNpc, Int32 ActionSlotIndex) {
	if (QuestNpc->Value <= 0) return true;
	RTItemDataRef ItemData = RTRuntimeGetItemDataByIndex(Runtime, (UInt32)QuestNpc->Value);
	if (!ItemData) return true;
	Int32 TargetSlot = -1;
	if (ActionSlotIndex >= 0 && ActionSlotIndex < RUNTIME_INVENTORY_TOTAL_SIZE &&
		!RTInventoryGetSlot(Runtime, &Character->InventoryInfo, ActionSlotIndex)) {
		TargetSlot = ActionSlotIndex;
	} else {
		for (Int32 Slot = 0; Slot < RUNTIME_INVENTORY_PAGE_SIZE * RUNTIME_INVENTORY_PAGE_COUNT; Slot++) {
			if (!RTInventoryGetSlot(Runtime, &Character->InventoryInfo, Slot)) {
				TargetSlot = Slot;
				break;
			}
		}
	}
	if (TargetSlot < 0) return false;
	struct _RTItemSlot ItemSlot = { 0 };
	ItemSlot.SlotIndex = TargetSlot;
	ItemSlot.Item.ID = (UInt32)QuestNpc->Value;
	UInt64 Count = (UInt64)MAX(1, QuestNpc->ValueCount);
	Bool QuestStack = ItemData->MaxStackSize > 1 &&
		(ItemData->ItemType == RUNTIME_ITEM_TYPE_QUEST_S || ItemData->ItemType == RUNTIME_ITEM_TYPE_QUEST_N);
	if (QuestStack) {
		ItemSlot.ItemOptions = RTQuestItemOptions((UInt64)QuestNpc->ValueOption, Count);
	} else if (ItemData->MaxStackSize > 1 && QuestNpc->ValueOption == 0) {
		ItemSlot.ItemOptions = Count;
	} else {
		ItemSlot.ItemOptions = (UInt64)QuestNpc->ValueOption;
	}
	if (!RTInventorySetSlot(Runtime, &Character->InventoryInfo, &ItemSlot)) return false;
	Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
	Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
	return true;
}

static Bool QuestTakeNpcItem(RTRuntimeRef Runtime, RTCharacterRef Character, RTQuestNpcDataRef QuestNpc, Int32 ActionSlotIndex) {
	if (QuestNpc->Value <= 0) return true;
	UInt32 BaseID = QuestItemBaseID((UInt32)QuestNpc->Value);
	Int64 Required = MAX(1, (Int64)QuestNpc->ValueCount);
	if (ActionSlotIndex >= 0 && ActionSlotIndex < RUNTIME_INVENTORY_TOTAL_SIZE) {
		RTItemSlotRef Slot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, ActionSlotIndex);
		if (!QuestItemSlotMatches(Slot, BaseID, QuestNpc->ValueOption) &&
			ActionSlotIndex >= RUNTIME_CHARACTER_EQUIPMENT_SLOT_COUNT) {
			Slot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, ActionSlotIndex - RUNTIME_CHARACTER_EQUIPMENT_SLOT_COUNT);
		}
		if (QuestItemSlotMatches(Slot, BaseID, QuestNpc->ValueOption) &&
			QuestItemSlotCount(Runtime, Slot, QuestNpc->ValueOption) >= Required) {
			QuestConsumeSlotUnits(Runtime, Character, Slot, QuestNpc->ValueOption, Required);
			Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
			Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
			return true;
		}
	}
	Int64 Available = 0;
	for (Int32 Index = 0; Index < Character->InventoryInfo.Count; Index++) {
		RTItemSlotRef Slot = &Character->InventoryInfo.Slots[Index];
		if (QuestItemSlotMatches(Slot, BaseID, QuestNpc->ValueOption)) {
			Available += QuestItemSlotCount(Runtime, Slot, QuestNpc->ValueOption);
		}
	}
	if (Available < Required) return false;
	Int64 Remaining = Required;
	for (Int32 Index = Character->InventoryInfo.Count - 1; Index >= 0 && Remaining > 0; Index--) {
		RTItemSlotRef Slot = &Character->InventoryInfo.Slots[Index];
		if (!QuestItemSlotMatches(Slot, BaseID, QuestNpc->ValueOption)) continue;
		Remaining -= QuestConsumeSlotUnits(Runtime, Character, Slot, QuestNpc->ValueOption, Remaining);
	}
	Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
	Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
	return Remaining == 0;
}

static Bool QuestClearAtInstanceNpc(RTWorldRef World, RTQuestNpcDataRef ClearNpc) {
    /* Quest rooms place their NPC via the client map. Their static world_npc entry is (0,0) or belongs to another place (room 4285
       is entered at (235,178) but its NPC 108:2 is listed at (59,68); same for 4286 and 4300), so there is no distance to check:
       the player must be in the room the quest names for this NPC. The steps and counters of the quest are checked by
       the caller. The room's own mission_npc is not the quest NPC (room 4218 says 1, quest 3103 ends at NPC 10; room 4096 ends
       quests at a dozen different NPCs), and a dialogue room may already be over when the player delivers. */
    /* The quest's own <dungeon> list is not checked: 3658-3660 end in rooms 4364/4365 and have no list. */
    return World->Type == RUNTIME_WORLD_TYPE_QUEST_DUNGEON && World->DungeonID > 0 &&
        ClearNpc->Notification[0] == 1 && ClearNpc->Notification[1] == World->DungeonID;
}

Bool RTCharacterQuestClear(
	RTRuntimeRef Runtime,
	RTCharacterRef Character,
	Int32 QuestIndex,
	Int32 SlotIndex,
	Int32 ItemIndex,
	Int32 InventorySlotIndex,
	Int32 SkillSlotIndex,
	UInt64* ResultExp,
	UInt32* ResultSkillExp
) {
	if (SlotIndex < 0 || SlotIndex >= Character->QuestSlotInfo.Count || SlotIndex >= RUNTIME_CHARACTER_MAX_QUEST_SLOT_COUNT) return QuestClearRejected(QuestIndex, SlotIndex, "invalid_slot");

	RTQuestSlotRef QuestSlot = &Character->QuestSlotInfo.QuestSlot[SlotIndex];
	if (QuestSlot->QuestIndex != QuestIndex) return QuestClearRejected(QuestIndex, SlotIndex, "quest_slot");

	RTQuestDataRef Quest = RTRuntimeGetQuestByIndex(Runtime, QuestIndex);
	if (!Quest) return QuestClearRejected(QuestIndex, SlotIndex, "quest_definition");

	// Find the clear NPC (ActionType == RUNTIME_QUEST_ACTION_TYPE_END / 6)
	RTQuestNpcDataRef ClearNpc = NULL;
	for (Int32 i = 0; i < Quest->NpcSet.Count; i++) {
		if (Quest->NpcSet.Npcs[i].ActionType == RUNTIME_QUEST_ACTION_TYPE_END) {
			ClearNpc = &Quest->NpcSet.Npcs[i];
			break;
		}
	}
	if (!ClearNpc) return QuestClearRejected(QuestIndex, SlotIndex, "clear_npc_definition");

	// Character must have reached or passed the clear action order
	if (QuestSlot->NpcActionIndex < ClearNpc->NpcActionOrder) return QuestClearRejected(QuestIndex, SlotIndex, "npc_action_order");

	RTNpcRef Npc = RTRuntimeGetNpcByWorldNpcID(Runtime, ClearNpc->WorldID, ClearNpc->NpcID);
	RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);
	Bool RemoteUiQuest = (ClearNpc->WorldID == 177 || QuestIndex >= 3662 || !Npc);
	if (!RemoteUiQuest) {
		if (!World || World->WorldIndex != ClearNpc->WorldID) {
			return QuestClearRejected(QuestIndex, SlotIndex, "npc_world");
		}
		Bool InstanceNpc = QuestClearAtInstanceNpc(World, ClearNpc);
		if (!InstanceNpc && !RTMovementIsInRange(Runtime, &Character->Movement, Npc->X, Npc->Y)) {
			LogMessageFormat(LOG_LEVEL_CONNECTION,
				"Quest clear NPC position: quest=%d world=%d dungeon=%d npc=%d static=(%d,%d) character=(%d,%d)",
				QuestIndex, World->WorldIndex, World->DungeonID, ClearNpc->NpcID, Npc->X, Npc->Y,
				Character->Movement.PositionCurrent.X, Character->Movement.PositionCurrent.Y);
			return QuestClearRejected(QuestIndex, SlotIndex, "npc_distance");
		}
	}

	Int32 CounterIndex = 0;
	for (Int32 Index = 0; Index < Quest->MissionMobCount; Index += 1) {
		if (QuestSlot->Counter[CounterIndex] < Quest->MissionMobs[Index].Value[1]) return QuestClearRejected(QuestIndex, SlotIndex, "mob_counter");

		CounterIndex += 1;
	}

	/* Itens pedidos precisam estar no inventario (15/11: a entrega nao conferia nem tirava os itens). Missao de grupo fica de fora: os
	   itens dela ficam na instancia (RTWorldPartyQuestItemProgress). */
	Bool ConsumeMissionItems = !Quest->Party;
	for (Int32 Index = 0; ConsumeMissionItems && Index < Quest->MissionItemCount; Index += 1) {
		RTQuestMissionDataRef MissionData = &Quest->MissionItems[Index];
		if (MissionData->Value[2] <= 0) continue;
		if (QuestMissionItemUnits(Runtime, Character, MissionData, 0) < MissionData->Value[2]) {
			LogMessageFormat(LOG_LEVEL_ERROR, "QUEST_CLEAR mission item missing: quest=%d item=%d option=%d required=%d have=%lld", QuestIndex,
				MissionData->Value[0], MissionData->Value[1], MissionData->Value[2], (long long)QuestMissionItemUnits(Runtime, Character, MissionData, 0));
			return QuestClearRejected(QuestIndex, SlotIndex, "mission_item");
		}
	}

	// TODO: Add dungeon counter check!!!
	for (Int32 Index = 0; Index < Quest->MissionDungeonCount; Index++) {

	}

	Int32 BattleStyleIndex = Character->Info.Style.BattleStyle | (Character->Info.Style.ExtendedBattleStyle << 3);

	/* So sobe quem ainda esta no rank da missao: com o rank ja mudado pelo painel de GM, a entrega da so os premios */
	if (Quest->Type == RUNTIME_QUEST_TYPE_BATTLE_RANK_UP &&
		(Quest->Condition.Class[1] <= 0 || Character->Info.Style.BattleRank <= Quest->Condition.Class[1])) {
		if (!RTCharacterBattleRankUp(Runtime, Character)) return QuestClearRejected(QuestIndex, SlotIndex, "battle_rank");
	}

	*ResultExp = 0;
	if (Quest->Reward[0] > 0) {
		*ResultExp = RTRuntimeLimitQuestExp(Runtime,
			Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level,
			Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Exp,
			(UInt64)Quest->Reward[0]);
	}
	*ResultSkillExp = Quest->Reward[5];

	Int32 RewardItemSetID = Quest->Reward[3];
	RTQuestRewardItemDataRef RewardItem = RTRuntimeGetQuestRewardItemByIndex(
		Runtime,
		RewardItemSetID,
		ItemIndex,
		BattleStyleIndex
	);
	if (RewardItem) {
		Int32 TargetSlotIndex = InventorySlotIndex;
		if (TargetSlotIndex < 0 || TargetSlotIndex >= RUNTIME_INVENTORY_TOTAL_SIZE ||
			RTInventoryGetSlot(Runtime, &Character->InventoryInfo, TargetSlotIndex) != NULL) {
			TargetSlotIndex = -1;
			for (Int32 Slot = 0; Slot < RUNTIME_INVENTORY_PAGE_SIZE * RUNTIME_INVENTORY_PAGE_COUNT; Slot++) {
				if (RTInventoryGetSlot(Runtime, &Character->InventoryInfo, Slot) == NULL) {
					TargetSlotIndex = Slot;
					break;
				}
			}
		}

		if (TargetSlotIndex < 0) {
			return QuestClearRejected(QuestIndex, SlotIndex, "inventory_full");
		}

		struct _RTItemSlot ItemSlot = { 0 };
		ItemSlot.SlotIndex = TargetSlotIndex;
		ItemSlot.Item.ID = RewardItem->ItemID[0];
		ItemSlot.ItemOptions = RewardItem->ItemID[1];
		ItemSlot.ItemDuration.Serial = RTItemDurationWord(RewardItem->ItemDuration, 0);

		if (!RTInventorySetSlot(Runtime, &Character->InventoryInfo, &ItemSlot)) {
			return QuestClearRejected(QuestIndex, SlotIndex, "reward_item");
		}

		Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
		Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
	}

	// Entrega aceita: os itens pedidos saem do inventario
	for (Int32 Index = 0; ConsumeMissionItems && Index < Quest->MissionItemCount; Index += 1) {
		if (Quest->MissionItems[Index].Value[2] <= 0) continue;
		QuestMissionItemUnits(Runtime, Character, &Quest->MissionItems[Index], Quest->MissionItems[Index].Value[2]);
		Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
		Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
	}

	if (Quest->Reward[1] > 0) {
		RTCharacterAddCurrency(Runtime, Character, RUNTIME_CHARACTER_CURRENCY_ALZ, Quest->Reward[1]);
		Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
	}

	if (Quest->Reward[2] > 0) {
		Int32 SkillID = Quest->Reward[2];
		if (!RTCharacterGetSkillSlotBySkillID(Runtime, Character, SkillID)) {
			// Prefer Special Techniques slots (70..99) for special quest skills, otherwise find any free slot
			Int32 FreeSlot = -1;
			/* O cliente ja poe a skill no slot que mandou no pacote (0x140A6766C); guardar em outro deixa o atalho da barra apontando
			   para um slot vazio e o jogo cai no proximo login (30/12, missao 561, slot 69) */
			if (SkillSlotIndex >= 0 && SkillSlotIndex < RUNTIME_CHARACTER_MAX_SKILL_SLOT_COUNT &&
				!RTCharacterGetSkillSlotByIndex(Runtime, Character, SkillSlotIndex)) {
				FreeSlot = SkillSlotIndex;
			}
			const Int32 SpecialSlot = RTSpecialSkillSlot(SkillID);
			if (FreeSlot < 0 && SpecialSlot && !RTCharacterGetSkillSlotByIndex(Runtime, Character, SpecialSlot)) FreeSlot = SpecialSlot;
			for (Int32 s = 70; FreeSlot < 0 && s < 100; s++) {
				if (!RTCharacterGetSkillSlotByIndex(Runtime, Character, s)) {
					FreeSlot = s;
					break;
				}
			}
			if (FreeSlot < 0) {
				FreeSlot = RTCharacterFindNextFreeSkillSlotIndex(Runtime, Character);
			}
			if (FreeSlot >= 0) {
				RTCharacterAddSkillSlot(Runtime, Character, SkillID, 1, FreeSlot);
				Character->SyncMask |= RUNTIME_CHARACTER_SYNC_SKILLSLOT;
				Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
			}
		}
	}

	if (Quest->Reward[6] > 0) {
		RTCharacterAddAbilityExp(Runtime, Character, Quest->Reward[6]);
		Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
	}

	if (*ResultExp > 0) {
		RTCharacterAddExp(Runtime, Character, *ResultExp);
	}
	if (Quest->Reward[5] > 0) {
		RTCharacterAddSkillExp(Runtime, Character, Quest->Reward[5]);
	}
	if (Quest->Reward[4] > 0) {
		RTCharacterAddHonorPoint(Runtime, Character, Quest->Reward[4]);
	}
	if (!RTQuestIsDungeonTreasure(QuestIndex) && !RTQuestIsDaily(Quest)) RTCharacterQuestFlagSet(Character, QuestIndex);
	/* "Alem dos Limites" (3663) no ONv 100 libera o Dominio Mitico */
	if (QuestIndex == RUNTIME_CHARACTER_MYTH_QUEST_INDEX) RTCharacterMythActivate(Runtime, Character, true);

	RTRuntimeBroadcastEvent(
		Runtime,
		RUNTIME_EVENT_CHARACTER_UPDATE_SKILL_STATUS,
		World,
		kEntityNull,
		Character->ID,
		Character->Movement.PositionCurrent.X,
		Character->Movement.PositionCurrent.Y
	);

	Int32 TailLength = Character->QuestSlotInfo.Count - SlotIndex - 1;
	if (TailLength > 0) {
		memmove(
			&Character->QuestSlotInfo.QuestSlot[SlotIndex],
			&Character->QuestSlotInfo.QuestSlot[SlotIndex + 1],
			sizeof(struct _RTQuestSlot) * TailLength
		);
	}
	else {
		memset(
			&Character->QuestSlotInfo.QuestSlot[SlotIndex],
			0,
			sizeof(struct _RTQuestSlot)
		);
	}

	if (TailLength > 0) memset(&Character->QuestSlotInfo.QuestSlot[Character->QuestSlotInfo.Count - 1], 0, sizeof(struct _RTQuestSlot)); /* the moved tail leaves a stale copy of the last entry */
	Character->QuestSlotInfo.Count -= 1;

	Character->SyncMask |= RUNTIME_CHARACTER_SYNC_QUESTSLOT;
	Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;

	return true;
}

Bool RTCharacterQuestCancel(
	RTRuntimeRef Runtime,
	RTCharacterRef Character,
	Int32 QuestIndex,
	Int32 SlotIndex
) {
	if (SlotIndex < 0 || SlotIndex >= RUNTIME_CHARACTER_MAX_QUEST_SLOT_COUNT) return false;

	RTQuestSlotRef QuestSlot = &Character->QuestSlotInfo.QuestSlot[SlotIndex];
	if (QuestSlot->QuestIndex != QuestIndex) return false;

	Int32 TailLength = (Int32)Character->QuestSlotInfo.Count - SlotIndex - 1; /* entries after the removed one */
	if (TailLength > 0) {
		memmove(
			&Character->QuestSlotInfo.QuestSlot[SlotIndex],
			&Character->QuestSlotInfo.QuestSlot[SlotIndex + 1],
			sizeof(struct _RTQuestSlot) * TailLength
		);
	}
	else {
		memset(QuestSlot, 0, sizeof(struct _RTQuestSlot));
	}

	if (TailLength > 0) memset(&Character->QuestSlotInfo.QuestSlot[Character->QuestSlotInfo.Count - 1], 0, sizeof(struct _RTQuestSlot)); /* the moved tail leaves a stale copy of the last entry */
	Character->QuestSlotInfo.Count -= 1;

	Character->SyncMask |= RUNTIME_CHARACTER_SYNC_QUESTSLOT;
	Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;

	// TODO: Reset dungeon state!
	// TODO: Reset added and removed items state!
	return true;
}

Bool RTCharacterQuestAction(
	RTRuntimeRef Runtime,
	RTCharacterRef Character,
	Int32 QuestIndex,
	Int32 NpcSetIndex,
	Int32 SlotIndex,
	Int32 ActionIndex,
	Int32 ActionSlotIndex
) {
	if (SlotIndex < 0 || SlotIndex >= RUNTIME_CHARACTER_MAX_QUEST_SLOT_COUNT) return false;

	RTQuestSlotRef QuestSlot = &Character->QuestSlotInfo.QuestSlot[SlotIndex];
	if (QuestSlot->QuestIndex != QuestIndex) return false;

	RTQuestDataRef Quest = RTRuntimeGetQuestByIndex(Runtime, QuestIndex);
	if (!Quest) return false;

	if (Quest->NpcSet.ID != NpcSetIndex) return false;

	// In Cabal, ActionIndex matches the current action order (NpcActionIndex),
	// or matches an NPC index whose NpcActionOrder is the current or previous action order.
	Bool MatchesOrder = (QuestSlot->NpcActionIndex == ActionIndex);
	if (!MatchesOrder && ActionIndex >= 0 && ActionIndex < Quest->NpcSet.Count) {
		if (Quest->NpcSet.Npcs[ActionIndex].NpcActionOrder == QuestSlot->NpcActionIndex) {
			MatchesOrder = true;
		}
	}
	// Support multi-action packets in the same step: if NpcActionIndex already advanced,
	// allow matching the order that immediately preceded it.
	if (!MatchesOrder) {
		Int32 PrevOrder = -1;
		for (Int32 i = 0; i < Quest->NpcSet.Count; i++) {
			Int32 Ord = Quest->NpcSet.Npcs[i].NpcActionOrder;
			if (Ord < QuestSlot->NpcActionIndex && (PrevOrder == -1 || Ord > PrevOrder)) {
				PrevOrder = Ord;
			}
		}
		if (ActionIndex == PrevOrder) {
			MatchesOrder = true;
		} else if (ActionIndex >= 0 && ActionIndex < Quest->NpcSet.Count &&
				   Quest->NpcSet.Npcs[ActionIndex].NpcActionOrder == PrevOrder) {
			MatchesOrder = true;
		}
	}
	if (!MatchesOrder) return false;

	// Execute any trigger, item-give, or item-take actions for this step
	Bool HasExactIndex = (ActionIndex >= 0 && ActionIndex < Quest->NpcSet.Count && Quest->NpcSet.Npcs[ActionIndex].Index == ActionIndex);
	for (Int32 i = 0; i < Quest->NpcSet.Count; i++) {
		RTQuestNpcDataRef QuestNpc = &Quest->NpcSet.Npcs[i];
		Bool Match = HasExactIndex ? (QuestNpc->Index == ActionIndex) : (QuestNpc->NpcActionOrder == ActionIndex);
		if (Match) {
			if (QuestNpc->ActionType == RUNTIME_QUEST_ACTION_TYPE_TRIGGER) {
				RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);
				if (World->Type == RUNTIME_WORLD_TYPE_DUNGEON || World->Type == RUNTIME_WORLD_TYPE_QUEST_DUNGEON) {
					RTDungeonTriggerEvent(Runtime, World, QuestNpc->Value);
				}
			} else if (QuestNpc->ActionType == RUNTIME_QUEST_ACTION_TYPE_GIVE && QuestNpc->Value > 0) {
				if (!QuestGiveNpcItem(Runtime, Character, QuestNpc, ActionSlotIndex)) {
					return false;
				}
			} else if (QuestNpc->ActionType == RUNTIME_QUEST_ACTION_TYPE_TAKE && QuestNpc->Value > 0) {
				if (!QuestTakeNpcItem(Runtime, Character, QuestNpc, ActionSlotIndex)) {
					return false;
				}
			}
		}
	}

	// Advance NpcActionIndex to the next strictly greater action order
	Int32 StepOrder = (ActionIndex < Quest->NpcSet.Count && Quest->NpcSet.Npcs[ActionIndex].NpcActionOrder >= QuestSlot->NpcActionIndex)
		? Quest->NpcSet.Npcs[ActionIndex].NpcActionOrder
		: (Int32)QuestSlot->NpcActionIndex;

	Int32 NextOrder = -1;
	for (Int32 i = 0; i < Quest->NpcSet.Count; i++) {
		Int32 Order = Quest->NpcSet.Npcs[i].NpcActionOrder;
		if (Order > StepOrder) {
			if (NextOrder == -1 || Order < NextOrder) {
				NextOrder = Order;
			}
		}
	}

	if (NextOrder != -1 && NextOrder > QuestSlot->NpcActionIndex) {
		QuestSlot->NpcActionIndex = (UInt16)NextOrder;
	}

	Character->SyncMask |= RUNTIME_CHARACTER_SYNC_QUESTSLOT;
	Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;

	return true;
}

Bool RTCharacterIncrementQuestMobCounter(
	RTRuntimeRef Runtime,
	RTCharacterRef Character,
	UInt32 MobSpeciesID
) {
	/* O abate vale para todas as missoes ativas que pedem o monstro. Parar na primeira deixava a segunda sem contar, mesmo com a
	   primeira completa, e a entrega dela era recusada (mob_counter). */
	Bool Counted = false;
	for (Int32 SlotIndex = 0; SlotIndex < Character->QuestSlotInfo.Count; SlotIndex += 1) {
		RTQuestSlotRef QuestSlot = &Character->QuestSlotInfo.QuestSlot[SlotIndex];
		RTQuestDataRef Quest = RTRuntimeGetQuestByIndex(Runtime, QuestSlot->QuestIndex);
		if (!Quest) continue;

		for (Int32 MissionIndex = 0; MissionIndex < Quest->MissionMobCount; MissionIndex += 1) {
			RTQuestMissionDataRef Mission = &Quest->MissionMobs[MissionIndex];
			if (MobSpeciesID != Mission->Value[0] || QuestSlot->Counter[MissionIndex] >= Mission->Value[1]) continue;
			QuestSlot->Counter[MissionIndex] += 1;
			Counted = true;
		}
	}

	if (Counted) {
		Character->SyncMask |= RUNTIME_CHARACTER_SYNC_QUESTSLOT;
		Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
	}

	return Counted;
}

Bool RTCharacterIncrementQuestItemCounterEx(
	RTRuntimeRef Runtime,
	RTCharacterRef Character,
	RTItem Item,
	UInt64 ItemOptions,
	UInt16* OutQuestIndex,
	UInt8* OutCurrentCount,
	UInt8* OutGoalCount
) {
	UInt64 QuestOptionIndex = RTQuestItemGetOptions(ItemOptions);

	for (Int32 SlotIndex = 0; SlotIndex < Character->QuestSlotInfo.Count; SlotIndex += 1) {
		RTQuestSlotRef QuestSlot = &Character->QuestSlotInfo.QuestSlot[SlotIndex];
		RTQuestDataRef Quest = RTRuntimeGetQuestByIndex(Runtime, QuestSlot->QuestIndex);
		if (!Quest) continue;

		for (Int32 MissionIndex = 0; MissionIndex < Quest->MissionItemCount; MissionIndex += 1) {
			RTQuestMissionDataRef Mission = &Quest->MissionItems[MissionIndex];
			UInt32 BaseItemID = (Item.ID & RUNTIME_ITEM_MASK_INDEX) & 0x7FFF;
			UInt32 RequiredItemID = ((UInt32)Mission->Value[0]) & 0x7FFF;
			Bool OptionMatches = (Mission->Value[1] == 0) || (Mission->Value[1] == ItemOptions) || (Mission->Value[1] == QuestOptionIndex);
			if (RequiredItemID == BaseItemID && OptionMatches) {
				Int32 CounterIndex = Quest->MissionMobCount + MissionIndex;
				UInt8 RequiredCount = (UInt8)Mission->Value[2];
				if (QuestSlot->Counter[CounterIndex] < RequiredCount) {
					UInt64 Stack = RTQuestItemGetCount(ItemOptions);
					UInt8 AddCount = (UInt8)MAX(1, Stack);
					QuestSlot->Counter[CounterIndex] = MIN(RequiredCount, QuestSlot->Counter[CounterIndex] + AddCount);
					Character->SyncMask |= RUNTIME_CHARACTER_SYNC_QUESTSLOT;
					Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
					if (OutQuestIndex) *OutQuestIndex = (UInt16)Quest->ID;
					if (OutCurrentCount) *OutCurrentCount = QuestSlot->Counter[CounterIndex];
					if (OutGoalCount) *OutGoalCount = RequiredCount;
					return true;
				}
			}
		}
	}

	return false;
}

Bool RTCharacterIncrementQuestItemCounter(
	RTRuntimeRef Runtime,
	RTCharacterRef Character,
	RTItem Item,
	UInt64 ItemOptions
) {
	return RTCharacterIncrementQuestItemCounterEx(Runtime, Character, Item, ItemOptions, NULL, NULL, NULL);
}

Bool RTCharacterIncrementQuestDungeonCounter(
	RTRuntimeRef Runtime,
	RTCharacterRef Character,
	Int32 DungeonID
) {
	for (Int32 SlotIndex = 0; SlotIndex < Character->QuestSlotInfo.Count; SlotIndex += 1) {
		RTQuestSlotRef QuestSlot = &Character->QuestSlotInfo.QuestSlot[SlotIndex];
		RTQuestDataRef Quest = RTRuntimeGetQuestByIndex(Runtime, QuestSlot->QuestIndex);
		if (!Quest) continue;

		for (Int32 MissionIndex = 0; MissionIndex < Quest->MissionDungeonCount; MissionIndex += 1) {
			if (Quest->MissionDungeons[MissionIndex].Value[0] == DungeonID) {
				Int32 CounterIndex = Quest->MissionMobCount + Quest->MissionItemCount + MissionIndex;
				if (QuestSlot->Counter[CounterIndex] < 1) {
					QuestSlot->Counter[CounterIndex] = 1;
					Character->SyncMask |= RUNTIME_CHARACTER_SYNC_QUESTSLOT;
					Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
					return true;
				}
			}
		}
	}

	return false;
}

Bool RTCharacterHasQuestItemCounter(
	RTRuntimeRef Runtime,
	RTCharacterRef Character,
	RTItem Item,
	UInt64 ItemOptions
) {
	UInt64 QuestOptionIndex = RTQuestItemGetOptions(ItemOptions);

	for (Int32 SlotIndex = 0; SlotIndex < Character->QuestSlotInfo.Count; SlotIndex += 1) {
		RTQuestSlotRef QuestSlot = &Character->QuestSlotInfo.QuestSlot[SlotIndex];
		RTQuestDataRef Quest = RTRuntimeGetQuestByIndex(Runtime, QuestSlot->QuestIndex);
		if (!Quest) continue;

		for (Int32 MissionIndex = 0; MissionIndex < Quest->MissionItemCount; MissionIndex += 1) {
			RTQuestMissionDataRef Mission = &Quest->MissionItems[MissionIndex];
			UInt32 BaseItemID = (Item.ID & RUNTIME_ITEM_MASK_INDEX) & 0x7FFF;
			UInt32 RequiredItemID = ((UInt32)Mission->Value[0]) & 0x7FFF;
			Bool OptionMatches = (Mission->Value[1] == 0) || (Mission->Value[1] == ItemOptions) || (Mission->Value[1] == QuestOptionIndex);
			if (RequiredItemID == BaseItemID && OptionMatches) {
				Int32 CounterIndex = Quest->MissionMobCount + MissionIndex;
				UInt8 RequiredCount = (UInt8)Mission->Value[2];
				if (QuestSlot->Counter[CounterIndex] >= RequiredCount) {
					continue;
				}

				// Check how many items of this type the player already has in inventory
				Int32 InventoryCount = 0;
				for (Int32 InvIdx = 0; InvIdx < Character->InventoryInfo.Count; InvIdx++) {
					RTItemSlotRef InvSlot = &Character->InventoryInfo.Slots[InvIdx];
					if (((InvSlot->Item.ID & RUNTIME_ITEM_MASK_INDEX) & 0x7FFF) == BaseItemID) {
						UInt64 InvOptIndex = RTQuestItemGetOptions(InvSlot->ItemOptions);
						if (InvSlot->ItemOptions == ItemOptions || InvSlot->ItemOptions == Mission->Value[1] || InvOptIndex == Mission->Value[1]) {
							UInt64 Stack = RTQuestItemGetCount(InvSlot->ItemOptions);
							InventoryCount += MAX(1, Stack);
						}
					}
				}
				if (InventoryCount < RequiredCount) {
					return true;
				}
			}
		}
	}

	return false;
}

Bool RTCharacterHasQuestDungeon(
	RTRuntimeRef Runtime,
	RTCharacterRef Character,
	Int32 DungeonID
) {
	for (Int32 SlotIndex = 0; SlotIndex < Character->QuestSlotInfo.Count; SlotIndex += 1) {
		RTQuestSlotRef QuestSlot = &Character->QuestSlotInfo.QuestSlot[SlotIndex];
		RTQuestDataRef Quest = RTRuntimeGetQuestByIndex(Runtime, QuestSlot->QuestIndex);
		if (!Quest) continue;

        for (Int32 EntryIndex = 0; EntryIndex < Quest->DungeonEntryCount; EntryIndex++) {
            if (Quest->DungeonEntries[EntryIndex] == DungeonID) return true;
        }
		for (Int32 MissionIndex = 0; MissionIndex < Quest->MissionDungeonCount; MissionIndex += 1) {
			if (Quest->MissionDungeons[MissionIndex].Value[0] == DungeonID) {
				return true;
			}
		}
	}

	return false;
}

// TODO: Add check for slot count limit based on skill rank!!
RTSkillSlotRef RTCharacterAddSkillSlot(
	RTRuntimeRef Runtime,
	RTCharacterRef Character,
	Int32 SkillID,
	Int32 Level,
	Int32 SlotIndex
) {
	if (Character->SkillSlotInfo.Count >= RUNTIME_CHARACTER_MAX_SKILL_SLOT_COUNT) return NULL;

	RTSkillSlotRef SkillSlot = &Character->SkillSlotInfo.Skills[Character->SkillSlotInfo.Count];
	SkillSlot->ID = SkillID;
	SkillSlot->Level = Level;
	SkillSlot->Index = SlotIndex;
	Character->SkillSlotInfo.Count += 1;

	Character->SyncMask |= RUNTIME_CHARACTER_SYNC_SKILLSLOT;
	Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;

	return SkillSlot;
}

RTSkillSlotRef RTCharacterGetSkillSlotByIndex(
	RTRuntimeRef Runtime,
	RTCharacterRef Character,
	Int32 SlotIndex
) {
	for (Int32 Index = 0; Index < Character->SkillSlotInfo.Count; Index++) {
		if (Character->SkillSlotInfo.Skills[Index].Index == SlotIndex) {
			return &Character->SkillSlotInfo.Skills[Index];
		}
	}

	return NULL;
}

RTSkillSlotRef RTCharacterGetSkillSlotBySkillID(
	RTRuntimeRef Runtime,
	RTCharacterRef Character,
	Int32 SkillID
) {
	for (Int32 Index = 0; Index < Character->SkillSlotInfo.Count; Index++) {
		if (Character->SkillSlotInfo.Skills[Index].ID == SkillID) {
			return &Character->SkillSlotInfo.Skills[Index];
		}
	}

	return NULL;
}

Int32 RTCharacterFindNextFreeSkillSlotIndex(
	RTRuntimeRef Runtime,
	RTCharacterRef Character
) {
	for (Int32 SlotIndex = 0; SlotIndex < RUNTIME_CHARACTER_MAX_SKILL_SLOT_COUNT; SlotIndex++) {
		if (!RTCharacterGetSkillSlotByIndex(Runtime, Character, SlotIndex)) {
			return SlotIndex;
		}
	}

	return -1;
}

Void RTCharacterRemoveSkillSlot(
	RTRuntimeRef Runtime,
	RTCharacterRef Character,
	Int32 SkillID,
	Int32 SlotIndex
) {
	for (Int32 Index = 0; Index < Character->SkillSlotInfo.Count; Index++) {
		if (Character->SkillSlotInfo.Skills[Index].Index == SlotIndex) {
			Int32 TailLength = Character->SkillSlotInfo.Count - Index - 1;
			if (TailLength > 0) {
				memmove(
					&Character->SkillSlotInfo.Skills[Index],
					&Character->SkillSlotInfo.Skills[Index + 1],
					sizeof(struct _RTSkillSlot) * TailLength
				);
			}

			Character->SkillSlotInfo.Count -= 1;
			memset(
				&Character->SkillSlotInfo.Skills[Character->SkillSlotInfo.Count],
				0,
				sizeof(struct _RTSkillSlot)
			);

			Character->SyncMask |= RUNTIME_CHARACTER_SYNC_SKILLSLOT;
			Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
			break;
		}
	}
}

Bool RTCharacterAddQuickSlot(
	RTRuntimeRef Runtime,
	RTCharacterRef Character,
	Int32 SkillIndex,
	Int32 SlotIndex
) {
	if (Character->QuickSlotInfo.Count >= RUNTIME_CHARACTER_MAX_QUICK_SLOT_COUNT) return false;

	// The slot value is not required to be a skill slot: consumable items are placed on the bar with the same request
	if (SlotIndex < 0 || SlotIndex >= RUNTIME_CHARACTER_MAX_QUICK_SLOT_INDEX) return false;

	RTQuickSlotRef QuickSlot = RTCharacterGetQuickSlotByIndex(Runtime, Character, SlotIndex);
	if (QuickSlot) {
		QuickSlot->SkillIndex = SkillIndex;
		QuickSlot->SlotIndex = SlotIndex;

		Character->SyncMask |= RUNTIME_CHARACTER_SYNC_QUICKSLOT;
		Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
		return true;
	}

	QuickSlot = &Character->QuickSlotInfo.QuickSlots[Character->QuickSlotInfo.Count];
	QuickSlot->SkillIndex = SkillIndex;
	QuickSlot->SlotIndex = SlotIndex;
	Character->QuickSlotInfo.Count += 1;

	Character->SyncMask |= RUNTIME_CHARACTER_SYNC_QUICKSLOT;
	Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;

	return true;
}

RTQuickSlotRef RTCharacterGetQuickSlotByIndex(
	RTRuntimeRef Runtime,
	RTCharacterRef Character,
	Int32 SlotIndex
) {
	for (Int32 Index = 0; Index < Character->QuickSlotInfo.Count; Index++) {
		if (Character->QuickSlotInfo.QuickSlots[Index].SlotIndex == SlotIndex) {
			return &Character->QuickSlotInfo.QuickSlots[Index];
		}
	}

	return NULL;
}

Bool RTCharacterSwapQuickSlot(
	RTRuntimeRef Runtime,
	RTCharacterRef Character,
	Int32 SourceSlotIndex,
	Int32 TargetSlotIndex
) {
	RTQuickSlotRef SourceQuickSlot = RTCharacterGetQuickSlotByIndex(Runtime, Character, SourceSlotIndex);
	RTQuickSlotRef TargetQuickSlot = RTCharacterGetQuickSlotByIndex(Runtime, Character, TargetSlotIndex);

	if (!SourceQuickSlot || !TargetQuickSlot) return false;

	SourceQuickSlot->SlotIndex = TargetSlotIndex;
	TargetQuickSlot->SlotIndex = SourceSlotIndex;

	Character->SyncMask |= RUNTIME_CHARACTER_SYNC_QUICKSLOT;
	Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;

	return true;
}

Bool RTCharacterRemoveQuickSlot(
	RTRuntimeRef Runtime,
	RTCharacterRef Character,
	Int32 SlotIndex
) {
	for (Int32 Index = 0; Index < Character->QuickSlotInfo.Count; Index++) {
		if (Character->QuickSlotInfo.QuickSlots[Index].SlotIndex == SlotIndex) {
			Int32 TailLength = Character->QuickSlotInfo.Count - Index - 1;
			if (TailLength > 0) {
				memmove(
					&Character->QuickSlotInfo.QuickSlots[Index],
					&Character->QuickSlotInfo.QuickSlots[Index + 1],
					sizeof(struct _RTQuickSlot) * TailLength
				);
			}

			Character->QuickSlotInfo.Count -= 1;

			Character->SyncMask |= RUNTIME_CHARACTER_SYNC_QUICKSLOT;
			Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;

			return true;
		}
	}

	return false;
}

Int32 RTCharacterCalculateRequiredMP(
	RTRuntimeRef Runtime,
	RTCharacterRef Character,
	Int32 CoefficientA,
	Int32 CoefficientB,
	Int32 SkillLevel
) {
	Int32 RequiredMP = (CoefficientA * SkillLevel + CoefficientB) / 10;
	// TODO: Check if level table is calculating correct value
	RequiredMP += (Int32)(SkillLevel / 10) * CoefficientA / 10;
	RequiredMP += (Int32)(SkillLevel / 13) * CoefficientA / 10;
	RequiredMP += (Int32)(SkillLevel / 16) * CoefficientA / 10;
	RequiredMP += (Int32)(SkillLevel / 19) * CoefficientA / 10;
	
	// TODO: Add battle mode based MP usage delta
	RequiredMP -= Character->SkillComboLevel * RequiredMP * 2 / 10;
	return RequiredMP;
}

Void RTCharacterGrantRankSkills(
	RTRuntimeRef Runtime,
	RTCharacterRef Character,
	RTBattleStyleRankDataRef RankData
) {
	const Int32 BattleStyleIndex = Character->Info.Style.BattleStyle | (Character->Info.Style.ExtendedBattleStyle << 3);
	for (Int32 Index = 0; Index < 2; Index++) {
		const Int32 SkillID = RTSpecialSkillRankSkill(BattleStyleIndex, RankData->SkillIndex[Index]);
		if (SkillID <= 0 || RTSpecialSkillIsOwned(&Character->SkillSlotInfo, SkillID)) continue;

		/* Combo, Aura e Modos de Batalha tem espaco fixo no EP42; o do rank.enc so vale para as outras. Espaco fixo ocupado: o login
		   troca de lugar quem esta nele e entrega a tecnica (RTSpecialSkillRepair) */
		const Int32 SpecialSlot = RTSpecialSkillSlot(SkillID);
		Int32 Slot = SpecialSlot ? SpecialSlot : RankData->SkillSlot[Index];
		if (Slot <= 0 || RTCharacterGetSkillSlotByIndex(Runtime, Character, Slot)) {
			Slot = SpecialSlot ? -1 : RTCharacterFindNextFreeSkillSlotIndex(Runtime, Character);
		}
		if (Slot >= 0) RTCharacterAddSkillSlot(Runtime, Character, SkillID, 1, Slot);
	}
}

Bool RTCharacterBattleRankUp(
	RTRuntimeRef Runtime,
	RTCharacterRef Character
) {
	Int32 BattleStyleIndex = Character->Info.Style.BattleStyle | (Character->Info.Style.ExtendedBattleStyle << 3);
	RTBattleStyleRankDataRef RankData = RTRuntimeGetBattleStyleRankData(Runtime, BattleStyleIndex, Character->Info.Style.BattleRank);
	assert(RankData);

	RTBattleStyleRankDataRef NextRankData = RTRuntimeGetBattleStyleRankData(Runtime, BattleStyleIndex, Character->Info.Style.BattleRank + 1);
	if (!NextRankData) return false;

	if (RankData->ConditionSTR > Character->Info.Stat[RUNTIME_CHARACTER_STAT_STR] ||
		RankData->ConditionDEX > Character->Info.Stat[RUNTIME_CHARACTER_STAT_DEX] ||
		RankData->ConditionINT > Character->Info.Stat[RUNTIME_CHARACTER_STAT_INT]) {
		return false;
	}

	RTCharacterGrantRankSkills(Runtime, Character, RankData);

	Character->Info.Style.BattleRank += 1;

	Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
	Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;

	RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);

	RTRuntimeBroadcastEvent(
		Runtime,
		RUNTIME_EVENT_CHARACTER_BATTLE_RANK_UP,
		World,
		kEntityNull,
		Character->ID,
		Character->Movement.PositionCurrent.X,
		Character->Movement.PositionCurrent.Y
	);

	return true;
}

Void RTCharacterAddCurrency(
	RTRuntimeRef Runtime,
	RTCharacterRef Character,
	Int32 CurrencyType,
	UInt64 Amount
) {
	assert(0 <= CurrencyType && CurrencyType < RUNTIME_CHARACTER_CURRENCY_COUNT);

	Character->Info.Currency[CurrencyType] += Amount;
}

Bool RTCharacterHasBlessingBeadGPS(RTCharacterRef Character, Timestamp Now) {
    return RTCharacterGetBlessingBeadBonus(Character, BLESSING_BEAD_EFFECT_GPS, Now) > 0;
}

UInt32 RTCharacterGetBlessingBeadBonus(
	RTCharacterRef Character,
	UInt16 EffectType,
	Timestamp Now
) {
	if (!Character) return 0;
	UInt32 Total = 0;
	for (UInt32 i = 0; i < Character->BlessingBeadCount && i < RUNTIME_CHARACTER_MAX_BLESSING_BEADS; i++) {
		const RTActiveBlessingBead* Bead = &Character->BlessingBeads[i];
		if (Bead->ExpiredAt <= Now || RTBlessingBeadItemIsUnused(Bead->ItemID)) continue;
		const struct _RTBlessingBeadProfile* Profile = RTBlessingBeadProfileGet(Bead->BeadID, Bead->ItemID);
		if (!Profile) {
			if (Bead->EffectType == EffectType) Total += Bead->Percent;
			continue;
		}
		/* Perola de um bonus so: vale o percentual gravado, que na Customizacao pode ser diferente do nome do item (EXP de 130%) */
		if (Bead->Percent > 0 && Bead->EffectType == EffectType) {
			Total += Bead->Percent;
			continue;
		}
		switch (EffectType) {
			case BLESSING_BEAD_EFFECT_EXP: Total += Profile->XP; break;
			case BLESSING_BEAD_EFFECT_SKILL_EXP: Total += Profile->SkillXP; break;
			case BLESSING_BEAD_EFFECT_DROP_RATE: Total += Profile->DropRate; break;
			case BLESSING_BEAD_EFFECT_ALZ_BOMB: Total += Profile->AlzBombRate; break;
			case BLESSING_BEAD_EFFECT_WAR_EXP: Total += Profile->WarXP; break;
			case BLESSING_BEAD_EFFECT_AXP: Total += Profile->AXP; break;
			case BLESSING_BEAD_EFFECT_PET_EXP: Total += Profile->PetXP; break;
			case BLESSING_BEAD_EFFECT_BOX_DROP: Total += Profile->BoxDropRate; break;
			case BLESSING_BEAD_EFFECT_WING_EXP: Total += Profile->ForceWingXP; break;
			case BLESSING_BEAD_EFFECT_GPS: Total += Profile->GPSWarpMask; break;
		}
	}
	return Total;
}

Bool RTCharacterAddCombatWingExp(RTRuntimeRef Runtime, RTCharacterRef Character,
    UInt64 SkillExpHundredths, Timestamp Now) {
    struct _RTCharacterLevel* Wing = &Character->Info.Level[RUNTIME_CHARACTER_LEVEL_FORCEWING];
    Bool HasWingInfo = Character->ForceWingInfo.Info.Grade >= 1;
    UInt8 EffectiveLevel = HasWingInfo ? Character->ForceWingInfo.Info.Level : Wing->Level;
    UInt64 CurrentExp = HasWingInfo
        ? (UInt64)MAX(0, Character->ForceWingInfo.Info.Exp)
        : Wing->Exp;
    if (!EffectiveLevel || !SkillExpHundredths || !Runtime->Config.ForceWingExpMultiplier || CurrentExp >= INT64_MAX)
        return false;

    UInt64 Rate = Runtime->Config.ForceWingExpMultiplier;
    UInt64 Base = Rate > UINT64_MAX / SkillExpHundredths ? INT64_MAX : SkillExpHundredths * Rate / 100;
    UInt32 Bonus = (Character->PremiumExpiredAt > Now ? Character->PremiumForceWingExpPercent : 0) +
        RTCharacterGetBlessingBeadBonus(Character, BLESSING_BEAD_EFFECT_WING_EXP, Now) +
        (UInt32)MAX(0, Runtime->Config.EventForceWingExpPercent); /* Evento Queima: Asa Arcana EXP */
    UInt64 Gain = PremiumBonusApply(Base, Bonus, Now, Now, INT64_MAX - CurrentExp);
    if (!Gain) return false;
    if (HasWingInfo) {
        Character->ForceWingInfo.Info.Exp = (Int64)(CurrentExp + Gain);
        RTCharacterSyncForceWingLevel(Character);
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_FORCEWING;
    } else {
        Wing->Exp += Gain;
    }
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
    return true;
}
UInt16 RTCharacterGetOverlordEarnedPoints(RTRuntimeRef Runtime, UInt8 Level) {
    if (!Runtime->Context || Runtime->Context->OverlordMasteryStartCount != 1 ||
        Level == 0 || Level > RUNTIME_CHARACTER_MAX_OVERLORD_LEVEL) return 0;
    UInt32 Points = MAX(0, Runtime->Context->OverlordMasteryStartList[0].Points);
    for (Int32 Index = 1; Index < Level; Index++) {
        RTDataOverlordMasteryExpRef Row = RTRuntimeDataOverlordMasteryExpGet(Runtime->Context, Index);
        if (!Row) return 0;
        Points += MAX(0, Row->Points);
    }
    return (UInt16)MIN(Points, UINT16_MAX);
}

static Void RTCharacterApplyOverlordExp(RTRuntimeRef Runtime, RTCharacterRef Character, UInt64 Exp) {
    struct _RTCharacterLevel* Overlord = &Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD];
    /* OXP termina no ONv 100 e nunca vira MXP; o MXP vem so do abate em dungeon do Get_Mxp (RTCharacterAddMonsterExp) */
    if (Overlord->Level >= RUNTIME_CHARACTER_MAX_OVERLORD_LEVEL) return;
    if (!Exp) return;

    // Row N is the cost from N to N+1. Row 100 is the terminal marker.
    RTDataOverlordMasteryExpRef Final = RTRuntimeDataOverlordMasteryExpGet(
        Runtime->Context, RUNTIME_CHARACTER_MAX_OVERLORD_LEVEL - 1);
    if (!Final || !Final->AccumulatedExp) return;

    UInt8 PreviousLevel = Overlord->Level;
    UInt8 Level = MAX(1, PreviousLevel);
    UInt64 CurrentExp = MIN(Overlord->Exp, Final->AccumulatedExp);
    UInt64 Total = CurrentExp + MIN(Exp, Final->AccumulatedExp - CurrentExp);
    while (Level < RUNTIME_CHARACTER_MAX_OVERLORD_LEVEL) {
        RTDataOverlordMasteryExpRef Row = RTRuntimeDataOverlordMasteryExpGet(Runtime->Context, Level);
        if (!Row || Total < Row->AccumulatedExp) break;
        Level++;
    }

    Overlord->Level = Level;
    Overlord->Exp = Total;
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
    if (Level != PreviousLevel) {
        /* Os pontos de cada nivel novo: o login so completava quem nunca tinha gastado nenhum (OnInitialize.c) */
        UInt32 Points = (UInt32)Character->OverlordData.Point + RTCharacterGetOverlordEarnedPoints(Runtime, Level) -
            RTCharacterGetOverlordEarnedPoints(Runtime, PreviousLevel);
        Character->OverlordData.Point = (UInt16)MIN(Points, UINT16_MAX);
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_OVERLORD;
        RTCharacterNotifyData(Runtime, Character, RUNTIME_CHARACTER_DATA_TYPE_OVERLORD_LEVEL);
        /* Missao 3663 feita antes do ONv 100: libera ao chegar no 100 */
        if (Level >= RUNTIME_CHARACTER_MAX_OVERLORD_LEVEL) RTCharacterMythActivate(Runtime, Character, true);
        LogMessageFormat(LOG_LEVEL_CONNECTION, "Overlord progression: character=%d old=%u level=%u exp=%llu",
            Character->CharacterIndex, (UInt32)PreviousLevel, (UInt32)Level, (unsigned long long)Total);
    }
    if (Total > CurrentExp) {
        RTRuntimeBroadcastEvent(
            Runtime,
            RUNTIME_EVENT_CHARACTER_OVERLORD_EXP,
            RTRuntimeGetWorldByCharacter(Runtime, Character),
            kEntityNull,
            Character->ID,
            Character->Movement.PositionCurrent.X,
            Character->Movement.PositionCurrent.Y
        );
    }
}

/* OXP direto (Elixir OXP, tipo 175 subtipo 13): so com o Overlord liberado, a mesma condicao do RTCharacterAddExp */
Bool RTCharacterAddOverlordExp(RTRuntimeRef Runtime, RTCharacterRef Character, UInt64 Exp) {
    if (!Runtime->Context || Runtime->Context->OverlordMasteryStartCount != 1 ||
        Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level < Runtime->Context->OverlordMasteryStartList[0].RequiredLevel) return false;
    RTCharacterApplyOverlordExp(Runtime, Character, Exp);
    return true;
}

Void RTCharacterAddExp(
	RTRuntimeRef Runtime,
	RTCharacterRef Character,
	UInt64 Exp
) {
    if (Runtime->Context && Runtime->Context->OverlordMasteryStartCount == 1 &&
        Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level >=
            Runtime->Context->OverlordMasteryStartList[0].RequiredLevel) {
        RTCharacterApplyOverlordExp(Runtime, Character, Exp);
        return;
    }
	UInt8 CurrentLevel = Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level;
	Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Exp += Exp;
	Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level = RTRuntimeGetLevelByExp(Runtime, Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Exp);

	Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
	Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
	RTCharacterNotifyData(Runtime, Character, RUNTIME_CHARACTER_DATA_TYPE_EXP);
	
	Int32 LevelDiff = (Int32)Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level - (Int32)CurrentLevel;
    if (LevelDiff > 0) {
		RTCharacterInitializeAttributes(Runtime, Character);
		Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX];
		Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT] = Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_MAX];
		Character->Info.Stat[RUNTIME_CHARACTER_STAT_PNT] += LevelDiff * 5;

        RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);

        RTRuntimeBroadcastEvent(
            Runtime,
            RUNTIME_EVENT_CHARACTER_LEVEL_UP,
            World,
			kEntityNull,
			Character->ID,
            Character->Movement.PositionCurrent.X,
            Character->Movement.PositionCurrent.Y
        );
    }
}

Int32 RTCharacterAddSkillExp(
	RTRuntimeRef Runtime,
	RTCharacterRef Character,
	UInt32 SkillExp
) {
	Int32 CurrentSkillLevel = Character->Info.Skill.Level;
	Int32 BattleStyleIndex = Character->Info.Style.BattleStyle | (Character->Info.Style.ExtendedBattleStyle << 3);
	RTBattleStyleSkillRankDataRef SkillRankData = RTRuntimeGetBattleStyleSkillRankData(
		Runtime,
		BattleStyleIndex,
		Character->Info.Skill.Rank
	);
	if (!SkillRankData || SkillRankData->SkillLevelExp <= 0) return 0;

	Int32 SkillLevelMax = RTRuntimeDataCharacterRankUpConditionGet(
		Runtime->Context,
		Character->Info.Skill.Rank,
		BattleStyleIndex
	);
		
	Int32 CurrentSkillExp = CurrentSkillLevel * SkillRankData->SkillLevelExp + Character->Info.Skill.Exp;
	Int32 MaxSkillExp = SkillLevelMax * SkillRankData->SkillLevelExp;
	Int32 FinalSkillExp = MIN(MaxSkillExp, CurrentSkillExp + SkillExp);
	Int32 FinalSkillLevel = FinalSkillExp / SkillRankData->SkillLevelExp;
	Int32 SkillLevelDiff = FinalSkillLevel - CurrentSkillLevel;
	Int32 ReceivedSkillExp = FinalSkillExp - CurrentSkillExp;

	Character->Info.Skill.Exp = FinalSkillExp % SkillRankData->SkillLevelExp;
	Character->Info.Skill.Level += SkillLevelDiff;
	Character->Info.Skill.Point += SkillLevelDiff;

	Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
	Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;

	RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);

	if (SkillLevelDiff > 0) {
		RTRuntimeBroadcastEvent(
			Runtime,
			RUNTIME_EVENT_CHARACTER_SKILL_LEVEL_UP,
			World,
			kEntityNull,
			Character->ID,
			Character->Movement.PositionCurrent.X,
			Character->Movement.PositionCurrent.Y
		);
	}

	if (Character->Info.Skill.Level >= SkillLevelMax && 
		Character->Info.Style.BattleRank > Character->Info.Skill.Rank) {
		RTBattleStyleSkillRankDataRef NextSkillRankData = RTRuntimeGetBattleStyleSkillRankData(
			Runtime,
			BattleStyleIndex,
			Character->Info.Skill.Rank + 1
		);
		
		if (NextSkillRankData) {
			Character->Info.Skill.Rank += 1;
			Character->Info.Skill.Level = 0;
		}

		RTRuntimeBroadcastEvent(
			Runtime,
			RUNTIME_EVENT_CHARACTER_SKILL_RANK_UP,
			World,
			kEntityNull,
			Character->ID,
			Character->Movement.PositionCurrent.X,
			Character->Movement.PositionCurrent.Y
		);
	}

	return ReceivedSkillExp;
}

Void RTCharacterAddHonorPoint(
	RTRuntimeRef Runtime,
	RTCharacterRef Character,
	Int64 HonorPoint
) {
	Character->Info.Honor.Point += HonorPoint;

	RTDataHonorLevelFormulaRef CurrentLevelData = RTRuntimeDataHonorLevelFormulaGet(
		Runtime->Context,
		Character->Info.Honor.Rank
	);
	if (!CurrentLevelData) return;

	while (Character->Info.Honor.Point < CurrentLevelData->MinPoint) {
		RTDataHonorLevelFormulaRef NextLevelData = RTRuntimeDataHonorLevelFormulaGet(
			Runtime->Context,
			Character->Info.Honor.Rank - 1
		);
		if (!NextLevelData) break;

		Character->Info.Honor.Rank = NextLevelData->Rank;
		CurrentLevelData = NextLevelData;
	}

	while (Character->Info.Honor.Point > CurrentLevelData->MaxPoint) {
		RTDataHonorLevelFormulaRef NextLevelData = RTRuntimeDataHonorLevelFormulaGet(
			Runtime->Context,
			Character->Info.Honor.Rank + 1
		);
		if (!NextLevelData) break;

		Character->Info.Honor.Rank = NextLevelData->Rank;
		CurrentLevelData = NextLevelData;
	}

	Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
	Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
}

Void RTCharacterAddAbilityExp(
	RTRuntimeRef Runtime,
	RTCharacterRef Character,
	UInt32 Exp
) {
	// 10.000.000 AXP = 1 AP, limite de 700 AP (blog TDR Nevareth, "Runas de Essencia"); no limite a barra para cheia
	UInt64 Total = (UInt64)Character->Info.Ability.Exp + Exp;
	while (Total >= RUNTIME_CHARACTER_AXP_PER_LEVEL && Character->Info.Ability.Point < RUNTIME_CHARACTER_MAX_ABILITY_POINT) {
		Total -= RUNTIME_CHARACTER_AXP_PER_LEVEL;
		Character->Info.Ability.Point += 1;
	}
	if (Character->Info.Ability.Point >= RUNTIME_CHARACTER_MAX_ABILITY_POINT && Total >= RUNTIME_CHARACTER_AXP_PER_LEVEL) {
		Total = RUNTIME_CHARACTER_AXP_PER_LEVEL - 1;
	}
	Character->Info.Ability.Exp = (UInt32)Total;

	Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
	Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
}

/* AXP por monstro: a partir do nivel 120 cada EXP ganho em combate tambem vale AXP, na taxa da faixa de nivel (monstro de
 * nivel maior = mais EXP = mais AXP, como no blog TDR Nevareth). Taxas de breaklee ServerData/Character/Ability.xml (MIT). */
Int32 RTCharacterAbilityExpRate(Int32 Level) {
	if (Level < RUNTIME_CHARACTER_AXP_MIN_LEVEL) return 0;
	if (Level < 130) return 75;
	if (Level < 140) return 80;
	if (Level < 150) return 85;
	if (Level < 160) return 90;
	if (Level < 170) return 95;
	return 100;
}

UInt64 RTCharacterMobAbilityExp(
	RTRuntimeRef Runtime,
	RTCharacterRef Character,
	UInt64 Exp
) {
	Int32 Rate = RTCharacterAbilityExpRate(Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level);
	UInt64 Axp = Exp / 100 * (UInt64)Rate + Exp % 100 * (UInt64)Rate / 100;
	Timestamp Now = GetTimestamp();
	UInt32 BeadBonus = RTCharacterGetBlessingBeadBonus(Character, BLESSING_BEAD_EFFECT_AXP, Now);
	/* Evento Queima: o AXP de monstro sai do EXP, que ja levou o bonus de EXP do evento; aqui so entra o que o AXP passar dele */
	if (Runtime->Config.EventAxpPercent > Runtime->Config.EventExpPercent)
		BeadBonus += (UInt32)(Runtime->Config.EventAxpPercent - MAX(0, Runtime->Config.EventExpPercent));
	return PremiumBonusApply(Axp, BeadBonus, Now, Now, UINT32_MAX);
}

Bool RTCharacterAddStats(
	RTRuntimeRef Runtime,
	RTCharacterRef Character,
	Int32* Stats
) {
	Int32 RequiredPoints = Stats[RUNTIME_CHARACTER_STAT_STR] + Stats[RUNTIME_CHARACTER_STAT_DEX] + Stats[RUNTIME_CHARACTER_STAT_INT];
	if (Character->Info.Stat[RUNTIME_CHARACTER_STAT_PNT] < RequiredPoints) {
		return false;
	}

	Character->Info.Stat[RUNTIME_CHARACTER_STAT_STR] += Stats[RUNTIME_CHARACTER_STAT_STR];
	Character->Info.Stat[RUNTIME_CHARACTER_STAT_DEX] += Stats[RUNTIME_CHARACTER_STAT_DEX];
	Character->Info.Stat[RUNTIME_CHARACTER_STAT_INT] += Stats[RUNTIME_CHARACTER_STAT_INT];
	Character->Info.Stat[RUNTIME_CHARACTER_STAT_PNT] -= RequiredPoints;

	Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
	Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;

	RTCharacterInitializeAttributes(Runtime, Character);
	return true;
}

Void RTCharacterNotifyData(
	RTRuntimeRef Runtime,
	RTCharacterRef Character,
	UInt8 Type
) {
	RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);
	if (!World) return;

	Bool IsHP = (Type == RUNTIME_CHARACTER_DATA_TYPE_HP || Type == RUNTIME_CHARACTER_DATA_TYPE_HP_POTION);

	RTEventData EventData = { 0 };
	EventData.CharacterData.Type = Type;
	if (Type == RUNTIME_CHARACTER_DATA_TYPE_HP_POTION || Type == RUNTIME_CHARACTER_DATA_TYPE_MP_POTION || Type == RUNTIME_CHARACTER_DATA_TYPE_SP) {
		EventData.CharacterData.PotionItemOptions = Character->PotionItemOptions;
		Character->PotionItemOptions = 0;
	}
	if (Type == RUNTIME_CHARACTER_DATA_TYPE_OVERLORD_LEVEL) {
        EventData.CharacterData.Value = Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Level;
    } else if (Type == RUNTIME_CHARACTER_DATA_TYPE_EXP) {
        EventData.CharacterData.Value = Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Exp;
    } else if (Type == RUNTIME_CHARACTER_DATA_TYPE_AWAKENED_AURA_POINT) {
        EventData.CharacterData.Value = Character->AwakenedAuraInfo.Points;
    } else if (Type == RUNTIME_CHARACTER_DATA_TYPE_AWAKENED_AURA_TIME) {
        EventData.CharacterData.Value = Character->AwakenedAuraInfo.AccumulatedTime;
    } else if (Type == RUNTIME_CHARACTER_DATA_TYPE_BP || Type == RUNTIME_CHARACTER_DATA_TYPE_BP_RECOVERY) {
        EventData.CharacterData.Value = Character->Attributes.Values[RUNTIME_ATTRIBUTE_BP_CURRENT];
    } else {
        EventData.CharacterData.Value = Character->Attributes.Values[IsHP ? RUNTIME_ATTRIBUTE_HP_CURRENT : (Type == RUNTIME_CHARACTER_DATA_TYPE_SP || Type == RUNTIME_CHARACTER_DATA_TYPE_SP_INCREASE || Type == RUNTIME_CHARACTER_DATA_TYPE_SP_CONSUMED || Type == RUNTIME_CHARACTER_DATA_TYPE_SP_COMBO) ? RUNTIME_ATTRIBUTE_SP_CURRENT : RUNTIME_ATTRIBUTE_MP_CURRENT];
    }

	RTRuntimeBroadcastEventData(
		Runtime,
		RUNTIME_EVENT_CHARACTER_DATA,
		World,
		kEntityNull,
		Character->ID,
		Character->Movement.PositionCurrent.X,
		Character->Movement.PositionCurrent.Y,
		EventData
	);
}

Void RTCharacterAddHP(
	RTRuntimeRef Runtime,
	RTCharacterRef Character,
	Int32 HP,
	Bool IsPotion
) {
	Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] += HP;
	Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = MAX(
		0,
		MIN(
			Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX],
			Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT]
		)
	);

	// HP current is derived from HP max - DiffHP when the character is loaded, DiffHP is what gets saved
	Character->Info.Resource.DiffHP = Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] - Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT];
	Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
	Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;

	RTCharacterNotifyData(Runtime, Character, IsPotion ? RUNTIME_CHARACTER_DATA_TYPE_HP_POTION : RUNTIME_CHARACTER_DATA_TYPE_HP);
}

Void RTCharacterAddMP(
	RTRuntimeRef Runtime,
	RTCharacterRef Character,
	Int32 MP,
	Bool IsPotion
) {
	Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT] += MP;
	Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT] = MAX(
		0,
		MIN(
			Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_MAX],
			Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT]
		)
	);

	Character->Info.Resource.DiffMP = Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_MAX] - Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT];
	Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
	Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;

	RTCharacterNotifyData(Runtime, Character, IsPotion ? RUNTIME_CHARACTER_DATA_TYPE_MP_POTION : RUNTIME_CHARACTER_DATA_TYPE_MP);
}

/* SP gained per step while dancing or sitting. The official capture shows +150 per 3 s below 5000 SP;
 * the slower brackets above come from the breaklee reference and are not confirmed. */
Int32 RTCharacterSocialSPRegen(Int32 CurrentSP) {
	if (CurrentSP < 5000) return 150;
	if (CurrentSP < 10000) return 80;
	if (CurrentSP < 15000) return 70;
	if (CurrentSP < 20000) return 40;
	return 25;
}

Void RTCharacterStartSocialAction(RTRuntimeRef Runtime, RTCharacterRef Character, Timestamp CurrentTimestamp) {
	(void)Runtime;
	Character->IsSocialActionActive = true;
	Character->SocialActionSPTimestamp = CurrentTimestamp + RUNTIME_CHARACTER_SOCIAL_SP_INTERVAL;
}

Void RTCharacterStopSocialAction(RTCharacterRef Character) {
	Character->IsSocialActionActive = false;
}

/* HP restored every regeneration tick (2 s): the base percentage plus "Recuperar HP (por 2 seg.)" of BM/Aura/Sinergia */
Int32 RTCharacterRegenerationHP(RTCharacterRef Character) {
	Int64 HPMax = Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX];
	return (Int32)MAX(1, HPMax * RUNTIME_CHARACTER_REGENERATION_HP_PERCENT / 100) + MAX(0, Character->Attributes.Values[RUNTIME_ATTRIBUTE_AUTO_HEAL_HP]);
}

Void RTCharacterUpdateRegeneration(
	RTRuntimeRef Runtime,
	RTCharacterRef Character,
	Timestamp CurrentTimestamp
) {
	if (Character->DeathBuffsEnded) {
		Character->DeathBuffsEnded = false;
		if (Character->BuffList.Count > 0) {
			RTBuffListClear(&Character->BuffList);
			RTCharacterRefreshEquipmentAttributes(Runtime, Character);
		}
	}

	if (Character->BuffList.Count > 0 && RTBuffListExpire(&Character->BuffList, CurrentTimestamp)) {
		/* Keeps the current HP/MP: with the saved deficit a buff of maximum HP (BM, Aura) took its whole bonus away when it ended */
		RTCharacterRefreshEquipmentAttributes(Runtime, Character);
	}

	/* Os buffs do morto ficam ate ele reviver: o Talisma Aprimorado e a ressurreicao com Gems "com condicao total" os mantem */
	if (!RTCharacterIsAlive(Runtime, Character)) {
		Character->IsSocialActionActive = false;
		return;
	}

	if (Character->IsSocialActionActive) {
		if (Character->Movement.IsMoving) {
			Character->IsSocialActionActive = false;
		}
		else if (CurrentTimestamp >= Character->SocialActionSPTimestamp) {
			Character->SocialActionSPTimestamp = CurrentTimestamp + RUNTIME_CHARACTER_SOCIAL_SP_INTERVAL;
			RTCharacterAddSP(Runtime, Character, RTCharacterSocialSPRegen((Int32)Character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT]));
		}
	}
	if (CurrentTimestamp < Character->RegenerationTimestamp) return;

	Character->RegenerationTimestamp = CurrentTimestamp + RUNTIME_CHARACTER_REGENERATION_INTERVAL;

	Int32 HPMax = Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX];
	if (Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] < HPMax) {
		RTCharacterAddHP(Runtime, Character, RTCharacterRegenerationHP(Character), false);
	}

	Int32 MPMax = Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_MAX];
	if (Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT] < MPMax) {
		RTCharacterAddMP(Runtime, Character, MAX(1, MPMax * RUNTIME_CHARACTER_REGENERATION_MP_PERCENT / 100) +
			MAX(0, Character->Attributes.Values[RUNTIME_ATTRIBUTE_AUTO_HEAL_MP]), false);
	}
	Int32 SPRegen=MAX(0,Character->Attributes.Values[RUNTIME_ATTRIBUTE_AUTO_HEAL_SP]);
	if (SPRegen>0) RTCharacterAddSP(Runtime,Character,SPRegen);
}

Void RTCharacterAddSP(
	RTRuntimeRef Runtime,
	RTCharacterRef Character,
	Int32 SP
) {
	Int64 NewValue = (Int64)Character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT] + SP;
	NewValue = MAX(0, MIN((Int64)Character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_MAX], NewValue));
	if (NewValue == Character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT]) return;

	Character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT] = NewValue;
	Character->Info.Resource.DiffSP = (Int32)NewValue;
	Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
	Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;

	RTCharacterNotifyData(Runtime, Character, SP > 0 ? RUNTIME_CHARACTER_DATA_TYPE_SP_INCREASE : RUNTIME_CHARACTER_DATA_TYPE_SP);
}

/* Pocao de SP (Furia): o oficial manda o 287 tipo 5 (nao o 6 da danca) a cada uso, inclusive com o SP cheio */
Void RTCharacterAddSPPotion(
	RTRuntimeRef Runtime,
	RTCharacterRef Character,
	Int32 SP
) {
	Int64 NewValue = (Int64)Character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT] + SP;
	NewValue = MAX(0, MIN((Int64)Character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_MAX], NewValue));

	Character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT] = NewValue;
	Character->Info.Resource.DiffSP = (Int32)NewValue;
	Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
	Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;

	RTCharacterNotifyData(Runtime, Character, RUNTIME_CHARACTER_DATA_TYPE_SP);
}

Void RTCharacterSetBP(
	RTRuntimeRef Runtime,
	RTCharacterRef Character,
	Int32 NewBP,
	Bool IsRecovery,
	Bool Notify
) {
	if (!Character) return;
	Int32 MaxBP = RUNTIME_CHARACTER_BP_MAX;
	Int32 Clamped = MAX(0, MIN(MaxBP, NewBP));
	Character->Attributes.Values[RUNTIME_ATTRIBUTE_BP_MAX] = MaxBP;
	Character->Attributes.Values[RUNTIME_ATTRIBUTE_BP_CURRENT] = Clamped;
	Character->Info.Resource.DiffBP = MaxBP - Clamped;
	Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
	Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;

	if (Notify && Runtime) {
		RTCharacterNotifyData(Runtime, Character,
			IsRecovery ? RUNTIME_CHARACTER_DATA_TYPE_BP_RECOVERY : RUNTIME_CHARACTER_DATA_TYPE_BP);
	}
}

Void RTCharacterAddBP(
	RTRuntimeRef Runtime,
	RTCharacterRef Character,
	Int32 DeltaBP,
	Bool IsRecovery
) {
	if (!Character) return;
	Int32 MaxBP = RUNTIME_CHARACTER_BP_MAX;
	Int32 Current = (Int32)MAX(0, MIN(MaxBP, Character->Attributes.Values[RUNTIME_ATTRIBUTE_BP_CURRENT]));
	Int32 Target = (Int32)MAX(0, MIN((Int64)MaxBP, (Int64)Current + (Int64)DeltaBP));
	if (Target == Current) return;

	RTCharacterSetBP(Runtime, Character, Target, IsRecovery, true);
}

Bool RTCharacterChangeSkillLevel(
	RTRuntimeRef Runtime,
	RTCharacterRef Character,
	Int32 SkillID,
	Int32 SlotIndex,
	Int32 CurrentSkillLevel,
	Int32 TargetSkillLevel
) {
	if (SlotIndex < 0 || SlotIndex > RUNTIME_CHARACTER_MAX_SKILL_SLOT_COUNT) return false;
	if (!RTRuntimeGetCharacterSkillDataByID(Runtime, SkillID)) return false;
	if (TargetSkillLevel < 0 || CurrentSkillLevel <= 0 || TargetSkillLevel == CurrentSkillLevel) return false;

	RTSkillSlotRef SkillSlot = RTCharacterGetSkillSlotByIndex(Runtime, Character, SlotIndex);
	if (!SkillSlot || SkillSlot->ID != SkillID || SkillSlot->Level != CurrentSkillLevel) return false;

	Int32 LevelDiff = TargetSkillLevel - CurrentSkillLevel;
	Int32 SkillPointDelta = 0;
	Int64 RequiredCurrencyAlz = 0;

	if (LevelDiff > 0) {
		Int32 BattleStyleIndex = Character->Info.Style.BattleStyle | (Character->Info.Style.ExtendedBattleStyle << 3);
		if (BattleStyleIndex < 1 || BattleStyleIndex > RUNTIME_DATA_CHARACTER_BATTLE_STYLE_INDEX_MAX) return false;

		for (Int32 NextLevel = CurrentSkillLevel + 1; NextLevel <= TargetSkillLevel; NextLevel += 1) {
			RTSkillLevelDataRef SkillLevelData = RTRuntimeGetSkillLevelDataByID(Runtime, SkillID, NextLevel);
			if (!SkillLevelData) return false;

			if (Character->Info.Skill.Rank < SkillLevelData->SkillRank) return false;
			/* rankpoint conta so dentro do proprio rank: ao passar de rank o nivel volta a 0 e as tecnicas dos ranks anteriores seguem liberadas */
			if (Character->Info.Skill.Rank == SkillLevelData->SkillRank &&
				Character->Info.Skill.Level < SkillLevelData->SkillRankPoint) return false;

			// TODO: Check SkillLevelData->StyleMastery
			if (SkillLevelData->BattleStyles[BattleStyleIndex - 1] <= 0) return false;

			SkillPointDelta -= SkillLevelData->SkillPoint;
			RequiredCurrencyAlz += SkillLevelData->TrainPrice;
		}

		if (Character->Info.Skill.Point + SkillPointDelta < 0) return false;
	} else {
		/* Regress/Untrain: percorre niveis removidos (Target+1 .. Current) usando UntrainPrice e devolvendo SkillPoint */
		for (Int32 RemovedLevel = TargetSkillLevel + 1; RemovedLevel <= CurrentSkillLevel; RemovedLevel += 1) {
			RTSkillLevelDataRef SkillLevelData = RTRuntimeGetSkillLevelDataByID(Runtime, SkillID, RemovedLevel);
			if (!SkillLevelData) return false;

			SkillPointDelta += SkillLevelData->SkillPoint;
			RequiredCurrencyAlz += SkillLevelData->UntrainPrice;
		}
	}

	if (Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] < RequiredCurrencyAlz) return false;

	Character->Info.Skill.Point += SkillPointDelta;
	Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] -= RequiredCurrencyAlz;
	SkillSlot->Level = TargetSkillLevel;

	if (TargetSkillLevel <= 0) {
		RTCharacterRemoveSkillSlot(Runtime, Character, SkillID, SlotIndex);
	}

	Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
	Character->SyncMask |= RUNTIME_CHARACTER_SYNC_SKILLSLOT;
	Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;

	return true;
}

Void RTCharacterApplyDamage(
	RTRuntimeRef Runtime,
	RTCharacterRef Character,
	RTEntity Source,
	Int32 Damage
) {
	if (Character->TestBotGM || RTCharacterIsGMGod(Character)) return;

	Int64 HPBefore = Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT];
	Character->Info.Resource.DiffHP += Damage;
	Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = MAX(0,
		Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] -
		Character->Info.Resource.DiffHP
	);
	if (Damage > 0 && HPBefore > 0) {
		Character->WarCounters.DamageTaken += Damage;
		if (Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] == 0) Character->WarCounters.Deaths += 1;
	}

	if (Damage > 0 && Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] == 0) {
		RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);
		if (World && World->Mandarat.Enabled && World->Owner.Serial == Character->ID.Serial) {
			RTDungeonFail(Runtime, World);
		}
	}
	// TODO: Send notification
	Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
	Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
}

Int32 RTCharacterPurgeDebuffs(
	RTRuntimeRef Runtime,
	RTCharacterRef Character,
	Int32* OutRemovedSkillIDs,
	Int32 MaxRemoved
) {
	if (!Runtime || !Character) return 0;

	Int32 RemovedCount = 0;
	for (Int32 Index = Character->BuffList.Count - 1; Index >= 0; Index -= 1) {
		if (Character->BuffList.Buffs[Index].SkillGroup != RUNTIME_SKILL_GROUP_DEBUFF) continue;
		Int32 SkillID = Character->BuffList.Buffs[Index].SkillID;
		if (!RTBuffListRemove(&Character->BuffList, SkillID)) continue;
		if (OutRemovedSkillIDs && RemovedCount < MaxRemoved) {
			OutRemovedSkillIDs[RemovedCount] = SkillID;
		}
		RemovedCount += 1;
	}

	if (RemovedCount > 0) {
		RTCharacterInitializeAttributes(Runtime, Character);
		Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
		Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
	}
	return RemovedCount;
}

Void RTCharacterApplyOverlordMasteryAttributes(RTRuntimeRef Runtime, RTCharacterRef Character) {
	if (!Runtime || !Runtime->Context || !Character) return;
	for (Int32 i = 0; i < Character->OverlordData.Count && i < RUNTIME_CHARACTER_MAX_OVERLORD_MASTERY_SLOT_COUNT; i++) {
		UInt8 MasteryIndex = Character->OverlordData.Slots[i].MasteryIndex;
		UInt8 Level = Character->OverlordData.Slots[i].Level;
		if (!MasteryIndex || !Level) continue;

		RTDataOverlordMasteryValueRef MasteryValue = RTRuntimeDataOverlordMasteryValueGet(Runtime->Context, MasteryIndex);
		if (!MasteryValue) continue;

		for (Int32 j = 0; j < MasteryValue->OverlordMasteryValueLevelCount; j++) {
			RTDataOverlordMasteryValueLevelRef LevelData = &MasteryValue->OverlordMasteryValueLevelList[j];
			if (LevelData->Level == Level) {
				Int32 ForceCode = LevelData->ForceCode;
				Int32 ForceValue = LevelData->ForceValue;
				if (ForceCode == 1) {
					Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] += ForceValue;
				} else if (ForceCode == 2) {
					Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_MAX] += ForceValue;
				} else {
					RTApplyForceEffect(Character->Attributes.Values, ForceCode, ForceValue);
				}
				break;
			}
		}
	}
}

/* Motivo de cada recusa no log (15/11: "nao consigo distribuir os pontos" sem pista do porque) */
#define OVERLORD_REFUSE(Reason) do { LogMessageFormat(LOG_LEVEL_ERROR, "OVERLORD learn refused: reason=%s mastery=%u overlord_level=%d points=%d", Reason, (UInt32)MasteryIndex, (Int32)Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Level, (Int32)Character->OverlordData.Point); return false; } while (0)

Bool RTCharacterLearnOverlordMastery(RTRuntimeRef Runtime, RTCharacterRef Character, UInt8 MasteryIndex) {
	if (!Runtime || !Runtime->Context || !Character || !MasteryIndex) return false;
	if (Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Level < 1) OVERLORD_REFUSE("overlord_level_zero");

	RTDataOverlordMasteryBaseRef Base = RTRuntimeDataOverlordMasteryBaseGet(Runtime->Context, MasteryIndex);
	if (!Base) OVERLORD_REFUSE("mastery_data_missing");

	if (Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Level < Base->RequiredLevel) OVERLORD_REFUSE("required_level");

	if (Base->PreMasteryIndex > 0) {
		RTDataOverlordMasteryBaseRef PreBase = RTRuntimeDataOverlordMasteryBaseGet(Runtime->Context, Base->PreMasteryIndex);
		if (!PreBase) OVERLORD_REFUSE("pre_mastery_data_missing");

		Bool PreFound = false;
		for (Int32 i = 0; i < Character->OverlordData.Count; i++) {
			if (Character->OverlordData.Slots[i].MasteryIndex == Base->PreMasteryIndex) {
				if (Character->OverlordData.Slots[i].Level >= PreBase->MaxLevel) {
					PreFound = true;
				}
				break;
			}
		}
		if (!PreFound) OVERLORD_REFUSE("pre_mastery_not_maxed");
	}

	struct _RTOverlordSlot* Slot = NULL;
	for (Int32 i = 0; i < Character->OverlordData.Count; i++) {
		if (Character->OverlordData.Slots[i].MasteryIndex == MasteryIndex) {
			Slot = &Character->OverlordData.Slots[i];
			break;
		}
	}

	UInt8 CurrentLevel = Slot ? Slot->Level : 0;
	if (CurrentLevel >= Base->MaxLevel) OVERLORD_REFUSE("max_level");

	UInt8 NextLevel = CurrentLevel + 1;
	RTDataOverlordMasteryValueRef MasteryValue = RTRuntimeDataOverlordMasteryValueGet(Runtime->Context, MasteryIndex);
	if (!MasteryValue) OVERLORD_REFUSE("value_data_missing");

	Int32 UsePoint = 1;
	for (Int32 j = 0; j < MasteryValue->OverlordMasteryValueLevelCount; j++) {
		if (MasteryValue->OverlordMasteryValueLevelList[j].Level == NextLevel) {
			UsePoint = MasteryValue->OverlordMasteryValueLevelList[j].UsePoint;
			break;
		}
	}

	if (Character->OverlordData.Point < UsePoint) OVERLORD_REFUSE("not_enough_points");

	Character->OverlordData.Point -= UsePoint;
	if (!Slot) {
		if (Character->OverlordData.Count >= RUNTIME_CHARACTER_MAX_OVERLORD_MASTERY_SLOT_COUNT) return false;
		Slot = &Character->OverlordData.Slots[Character->OverlordData.Count++];
		Slot->MasteryIndex = MasteryIndex;
	}
	Slot->Level = NextLevel;

	RTCharacterInitializeAttributes(Runtime, Character);
	Character->SyncMask |= RUNTIME_CHARACTER_SYNC_OVERLORD;
	Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
	return true;
}

#undef OVERLORD_REFUSE

Bool RTCharacterResetOverlordMastery(RTRuntimeRef Runtime, RTCharacterRef Character) {
	if (!Runtime || !Runtime->Context || !Character) return false;
	UInt8 OverlordLevel = Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Level;
	if (OverlordLevel < 1) return false;

	UInt16 TotalPoints = RTCharacterGetOverlordEarnedPoints(Runtime, OverlordLevel);
	Character->OverlordData.Point = TotalPoints;
	Character->OverlordData.Count = 0;
	memset(Character->OverlordData.Slots, 0, sizeof(Character->OverlordData.Slots));

	RTCharacterInitializeAttributes(Runtime, Character);
	Character->SyncMask |= RUNTIME_CHARACTER_SYNC_OVERLORD;
	Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
	return true;
}
