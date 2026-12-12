#include "WorldSvr/ClientProcedures.h"
#include "RuntimeLib/Runtime.h"
#include <assert.h>
Void WarehouseTouch(Int32 AccountID) { (void)AccountID; }
#include <stdlib.h>

static unsigned sends, disconnects;
static S2C_DATA_MOVE_INVENTORY_ITEM response;
static S2C_DATA_SWAP_INVENTORY_ITEM swapResponse;
static struct _RTItemData itemData;
Void __wrap_RTCharacterRefreshEquipmentAttributes(RTRuntimeRef runtime, RTCharacterRef character) { (void)runtime; (void)character; }
Void __wrap_RTCharacterNotifyData(RTRuntimeRef runtime, RTCharacterRef character, Int32 type) { (void)runtime; (void)character; (void)type; }
RTItemDataRef __wrap_RTRuntimeGetItemDataByIndex(RTRuntimeRef runtime, Int32 index) {
    (void)runtime;
    return index == 123 || index == 789 ? &itemData : NULL;
}
Void SocketSend(SocketRef socket, SocketConnectionRef connection, Void *packet) {
    (void)socket; (void)connection;
    if (((S2C_DATA_SWAP_INVENTORY_ITEM *)packet)->Command == S2C_SWAP_INVENTORY_ITEM) {
        assert(((PacketRef)packet)->Length == sizeof(swapResponse));
        memcpy(&swapResponse, packet, sizeof(swapResponse));
    } else {
        assert(((PacketRef)packet)->Length == sizeof(response));
        memcpy(&response, packet, sizeof(response));
    }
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
    /* Pet slot: deny a non-pet and unavailable metadata without mutation. */
    character->EquipmentInfo.Count = 0;
    character->InventoryInfo.Count = 1;
    character->InventoryInfo.Slots[0].SlotIndex = 52;
    character->InventoryInfo.Slots[0].Item.Serial = 123;
    itemData.ItemType = 14;
    equipmentBefore = character->EquipmentInfo; inventoryBefore = character->InventoryInfo;
    move(character, STORAGE_TYPE_INVENTORY, 52, STORAGE_TYPE_EQUIPMENT, 11);
    assert(response.Result == 0);
    assert(memcmp(&equipmentBefore, &character->EquipmentInfo, sizeof(equipmentBefore)) == 0);
    assert(memcmp(&inventoryBefore, &character->InventoryInfo, sizeof(inventoryBefore)) == 0);
    itemData.ItemType = 51; itemData.MinLevel = 2;
    character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level = 1;
    move(character, STORAGE_TYPE_INVENTORY, 52, STORAGE_TYPE_EQUIPMENT, 11);
    assert(response.Result == 0);
    character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level = 2;
    move(character, STORAGE_TYPE_INVENTORY, 52, STORAGE_TYPE_EQUIPMENT, 11);
    assert(response.Result == 1 && character->EquipmentInfo.Count == 1);
    assert(character->EquipmentInfo.Slots[0].ItemOptions == inventoryBefore.Slots[0].ItemOptions);
    move(character, STORAGE_TYPE_EQUIPMENT, 11, STORAGE_TYPE_INVENTORY, 52);
    assert(response.Result == 1 && character->EquipmentInfo.Count == 0);
    character->EquipmentInfo.Count = 1;
    character->EquipmentInfo.Slots[0].SlotIndex = 11;
    character->EquipmentInfo.Slots[0].Item.Serial = 789;
    C2S_DATA_SWAP_INVENTORY_ITEM swap = {0};
    swap.Signature.Length = sizeof(swap);
    swap.Source.StorageType = STORAGE_TYPE_INVENTORY; swap.Source.Index = 52;
    swap.Destination.StorageType = STORAGE_TYPE_EQUIPMENT; swap.Destination.Index = 11;
    swap.DestinationAlternate.StorageType = 7; swap.SourceAlternate.StorageType = 7;
    itemData.ItemType = 14;
    equipmentBefore = character->EquipmentInfo; inventoryBefore = character->InventoryInfo;
    PROC_SWAP_INVENTORY_ITEM(NULL, NULL, NULL, NULL, NULL, character, &swap);
    assert(swapResponse.Result == 0);
    assert(memcmp(&equipmentBefore, &character->EquipmentInfo, sizeof(equipmentBefore)) == 0);
    assert(memcmp(&inventoryBefore, &character->InventoryInfo, sizeof(inventoryBefore)) == 0);
    itemData.ItemType = 51;
    PROC_SWAP_INVENTORY_ITEM(NULL, NULL, NULL, NULL, NULL, character, &swap);
    assert(swapResponse.Result == 1 && character->EquipmentInfo.Slots[0].Item.Serial == 123);
    free(character);
    return 0;
}

