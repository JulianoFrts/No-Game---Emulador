#include "StackSplit.h"

Int32 StackSplitOversized(RTRuntimeRef Runtime, struct _RTItemSlot* Slots, UInt32* Count, Int32 Capacity, Int32 SlotLimit) {
    if (!Slots || !Count || Capacity <= 0 || SlotLimit <= 0 || (Int32)*Count > Capacity) return 0;
    static Bool Used[1024];
    if (SlotLimit > 1024) SlotLimit = 1024;
    memset(Used, 0, sizeof(Used));
    for (UInt32 Index = 0; Index < *Count; Index++) if (Slots[Index].SlotIndex < 1024) Used[Slots[Index].SlotIndex] = true;

    Int32 Created = 0, NextFree = 0;
    UInt32 Original = *Count;
    for (UInt32 Index = 0; Index < Original; Index++) {
        RTItemDataRef Data = RTRuntimeGetItemDataByIndex(Runtime, Slots[Index].Item.ID);
        /* Nucleo do Caos ja foi empilhavel aqui (Options = quantidade). No oficial e um item por slot com Options 0 (a Medalha
           de Honra so conta assim): cada unidade vira um slot proprio. */
        if (Data && Data->MaxStackSize <= 1 && Data->ItemType == RUNTIME_ITEM_TYPE_CHAOS_CORE && Slots[Index].ItemOptions > 0) {
            UInt64 Remaining = Slots[Index].ItemOptions - 1;
            Slots[Index].ItemOptions = 0;
            while (Remaining > 0) {
                while (NextFree < SlotLimit && Used[NextFree]) NextFree++;
                if (NextFree >= SlotLimit || (Int32)*Count >= Capacity) break;
                struct _RTItemSlot Part = Slots[Index];
                Part.SlotIndex = (UInt16)NextFree;
                Used[NextFree] = true;
                Slots[(*Count)++] = Part;
                Remaining--;
                Created++;
            }
            if (Remaining > 0) Slots[Index].ItemOptions = Remaining + 1; /* sem espaco: o resto continua empilhado */
            continue;
        }
        if (!Data || Data->MaxStackSize <= 1) continue;
        if (Data->ItemType == RUNTIME_ITEM_TYPE_QUEST_S ||
            Data->ItemType == RUNTIME_ITEM_TYPE_QUEST_N ||
            RTItemTypeHasLowCount(Data->ItemType)) continue;
        UInt64 CountMask = RTItemStackCountMask(Data->ItemType);
        UInt64 Options = Slots[Index].ItemOptions & ~CountMask;
        UInt64 Units = Slots[Index].ItemOptions & CountMask;
        UInt64 Max = MIN((UInt64)Data->MaxStackSize, CountMask);
        if (Units <= Max) continue;

        UInt64 Remaining = Units - Max;
        while (Remaining > 0) {
            while (NextFree < SlotLimit && Used[NextFree]) NextFree++;
            if (NextFree >= SlotLimit || (Int32)*Count >= Capacity) break;
            struct _RTItemSlot Part = Slots[Index];
            Part.SlotIndex = (UInt16)NextFree;
            UInt64 PartCount = MIN(Remaining, Max);
            Part.ItemOptions = Options | PartCount;
            Remaining -= PartCount;
            Used[NextFree] = true;
            Slots[(*Count)++] = Part;
            Created++;
        }
        Slots[Index].ItemOptions = Options | (Max + Remaining); /* sem espaco: o resto continua na pilha original */
    }

    for (UInt32 Index = 1; Index < *Count; Index++) {
        struct _RTItemSlot Value = Slots[Index];
        Int32 Previous = (Int32)Index - 1;
        while (Previous >= 0 && Slots[Previous].SlotIndex > Value.SlotIndex) { Slots[Previous + 1] = Slots[Previous]; Previous--; }
        Slots[Previous + 1] = Value;
    }
    return Created;
}
