#include "AwakenedAura.h"
#include "Buff.h"
#include "Character.h"
#include "Inventory.h"
#include "Runtime.h"
#include <string.h>

UInt32 RTAwakenedAuraEarnedPointsForTime(UInt32 AccumulatedTime) {
    UInt32 Clamped = MIN(AccumulatedTime, RUNTIME_AWAKENED_AURA_MAX_TIME);
    UInt32 Earned = 0;
    Int32 TierCount = (Int32)(sizeof(kRTAwakenedAuraPointTiers) / sizeof(kRTAwakenedAuraPointTiers[0]));
    for (Int32 Index = 0; Index < TierCount; Index++) {
        if (Clamped >= kRTAwakenedAuraPointTiers[Index].MaxTime) {
            Earned += kRTAwakenedAuraPointTiers[Index].RewardPoint;
        }
    }
    return Earned;
}

const struct _RTAwakenedAuraSlotDef* RTAwakenedAuraFindSlotDef(UInt8 Category, UInt8 SlotIndex) {
    Int32 Count = (Int32)(sizeof(kRTAwakenedAuraSlots) / sizeof(kRTAwakenedAuraSlots[0]));
    for (Int32 Index = 0; Index < Count; Index++) {
        if (kRTAwakenedAuraSlots[Index].Category == Category && kRTAwakenedAuraSlots[Index].SlotIndex == SlotIndex) {
            return &kRTAwakenedAuraSlots[Index];
        }
    }
    return NULL;
}

const struct _RTAwakenedAuraOptionDef* RTAwakenedAuraFindOptionDef(UInt8 Category, UInt8 SlotIndex, UInt8 Level) {
    Int32 Count = (Int32)(sizeof(kRTAwakenedAuraOptions) / sizeof(kRTAwakenedAuraOptions[0]));
    for (Int32 Index = 0; Index < Count; Index++) {
        if (kRTAwakenedAuraOptions[Index].Category == Category &&
            kRTAwakenedAuraOptions[Index].SlotIndex == SlotIndex &&
            kRTAwakenedAuraOptions[Index].Level == Level) {
            return &kRTAwakenedAuraOptions[Index];
        }
    }
    return NULL;
}

struct _RTAwakenedAuraSlot* RTAwakenedAuraFindSlot(struct _RTCharacterAwakenedAuraInfo* Info, UInt8 Category, UInt8 SlotIndex) {
    if (!Info) return NULL;
    UInt32 Count = MIN((UInt32)Info->SlotCount, RUNTIME_AWAKENED_AURA_MAX_SLOTS);
    for (UInt32 Index = 0; Index < Count; Index++) {
        if (Info->Slots[Index].Category == Category && Info->Slots[Index].SlotIndex == SlotIndex) {
            return &Info->Slots[Index];
        }
    }
    return NULL;
}

const struct _RTAwakenedAuraSlot* RTAwakenedAuraFindSlotConst(const struct _RTCharacterAwakenedAuraInfo* Info, UInt8 Category, UInt8 SlotIndex) {
    return RTAwakenedAuraFindSlot((struct _RTCharacterAwakenedAuraInfo*)Info, Category, SlotIndex);
}

UInt32 RTAwakenedAuraSpentPoints(const struct _RTCharacterAwakenedAuraInfo* Info) {
    if (!Info) return 0;
    UInt32 Spent = 0;
    UInt32 Count = MIN((UInt32)Info->SlotCount, RUNTIME_AWAKENED_AURA_MAX_SLOTS);
    for (UInt32 Index = 0; Index < Count; Index++) {
        const struct _RTAwakenedAuraSlot* Slot = &Info->Slots[Index];
        if (!Slot->IsOpen || Slot->Level == 0) continue;
        for (UInt8 Level = 1; Level <= Slot->Level; Level++) {
            const struct _RTAwakenedAuraOptionDef* Opt = RTAwakenedAuraFindOptionDef(Slot->Category, Slot->SlotIndex, Level);
            if (Opt) Spent += (UInt32)Opt->NeedPoint;
        }
    }
    return Spent;
}

Bool RTAwakenedAuraIsBonusActive(const struct _RTCharacterAwakenedAuraInfo* Info, UInt8 Category) {
    if (!Info || Category < 1 || Category > RUNTIME_AWAKENED_AURA_CATEGORY_COUNT) return false;
    Int32 CondCount = (Int32)(sizeof(kRTAwakenedAuraBonusConds) / sizeof(kRTAwakenedAuraBonusConds[0]));
    Bool HasCond = false;
    for (Int32 Index = 0; Index < CondCount; Index++) {
        if (kRTAwakenedAuraBonusConds[Index].Category != Category) continue;
        HasCond = true;
        const struct _RTAwakenedAuraSlot* Slot = RTAwakenedAuraFindSlotConst(Info, Category, kRTAwakenedAuraBonusConds[Index].ConditionSlotIndex);
        if (!Slot || !Slot->IsOpen || Slot->Level < kRTAwakenedAuraBonusConds[Index].ConditionLevel) {
            return false;
        }
    }
    return HasCond;
}

static Void AwakenedAuraApplySingleForce(RTCharacterRef Character, Int32 ForceID, Int32 Value) {
    if (!Value) return;
    if (ForceID == 1) Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] += Value;
    else if (ForceID == 2) Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_MAX] += Value;
    else RTApplyForceEffect(Character->Attributes.Values, ForceID, Value);
}

Void RTAwakenedAuraApplyAttributes(RTRuntimeRef Runtime, RTCharacterRef Character) {
    (void)Runtime;
    if (!Character) return;
    const struct _RTCharacterAwakenedAuraInfo* Info = &Character->AwakenedAuraInfo;
    UInt32 Count = MIN((UInt32)Info->SlotCount, RUNTIME_AWAKENED_AURA_MAX_SLOTS);
    Bool CategoryBonus[RUNTIME_AWAKENED_AURA_CATEGORY_COUNT + 1] = { false };
    for (UInt8 Category = 1; Category <= RUNTIME_AWAKENED_AURA_CATEGORY_COUNT; Category++) {
        CategoryBonus[Category] = RTAwakenedAuraIsBonusActive(Info, Category);
    }

    for (UInt32 Index = 0; Index < Count; Index++) {
        const struct _RTAwakenedAuraSlot* Slot = &Info->Slots[Index];
        if (!Slot->IsOpen || Slot->Level == 0) continue;

        const struct _RTAwakenedAuraOptionDef* Opt = RTAwakenedAuraFindOptionDef(Slot->Category, Slot->SlotIndex, Slot->Level);
        if (Opt) {
            AwakenedAuraApplySingleForce(Character, Opt->ForceID, Opt->Value);
        }

        if (Slot->Category >= 1 && Slot->Category <= RUNTIME_AWAKENED_AURA_CATEGORY_COUNT && CategoryBonus[Slot->Category]) {
            Int32 BonusCount = (Int32)(sizeof(kRTAwakenedAuraBonusValues) / sizeof(kRTAwakenedAuraBonusValues[0]));
            for (Int32 B = 0; B < BonusCount; B++) {
                if (kRTAwakenedAuraBonusValues[B].Category == Slot->Category &&
                    kRTAwakenedAuraBonusValues[B].SlotIndex == Slot->SlotIndex) {
                    AwakenedAuraApplySingleForce(Character, kRTAwakenedAuraBonusValues[B].ForceID, kRTAwakenedAuraBonusValues[B].Value);
                }
            }
        }
    }
}

static Bool CheckSlotPrerequisites(const struct _RTCharacterAwakenedAuraInfo* Info, const struct _RTAwakenedAuraSlotDef* Def) {
    if (Def->ReqLevelSum == 0) return true;
    UInt32 LevelSum = 0;
    for (Int32 Index = 0; Index < 3; Index++) {
        if (Def->ReqSlots[Index] == 0) continue;
        const struct _RTAwakenedAuraSlot* ReqSlot = RTAwakenedAuraFindSlotConst(Info, Def->Category, Def->ReqSlots[Index]);
        if (!ReqSlot || !ReqSlot->IsOpen) return false;
        LevelSum += ReqSlot->Level;
    }
    return LevelSum >= Def->ReqLevelSum;
}

static Bool CanConsumeAuraMaterials(
    RTRuntimeRef Runtime,
    RTCharacterInventoryInfoRef Inventory,
    UInt32 RequiredItemID,
    Int32 RequiredCount,
    UInt16 SlotCount,
    const UInt16* Slots
) {
    if (RequiredCount <= 0) return true;
    if (!Slots || SlotCount == 0) return false;

    Int64 Total = 0;
    for (UInt16 Index = 0; Index < SlotCount; Index++) {
        RTItemSlotRef ItemSlot = RTInventoryGetSlot(Runtime, Inventory, Slots[Index]);
        if (!ItemSlot) return false;
        if ((ItemSlot->Item.ID & RUNTIME_ITEM_MASK_INDEX) != (RequiredItemID & RUNTIME_ITEM_MASK_INDEX)) return false;

        RTItemDataRef ItemData = RTRuntimeGetItemDataByIndex(Runtime, ItemSlot->Item.ID);
        Int64 Stack = (ItemData && ItemData->MaxStackSize <= 1) ? 1 : (ItemSlot->ItemOptions > 0 ? (Int64)ItemSlot->ItemOptions : 1);
        Total += Stack;
    }
    return Total >= RequiredCount;
}

static Void ConsumeAuraMaterials(
    RTRuntimeRef Runtime,
    RTCharacterInventoryInfoRef Inventory,
    UInt32 RequiredItemID,
    Int32 RequiredCount,
    UInt16 SlotCount,
    const UInt16* Slots
) {
    Int64 Remaining = RequiredCount;
    for (UInt16 Index = 0; Index < SlotCount && Remaining > 0; Index++) {
        RTItemSlotRef ItemSlot = RTInventoryGetSlot(Runtime, Inventory, Slots[Index]);
        if (!ItemSlot) continue;
        if ((ItemSlot->Item.ID & RUNTIME_ITEM_MASK_INDEX) != (RequiredItemID & RUNTIME_ITEM_MASK_INDEX)) continue;

        RTItemDataRef ItemData = RTRuntimeGetItemDataByIndex(Runtime, ItemSlot->Item.ID);
        Int64 Stack = (ItemData && ItemData->MaxStackSize <= 1) ? 1 : (ItemSlot->ItemOptions > 0 ? (Int64)ItemSlot->ItemOptions : 1);
        Int64 Take = MIN(Remaining, Stack);
        if (ItemData && ItemData->MaxStackSize <= 1) {
            RTInventoryClearSlot(Runtime, Inventory, ItemSlot->SlotIndex);
        } else {
            Int64 NewStack = Stack - Take;
            if (NewStack < 1) RTInventoryClearSlot(Runtime, Inventory, ItemSlot->SlotIndex);
            else ItemSlot->ItemOptions = (UInt64)NewStack;
        }
        Remaining -= Take;
    }
}

Bool RTAwakenedAuraOpenSlot(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt8 Category,
    UInt8 SlotIndex,
    UInt16 Mat1Count,
    UInt16 Mat2Count,
    const UInt16* InvSlots
) {
    if (!Runtime || !Character) return false;
    const struct _RTAwakenedAuraSlotDef* Def = RTAwakenedAuraFindSlotDef(Category, SlotIndex);
    if (!Def) return false;

    struct _RTCharacterAwakenedAuraInfo* Info = &Character->AwakenedAuraInfo;
    struct _RTAwakenedAuraSlot* Existing = RTAwakenedAuraFindSlot(Info, Category, SlotIndex);
    if (Existing && Existing->IsOpen) return false;
    if (Info->SlotCount >= RUNTIME_AWAKENED_AURA_MAX_SLOTS) return false;
    if (!CheckSlotPrerequisites(Info, Def)) return false;

    UInt32 TotalSlotArgs = (UInt32)Mat1Count + (UInt32)Mat2Count;
    if (TotalSlotArgs > 0 && !InvSlots) return false;
    for (UInt32 i = 0; i < TotalSlotArgs; i++) {
        for (UInt32 j = i + 1; j < TotalSlotArgs; j++) {
            if (InvSlots[i] == InvSlots[j]) return false;
        }
    }

    const UInt16* Mat1Slots = InvSlots;
    const UInt16* Mat2Slots = InvSlots ? (InvSlots + Mat1Count) : NULL;

    if (!CanConsumeAuraMaterials(Runtime, &Character->InventoryInfo, Def->MaterialItemID[0], Def->MaterialCount[0], Mat1Count, Mat1Slots)) return false;
    if (!CanConsumeAuraMaterials(Runtime, &Character->InventoryInfo, Def->MaterialItemID[1], Def->MaterialCount[1], Mat2Count, Mat2Slots)) return false;

    ConsumeAuraMaterials(Runtime, &Character->InventoryInfo, Def->MaterialItemID[0], Def->MaterialCount[0], Mat1Count, Mat1Slots);
    ConsumeAuraMaterials(Runtime, &Character->InventoryInfo, Def->MaterialItemID[1], Def->MaterialCount[1], Mat2Count, Mat2Slots);

    if (Existing) {
        Existing->IsOpen = 1;
        Existing->Level = 0;
    } else {
        struct _RTAwakenedAuraSlot* Slot = &Info->Slots[Info->SlotCount++];
        Slot->Category = Category;
        Slot->SlotIndex = SlotIndex;
        Slot->IsOpen = 1;
        Slot->Level = 0;
    }

    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
    return true;
}

Bool RTAwakenedAuraLevelUpSlot(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    UInt8 Category,
    UInt8 SlotIndex
) {
    if (!Runtime || !Character) return false;
    const struct _RTAwakenedAuraSlotDef* Def = RTAwakenedAuraFindSlotDef(Category, SlotIndex);
    if (!Def) return false;

    struct _RTCharacterAwakenedAuraInfo* Info = &Character->AwakenedAuraInfo;
    struct _RTAwakenedAuraSlot* Slot = RTAwakenedAuraFindSlot(Info, Category, SlotIndex);
    if (!Slot || !Slot->IsOpen) return false;
    if (Slot->Level >= Def->MaxLevel) return false;

    const struct _RTAwakenedAuraOptionDef* NextOpt = RTAwakenedAuraFindOptionDef(Category, SlotIndex, (UInt8)(Slot->Level + 1));
    if (!NextOpt) return false;
    if (Info->Points < (UInt32)NextOpt->NeedPoint) return false;

    Info->Points -= (UInt32)NextOpt->NeedPoint;
    Slot->Level += 1;
    RTCharacterInitializeAttributes(Runtime, Character);
    return true;
}

Int32 RTAwakenedAuraReset(struct _RTCharacterAwakenedAuraInfo* Info, Int32 Category) {
    if (!Info || Category < 0 || Category > RUNTIME_AWAKENED_AURA_CATEGORY_COUNT) return 0;
    Int32 Cleared = 0;
    UInt32 Count = MIN((UInt32)Info->SlotCount, RUNTIME_AWAKENED_AURA_MAX_SLOTS);
    for (UInt32 Index = 0; Index < Count; Index++) {
        struct _RTAwakenedAuraSlot* Slot = &Info->Slots[Index];
        if (!Slot->IsOpen || Slot->Level == 0) continue;
        if (Category != 0 && Slot->Category != (UInt8)Category) continue;
        Slot->Level = 0;
        Cleared += 1;
    }
    if (Cleared > 0) {
        UInt32 Earned = RTAwakenedAuraEarnedPointsForTime(Info->AccumulatedTime);
        UInt32 Spent = RTAwakenedAuraSpentPoints(Info);
        Info->Points = Earned > Spent ? (Earned - Spent) : 0;
    }
    return Cleared;
}

Bool RTAwakenedAuraAdvanceTime(struct _RTCharacterAwakenedAuraInfo* Info, UInt32 DeltaSeconds, Bool* OutPointsChanged) {
    if (OutPointsChanged) *OutPointsChanged = false;
    if (!Info || !DeltaSeconds) return false;
    if (Info->AccumulatedTime >= RUNTIME_AWAKENED_AURA_MAX_TIME) return false;

    UInt32 OldEarned = RTAwakenedAuraEarnedPointsForTime(Info->AccumulatedTime);
    UInt32 NextTime = Info->AccumulatedTime + DeltaSeconds;
    if (NextTime > RUNTIME_AWAKENED_AURA_MAX_TIME) NextTime = RUNTIME_AWAKENED_AURA_MAX_TIME;
    if (NextTime == Info->AccumulatedTime) return false;

    Info->AccumulatedTime = NextTime;
    UInt32 NewEarned = RTAwakenedAuraEarnedPointsForTime(Info->AccumulatedTime);
    if (NewEarned > OldEarned) {
        Info->Points += (NewEarned - OldEarned);
        if (OutPointsChanged) *OutPointsChanged = true;
    }
    return true;
}
