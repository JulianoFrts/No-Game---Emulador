#include "WorldSvr/ClientProcedures.h"
#include "RuntimeLib/Runtime.h"
#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned syncs;
/* ServerSyncWarehouse (static em OnInventory.c) marca o Bau como aberto e manda ao Master: conta as sincronizacoes */
Void WarehouseTouch(Int32 AccountID) { (void)AccountID; syncs++; }

/* "Classificar Itens" do Bau (C2S/S2C 2802). O cliente EP42 calcula a ordem e manda a permutacao inteira
 * (emissor sub_1408D6D10: 4108 bytes = cabecalho 10 + Count + 1024 origens + 1024 destinos); o oficial responde
 * S2C 2802 de 7 bytes com 1 (captura 20261106-225020: "e2 b7 07 00 f2 0a 01"), como o 2800 do inventario. */
static struct _RTItemData data;
static UInt16 command;
static UInt8 result;
static unsigned sends;
RTItemDataRef __wrap_RTRuntimeGetItemDataByIndex(RTRuntimeRef r, Int32 id) { (void)r; (void)id; return &data; }
Void __wrap_RTCharacterRefreshEquipmentAttributes(RTRuntimeRef r, RTCharacterRef c) { (void)r; (void)c; assert(0); }
Void __wrap_RTCharacterNotifyData(RTRuntimeRef r, RTCharacterRef c, Int32 t) { (void)r; (void)c; (void)t; assert(0); }
Void SocketSend(SocketRef s, SocketConnectionRef c, Void* p) {
    (void)s; (void)c;
    assert(((PacketRef)p)->Length == sizeof(S2C_DATA_SORT_WAREHOUSE));
    command = ((S2C_DATA_SORT_WAREHOUSE*)p)->Command;
    result = ((S2C_DATA_SORT_WAREHOUSE*)p)->Success;
    sends++;
}
Void SocketDisconnect(SocketRef s, SocketConnectionRef c) { (void)s; (void)c; assert(0); }
Void SocketSendAll(SocketRef s, Void* p) { (void)s; (void)p; }

static struct _RTItemSlot Item(UInt64 id, UInt16 slot, UInt64 options) {
    struct _RTItemSlot v = { 0 };
    v.Item.Serial = id; v.SlotIndex = slot; v.ItemOptions = options; v.ItemDuration.Serial = 789;
    return v;
}

static C2S_DATA_SORT_WAREHOUSE request;
static void Sort(RTRuntimeRef r, RTCharacterRef c, ClientContextRef client, UInt8 expected) {
    unsigned before = sends;
    static struct _ServerContext server;
    PROC_SORT_WAREHOUSE(&server, NULL, client, NULL, r, c, &request);
    assert(sends == before + 1 && command == 2802 && result == expected);
}

int main(void) {
    _Static_assert(sizeof(C2S_DATA_SORT_WAREHOUSE) == 4108, "emissor do cliente: 4108 bytes");
    _Static_assert(offsetof(C2S_DATA_SORT_WAREHOUSE, DestinationIndices) == 2060, "destinos depois de 1024 origens");
    RTRuntimeRef r = calloc(1, sizeof(*r));
    RTCharacterRef c = calloc(1, sizeof(*c));
    ClientContextRef client = calloc(1, sizeof(*client));
    assert(r && c && client);
    c->ClientVersion = 681;
    data.MaxStackSize = 100;
    RTCharacterWarehouseInfoRef warehouse = (RTCharacterWarehouseInfoRef)&client->Account.WarehouseData;
    warehouse->Info.Count = 3;
    warehouse->Info.Currency = 555;
    warehouse->Slots[0] = Item(123, 5, 11);
    warehouse->Slots[1] = Item(456, 200, 22);
    warehouse->Slots[2] = Item(789, 900, 33);

    /* 1. Permutacao valida (com ciclo): 5->0, 200->1, 900->200 */
    request.Signature.Length = sizeof(request);
    request.Count = 3;
    request.SourceIndices[0] = 5;   request.DestinationIndices[0] = 0;
    request.SourceIndices[1] = 200; request.DestinationIndices[1] = 1;
    request.SourceIndices[2] = 900; request.DestinationIndices[2] = 200;
    Sort(r, c, client, 1);
    assert(RTWarehouseGetSlot(r, warehouse, 0)->ItemOptions == 11);
    assert(RTWarehouseGetSlot(r, warehouse, 1)->ItemOptions == 22);
    assert(RTWarehouseGetSlot(r, warehouse, 200)->ItemOptions == 33);
    assert(!RTWarehouseGetSlot(r, warehouse, 5) && !RTWarehouseGetSlot(r, warehouse, 900));
    assert(warehouse->Info.Count == 3 && warehouse->Info.Currency == 555);
    assert(syncs == 1);

    /* 2. Invalidas nao mudam nada: destino repetido, origem vazia, fora do Bau, tamanho errado */
    struct _RTCharacterWarehouseInfo before = *warehouse;
    request.SourceIndices[0] = 0; request.DestinationIndices[0] = 7;
    request.SourceIndices[1] = 1; request.DestinationIndices[1] = 7;
    request.Count = 2;
    Sort(r, c, client, 0);
    request.SourceIndices[1] = 3; request.DestinationIndices[1] = 8;  /* slot 3 vazio */
    Sort(r, c, client, 0);
    request.SourceIndices[1] = 1; request.DestinationIndices[1] = 1024;
    Sort(r, c, client, 0);
    request.DestinationIndices[1] = 8; request.Signature.Length = 12;
    Sort(r, c, client, 0);
    request.Signature.Length = sizeof(request); request.Count = 1025;
    Sort(r, c, client, 0);
    assert(!memcmp(&before, warehouse, sizeof(before)));
    assert(syncs == 1);

    printf("PASS warehouse sort 2802\n");
    return 0;
}
