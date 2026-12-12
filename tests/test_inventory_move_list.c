#include "WorldSvr/ClientProcedures.h"
#include "RuntimeLib/Runtime.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned warehouseSyncs;
Void WarehouseTouch(Int32 AccountID) { (void)AccountID; warehouseSyncs++; }

/* C2S 2167 MOVE_INVENTORY_ITEM_LIST: o cliente EP42 o envia logo apos a extracao para trazer os materiais
   da area de resultado (slots 640..649) para o inventario. A resposta oficial e S2C 2167 de 8 bytes com
   UInt16 = quantidade de itens movidos (captura 20261106-211213: "e2 b7 08 00 77 08 04 00" apos 4 materiais
   e "... 03 00" apos 3). Antes o servidor respondia S2C 2800 (SORT_INVENTORY) e o cliente nao mostrava o item. */
static unsigned sends;
static UInt8 reply[64];
static struct _RTItemData data;
RTItemDataRef __wrap_RTRuntimeGetItemDataByIndex(RTRuntimeRef runtime, Int32 id) {
    (void)runtime; (void)id;
    return &data;
}
Void __wrap_RTCharacterRefreshEquipmentAttributes(RTRuntimeRef runtime, RTCharacterRef character) {
    (void)runtime; (void)character;
}
Void __wrap_RTCharacterNotifyData(RTRuntimeRef runtime, RTCharacterRef character, Int32 type) {
    (void)runtime; (void)character; (void)type;
}
Void SocketSend(SocketRef socket, SocketConnectionRef connection, Void *packet) {
    (void)socket; (void)connection;
    assert(((PacketRef)packet)->Length <= sizeof(reply));
    memcpy(reply, packet, ((PacketRef)packet)->Length);
    sends++;
}
Void SocketDisconnect(SocketRef socket, SocketConnectionRef connection) {
    (void)socket; (void)connection;
    assert(!"unexpected disconnect");
}
Void SocketSendAll(SocketRef socket, Void *packet) { (void)socket; (void)packet; }

static UInt8 request[sizeof(C2S_DATA_MOVE_INVENTORY_ITEM_LIST) + 4 * sizeof(CSC_DATA_ITEM_SLOT_INDEX)];

static C2S_DATA_MOVE_INVENTORY_ITEM_LIST* Build(UInt32 source0, UInt32 target0, UInt32 source1, UInt32 target1, UInt16 count) {
    memset(request, 0, sizeof(request));
    C2S_DATA_MOVE_INVENTORY_ITEM_LIST* packet = (C2S_DATA_MOVE_INVENTORY_ITEM_LIST*)request;
    packet->Command = C2S_MOVE_INVENTORY_ITEM_LIST;
    packet->ItemCount = count;
    packet->Signature.Length = (UInt16)(sizeof(*packet) + count * 2 * sizeof(CSC_DATA_ITEM_SLOT_INDEX));
    CSC_DATA_ITEM_SLOT_INDEX* source = (CSC_DATA_ITEM_SLOT_INDEX*)&packet->Data[0];
    CSC_DATA_ITEM_SLOT_INDEX* target = source + count;
    UInt32 sources[2] = { source0, source1 }, targets[2] = { target0, target1 };
    for (UInt16 i = 0; i < count; i++) {
        source[i].StorageType = STORAGE_TYPE_INVENTORY; source[i].Index = sources[i];
        target[i].StorageType = STORAGE_TYPE_INVENTORY; target[i].Index = targets[i];
    }
    return packet;
}

static int TestExpireWarehouseItem(void) {
    RTRuntimeRef runtime = calloc(1, sizeof(*runtime));
    RTCharacterRef character = calloc(1, sizeof(*character));
    ClientContextRef client = calloc(1, sizeof(*client));
    assert(runtime && character && client);
    character->ClientVersion = 681;
    static struct _ServerContext server;
    RTCharacterWarehouseInfoRef warehouse = (RTCharacterWarehouseInfoRef)&client->Account.WarehouseData;
    warehouse->Info.Count = 2;
    warehouse->Info.Currency = 555;
    warehouse->Slots[0] = (struct _RTItemSlot){
        .Item.Serial = 6477, .SlotIndex = 139, .ItemDuration.Serial = 0x75333d9a,
    };
    warehouse->Slots[1] = (struct _RTItemSlot){
        .Item.Serial = 6477, .SlotIndex = 140, .ItemDuration.Serial = 0xf8000000,
    };
    C2S_DATA_EXPIRE_ITEM packet = {
        .Command = C2S_EXPIRE_ITEM, .ItemSerial = 1, .Storage = 3, .SlotIndex = 139,
    };
    packet.Signature.Length = sizeof(packet);
    S2C_DATA_EXPIRE_ITEM* response = (S2C_DATA_EXPIRE_ITEM*)reply;

    PROC_EXPIRE_ITEM(&server, NULL, client, NULL, runtime, character, &packet);
    assert(response->Signature.Length == 43 && response->Command == 422 && response->Result == 1);
    assert(warehouse->Info.Count == 2 && warehouseSyncs == 0);

    packet.ItemSerial = 6477;
    PROC_EXPIRE_ITEM(&server, NULL, client, NULL, runtime, character, &packet);
    assert(response->Result == 0 && warehouseSyncs == 1);
    assert(warehouse->Info.Count == 1 && warehouse->Info.Currency == 555);
    assert(!RTWarehouseGetSlot(runtime, warehouse, 139));

    packet.SlotIndex = 140;
    PROC_EXPIRE_ITEM(&server, NULL, client, NULL, runtime, character, &packet);
    assert(response->Result == 1 && warehouseSyncs == 1);
    assert(RTWarehouseGetSlot(runtime, warehouse, 140)->Item.Serial == 6477);
    assert(sends == 3);

    free(client);
    free(character);
    free(runtime);
    puts("PASS expiry: only the matching expired warehouse item is removed");
    return 0;
}

int main(int argc, char **argv) {
    if (argc == 2 && strcmp(argv[1], "expire") == 0) return TestExpireWarehouseItem();
    _Static_assert(sizeof(S2C_DATA_MOVE_INVENTORY_ITEM_LIST) == 8, "S2C 2167 oficial tem 8 bytes");
    data.MaxStackSize = 99;
    RTRuntimeRef runtime = calloc(1, sizeof(*runtime));
    RTCharacterRef character = calloc(1, sizeof(*character));
    assert(runtime && character);
    /* dois materiais na area de resultado (640, 641 => temporario 128, 129) */
    const Int32 base = 640 - RUNTIME_INVENTORY_TOTAL_SIZE;
    character->TemporaryInventoryInfo.Count = 2;
    character->TemporaryInventoryInfo.Slots[0].Item.ID = 4064; character->TemporaryInventoryInfo.Slots[0].ItemOptions = 4;
    character->TemporaryInventoryInfo.Slots[0].SlotIndex = (UInt16)base;
    character->TemporaryInventoryInfo.Slots[1].Item.ID = 2903; character->TemporaryInventoryInfo.Slots[1].ItemOptions = 45;
    character->TemporaryInventoryInfo.Slots[1].SlotIndex = (UInt16)(base + 1);

    /* 1. Sucesso: responde S2C 2167, 8 bytes, Result = itens movidos */
    PROC_MOVE_INVENTORY_ITEM_LIST(NULL, NULL, NULL, NULL, runtime, character, Build(640, 48, 641, 49, 2));
    S2C_DATA_MOVE_INVENTORY_ITEM_LIST* response = (S2C_DATA_MOVE_INVENTORY_ITEM_LIST*)reply;
    assert(sends == 1);
    assert(response->Signature.Length == 8);
    assert(response->Command == S2C_MOVE_INVENTORY_ITEM_LIST);
    assert(response->Result == 2);
    assert(RTInventoryGetSlot(runtime, &character->InventoryInfo, 48)->Item.ID == 4064);
    assert(RTInventoryGetSlot(runtime, &character->InventoryInfo, 49)->Item.ID == 2903);
    assert(character->TemporaryInventoryInfo.Count == 0);
    assert(character->SyncMask & RUNTIME_CHARACTER_SYNC_INVENTORY);

    /* 2. Falha (origem vazia): continua S2C 2167, Result 0 */
    PROC_MOVE_INVENTORY_ITEM_LIST(NULL, NULL, NULL, NULL, runtime, character, Build(640, 50, 0, 0, 1));
    assert(sends == 2);
    assert(response->Command == S2C_MOVE_INVENTORY_ITEM_LIST && response->Signature.Length == 8);
    assert(response->Result == 0);

    /* 3. Pergaminhos de opcao com opcoes diferentes nao podem mesclar/corromper */
    data.ItemType = RUNTIME_ITEM_TYPE_FORCE_CORE_ORDER_SHEET;
    data.MaxStackSize = 127;
    character->TemporaryInventoryInfo.Count = 1;
    character->TemporaryInventoryInfo.Slots[0].Item.ID = 2709;
    character->TemporaryInventoryInfo.Slots[0].Item.Serial = 2709;
    character->TemporaryInventoryInfo.Slots[0].ItemOptions = 4865; // Opcao 38, count 1
    character->TemporaryInventoryInfo.Slots[0].SlotIndex = (UInt16)base;

    // Slot 47 com opcao 127 (Opcao 0, count 127)
    struct _RTItemSlot inv_scroll; memset(&inv_scroll, 0, sizeof(inv_scroll));
    inv_scroll.Item.ID = 2709; inv_scroll.Item.Serial = 2709;
    inv_scroll.ItemOptions = 127; inv_scroll.SlotIndex = 47;
    assert(RTInventorySetSlot(runtime, &character->InventoryInfo, &inv_scroll));

    // Tentativa de mover temporario 640 (opcao 4865) para slot 47 (opcao 127) deve falhar
    PROC_MOVE_INVENTORY_ITEM_LIST(NULL, NULL, NULL, NULL, runtime, character, Build(640, 47, 0, 0, 1));
    assert(sends == 3);
    assert(response->Result == 0);
    // Garante que o slot temporario continua intacto com sua opcao 4865
    assert(character->TemporaryInventoryInfo.Count == 1);
    assert(character->TemporaryInventoryInfo.Slots[0].ItemOptions == 4865);
    // E o slot do inventario continua com 127
    assert(RTInventoryGetSlot(runtime, &character->InventoryInfo, 47)->ItemOptions == 127);

    /* 4. Mesclagem parcial INV->INV, INV->WH e auto-movimento INV->INV devem falhar com rollback */
    data.ItemType = 0;
    data.MaxStackSize = 50;
    struct _RTItemSlot s10 = { .Item.Serial = 123, .ItemOptions = 40, .SlotIndex = 10 };
    struct _RTItemSlot s11 = { .Item.Serial = 123, .ItemOptions = 30, .SlotIndex = 11 };
    assert(RTInventorySetSlot(runtime, &character->InventoryInfo, &s10));
    assert(RTInventorySetSlot(runtime, &character->InventoryInfo, &s11));
    PROC_MOVE_INVENTORY_ITEM_LIST(NULL, NULL, NULL, NULL, runtime, character, Build(10, 11, 0, 0, 1));
    assert(sends == 4 && response->Result == 0);
    assert(RTInventoryGetSlot(runtime, &character->InventoryInfo, 10)->ItemOptions == 40);
    assert(RTInventoryGetSlot(runtime, &character->InventoryInfo, 11)->ItemOptions == 30);

    /* INV->WH partial merge refused with rollback of inventory, warehouse, and Alz */
    ClientContextRef client = calloc(1, sizeof(*client));
    assert(client);
    character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] = 100000;
    RTCharacterWarehouseInfoRef wh = (RTCharacterWarehouseInfoRef)&client->Account.WarehouseData;
    wh->Info.Count = 1;
    wh->Slots[0] = (struct _RTItemSlot){ .Item.Serial = 123, .ItemOptions = 30, .SlotIndex = 0 };
    C2S_DATA_MOVE_INVENTORY_ITEM_LIST* whPkt = Build(10, 0, 0, 0, 1);
    CSC_DATA_ITEM_SLOT_INDEX* whDst = (CSC_DATA_ITEM_SLOT_INDEX*)(&whPkt->Data[0] + sizeof(CSC_DATA_ITEM_SLOT_INDEX));
    whDst[0].StorageType = STORAGE_TYPE_WAREHOUSE;
    PROC_MOVE_INVENTORY_ITEM_LIST(NULL, NULL, client, NULL, runtime, character, whPkt);
    assert(sends == 5 && response->Result == 0);
    assert(RTInventoryGetSlot(runtime, &character->InventoryInfo, 10)->ItemOptions == 40);
    assert(wh->Info.Count == 1 && wh->Slots[0].ItemOptions == 30);
    assert(character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] == 100000);
    free(client);

    /* Self-move INV 10 -> INV 10 refused */
    PROC_MOVE_INVENTORY_ITEM_LIST(NULL, NULL, NULL, NULL, runtime, character, Build(10, 10, 0, 0, 1));
    assert(sends == 6 && response->Result == 0);
    assert(RTInventoryGetSlot(runtime, &character->InventoryInfo, 10)->ItemOptions == 40);

    printf("PASS inventory move list (S2C 2167)\n");
    return 0;
}
