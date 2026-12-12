#include "WorldSvr/ClientProcedures.h"
#include "RuntimeLib/Runtime.h"
#include <assert.h>
Void WarehouseTouch(Int32 AccountID) { (void)AccountID; }
#include <stddef.h>
#include <stdlib.h>

static struct _RTItemData data;
static S2C_DATA_EQUIP_ACCESSORY response;
static unsigned sends, refreshes, notifications;
RTItemDataRef __wrap_RTRuntimeGetItemDataByIndex(RTRuntimeRef runtime, Int32 id) {
    (void)runtime; return id == 123 || id == 456 || id == 789 ? &data : NULL;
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
    (void)socket; (void)connection; assert(!"unexpected disconnect");
}
Void SocketSendAll(SocketRef socket, Void *packet) {
    (void)socket; (void)packet;
}
static struct _RTItemSlot item(UInt64 serial, UInt16 slot) {
    struct _RTItemSlot value = {0}; value.Item.Serial=serial; value.SlotIndex=slot;
    value.ItemOptions=serial+2000; value.Unknown1=serial+1000; value.ItemDuration.Serial=1234;
    return value;
}
static void check(RTItemSlotRef value, UInt64 serial, UInt16 slot) {
    struct _RTItemSlot expected=item(serial,slot);
    assert(value && !memcmp(value,&expected,sizeof(expected)));
}
static void invoke(RTRuntimeRef runtime, RTCharacterRef c, C2S_DATA_EQUIP_ACCESSORY *p, unsigned result) {
    unsigned before=sends;
    PROC_EQUIP_ACCESSORY(NULL,NULL,NULL,NULL,runtime,c,p);
    assert(sends==before+1 && response.Command==486 && response.Result==result);
}
int main(void) {
    _Static_assert(sizeof(C2S_DATA_EQUIP_ACCESSORY)==22,"native request size");
    _Static_assert(offsetof(C2S_DATA_EQUIP_ACCESSORY,SourceIndex)==10,"source");
    _Static_assert(offsetof(C2S_DATA_EQUIP_ACCESSORY,DestinationIndex)==14,"destination");
    _Static_assert(offsetof(C2S_DATA_EQUIP_ACCESSORY,Context)==18,"context");
    _Static_assert(sizeof(S2C_DATA_EQUIP_ACCESSORY)==7,"receiver result");
    RTRuntimeRef runtime=calloc(1,sizeof(*runtime));
    RTCharacterRef c=calloc(1,sizeof(*c)); assert(runtime && c);
    c->ClientVersion=681; c->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level=200;
    C2S_DATA_EQUIP_ACCESSORY p={0}; p.Signature.Length=sizeof(p);
    p.SourceIndex=52; p.DestinationIndex=52;
    const Int32 types[]={RUNTIME_ITEM_TYPE_EARRING,RUNTIME_ITEM_TYPE_BRACELET,RUNTIME_ITEM_TYPE_RING};
    const UInt16 groups[][4]={{13,14,0,0},{15,16,0,0},{8,9,17,18}};
    for(unsigned group=0;group<3;group++) {
        p.Context=group+1;
        memset(&c->InventoryInfo,0,sizeof(c->InventoryInfo));
        memset(&c->EquipmentInfo,0,sizeof(c->EquipmentInfo));
        data.ItemType=types[group]; data.MinLevel=150;
        c->InventoryInfo.Count=1; c->InventoryInfo.Slots[0]=item(123,52);
        invoke(runtime,c,&p,1);
        check(RTEquipmentGetSlot(runtime,&c->EquipmentInfo,groups[group][0]),123,groups[group][0]);
        assert(c->InventoryInfo.Count==0);
        // A second click pushes the previous first item into the second slot.
        c->InventoryInfo.Count=1; c->InventoryInfo.Slots[0]=item(456,52);
        invoke(runtime,c,&p,1);
        check(RTEquipmentGetSlot(runtime,&c->EquipmentInfo,groups[group][0]),456,groups[group][0]);
        check(RTEquipmentGetSlot(runtime,&c->EquipmentInfo,groups[group][1]),123,groups[group][1]);
        // Fill the remaining ring slots and displace the final equipped item.
        unsigned count=group==2?4:2;
        for(unsigned i=2;i<count;i++) c->EquipmentInfo.Slots[c->EquipmentInfo.Count++]=item(789,groups[group][i]);
        c->InventoryInfo.Count=1; c->InventoryInfo.Slots[0]=item(789,52);
        invoke(runtime,c,&p,1);
        check(RTEquipmentGetSlot(runtime,&c->EquipmentInfo,groups[group][0]),789,groups[group][0]);
        check(RTEquipmentGetSlot(runtime,&c->EquipmentInfo,groups[group][1]),456,groups[group][1]);
        check(RTInventoryGetSlot(runtime,&c->InventoryInfo,52),group==2?789:123,52);
        assert(c->EquipmentInfo.Count==count && c->InventoryInfo.Count==1);
    }
    struct _RTCharacterInventoryInfo inventory=c->InventoryInfo;
    struct _RTCharacterEquipmentInfo equipment=c->EquipmentInfo;
    unsigned refreshBefore=refreshes;
    p.Context=1; invoke(runtime,c,&p,0); p.Context=3;
    p.SourceIndex=512; invoke(runtime,c,&p,0); p.SourceIndex=52;
    p.DestinationIndex=512; invoke(runtime,c,&p,0); p.DestinationIndex=52;
    p.SourceIndex=53; invoke(runtime,c,&p,0); p.SourceIndex=52;
    p.Signature.Length=10; invoke(runtime,c,&p,0); p.Signature.Length=sizeof(p);
    data.ItemType=RUNTIME_ITEM_TYPE_EPAULET; invoke(runtime,c,&p,0);
    data.ItemType=RUNTIME_ITEM_TYPE_RING; data.MinLevel=201; invoke(runtime,c,&p,0);
    assert(!memcmp(&inventory,&c->InventoryInfo,sizeof(inventory)));
    assert(!memcmp(&equipment,&c->EquipmentInfo,sizeof(equipment)));
    assert(refreshes==refreshBefore && notifications==refreshes*2);
    data.MinLevel=150;
    c->InventoryInfo.Slots[c->InventoryInfo.Count++]=item(456,53);
    p.DestinationIndex=53;
    struct _RTCharacterInventoryInfo occupied=c->InventoryInfo;
    invoke(runtime,c,&p,0);
    assert(!memcmp(&occupied,&c->InventoryInfo,sizeof(occupied)));
    c->InventoryInfo=inventory;
    // The client may choose another empty inventory cell for the last item.
    invoke(runtime,c,&p,1);
    assert(!RTInventoryGetSlot(runtime,&c->InventoryInfo,52));
    check(RTInventoryGetSlot(runtime,&c->InventoryInfo,53),789,53);
    c->InventoryInfo=inventory; c->EquipmentInfo=equipment; p.DestinationIndex=52;
    // Roll back even after shifting the first slot if a later record is invalid.
    data.MinLevel=150; c->EquipmentInfo.Slots[1].Item.Serial=999;
    equipment=c->EquipmentInfo;
    invoke(runtime,c,&p,0);
    assert(!memcmp(&inventory,&c->InventoryInfo,sizeof(inventory)));
    assert(!memcmp(&equipment,&c->EquipmentInfo,sizeof(equipment)));
    free(c); free(runtime); return 0;
}
