#pragma once

#include "Base.h"

EXTERN_C_BEGIN

#define RUNTIME_CHARACTER_MAX_FORCE_WING_RANK                   6
#define RUNTIME_CHARACTER_MAX_FORCE_WING_ARRIVAL_STATS_COUNT    2
#define RUNTIME_CHARACTER_MAX_FORCE_WING_ARRIVAL_STATS_RATE     1000000
#define RUNTIME_CHARACTER_MAX_FORCE_WING_ARRIVAL_SKILL_COUNT    6
#define RUNTIME_CHARACTER_MAX_FORCE_WING_PRESET_PAGE_COUNT      5
#define RUNTIME_CHARACTER_MAX_FORCE_WING_PRESET_PAGE_SIZE       12
#define RUNTIME_CHARACTER_MAX_FORCE_WING_PRESET_TRAINING_COUNT  6
#define RUNTIME_CHARACTER_MAX_FORCE_WING_PRESET_SLOT_COUNT      (RUNTIME_CHARACTER_MAX_FORCE_WING_PRESET_PAGE_COUNT * RUNTIME_CHARACTER_MAX_FORCE_WING_PRESET_PAGE_SIZE * RUNTIME_CHARACTER_MAX_FORCE_WING_PRESET_TRAINING_COUNT)
#define RUNTIME_CHARACTER_FORCE_WING_LEVEL_TRAINING_POINT_COUNT 2
#define RUNTIME_CHARACTER_FORCE_WING_GRADE_TRAINING_POINT_COUNT 10

#pragma pack(push, 1)

/* Tecnica de Chegada (skill 698 "Descida: Retribuicao", espaco 115): os atributos sorteados das ArrivalSkillSlots so valem com o buff */
#define RUNTIME_FORCE_WING_ARRIVAL_SKILL_ID 698

struct _RTForceWingArrivalSkillSlot {
    UInt8 SlotIndex;
    UInt32 ForceEffectIndex[RUNTIME_CHARACTER_MAX_FORCE_WING_ARRIVAL_STATS_COUNT];
    UInt8 ForceEffectGrade[RUNTIME_CHARACTER_MAX_FORCE_WING_ARRIVAL_STATS_COUNT];
};
typedef struct _RTForceWingArrivalSkillSlot* RTForceWingArrivalSkillSlotRef;

struct _RTForceWingPresetSlot {
    UInt8 PresetPageIndex;
    UInt8 SlotIndex;
    UInt8 TrainingIndex;
    UInt8 TrainingLevel;
};
typedef struct _RTForceWingPresetSlot* RTForceWingPresetSlotRef;

struct _RTForceWingTrainingSlot {
    UInt8 PresetPageIndex;
    UInt8 SlotIndex;
    UInt8 TrainingIndex;
};
typedef struct _RTForceWingTrainingSlot* RTForceWingTrainingSlotRef;

struct _RTForceWingInfo {
    UInt8 Grade;
    UInt8 Level;
    Int64 Exp;
    Int32 RegisteredMaterialCount[2];
    UInt8 ActivePresetIndex;
    UInt8 PresetEnabled[RUNTIME_CHARACTER_MAX_FORCE_WING_PRESET_PAGE_COUNT];
    Int32 PresetTrainingPointCount[RUNTIME_CHARACTER_MAX_FORCE_WING_PRESET_PAGE_COUNT];
    UInt16 PresetSlotCount;
    UInt8 TrainingSlotCount;
    struct _RTForceWingArrivalSkillSlot ArrivalSkillSlots[RUNTIME_CHARACTER_MAX_FORCE_WING_ARRIVAL_SKILL_COUNT];
    struct _RTForceWingArrivalSkillSlot ArrivalSkillRestoreSlot;
    UInt8 TrainingUnlockFlags[RUNTIME_CHARACTER_MAX_FORCE_WING_PRESET_PAGE_SIZE];
};
typedef struct _RTForceWingInfo* RTForceWingInfoRef;

struct _RTCharacterForceWingInfo {
    struct _RTForceWingInfo Info;
    struct _RTForceWingPresetSlot PresetSlots[RUNTIME_CHARACTER_MAX_FORCE_WING_PRESET_SLOT_COUNT];
    struct _RTForceWingTrainingSlot TrainingSlots[RUNTIME_CHARACTER_MAX_FORCE_WING_PRESET_SLOT_COUNT];
};
typedef struct _RTCharacterForceWingInfo* RTCharacterForceWingInfoRef;

#pragma pack(pop)

Bool RTForceWingInitializeArrivalSlots(
    RTRuntimeDataContextRef Context,
    RTForceWingInfoRef Info
);

Void RTCharacterSyncForceWingLevel(
    RTCharacterRef Character
);

Bool RTCharacterEnableForceWing(
    RTRuntimeRef Runtime,
    RTCharacterRef Character
);

Void RTCharacterAddWingExp(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt64 Exp
);

Bool RTCharacterForceWingLevelUp(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 ItemStackCount1,
    UInt16 InventorySlotCount1,
    UInt16* InventorySlotIndex1,
    Int32 ItemStackCount2,
    UInt16 InventorySlotCount2,
    UInt16* InventorySlotIndex2
);

Bool RTCharacterForceWingGradeUp(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt16 InventorySlotCount,
    UInt16* InventorySlotIndex,
    UInt16* ItemStackSize,
    Int32* OutAddedTrainingPoints
);

Int32 RTCharacterForceWingGetSelectedTraining(
    RTCharacterRef Character,
    Int32 PresetPageIndex,
    Int32 PresetSlotIndex
);

Int32 RTCharacterForceWingResetTraining(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 PresetPageIndex,
    Int32* OutRefundedPoints
);

Bool RTCharacterForceWingRestoreArrivalSkill(
    RTRuntimeRef Runtime,
    RTCharacterRef Character
);

Bool RTCharacterForceWingOpenPreset(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 PresetPageIndex
);

Bool RTCharacterForceWingSetActivePreset(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 PresetPageIndex
);

Bool RTCharacterForceWingTrainingIsUnlocked(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 PresetPageIndex,
    Int32 PresetSlotIndex,
    Int32 TrainingSlotIndex
);

Bool RTCharacterForceWingSetPresetTraining(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 PresetPageIndex,
    Int32 PresetSlotIndex,
    Int32 TrainingSlotIndex
);

RTForceWingPresetSlotRef RTCharacterForceWingGetPresetSlot(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 PresetPageIndex,
    Int32 PresetSlotIndex,
    Int32 TrainingSlotIndex
);

Bool RTCharacterForceWingAddTrainingLevel(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 PresetPageIndex,
    Int32 PresetSlotIndex,
    Int32 TrainingSlotIndex,
    Int32 AddedTrainingLevelCount,
    UInt8* TargetTrainingLevel
);

Bool RTCharacterForceWingRollArrivalSkill(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt8 SkillSlotIndex,
    UInt16 InventorySlotCount,
    UInt16* InventorySlotIndex
);

Bool RTCharacterForceWingChangeArrivalSkill(
    RTRuntimeRef Runtime,
    RTCharacterRef Character
);

Void RTCharacterApplyForceWingAttributes(
    RTRuntimeRef Runtime,
    RTCharacterRef Character
);

EXTERN_C_END
