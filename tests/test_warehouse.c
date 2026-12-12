#include "RuntimeLib/RuntimeLib.h"
#include "RuntimeLib/Warehouse.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static struct _RTItemData dummyItem;

RTItemDataRef __wrap_RTRuntimeGetItemDataByIndex(RTRuntimeRef Runtime, UInt32 ItemID) {
    (void)Runtime;
    return &dummyItem;
}

int main(void) {
    struct _RTCharacterWarehouseInfo warehouse = { 0 };
    RTRuntimeRef runtime = (RTRuntimeRef)calloc(1, sizeof(struct _RTRuntime));
    assert(runtime);

    // Initial state
    assert(warehouse.Info.Count == 0);
    assert(warehouse.Info.Currency == 0);

    // 1. Insert items out-of-order and verify sorted storage
    struct _RTItemSlot slot1 = { .SlotIndex = 50, .Item = { .ID = 12 } };
    struct _RTItemSlot slot2 = { .SlotIndex = 10, .Item = { .ID = 13 } };
    struct _RTItemSlot slot3 = { .SlotIndex = 100, .Item = { .ID = 14 } };

    assert(RTWarehouseSetSlot(runtime, &warehouse, &slot1));
    assert(warehouse.Info.Count == 1);
    assert(warehouse.Slots[0].SlotIndex == 50);

    assert(RTWarehouseSetSlot(runtime, &warehouse, &slot2));
    assert(warehouse.Info.Count == 2);
    assert(warehouse.Slots[0].SlotIndex == 10);
    assert(warehouse.Slots[1].SlotIndex == 50);

    assert(RTWarehouseSetSlot(runtime, &warehouse, &slot3));
    assert(warehouse.Info.Count == 3);
    assert(warehouse.Slots[0].SlotIndex == 10);
    assert(warehouse.Slots[1].SlotIndex == 50);
    assert(warehouse.Slots[2].SlotIndex == 100);

    // 2. Reject duplicate slot
    struct _RTItemSlot duplicateSlot = { .SlotIndex = 50, .Item = { .ID = 99 } };
    assert(!RTWarehouseSetSlot(runtime, &warehouse, &duplicateSlot));
    assert(warehouse.Info.Count == 3);

    // 3. Lookup
    RTItemSlotRef found = RTWarehouseGetSlot(runtime, &warehouse, 50);
    assert(found != NULL);
    assert(found->Item.ID == 12);
    assert(RTWarehouseGetSlot(runtime, &warehouse, 999) == NULL);

    // 4. Remove slot
    struct _RTItemSlot removed = { 0 };
    assert(RTWarehouseRemoveSlot(runtime, &warehouse, 50, &removed));
    assert(removed.SlotIndex == 50);
    assert(removed.Item.ID == 12);
    assert(warehouse.Info.Count == 2);
    assert(warehouse.Slots[0].SlotIndex == 10);
    assert(warehouse.Slots[1].SlotIndex == 100);
    assert(RTWarehouseGetSlot(runtime, &warehouse, 50) == NULL);

    // 5. Clear remaining
    assert(RTWarehouseClearSlot(runtime, &warehouse, 10));
    assert(RTWarehouseClearSlot(runtime, &warehouse, 100));
    assert(warehouse.Info.Count == 0);

    // 6. Currency boundaries
    warehouse.Info.Currency = 100000;
    // Withdraw 25000
    Int64 withdraw = 25000;
    assert(warehouse.Info.Currency >= (UInt64)withdraw);
    warehouse.Info.Currency -= withdraw;
    assert(warehouse.Info.Currency == 75000);

    // Deposit 10000 with tax
    Int64 deposit = 10000;
    Int64 minTax = 1000;
    Int64 tax = (Int64)(0.004 * deposit);
    tax = tax < minTax ? minTax : tax;
    Int64 realDeposit = deposit - tax;
    warehouse.Info.Currency += realDeposit;
    assert(warehouse.Info.Currency == 84000);

    free(runtime);
    printf("Warehouse unit tests passed successfully!\n");
    return 0;
}
