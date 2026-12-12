#include "ForceCoreOption.h"
#include "ForceCoreOptionData.h"
#include "SlotEpicUpgrade.h"
#include "Character.h"
#include "Inventory.h"
#include "Runtime.h"
#include <string.h>

static Bool GradeMatchesCoreRange(Int32 TargetGrade, Int32 MinGrade, Int32 MaxGrade) {
    if (TargetGrade >= MinGrade && TargetGrade <= MaxGrade) return true;
    if (MinGrade == 2 && TargetGrade == 1 && MaxGrade >= 2) return true;
    return false;
}

static Int32 CategoryForTargetType(Int32 ItemType) {
    if (ItemType == 5 || ItemType == 6 || ItemType == 7 || ItemType == RUNTIME_ITEM_TYPE_CHAKRAM) return 1;
    if ((ItemType >= 8 && ItemType <= 12) || ItemType == RUNTIME_ITEM_TYPE_HEADGEAR3) return 2;
    if (ItemType == 22 || ItemType == 17) return 3;
    if (ItemType == 54 || ItemType == 144 || ItemType == 190) return 5;
    return 0;
}

static Int32 MapOneHandToTwoHand(Int32 OneHandCode) {
    for (size_t Index = 0; Index < sizeof(kRTForceCoreHandChanges) / sizeof(kRTForceCoreHandChanges[0]); Index++) {
        if (kRTForceCoreHandChanges[Index].OneHandCode == OneHandCode) {
            return kRTForceCoreHandChanges[Index].TwoHandCode;
        }
    }
    return OneHandCode;
}

static Int64 LookupForceCoreCost(Int32 TargetGrade, Int32 ActiveOpt) {
    Int32 ClampedGrade = TargetGrade < 2 ? 2 : (TargetGrade > 15 ? 15 : TargetGrade);
    Int32 ClampedOpt = ActiveOpt < 0 ? 0 : (ActiveOpt > 2 ? 2 : ActiveOpt);
    for (size_t Index = 0; Index < sizeof(kRTForceCoreCosts) / sizeof(kRTForceCoreCosts[0]); Index++) {
        if (kRTForceCoreCosts[Index].EquipGrade == ClampedGrade &&
            kRTForceCoreCosts[Index].ActiveOpt == ClampedOpt) {
            return kRTForceCoreCosts[Index].Cost;
        }
    }
    return -1;
}

static Int64 LookupForceCoreRate(Int32 ItemType, Int32 ActiveOpt, Int32 EnchantLevel, Int32 SameOptCount) {
    Int32 ClampedOpt = ActiveOpt < 0 ? 0 : (ActiveOpt > 2 ? 2 : ActiveOpt);
    Int32 ClampedSame = SameOptCount < 0 ? 0 : (SameOptCount > 2 ? 2 : SameOptCount);
    Int32 NormType = (ItemType == 12 || ItemType == RUNTIME_ITEM_TYPE_HEADGEAR3) ? 11 :
                     ((ItemType == 54 || ItemType == 144) ? 190 : ItemType);
    Int32 ClampedLv = EnchantLevel < 0 ? 0 : (EnchantLevel > 20 ? 20 : EnchantLevel);

    const struct _RTForceCoreRateRow* Best = NULL;
    for (size_t Index = 0; Index < sizeof(kRTForceCoreRates) / sizeof(kRTForceCoreRates[0]); Index++) {
        const struct _RTForceCoreRateRow* Row = &kRTForceCoreRates[Index];
        if (Row->ItemType != NormType || Row->ActiveOpt != ClampedOpt) continue;
        if (Row->EnchantLevel == ClampedLv) return Row->EqualRates[ClampedSame];
        if (Row->EnchantLevel <= ClampedLv && (!Best || Row->EnchantLevel > Best->EnchantLevel)) Best = Row;
    }
    if (Best) return Best->EqualRates[ClampedSame];
    if (NormType == RUNTIME_ITEM_TYPE_CHAKRAM) {
        return LookupForceCoreRate(6, ActiveOpt, EnchantLevel, SameOptCount);
    }
    return 0;
}

static Void DecodeSlotOptions(
    UInt64 Raw,
    Int32* OutSlotCount,
    UInt8* OutOpt0,
    UInt8* OutCnt0,
    UInt8* OutOpt1,
    UInt8* OutCnt1,
    UInt8* OutLastOpt,
    Int32* OutFilled
) {
    Int32 Slots = (Int32)((Raw >> 28) & 0x0FULL);
    UInt8 B0 = (UInt8)((Raw >> 8) & 0xFFU);
    UInt8 B1 = (UInt8)((Raw >> 16) & 0xFFU);
    UInt8 Last = (UInt8)((Raw >> 24) & 0x0FU);
    UInt8 O0 = (UInt8)(B0 & 0x0FU), C0 = (UInt8)(B0 >> 4);
    UInt8 O1 = (UInt8)(B1 & 0x0FU), C1 = (UInt8)(B1 >> 4);
    if (!O0) C0 = 0;
    if (!O1) C1 = 0;
    Int32 Used = (Int32)C0 + (Int32)C1;
    if (Last && Slots > Used) Used = Slots;

    *OutSlotCount = Slots;
    *OutOpt0 = O0;
    *OutCnt0 = C0;
    *OutOpt1 = O1;
    *OutCnt1 = C1;
    *OutLastOpt = Last;
    *OutFilled = Used;
}

static UInt64 PackAddedSlotOption(UInt64 Raw, Int32 SlotCount, UInt8 OptIdx) {
    Int32 DummySlots = 0, Filled = 0;
    UInt8 O0 = 0, C0 = 0, O1 = 0, C1 = 0, Last = 0;
    DecodeSlotOptions(Raw, &DummySlots, &O0, &C0, &O1, &C1, &Last, &Filled);

    if (O0 == OptIdx && C0 > 0) {
        C0++;
    } else if (O1 == OptIdx && C1 > 0) {
        C1++;
    } else if (O0 == 0 || C0 == 0) {
        O0 = OptIdx;
        C0 = 1;
    } else if (O1 == 0 || C1 == 0) {
        O1 = OptIdx;
        C1 = 1;
    } else if (Last == 0) {
        Last = OptIdx;
    }

    UInt8 B0 = C0 ? (UInt8)(((C0 & 0x0FU) << 4) | (O0 & 0x0FU)) : 0;
    UInt8 B1 = C1 ? (UInt8)(((C1 & 0x0FU) << 4) | (O1 & 0x0FU)) : 0;
    UInt32 Lower = (UInt32)(Raw & 0xFFULL)
        | ((UInt32)B0 << 8)
        | ((UInt32)B1 << 16)
        | ((UInt32)(Last & 0x0FU) << 24)
        | ((UInt32)(SlotCount & 0x0F) << 28);
    return (Raw & ~0xFFFFFFFFULL) | (UInt64)Lower;
}

static Int32 CountMatchingOptionSlots(UInt64 Raw, UInt8 OptIdx) {
    Int32 Slots = 0, Filled = 0;
    UInt8 O0 = 0, C0 = 0, O1 = 0, C1 = 0, Last = 0;
    DecodeSlotOptions(Raw, &Slots, &O0, &C0, &O1, &C1, &Last, &Filled);
    Int32 Count = 0;
    if (O0 == OptIdx) Count += (Int32)C0;
    if (O1 == OptIdx) Count += (Int32)C1;
    if (Last == OptIdx && Slots > (Int32)C0 + (Int32)C1) Count += Slots - ((Int32)C0 + (Int32)C1);
    return Count;
}

static UInt8 RollRandomForceOptionIndex(
    Int32 TargetType,
    Int32 TargetGrade,
    Bool UseMixRate,
    Int32* Seed
) {
    Int32 LookupTypes[2] = { TargetType, RTNormalizeForceCoreItemType(TargetType) };
    Int32 NumLookups = (LookupTypes[0] == LookupTypes[1]) ? 1 : 2;

    for (Int32 Pass = 0; Pass < NumLookups; Pass++) {
        Int32 QType = LookupTypes[Pass];
        Int64 TotalWeight = 0;
        for (size_t Index = 0; Index < sizeof(kRTForceCoreRandomPools) / sizeof(kRTForceCoreRandomPools[0]); Index++) {
            const struct _RTForceCoreRandomEntry* E = &kRTForceCoreRandomPools[Index];
            if (E->ItemType != QType || TargetGrade < E->MinGrade || TargetGrade > E->MaxGrade) continue;
            if (RTForceCoreFindOptionIndex(TargetType, TargetGrade, E->ForceCodeID, true) == 0) continue;
            TotalWeight += (Int64)(UseMixRate ? E->MixRateX100 : E->RandomRateX100);
        }
        if (TotalWeight <= 0) continue;

        Int32 Roll = RandomRange(Seed, 1, TotalWeight > INT32_MAX ? INT32_MAX : (Int32)TotalWeight);
        Int64 Cumulative = 0;
        UInt8 Fallback = 0;
        for (size_t Index = 0; Index < sizeof(kRTForceCoreRandomPools) / sizeof(kRTForceCoreRandomPools[0]); Index++) {
            const struct _RTForceCoreRandomEntry* E = &kRTForceCoreRandomPools[Index];
            if (E->ItemType != QType || TargetGrade < E->MinGrade || TargetGrade > E->MaxGrade) continue;
            UInt8 OptIdx = RTForceCoreFindOptionIndex(TargetType, TargetGrade, E->ForceCodeID, true);
            if (OptIdx == 0) continue;
            Int64 W = (Int64)(UseMixRate ? E->MixRateX100 : E->RandomRateX100);
            if (W <= 0) continue;
            Fallback = OptIdx;
            Cumulative += W;
            if ((Int64)Roll <= Cumulative) return OptIdx;
        }
        if (Fallback > 0) return Fallback;
    }
    return 0;
}

static Bool ValidateForceCoreMaterial(Int32 TargetType, Int32 TargetGrade, RTItemDataRef CoreData) {
    if (!CoreData) return false;
    if (TargetType == 22 && CoreData->ItemType == RUNTIME_ITEM_TYPE_BIKE_FORCE_CORE) {
        return TargetGrade <= (Int32)CoreData->EnchantCodeLink ||
            (CoreData->EnchantCodeLink == 4 && TargetGrade <= 5);
    }
    if (CoreData->ItemType == RUNTIME_ITEM_TYPE_FORCE_CORE) {
        if (TargetType == 22 && TargetGrade < 13) return false;
        return GradeMatchesCoreRange(TargetGrade, CoreData->Grade, (Int32)CoreData->EnchantCodeLink);
    }
    return false;
}

Bool RTForceCoreAddSlotOption(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 ItemSlotIndex,
    Int32 CatalystSlotIndex,
    Int32 OptionScrollSlotIndex,
    Int32 ProtecterSlotIndex,
    UInt8 ForceCoreCount,
    const Int32* ForceCoreSlotIndices,
    Int32* Seed,
    UInt64* OutItemOptions,
    UInt8* OutScrollProtected
) {
    if (OutItemOptions) *OutItemOptions = 0;
    if (OutScrollProtected) *OutScrollProtected = 0;
    if (!Runtime || !Character || !ForceCoreSlotIndices) return false;
    if (ItemSlotIndex < 0 || ForceCoreCount == 0 || ForceCoreCount > 10) return false;

    RTItemSlotRef TargetSlot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, ItemSlotIndex);
    if (!TargetSlot) return false;
    Timestamp Now = GetTimestamp();
    if (RTItemDurationIsExpired(TargetSlot->ItemDuration, (Int64)Now)) return false;

    RTItemDataRef TargetData = RTRuntimeGetItemDataByIndex(Runtime, TargetSlot->Item.ID);
    if (!TargetData) return false;

    Int32 TargetType = TargetData->ItemType;
    Int32 TargetGrade = TargetData->Grade;
    Int32 TargetCategory = CategoryForTargetType(TargetType);
    if (TargetCategory == 0 || !RTForceCoreOptionFamilyName(TargetType, TargetGrade)) return false;

    Int32 SlotCount = 0, FilledSlots = 0;
    UInt8 O0 = 0, C0 = 0, O1 = 0, C1 = 0, Last = 0;
    DecodeSlotOptions(TargetSlot->ItemOptions, &SlotCount, &O0, &C0, &O1, &C1, &Last, &FilledSlots);
    if (SlotCount <= 0 || SlotCount > 3 || FilledSlots >= SlotCount) return false;

    Int64 AlzCost = LookupForceCoreCost(TargetGrade, FilledSlots);
    if (AlzCost < 0 || (Int64)Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] < AlzCost) return false;

    /* Validate Option Scroll / Catalyst / Protecter mutual exclusion and requirements */
    Bool UseScroll = (OptionScrollSlotIndex >= 0);
    Bool UseCatalyst = (CatalystSlotIndex >= 0);
    Bool UseProtecter = (ProtecterSlotIndex >= 0);
    if (UseScroll && UseCatalyst) return false;
    if (UseProtecter && !UseScroll) return false;

    UInt8 ScrollOptIndex = 0;
    if (UseScroll) {
        if (OptionScrollSlotIndex == ItemSlotIndex) return false;
        RTItemSlotRef ScrollSlot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, OptionScrollSlotIndex);
        if (!ScrollSlot || RTItemDurationIsExpired(ScrollSlot->ItemDuration, (Int64)Now)) return false;
        RTItemDataRef ScrollData = RTRuntimeGetItemDataByIndex(Runtime, ScrollSlot->Item.ID);
        if (!ScrollData || ScrollData->ItemType != RUNTIME_ITEM_TYPE_FORCE_CORE_ORDER_SHEET) return false;
        if (ScrollData->Options[0] != TargetCategory) return false;
        if (!GradeMatchesCoreRange(TargetGrade, ScrollData->Grade, (Int32)ScrollData->EnchantCodeLink)) return false;
        if (RTGetInventoryItemCount(ScrollData, ScrollSlot) < 1) return false;

        Int32 ForceCodeID = (Int32)RTQuestItemGetOptions(ScrollSlot->ItemOptions);
        if (TargetType == 7) ForceCodeID = MapOneHandToTwoHand(ForceCodeID);
        ScrollOptIndex = RTForceCoreFindOptionIndex(TargetType, TargetGrade, ForceCodeID, true);
        if (ScrollOptIndex == 0) return false;
    }

    if (UseProtecter) {
        if (ProtecterSlotIndex == ItemSlotIndex || ProtecterSlotIndex == OptionScrollSlotIndex) return false;
        RTItemSlotRef ProtSlot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, ProtecterSlotIndex);
        if (!ProtSlot || RTItemDurationIsExpired(ProtSlot->ItemDuration, (Int64)Now)) return false;
        RTItemDataRef ProtData = RTRuntimeGetItemDataByIndex(Runtime, ProtSlot->Item.ID);
        if (!ProtData || ProtData->ItemType != RUNTIME_ITEM_TYPE_OPTION_SCROLL_PROTECTER) return false;
        if (ProtData->Options[0] != TargetCategory) return false;
        if (!GradeMatchesCoreRange(TargetGrade, ProtData->Grade, (Int32)ProtData->EnchantCodeLink)) return false;
        if (RTGetInventoryItemCount(ProtData, ProtSlot) < 1) return false;
    }

    if (UseCatalyst) {
        if (CatalystSlotIndex == ItemSlotIndex) return false;
        RTItemSlotRef CatSlot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, CatalystSlotIndex);
        if (!CatSlot || RTItemDurationIsExpired(CatSlot->ItemDuration, (Int64)Now)) return false;
        RTItemDataRef CatData = RTRuntimeGetItemDataByIndex(Runtime, CatSlot->Item.ID);
        if (!CatData || RTNormalizeForceCoreItemType(CatData->ItemType) != RTNormalizeForceCoreItemType(TargetType)) return false;
    }

    /* Validate all Force Core slots & avoid double-counting shared slots */
    Int32 CoreUniqueSlots[10] = { 0 };
    Int64 CoreNeedCounts[10] = { 0 };
    Int32 CoreUniqueCount = 0;

    for (UInt8 i = 0; i < ForceCoreCount; i++) {
        Int32 CoreSlotIdx = ForceCoreSlotIndices[i];
        if (CoreSlotIdx < 0 || CoreSlotIdx == ItemSlotIndex ||
            CoreSlotIdx == CatalystSlotIndex || CoreSlotIdx == OptionScrollSlotIndex || CoreSlotIdx == ProtecterSlotIndex) {
            return false;
        }

        Int32 Existing = -1;
        for (Int32 u = 0; u < CoreUniqueCount; u++) {
            if (CoreUniqueSlots[u] == CoreSlotIdx) {
                Existing = u;
                break;
            }
        }
        if (Existing >= 0) {
            CoreNeedCounts[Existing]++;
        } else {
            CoreUniqueSlots[CoreUniqueCount] = CoreSlotIdx;
            CoreNeedCounts[CoreUniqueCount] = 1;
            CoreUniqueCount++;
        }
    }

    for (Int32 u = 0; u < CoreUniqueCount; u++) {
        RTItemSlotRef CoreSlot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, CoreUniqueSlots[u]);
        if (!CoreSlot || RTItemDurationIsExpired(CoreSlot->ItemDuration, (Int64)Now)) return false;
        RTItemDataRef CoreData = RTRuntimeGetItemDataByIndex(Runtime, CoreSlot->Item.ID);
        if (!ValidateForceCoreMaterial(TargetType, TargetGrade, CoreData)) return false;
        if (RTGetInventoryItemCount(CoreData, CoreSlot) < CoreNeedCounts[u]) return false;
    }

    /* Compute success rate and pre-check random pool availability BEFORE consuming materials */
    UInt8 RandomChosenOptIndex = 0;
    if (!UseScroll) {
        RandomChosenOptIndex = RollRandomForceOptionIndex(TargetType, TargetGrade, UseCatalyst, Seed);
        if (RandomChosenOptIndex == 0) return false;
    }

    Int32 NormType = RTNormalizeForceCoreItemType(TargetType);
    Int32 SameOptCount = 0;
    if (UseScroll && (TargetType == 22 || TargetType == 17 || NormType == 190)) {
        SameOptCount = CountMatchingOptionSlots(TargetSlot->ItemOptions, ScrollOptIndex);
        if (SameOptCount > 2) SameOptCount = 2;
    }

    Int64 BaseRate = LookupForceCoreRate(TargetType, FilledSlots, (Int32)TargetSlot->Item.UpgradeLevel, SameOptCount);
    Int64 CoreBonus = kRTForceCoreBonusDefault;
    if (TargetType == 22 && SameOptCount > 0) CoreBonus = kRTForceCoreBonusBikeSameOp;
    else if (NormType == 190 || SameOptCount > 0) CoreBonus = kRTForceCoreBonusEmblemSameOp;
    Int64 TotalRate = BaseRate + (Int64)ForceCoreCount * CoreBonus;
    if (TotalRate > 1000000000LL) TotalRate = 1000000000LL;
    if (TotalRate < 0) TotalRate = 0;

    /* Consume Alz, Force Cores, Catalyst, Protecter */
    Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] -= (UInt64)AlzCost;
    for (Int32 u = 0; u < CoreUniqueCount; u++) {
        RTConsumeInventoryItemCount(Runtime, Character, (UInt16)CoreUniqueSlots[u], CoreNeedCounts[u]);
    }
    if (UseCatalyst) RTConsumeInventoryItemCount(Runtime, Character, (UInt16)CatalystSlotIndex, 1);
    if (UseProtecter) RTConsumeInventoryItemCount(Runtime, Character, (UInt16)ProtecterSlotIndex, 1);

    Int32 DummySeed = 1;
    Int32* Rng = Seed ? Seed : &DummySeed;
    Bool Succeeded = (Int64)RandomRange(Rng, 1, 1000000000) <= TotalRate;

    if (Succeeded) {
        if (UseScroll) RTConsumeInventoryItemCount(Runtime, Character, (UInt16)OptionScrollSlotIndex, 1);
        TargetSlot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, ItemSlotIndex);
        if (!TargetSlot) return false;
        UInt8 OptIndex = UseScroll ? ScrollOptIndex : RandomChosenOptIndex;
        TargetSlot->ItemOptions = PackAddedSlotOption(TargetSlot->ItemOptions, SlotCount, OptIndex);
        if (OutScrollProtected) *OutScrollProtected = 0;
    } else {
        if (UseScroll && UseProtecter) {
            if (OutScrollProtected) *OutScrollProtected = 1;
        } else {
            if (UseScroll) RTConsumeInventoryItemCount(Runtime, Character, (UInt16)OptionScrollSlotIndex, 1);
            if (OutScrollProtected) *OutScrollProtected = 0;
        }
        TargetSlot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, ItemSlotIndex);
    }

    if (OutItemOptions && TargetSlot) *OutItemOptions = TargetSlot->ItemOptions;
    return TargetSlot != NULL;
}
