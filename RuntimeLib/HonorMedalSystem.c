#include "Character.h"
#include "HonorMedalSystem.h"
#include "Inventory.h"
#include "Runtime.h"

/* Medalha de Honra (honor_medal.enc EP42 + pool de sorteio do CabalOVA EP36).
   O .enc do cliente nao traz as chances: os grupos 1..5 usam Honor_medal_option_pool do honor_medal.scp oficial (EP36); os grupos
   6..9 (so EP42) sorteiam com chance igual entre as forcas que honor_medal_value lista para o grupo. */

struct HonorMedalPoolRow { Int32 Group; Int32 ForceID; Int32 Rate; };
static const struct HonorMedalPoolRow kHonorMedalPool[] = {
    { 1, 1, 80 }, { 1, 2, 80 }, { 1, 6, 80 }, { 1, 7, 80 }, { 1, 37, 110 }, { 1, 38, 110 }, { 1, 45, 50 }, { 1, 46, 50 },
    { 1, 47, 50 }, { 1, 73, 70 }, { 1, 74, 50 }, { 1, 36, 60 }, { 1, 79, 70 }, { 1, 78, 60 },
    { 2, 2, 80 }, { 2, 5, 80 }, { 2, 6, 90 }, { 2, 7, 90 }, { 2, 37, 120 }, { 2, 38, 120 }, { 2, 113, 70 }, { 2, 127, 60 },
    { 2, 39, 80 }, { 2, 98, 50 }, { 2, 112, 50 }, { 2, 71, 50 }, { 2, 72, 40 }, { 2, 8, 20 },
    { 3, 1, 80 }, { 3, 2, 80 }, { 3, 6, 70 }, { 3, 7, 70 }, { 3, 71, 50 }, { 3, 72, 30 }, { 3, 73, 50 }, { 3, 5, 80 },
    { 3, 78, 50 }, { 3, 113, 70 }, { 3, 98, 40 }, { 3, 101, 80 }, { 3, 102, 80 }, { 3, 103, 80 }, { 3, 112, 40 }, { 3, 114, 20 },
    { 3, 79, 30 },
    { 4, 2, 80 }, { 4, 5, 80 }, { 4, 6, 90 }, { 4, 7, 90 }, { 4, 71, 50 }, { 4, 72, 30 }, { 4, 73, 50 }, { 4, 80, 20 },
    { 4, 112, 50 }, { 4, 113, 70 }, { 4, 128, 70 }, { 4, 127, 80 }, { 4, 129, 80 }, { 4, 130, 80 }, { 4, 131, 80 },
    { 5, 1, 110 }, { 5, 5, 90 }, { 5, 6, 70 }, { 5, 7, 70 }, { 5, 71, 60 }, { 5, 79, 50 }, { 5, 73, 120 }, { 5, 139, 20 },
    { 5, 81, 100 }, { 5, 113, 60 }, { 5, 127, 50 }, { 5, 83, 100 }, { 5, 85, 100 },
};

static Int32 HonorMedalSeed;

static RTDataHonorMedalValueMedalRef ValueRow(RTRuntimeRef Runtime, Int32 Category, Int32 Group, Int32 ForceID) {
    RTDataHonorMedalValueCategoryRef Values = RTRuntimeDataHonorMedalValueCategoryGet(Runtime->Context, Category);
    if (!Values) return NULL;
    for (Int32 Index = 0; Index < Values->HonorMedalValueMedalCount; Index++) {
        RTDataHonorMedalValueMedalRef Row = &Values->HonorMedalValueMedalList[Index];
        if (Row->Group == Group && Row->ForceID == ForceID) return Row;
    }
    return NULL;
}

Int32 RTHonorMedalGradeFromScore(RTRuntimeRef Runtime, Int32 Score) {
    RTDataHonorMedalScoreCategoryRef Category = RTRuntimeDataHonorMedalScoreCategoryGet(Runtime->Context, 0);
    if (!Category) return 1;
    Int32 Grade = 1;
    for (Int32 Index = 0; Index < Category->HonorMedalScoreMedalCount; Index++) {
        RTDataHonorMedalScoreMedalRef Row = &Category->HonorMedalScoreMedalList[Index];
        Grade = MAX(Grade, Row->Grade);
        if (Row->AccumulatedRequiredScore > Score) break;
    }
    return Grade;
}

Bool RTCharacterHonorMedalAddScore(RTRuntimeRef Runtime, RTCharacterRef Character, Int64 Score) {
    RTDataHonorMedalScoreCategoryRef Category = RTRuntimeDataHonorMedalScoreCategoryGet(Runtime->Context, 0);
    if (!Category || Score <= 0) return false;
    Int64 Max = 0;
    for (Int32 Index = 0; Index < Category->HonorMedalScoreMedalCount; Index++) {
        Max = MAX(Max, (Int64)Category->HonorMedalScoreMedalList[Index].AccumulatedRequiredScore);
    }
    if (Character->HonorMedalInfo.Score >= Max) return false;
    Character->HonorMedalInfo.Score = (Int32)MIN(Max, (Int64)Character->HonorMedalInfo.Score + Score);
    return true;
}

RTHonorMedalSlotRef RTCharacterHonorMedalFindSlot(RTCharacterRef Character, Int32 Category, Int32 Group, Int32 SlotIndex) {
    struct _RTCharacterHonorMedalInfo* Info = &Character->HonorMedalInfo;
    for (Int32 Index = 0; Index < Info->SlotCount && Index < RUNTIME_HONOR_MEDAL_MAX_SLOTS; Index++) {
        RTHonorMedalSlotRef Slot = &Info->Slots[Index];
        if (Slot->Category == Category && Slot->Group == Group && (Int32)Slot->SlotIndex == SlotIndex) return Slot;
    }
    return NULL;
}

/* Grupo liberado pelo grau atual e quantidade de slots dele */
static Int32 GroupSlotCount(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 Category, Int32 Group) {
    RTDataHonorMedalBasicCategoryRef Basic = RTRuntimeDataHonorMedalBasicCategoryGet(Runtime->Context, Category);
    RTDataHonorMedalBasicMedalRef Medal = Basic ? RTRuntimeDataHonorMedalBasicMedalGet(Basic, Group) : NULL;
    if (!Medal) return 0;
    if (RTHonorMedalGradeFromScore(Runtime, Character->HonorMedalInfo.Score) < Medal->MinGrade) return 0;
    RTDataHonorMedalSlotCountCategoryRef Counts = RTRuntimeDataHonorMedalSlotCountCategoryGet(Runtime->Context, Category);
    RTDataHonorMedalSlotCountMedalRef Count = Counts ? RTRuntimeDataHonorMedalSlotCountMedalGet(Counts, Group) : NULL;
    return Count ? Count->SlotCount : 0;
}

static Bool MaterialMatches(RTRuntimeRef Runtime, RTCharacterRef Character, UInt16 InventorySlot, UInt32 ItemID) {
    RTItemSlotRef Slot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, InventorySlot);
    return Slot && (UInt32)(Slot->Item.ID & RUNTIME_ITEM_MASK_INDEX) == (ItemID & RUNTIME_ITEM_MASK_INDEX);
}

Bool RTCharacterHonorMedalOpenSlot(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 Category, Int32 Group, Int32 SlotIndex,
    Int32 Count1, Int32 Count2, UInt16* MaterialSlots, const char** OutReason) {
    *OutReason = "";
    struct _RTCharacterHonorMedalInfo* Info = &Character->HonorMedalInfo;
    if (Info->SlotCount >= RUNTIME_HONOR_MEDAL_MAX_SLOTS) { *OutReason = "full"; return false; }
    Int32 SlotCount = GroupSlotCount(Runtime, Character, Category, Group);
    if (SlotIndex < 0 || SlotIndex >= SlotCount) { *OutReason = "slot"; return false; }
    if (RTCharacterHonorMedalFindSlot(Character, Category, Group, SlotIndex)) { *OutReason = "open"; return false; }

    /* Materiais do grupo na ordem do .enc: o 1o casa com Count1, o 2o com Count2 */
    RTDataHonorMedalSlotOpenCategoryRef Open = RTRuntimeDataHonorMedalSlotOpenCategoryGet(Runtime->Context, Category);
    if (!Open) { *OutReason = "data"; return false; }
    UInt32 NeedItem[2] = { 0, 0 };
    Int32 NeedCount[2] = { 0, 0 }, Found = 0;
    for (Int32 Index = 0; Index < Open->HonorMedalSlotOpenMedalCount && Found < 2; Index++) {
        if (Open->HonorMedalSlotOpenMedalList[Index].Group != Group) continue;
        NeedItem[Found] = Open->HonorMedalSlotOpenMedalList[Index].ItemID;
        NeedCount[Found] = Open->HonorMedalSlotOpenMedalList[Index].ItemCount;
        Found++;
    }
    if (Count1 != NeedCount[0] || Count2 != NeedCount[1]) { *OutReason = "count"; return false; }
    Int32 Total = Count1 + Count2;
    if (Total > RUNTIME_HONOR_MEDAL_MAX_MATERIALS) { *OutReason = "count"; return false; }
    for (Int32 Index = 0; Index < Total; Index++) {
        for (Int32 Other = 0; Other < Index; Other++) {
            if (MaterialSlots[Other] == MaterialSlots[Index]) { *OutReason = "duplicate"; return false; }
        }
        if (!MaterialMatches(Runtime, Character, MaterialSlots[Index], NeedItem[Index < Count1 ? 0 : 1])) { *OutReason = "material"; return false; }
    }

    /* Um slot por unidade; pilha antiga perde uma unidade */
    for (Int32 Index = 0; Index < Total; Index++) {
        RTItemSlotRef Slot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, MaterialSlots[Index]);
        RTItemDataRef Data = Slot ? RTRuntimeGetItemDataByIndex(Runtime, Slot->Item.ID) : NULL;
        if (Slot && Data && Data->MaxStackSize > 1 && Slot->ItemOptions > 1) Slot->ItemOptions -= 1;
        else RTInventoryClearSlot(Runtime, &Character->InventoryInfo, MaterialSlots[Index]);
    }

    RTHonorMedalSlotRef Slot = &Info->Slots[Info->SlotCount++];
    memset(Slot, 0, sizeof(*Slot));
    Slot->Category = (UInt8)Category;
    Slot->Group = (UInt8)Group;
    Slot->SlotIndex = (UInt32)SlotIndex;
    Slot->State = 1;
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
    return true;
}

static UInt32 RollForce(RTRuntimeRef Runtime, Int32 Category, Int32 Group) {
    if (!HonorMedalSeed) HonorMedalSeed = (Int32)GetTimestamp();
    Int32 Total = 0;
    for (Int32 Index = 0; Index < (Int32)(sizeof(kHonorMedalPool) / sizeof(kHonorMedalPool[0])); Index++) {
        if (kHonorMedalPool[Index].Group == Group) Total += kHonorMedalPool[Index].Rate;
    }
    if (Total > 0) {
        Int32 Roll = RandomRange(&HonorMedalSeed, 0, Total - 1);
        for (Int32 Index = 0; Index < (Int32)(sizeof(kHonorMedalPool) / sizeof(kHonorMedalPool[0])); Index++) {
            if (kHonorMedalPool[Index].Group != Group) continue;
            if (Roll < kHonorMedalPool[Index].Rate) return (UInt32)kHonorMedalPool[Index].ForceID;
            Roll -= kHonorMedalPool[Index].Rate;
        }
    }
    RTDataHonorMedalValueCategoryRef Values = RTRuntimeDataHonorMedalValueCategoryGet(Runtime->Context, Category);
    if (!Values) return 0;
    Int32 Count = 0;
    for (Int32 Index = 0; Index < Values->HonorMedalValueMedalCount; Index++) if (Values->HonorMedalValueMedalList[Index].Group == Group) Count++;
    if (Count <= 0) return 0;
    Int32 Pick = RandomRange(&HonorMedalSeed, 0, Count - 1);
    for (Int32 Index = 0; Index < Values->HonorMedalValueMedalCount; Index++) {
        if (Values->HonorMedalValueMedalList[Index].Group != Group) continue;
        if (Pick-- == 0) return (UInt32)Values->HonorMedalValueMedalList[Index].ForceID;
    }
    return 0;
}

Bool RTCharacterHonorMedalRollSlot(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 Category, Int32 Group, Int32 SlotIndex,
    UInt32* OutForceID, const char** OutReason) {
    *OutReason = "";
    RTHonorMedalSlotRef Slot = RTCharacterHonorMedalFindSlot(Character, Category, Group, SlotIndex);
    if (!Slot || Slot->State != 1) { *OutReason = "closed"; return false; }
    RTDataHonorMedalSlotPriceCategoryRef Prices = RTRuntimeDataHonorMedalSlotPriceCategoryGet(Runtime->Context, Category);
    RTDataHonorMedalSlotPriceMedalRef Price = Prices ? RTRuntimeDataHonorMedalSlotPriceMedalGet(Prices, Group) : NULL;
    if (!Price) { *OutReason = "data"; return false; }
    if (Character->Info.Ability.Point < Price->AP) { *OutReason = "ap"; return false; }
    if (Character->Info.Honor.Exp < (UInt64)Price->WarExp) { *OutReason = "wexp"; return false; }
    UInt32 ForceID = RollForce(Runtime, Category, Group);
    if (!ForceID) { *OutReason = "pool"; return false; }
    Character->Info.Ability.Point -= (UInt16)Price->AP;
    Character->Info.Honor.Exp -= (UInt64)Price->WarExp;
    Slot->ForceID = ForceID;
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
    *OutForceID = ForceID;
    return true;
}

static Int32 SealOptionForForce(RTRuntimeRef Runtime, UInt32 ForceID) {
    for (Int32 Index = 0; Index < Runtime->Context->HonorMedalSealCount; Index++) {
        if ((UInt32)Runtime->Context->HonorMedalSealList[Index].ForceID == ForceID) return Runtime->Context->HonorMedalSealList[Index].Option;
    }
    return 0;
}

Bool RTCharacterHonorMedalSeal(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 Group, Int32 InventorySlotIndex,
    Int32* OutResult, UInt64* OutOptions, const char** OutReason) {
    *OutReason = "";
    RTItemSlotRef Stone = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, InventorySlotIndex);
    RTItemDataRef Data = Stone ? RTRuntimeGetItemDataByIndex(Runtime, Stone->Item.ID) : NULL;
    if (!Data || Data->ItemType != RUNTIME_ITEM_TYPE_MEDAL_SEAL_STONE) { *OutReason = "stone"; return false; }
    RTDataHonorMedalSlotCountCategoryRef Counts = RTRuntimeDataHonorMedalSlotCountCategoryGet(Runtime->Context, 0);

    if (Group > 0) {
        if (Stone->ItemOptions != 0) { *OutReason = "stone_used"; return false; }
        RTDataHonorMedalSlotCountMedalRef Count = Counts ? RTRuntimeDataHonorMedalSlotCountMedalGet(Counts, Group) : NULL;
        if (!Count || Count->SlotCount > RUNTIME_HONOR_MEDAL_SEAL_SLOTS) { *OutReason = "group"; return false; }
        UInt64 Options = 0;
        Int32 Sealed = 0;
        for (Int32 Index = 0; Index < Count->SlotCount; Index++) {
            RTHonorMedalSlotRef Slot = RTCharacterHonorMedalFindSlot(Character, 0, Group, Index);
            if (!Slot || Slot->State != 1 || !Slot->ForceID) continue;
            Int32 Option = SealOptionForForce(Runtime, Slot->ForceID);
            if (!Option) continue;
            Options |= ((UInt64)Option & 0x3F) << (Index * 6);
            Sealed++;
        }
        if (!Sealed) { *OutReason = "empty"; return false; }
        for (Int32 Index = 0; Index < Count->SlotCount; Index++) {
            RTHonorMedalSlotRef Slot = RTCharacterHonorMedalFindSlot(Character, 0, Group, Index);
            if (Slot && ((Options >> (Index * 6)) & 0x3F)) Slot->ForceID = 0;
        }
        Options |= ((UInt64)Group & 0xF) << 60;
        Stone->ItemOptions = Options;
        *OutResult = 1;
        *OutOptions = Options;
    } else {
        Int32 SealGroup = (Int32)((Stone->ItemOptions >> 60) & 0xF);
        RTDataHonorMedalSlotCountMedalRef Count = Counts ? RTRuntimeDataHonorMedalSlotCountMedalGet(Counts, SealGroup) : NULL;
        if (SealGroup < 1 || !Count || Count->SlotCount > RUNTIME_HONOR_MEDAL_SEAL_SLOTS) { *OutReason = "stone_empty"; return false; }
        for (Int32 Index = 0; Index < Count->SlotCount; Index++) {
            Int32 Option = (Int32)((Stone->ItemOptions >> (Index * 6)) & 0x3F);
            if (!Option) continue;
            RTHonorMedalSlotRef Slot = RTCharacterHonorMedalFindSlot(Character, 0, SealGroup, Index);
            if (!Slot || Slot->State != 1 || Slot->ForceID) { *OutReason = "slot_busy"; return false; }
        }
        for (Int32 Index = 0; Index < Count->SlotCount; Index++) {
            Int32 Option = (Int32)((Stone->ItemOptions >> (Index * 6)) & 0x3F);
            if (!Option) continue;
            RTDataHonorMedalSealRef Seal = RTRuntimeDataHonorMedalSealGet(Runtime->Context, Option);
            RTHonorMedalSlotRef Slot = RTCharacterHonorMedalFindSlot(Character, 0, SealGroup, Index);
            if (Seal && Slot) Slot->ForceID = (UInt32)Seal->ForceID;
        }
        RTInventoryClearSlot(Runtime, &Character->InventoryInfo, InventorySlotIndex);
        *OutResult = 2;
        *OutOptions = 0;
    }
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
    return true;
}

Int32 RTCharacterHonorMedalResetGroup(RTCharacterRef Character, Int32 Category, Int32 Group) {
    struct _RTCharacterHonorMedalInfo* Info = &Character->HonorMedalInfo;
    Int32 Cleared = 0;
    for (Int32 Index = 0; Index < Info->SlotCount && Index < RUNTIME_HONOR_MEDAL_MAX_SLOTS; Index++) {
        RTHonorMedalSlotRef Slot = &Info->Slots[Index];
        if (Slot->Category != Category || Slot->Group != Group || !Slot->ForceID) continue;
        Slot->ForceID = 0;
        Cleared++;
    }
    return Cleared;
}

/* Valor pelo grau atual dentro do grupo (value1 = grau minimo do grupo ... value10 = maximo) */
Void RTCharacterApplyHonorMedalAttributes(RTRuntimeRef Runtime, RTCharacterRef Character) {
    if (!Runtime || !Runtime->Context || !Character) return;
    struct _RTCharacterHonorMedalInfo* Info = &Character->HonorMedalInfo;
    if (!Info->SlotCount) return;
    Int32 Grade = RTHonorMedalGradeFromScore(Runtime, Info->Score);
    for (Int32 Index = 0; Index < Info->SlotCount && Index < RUNTIME_HONOR_MEDAL_MAX_SLOTS; Index++) {
        RTHonorMedalSlotRef Slot = &Info->Slots[Index];
        if (Slot->State != 1 || !Slot->ForceID) continue;
        RTDataHonorMedalBasicCategoryRef Basic = RTRuntimeDataHonorMedalBasicCategoryGet(Runtime->Context, Slot->Category);
        RTDataHonorMedalBasicMedalRef Medal = Basic ? RTRuntimeDataHonorMedalBasicMedalGet(Basic, Slot->Group) : NULL;
        RTDataHonorMedalValueMedalRef Row = ValueRow(Runtime, Slot->Category, Slot->Group, (Int32)Slot->ForceID);
        if (!Medal || !Row || Grade < Medal->MinGrade) continue;
        Int32 Step = MIN(10, Grade - Medal->MinGrade + 1);
        const Int32 Values[10] = { Row->Value1, Row->Value2, Row->Value3, Row->Value4, Row->Value5,
            Row->Value6, Row->Value7, Row->Value8, Row->Value9, Row->Value10 };
        Int32 Value = Values[Step - 1];
        if (!Value) continue;
        if (Row->ForceID == 1) Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] += Value;
        else if (Row->ForceID == 2) Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_MAX] += Value;
        else RTApplyForceEffect(Character->Attributes.Values, Row->ForceID, Value);
    }
}
