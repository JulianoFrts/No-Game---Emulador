#include "Constants.h"
#include "Character.h"
#include "Inventory.h"
#include "Runtime.h"
#include "Warehouse.h"

Int32 RTWarehouseGetInsertionIndex(
    RTRuntimeRef Runtime,
    RTCharacterWarehouseInfoRef Warehouse,
    Int32 SlotIndex
) {
    for (Int32 Index = 0; Index < Warehouse->Info.Count; Index += 1) {
        RTItemSlotRef Slot = &Warehouse->Slots[Index];
        if (Slot->SlotIndex > SlotIndex) {
            return Index;
        }
    }

    return Warehouse->Info.Count;
}

Int32 RTWarehouseGetSlotIndex(
    RTRuntimeRef Runtime,
    RTCharacterWarehouseInfoRef Warehouse,
    Int32 SlotIndex
) {
    for (Int32 Index = 0; Index < Warehouse->Info.Count; Index++) {
        RTItemSlotRef Slot = &Warehouse->Slots[Index];
        if (Slot->SlotIndex == SlotIndex) {
            return Index;
        }
    }

    return -1;
}

RTItemSlotRef RTWarehouseGetSlot(
    RTRuntimeRef Runtime,
    RTCharacterWarehouseInfoRef Warehouse,
    Int32 SlotIndex
) {
    Int32 Index = RTWarehouseGetSlotIndex(Runtime, Warehouse, SlotIndex);
    if (Index < 0) return NULL;
    return &Warehouse->Slots[Index];
}

Bool RTWarehouseSetSlot(
    RTRuntimeRef Runtime,
    RTCharacterWarehouseInfoRef Warehouse,
    RTItemSlotRef Slot
) {
    if ((Int32)Slot->SlotIndex < 0 || (Int32)Slot->SlotIndex >= RUNTIME_WAREHOUSE_TOTAL_SIZE) return false;
    if (RTItemIsWarOnly(Slot->Item)) return false; /* nao pode ser guardado: so existe durante a guerra */

    if (!RTRuntimeGetItemDataByIndex(Runtime, Slot->Item.ID)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Item data not found for item %u in warehouse slot %d", Slot->Item.ID, (Int32)Slot->SlotIndex);
        return false;
    }

    Int32 Index = RTWarehouseGetSlotIndex(Runtime, Warehouse, Slot->SlotIndex);
    if (Index >= 0) return false;

    if (Warehouse->Info.Count >= RUNTIME_WAREHOUSE_TOTAL_SIZE) return false;

    Int32 InsertionIndex = RTWarehouseGetInsertionIndex(Runtime, Warehouse, Slot->SlotIndex);
    Int32 InsertionTailLength = Warehouse->Info.Count - InsertionIndex;
    if (InsertionTailLength > 0) {
        memmove(
            &Warehouse->Slots[InsertionIndex + 1],
            &Warehouse->Slots[InsertionIndex],
            sizeof(struct _RTItemSlot) * InsertionTailLength
        );
    }

    RTItemSlotRef WarehouseSlot = &Warehouse->Slots[InsertionIndex];
    memcpy(WarehouseSlot, Slot, sizeof(struct _RTItemSlot));
    Warehouse->Info.Count += 1;
    return true;
}

Bool RTWarehouseClearSlot(
    RTRuntimeRef Runtime,
    RTCharacterWarehouseInfoRef Warehouse,
    Int32 SlotIndex
) {
    assert(0 <= SlotIndex && SlotIndex < RUNTIME_WAREHOUSE_TOTAL_SIZE);

    Int32 WarehouseIndex = RTWarehouseGetSlotIndex(Runtime, Warehouse, SlotIndex);
    if (WarehouseIndex < 0) return false;

    Int32 TailLength = Warehouse->Info.Count - WarehouseIndex - 1;
    if (TailLength > 0) {
        memmove(
            &Warehouse->Slots[WarehouseIndex],
            &Warehouse->Slots[WarehouseIndex + 1],
            sizeof(struct _RTItemSlot) * TailLength
        );
    }

    Warehouse->Info.Count -= 1;
    return true;
}

Bool RTWarehouseRemoveSlot(
    RTRuntimeRef Runtime,
    RTCharacterWarehouseInfoRef Warehouse,
    Int32 SlotIndex,
    RTItemSlotRef Result
) {
    RTItemSlotRef Slot = RTWarehouseGetSlot(Runtime, Warehouse, SlotIndex);
    if (!Slot) return false;

    memcpy(Result, Slot, sizeof(struct _RTItemSlot));
    return RTWarehouseClearSlot(Runtime, Warehouse, SlotIndex);
}
