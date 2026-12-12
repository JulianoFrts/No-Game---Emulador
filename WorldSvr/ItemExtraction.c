#include "ItemExtraction.h"

/* ItemOptions de equipamento (RuntimeLib/ItemEffects.c): opcao epica = bits 0..3, nivel epico = bits 5..7,
   quantidade de slots = bits 28..31. */
static Int32 ItemExtractionEpicOption(RTItemSlotRef Slot) { return (Int32)(Slot->ItemOptions & 15); }
static Int32 ItemExtractionEpicLevel(RTItemSlotRef Slot) { return (Int32)((Slot->ItemOptions >> 5) & 7); }
static Int32 ItemExtractionSlotCount(RTItemSlotRef Slot) { return (Int32)((Slot->ItemOptions >> 28) & 15); }

/* Lista "1,2,3" (fim no primeiro 0) ou -1 = qualquer valor. */
static Bool ItemExtractionListAccepts(const Int32* List, Int32 Length, Int32 Value) {
    if (List[0] == -1) return true;
    for (Int32 Index = 0; Index < Length && List[Index] != 0; Index += 1) {
        if (List[Index] == Value) return true;
    }
    return false;
}

static Bool ItemExtractionBindAccepts(Int32 Rule, Bool Bound) {
    if (Rule < 0) return true;
    return Rule > 0 ? Bound : !Bound;
}

Bool ItemExtractionRuleMatches(
    RTDataDestroyItemRef Rule,
    RTItemSlotRef Slot
) {
    if (!Rule || !Slot) return false;
    if (Rule->ItemIndex != (Slot->Item.ID & RUNTIME_ITEM_MASK_INDEX)) return false;

    Int32 Upgrade = (Int32)Slot->Item.UpgradeLevel;
    if (Upgrade < Rule->MinEnchantLevel || Upgrade > Rule->MaxEnchantLevel) return false;

    if (Rule->Slot >= 0 && ItemExtractionSlotCount(Slot) < Rule->Slot) return false;

    Int32 EpicOption = ItemExtractionEpicOption(Slot);
    Int32 EpicLevel = ItemExtractionEpicLevel(Slot);
    Bool HasEpic = EpicOption > 0 && EpicLevel > 0;
    if (Rule->Epic == 0 && HasEpic) return false;
    if (Rule->Epic > 0) {
        if (!HasEpic) return false;
        Int32 LevelCount = (Int32)(sizeof(Rule->EpicLevel) / sizeof(Rule->EpicLevel[0]));
        Int32 OptionCount = (Int32)(sizeof(Rule->EpicOption) / sizeof(Rule->EpicOption[0]));
        if (!ItemExtractionListAccepts(Rule->EpicLevel, LevelCount, EpicLevel)) return false;
        if (!ItemExtractionListAccepts(Rule->EpicOption, OptionCount, EpicOption)) return false;
    }

    if (!ItemExtractionBindAccepts(Rule->AccountBind, Slot->Item.IsAccountBinding)) return false;
    if (!ItemExtractionBindAccepts(Rule->CharacterBind, Slot->Item.IsCharacterBinding)) return false;
    return true;
}

Bool ItemExtractionIsExtractable(
    RTRuntimeRef Runtime,
    RTItemSlotRef Slot
) {
    if (!Runtime || !Runtime->Context || !Slot) return false;
    for (Int32 Index = 0; Index < Runtime->Context->DestroyItemCount; Index += 1) {
        if (ItemExtractionRuleMatches(&Runtime->Context->DestroyItemList[Index], Slot)) return true;
    }
    return false;
}

/* Quantidade sorteada em [Min, Max] (Min negativo vira 0; sorteio sempre dentro da faixa). */
static Int32 ItemExtractionRollCount(Int32* Seed, Int32 Min, Int32 Max) {
    if (Min < 0) Min = 0;
    if (Max <= Min) return Min;
    Int32 Value = RandomRange(Seed, Min, Max);
    if (Value < Min || Value > Max) {
        Int32 Span = Max - Min + 1;
        Int32 Offset = (Value - Min) % Span;
        Value = Min + (Offset < 0 ? Offset + Span : Offset);
    }
    return Value;
}

Int32 ItemExtractionRoll(
    RTRuntimeRef Runtime,
    RTItemSlotRef Slot,
    Int32* Seed,
    ItemExtractionResult* Results,
    Int32 Capacity
) {
    if (!Runtime || !Runtime->Context || !Slot) return -1;
    Bool Matched = false;
    Int32 Count = 0;
    for (Int32 Index = 0; Index < Runtime->Context->DestroyItemCount; Index += 1) {
        RTDataDestroyItemRef Rule = &Runtime->Context->DestroyItemList[Index];
        if (!ItemExtractionRuleMatches(Rule, Slot)) continue;
        Matched = true;

        RTDataDestroyItemPoolRef Pool = RTRuntimeDataDestroyItemPoolGet(Runtime->Context, (UInt32)Rule->PoolID);
        if (!Pool) continue;

        for (Int32 ResultIndex = 0; ResultIndex < Pool->DestroyItemPoolResultCount; ResultIndex += 1) {
            RTDataDestroyItemPoolResultRef Result = &Pool->DestroyItemPoolResultList[ResultIndex];
            Int32 Amount = ItemExtractionRollCount(Seed, Result->MinCount, Result->MaxCount);
            if (Amount <= 0) continue;

            Int32 Existing = -1;
            for (Int32 Search = 0; Search < Count; Search += 1) {
                if (Results[Search].ItemKind == Result->ItemKind) { Existing = Search; break; }
            }
            if (Existing >= 0) {
                Results[Existing].Count += Amount;
            } else if (Count < Capacity) {
                Results[Count].ItemKind = Result->ItemKind;
                Results[Count].Count = Amount;
                Count += 1;
            }
        }
    }
    return Matched ? Count : -1;
}

Int32 ItemExtractionBuildSlots(
    RTRuntimeRef Runtime,
    const ItemExtractionResult* Results,
    Int32 Count,
    struct _RTItemSlot* Slots,
    Int32 Capacity
) {
    Int32 Built = 0;
    for (Int32 Index = 0; Index < Count; Index += 1) {
        RTItemDataRef Data = RTRuntimeGetItemDataByIndex(Runtime, (Int32)(UInt32)Results[Index].ItemKind);
        if (!Data) return -1;
        Int32 Remaining = Results[Index].Count;
        Int32 ClientStack = RTItemClientMaxStackSize(Data);
        Int32 StackSize = ClientStack > 1 ? ClientStack : 1;
        while (Remaining > 0) {
            if (Built >= Capacity) return -1;
            Int32 Amount = Remaining < StackSize ? Remaining : StackSize;
            struct _RTItemSlot* Slot = &Slots[Built];
            memset(Slot, 0, sizeof(*Slot));
            Slot->Item.Serial = Results[Index].ItemKind;
            Slot->ItemOptions = StackSize > 1 ? (UInt64)Amount : 0;
            Remaining -= Amount;
            Built += 1;
        }
    }
    return Built;
}

Int32 ItemExtractionFreeSlot(
    RTCharacterInventoryInfoRef Inventory,
    Int32 Limit
) {
    for (Int32 Candidate = 0; Candidate < Limit && Candidate < RUNTIME_INVENTORY_TOTAL_SIZE; Candidate += 1) {
        Bool Used = false;
        for (Int32 Index = 0; Index < Inventory->Count; Index += 1) {
            if (Inventory->Slots[Index].SlotIndex == Candidate) { Used = true; break; }
        }
        if (!Used) return Candidate;
    }
    return -1;
}

Int32 ItemExtractionApply(
    RTRuntimeRef Runtime,
    RTCharacterRef Character,
    Int32 SourceSlotIndex,
    Int32* Seed,
    struct _RTItemSlot* Placed,
    Int32 Capacity
) {
    if (!Runtime || !Character || SourceSlotIndex < 0 || SourceSlotIndex >= RUNTIME_INVENTORY_TOTAL_SIZE) return -1;
    RTItemSlotRef Source = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, SourceSlotIndex);
    if (!Source) return -1;

    struct _RTItemSlot SourceCopy = *Source;
    ItemExtractionResult Results[ITEM_EXTRACTION_MAX_RESULTS];
    Int32 Kinds = ItemExtractionRoll(Runtime, &SourceCopy, Seed, Results, ITEM_EXTRACTION_MAX_RESULTS);
    if (Kinds < 0) return -1;

    struct _RTItemSlot Built[ITEM_EXTRACTION_MAX_SLOTS];
    Int32 Count = ItemExtractionBuildSlots(Runtime, Results, Kinds, Built, ITEM_EXTRACTION_MAX_SLOTS);
    if (Count < 0 || Count > Capacity) return -1;

    /* Tudo ou nada: guarda os inventarios e restaura se algum material nao couber. */
    static struct _RTCharacterInventoryInfo Backup, TemporaryBackup;
    memcpy(&Backup, &Character->InventoryInfo, sizeof(Backup));
    memcpy(&TemporaryBackup, &Character->TemporaryInventoryInfo, sizeof(TemporaryBackup));

    if (!RTInventoryClearSlot(Runtime, &Character->InventoryInfo, SourceSlotIndex)) return -1;
    const Int32 ResultBase = ITEM_EXTRACTION_RESULT_SLOT_FIRST - RUNTIME_INVENTORY_TOTAL_SIZE;
    for (Int32 Index = 0; Index < Count; Index += 1) {
        Int32 Target = -1;
        for (Int32 Candidate = 0; Candidate < ITEM_EXTRACTION_RESULT_SLOT_COUNT; Candidate += 1) {
            if (!RTInventoryGetSlot(Runtime, &Character->TemporaryInventoryInfo, ResultBase + Candidate)) {
                Target = Candidate;
                break;
            }
        }
        Built[Index].SlotIndex = (UInt16)(ResultBase + Target);
        if (Target < 0 || !RTInventorySetSlot(Runtime, &Character->TemporaryInventoryInfo, &Built[Index])) {
            memcpy(&Character->InventoryInfo, &Backup, sizeof(Backup));
            memcpy(&Character->TemporaryInventoryInfo, &TemporaryBackup, sizeof(TemporaryBackup));
            return -1;
        }
        Placed[Index] = Built[Index];
        Placed[Index].SlotIndex = (UInt16)(ITEM_EXTRACTION_RESULT_SLOT_FIRST + Target);
    }

    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY | RUNTIME_CHARACTER_SYNC_TEMPORARY_INVENTORY;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
    return Count;
}

Bool ItemExtractionForLoot(
    RTRuntimeRef Runtime,
    RTItemSlotRef Slot,
    Int32* Seed,
    struct _RTItemSlot* Out
) {
    if (!Slot || !Out) return false;
    /* Protecao conservadora: so item limpo. */
    if (Slot->Item.ID & (RUNTIME_ITEM_MASK_BINDING)) return false;
    if (Slot->Item.UpgradeLevel || Slot->Item.ExtremeLevel || Slot->Item.DivineLevel) return false;
    if (Slot->ItemOptions != 0) return false;

    ItemExtractionResult Results[ITEM_EXTRACTION_MAX_RESULTS];
    Int32 Kinds = ItemExtractionRoll(Runtime, Slot, Seed, Results, ITEM_EXTRACTION_MAX_RESULTS);
    if (Kinds != 1) return false;

    struct _RTItemSlot Built[1];
    if (ItemExtractionBuildSlots(Runtime, Results, Kinds, Built, 1) != 1) return false;
    *Out = Built[0];
    return true;
}
