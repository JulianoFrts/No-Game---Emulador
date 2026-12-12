#include "MythRebirth.h"
#include "ItemLotto.h"
#include "RuntimeLib/Inventory.h"

static Void MythRebirthRecordChanged(struct _MythRebirthReward* Reward, const struct _RTItemSlot* Slot) {
    for (Int32 Index = 0; Index < Reward->ChangedCount; Index++) {
        if (Reward->Changed[Index].SlotIndex == Slot->SlotIndex) {
            Reward->Changed[Index] = *Slot;
            return;
        }
    }
    if (Reward->ChangedCount < MYTH_REBIRTH_REWARD_MAX_SLOTS) Reward->Changed[Reward->ChangedCount++] = *Slot;
}

/* Temporario: qualquer indice livre fora da faixa da janela da Caixa Misteriosa (ItemLotto) */
static Int32 MythRebirthFreeTemporarySlot(RTRuntimeRef Runtime, RTCharacterInventoryInfoRef Temporary) {
    for (Int32 Candidate = 0; Candidate < RUNTIME_INVENTORY_TOTAL_SIZE; Candidate++) {
        if (Candidate >= ITEM_LOTTO_TEMPORARY_FIRST && Candidate < ITEM_LOTTO_TEMPORARY_FIRST + ITEM_LOTTO_TEMPORARY_SLOT_COUNT) continue;
        if (RTInventoryIsSlotEmpty(Runtime, Temporary, Candidate)) return Candidate;
    }
    return -1;
}

Bool MythRebirthPrepareReward(
    RTRuntimeRef Runtime,
    Int32 SlotLimit,
    RTCharacterInventoryInfoRef Inventory,
    RTCharacterInventoryInfoRef Temporary,
    struct _MythRebirthReward* Reward
) {
    if (!Runtime || !Runtime->Context || !Inventory || !Temporary || !Reward) return false;
    memset(Reward, 0, sizeof(*Reward));
    if (SlotLimit <= 0 || SlotLimit > RUNTIME_INVENTORY_TOTAL_SIZE) SlotLimit = RUNTIME_INVENTORY_TOTAL_SIZE;

    RTRuntimeDataContextRef Context = Runtime->Context;
    if (Context->MythRepeatRewardCount <= 0) return true; /* Myth.enc sem RepeatReward: nada a entregar */
    Reward->ItemKind = Context->MythRepeatRewardList[0].Kind;
    Reward->Count = Context->MythRepeatRewardList[0].Count;
    if (!Reward->ItemKind || Reward->Count <= 0) return true;

    RTItemDataRef ItemData = RTRuntimeGetItemDataByIndex(Runtime, (Int32)(Reward->ItemKind & RUNTIME_ITEM_MASK_INDEX));
    if (!ItemData) return false;
    UInt64 Mask = RTItemStackCountMask(ItemData->ItemType);
    Bool Stackable = ItemData->MaxStackSize > 1;
    UInt64 Limit = Stackable ? MIN((UInt64)ItemData->MaxStackSize, Mask) : 1;
    Int32 Remaining = Reward->Count;

    /* 1. Pilhas do mesmo item (mesmo serial, inclusive vinculos, sem duracao nem metadados) */
    for (Int32 Index = 0; Stackable && Remaining > 0 && Index < Inventory->Count; Index++) {
        RTItemSlotRef Slot = &Inventory->Slots[Index];
        if (Slot->SlotIndex >= SlotLimit || Slot->Item.Serial != Reward->ItemKind || Slot->ItemDuration.Serial) continue;
        if (Slot->ItemOptions & ~Mask) continue;
        UInt64 Current = MAX(1, Slot->ItemOptions & Mask);
        if (Current >= Limit) continue;
        UInt64 Moved = MIN((UInt64)Remaining, Limit - Current);
        Slot->ItemOptions = Current + Moved;
        Remaining -= (Int32)Moved;
        Reward->InventoryUnits += (Int32)Moved;
        MythRebirthRecordChanged(Reward, Slot);
    }

    /* 2. Slots livres das abas liberadas, 3. inventario temporario */
    for (Int32 Pass = 0; Pass < 2 && Remaining > 0; Pass++) {
        RTCharacterInventoryInfoRef Target = Pass == 0 ? Inventory : Temporary;
        while (Remaining > 0) {
            Int32 SlotIndex = -1;
            if (Pass == 0) {
                for (Int32 Candidate = 0; Candidate < SlotLimit; Candidate++) {
                    if (RTInventoryIsSlotEmpty(Runtime, Inventory, Candidate)) { SlotIndex = Candidate; break; }
                }
            } else {
                SlotIndex = MythRebirthFreeTemporarySlot(Runtime, Temporary);
            }
            if (SlotIndex < 0) break;

            Int32 Units = Stackable ? (Int32)MIN((UInt64)Remaining, Limit) : 1;
            struct _RTItemSlot Slot = { 0 };
            Slot.Item.Serial = Reward->ItemKind;
            Slot.ItemOptions = Stackable ? (UInt64)Units : 0;
            Slot.SlotIndex = (UInt16)SlotIndex;
            if (!RTInventorySetSlot(Runtime, Target, &Slot)) return false;
            Remaining -= Units;
            if (Pass == 0) {
                Reward->InventoryUnits += Units;
                MythRebirthRecordChanged(Reward, &Slot);
            } else {
                Reward->TemporaryUnits += Units;
            }
        }
    }
    return Remaining == 0;
}
