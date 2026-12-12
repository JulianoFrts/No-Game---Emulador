#include "Runtime.h"
#include "Inventory.h"
#include "Upgrade.h"

#define UPGRADE_MAX_SAFEGUARD_SLOTS 32

static Bool UpgradeSlotListContains(const UInt16* Slots, Int32 Count, UInt16 SlotIndex) {
    for (Int32 Index = 0; Index < Count; Index++) {
        if (Slots[Index] == SlotIndex) return true;
    }
    return false;
}

static Int64 UpgradeSlotUnitCount(RTItemDataRef Data, RTItemSlotRef Slot) {
    if (!Data || !Slot) return 0;
    if (Data->MaxStackSize > 1) {
        return Slot->ItemOptions > 0 ? (Int64)Slot->ItemOptions : 1;
    }
    return 1;
}

static UInt32 UpgradeGetLastCoreSlotRemaining(
    RTRuntimeRef Runtime,
    RTCharacterInventoryInfoRef Inventory,
    const UInt16* CoreSlots,
    Int32 CoreSlotCount
) {
    if (!CoreSlots || CoreSlotCount <= 0) return 0;
    RTItemSlotRef Slot = RTInventoryGetSlot(Runtime, Inventory, CoreSlots[CoreSlotCount - 1]);
    if (!Slot) return 0;
    RTItemDataRef Data = RTRuntimeGetItemDataByIndex(Runtime, Slot->Item.ID);
    if (!Data) return 0;
    Int64 Units = UpgradeSlotUnitCount(Data, Slot);
    if (Units <= 0) return 0;
    if (Units > (Int64)UINT32_MAX) return UINT32_MAX;
    return (UInt32)Units;
}

static Void UpgradeConsumeSlots(
    RTRuntimeRef Runtime,
    RTCharacterInventoryInfoRef Inventory,
    const UInt16* Slots,
    Int32 Count,
    Int64 NeedUnits
) {
    Int64 Remaining = NeedUnits;
    for (Int32 Index = 0; Index < Count && Remaining > 0; Index++) {
        if (UpgradeSlotListContains(Slots, Index, Slots[Index])) continue;
        RTItemSlotRef Slot = RTInventoryGetSlot(Runtime, Inventory, Slots[Index]);
        if (!Slot) continue;
        RTItemDataRef Data = RTRuntimeGetItemDataByIndex(Runtime, Slot->Item.ID);
        if (!Data) continue;

        Int64 Units = UpgradeSlotUnitCount(Data, Slot);
        Int64 Consume = MIN(Remaining, Units);
        if (Data->MaxStackSize <= 1 || Units - Consume < 1) {
            RTInventoryClearSlot(Runtime, Inventory, Slot->SlotIndex);
        } else {
            Slot->ItemOptions = (UInt64)(Units - Consume);
        }
        Remaining -= Consume;
    }
}

static Bool UpgradeItemFitsGradeRange(RTItemDataRef MaterialData, RTItemDataRef TargetData) {
    if (!MaterialData || !TargetData) return false;
    Int32 MinGrade = MaterialData->Grade;
    Int32 MaxGrade = MaterialData->EnchantCodeLink > 0 ? (Int32)MaterialData->EnchantCodeLink : MinGrade;
    return TargetData->Grade >= MinGrade && TargetData->Grade <= MaxGrade;
}

static Int32 UpgradeResolveCoreKind(RTItemDataRef CoreData) {
    if (!CoreData) return RUNTIME_UPGRADE_CORE_KIND_NONE;
    switch (CoreData->ItemType) {
    case RUNTIME_ITEM_TYPE_UPGRADE_CORE:
        if (CoreData->Options[0] == 0) return RUNTIME_UPGRADE_CORE_KIND_NORMAL;
        if (CoreData->Options[0] == 1) return RUNTIME_UPGRADE_CORE_KIND_PERFECT;
        return RUNTIME_UPGRADE_CORE_KIND_NONE;
    case RUNTIME_ITEM_TYPE_UPGRADE_CORE_SET:
        return RUNTIME_UPGRADE_CORE_KIND_NORMAL;
    case RUNTIME_ITEM_TYPE_CORE_ENHANCER:
        if (CoreData->Options[0] == 1) return RUNTIME_UPGRADE_CORE_KIND_ENHANCED;
        if (CoreData->Options[0] == 2) return RUNTIME_UPGRADE_CORE_KIND_SUPERIOR;
        return RUNTIME_UPGRADE_CORE_KIND_NONE;
    default:
        return RUNTIME_UPGRADE_CORE_KIND_NONE;
    }
}

static UInt32 UpgradePickFailureBit(UInt32 ResultMask, Int32* Seed) {
    static const UInt32 kFailBits[] = {
        RUNTIME_UPGRADE_OUTCOME_BIT_KEEP,
        RUNTIME_UPGRADE_OUTCOME_BIT_DOWN_1,
        RUNTIME_UPGRADE_OUTCOME_BIT_DOWN_2,
        RUNTIME_UPGRADE_OUTCOME_BIT_DOWN_3,
        RUNTIME_UPGRADE_OUTCOME_BIT_DESTROY,
    };
    UInt32 Choices[sizeof(kFailBits) / sizeof(kFailBits[0])] = { 0 };
    Int32 ChoiceCount = 0;
    for (Int32 Index = 0; Index < (Int32)(sizeof(kFailBits) / sizeof(kFailBits[0])); Index++) {
        if (ResultMask & kFailBits[Index]) {
            Choices[ChoiceCount++] = kFailBits[Index];
        }
    }
    if (ChoiceCount <= 0) return RUNTIME_UPGRADE_OUTCOME_BIT_KEEP;
    if (ChoiceCount == 1) return Choices[0];
    return Choices[RandomRange(Seed, 0, ChoiceCount - 1)];
}

/**
 * Returns the EP42 Upgrade Point success-rate bonus in per-mille (0..1000).
 * Matches client formulas in sub_140360580 / sub_14035F990.
 */
Int32 RTUpgradePointGetBonusPerMille(
    Int32 CoreKind,
    Int32 UpgradePoint
) {
    if (UpgradePoint <= 0) return 0;
    Int64 Pt = (Int64)UpgradePoint;
    Int64 Bonus = 0;

    switch (CoreKind) {
    case RUNTIME_UPGRADE_CORE_KIND_NORMAL:
        Bonus = (300LL * Pt) / (Pt + 3000LL);
        break;
    case RUNTIME_UPGRADE_CORE_KIND_ENHANCED:
        Bonus = (100LL * Pt) / (Pt + 3000LL);
        break;
    case RUNTIME_UPGRADE_CORE_KIND_SUPERIOR:
        Bonus = (200LL * Pt) / (Pt + 2000LL);
        break;
    default:
        return 0;
    }

    return (Int32)MAX(0LL, MIN(1000LL, Bonus));
}

static Bool UpgradeResolveNormalParameters(
    const struct _RTUpgradeEnchantLevelEntry* LevelEntry,
    Bool IsToken,
    Int32 CoreKind,
    Int32* OutCoreNeed,
    Int32* OutBufferNeed,
    UInt32* OutResultMask,
    Int32* OutRate1,
    Int32* OutRate2
) {
    *OutCoreNeed = 0;
    *OutBufferNeed = 0;
    *OutResultMask = 0;
    *OutRate1 = 0;
    *OutRate2 = 0;

    switch (CoreKind) {
    case RUNTIME_UPGRADE_CORE_KIND_PERFECT:
        if (IsToken || LevelEntry->PerfectCoreNeed <= 0) return false;
        *OutCoreNeed = LevelEntry->PerfectCoreNeed;
        *OutRate1 = 1000;
        *OutResultMask = RUNTIME_UPGRADE_OUTCOME_BIT_UPGRADE_1;
        return true;

    case RUNTIME_UPGRADE_CORE_KIND_NORMAL:
        *OutCoreNeed = IsToken ? LevelEntry->TokenUpgradeNeed : LevelEntry->UpgradeCoreNeed;
        *OutBufferNeed = LevelEntry->UpgradeBufferNeed;
        *OutResultMask = LevelEntry->UpgradeResultMask;
        *OutRate1 = IsToken ? LevelEntry->TokenLevel1UpRate : LevelEntry->Level1UpRate;
        *OutRate2 = IsToken ? LevelEntry->TokenLevel2UpRate : LevelEntry->Level2UpRate;
        return *OutCoreNeed > 0 && *OutResultMask != 0;

    case RUNTIME_UPGRADE_CORE_KIND_ENHANCED:
        *OutCoreNeed = IsToken ? LevelEntry->TokenEnhancedNeed : LevelEntry->EnhancedCoreNeed;
        *OutBufferNeed = LevelEntry->EnhancedBufferNeed;
        *OutResultMask = LevelEntry->EnhancedResultMask;
        *OutRate1 = IsToken ? LevelEntry->TokenEnhancedLevel1UpRate : LevelEntry->EnhancedLevel1UpRate;
        *OutRate2 = IsToken ? LevelEntry->TokenEnhancedLevel2UpRate : LevelEntry->EnhancedLevel2UpRate;
        return *OutCoreNeed > 0 && *OutResultMask != 0;

    case RUNTIME_UPGRADE_CORE_KIND_SUPERIOR:
        *OutCoreNeed = IsToken ? LevelEntry->TokenSuperiorNeed : LevelEntry->SuperiorCoreNeed;
        *OutBufferNeed = LevelEntry->SuperiorBufferNeed;
        *OutResultMask = LevelEntry->SuperiorResultMask;
        *OutRate1 = IsToken ? LevelEntry->TokenSuperiorLevel1UpRate : LevelEntry->SuperiorLevel1UpRate;
        *OutRate2 = IsToken ? LevelEntry->TokenSuperiorLevel2UpRate : LevelEntry->SuperiorLevel2UpRate;
        return *OutCoreNeed > 0 && *OutResultMask != 0;

    default:
        return false;
    }
}

/**
 * Executes an EP42 Tab 1 Normal/Enhanced/Superior/Perfect item upgrade (951).
 */
UInt8 RTUpgradeInventoryItemLevelEP42(
    RTRuntimeRef Runtime,
    RTCharacterInventoryInfoRef Inventory,
    UInt16 TargetSlotIndex,
    UInt8 CoreSlotCount,
    const UInt16* CoreSlotIndices,
    UInt16 SafeguardSlotCount,
    const UInt16* SafeguardSlotIndices,
    Int32* UpgradePoint,
    Int32* OutFailPointsAdded,
    Int32* Seed,
    RTItemSlotRef OutItem,
    UInt32* OutRemainingLastCoreSlotCount,
    UInt8* OutConsumedSafeguardCount
) {
    if (OutFailPointsAdded) *OutFailPointsAdded = 0;
    if (OutRemainingLastCoreSlotCount) *OutRemainingLastCoreSlotCount = 0;
    if (OutConsumedSafeguardCount) *OutConsumedSafeguardCount = 0;
    if (OutItem) memset(OutItem, 0, sizeof(*OutItem));
    if (!Runtime || !Inventory || !UpgradePoint || !Seed || !OutItem) return RUNTIME_UPGRADE_RESULT_ERROR;
    if (!Runtime->UpgradeEnchantTable.Loaded) return RUNTIME_UPGRADE_RESULT_ERROR;
    if (CoreSlotCount == 0 || CoreSlotCount > 120 || !CoreSlotIndices) return RUNTIME_UPGRADE_RESULT_ERROR;
    if (SafeguardSlotCount > UPGRADE_MAX_SAFEGUARD_SLOTS) return RUNTIME_UPGRADE_RESULT_ERROR;
    if (SafeguardSlotCount > 0 && !SafeguardSlotIndices) return RUNTIME_UPGRADE_RESULT_ERROR;

    RTItemSlotRef Target = RTInventoryGetSlot(Runtime, Inventory, TargetSlotIndex);
    if (!Target) return RUNTIME_UPGRADE_RESULT_ERROR;

    RTItemDataRef TargetData = RTRuntimeGetItemDataByIndex(Runtime, Target->Item.ID);
    if (!TargetData) return RUNTIME_UPGRADE_RESULT_ERROR;

    Bool IsToken = (TargetData->ItemType == RUNTIME_ITEM_TYPE_UPGRADE_TOKEN);
    Bool IsEquip = ((TargetData->ItemType >= RUNTIME_ITEM_TYPE_FORCE_CONTROLLER &&
                     TargetData->ItemType <= RUNTIME_ITEM_TYPE_HELMED2) ||
                    TargetData->ItemType == RUNTIME_ITEM_TYPE_VEHICLE_BIKE ||
                    TargetData->ItemType == RUNTIME_ITEM_TYPE_CHAKRAM);
    if (!IsToken && !IsEquip) return RUNTIME_UPGRADE_RESULT_CANNOT;

    Int32 MaxLevel = 20;
    if (IsToken) {
        MaxLevel = 18;
    } else if (TargetData->Grade >= 0 && TargetData->Grade < RUNTIME_UPGRADE_MAX_ITEM_GRADE_LIMIT &&
               Runtime->UpgradeEnchantTable.LimitLevelByGrade[TargetData->Grade] > 0) {
        MaxLevel = Runtime->UpgradeEnchantTable.LimitLevelByGrade[TargetData->Grade];
    }

    if ((Int32)Target->Item.UpgradeLevel >= MaxLevel ||
        Target->Item.UpgradeLevel >= RUNTIME_UPGRADE_MAX_LEVEL_COUNT) {
        return RUNTIME_UPGRADE_RESULT_CANNOT;
    }

    const struct _RTUpgradeEnchantLevelEntry* LevelEntry = &Runtime->UpgradeEnchantTable.Levels[Target->Item.UpgradeLevel];
    if (!LevelEntry->Valid) return RUNTIME_UPGRADE_RESULT_ERROR;
    if (IsToken && !LevelEntry->TokenValid) return RUNTIME_UPGRADE_RESULT_CANNOT;

    Int32 CoreKind = RUNTIME_UPGRADE_CORE_KIND_NONE;
    Int64 TotalCoreUnits = 0;
    for (Int32 Index = 0; Index < CoreSlotCount; Index++) {
        UInt16 SlotIdx = CoreSlotIndices[Index];
        if (SlotIdx == TargetSlotIndex || UpgradeSlotListContains(CoreSlotIndices, Index, SlotIdx)) {
            return RUNTIME_UPGRADE_RESULT_ERROR;
        }
        RTItemSlotRef CoreSlot = RTInventoryGetSlot(Runtime, Inventory, SlotIdx);
        RTItemDataRef CoreData = CoreSlot ? RTRuntimeGetItemDataByIndex(Runtime, CoreSlot->Item.ID) : NULL;
        Int32 SlotKind = UpgradeResolveCoreKind(CoreData);
        if (SlotKind == RUNTIME_UPGRADE_CORE_KIND_NONE) return RUNTIME_UPGRADE_RESULT_ERROR;
        if (!UpgradeItemFitsGradeRange(CoreData, TargetData)) return RUNTIME_UPGRADE_RESULT_ERROR;
        if (CoreKind == RUNTIME_UPGRADE_CORE_KIND_NONE) CoreKind = SlotKind;
        else if (CoreKind != SlotKind) return RUNTIME_UPGRADE_RESULT_ERROR;
        TotalCoreUnits += UpgradeSlotUnitCount(CoreData, CoreSlot);
    }

    Int32 CoreNeed = 0, BufferNeed = 0, Rate1 = 0, Rate2 = 0;
    UInt32 ResultMask = 0;
    if (!UpgradeResolveNormalParameters(
            LevelEntry, IsToken, CoreKind,
            &CoreNeed, &BufferNeed, &ResultMask, &Rate1, &Rate2)) {
        return RUNTIME_UPGRADE_RESULT_CANNOT;
    }
    if (CoreNeed > UINT8_MAX || TotalCoreUnits < CoreNeed) return RUNTIME_UPGRADE_RESULT_ERROR;

    Int64 TotalSafeguardUnits = 0;
    for (Int32 Index = 0; Index < SafeguardSlotCount; Index++) {
        UInt16 SlotIdx = SafeguardSlotIndices[Index];
        if (SlotIdx == TargetSlotIndex ||
            UpgradeSlotListContains(CoreSlotIndices, CoreSlotCount, SlotIdx) ||
            UpgradeSlotListContains(SafeguardSlotIndices, Index, SlotIdx)) {
            return RUNTIME_UPGRADE_RESULT_ERROR;
        }
        RTItemSlotRef SafeSlot = RTInventoryGetSlot(Runtime, Inventory, SlotIdx);
        RTItemDataRef SafeData = SafeSlot ? RTRuntimeGetItemDataByIndex(Runtime, SafeSlot->Item.ID) : NULL;
        if (!SafeData || SafeData->ItemType != RUNTIME_ITEM_TYPE_SAFEGUARD) {
            return RUNTIME_UPGRADE_RESULT_ERROR;
        }
        if (!UpgradeItemFitsGradeRange(SafeData, TargetData)) {
            return RUNTIME_UPGRADE_RESULT_ERROR;
        }
        TotalSafeguardUnits += UpgradeSlotUnitCount(SafeData, SafeSlot);
    }

    if (BufferNeed > 0 && SafeguardSlotCount > 0 && TotalSafeguardUnits < BufferNeed) {
        return RUNTIME_UPGRADE_RESULT_ERROR;
    }
    Bool Protected = (BufferNeed > 0 && SafeguardSlotCount > 0 && TotalSafeguardUnits >= BufferNeed);

    struct _RTCharacterInventoryInfo Staged = *Inventory;
    struct _RTItemSlot Item = *Target;
    UpgradeConsumeSlots(Runtime, &Staged, CoreSlotIndices, CoreSlotCount, CoreNeed);
    if (OutRemainingLastCoreSlotCount) {
        *OutRemainingLastCoreSlotCount = UpgradeGetLastCoreSlotRemaining(Runtime, &Staged, CoreSlotIndices, CoreSlotCount);
    }

    UInt8 Result = RUNTIME_UPGRADE_RESULT_ERROR;
    Bool DestroyTarget = false;

    if (CoreKind == RUNTIME_UPGRADE_CORE_KIND_PERFECT) {
        Item.Item.UpgradeLevel = MIN((UInt64)MaxLevel, Item.Item.UpgradeLevel + 1);
        Result = RUNTIME_UPGRADE_RESULT_UPGRADE_1;
    } else {
        Int32 Bonus = RTUpgradePointGetBonusPerMille(CoreKind, *UpgradePoint);
        Int32 EffRate2 = MIN(1000, MAX(0, Rate2));
        Int32 EffRate1 = MIN(1000 - EffRate2, MAX(0, Rate1 + Bonus));
        Int32 Roll = RandomRange(Seed, 0, 999);

        if (EffRate2 > 0 && Roll < EffRate2) {
            Item.Item.UpgradeLevel = MIN((UInt64)MaxLevel, Item.Item.UpgradeLevel + 2);
            *UpgradePoint = 0;
            Result = RUNTIME_UPGRADE_RESULT_UPGRADE_2;
        } else if (Roll < EffRate2 + EffRate1) {
            Item.Item.UpgradeLevel = MIN((UInt64)MaxLevel, Item.Item.UpgradeLevel + 1);
            *UpgradePoint = 0;
            Result = RUNTIME_UPGRADE_RESULT_UPGRADE_1;
        } else {
            Int32 FailGain = MAX(0, LevelEntry->EnchantPoint);
            *UpgradePoint += FailGain;
            if (OutFailPointsAdded) *OutFailPointsAdded = FailGain;

            if (Protected) {
                UpgradeConsumeSlots(Runtime, &Staged, SafeguardSlotIndices, SafeguardSlotCount, BufferNeed);
                if (OutConsumedSafeguardCount) {
                    *OutConsumedSafeguardCount = (UInt8)MIN(255, BufferNeed);
                }
                Result = RUNTIME_UPGRADE_RESULT_DOWNGRADE_0;
            } else {
                UInt32 Bit = UpgradePickFailureBit(ResultMask, Seed);
                switch (Bit) {
                case RUNTIME_UPGRADE_OUTCOME_BIT_DOWN_1:
                    Item.Item.UpgradeLevel = (UInt64)MAX(0, (Int32)Item.Item.UpgradeLevel - 1);
                    Result = RUNTIME_UPGRADE_RESULT_DOWNGRADE_1;
                    break;
                case RUNTIME_UPGRADE_OUTCOME_BIT_DOWN_2:
                    Item.Item.UpgradeLevel = (UInt64)MAX(0, (Int32)Item.Item.UpgradeLevel - 2);
                    Result = RUNTIME_UPGRADE_RESULT_DOWNGRADE_2;
                    break;
                case RUNTIME_UPGRADE_OUTCOME_BIT_DOWN_3:
                    Item.Item.UpgradeLevel = (UInt64)MAX(0, (Int32)Item.Item.UpgradeLevel - 3);
                    Result = RUNTIME_UPGRADE_RESULT_DOWNGRADE_3;
                    break;
                case RUNTIME_UPGRADE_OUTCOME_BIT_DESTROY:
                    DestroyTarget = true;
                    Result = RUNTIME_UPGRADE_RESULT_DESTROYED;
                    break;
                case RUNTIME_UPGRADE_OUTCOME_BIT_KEEP:
                default:
                    Result = RUNTIME_UPGRADE_RESULT_DOWNGRADE_0;
                    break;
                }
            }
        }
    }

    if (DestroyTarget) {
        RTInventoryClearSlot(Runtime, &Staged, TargetSlotIndex);
        *OutItem = Item;
    } else {
        RTItemSlotRef StagedTarget = RTInventoryGetSlot(Runtime, &Staged, TargetSlotIndex);
        if (!StagedTarget) return RUNTIME_UPGRADE_RESULT_ERROR;
        *StagedTarget = Item;
        *OutItem = Item;
    }

    *Inventory = Staged;
    return Result;
}

static const struct _RTUpgradeChaosItemEntry* UpgradeLookupChaosItem(
    const struct _RTUpgradeChaosTable* Table,
    Int32 ItemIndex
) {
    for (Int32 Index = 0; Index < Table->ItemCount; Index++) {
        if (Table->Items[Index].ItemID == ItemIndex) return &Table->Items[Index];
    }
    return NULL;
}

static const struct _RTUpgradeChaosGroupEntry* UpgradeLookupChaosGroup(
    const struct _RTUpgradeChaosTable* Table,
    Int32 GroupID
) {
    for (Int32 Index = 0; Index < Table->GroupCount; Index++) {
        if (Table->Groups[Index].GroupID == GroupID) return &Table->Groups[Index];
    }
    return NULL;
}

static Bool UpgradeIsValidChaosSafeguard(
    const struct _RTUpgradeChaosTable* Table,
    Int32 ItemIndex,
    Int32 GroupID
) {
    if (GroupID < -1 || GroupID > 30) return false;
    UInt32 GroupBit = 1U << (UInt32)(GroupID + 1);
    for (Int32 Index = 0; Index < Table->BufferItemCount; Index++) {
        if (Table->BufferItems[Index].ItemID == ItemIndex) {
            return (Table->BufferItems[Index].GroupMask & GroupBit) != 0;
        }
    }
    return false;
}

/**
 * Executes an EP42 Chaos Upgrade (2534 / 2945) using chaos_upgrade.enc rules.
 */
UInt8 RTUpgradeInventoryChaosLevelEP42(
    RTRuntimeRef Runtime,
    RTCharacterInventoryInfoRef Inventory,
    UInt16 TargetSlotIndex,
    UInt16 CoreSlotCount,
    const UInt16* CoreSlotIndices,
    UInt16 SafeguardSlotCount,
    const UInt16* SafeguardSlotIndices,
    Int32* UpgradePoint,
    Int32* OutFailPointsAdded,
    Int32* Seed,
    RTItemSlotRef OutItem,
    UInt32* OutRemainingLastCoreSlotCount,
    UInt8* OutConsumedSafeguardCount
) {
    if (OutFailPointsAdded) *OutFailPointsAdded = 0;
    if (OutRemainingLastCoreSlotCount) *OutRemainingLastCoreSlotCount = 0;
    if (OutConsumedSafeguardCount) *OutConsumedSafeguardCount = 0;
    if (OutItem) memset(OutItem, 0, sizeof(*OutItem));
    if (!Runtime || !Inventory || !UpgradePoint || !Seed || !OutItem) return RUNTIME_CHAOS_UPGRADE_RESULT_ERROR;
    if (!Runtime->UpgradeChaosTable.Loaded) return RUNTIME_CHAOS_UPGRADE_RESULT_ERROR;
    if (CoreSlotCount == 0 || CoreSlotCount > 120 || !CoreSlotIndices) return RUNTIME_CHAOS_UPGRADE_RESULT_ERROR;
    if (SafeguardSlotCount > UPGRADE_MAX_SAFEGUARD_SLOTS) return RUNTIME_CHAOS_UPGRADE_RESULT_ERROR;
    if (SafeguardSlotCount > 0 && !SafeguardSlotIndices) return RUNTIME_CHAOS_UPGRADE_RESULT_ERROR;

    RTItemSlotRef Target = RTInventoryGetSlot(Runtime, Inventory, TargetSlotIndex);
    if (!Target) return RUNTIME_CHAOS_UPGRADE_RESULT_ERROR;

    Int32 TargetItemIndex = (Int32)(Target->Item.ID & RUNTIME_ITEM_MASK_INDEX);
    const struct _RTUpgradeChaosItemEntry* ChaosItem = UpgradeLookupChaosItem(&Runtime->UpgradeChaosTable, TargetItemIndex);
    if (!ChaosItem) return RUNTIME_CHAOS_UPGRADE_RESULT_ERROR;
    if ((Int32)Target->Item.UpgradeLevel >= ChaosItem->MaxGrade ||
        Target->Item.UpgradeLevel >= RUNTIME_UPGRADE_MAX_LEVEL_COUNT) {
        return RUNTIME_CHAOS_UPGRADE_RESULT_ERROR;
    }

    const struct _RTUpgradeChaosGroupEntry* ChaosGroup = UpgradeLookupChaosGroup(&Runtime->UpgradeChaosTable, ChaosItem->GroupID);
    if (!ChaosGroup) return RUNTIME_CHAOS_UPGRADE_RESULT_ERROR;
    const struct _RTUpgradeChaosLevelEntry* LevelEntry = &ChaosGroup->Levels[Target->Item.UpgradeLevel];
    if (!LevelEntry->Valid) return RUNTIME_CHAOS_UPGRADE_RESULT_ERROR;

    Int64 TotalCoreUnits = 0;
    for (Int32 Index = 0; Index < CoreSlotCount; Index++) {
        UInt16 SlotIdx = CoreSlotIndices[Index];
        if (SlotIdx == TargetSlotIndex || UpgradeSlotListContains(CoreSlotIndices, Index, SlotIdx)) {
            return RUNTIME_CHAOS_UPGRADE_RESULT_ERROR;
        }
        RTItemSlotRef CoreSlot = RTInventoryGetSlot(Runtime, Inventory, SlotIdx);
        RTItemDataRef CoreData = CoreSlot ? RTRuntimeGetItemDataByIndex(Runtime, CoreSlot->Item.ID) : NULL;
        if (!CoreData ||
            (CoreData->ItemType != RUNTIME_ITEM_TYPE_CHAOS_CORE &&
             CoreData->ItemType != RUNTIME_ITEM_TYPE_CHAOS_CORE_SET)) {
            return RUNTIME_CHAOS_UPGRADE_RESULT_ERROR;
        }
        TotalCoreUnits += UpgradeSlotUnitCount(CoreData, CoreSlot);
    }
    if (TotalCoreUnits < LevelEntry->NeedsCore) return RUNTIME_CHAOS_UPGRADE_RESULT_ERROR;

    Int64 TotalSafeguardUnits = 0;
    for (Int32 Index = 0; Index < SafeguardSlotCount; Index++) {
        UInt16 SlotIdx = SafeguardSlotIndices[Index];
        if (SlotIdx == TargetSlotIndex ||
            UpgradeSlotListContains(CoreSlotIndices, CoreSlotCount, SlotIdx) ||
            UpgradeSlotListContains(SafeguardSlotIndices, Index, SlotIdx)) {
            return RUNTIME_CHAOS_UPGRADE_RESULT_ERROR;
        }
        RTItemSlotRef SafeSlot = RTInventoryGetSlot(Runtime, Inventory, SlotIdx);
        RTItemDataRef SafeData = SafeSlot ? RTRuntimeGetItemDataByIndex(Runtime, SafeSlot->Item.ID) : NULL;
        if (!SafeData || SafeData->ItemType != RUNTIME_ITEM_TYPE_CHAOS_SAFEGUARD) {
            return RUNTIME_CHAOS_UPGRADE_RESULT_ERROR;
        }
        Int32 SafeItemIndex = (Int32)(SafeSlot->Item.ID & RUNTIME_ITEM_MASK_INDEX);
        if (!UpgradeIsValidChaosSafeguard(&Runtime->UpgradeChaosTable, SafeItemIndex, ChaosItem->GroupID)) {
            return RUNTIME_CHAOS_UPGRADE_RESULT_ERROR;
        }
        TotalSafeguardUnits += UpgradeSlotUnitCount(SafeData, SafeSlot);
    }

    if (LevelEntry->NeedsBuffer > 0 && SafeguardSlotCount > 0 && TotalSafeguardUnits < LevelEntry->NeedsBuffer) {
        return RUNTIME_CHAOS_UPGRADE_RESULT_ERROR;
    }
    Bool Protected = (LevelEntry->NeedsBuffer > 0 && SafeguardSlotCount > 0 && TotalSafeguardUnits >= LevelEntry->NeedsBuffer);

    struct _RTCharacterInventoryInfo Staged = *Inventory;
    struct _RTItemSlot Item = *Target;
    UpgradeConsumeSlots(Runtime, &Staged, CoreSlotIndices, CoreSlotCount, LevelEntry->NeedsCore);
    if (OutRemainingLastCoreSlotCount) {
        *OutRemainingLastCoreSlotCount = UpgradeGetLastCoreSlotRemaining(Runtime, &Staged, CoreSlotIndices, CoreSlotCount);
    }

    Int32 Bonus = RTUpgradePointGetBonusPerMille(RUNTIME_UPGRADE_CORE_KIND_SUPERIOR, *UpgradePoint);
    Int32 EffRate = MIN(1000, MAX(0, LevelEntry->Rate + Bonus));
    Int32 Roll = RandomRange(Seed, 0, 999);

    UInt8 Result = RUNTIME_CHAOS_UPGRADE_RESULT_ERROR;
    Bool DestroyTarget = false;

    if (Roll < EffRate) {
        Item.Item.UpgradeLevel += 1;
        *UpgradePoint = 0;
        Result = RUNTIME_CHAOS_UPGRADE_RESULT_UPGRADE_1;
    } else {
        Int32 FailGain = MAX(0, LevelEntry->EnchantPoint);
        *UpgradePoint += FailGain;
        if (OutFailPointsAdded) *OutFailPointsAdded = FailGain;

        if (Protected) {
            UpgradeConsumeSlots(Runtime, &Staged, SafeguardSlotIndices, SafeguardSlotCount, LevelEntry->NeedsBuffer);
            if (OutConsumedSafeguardCount) {
                *OutConsumedSafeguardCount = (UInt8)MIN(255, LevelEntry->NeedsBuffer);
            }
            Result = RUNTIME_CHAOS_UPGRADE_RESULT_DOWNGRADE_0;
        } else {
            UInt32 Bit = UpgradePickFailureBit(LevelEntry->ResultMask, Seed);
            switch (Bit) {
            case RUNTIME_UPGRADE_OUTCOME_BIT_DOWN_1:
                Item.Item.UpgradeLevel = (UInt64)MAX(0, (Int32)Item.Item.UpgradeLevel - 1);
                Result = RUNTIME_CHAOS_UPGRADE_RESULT_DOWNGRADE_1;
                break;
            case RUNTIME_UPGRADE_OUTCOME_BIT_DOWN_2:
                Item.Item.UpgradeLevel = (UInt64)MAX(0, (Int32)Item.Item.UpgradeLevel - 2);
                Result = RUNTIME_CHAOS_UPGRADE_RESULT_DOWNGRADE_2;
                break;
            case RUNTIME_UPGRADE_OUTCOME_BIT_DOWN_3:
                Item.Item.UpgradeLevel = (UInt64)MAX(0, (Int32)Item.Item.UpgradeLevel - 3);
                Result = RUNTIME_CHAOS_UPGRADE_RESULT_DOWNGRADE_3;
                break;
            case RUNTIME_UPGRADE_OUTCOME_BIT_DESTROY:
                DestroyTarget = true;
                Result = RUNTIME_CHAOS_UPGRADE_RESULT_DESTROYED;
                break;
            case RUNTIME_UPGRADE_OUTCOME_BIT_KEEP:
            default:
                Result = RUNTIME_CHAOS_UPGRADE_RESULT_DOWNGRADE_0;
                break;
            }
        }
    }

    if (DestroyTarget) {
        RTInventoryClearSlot(Runtime, &Staged, TargetSlotIndex);
        *OutItem = Item;
    } else {
        RTItemSlotRef StagedTarget = RTInventoryGetSlot(Runtime, &Staged, TargetSlotIndex);
        if (!StagedTarget) return RUNTIME_CHAOS_UPGRADE_RESULT_ERROR;
        *StagedTarget = Item;
        *OutItem = Item;
    }

    *Inventory = Staged;
    return Result;
}

static Int32 UpgradeLookupDivineGroupID(
    const struct _RTUpgradeDivineTable* Table,
    RTItemDataRef TargetData
) {
    if (!TargetData) return -1;
    Int32 NormalizedType = TargetData->ItemType;
    if (NormalizedType == RUNTIME_ITEM_TYPE_HELMED2) {
        NormalizedType = RUNTIME_ITEM_TYPE_HELMED1;
    }
    for (Int32 Index = 0; Index < Table->MapCount; Index++) {
        if (Table->Maps[Index].Grade == TargetData->Grade &&
            Table->Maps[Index].ItemType == NormalizedType) {
            return Table->Maps[Index].GroupID;
        }
    }
    return -1;
}

static const struct _RTUpgradeDivineGroupEntry* UpgradeLookupDivineGroup(
    const struct _RTUpgradeDivineTable* Table,
    Int32 GroupID
) {
    for (Int32 Index = 0; Index < Table->GroupCount; Index++) {
        if (Table->Groups[Index].GroupID == GroupID) return &Table->Groups[Index];
    }
    return NULL;
}

/**
 * Executes an EP42 Divine Upgrade (2765) using divineupgrade.enc rules.
 */
UInt8 RTUpgradeInventoryDivineLevelEP42(
    RTRuntimeRef Runtime,
    RTCharacterInventoryInfoRef Inventory,
    UInt16 TargetSlotIndex,
    UInt16 CoreSlotCount,
    const UInt16* CoreSlotIndices,
    UInt16 SafeguardSlotCount,
    const UInt16* SafeguardSlotIndices,
    Int32* Seed,
    RTItemSlotRef OutItem,
    UInt8* OutDelta,
    UInt32* OutRemainingLastCoreSlotCount,
    UInt8* OutConsumedSafeguardCount
) {
    if (OutDelta) *OutDelta = 0;
    if (OutRemainingLastCoreSlotCount) *OutRemainingLastCoreSlotCount = 0;
    if (OutConsumedSafeguardCount) *OutConsumedSafeguardCount = 0;
    if (OutItem) memset(OutItem, 0, sizeof(*OutItem));
    if (!Runtime || !Inventory || !Seed || !OutItem) return RUNTIME_DIVINE_UPGRADE_RESULT_ERROR;
    if (!Runtime->UpgradeDivineTable.Loaded) return RUNTIME_DIVINE_UPGRADE_RESULT_ERROR;
    if (CoreSlotCount > 120 || (CoreSlotCount > 0 && !CoreSlotIndices)) return RUNTIME_DIVINE_UPGRADE_RESULT_ERROR;
    if (SafeguardSlotCount > UPGRADE_MAX_SAFEGUARD_SLOTS) return RUNTIME_DIVINE_UPGRADE_RESULT_ERROR;
    if (SafeguardSlotCount > 0 && !SafeguardSlotIndices) return RUNTIME_DIVINE_UPGRADE_RESULT_ERROR;

    RTItemSlotRef Target = RTInventoryGetSlot(Runtime, Inventory, TargetSlotIndex);
    RTItemDataRef TargetData = Target ? RTRuntimeGetItemDataByIndex(Runtime, Target->Item.ID) : NULL;
    if (!Target || !TargetData) return RUNTIME_DIVINE_UPGRADE_RESULT_ERROR;

    if (TargetData->ItemType != RUNTIME_ITEM_TYPE_DIVINE_UPGRADE_TOKEN &&
        Target->Item.UpgradeLevel < 15 &&
        Target->Item.DivineLevel == 0) {
        return RUNTIME_DIVINE_UPGRADE_RESULT_ERROR;
    }

    if ((Int32)Target->Item.DivineLevel >= RUNTIME_UPGRADE_MAX_DIVINE_LEVEL_COUNT - 1) {
        return RUNTIME_DIVINE_UPGRADE_RESULT_ERROR;
    }

    Int32 GroupID = UpgradeLookupDivineGroupID(&Runtime->UpgradeDivineTable, TargetData);
    const struct _RTUpgradeDivineGroupEntry* DivineGroup = UpgradeLookupDivineGroup(&Runtime->UpgradeDivineTable, GroupID);
    if (!DivineGroup) return RUNTIME_DIVINE_UPGRADE_RESULT_ERROR;

    const struct _RTUpgradeDivineLevelEntry* LevelEntry = &DivineGroup->Levels[Target->Item.DivineLevel];
    if (!LevelEntry->Valid) return RUNTIME_DIVINE_UPGRADE_RESULT_ERROR;

    Int64 TotalCoreUnits = 0;
    for (Int32 Index = 0; Index < CoreSlotCount; Index++) {
        UInt16 SlotIdx = CoreSlotIndices[Index];
        if (SlotIdx == TargetSlotIndex || UpgradeSlotListContains(CoreSlotIndices, Index, SlotIdx)) {
            return RUNTIME_DIVINE_UPGRADE_RESULT_ERROR;
        }
        RTItemSlotRef CoreSlot = RTInventoryGetSlot(Runtime, Inventory, SlotIdx);
        RTItemDataRef CoreData = CoreSlot ? RTRuntimeGetItemDataByIndex(Runtime, CoreSlot->Item.ID) : NULL;
        if (!CoreData ||
            (CoreData->ItemType != RUNTIME_ITEM_TYPE_DIVINE_CORE &&
             CoreData->ItemType != RUNTIME_ITEM_TYPE_DIVINE_CORE_SET)) {
            return RUNTIME_DIVINE_UPGRADE_RESULT_ERROR;
        }
        TotalCoreUnits += UpgradeSlotUnitCount(CoreData, CoreSlot);
    }
    if (TotalCoreUnits < LevelEntry->NeedsCore) return RUNTIME_DIVINE_UPGRADE_RESULT_ERROR;

    Int64 TotalSafeguardUnits = 0;
    for (Int32 Index = 0; Index < SafeguardSlotCount; Index++) {
        UInt16 SlotIdx = SafeguardSlotIndices[Index];
        if (SlotIdx == TargetSlotIndex ||
            UpgradeSlotListContains(CoreSlotIndices, CoreSlotCount, SlotIdx) ||
            UpgradeSlotListContains(SafeguardSlotIndices, Index, SlotIdx)) {
            return RUNTIME_DIVINE_UPGRADE_RESULT_ERROR;
        }
        RTItemSlotRef SafeSlot = RTInventoryGetSlot(Runtime, Inventory, SlotIdx);
        RTItemDataRef SafeData = SafeSlot ? RTRuntimeGetItemDataByIndex(Runtime, SafeSlot->Item.ID) : NULL;
        if (!SafeData || SafeData->ItemType != RUNTIME_ITEM_TYPE_DIVINE_SAFE_GUARD) {
            return RUNTIME_DIVINE_UPGRADE_RESULT_ERROR;
        }
        TotalSafeguardUnits += UpgradeSlotUnitCount(SafeData, SafeSlot);
    }

    if (LevelEntry->NeedsBuffer > 0 && SafeguardSlotCount > 0 && TotalSafeguardUnits < LevelEntry->NeedsBuffer) {
        return RUNTIME_DIVINE_UPGRADE_RESULT_ERROR;
    }
    Bool Protected = (LevelEntry->NeedsBuffer > 0 && SafeguardSlotCount > 0 && TotalSafeguardUnits >= LevelEntry->NeedsBuffer);

    struct _RTCharacterInventoryInfo Staged = *Inventory;
    struct _RTItemSlot Item = *Target;
    if (LevelEntry->NeedsCore > 0) {
        UpgradeConsumeSlots(Runtime, &Staged, CoreSlotIndices, CoreSlotCount, LevelEntry->NeedsCore);
    }
    if (OutRemainingLastCoreSlotCount) {
        *OutRemainingLastCoreSlotCount = UpgradeGetLastCoreSlotRemaining(Runtime, &Staged, CoreSlotIndices, CoreSlotCount);
    }

    Int32 EffRate = MIN(1000, MAX(0, LevelEntry->Rate));
    Int32 Roll = RandomRange(Seed, 0, 999);

    UInt8 Result = RUNTIME_DIVINE_UPGRADE_RESULT_ERROR;
    UInt8 Delta = 0;

    if (Roll < EffRate) {
        Item.Item.DivineLevel += 1;
        Delta = 1;
        Result = RUNTIME_DIVINE_UPGRADE_RESULT_UPGRADE;
    } else if (Protected) {
        UpgradeConsumeSlots(Runtime, &Staged, SafeguardSlotIndices, SafeguardSlotCount, LevelEntry->NeedsBuffer);
        if (OutConsumedSafeguardCount) {
            *OutConsumedSafeguardCount = (UInt8)MIN(255, LevelEntry->NeedsBuffer);
        }
        Delta = 0;
        Result = RUNTIME_DIVINE_UPGRADE_RESULT_KEEP;
    } else {
        UInt32 Bit = UpgradePickFailureBit(LevelEntry->ResultMask, Seed);
        Int32 Current = (Int32)Item.Item.DivineLevel;
        switch (Bit) {
        case RUNTIME_UPGRADE_OUTCOME_BIT_DOWN_1:
            Delta = (UInt8)MIN(1, Current);
            Item.Item.DivineLevel = (UInt64)(Current - (Int32)Delta);
            Result = Delta > 0 ? RUNTIME_DIVINE_UPGRADE_RESULT_DOWNGRADE : RUNTIME_DIVINE_UPGRADE_RESULT_KEEP;
            break;
        case RUNTIME_UPGRADE_OUTCOME_BIT_DOWN_2:
            Delta = (UInt8)MIN(2, Current);
            Item.Item.DivineLevel = (UInt64)(Current - (Int32)Delta);
            Result = Delta > 0 ? RUNTIME_DIVINE_UPGRADE_RESULT_DOWNGRADE : RUNTIME_DIVINE_UPGRADE_RESULT_KEEP;
            break;
        case RUNTIME_UPGRADE_OUTCOME_BIT_DOWN_3:
            Delta = (UInt8)MIN(3, Current);
            Item.Item.DivineLevel = (UInt64)(Current - (Int32)Delta);
            Result = Delta > 0 ? RUNTIME_DIVINE_UPGRADE_RESULT_DOWNGRADE : RUNTIME_DIVINE_UPGRADE_RESULT_KEEP;
            break;
        case RUNTIME_UPGRADE_OUTCOME_BIT_DESTROY:
            Delta = (UInt8)Current;
            Item.Item.DivineLevel = 0;
            Result = RUNTIME_DIVINE_UPGRADE_RESULT_RESET_ZERO;
            break;
        case RUNTIME_UPGRADE_OUTCOME_BIT_KEEP:
        default:
            Delta = 0;
            Result = RUNTIME_DIVINE_UPGRADE_RESULT_KEEP;
            break;
        }
    }

    RTItemSlotRef StagedTarget = RTInventoryGetSlot(Runtime, &Staged, TargetSlotIndex);
    if (!StagedTarget) return RUNTIME_DIVINE_UPGRADE_RESULT_ERROR;
    *StagedTarget = Item;
    *Inventory = Staged;
    *OutItem = Item;
    if (OutDelta) *OutDelta = Delta;
    return Result;
}

UInt8 RTUpgradeInventoryItemLevel(
    RTRuntimeRef Runtime,
    RTCharacterInventoryInfoRef Inventory,
    UInt16 TargetSlotIndex,
    Int32* UpgradePoint,
    Int32* Seed,
    RTItemSlotRef UpgradedItem
) {
    RTItemSlotRef Target = RTInventoryGetSlot(Runtime, Inventory, TargetSlotIndex);
    if (!Target) return RUNTIME_UPGRADE_RESULT_ERROR;

    RTItemDataRef Data = RTRuntimeGetItemDataByIndex(Runtime, Target->Item.ID);
    if (!Data ||
        !((Data->ItemType >= RUNTIME_ITEM_TYPE_FORCE_CONTROLLER &&
           Data->ItemType <= RUNTIME_ITEM_TYPE_HELMED2) ||
          Data->ItemType == RUNTIME_ITEM_TYPE_VEHICLE_BIKE ||
          Data->ItemType == RUNTIME_ITEM_TYPE_CHAKRAM)) {
        return RUNTIME_UPGRADE_RESULT_ERROR;
    }

    Int32 CoreCount = RTUpgradeLevelNormalGetCoreCount(Runtime, Target);
    if (CoreCount <= 0 || CoreCount > RUNTIME_UPGRADE_MAX_CORE_COUNT) {
        return RUNTIME_UPGRADE_RESULT_ERROR;
    }

    Int32 Found = 0;
    struct _RTItemSlot Cores[RUNTIME_UPGRADE_MAX_CORE_COUNT];
    RTInventoryFindItems(Runtime, Inventory, 33556422, CoreCount, &Found, Cores);
    if (Found != CoreCount) return RUNTIME_UPGRADE_RESULT_ERROR;

    struct _RTItemSlot Item = *Target;
    struct _RTCharacterInventoryInfo Staged = *Inventory;
    for (Int32 Index = 0; Index < Found; Index++) {
        if (!RTInventoryClearSlot(Runtime, &Staged, Cores[Index].SlotIndex)) {
            return RUNTIME_UPGRADE_RESULT_ERROR;
        }
    }

    Target = RTInventoryGetSlot(Runtime, &Staged, TargetSlotIndex);
    if (!Target) return RUNTIME_UPGRADE_RESULT_ERROR;
    UInt8 Result = RTUpgradeLevelNormal(Runtime, &Item, UpgradePoint, Seed);
    if (Result == RUNTIME_UPGRADE_RESULT_ERROR) return Result;

    *Target = Item;
    *Inventory = Staged;
    *UpgradedItem = Item;
    return Result;
}

Int32 RTUpgradeLevelNormalGetCoreCount(
    RTRuntimeRef Runtime,
    RTItemSlotRef Item
) {
    RTUpgradeDataRef UpgradeData = &Runtime->UpgradeData[RUNTIME_UPGRADE_TYPE_LEVEL_NORMAL];
    RTUpgradeLevelDataRef LevelData = NULL;

    for (Int32 Index = 0; Index < UpgradeData->Count; Index++) {
        if (UpgradeData->Levels[Index].Level == Item->Item.UpgradeLevel) {
            LevelData = &UpgradeData->Levels[Index];
            break;
        }
    }

    if (LevelData) return LevelData->CoreCount;
    if (Runtime->UpgradeEnchantTable.Loaded && Item->Item.UpgradeLevel < RUNTIME_UPGRADE_MAX_LEVEL_COUNT) {
        return Runtime->UpgradeEnchantTable.Levels[Item->Item.UpgradeLevel].UpgradeCoreNeed;
    }
    return 0;
}

Int32 RTUpgradeLevelNormal(
    RTRuntimeRef Runtime,
    RTItemSlotRef Item,
    Int32* UpgradePoint,
    Int32* Seed
) {
    RTUpgradeDataRef UpgradeData = &Runtime->UpgradeData[RUNTIME_UPGRADE_TYPE_LEVEL_NORMAL];
    RTUpgradeLevelDataRef LevelData = NULL;

    for (Int32 Index = 0; Index < UpgradeData->Count; Index++) {
        if (UpgradeData->Levels[Index].Level == Item->Item.UpgradeLevel) {
            LevelData = &UpgradeData->Levels[Index];
            break;
        }
    }

    if (!LevelData) {
        return RUNTIME_UPGRADE_RESULT_ERROR;
    }

    Int32 TotalRate = 0;
    for (Int32 Index = 0; Index < RUNTIME_UPGRADE_RATE_TYPE_COUNT; Index++) {
        TotalRate += LevelData->Rates[Index];
    }

    if (TotalRate <= 0) return RUNTIME_UPGRADE_RESULT_ERROR;
    TotalRate *= 100;

    Int32 UpgradePointRate = 3000 * (*UpgradePoint) / (3000 + (*UpgradePoint));
    TotalRate += UpgradePointRate;

    Int32 Value = RandomRange(Seed, 0, MAX(0, TotalRate - 1));
    Int32 CurrentRate = 0;

    CurrentRate += LevelData->Rates[RUNTIME_UPGRADE_RATE_TYPE_UPGRADE_1] * 100;
    CurrentRate += UpgradePointRate;
    if (Value < CurrentRate) {
        *UpgradePoint = 0;
        Item->Item.UpgradeLevel += 1;
        return RUNTIME_UPGRADE_RESULT_UPGRADE_1;
    }

    CurrentRate += LevelData->Rates[RUNTIME_UPGRADE_RATE_TYPE_UPGRADE_2] * 100;
    if (Value < CurrentRate) {
        *UpgradePoint = 0;
        Item->Item.UpgradeLevel = MIN(RUNTIME_UPGRADE_MAX_LEVEL_COUNT, Item->Item.UpgradeLevel + 2);
        return RUNTIME_UPGRADE_RESULT_UPGRADE_2;
    }

    CurrentRate += LevelData->Rates[RUNTIME_UPGRADE_RATE_TYPE_DOWNGRADE_0] * 100;
    if (Value < CurrentRate) {
        *UpgradePoint += Item->Item.UpgradeLevel * 100;
        return RUNTIME_UPGRADE_RESULT_DOWNGRADE_0;
    }

    CurrentRate += LevelData->Rates[RUNTIME_UPGRADE_RATE_TYPE_DOWNGRADE_1] * 100;
    if (Value < CurrentRate) {
        *UpgradePoint += Item->Item.UpgradeLevel * 100;
        Item->Item.UpgradeLevel = MAX(0, (Int32)Item->Item.UpgradeLevel - 1);
        return RUNTIME_UPGRADE_RESULT_DOWNGRADE_1;
    }

    CurrentRate += LevelData->Rates[RUNTIME_UPGRADE_RATE_TYPE_DOWNGRADE_2] * 100;
    if (Value < CurrentRate) {
        *UpgradePoint += Item->Item.UpgradeLevel * 100;
        Item->Item.UpgradeLevel = MAX(0, (Int32)Item->Item.UpgradeLevel - 2);
        return RUNTIME_UPGRADE_RESULT_DOWNGRADE_2;
    }

    CurrentRate += LevelData->Rates[RUNTIME_UPGRADE_RATE_TYPE_DOWNGRADE_RESET] * 100;
    if (Value < CurrentRate) {
        Int32 SafeLevel = 0;

        for (Int32 Index = 0; Index < UpgradeData->Count; Index++) {
            if (UpgradeData->Levels[Index].Level <= Item->Item.UpgradeLevel &&
                UpgradeData->Levels[Index].SafeCount < 1) {
                SafeLevel = MAX(SafeLevel, UpgradeData->Levels[Index].Level);
            }
        }

        *UpgradePoint += Item->Item.UpgradeLevel * 100;
        Item->Item.UpgradeLevel = SafeLevel;
        return RUNTIME_UPGRADE_RESULT_DESTROYED;
    }

    return RUNTIME_UPGRADE_RESULT_ERROR;
}
