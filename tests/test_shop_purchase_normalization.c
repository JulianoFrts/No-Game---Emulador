#include "WorldSvr/ClientProcedures.h"
#include "RuntimeLib/Runtime.h"
#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include "WorldSvr/RequestCraft.h"

static unsigned sends, disconnects;
static S2C_DATA_BUY_ITEM response;

RTItemDataRef __wrap_RTRuntimeGetItemDataByIndex(RTRuntimeRef runtime, Int32 index) {
    if ((index & RUNTIME_ITEM_MASK_INDEX) == 33557335) return &runtime->ItemData[1];
    return &runtime->ItemData[0];
}

Void RequestCraftSetFavorite(ClientContextRef client, UInt32 code, Bool enabled) {
    (void)client; (void)code; (void)enabled;
    assert(!"unrelated request craft handler invoked");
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

int main(void) {
    // 1. Verify item ID normalization logic
    UInt32 raw_id = 67113051; // 0x0400105B
    UInt32 normalized_id = raw_id & RUNTIME_ITEM_MASK_INDEX;
    assert(normalized_id == 67108955); // 0x0400005B
    assert(raw_id & RUNTIME_ITEM_MASK_ACCOUNT_BINDING);

    // 2. Setup runtime, character, shop
    RTRuntimeRef runtime = calloc(1, sizeof(*runtime));
    RTCharacterRef character = calloc(1, sizeof(*character));
    C2S_DATA_BUY_ITEM *packet = calloc(1, sizeof(*packet) + sizeof(Int32));
    assert(runtime && character && packet);

    runtime->ItemDataCount = 1;
    runtime->ItemData[0].ItemID = 67108955;
    runtime->ItemData[0].ItemType = RUNTIME_ITEM_TYPE_QUEST_S;
    runtime->ItemData[0].Width = 1;
    runtime->ItemData[0].Height = 1;

    runtime->ShopDataCount = 1;
    RTShopDataRef shop = &runtime->ShopData[0];
    shop->WorldID = 1;
    shop->NpcID = 46;
    shop->ItemCount = 1;
    shop->Items[0].TabID = 3;
    shop->Items[0].SlotID = 19;
    shop->Items[0].ItemID = 67108955;
    shop->Items[0].ItemProperty = 16384;
    shop->Items[0].ItemOption = 1;
    shop->Items[0].Price = 400000;

    character->Info.Position.WorldID = 1;
    character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] = 1000000;

    // 3. Purchase packet from client
    packet->Signature.Length = sizeof(*packet) + sizeof(Int32);
    packet->NpcID = 46;
    packet->TabIndex = 3;
    packet->SlotIndex = 19;
    packet->ItemID = 67108955;
    packet->ItemOptions = 1;
    packet->InventoryIndexCount = 1;
    packet->InventoryIndex[0] = 10;

    PROC_BUY_ITEM(NULL, NULL, NULL, NULL, runtime, character, packet);

    assert(disconnects == 0);
    assert(sends == 1);
    assert(response.Command == 161);
    assert(character->InventoryInfo.Count == 1);

    RTItemSlotRef slot = RTInventoryGetSlot(runtime, &character->InventoryInfo, 10);
    assert(slot != NULL);
    assert((slot->Item.ID & RUNTIME_ITEM_MASK_INDEX) == 67108955);
    assert(slot->ItemOptions == 1);
    assert(character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] == 600000);

    printf("sizeof RTItemSlot: %zu, sizeof RTCharacterInventoryInfo: %zu\n", sizeof(struct _RTItemSlot), sizeof(struct _RTCharacterInventoryInfo));
    printf("offsetof Item: %zu, SlotIndex: %zu, ItemOptions: %zu, Duration: %zu\n",
        offsetof(struct _RTItemSlot, Item),
        offsetof(struct _RTItemSlot, SlotIndex),
        offsetof(struct _RTItemSlot, ItemOptions),
        offsetof(struct _RTItemSlot, ItemDuration));
    free(packet);

    /* EP42 Chloe: pool 179 requires exactly 1000 fragments per Selena. */
    packet = calloc(1, 0x1482 + 2 * sizeof(Int32));
    assert(packet);
    runtime->ItemData[0].ItemID = 33557332;
    runtime->ItemData[0].ItemType = RUNTIME_ITEM_TYPE_UPGRADE_CORE;
    runtime->ItemData[0].MaxStackSize = 9999;
    runtime->ItemData[1] = runtime->ItemData[0];
    runtime->ItemData[1].ItemID = 33557335;
    runtime->ItemDataCount = 2;
    shop->Items[0].ItemID = 34081620;
    shop->Items[0].Price = 0;
    shop->Items[0].PriceID = 179;
    character->ClientVersion = 681;
    memset(&character->InventoryInfo, 0, sizeof character->InventoryInfo);
    character->InventoryInfo.Count = 1;
    character->InventoryInfo.Slots[0] = (struct _RTItemSlot){
        .Item.Serial = RUNTIME_ITEM_FLAG_NO_ACCOUNT_TRANSFER | 33557335,
        .ItemOptions = 2500, .SlotIndex = 9};
    packet->Signature.Length = 0x1482 + 2 * sizeof(Int32);
    packet->NpcID = 46; packet->TabIndex = 3; packet->SlotIndex = 19;
    packet->ItemID = 34081620; packet->ItemOptions = 1;
    packet->InventoryIndexCount = 1;
    Int32 destinations[2] = {10, 11};
    memcpy((UInt8*)packet + 0x1482, destinations, sizeof destinations);
    struct _RTCharacterInventoryInfo before = character->InventoryInfo;
    PROC_BUY_ITEM(NULL,NULL,NULL,NULL,runtime,character,packet);
    assert(response.Unknown1 == 1 && disconnects == 0);
    assert(!memcmp(&before, &character->InventoryInfo, sizeof before));
    packet->ItemPriceCount = 1;
    packet->ItemPriceTable[0].SlotIndexItemPrice = 9;
    packet->ItemPriceTable[0].AmountItemPrice = 1000;
    PROC_BUY_ITEM(NULL,NULL,NULL,NULL,runtime,character,packet);
    assert(response.Unknown1 == 0);
    assert(RTInventoryGetSlot(runtime,&character->InventoryInfo,9)->ItemOptions == 1500);
    slot = RTInventoryGetSlot(runtime,&character->InventoryInfo,10);
    assert(slot && (slot->Item.ID & RUNTIME_ITEM_MASK_INDEX) == 33557332);
    assert(slot->Item.Serial & RUNTIME_ITEM_FLAG_NO_ACCOUNT_TRANSFER);
    /* A valid payment must roll back when the destination is occupied by another item. */
    destinations[0] = 9;
    memcpy((UInt8*)packet + 0x1482, destinations, sizeof destinations);
    before = character->InventoryInfo;
    PROC_BUY_ITEM(NULL,NULL,NULL,NULL,runtime,character,packet);
    assert(response.Unknown1 == 1 && !memcmp(&before,&character->InventoryInfo,sizeof before));
    /* Two requested copies cannot use the cost of one. */
    destinations[0] = 11;
    packet->InventoryIndexCount = 2;
    memcpy((UInt8*)packet + 0x1482, destinations, sizeof destinations);
    PROC_BUY_ITEM(NULL,NULL,NULL,NULL,runtime,character,packet);
    assert(response.Unknown1 == 1 && !memcmp(&before,&character->InventoryInfo,sizeof before));
    free(packet);
    free(character);
    free(runtime);
    return 0;
}
