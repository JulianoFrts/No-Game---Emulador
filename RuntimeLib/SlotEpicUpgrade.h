#pragma once

#include "Base.h"
#include "Item.h"

EXTERN_C_BEGIN

Int64 RTGetInventoryItemCount(
    RTItemDataRef ItemData,
    RTItemSlotRef Slot
);

Bool RTConsumeInventoryItemCount(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt16 SlotIndex,
    Int64 Count
);

Int32 RTNormalizeForceCoreItemType(
    Int32 ItemType
);

const char* RTForceCoreOptionFamilyName(
    Int32 ItemType,
    Int32 Grade
);

UInt8 RTForceCoreFindOptionIndex(
    Int32 ItemType,
    Int32 Grade,
    Int32 ForceCodeID,
    Bool AllowAlias
);

Bool RTSlotExtendApply(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt16 ExtenderSlotIndex,
    UInt16 TargetSlotIndex,
    Int32* Seed,
    Bool* OutConsumed
);

/* Amplificador Epico (tipo 136): sobe o nivel da opcao epica de arma/armadura +15 ou mais (Enchant.enc <EpicBoost>) */
Bool RTEpicBoosterApply(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt16 BoosterSlotIndex,
    UInt16 TargetSlotIndex,
    Int32* Seed,
    Bool* OutConsumed
);

Bool RTEpicConverterApply(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt16 ConverterSlotIndex,
    UInt16 TargetSlotIndex,
    Int32* Seed,
    Bool* OutConsumed
);

EXTERN_C_END
