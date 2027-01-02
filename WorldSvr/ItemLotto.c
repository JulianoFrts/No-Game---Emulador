#include "ItemLotto.h"

/* Tabelas de sorteio dos cubos (ItemLotto.h). Itens guardados na ordem do arquivo; a busca e linear (abrir um cubo e raro). */
struct _ItemLottoEntry {
    Int32 PoolID;
    UInt64 ItemID;
    UInt64 ItemOptions;
    Int32 DurationIndex;
    Int32 OptionPool;
    Int32 Rate;
};

static struct _ItemLottoEntry* Entries = NULL;
static Int32 EntryCount = 0;
static Int32 EntryCapacity = 0;
static Int32 PoolCount = 0;

Void ItemLottoReset(Void) {
    free(Entries);
    Entries = NULL;
    EntryCount = 0;
    EntryCapacity = 0;
    PoolCount = 0;
}

Bool ItemLottoAddItem(Int32 PoolID, UInt64 ItemID, UInt64 ItemOptions, Int32 DurationIndex, Int32 OptionPool, Int32 Rate) {
    if (PoolID < 0 || ItemID == 0 || Rate < 0) return false;
    if (EntryCount >= EntryCapacity) {
        Int32 Capacity = EntryCapacity ? EntryCapacity * 2 : 1024;
        struct _ItemLottoEntry* Grown = realloc(Entries, sizeof(struct _ItemLottoEntry) * Capacity);
        if (!Grown) return false;
        Entries = Grown;
        EntryCapacity = Capacity;
    }
    if (EntryCount == 0 || Entries[EntryCount - 1].PoolID != PoolID) PoolCount += 1;
    struct _ItemLottoEntry* Entry = &Entries[EntryCount++];
    Entry->PoolID = PoolID;
    Entry->ItemID = ItemID;
    Entry->ItemOptions = ItemOptions;
    Entry->DurationIndex = DurationIndex;
    Entry->OptionPool = OptionPool;
    Entry->Rate = Rate;
    return true;
}

Int32 ItemLottoPoolCount(Void) { return PoolCount; }
Int32 ItemLottoItemCount(Void) { return EntryCount; }

static Bool PoolExists(Int32 PoolID) {
    for (Int32 Index = 0; Index < EntryCount; Index += 1) if (Entries[Index].PoolID == PoolID) return true;
    return false;
}

Int32 ItemLottoPools(RTItemDataRef ItemData, Int32* Pools, Int32 Capacity) {
    /* Primeiros valores dos pares e depois os segundos, que so contam nos pacotes */
    static const Int32 PoolOptions[ITEM_LOTTO_MAX_DRAWS] = { 0, 4, 6, 8, 10, 1, 5, 7, 9, 11 };
    Int32 Count = 0;
    if (!ItemData) return 0;
    const Bool IsPack = ItemData->Options[ITEM_LOTTO_PACK_OPTION] == 1;
    const Int32 OptionCount = IsPack ? ITEM_LOTTO_MAX_DRAWS : ITEM_LOTTO_MAX_DRAWS / 2;
    for (Int32 Index = 0; Index < OptionCount && Count < Capacity; Index += 1) {
        Int32 Pool = ItemData->Options[PoolOptions[Index]];
        if (Pool <= 0) continue;
        /* Num pacote, uma tabela que falta no xml nao pode segurar os outros livros */
        if (IsPack && !PoolExists(Pool + ITEM_LOTTO_POOL_OFFSET)) {
            LogMessageFormat(LOG_LEVEL_ERROR, "ITEM LOTTO pool missing: item=%d pool=%d", ItemData->ItemID, Pool + ITEM_LOTTO_POOL_OFFSET);
            continue;
        }
        Pools[Count++] = Pool + ITEM_LOTTO_POOL_OFFSET;
    }
    return Count;
}

Bool ItemLottoDraw(RTRuntimeRef Runtime, Int32 PoolID, Int32* Seed, struct _RTItemSlot* Out) {
    Int64 Total = 0;
    Int32 Count = 0;
    for (Int32 Index = 0; Index < EntryCount; Index += 1) {
        if (Entries[Index].PoolID != PoolID) continue;
        Total += Entries[Index].Rate;
        Count += 1;
    }
    if (Count == 0) return false;

    /* Rate e a chance sobre INT32_MAX (a soma de cada tabela fica perto disso); sorteia sobre a soma real */
    Int64 Roll = Total > 0 ? ((Int64)Random(Seed) * Total) / ((Int64)INT32_MAX + 1) : Random(Seed) % Count;
    struct _ItemLottoEntry* Chosen = NULL;
    for (Int32 Index = 0; Index < EntryCount; Index += 1) {
        struct _ItemLottoEntry* Entry = &Entries[Index];
        if (Entry->PoolID != PoolID) continue;
        Chosen = Entry;
        if (Total > 0) {
            if (Roll < Entry->Rate) break;
            Roll -= Entry->Rate;
        } else {
            if (Roll == 0) break;
            Roll -= 1;
        }
    }
    if (!Chosen) return false;

    memset(Out, 0, sizeof(*Out));
    Out->Item.Serial = Chosen->ItemID;
    Out->ItemOptions = Chosen->ItemOptions;
    Out->ItemDuration.Serial = Chosen->DurationIndex > 0 ? RTItemDurationWord(Chosen->DurationIndex, 0) : 0;
    RTItemDataRef Data = Runtime ? RTRuntimeGetItemDataByIndex(Runtime, Out->Item.ID) : NULL;
    if (Runtime && !Data) return false;
    /* Item empilhavel sem quantidade nos dados: 1 (breaklee faz o mesmo) */
    if (Data && Data->MaxStackSize > 1 && Out->ItemOptions == 0) Out->ItemOptions = 1;
    return true;
}

static Int64 MaterialAmount(RTRuntimeRef Runtime, RTItemSlotRef Slot) {
    RTItemDataRef Data = RTRuntimeGetItemDataByIndex(Runtime, Slot->Item.ID);
    if (Data && Data->MaxStackSize > 1) return Slot->ItemOptions > 0 ? (Int64)Slot->ItemOptions : 1;
    return 1;
}

static Int32 FreeTemporarySlot(RTRuntimeRef Runtime, RTCharacterInventoryInfoRef Inventory) {
    for (Int32 Candidate = 0; Candidate < ITEM_LOTTO_TEMPORARY_SLOT_COUNT; Candidate += 1) {
        if (!RTInventoryGetSlot(Runtime, Inventory, ITEM_LOTTO_TEMPORARY_FIRST + Candidate)) return Candidate;
    }
    return -1;
}

Int32 ItemLottoOpen(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 SlotIndex,
    Int32* Seed,
    struct _RTItemSlot* Placed,
    Int32 Capacity
) {
    if (!Runtime || !Character || !Seed || SlotIndex < 0 || SlotIndex >= RUNTIME_INVENTORY_TOTAL_SIZE) return ITEM_LOTTO_ERROR_INVALID;
    RTCharacterInventoryInfoRef Inventory = &Character->InventoryInfo;
    RTItemSlotRef Cube = RTInventoryGetSlot(Runtime, Inventory, SlotIndex);
    if (!Cube) return ITEM_LOTTO_ERROR_INVALID;
    RTItemDataRef CubeData = RTRuntimeGetItemDataByIndex(Runtime, Cube->Item.ID);
    Bool IsEventGift = CubeData && CubeData->ItemType == RUNTIME_ITEM_TYPE_EVENT_LOTTERY;
    if (!CubeData || (CubeData->ItemType != RUNTIME_ITEM_TYPE_LOTTO && CubeData->ItemType != RUNTIME_ITEM_TYPE_LOTTO_S && !IsEventGift)) return ITEM_LOTTO_ERROR_INVALID;

    Int32 Pools[ITEM_LOTTO_MAX_DRAWS];
    Int32 PoolTotal = 0;
    if (IsEventGift) {
        /* Presente de evento: a tabela e a ItemOptions do item (ITEM_LOTTO_EVENT_POOL_BASE) */
        Pools[PoolTotal++] = ITEM_LOTTO_EVENT_POOL_BASE + (Int32)(Cube->ItemOptions & 0xFFFF);
    } else {
        PoolTotal = ItemLottoPools(CubeData, Pools, ITEM_LOTTO_MAX_DRAWS);
    }
    if (PoolTotal <= 0 || PoolTotal > Capacity) return ITEM_LOTTO_ERROR_NO_POOL;

    struct _RTItemSlot Results[ITEM_LOTTO_MAX_DRAWS];
    for (Int32 Index = 0; Index < PoolTotal; Index += 1) {
        if (!ItemLottoDraw(Runtime, Pools[Index], Seed, &Results[Index])) return ITEM_LOTTO_ERROR_NO_POOL;
    }

    /* Tudo ou nada: guarda os inventarios e restaura se faltar material ou espaco */
    static struct _RTCharacterInventoryInfo Backup, TemporaryBackup;
    RTCharacterInventoryInfoRef Temporary = &Character->TemporaryInventoryInfo;
    memcpy(&Backup, Inventory, sizeof(Backup));
    memcpy(&TemporaryBackup, Temporary, sizeof(TemporaryBackup));

    /* Materiais (opcoes 13.. de 3 em 3): procurados no inventario inteiro, pilhas descontadas */
    for (Int32 Material = 0; Material < ITEM_LOTTO_MAX_MATERIALS; Material += 1) {
        Int32 Base = ITEM_LOTTO_MATERIAL_OPTION + Material * 3;
        if (Base + 2 >= (Int32)(sizeof(CubeData->Options) / sizeof(CubeData->Options[0]))) break;
        UInt32 MaterialID = (UInt32)CubeData->Options[Base];
        Int64 Needed = CubeData->Options[Base + 2] > 0 ? CubeData->Options[Base + 2] : 1;
        if (MaterialID == 0) continue;
        for (Int32 Index = Inventory->Count - 1; Index >= 0 && Needed > 0; Index -= 1) {
            RTItemSlotRef Slot = &Inventory->Slots[Index];
            if (Slot->SlotIndex == SlotIndex || (Slot->Item.ID & RUNTIME_ITEM_MASK_INDEX) != (MaterialID & RUNTIME_ITEM_MASK_INDEX)) continue;
            Int64 Amount = MaterialAmount(Runtime, Slot);
            if (Amount > Needed) {
                Slot->ItemOptions -= (UInt64)Needed;
                Needed = 0;
            } else {
                Needed -= Amount;
                RTInventoryClearSlot(Runtime, Inventory, Slot->SlotIndex);
            }
        }
        if (Needed > 0) {
            memcpy(Inventory, &Backup, sizeof(Backup));
            return ITEM_LOTTO_ERROR_MATERIAL;
        }
    }

    /* O cubo sai (ou consome 1 da pilha se for empilhavel); os itens vao para o inventario temporario (lista da janela "Usar Caixa Misteriosa").
       O cliente os traz para o inventario com MOVE_INVENTORY_ITEM_LIST (origem = 640 + indice), como na extracao. */
    if (!IsEventGift && CubeData->MaxStackSize > 1 && Cube->ItemOptions > 1) {
        Cube->ItemOptions -= 1;
    } else {
        RTInventoryClearSlot(Runtime, Inventory, SlotIndex);
    }
    for (Int32 Index = 0; Index < PoolTotal; Index += 1) {
        Int32 Target = FreeTemporarySlot(Runtime, Temporary);
        if (Target < 0 || Target >= ITEM_LOTTO_TEMPORARY_SLOT_COUNT) {
            memcpy(Inventory, &Backup, sizeof(Backup));
            memcpy(Temporary, &TemporaryBackup, sizeof(TemporaryBackup));
            return ITEM_LOTTO_ERROR_NO_SPACE;
        }
        Results[Index].SlotIndex = (UInt16)(ITEM_LOTTO_TEMPORARY_FIRST + Target);
        if (!RTInventorySetSlot(Runtime, Temporary, &Results[Index])) {
            memcpy(Inventory, &Backup, sizeof(Backup));
            memcpy(Temporary, &TemporaryBackup, sizeof(TemporaryBackup));
            return ITEM_LOTTO_ERROR_NO_SPACE;
        }
        Placed[Index] = Results[Index];
        Placed[Index].SlotIndex = (UInt16)(ITEM_LOTTO_RESULT_SLOT_FIRST + Target);
    }

    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY | RUNTIME_CHARACTER_SYNC_TEMPORARY_INVENTORY;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
    return PoolTotal;
}
