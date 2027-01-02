#include <stdlib.h>
#include "Character.h"
#include "ForceWing.h"
#include "Inventory.h"
#include "Runtime.h"

#define FORCE_WING_ARRIVAL_RESTORE_EMPTY 0xFF

Bool RTForceWingInitializeArrivalSlots(RTRuntimeDataContextRef Context, RTForceWingInfoRef Info) {
    if (!Context || !Info || Info->Grade < 1) return false;

    Bool Updated = false;
    for (Int32 Index = 0; Index < Context->ForceWingSkillCount; Index++) {
        RTDataForceWingSkillRef Data = &Context->ForceWingSkillList[Index];
        if (Data->Grade < 1 || Data->Grade > Info->Grade ||
            Data->SlotIndex < 0 || Data->SlotIndex >= RUNTIME_CHARACTER_MAX_FORCE_WING_ARRIVAL_SKILL_COUNT) continue;

        RTForceWingArrivalSkillSlotRef Slot = &Info->ArrivalSkillSlots[Data->SlotIndex];
        if (Slot->SlotIndex == Data->SlotIndex) continue;
        Slot->SlotIndex = (UInt8)Data->SlotIndex;
        Updated = true;
    }
    return Updated;
}

static inline RTDataForceWingSkillRef _RTRuntimeDataForceWingSkillGetBySlotIndex(RTRuntimeDataContextRef Context, Int32 SlotIndex) {
    if (!Context) return NULL;
    for (Int32 i = 0; i < Context->ForceWingSkillCount; i++) {
        if (Context->ForceWingSkillList[i].SlotIndex == SlotIndex) return &Context->ForceWingSkillList[i];
    }
    return NULL;
}

static inline RTDataForceWingGradeLevelRef _RTRuntimeDataForceWingGradeLevelGet(RTDataForceWingGradeRef GradeData, Int32 Level) {
    if (!GradeData) return NULL;
    for (Int32 i = 0; i < GradeData->ForceWingGradeLevelCount; i++) {
        if (GradeData->ForceWingGradeLevelList[i].Level == Level) return &GradeData->ForceWingGradeLevelList[i];
    }
    return NULL;
}

static inline RTDataForceWingTrainingGradeInfoRef _RTRuntimeDataForceWingTrainingGradeInfoGet(RTDataForceWingTrainingGradeRef GradeData, Int32 TrainingIndex) {
    if (!GradeData) return NULL;
    for (Int32 i = 0; i < GradeData->ForceWingTrainingGradeInfoCount; i++) {
        if (GradeData->ForceWingTrainingGradeInfoList[i].TrainingIndex == TrainingIndex) return &GradeData->ForceWingTrainingGradeInfoList[i];
    }
    return NULL;
}

static inline RTDataForceWingTrainingAbilityDetailRef _RTRuntimeDataForceWingTrainingAbilityDetailGet(RTDataForceWingTrainingAbilityRef AbilityData, Int32 TrainingIndex) {
    if (!AbilityData) return NULL;
    for (Int32 i = 0; i < AbilityData->ForceWingTrainingAbilityDetailCount; i++) {
        if (AbilityData->ForceWingTrainingAbilityDetailList[i].TrainingIndex == TrainingIndex) return &AbilityData->ForceWingTrainingAbilityDetailList[i];
    }
    return NULL;
}

static inline RTDataForceWingTrainingAbilityDetailInfoRef _RTRuntimeDataForceWingTrainingAbilityDetailInfoGet(RTDataForceWingTrainingAbilityDetailRef DetailData, Int32 TrainingLevel) {
    if (!DetailData) return NULL;
    for (Int32 i = 0; i < DetailData->ForceWingTrainingAbilityDetailInfoCount; i++) {
        if (DetailData->ForceWingTrainingAbilityDetailInfoList[i].TrainingLevel == TrainingLevel) return &DetailData->ForceWingTrainingAbilityDetailInfoList[i];
    }
    return NULL;
}

Void RTCharacterSyncForceWingLevel(
    RTCharacterRef Character
) {
    if (!Character || Character->ForceWingInfo.Info.Grade < 1) return;

    struct _RTCharacterLevel* WingLevel = &Character->Info.Level[RUNTIME_CHARACTER_LEVEL_FORCEWING];
    WingLevel->Level = Character->ForceWingInfo.Info.Level;
    WingLevel->Exp = Character->ForceWingInfo.Info.Exp > 0 ? (UInt64)Character->ForceWingInfo.Info.Exp : 0ULL;
}

Bool RTCharacterEnableForceWing(
    RTRuntimeRef Runtime,
    RTCharacterRef Character
) {
    if (!Runtime || !Character) return false;
    if (Character->ForceWingInfo.Info.Grade > 0) return false;

    RTDataForceWingActivationRef ForceWingActivation = (Runtime->Context && Runtime->Context->ForceWingActivationCount > 0) ? &Runtime->Context->ForceWingActivationList[0] : NULL;
    if (ForceWingActivation && Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level < ForceWingActivation->MinLevel) return false;

    RTDataForceWingGradeInfoRef GradeInfoData = RTRuntimeDataForceWingGradeInfoGet(Runtime->Context, 1);
    if (!GradeInfoData) return false;

    Character->ForceWingInfo.Info.Grade = (UInt8)GradeInfoData->Grade;
    Character->ForceWingInfo.Info.Level = (UInt8)GradeInfoData->MinLevel;
    Character->ForceWingInfo.Info.PresetEnabled[0] = 1;
    Character->ForceWingInfo.Info.ArrivalSkillRestoreSlot.SlotIndex = FORCE_WING_ARRIVAL_RESTORE_EMPTY;

    for (Int32 Index = 0; Index < RUNTIME_CHARACTER_MAX_FORCE_WING_PRESET_PAGE_COUNT; Index++) {
        Character->ForceWingInfo.Info.PresetTrainingPointCount[Index] += RUNTIME_CHARACTER_FORCE_WING_LEVEL_TRAINING_POINT_COUNT;
    }

    RTForceWingInitializeArrivalSlots(Runtime->Context, &Character->ForceWingInfo.Info);

    RTCharacterSyncForceWingLevel(Character);
    RTCharacterInitializeAttributes(Runtime, Character);
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO | RUNTIME_CHARACTER_SYNC_FORCEWING;
    return true;
}

Void RTCharacterAddWingExp(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt64 Exp
) {
    if (!Runtime || !Character || Character->ForceWingInfo.Info.Grade < 1) return;

    Character->ForceWingInfo.Info.Exp += Exp;
    RTCharacterSyncForceWingLevel(Character);
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO | RUNTIME_CHARACTER_SYNC_FORCEWING;
}

Bool RTCharacterForceWingLevelUp(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 ItemStackCount1,
    UInt16 InventorySlotCount1,
    UInt16* InventorySlotIndex1,
    Int32 ItemStackCount2,
    UInt16 InventorySlotCount2,
    UInt16* InventorySlotIndex2
) {
    if (!Runtime || !Character || Character->ForceWingInfo.Info.Grade < 1) return false;

    RTDataForceWingGradeInfoRef GradeInfoData = RTRuntimeDataForceWingGradeInfoGet(Runtime->Context, Character->ForceWingInfo.Info.Grade);
    if (!GradeInfoData) return false;

    if (Character->ForceWingInfo.Info.Level >= GradeInfoData->MaxLevel) return false;

    RTDataForceWingGradeRef GradeData = RTRuntimeDataForceWingGradeGet(Runtime->Context, Character->ForceWingInfo.Info.Grade);
    if (!GradeData) return false;

    RTDataForceWingGradeLevelRef GradeLevelData = _RTRuntimeDataForceWingGradeLevelGet(GradeData, Character->ForceWingInfo.Info.Level);
    if (!GradeLevelData) return false;

    if ((UInt64)Character->ForceWingInfo.Info.Exp < GradeLevelData->Exp) return false;
    if (ItemStackCount1 < GradeLevelData->RequiredMaterialItemCount) return false;
    if (ItemStackCount2 < GradeLevelData->RequiredExtraMaterialItemCount) return false;

    if (GradeLevelData->RequiredMaterialItemCount > 0) {
        if (!RTInventoryCanConsumeStackableItems(
            Runtime,
            &Character->InventoryInfo,
            GradeInfoData->MaterialItemID,
            GradeLevelData->RequiredMaterialItemCount,
            InventorySlotCount1,
            InventorySlotIndex1
        )) return false;
    }

    if (GradeLevelData->RequiredExtraMaterialItemCount > 0) {
        if (!RTInventoryCanConsumeStackableItems(
            Runtime,
            &Character->InventoryInfo,
            GradeLevelData->ExtraMaterialItemID,
            GradeLevelData->RequiredExtraMaterialItemCount,
            InventorySlotCount2,
            InventorySlotIndex2
        )) return false;
    }

    if (GradeLevelData->RequiredMaterialItemCount > 0) {
        RTInventoryConsumeStackableItems(
            Runtime,
            &Character->InventoryInfo,
            GradeInfoData->MaterialItemID,
            GradeLevelData->RequiredMaterialItemCount,
            InventorySlotCount1,
            InventorySlotIndex1
        );
    }

    if (GradeLevelData->RequiredExtraMaterialItemCount > 0) {
        RTInventoryConsumeStackableItems(
            Runtime,
            &Character->InventoryInfo,
            GradeLevelData->ExtraMaterialItemID,
            GradeLevelData->RequiredExtraMaterialItemCount,
            InventorySlotCount2,
            InventorySlotIndex2
        );
    }

    Character->ForceWingInfo.Info.Exp -= GradeLevelData->Exp;
    Character->ForceWingInfo.Info.Level += 1;

    for (Int32 Index = 0; Index < RUNTIME_CHARACTER_MAX_FORCE_WING_PRESET_PAGE_COUNT; Index++) {
        Character->ForceWingInfo.Info.PresetTrainingPointCount[Index] += RUNTIME_CHARACTER_FORCE_WING_LEVEL_TRAINING_POINT_COUNT;
    }

    RTCharacterSyncForceWingLevel(Character);
    RTCharacterInitializeAttributes(Runtime, Character);
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO | RUNTIME_CHARACTER_SYNC_INVENTORY | RUNTIME_CHARACTER_SYNC_FORCEWING;
    return true;
}

Bool RTCharacterForceWingGradeUp(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt16 InventorySlotCount,
    UInt16* InventorySlotIndex,
    UInt16* ItemStackSize,
    Int32* OutAddedTrainingPoints
) {
    if (!Runtime || !Character || Character->ForceWingInfo.Info.Grade < 1) return false;

    RTDataForceWingGradeInfoRef GradeInfoData = RTRuntimeDataForceWingGradeInfoGet(Runtime->Context, Character->ForceWingInfo.Info.Grade);
    if (!GradeInfoData) return false;

    if (Character->ForceWingInfo.Info.Level < GradeInfoData->MaxLevel) return false;

    RTDataForceWingGradeInfoRef NextGradeInfoData = RTRuntimeDataForceWingGradeInfoGet(Runtime->Context, Character->ForceWingInfo.Info.Grade + 1);
    if (!NextGradeInfoData) return false;

    RTDataForceWingUpgradeRef UpgradeData = RTRuntimeDataForceWingUpgradeGet(Runtime->Context, Character->ForceWingInfo.Info.Grade);
    if (!UpgradeData) return false;

    // Check material requirements
    for (Int32 MatIdx = 0; MatIdx < UpgradeData->ForceWingUpgradeMaterialCount; MatIdx++) {
        RTDataForceWingUpgradeMaterialRef Mat = &UpgradeData->ForceWingUpgradeMaterialList[MatIdx];
        if (Mat->RequiredMaterialItemCount <= 0) continue;

        Int64 Available = 0;
        for (Int32 InvIdx = 0; InvIdx < InventorySlotCount; InvIdx++) {
            RTItemSlotRef Slot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, InventorySlotIndex[InvIdx]);
            if (!Slot) continue;
            Bool Repeated = false; /* slot repetido no pacote conta uma vez so */
            for (Int32 Previous = 0; Previous < InvIdx && !Repeated; Previous++) {
                Repeated = InventorySlotIndex[Previous] == InventorySlotIndex[InvIdx];
            }
            if (Repeated) continue;
            if ((Slot->Item.ID & RUNTIME_ITEM_MASK_INDEX) == (Mat->MaterialItemID & RUNTIME_ITEM_MASK_INDEX)) {
                Available += (Slot->ItemOptions > 0 ? Slot->ItemOptions : 1);
            }
        }
        if (Available < Mat->RequiredMaterialItemCount) return false;
    }

    // Consume materials
    for (Int32 MatIdx = 0; MatIdx < UpgradeData->ForceWingUpgradeMaterialCount; MatIdx++) {
        RTDataForceWingUpgradeMaterialRef Mat = &UpgradeData->ForceWingUpgradeMaterialList[MatIdx];
        if (Mat->RequiredMaterialItemCount <= 0) continue;

        RTInventoryConsumeStackableItems(
            Runtime,
            &Character->InventoryInfo,
            Mat->MaterialItemID,
            Mat->RequiredMaterialItemCount,
            InventorySlotCount,
            InventorySlotIndex
        );
    }

    Character->ForceWingInfo.Info.Grade = (UInt8)NextGradeInfoData->Grade;
    Character->ForceWingInfo.Info.Level = (UInt8)NextGradeInfoData->MinLevel;

    Int32 AddedPoints = NextGradeInfoData->Grade * RUNTIME_CHARACTER_FORCE_WING_GRADE_TRAINING_POINT_COUNT;
    if (OutAddedTrainingPoints) *OutAddedTrainingPoints = AddedPoints;

    for (Int32 Index = 0; Index < RUNTIME_CHARACTER_MAX_FORCE_WING_PRESET_PAGE_COUNT; Index++) {
        Character->ForceWingInfo.Info.PresetTrainingPointCount[Index] += AddedPoints;
    }

    RTForceWingInitializeArrivalSlots(Runtime->Context, &Character->ForceWingInfo.Info);

    RTCharacterSyncForceWingLevel(Character);
    RTCharacterInitializeAttributes(Runtime, Character);
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO | RUNTIME_CHARACTER_SYNC_INVENTORY | RUNTIME_CHARACTER_SYNC_FORCEWING;
    return true;
}

Bool RTCharacterForceWingSetActivePreset(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 PresetPageIndex
) {
    if (!Runtime || !Character || Character->ForceWingInfo.Info.Grade < 1) return false;
    if (PresetPageIndex < 0 || PresetPageIndex >= RUNTIME_CHARACTER_MAX_FORCE_WING_PRESET_PAGE_COUNT) return false;
    if (!Character->ForceWingInfo.Info.PresetEnabled[PresetPageIndex]) return false;

    Character->ForceWingInfo.Info.ActivePresetIndex = (UInt8)PresetPageIndex;
    RTCharacterInitializeAttributes(Runtime, Character);
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_FORCEWING;
    return true;
}

Bool RTCharacterForceWingTrainingIsUnlocked(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 PresetPageIndex,
    Int32 PresetSlotIndex,
    Int32 TrainingSlotIndex
) {
    if (!Runtime || !Character || Character->ForceWingInfo.Info.Grade < 1) return false;
    if (PresetPageIndex < 0 || PresetPageIndex >= RUNTIME_CHARACTER_MAX_FORCE_WING_PRESET_PAGE_COUNT) return false;
    if (!Character->ForceWingInfo.Info.PresetEnabled[PresetPageIndex]) return false;

    RTDataForceWingTrainingGradeRef TrainingGradeData = RTRuntimeDataForceWingTrainingGradeGet(Runtime->Context, PresetSlotIndex);
    if (!TrainingGradeData) return false;

    RTDataForceWingTrainingGradeInfoRef TrainingGradeInfoData = _RTRuntimeDataForceWingTrainingGradeInfoGet(TrainingGradeData, TrainingSlotIndex);
    if (!TrainingGradeInfoData) return false;

    return (
        Character->ForceWingInfo.Info.Grade >= TrainingGradeInfoData->RequiredGrade &&
        (Character->ForceWingInfo.Info.Grade > TrainingGradeInfoData->RequiredGrade || Character->ForceWingInfo.Info.Level >= TrainingGradeInfoData->RequiredLevel)
    );
}

Bool RTCharacterForceWingSetPresetTraining(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 PresetPageIndex,
    Int32 PresetSlotIndex,
    Int32 TrainingSlotIndex
) {
    if (!RTCharacterForceWingTrainingIsUnlocked(Runtime, Character, PresetPageIndex, PresetSlotIndex, TrainingSlotIndex)) return false;

    for (Int32 Index = 0; Index < Character->ForceWingInfo.Info.TrainingSlotCount; Index++) {
        RTForceWingTrainingSlotRef TrainingSlot = &Character->ForceWingInfo.TrainingSlots[Index];
        if (TrainingSlot->PresetPageIndex != PresetPageIndex) continue;
        if (TrainingSlot->SlotIndex != PresetSlotIndex) continue;

        TrainingSlot->TrainingIndex = (UInt8)TrainingSlotIndex;
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_FORCEWING;
        return true;
    }

    if (Character->ForceWingInfo.Info.TrainingSlotCount >= RUNTIME_CHARACTER_MAX_FORCE_WING_PRESET_SLOT_COUNT) return false;

    RTForceWingTrainingSlotRef TrainingSlot = &Character->ForceWingInfo.TrainingSlots[Character->ForceWingInfo.Info.TrainingSlotCount];
    TrainingSlot->PresetPageIndex = (UInt8)PresetPageIndex;
    TrainingSlot->SlotIndex = (UInt8)PresetSlotIndex;
    TrainingSlot->TrainingIndex = (UInt8)TrainingSlotIndex;
    Character->ForceWingInfo.Info.TrainingSlotCount += 1;
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_FORCEWING;
    return true;
}

RTForceWingPresetSlotRef RTCharacterForceWingGetPresetSlot(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 PresetPageIndex,
    Int32 PresetSlotIndex,
    Int32 TrainingSlotIndex
) {
    if (!Character) return NULL;
    for (Int32 Index = 0; Index < Character->ForceWingInfo.Info.PresetSlotCount; Index++) {
        RTForceWingPresetSlotRef PresetSlot = &Character->ForceWingInfo.PresetSlots[Index];
        if (PresetSlot->PresetPageIndex != PresetPageIndex) continue;
        if (PresetSlot->SlotIndex != PresetSlotIndex) continue;
        if (PresetSlot->TrainingIndex != TrainingSlotIndex) continue;
        return PresetSlot;
    }
    return NULL;
}

Int32 RTCharacterForceWingGetSelectedTraining(
    RTCharacterRef Character,
    Int32 PresetPageIndex,
    Int32 PresetSlotIndex
) {
    if (!Character) return 0;
    for (Int32 Index = 0; Index < Character->ForceWingInfo.Info.TrainingSlotCount; Index++) {
        RTForceWingTrainingSlotRef TrainingSlot = &Character->ForceWingInfo.TrainingSlots[Index];
        if (TrainingSlot->PresetPageIndex == PresetPageIndex && TrainingSlot->SlotIndex == PresetSlotIndex) return TrainingSlot->TrainingIndex;
    }
    return 0;
}

/* Reset do treino de uma predefinicao (servico 2569 tipo 35, cliente 0x140240690): o cliente volta todos os treinos da pagina ao nivel 1
   e tira a escolha (0x1401a6914). Devolve os pontos gastos (T_Point dos niveis 2 em diante) e quantos treinos estavam acima do nivel 1. */
Int32 RTCharacterForceWingResetTraining(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 PresetPageIndex,
    Int32* OutRefundedPoints
) {
    if (OutRefundedPoints) *OutRefundedPoints = 0;
    if (!Runtime || !Character || Character->ForceWingInfo.Info.Grade < 1) return -1;
    if (PresetPageIndex < 0 || PresetPageIndex >= RUNTIME_CHARACTER_MAX_FORCE_WING_PRESET_PAGE_COUNT) return -1;
    if (!Character->ForceWingInfo.Info.PresetEnabled[PresetPageIndex]) return -1;

    RTCharacterForceWingInfoRef Wing = &Character->ForceWingInfo;
    Int32 Refunded = 0, Trained = 0, Kept = 0;
    for (Int32 Index = 0; Index < Wing->Info.PresetSlotCount; Index++) {
        RTForceWingPresetSlotRef Slot = &Wing->PresetSlots[Index];
        if (Slot->PresetPageIndex != PresetPageIndex) {
            if (Kept != Index) Wing->PresetSlots[Kept] = *Slot;
            Kept += 1;
            continue;
        }
        RTDataForceWingTrainingAbilityRef AbilityData = RTRuntimeDataForceWingTrainingAbilityGet(Runtime->Context, Slot->SlotIndex);
        RTDataForceWingTrainingAbilityDetailRef DetailData = _RTRuntimeDataForceWingTrainingAbilityDetailGet(AbilityData, Slot->TrainingIndex);
        for (Int32 Level = 2; Level <= Slot->TrainingLevel; Level++) {
            RTDataForceWingTrainingAbilityDetailInfoRef LevelData = _RTRuntimeDataForceWingTrainingAbilityDetailInfoGet(DetailData, Level);
            if (LevelData) Refunded += LevelData->RequiredTrainingPointCount;
        }
        if (Slot->TrainingLevel > 1) Trained += 1;
    }
    memset(&Wing->PresetSlots[Kept], 0, sizeof(struct _RTForceWingPresetSlot) * (Wing->Info.PresetSlotCount - Kept));
    Wing->Info.PresetSlotCount = (UInt16)Kept;

    Kept = 0;
    for (Int32 Index = 0; Index < Wing->Info.TrainingSlotCount; Index++) {
        RTForceWingTrainingSlotRef Slot = &Wing->TrainingSlots[Index];
        if (Slot->PresetPageIndex == PresetPageIndex) {
            if (Slot->TrainingIndex != 0) Trained += 1;
            continue;
        }
        if (Kept != Index) Wing->TrainingSlots[Kept] = *Slot;
        Kept += 1;
    }
    memset(&Wing->TrainingSlots[Kept], 0, sizeof(struct _RTForceWingTrainingSlot) * (Wing->Info.TrainingSlotCount - Kept));
    Wing->Info.TrainingSlotCount = (UInt8)Kept;

    Wing->Info.PresetTrainingPointCount[PresetPageIndex] += Refunded;
    if (OutRefundedPoints) *OutRefundedPoints = Refunded;
    RTCharacterInitializeAttributes(Runtime, Character);
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_FORCEWING;
    return Trained;
}

/* Abrir uma predefinicao nova (servico 2569 tipo 34, cliente 0x140240598). Os pontos de nivel/grau ja somam em todas as paginas. */
Bool RTCharacterForceWingOpenPreset(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 PresetPageIndex
) {
    if (!Runtime || !Character || Character->ForceWingInfo.Info.Grade < 1) return false;
    if (PresetPageIndex < 0 || PresetPageIndex >= RUNTIME_CHARACTER_MAX_FORCE_WING_PRESET_PAGE_COUNT) return false;
    if (Character->ForceWingInfo.Info.PresetEnabled[PresetPageIndex]) return false;

    Character->ForceWingInfo.Info.PresetEnabled[PresetPageIndex] = 1;
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_FORCEWING;
    return true;
}

Bool RTCharacterForceWingAddTrainingLevel(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 PresetPageIndex,
    Int32 PresetSlotIndex,
    Int32 TrainingSlotIndex,
    Int32 AddedTrainingLevelCount,
    UInt8* TargetTrainingLevel
) {
    if (AddedTrainingLevelCount < 1 || AddedTrainingLevelCount > 32) return false;
    if (!RTCharacterForceWingTrainingIsUnlocked(Runtime, Character, PresetPageIndex, PresetSlotIndex, TrainingSlotIndex)) return false;

    RTDataForceWingTrainingAbilityRef TrainingAbilityData = RTRuntimeDataForceWingTrainingAbilityGet(Runtime->Context, PresetSlotIndex);
    if (!TrainingAbilityData) return false;

    RTDataForceWingTrainingAbilityDetailRef TrainingAbilityDetailData = _RTRuntimeDataForceWingTrainingAbilityDetailGet(TrainingAbilityData, TrainingSlotIndex);
    if (!TrainingAbilityDetailData) return false;

    RTForceWingPresetSlotRef PresetSlot = RTCharacterForceWingGetPresetSlot(Runtime, Character, PresetPageIndex, PresetSlotIndex, TrainingSlotIndex);

    Int32 RequiredPoints = 0;
    Int32 CurrentLevel = (PresetSlot) ? PresetSlot->TrainingLevel : 1;
    *TargetTrainingLevel = (UInt8)(CurrentLevel + AddedTrainingLevelCount);

    for (Int32 Level = CurrentLevel + 1; Level <= *TargetTrainingLevel; Level++) {
        RTDataForceWingTrainingAbilityDetailInfoRef LevelData = _RTRuntimeDataForceWingTrainingAbilityDetailInfoGet(TrainingAbilityDetailData, Level);
        if (!LevelData) return false;
        RequiredPoints += LevelData->RequiredTrainingPointCount;
    }

    if (Character->ForceWingInfo.Info.PresetTrainingPointCount[PresetPageIndex] < RequiredPoints) return false;

    if (!PresetSlot) {
        if (Character->ForceWingInfo.Info.PresetSlotCount >= RUNTIME_CHARACTER_MAX_FORCE_WING_PRESET_SLOT_COUNT) return false;
        PresetSlot = &Character->ForceWingInfo.PresetSlots[Character->ForceWingInfo.Info.PresetSlotCount];
        PresetSlot->PresetPageIndex = (UInt8)PresetPageIndex;
        PresetSlot->SlotIndex = (UInt8)PresetSlotIndex;
        PresetSlot->TrainingIndex = (UInt8)TrainingSlotIndex;
        Character->ForceWingInfo.Info.PresetSlotCount += 1;
    }

    PresetSlot->TrainingLevel = *TargetTrainingLevel;
    Character->ForceWingInfo.Info.PresetTrainingPointCount[PresetPageIndex] -= RequiredPoints;
    RTCharacterInitializeAttributes(Runtime, Character);
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_FORCEWING;
    return true;
}

Bool RTCharacterForceWingRollArrivalSkill(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt8 SkillSlotIndex,
    UInt16 InventorySlotCount,
    UInt16* InventorySlotIndex
) {
    if (!Runtime || !Character || SkillSlotIndex >= RUNTIME_CHARACTER_MAX_FORCE_WING_ARRIVAL_SKILL_COUNT ||
        !InventorySlotIndex || InventorySlotCount > RUNTIME_INVENTORY_TOTAL_SIZE) return false;

    RTForceWingInfoRef Info = &Character->ForceWingInfo.Info;
    RTDataForceWingSkillRef SkillData = _RTRuntimeDataForceWingSkillGetBySlotIndex(Runtime->Context, SkillSlotIndex);
    if (!SkillData || SkillData->Grade < 1 || Info->Grade < SkillData->Grade) return false;

    Bool Seen[RUNTIME_INVENTORY_TOTAL_SIZE] = { 0 };
    for (Int32 Index = 0; Index < InventorySlotCount; Index++) {
        UInt16 InventoryIndex = InventorySlotIndex[Index];
        if (InventoryIndex >= RUNTIME_INVENTORY_TOTAL_SIZE || Seen[InventoryIndex]) return false;
        Seen[InventoryIndex] = true;
    }

    if (!RTInventoryCanConsumeStackableItems(
        Runtime,
        &Character->InventoryInfo,
        SkillData->MaterialItemID,
        SkillData->MaterialItemCount,
        InventorySlotCount,
        InventorySlotIndex
    )) return false;

    Int32 ForceCodeGroups[RUNTIME_CHARACTER_MAX_FORCE_WING_ARRIVAL_STATS_COUNT] = {
        SkillData->ForceCodeGroup1,
        SkillData->ForceCodeGroup2,
    };
    struct _RTForceWingArrivalSkillSlot RolledSlot = { .SlotIndex = SkillSlotIndex };
    for (Int32 GroupIndex = 0; GroupIndex < RUNTIME_CHARACTER_MAX_FORCE_WING_ARRIVAL_STATS_COUNT; GroupIndex++) {
        RTDataForceWingSkillGroupRef Group = RTRuntimeDataForceWingSkillGroupGet(Runtime->Context, ForceCodeGroups[GroupIndex]);
        if (!Group) return false;

        Int32 Draw = rand() % RUNTIME_CHARACTER_MAX_FORCE_WING_ARRIVAL_STATS_RATE;
        Bool Found = false;
        for (Int32 DetailIndex = 0; DetailIndex < Group->ForceWingSkillGroupDetailCount && !Found; DetailIndex++) {
            RTDataForceWingSkillGroupDetailRef Detail = &Group->ForceWingSkillGroupDetailList[DetailIndex];
            for (Int32 OptionIndex = 0; OptionIndex < Detail->ForceWingSkillGroupDetailOptionCount; OptionIndex++) {
                RTDataForceWingSkillGroupDetailOptionRef Option = &Detail->ForceWingSkillGroupDetailOptionList[OptionIndex];
                if (Draw < Option->Rate) {
                    RolledSlot.ForceEffectIndex[GroupIndex] = Detail->ForceEffectIndex;
                    RolledSlot.ForceEffectGrade[GroupIndex] = (UInt8)Option->ForceEffectGrade;
                    Found = true;
                    break;
                }
                Draw -= Option->Rate;
            }
        }
        if (!Found) return false;
    }

    RTForceWingInitializeArrivalSlots(Runtime->Context, Info);
    RTForceWingArrivalSkillSlotRef Slot = &Info->ArrivalSkillSlots[SkillSlotIndex];
    Info->ArrivalSkillRestoreSlot = *Slot;
    *Slot = RolledSlot;

    RTInventoryConsumeStackableItems(
        Runtime,
        &Character->InventoryInfo,
        SkillData->MaterialItemID,
        SkillData->MaterialItemCount,
        InventorySlotCount,
        InventorySlotIndex
    );
    RTCharacterInitializeAttributes(Runtime, Character);
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_FORCEWING | RUNTIME_CHARACTER_SYNC_INVENTORY;
    return true;
}

/* 2966: confirma o sorteio. O cliente EP42 (receptor 0x14023f044) so descarta o backup (0x1401a686c) e fica com os atributos novos;
   antes o servidor copiava o backup de volta e o personagem perdia o sorteio sem a janela mostrar. */
Bool RTCharacterForceWingChangeArrivalSkill(
    RTRuntimeRef Runtime,
    RTCharacterRef Character
) {
    if (!Runtime || !Character || Character->ForceWingInfo.Info.Grade < 1) return false;

    RTForceWingArrivalSkillSlotRef RestoreSkillSlot = &Character->ForceWingInfo.Info.ArrivalSkillRestoreSlot;
    memset(RestoreSkillSlot, 0, sizeof(struct _RTForceWingArrivalSkillSlot));
    RestoreSkillSlot->SlotIndex = FORCE_WING_ARRIVAL_RESTORE_EMPTY;
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_FORCEWING;
    return true;
}

/* Servico 2569 tipo 33 (10 Gems, emissor 0x1402401f0): volta os atributos de antes do ultimo sorteio. O cliente aplica sozinho o backup
   que guardou no 2965 (0x1401acc74 -> 0x1401ace74), o servidor faz o mesmo com o ArrivalSkillRestoreSlot. */
Bool RTCharacterForceWingRestoreArrivalSkill(
    RTRuntimeRef Runtime,
    RTCharacterRef Character
) {
    if (!Runtime || !Character || Character->ForceWingInfo.Info.Grade < 1) return false;

    RTForceWingArrivalSkillSlotRef RestoreSkillSlot = &Character->ForceWingInfo.Info.ArrivalSkillRestoreSlot;
    if (RestoreSkillSlot->SlotIndex == FORCE_WING_ARRIVAL_RESTORE_EMPTY) return false;

    for (Int32 Index = 0; Index < RUNTIME_CHARACTER_MAX_FORCE_WING_ARRIVAL_SKILL_COUNT; Index++) {
        RTForceWingArrivalSkillSlotRef ArrivalSkillSlot = &Character->ForceWingInfo.Info.ArrivalSkillSlots[Index];
        if (ArrivalSkillSlot->SlotIndex != RestoreSkillSlot->SlotIndex) continue;

        memcpy(ArrivalSkillSlot, RestoreSkillSlot, sizeof(struct _RTForceWingArrivalSkillSlot));
        memset(RestoreSkillSlot, 0, sizeof(struct _RTForceWingArrivalSkillSlot));
        RestoreSkillSlot->SlotIndex = FORCE_WING_ARRIVAL_RESTORE_EMPTY;
        RTCharacterInitializeAttributes(Runtime, Character);
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_FORCEWING;
        return true;
    }
    return false;
}

Void RTCharacterApplyForceWingAttributes(
    RTRuntimeRef Runtime,
    RTCharacterRef Character
) {
    if (!Runtime || !Runtime->Context || !Character) return;
    if (Character->ForceWingInfo.Info.Grade < 1) return;

    // 1. Base passive attributes from Wing Grade & Level
    Int32 ForceValue = MAX(0, Character->ForceWingInfo.Info.Grade - 1) * 100 + Character->ForceWingInfo.Info.Level;
    Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] += ForceValue;
    Character->Attributes.Values[RUNTIME_ATTRIBUTE_ATTACK] += ForceValue;
    Character->Attributes.Values[RUNTIME_ATTRIBUTE_MAGIC_ATTACK] += ForceValue;
    Character->Attributes.Values[RUNTIME_ATTRIBUTE_DEFENSE] += ForceValue;

    // 2. Treino da predefinicao ativa: os 12 slots (ForceWing.enc Training_Ability, 0-11) contam assim que liberados pelo grau/nivel
    // (Training_Grade). Sem escolha gravada vale o treino 0; sem nivel gravado vale o nivel 1, que custa 0 pontos (janela "Efeito de
    // Treinamento" do cliente lista os 12 no nivel 1 numa asa sem treino). Antes so os slots ja evoluidos entravam.
    UInt8 ActivePage = Character->ForceWingInfo.Info.ActivePresetIndex;
    for (Int32 SlotIndex = 0; SlotIndex < RUNTIME_CHARACTER_MAX_FORCE_WING_PRESET_PAGE_SIZE; SlotIndex++) {
        Int32 TrainingIndex = RTCharacterForceWingGetSelectedTraining(Character, ActivePage, SlotIndex);
        if (!RTCharacterForceWingTrainingIsUnlocked(Runtime, Character, ActivePage, SlotIndex, TrainingIndex)) continue;

        RTForceWingPresetSlotRef Slot = RTCharacterForceWingGetPresetSlot(Runtime, Character, ActivePage, SlotIndex, TrainingIndex);
        Int32 TrainingLevel = (Slot && Slot->TrainingLevel > 0) ? Slot->TrainingLevel : 1;

        RTDataForceWingTrainingAbilityRef AbilityData = RTRuntimeDataForceWingTrainingAbilityGet(Runtime->Context, SlotIndex);
        if (!AbilityData) continue;

        RTDataForceWingTrainingAbilityDetailRef DetailData = _RTRuntimeDataForceWingTrainingAbilityDetailGet(AbilityData, TrainingIndex);
        if (!DetailData) continue;

        RTDataForceWingTrainingAbilityDetailInfoRef InfoData = _RTRuntimeDataForceWingTrainingAbilityDetailInfoGet(DetailData, TrainingLevel);
        if (!InfoData) continue;

        if (InfoData->ForceEffectIndex == 1) {
            Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] += InfoData->ForceEffectValue;
        } else if (InfoData->ForceEffectIndex == 2) {
            Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_MAX] += InfoData->ForceEffectValue;
        } else {
            RTApplyForceEffect(Character->Attributes.Values, InfoData->ForceEffectIndex, InfoData->ForceEffectValue);
        }
    }

    // 3. Arrival Skill stats: so enquanto o buff da Descida: Retribuicao (698) estiver ativo (30 s; o 704 oficial da captura
    //    20261121-115808 leva esses atributos). Antes entravam sempre, sem usar a tecnica.
    if (!RTBuffListHas(&Character->BuffList, RUNTIME_FORCE_WING_ARRIVAL_SKILL_ID)) return;
    for (Int32 i = 0; i < RUNTIME_CHARACTER_MAX_FORCE_WING_ARRIVAL_SKILL_COUNT; i++) {
        RTForceWingArrivalSkillSlotRef SkillSlot = &Character->ForceWingInfo.Info.ArrivalSkillSlots[i];
        for (Int32 g = 0; g < RUNTIME_CHARACTER_MAX_FORCE_WING_ARRIVAL_STATS_COUNT; g++) {
            UInt32 EffectCode = SkillSlot->ForceEffectIndex[g];
            UInt8 Grade = SkillSlot->ForceEffectGrade[g];
            if (!EffectCode || !Grade) continue;

            // Find value from skill group options
            for (Int32 GrpIdx = 0; GrpIdx < Runtime->Context->ForceWingSkillGroupCount; GrpIdx++) {
                RTDataForceWingSkillGroupRef Grp = &Runtime->Context->ForceWingSkillGroupList[GrpIdx];
                for (Int32 d = 0; d < Grp->ForceWingSkillGroupDetailCount; d++) {
                    RTDataForceWingSkillGroupDetailRef Det = &Grp->ForceWingSkillGroupDetailList[d];
                    if (Det->ForceEffectIndex != (Int32)EffectCode) continue;

                    for (Int32 opt = 0; opt < Det->ForceWingSkillGroupDetailOptionCount; opt++) {
                        RTDataForceWingSkillGroupDetailOptionRef Opt = &Det->ForceWingSkillGroupDetailOptionList[opt];
                        if (Opt->ForceEffectGrade == Grade) {
                            if (EffectCode == 1) {
                                Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] += Opt->Value;
                            } else if (EffectCode == 2) {
                                Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_MAX] += Opt->Value;
                            } else {
                                RTApplyForceEffect(Character->Attributes.Values, EffectCode, Opt->Value);
                            }
                            break;
                        }
                    }
                }
            }
        }
    }
}
