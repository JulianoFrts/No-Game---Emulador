#include "WorldSvr/ClientProcedures.h"
#include "RuntimeLib/Runtime.h"
#include <assert.h>
Void WarehouseTouch(Int32 AccountID) { (void)AccountID; }
#include <stdlib.h>

static unsigned sends, disconnects;
static S2C_DATA_MOVE_INVENTORY_ITEM response;
static struct _RTItemData itemData;
RTItemDataRef __wrap_RTRuntimeGetItemDataByIndex(RTRuntimeRef runtime, Int32 index) {
    (void)runtime;
    return index == 123 || index == 789 ? &itemData : NULL;
}
Void SocketSend(SocketRef socket, SocketConnectionRef connection, Void *packet) {
    (void)socket; (void)connection;
    assert(((PacketRef)packet)->Length == sizeof(response));
    memcpy(&response, packet, sizeof(response));
    sends++;
}
Void SocketDisconnect(SocketRef socket, SocketConnectionRef connection) {
    (void)socket; (void)connection;
    disconnects++;
}
Void SocketSendAll(SocketRef socket, Void *packet) {
    (void)socket; (void)packet;
}
static void move(RTCharacterRef character, UInt32 sourceType, UInt32 sourceIndex,
                 UInt32 destinationType, UInt32 destinationIndex) {
    C2S_DATA_MOVE_INVENTORY_ITEM packet = {0};
    packet.Signature.Length = sizeof(packet);
    packet.Source.StorageType = sourceType;
    packet.Source.Index = sourceIndex;
    packet.Destination.StorageType = destinationType;
    packet.Destination.Index = destinationIndex;
    PROC_MOVE_INVENTORY_ITEM(NULL, NULL, NULL, NULL, NULL, character, &packet);
}
int main(void) {
    _Static_assert(sizeof(C2S_DATA_MOVE_INVENTORY_ITEM) == 38, "EP42 sender 0x1408d63dc");
    _Static_assert(sizeof(S2C_DATA_MOVE_INVENTORY_ITEM) == 11, "EP42 receiver reads +6/+7");
    RTCharacterRef character = calloc(1, sizeof(*character));
    assert(character);
    character->InventoryInfo.Count = 1;
    character->InventoryInfo.Slots[0].SlotIndex = 51;
    character->InventoryInfo.Slots[0].Item.Serial = 123;
    character->InventoryInfo.Slots[0].ItemOptions = 456;
    move(character, STORAGE_TYPE_INVENTORY, 51, STORAGE_TYPE_EQUIPMENT, 4);
    assert(sends == 1 && disconnects == 0 && response.Command == 2165 && response.Result == 1);
    assert(character->InventoryInfo.Count == 0 && character->EquipmentInfo.Count == 1);
    assert(character->EquipmentInfo.Slots[0].Item.Serial == 123);
    assert(character->EquipmentInfo.Slots[0].ItemOptions == 456);
    assert(character->EquipmentInfo.Slots[0].SlotIndex == 4);
    assert((character->SyncMask & (RUNTIME_CHARACTER_SYNC_INVENTORY | RUNTIME_CHARACTER_SYNC_EQUIPMENT)) ==
           (RUNTIME_CHARACTER_SYNC_INVENTORY | RUNTIME_CHARACTER_SYNC_EQUIPMENT));
    move(character, STORAGE_TYPE_EQUIPMENT, 4, STORAGE_TYPE_INVENTORY, 52);
    assert(sends == 2 && disconnects == 0 && response.Result == 1);
    assert(character->EquipmentInfo.Count == 0 && character->InventoryInfo.Count == 1);
    assert(character->InventoryInfo.Slots[0].SlotIndex == 52);
    assert(character->InventoryInfo.Slots[0].Item.Serial == 123);
    assert(character->InventoryInfo.Slots[0].ItemOptions == 456);
    /* Occupied equipment is a 2166 operation. Do not acknowledge a 2165
       exchange that the client would interpret as a stack merge. */
    character->EquipmentInfo.Count = 1;
    character->EquipmentInfo.Slots[0].SlotIndex = 4;
    character->EquipmentInfo.Slots[0].Item.Serial = 789;
    character->EquipmentInfo.Slots[0].ItemOptions = 987;
    character->EquipmentInfo.Slots[0].Unknown1 = 111;
    character->EquipmentInfo.Slots[0].ItemDuration.Serial = 222;
    struct _RTCharacterEquipmentInfo equipmentBefore = character->EquipmentInfo;
    struct _RTCharacterInventoryInfo inventoryBefore = character->InventoryInfo;
    character->ClientVersion = 681;
    move(character, STORAGE_TYPE_INVENTORY, 52, STORAGE_TYPE_EQUIPMENT, 4);
    assert(sends == 3 && disconnects == 0 && response.Result == 0);
    assert(memcmp(&equipmentBefore, &character->EquipmentInfo, sizeof(equipmentBefore)) == 0);
    assert(memcmp(&inventoryBefore, &character->InventoryInfo, sizeof(inventoryBefore)) == 0);
    move(character, STORAGE_TYPE_EQUIPMENT, 4, STORAGE_TYPE_INVENTORY, 52);
    assert(sends == 4 && disconnects == 0 && response.Result == 0);
    assert(memcmp(&equipmentBefore, &character->EquipmentInfo, sizeof(equipmentBefore)) == 0);
    assert(memcmp(&inventoryBefore, &character->InventoryInfo, sizeof(inventoryBefore)) == 0);
    /* EP42 failure must release the pending client operation, with no mutation. */
    move(character, STORAGE_TYPE_INVENTORY, 52, STORAGE_TYPE_EQUIPMENT, 51);
    assert(sends == 5 && disconnects == 0 && response.Result == 0);
    assert(memcmp(&equipmentBefore, &character->EquipmentInfo, sizeof(equipmentBefore)) == 0);
    assert(memcmp(&inventoryBefore, &character->InventoryInfo, sizeof(inventoryBefore)) == 0);
    move(character, STORAGE_TYPE_EQUIPMENT, 4, STORAGE_TYPE_INVENTORY, 512);
    assert(sends == 6 && disconnects == 0 && response.Result == 0);
    assert(memcmp(&equipmentBefore, &character->EquipmentInfo, sizeof(equipmentBefore)) == 0);
    assert(memcmp(&inventoryBefore, &character->InventoryInfo, sizeof(inventoryBefore)) == 0);
    /* Invalid persisted target is also preserved; 2166 tests partial rollback. */
    character->EquipmentInfo.Slots[0].Item.Serial = 999;
    equipmentBefore = character->EquipmentInfo;
    move(character, STORAGE_TYPE_INVENTORY, 52, STORAGE_TYPE_EQUIPMENT, 4);
    assert(sends == 7 && disconnects == 0 && response.Result == 0);
    assert(memcmp(&equipmentBefore, &character->EquipmentInfo, sizeof(equipmentBefore)) == 0);
    assert(memcmp(&inventoryBefore, &character->InventoryInfo, sizeof(inventoryBefore)) == 0);

    /* 1. Withdraw single item from temporary inventory (642 -> 405) */
    character->TemporaryInventoryInfo.Count = 1;
    character->TemporaryInventoryInfo.Slots[0].SlotIndex = 642 - RUNTIME_INVENTORY_TOTAL_SIZE;
    character->TemporaryInventoryInfo.Slots[0].Item.Serial = 123;
    character->TemporaryInventoryInfo.Slots[0].ItemOptions = 0;
    character->SyncMask = 0;
    character->SyncPriority = 0;
    move(character, STORAGE_TYPE_INVENTORY, 642, STORAGE_TYPE_INVENTORY, 405);
    assert(sends == 8 && disconnects == 0 && response.Result == 1 && response.Unknown1 == 0);
    assert(character->TemporaryInventoryInfo.Count == 0);
    RTItemSlotRef moved = RTInventoryGetSlot(NULL, &character->InventoryInfo, 405);
    assert(moved && moved->Item.Serial == 123);
    assert((character->SyncMask & (RUNTIME_CHARACTER_SYNC_INVENTORY | RUNTIME_CHARACTER_SYNC_TEMPORARY_INVENTORY)) ==
           (RUNTIME_CHARACTER_SYNC_INVENTORY | RUNTIME_CHARACTER_SYNC_TEMPORARY_INVENTORY));
    assert(character->SyncPriority & RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH);

    /* 2. Refuse moving into temporary inventory (405 -> 640) */
    inventoryBefore = character->InventoryInfo;
    move(character, STORAGE_TYPE_INVENTORY, 405, STORAGE_TYPE_INVENTORY, 640);
    assert(sends == 9 && disconnects == 0 && response.Result == 0 && response.Unknown1 == 0);
    assert(character->TemporaryInventoryInfo.Count == 0);
    assert(memcmp(&inventoryBefore, &character->InventoryInfo, sizeof(inventoryBefore)) == 0);

    /* 3. Full and partial stack merge from temporary inventory (642 -> 370) */
    itemData.MaxStackSize = 50;
    struct _RTItemSlot stackDest = { .Item.Serial = 123, .ItemOptions = 10, .SlotIndex = 370 };
    assert(RTInventorySetSlot(NULL, &character->InventoryInfo, &stackDest));
    character->TemporaryInventoryInfo.Count = 1;
    character->TemporaryInventoryInfo.Slots[0].SlotIndex = 642 - RUNTIME_INVENTORY_TOTAL_SIZE;
    character->TemporaryInventoryInfo.Slots[0].Item.Serial = 123;
    character->TemporaryInventoryInfo.Slots[0].ItemOptions = 20;
    move(character, STORAGE_TYPE_INVENTORY, 642, STORAGE_TYPE_INVENTORY, 370);
    assert(sends == 10 && disconnects == 0 && response.Result == 1 && response.Unknown1 == 0);
    assert(character->TemporaryInventoryInfo.Count == 0);
    assert(RTInventoryGetSlot(NULL, &character->InventoryInfo, 370)->ItemOptions == 30);

    character->TemporaryInventoryInfo.Count = 1;
    character->TemporaryInventoryInfo.Slots[0].SlotIndex = 642 - RUNTIME_INVENTORY_TOTAL_SIZE;
    character->TemporaryInventoryInfo.Slots[0].Item.Serial = 123;
    character->TemporaryInventoryInfo.Slots[0].ItemOptions = 35;
    move(character, STORAGE_TYPE_INVENTORY, 642, STORAGE_TYPE_INVENTORY, 370);
    assert(sends == 11 && disconnects == 0 && response.Result == 1 && response.Unknown1 == 15);
    assert(RTInventoryGetSlot(NULL, &character->InventoryInfo, 370)->ItemOptions == 50);
    assert(character->TemporaryInventoryInfo.Count == 1);
    assert(character->TemporaryInventoryInfo.Slots[0].ItemOptions == 15);

    /* 4. Partial stack merge INV -> INV sets Unknown1 to remaining count */
    RTInventoryGetSlot(NULL, &character->InventoryInfo, 370)->ItemOptions = 45;
    struct _RTItemSlot stackSrc = { .Item.Serial = 123, .ItemOptions = 20, .SlotIndex = 371 };
    assert(RTInventorySetSlot(NULL, &character->InventoryInfo, &stackSrc));
    move(character, STORAGE_TYPE_INVENTORY, 371, STORAGE_TYPE_INVENTORY, 370);
    assert(sends == 12 && disconnects == 0 && response.Result == 1 && response.Unknown1 == 15);
    assert(RTInventoryGetSlot(NULL, &character->InventoryInfo, 370)->ItemOptions == 50);
    assert(RTInventoryGetSlot(NULL, &character->InventoryInfo, 371)->ItemOptions == 15);

    /* 5. Self-move INV -> same INV slot is refused with no mutation */
    inventoryBefore = character->InventoryInfo;
    move(character, STORAGE_TYPE_INVENTORY, 370, STORAGE_TYPE_INVENTORY, 370);
    assert(sends == 13 && disconnects == 0 && response.Result == 0 && response.Unknown1 == 0);
    assert(memcmp(&inventoryBefore, &character->InventoryInfo, sizeof(inventoryBefore)) == 0);

    free(character);
    return 0;
}
