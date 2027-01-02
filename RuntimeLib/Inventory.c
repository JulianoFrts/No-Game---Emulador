#include "Constants.h"
#include "Character.h"
#include "Inventory.h"
#include "Runtime.h"

static struct _RTCharacterInventoryInfo kInventorySnapshot = { 0 };

// TODO: Move rollback logic to here...

Int32 RTInventoryGetInsertionIndex(
	RTRuntimeRef Runtime,
	RTCharacterInventoryInfoRef Inventory,
	Int32 SlotIndex
) {
	for (Int32 Index = 0; Index < Inventory->Count; Index += 1) {
		RTItemSlotRef InventorySlot = &Inventory->Slots[Index];
		if (InventorySlot->SlotIndex > SlotIndex) {
			return Index;
		}
	}

	return Inventory->Count;
}

Int32 RTInventoryGetNextFreeSlotIndex(
	RTRuntimeRef Runtime,
	RTCharacterInventoryInfoRef Inventory
) {
	for (Int32 SlotIndex = 0; SlotIndex < RUNTIME_INVENTORY_TOTAL_SIZE; SlotIndex += 1) {
		if (RTInventoryIsSlotEmpty(Runtime, Inventory, SlotIndex)) {
			return SlotIndex;
		}
	}

	return -1;
}

Bool RTInventoryIsSlotEmpty(
	RTRuntimeRef Runtime,
	RTCharacterInventoryInfoRef Inventory,
	Int32 SlotIndex
) {
	return RTInventoryGetSlot(Runtime, Inventory, SlotIndex) == NULL;
}

Int32 RTInventoryGetSlotIndex(
	RTRuntimeRef Runtime,
	RTCharacterInventoryInfoRef Inventory,
	Int32 SlotIndex
) {
	for (Int32 Index = 0; Index < Inventory->Count; Index++) {
		RTItemSlotRef Slot = &Inventory->Slots[Index];
		if (Slot->SlotIndex == SlotIndex) {
			return Index;
		}
	}

	return -1;
}

RTItemSlotRef RTInventoryGetSlot(
	RTRuntimeRef Runtime,
	RTCharacterInventoryInfoRef Inventory,
	Int32 SlotIndex
) {
	Int32 Index = RTInventoryGetSlotIndex(Runtime, Inventory, SlotIndex);
	if (Index < 0) return NULL;
	return &Inventory->Slots[Index];
}

Bool RTInventorySetSlot(
	RTRuntimeRef Runtime,
	RTCharacterInventoryInfoRef Inventory,
	RTItemSlotRef Slot
) {
	/* O slot costuma vir do pacote do cliente. O assert some no binario publicado: um slot fora da faixa entrava na lista e, com varios,
	   a contagem passava do tamanho do vetor */
	if ((Int32)Slot->SlotIndex < 0 || (Int32)Slot->SlotIndex >= RUNTIME_INVENTORY_TOTAL_SIZE ||
		(Int32)Inventory->Count >= RUNTIME_INVENTORY_TOTAL_SIZE) {
		LogMessageFormat(LOG_LEVEL_ERROR, "Inventory slot refused: item=%u slot=%d count=%d", Slot->Item.ID, (Int32)Slot->SlotIndex,
			(Int32)Inventory->Count);
		return false;
	}

	RTItemDataRef Item = RTRuntimeGetItemDataByIndex(Runtime, Slot->Item.ID);
	if (!Item) {
		LogMessageFormat(LOG_LEVEL_ERROR, "Item data not found for item %u in slot %d", Slot->Item.ID, (Int32)Slot->SlotIndex);
		return false;
	}

	Int32 Index = RTInventoryGetSlotIndex(
		Runtime, 
		Inventory, 
		Slot->SlotIndex
	);
	if (Index >= 0) return false;

	Int32 InsertionIndex = RTInventoryGetInsertionIndex(Runtime, Inventory, Slot->SlotIndex);
	Int32 InsertionTailLength = Inventory->Count - InsertionIndex;
	if (InsertionTailLength > 0) {
		memmove(
			&Inventory->Slots[InsertionIndex + 1],
			&Inventory->Slots[InsertionIndex],
			sizeof(struct _RTItemSlot) * InsertionTailLength
		);
	}

	/* Pocao tipo 27 vinda sem valor (loja NPC, drop, correio): grava o valor no proprio Slot do chamador, que costuma montar o aviso
	   ao cliente depois desta chamada */
	Slot->ItemOptions = RTItemNormalizeOptions(Item, Slot->ItemOptions);
	RTItemNormalizeRemoteCardDuration(Item, Slot);

	RTItemSlotRef InventorySlot = &Inventory->Slots[InsertionIndex];
	memcpy(InventorySlot, Slot, sizeof(struct _RTItemSlot));
	Inventory->Count += 1;
	return true;
}

Bool RTInventoryClearSlot(
	RTRuntimeRef Runtime,
	RTCharacterInventoryInfoRef Inventory,
	Int32 SlotIndex
) {
	Int32 InventoryIndex = RTInventoryGetSlotIndex(
		Runtime,
		Inventory,
		SlotIndex
	);
	if (InventoryIndex < 0) return false;

	Int32 TailLength = Inventory->Count - InventoryIndex - 1;
	if (TailLength > 0) {
		memmove(
			&Inventory->Slots[InventoryIndex],
			&Inventory->Slots[InventoryIndex + 1],
			sizeof(struct _RTItemSlot) * TailLength
		);
	}

	Inventory->Count -= 1;
	return true;
}

Bool RTInventoryMoveSlot(
	RTRuntimeRef Runtime,
	RTCharacterInventoryInfoRef SourceInventory,
	RTCharacterInventoryInfoRef TargetInventory,
	Int32 SourceSlotIndex,
	Int32 TargetSlotIndex
) {
	RTItemSlotRef SourceSlot = RTInventoryGetSlot(Runtime, SourceInventory, SourceSlotIndex);
	if (!SourceSlot) return false;

	RTItemSlotRef TargetSlot = RTInventoryGetSlot(Runtime, TargetInventory, TargetSlotIndex);
	if (TargetSlot) {
		if (SourceSlot->Item.Serial != TargetSlot->Item.Serial) return false;
		if (SourceSlot->ItemDuration.Serial != TargetSlot->ItemDuration.Serial) return false;

		RTItemDataRef ItemData = RTRuntimeGetItemDataByIndex(Runtime, SourceSlot->Item.ID);
		if (!ItemData || ItemData->MaxStackSize <= 1) return false;

		if (!RTItemMergeStackOptions(ItemData, SourceSlot, TargetSlot)) return false;
		UInt64 NewSourceCount = RTItemGetStackCount(ItemData->ItemType, SourceSlot->ItemOptions);

		if (NewSourceCount < 1) {
			if (!RTInventoryClearSlot(Runtime, SourceInventory, SourceSlotIndex)) return false;
		}
	}
	else if (SourceSlot && !TargetSlot) {
        struct _RTItemSlot SlotCopy = *SourceSlot;
        if (!RTInventoryClearSlot(Runtime, SourceInventory, SourceSlot->SlotIndex)) return false;

        SlotCopy.SlotIndex = TargetSlotIndex;
        if (!RTInventorySetSlot(Runtime, TargetInventory, &SlotCopy)) return false;
	} else {
        return false;
    }

    return true;
}

Void RTInventoryFindItems(
	RTRuntimeRef Runtime,
	RTCharacterInventoryInfoRef Inventory,
	Int32 ItemID,
	Int32 Length,
	Int32* Count,
	RTItemSlotRef Results
) {
	assert(Length > 0);

	*Count = 0;

	for (Int32 Index = 0; Index < Inventory->Count; Index++) {
		RTItemSlotRef InventorySlot = &Inventory->Slots[Index];
		if ((InventorySlot->Item.ID & RUNTIME_ITEM_MASK_INDEX) == ((UInt32)ItemID & RUNTIME_ITEM_MASK_INDEX)) {
			memcpy(&Results[*Count], InventorySlot, sizeof(struct _RTItemSlot));
			*Count += 1;
			
			if (*Count >= Length) {
				return;
			}
		}
	}
}

Bool RTInventoryCanConsumeStackableItems(
	RTRuntimeRef Runtime,
	RTCharacterInventoryInfoRef Inventory,
	UInt64 RequiredItemID,
	Int64 RequiredItemCount,
	UInt16 InventorySlotCount,
	UInt16* InventorySlotIndex
) {
	if (RequiredItemCount <= 0) return true;
	if (InventorySlotCount > RUNTIME_INVENTORY_TOTAL_SIZE) return false;
	Int64 ConsumableItemCount = 0;
	for (Int32 Index = 0; Index < InventorySlotCount; Index += 1) {
		RTItemSlotRef ItemSlot = RTInventoryGetSlot(Runtime, Inventory, InventorySlotIndex[Index]);
		if (!ItemSlot) return false;
		if ((ItemSlot->Item.ID & RUNTIME_ITEM_MASK_INDEX) != (RequiredItemID & RUNTIME_ITEM_MASK_INDEX)) return false;

		/* Slot repetido no pacote conta uma vez so: a mesma pilha somada varias vezes pagava um custo maior que ela */
		Bool Repeated = false;
		for (Int32 Previous = 0; Previous < Index && !Repeated; Previous += 1) {
			Repeated = InventorySlotIndex[Previous] == InventorySlotIndex[Index];
		}
		if (Repeated) continue;

		Int64 StackSize = ItemSlot->ItemOptions > 0 ? (Int64)ItemSlot->ItemOptions : 1;
		ConsumableItemCount += StackSize;
	}

	return ConsumableItemCount >= RequiredItemCount;
}

Void RTInventoryConsumeStackableItems(
	RTRuntimeRef Runtime,
	RTCharacterInventoryInfoRef Inventory,
	UInt64 RequiredItemID,
	Int64 RequiredItemCount,
	UInt16 InventorySlotCount,
	UInt16* InventorySlotIndex
) {
	Int64 RemainingItemCount = RequiredItemCount;
	for (Int32 Index = 0; Index < InventorySlotCount && RemainingItemCount > 0; Index += 1) {
		RTItemSlotRef ItemSlot = RTInventoryGetSlot(Runtime, Inventory, InventorySlotIndex[Index]);
		if (!ItemSlot) continue;
		if ((ItemSlot->Item.ID & RUNTIME_ITEM_MASK_INDEX) != (RequiredItemID & RUNTIME_ITEM_MASK_INDEX)) continue;

		Int64 StackSize = ItemSlot->ItemOptions > 0 ? (Int64)ItemSlot->ItemOptions : 1;
		Int64 ConsumeItemCount = MIN(RemainingItemCount, StackSize);
		Int64 NewStackSize = StackSize - ConsumeItemCount;
		if (NewStackSize < 1) {
			RTInventoryClearSlot(Runtime, Inventory, ItemSlot->SlotIndex);
		} else {
			ItemSlot->ItemOptions = NewStackSize;
		}

		RemainingItemCount -= ConsumeItemCount;
	}
}
