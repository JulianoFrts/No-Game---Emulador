#include "WorldSvr/ClientProcedures.h"
#include "WorldSvr/RemoteServices.h"
#include "WorldSvr/RequestCraft.h"
#include "RuntimeLib/Runtime.h"
#include <assert.h>
#include <stddef.h>
#include <stdlib.h>

_Static_assert(offsetof(C2S_DATA_SELL_ITEM, RemoteShopCardSlot) == 11, "EP42 sell card slot");
static unsigned sends, disconnects;
static S2C_DATA_BUY_ITEM response;
static S2C_DATA_SELL_ITEM sellResponse;
Void RequestCraftSetFavorite(ClientContextRef client, UInt32 requestCode, Bool enabled) {
    (void)client; (void)requestCode; (void)enabled;
}
RTItemDataRef __wrap_RTRuntimeGetItemDataByIndex(RTRuntimeRef runtime, Int32 index) {
    if (index == 1275) return &runtime->ItemData[1];
    /* Item decoding has its own tests; admit any generated ID here so a broken
     * random-debug branch fails deterministically instead of looping on lookup. */
    return &runtime->ItemData[0];
}
Void SocketSend(SocketRef socket, SocketConnectionRef connection, Void *packet) {
    (void)socket; (void)connection;
    if (((PacketRef)packet)->Length == sizeof(sellResponse)) {
        memcpy(&sellResponse, packet, sizeof(sellResponse));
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
int main(int argc, char **argv) {
    assert(argc == 2);
    RTRuntimeRef runtime = calloc(1, sizeof(*runtime));
    RTCharacterRef character = calloc(1, sizeof(*character));
    C2S_DATA_BUY_ITEM *packet = calloc(1, sizeof(*packet) + sizeof(Int32));
    assert(runtime && character && packet);
    runtime->ItemDataCount = 1;
    runtime->ShopDataCount = 1;
    RTShopDataRef shop = &runtime->ShopData[0];
    shop->WorldID = 1;
    shop->NpcID = 46;
    shop->ItemCount = 1;
    shop->Items[0].SlotID = 64;
    shop->Items[0].ItemID = strcmp(argv[1], "454") == 0 ? 454 : 33556422;
    shop->Items[0].ItemOption = 7;
    struct _RTShopItemData before = shop->Items[0];
    character->Info.Position.WorldID = 1;
    character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] = 10;
    packet->Signature.Length = sizeof(*packet) + sizeof(Int32);
    packet->NpcID = 46;
    packet->SlotIndex = 64;
    packet->ItemID = before.ItemID;
    packet->ItemOptions = before.ItemOption;
    packet->InventoryIndexCount = 1;
    for (int attempt = 0; attempt < 2; attempt++) {
        packet->InventoryIndex[0] = 51 + attempt;
        PROC_BUY_ITEM(NULL, NULL, NULL, NULL, runtime, character, packet);
        assert(disconnects == 0 && sends == (unsigned)attempt + 1);
        assert(response.Command == 161 && response.ItemID == (UInt64)before.ItemID);
        assert(response.ItemOptions == (UInt64)before.ItemOption);
        assert(character->InventoryInfo.Count == (UInt32)attempt + 1);
        RTItemSlotRef slot = RTInventoryGetSlot(runtime, &character->InventoryInfo, 51 + attempt);
        assert(slot && slot->Item.Serial == (UInt64)before.ItemID && slot->ItemOptions == (UInt64)before.ItemOption);
        assert(memcmp(&before, &shop->Items[0], sizeof(before)) == 0);
        // Items without any price cost 1 Alz by default (WorldSvr/OnShop.c ShopAlzPrice)
        assert(character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] == (UInt64)(9 - attempt));
    }
    shop->WorldID = 0;
    shop->NpcID = REMOTE_SHOP_NPC_ID;
    runtime->ShopDataCount = 2;
    runtime->ShopData[1].WorldID = character->Info.Position.WorldID;
    runtime->ShopData[1].NpcID = REMOTE_SHOP_NPC_ID;
    packet->NpcID = REMOTE_SHOP_NPC_ID;
    packet->InventoryIndex[0] = 53;
    PROC_BUY_ITEM(NULL, NULL, NULL, NULL, runtime, character, packet);
    assert(sends == 3 && !disconnects && response.Unknown1 == 1 && character->InventoryInfo.Count == 2);

    runtime->ItemData[1] = (struct _RTItemData){ .ItemID = 1275, .ItemType = RUNTIME_ITEM_TYPE_REMOTE_SHOP2, .Options = {1} };
    struct _RTItemSlot card = { .Item.ID = 1275, .SlotIndex = 54 };
    assert(RTInventorySetSlot(runtime, &character->InventoryInfo, &card));
    PROC_BUY_ITEM(NULL, NULL, NULL, NULL, runtime, character, packet);
    assert(sends == 4 && !disconnects && response.ItemID == (UInt64)before.ItemID);
    assert(RTInventoryGetSlot(runtime, &character->InventoryInfo, 54)->Item.ID == 1275);
    assert(character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] == 7);

    C2S_DATA_SELL_ITEM* sale = calloc(1, sizeof(*sale) + sizeof(Int32));
    assert(sale);
    sale->Signature.Length = sizeof(*sale) + sizeof(Int32);
    sale->NpcID = REMOTE_SHOP_NPC_ID;
    sale->RemoteShopCardSlot = 54;
    sale->InventoryIndexCount = 1;
    sale->InventoryIndex[0] = 53;
    PROC_SELL_ITEM(NULL, NULL, NULL, NULL, runtime, character, sale);
    assert(sends == 5 && !disconnects && sellResponse.Command == 162 && !sellResponse.Unknown1);
    assert(!RTInventoryGetSlot(runtime, &character->InventoryInfo, 53));
    assert(RTInventoryClearSlot(runtime, &character->InventoryInfo, 54));
    sale->InventoryIndex[0] = 51;
    PROC_SELL_ITEM(NULL, NULL, NULL, NULL, runtime, character, sale);
    assert(sends == 6 && !disconnects && sellResponse.Unknown1 == 1);
    assert(RTInventoryGetSlot(runtime, &character->InventoryInfo, 51));
    free(sale);
    free(packet);
    free(character);
    free(runtime);
    return 0;
}
