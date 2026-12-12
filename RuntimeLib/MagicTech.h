#pragma once

#include "Base.h"
#include "Item.h"

EXTERN_C_BEGIN

enum {
    RUNTIME_MAGICTECH_ITEM_TYPE = 192,
    RUNTIME_MAGICTECH_MAX_TUNING_COUNT = 7,
    RUNTIME_MAGICTECH_UNIQUE_SLOTS = 3,
    RUNTIME_MAGICTECH_ASSEMBLE_SLOTS = 2,
};

Int32 RTMagicTechGetGrade(
    UInt32 ItemID,
    Int32 ItemType,
    Int32 Grade
);

Int32 RTMagicTechAssemble(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt16 InventorySlotIndex,
    UInt8 AssembleSlotIndex,
    Int32* Seed,
    UInt8* OutOptID
);

Int32 RTMagicTechUpgrade(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt16 InventorySlotIndex,
    UInt8 IsUnique,
    UInt8 PartSlotIndex,
    Int32* Seed
);

Int32 RTMagicTechTuning(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt16 InventorySlotIndex,
    UInt8 AssembleSlotIndex,
    const UInt16* MaterialSlots,
    UInt32 MaterialCount,
    Int32* Seed,
    UInt8* OutOptID
);

Int32 RTMagicTechTuningConfirm(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt16 InventorySlotIndex,
    UInt8 AssembleSlotIndex,
    UInt8 Apply
);

Bool RTMagicTechResetTuningCount(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt16 InventorySlotIndex,
    UInt16 AssembleSlotIndex
);

Int32 RTMagicTechGetItemEffects(
    UInt32 ItemID,
    Int32 ItemType,
    Int32 Grade,
    UInt64 ItemOptions,
    Int32* OutCodes,
    Int32* OutValues,
    Int32 Capacity
);

EXTERN_C_END
