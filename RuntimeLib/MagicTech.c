#include "MagicTech.h"
#include "MagicTechData.h"
#include "Character.h"
#include "Inventory.h"
#include "Runtime.h"
#include <string.h>

static const struct _RTMagicTechGradeInfo* FindGradeInfo(Int32 ArtifactGrade) {
    for (size_t Index = 0; Index < sizeof(kRTMagicTechGrades) / sizeof(kRTMagicTechGrades[0]); Index++) {
        if (kRTMagicTechGrades[Index].Grade == ArtifactGrade) return &kRTMagicTechGrades[Index];
    }
    return NULL;
}

static const struct _RTMagicTechUpgradeInfo* FindUpgradeInfo(Int32 ArtifactGrade, Int32 Level) {
    for (size_t Index = 0; Index < sizeof(kRTMagicTechUpgrades) / sizeof(kRTMagicTechUpgrades[0]); Index++) {
        if (kRTMagicTechUpgrades[Index].Grade == ArtifactGrade && kRTMagicTechUpgrades[Index].Level == Level) {
            return &kRTMagicTechUpgrades[Index];
        }
    }
    return NULL;
}

static Int32 FindForceID(const struct _RTMagicTechPoolEntry* Pool, size_t PoolCount, Int32 Grade, Int32 SlotNum, Int32 OptID) {
    for (size_t Index = 0; Index < PoolCount; Index++) {
        if (Pool[Index].Grade == Grade && Pool[Index].SlotNum == SlotNum && Pool[Index].OptID == OptID) {
            return Pool[Index].ForceID;
        }
    }
    return 0;
}

static Int32 LookupOptValue(Int32 ForceID, Int32 Level) {
    if (ForceID <= 0 || Level < 1 || Level > 10) return 0;
    for (size_t Index = 0; Index < sizeof(kRTMagicTechOptValues) / sizeof(kRTMagicTechOptValues[0]); Index++) {
        if (kRTMagicTechOptValues[Index].ForceID == ForceID) {
            return kRTMagicTechOptValues[Index].Values[Level];
        }
    }
    return 0;
}

static UInt8 GetUniqueByte(UInt64 Raw, UInt8 SlotIndex) {
    return (UInt8)((Raw >> (SlotIndex * 8)) & 0xFFU);
}

static UInt64 SetUniqueByte(UInt64 Raw, UInt8 SlotIndex, UInt8 Value) {
    Int32 Shift = SlotIndex * 8;
    Raw &= ~(0xFFULL << Shift);
    Raw |= ((UInt64)Value) << Shift;
    return Raw;
}

static Void GetAssembleBytes(UInt64 Raw, UInt8 SlotIndex, UInt8* OutOptByte, UInt8* OutTuneByte) {
    Int32 Shift = 24 + SlotIndex * 16;
    *OutOptByte = (UInt8)((Raw >> Shift) & 0xFFU);
    *OutTuneByte = (UInt8)((Raw >> (Shift + 8)) & 0xFFU);
}

static UInt64 SetAssembleBytes(UInt64 Raw, UInt8 SlotIndex, UInt8 OptByte, UInt8 TuneByte) {
    Int32 Shift = 24 + SlotIndex * 16;
    Raw &= ~(0xFFFFULL << Shift);
    Raw |= ((UInt64)OptByte) << Shift;
    Raw |= ((UInt64)TuneByte) << (Shift + 8);
    return Raw;
}

static UInt8 RollAssembleOptID(Int32 Grade, UInt8 SlotNum, UInt8 ExcludeOptID, Int32* Seed) {
    Int32 TotalWeight = 0;
    for (size_t Index = 0; Index < sizeof(kRTMagicTechAssemblePool) / sizeof(kRTMagicTechAssemblePool[0]); Index++) {
        const struct _RTMagicTechPoolEntry* E = &kRTMagicTechAssemblePool[Index];
        if (E->Grade == Grade && E->SlotNum == (Int32)SlotNum && E->OptID != (Int32)ExcludeOptID) {
            TotalWeight += E->Rate;
        }
    }
    if (TotalWeight <= 0) {
        ExcludeOptID = 0;
        for (size_t Index = 0; Index < sizeof(kRTMagicTechAssemblePool) / sizeof(kRTMagicTechAssemblePool[0]); Index++) {
            const struct _RTMagicTechPoolEntry* E = &kRTMagicTechAssemblePool[Index];
            if (E->Grade == Grade && E->SlotNum == (Int32)SlotNum) TotalWeight += E->Rate;
        }
    }
    if (TotalWeight <= 0) return 0;

    Int32 Roll = RandomRange(Seed, 1, TotalWeight);
    Int32 Cumulative = 0;
    UInt8 Fallback = 0;
    for (size_t Index = 0; Index < sizeof(kRTMagicTechAssemblePool) / sizeof(kRTMagicTechAssemblePool[0]); Index++) {
        const struct _RTMagicTechPoolEntry* E = &kRTMagicTechAssemblePool[Index];
        if (E->Grade != Grade || E->SlotNum != (Int32)SlotNum || E->OptID == (Int32)ExcludeOptID) continue;
        Fallback = (UInt8)E->OptID;
        Cumulative += E->Rate;
        if (Roll <= Cumulative) return (UInt8)E->OptID;
    }
    return Fallback;
}

static RTItemSlotRef ResolveArtifactSlot(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt16 InventorySlotIndex,
    const struct _RTMagicTechGradeInfo** OutInfo
) {
    *OutInfo = NULL;
    if (!Runtime || !Character) return NULL;
    RTItemSlotRef Slot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, (Int32)InventorySlotIndex);
    if (!Slot) return NULL;
    RTItemDataRef ItemData = RTRuntimeGetItemDataByIndex(Runtime, Slot->Item.ID);
    if (!ItemData) return NULL;
    Int32 Grade = RTMagicTechGetGrade((UInt32)Slot->Item.ID, ItemData->ItemType, ItemData->Grade);
    const struct _RTMagicTechGradeInfo* Info = FindGradeInfo(Grade);
    if (!Info) return NULL;
    *OutInfo = Info;
    return Slot;
}

Int32 RTMagicTechGetGrade(UInt32 ItemID, Int32 ItemType, Int32 Grade) {
    UInt32 BaseID = ItemID & RUNTIME_ITEM_MASK_INDEX;
    if (ItemType == RUNTIME_MAGICTECH_ITEM_TYPE && Grade >= 1 && Grade <= 3) return Grade;
    if (BaseID == 33558178U) return 1;
    if (BaseID == 33558179U) return 2;
    if (BaseID == 33558180U) return 3;
    return 0;
}

Int32 RTMagicTechAssemble(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt16 InventorySlotIndex,
    UInt8 AssembleSlotIndex,
    Int32* Seed,
    UInt8* OutOptID
) {
    if (OutOptID) *OutOptID = 0;
    const struct _RTMagicTechGradeInfo* Info = NULL;
    RTItemSlotRef Slot = ResolveArtifactSlot(Runtime, Character, InventorySlotIndex, &Info);
    if (!Slot) return 4;
    if (AssembleSlotIndex >= (UInt8)Info->AssembleParts) return 7;

    UInt8 OptByte = 0, TuneByte = 0;
    GetAssembleBytes(Slot->ItemOptions, AssembleSlotIndex, &OptByte, &TuneByte);
    if ((OptByte & 0xF0U) != 0 || (OptByte & 0x0FU) != 0) return 7;

    const struct _RTMagicTechUpgradeInfo* AssembleCost = FindUpgradeInfo(Info->Grade, 0);
    if (!AssembleCost) return 4;
    if ((Int64)Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] < AssembleCost->Price) return 6;

    UInt8 RolledOptID = RollAssembleOptID(Info->Grade, AssembleSlotIndex, 0, Seed);
    if (!RolledOptID) return 4;

    Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] -= (UInt64)AssembleCost->Price;
    OptByte = (UInt8)(((RolledOptID & 0x0FU) << 4) | 1U);
    Slot->ItemOptions = SetAssembleBytes(Slot->ItemOptions, AssembleSlotIndex, OptByte, 0);
    if (OutOptID) *OutOptID = RolledOptID;
    return 1;
}

Int32 RTMagicTechUpgrade(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt16 InventorySlotIndex,
    UInt8 IsUnique,
    UInt8 PartSlotIndex,
    Int32* Seed
) {
    const struct _RTMagicTechGradeInfo* Info = NULL;
    RTItemSlotRef Slot = ResolveArtifactSlot(Runtime, Character, InventorySlotIndex, &Info);
    if (!Slot) return 5;

    if (IsUnique) {
        if (PartSlotIndex >= (UInt8)Info->UniqueParts) return 7;
        UInt8 Byte = GetUniqueByte(Slot->ItemOptions, PartSlotIndex);
        UInt8 OptID = (UInt8)(Byte >> 4);
        UInt8 Level = (UInt8)(Byte & 0x0FU);
        if (OptID == 0) return 7;
        if ((Int32)Level >= Info->MaxLevel) return 8;
        const struct _RTMagicTechUpgradeInfo* Cost = FindUpgradeInfo(Info->Grade, (Int32)Level);
        if (!Cost) return 8;
        if ((Int64)Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] < Cost->Price) return 9;

        Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] -= (UInt64)Cost->Price;
        if (RandomRange(Seed, 1, 100) <= Cost->SuccessRate) {
            Slot->ItemOptions = SetUniqueByte(Slot->ItemOptions, PartSlotIndex, (UInt8)((OptID << 4) | ((Level + 1) & 0x0FU)));
            return 1;
        }
        return 2;
    }

    if (PartSlotIndex >= (UInt8)Info->AssembleParts) return 7;
    UInt8 OptByte = 0, TuneByte = 0;
    GetAssembleBytes(Slot->ItemOptions, PartSlotIndex, &OptByte, &TuneByte);
    UInt8 OptID = (UInt8)(OptByte >> 4);
    UInt8 Level = (UInt8)(OptByte & 0x0FU);
    if (OptID == 0 || Level == 0) return 7;
    if ((Int32)Level >= Info->MaxLevel) return 8;

    const struct _RTMagicTechUpgradeInfo* Cost = FindUpgradeInfo(Info->Grade, (Int32)Level);
    if (!Cost) return 8;
    if ((Int64)Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] < Cost->Price) return 9;

    Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] -= (UInt64)Cost->Price;
    if (RandomRange(Seed, 1, 100) <= Cost->SuccessRate) {
        OptByte = (UInt8)((OptID << 4) | ((Level + 1) & 0x0FU));
        Slot->ItemOptions = SetAssembleBytes(Slot->ItemOptions, PartSlotIndex, OptByte, TuneByte);
        return 1;
    }
    return 2;
}

static Int32 ConsumeTuningMaterials(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt32 MaterialID,
    Int32 RequiredCount,
    const UInt16* MaterialSlots,
    UInt32 MaterialCount
) {
    if (!MaterialSlots || MaterialCount == 0 || MaterialCount > 64) return 10;

    UInt16 SeenSlotIndices[64] = { 0 };
    Int64 SeenCounts[64] = { 0 };
    UInt32 UniqueCount = 0;
    Int64 TotalAvailable = 0;

    for (UInt32 Index = 0; Index < MaterialCount; Index++) {
        UInt16 SlotIndex = MaterialSlots[Index];
        RTItemSlotRef MatSlot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, (Int32)SlotIndex);
        if (!MatSlot) return 10;
        if ((MatSlot->Item.ID & RUNTIME_ITEM_MASK_INDEX) != MaterialID) return 10;

        Bool Duplicate = false;
        for (UInt32 U = 0; U < UniqueCount; U++) {
            if (SeenSlotIndices[U] == SlotIndex) {
                Duplicate = true;
                break;
            }
        }
        if (Duplicate) continue;

        Int64 Stack = MatSlot->ItemOptions > 0 ? (Int64)MatSlot->ItemOptions : 1;
        SeenSlotIndices[UniqueCount] = SlotIndex;
        SeenCounts[UniqueCount] = Stack;
        UniqueCount++;
        TotalAvailable += Stack;
    }

    if (TotalAvailable < (Int64)RequiredCount) return 10;

    Int64 Remaining = (Int64)RequiredCount;
    for (UInt32 Index = 0; Index < UniqueCount && Remaining > 0; Index++) {
        UInt16 SlotIndex = SeenSlotIndices[Index];
        RTItemSlotRef MatSlot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, (Int32)SlotIndex);
        if (!MatSlot) continue;
        Int64 Take = MIN(Remaining, SeenCounts[Index]);
        if (Take >= SeenCounts[Index]) {
            RTInventoryClearSlot(Runtime, &Character->InventoryInfo, (Int32)SlotIndex);
        } else {
            MatSlot->ItemOptions -= (UInt64)Take;
        }
        Remaining -= Take;
    }
    return 1;
}

Int32 RTMagicTechTuning(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt16 InventorySlotIndex,
    UInt8 AssembleSlotIndex,
    const UInt16* MaterialSlots,
    UInt32 MaterialCount,
    Int32* Seed,
    UInt8* OutOptID
) {
    if (OutOptID) *OutOptID = 0;
    const struct _RTMagicTechGradeInfo* Info = NULL;
    RTItemSlotRef Slot = ResolveArtifactSlot(Runtime, Character, InventorySlotIndex, &Info);
    if (!Slot) return 4;
    if (AssembleSlotIndex >= (UInt8)Info->AssembleParts) return 11;

    UInt8 OptByte = 0, TuneByte = 0;
    GetAssembleBytes(Slot->ItemOptions, AssembleSlotIndex, &OptByte, &TuneByte);
    UInt8 CurrentOptID = (UInt8)(OptByte >> 4);
    UInt8 Level = (UInt8)(OptByte & 0x0FU);
    UInt8 TuningCount = (UInt8)(TuneByte & 0x07U);
    if (CurrentOptID == 0 || Level == 0) return 11;
    if (TuningCount >= RUNTIME_MAGICTECH_MAX_TUNING_COUNT) return 9;
    if ((Int64)Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] < Info->TuningAlz) return 8;

    Int32 MatResult = ConsumeTuningMaterials(
        Runtime, Character, Info->TuningMaterialID, Info->TuningMaterialCount, MaterialSlots, MaterialCount);
    if (MatResult != 1) return MatResult;

    Slot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, (Int32)InventorySlotIndex);
    if (!Slot) return 4;

    UInt8 PendingOptID = RollAssembleOptID(Info->Grade, AssembleSlotIndex, CurrentOptID, Seed);
    if (!PendingOptID) return 4;

    Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] -= (UInt64)Info->TuningAlz;
    TuneByte = (UInt8)(((PendingOptID & 0x0FU) << 4) | ((TuningCount + 1) & 0x07U));
    Slot->ItemOptions = SetAssembleBytes(Slot->ItemOptions, AssembleSlotIndex, OptByte, TuneByte);
    if (OutOptID) *OutOptID = PendingOptID;
    return 1;
}

Int32 RTMagicTechTuningConfirm(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt16 InventorySlotIndex,
    UInt8 AssembleSlotIndex,
    UInt8 Apply
) {
    const struct _RTMagicTechGradeInfo* Info = NULL;
    RTItemSlotRef Slot = ResolveArtifactSlot(Runtime, Character, InventorySlotIndex, &Info);
    if (!Slot) return 4;
    if (AssembleSlotIndex >= (UInt8)Info->AssembleParts) return 11;

    UInt8 OptByte = 0, TuneByte = 0;
    GetAssembleBytes(Slot->ItemOptions, AssembleSlotIndex, &OptByte, &TuneByte);
    UInt8 PendingOptID = (UInt8)(TuneByte >> 4);
    UInt8 TuningCount = (UInt8)(TuneByte & 0x07U);
    UInt8 Level = (UInt8)(OptByte & 0x0FU);
    if (PendingOptID == 0 || Level == 0) return 11;

    if (Apply) OptByte = (UInt8)(((PendingOptID & 0x0FU) << 4) | Level);
    TuneByte = (UInt8)(TuningCount & 0x07U);
    Slot->ItemOptions = SetAssembleBytes(Slot->ItemOptions, AssembleSlotIndex, OptByte, TuneByte);
    return 1;
}

Bool RTMagicTechResetTuningCount(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt16 InventorySlotIndex,
    UInt16 AssembleSlotIndex
) {
    const struct _RTMagicTechGradeInfo* Info = NULL;
    RTItemSlotRef Slot = ResolveArtifactSlot(Runtime, Character, InventorySlotIndex, &Info);
    if (!Slot) return false;
    if (AssembleSlotIndex >= (UInt16)Info->AssembleParts) return false;

    UInt8 OptByte = 0, TuneByte = 0;
    GetAssembleBytes(Slot->ItemOptions, (UInt8)AssembleSlotIndex, &OptByte, &TuneByte);
    if ((TuneByte & 0x07U) == 0) return false;

    TuneByte &= 0xF0U;
    Slot->ItemOptions = SetAssembleBytes(Slot->ItemOptions, (UInt8)AssembleSlotIndex, OptByte, TuneByte);
    return true;
}

Int32 RTMagicTechGetItemEffects(
    UInt32 ItemID,
    Int32 ItemType,
    Int32 Grade,
    UInt64 ItemOptions,
    Int32* OutCodes,
    Int32* OutValues,
    Int32 Capacity
) {
    Int32 ArtifactGrade = RTMagicTechGetGrade(ItemID, ItemType, Grade);
    const struct _RTMagicTechGradeInfo* Info = FindGradeInfo(ArtifactGrade);
    if (!Info || !OutCodes || !OutValues || Capacity <= 0) return 0;

    Int32 Count = 0;
    for (UInt8 U = 0; U < (UInt8)Info->UniqueParts && U < RUNTIME_MAGICTECH_UNIQUE_SLOTS; U++) {
        UInt8 Byte = GetUniqueByte(ItemOptions, U);
        Int32 OptID = (Int32)(Byte >> 4);
        Int32 Level = (Int32)(Byte & 0x0FU);
        if (OptID <= 0 || Level <= 0) continue;
        Int32 ForceID = FindForceID(
            kRTMagicTechUniquePool, sizeof(kRTMagicTechUniquePool) / sizeof(kRTMagicTechUniquePool[0]),
            ArtifactGrade, (Int32)U, OptID);
        Int32 Value = LookupOptValue(ForceID, Level);
        if (ForceID > 0 && Value != 0 && Count < Capacity) {
            OutCodes[Count] = ForceID;
            OutValues[Count] = Value;
            Count++;
        }
    }

    for (UInt8 A = 0; A < (UInt8)Info->AssembleParts && A < RUNTIME_MAGICTECH_ASSEMBLE_SLOTS; A++) {
        UInt8 OptByte = 0, TuneByte = 0;
        GetAssembleBytes(ItemOptions, A, &OptByte, &TuneByte);
        Int32 OptID = (Int32)(OptByte >> 4);
        Int32 Level = (Int32)(OptByte & 0x0FU);
        if (OptID <= 0 || Level <= 0) continue;
        Int32 ForceID = FindForceID(
            kRTMagicTechAssemblePool, sizeof(kRTMagicTechAssemblePool) / sizeof(kRTMagicTechAssemblePool[0]),
            ArtifactGrade, (Int32)A, OptID);
        Int32 Value = LookupOptValue(ForceID, Level);
        if (ForceID > 0 && Value != 0 && Count < Capacity) {
            OutCodes[Count] = ForceID;
            OutValues[Count] = Value;
            Count++;
        }
    }

    return Count;
}
