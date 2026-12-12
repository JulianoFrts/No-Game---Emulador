#include "WorldSvr/ClientProcedures.h"
#include "WorldSvr/RemoteServices.h"
#include "RuntimeLib/Runtime.h"
#include <assert.h>
Void WarehouseTouch(Int32 AccountID) { (void)AccountID; }
#include <stdlib.h>
#include <stddef.h>

static unsigned sends, disconnects, refreshes, notifications;
static S2C_DATA_SWAP_INVENTORY_ITEM response;
static struct _RTItemData data;
static struct _RTItemData warehouseCard = { .ItemType = RUNTIME_ITEM_TYPE_REMOTE_SHOP2, .Options = {2} };
RTItemDataRef __wrap_RTRuntimeGetItemDataByIndex(RTRuntimeRef runtime, Int32 id) {
    (void)runtime;
    if (id == 2335) return &warehouseCard;
    return id == 123 || id == 789 || id == 456 ? &data : NULL;
}
Void __wrap_RTCharacterRefreshEquipmentAttributes(RTRuntimeRef runtime, RTCharacterRef character) {
    (void)runtime; (void)character; refreshes++;
}
Void __wrap_RTCharacterNotifyData(RTRuntimeRef runtime, RTCharacterRef character, Int32 type) {
    (void)runtime; (void)character; (void)type; notifications++;
}
Void SocketSend(SocketRef socket, SocketConnectionRef connection, Void *packet) {
    (void)socket; (void)connection;
    assert(((PacketRef)packet)->Length == sizeof(response));
    memcpy(&response, packet, sizeof(response)); sends++;
}
Void SocketDisconnect(SocketRef socket, SocketConnectionRef connection) {
    (void)socket; (void)connection; disconnects++;
}
Void SocketSendAll(SocketRef socket, Void *packet) {
    (void)socket; (void)packet;
}
static struct _RTItemSlot item(UInt64 serial, UInt16 slot, UInt64 options) {
    struct _RTItemSlot value = {0};
    value.Item.Serial=serial; value.SlotIndex=slot; value.ItemOptions=options;
    value.Unknown1=serial+1; value.ItemDuration.Serial=1234;
    return value;
}
static void check(RTItemSlotRef value, UInt64 serial, UInt16 slot, UInt64 options) {
    assert(value && value->Item.Serial==serial && value->SlotIndex==slot);
    assert(value->ItemOptions==options && value->Unknown1==serial+1);
    assert(value->ItemDuration.Serial==1234);
}
static void invokeWithClient(RTRuntimeRef runtime, RTCharacterRef character, ClientContextRef client,
    C2S_DATA_SWAP_INVENTORY_ITEM *packet, unsigned result) {
    unsigned before=sends;
    PROC_SWAP_INVENTORY_ITEM(NULL,NULL,client,NULL,runtime,character,packet);
    assert(sends==before+1 && disconnects==0);
    assert(response.Command==2166 && response.Result==result);
}
static void invoke(RTRuntimeRef runtime, RTCharacterRef character, C2S_DATA_SWAP_INVENTORY_ITEM *packet, unsigned result) {
    invokeWithClient(runtime, character, NULL, packet, result);
}
int main(void) {
    _Static_assert(sizeof(C2S_DATA_SWAP_INVENTORY_ITEM)==54,"native request");
    _Static_assert(offsetof(C2S_DATA_SWAP_INVENTORY_ITEM,Source)==10,"source offset");
    _Static_assert(offsetof(C2S_DATA_SWAP_INVENTORY_ITEM,SourceAlternate)==18,"alternate source offset");
    _Static_assert(offsetof(C2S_DATA_SWAP_INVENTORY_ITEM,Destination)==26,"destination offset");
    _Static_assert(offsetof(C2S_DATA_SWAP_INVENTORY_ITEM,DestinationAlternate)==34,"alternate destination offset");
    _Static_assert(sizeof(S2C_DATA_SWAP_INVENTORY_ITEM)==7,"receiver reads result at six");
    RTCharacterRef character=calloc(1,sizeof(*character));
    RTRuntimeRef runtime=calloc(1,sizeof(*runtime)); assert(character && runtime);
    character->ClientVersion=681;
    character->InventoryInfo.Count=1; character->InventoryInfo.Slots[0]=item(123,52,0x30003f8e);
    character->EquipmentInfo.Count=1; character->EquipmentInfo.Slots[0]=item(789,4,987);
    C2S_DATA_SWAP_INVENTORY_ITEM packet={0}; packet.Signature.Length=sizeof(packet);
    packet.Source=(CSC_DATA_ITEM_SLOT_INDEX){0,52};
    packet.Destination=(CSC_DATA_ITEM_SLOT_INDEX){1,4};
    packet.SourceAlternate=(CSC_DATA_ITEM_SLOT_INDEX){7,0xffffffff};
    packet.DestinationAlternate=(CSC_DATA_ITEM_SLOT_INDEX){7,0xffffffff};
    invoke(runtime,character,&packet,1);
    check(RTEquipmentGetSlot(runtime,&character->EquipmentInfo,4),123,4,0x30003f8e);
    check(RTInventoryGetSlot(runtime,&character->InventoryInfo,52),789,52,987);
    assert(character->InventoryInfo.Count==1 && character->EquipmentInfo.Count==1);
    assert(refreshes==1 && notifications==2);
    assert((character->SyncMask&(RUNTIME_CHARACTER_SYNC_EQUIPMENT|RUNTIME_CHARACTER_SYNC_INVENTORY))==
           (RUNTIME_CHARACTER_SYNC_EQUIPMENT|RUNTIME_CHARACTER_SYNC_INVENTORY));
    /* The receiver executes three swaps, with optional relocation destinations. */
    packet.SourceAlternate=(CSC_DATA_ITEM_SLOT_INDEX){0,54};
    packet.DestinationAlternate=(CSC_DATA_ITEM_SLOT_INDEX){0,53};
    invoke(runtime,character,&packet,1);
    assert(!RTInventoryGetSlot(runtime,&character->InventoryInfo,52));
    assert(!RTEquipmentGetSlot(runtime,&character->EquipmentInfo,4));
    check(RTInventoryGetSlot(runtime,&character->InventoryInfo,53),123,53,0x30003f8e);
    check(RTInventoryGetSlot(runtime,&character->InventoryInfo,54),789,54,987);
    /* Invalid source, unsupported storage/tail and truncated request respond
       with 2166/Result=0 and preserve both complete blocks. */
    struct _RTCharacterInventoryInfo inventory=character->InventoryInfo;
    struct _RTCharacterEquipmentInfo equipment=character->EquipmentInfo;
    packet.Source.Index=512; invoke(runtime,character,&packet,0);
    packet.Source=(CSC_DATA_ITEM_SLOT_INDEX){0,53};
    packet.Destination=(CSC_DATA_ITEM_SLOT_INDEX){0,54};
    packet.SourceAlternate=(CSC_DATA_ITEM_SLOT_INDEX){7,0xffffffff};
    packet.DestinationAlternate=(CSC_DATA_ITEM_SLOT_INDEX){2,0};
    invoke(runtime,character,&packet,0);
    packet.DestinationAlternate.StorageType=7;
    packet.WarehouseAccessType=1; invoke(runtime,character,&packet,0);
    packet.WarehouseAccessType=0; packet.Signature.Length=10; invoke(runtime,character,&packet,0);
    assert(!memcmp(&inventory,&character->InventoryInfo,sizeof(inventory)));
    assert(!memcmp(&equipment,&character->EquipmentInfo,sizeof(equipment)));
    /* Failure in a later relocation rolls back an already performed swap. */
    packet.Signature.Length=sizeof(packet);
    character->InventoryInfo.Slots[2]=item(999,55,4321);
    character->InventoryInfo.Count=3;
    packet.DestinationAlternate=(CSC_DATA_ITEM_SLOT_INDEX){0,55};
    inventory=character->InventoryInfo;
    unsigned refreshBefore=refreshes, notificationsBefore=notifications;
    invoke(runtime,character,&packet,0);
    assert(!memcmp(&inventory,&character->InventoryInfo,sizeof(inventory)));
    assert(!memcmp(&equipment,&character->EquipmentInfo,sizeof(equipment)));
    assert(refreshes==refreshBefore && notifications==notificationsBefore);

    ClientContextRef client = calloc(1, sizeof(*client));
    assert(client);
    RTCharacterWarehouseInfoRef warehouse = (RTCharacterWarehouseInfoRef)&client->Account.WarehouseData;
    warehouse->Info.Count = 1;
    warehouse->Slots[0] = item(456, 4, 6);
    packet.Destination = (CSC_DATA_ITEM_SLOT_INDEX){STORAGE_TYPE_WAREHOUSE, 4};
    packet.DestinationAlternate = (CSC_DATA_ITEM_SLOT_INDEX){7, 0xffffffff};
    packet.WarehouseAccessType = WAREHOUSE_ACCESS_REMOTE_CARD;
    packet.WarehouseCardSlot = 56;
    invokeWithClient(runtime, character, client, &packet, 0);
    check(RTWarehouseGetSlot(runtime, warehouse, 4), 456, 4, 6);
    struct _RTItemSlot card = item(2335, 56, 0);
    assert(RTInventorySetSlot(runtime, &character->InventoryInfo, &card));
    invokeWithClient(runtime, character, client, &packet, 1);
    check(RTInventoryGetSlot(runtime, &character->InventoryInfo, 53), 456, 53, 6);
    check(RTWarehouseGetSlot(runtime, warehouse, 4), 123, 4, 0x30003f8e);
    assert(RTInventoryClearSlot(runtime, &character->InventoryInfo, 56));
    invokeWithClient(runtime, character, client, &packet, 0);
    check(RTWarehouseGetSlot(runtime, warehouse, 4), 123, 4, 0x30003f8e);
    free(client);
    free(character); free(runtime);
    return 0;
}
