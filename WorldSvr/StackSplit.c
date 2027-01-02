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
        /* Os nucleos ja foram empilhaveis aqui (Options = quantidade, ate 999). No oficial e um item por slot com Options 0 (a
           Medalha de Honra e o Pedido so contam assim): cada unidade vira um slot proprio. */
        if (Data && Data->MaxStackSize <= 1 && RTItemTypeIsCore((UInt32)Data->ItemType) &&
            Slots[Index].ItemOptions > 0 && Slots[Index].ItemOptions <= 999) {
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
        /* Itens de evento: as opcoes trazem o numero do item (Rudolph 0x403d70, Presente 15730), nao a quantidade. Dividir criou 332
           pilhas falsas a partir de um Rudolph. */
        if (RTItemTypeHasEventCount(Data->ItemType) || Data->ItemType == RUNTIME_ITEM_TYPE_EVENT_LOTTERY) continue;
        UInt64 CountMask = RTItemStackCountMask(Data->ItemType);
        UInt64 Options = Slots[Index].ItemOptions & ~CountMask;
        UInt64 Units = Slots[Index].ItemOptions & CountMask;
        /* Nenhuma pilha passa de 16 bits: acima disso as opcoes sao outro dado (Pedra Divina de Selamento) */
        if (Units > 0xFFFFULL) continue;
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
