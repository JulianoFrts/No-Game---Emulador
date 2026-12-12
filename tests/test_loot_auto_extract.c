#include "WorldSvr/ClientProcedures.h"
#include "WorldSvr/Server.h"
#include "RuntimeLib/Runtime.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Extracao na coleta (Auto-Extracao): com Client->HelperAutoExtract ligado, um item limpo e extraivel
   cujo resultado cabe em UM slot e trocado pelo material na propria resposta da coleta (S2C 153). */
static struct _ClientContext client;
static struct _Socket clientSocket;
static struct _ServerContext server;
static RTRuntimeRef runtime;
static RTWorldRef world;
static RTCharacterRef character;
static UInt8 lastLoot[256];
static Int32 lootReplies;

Void SocketSend(SocketRef s, SocketConnectionRef c, Void* p) {
    (void)s; (void)c;
    PacketRef packet = p;
    UInt16 command = 0;
    memcpy(&command, (UInt8*)p + 4, 2);
    if (command == 153) { assert(packet->Length <= sizeof(lastLoot)); memcpy(lastLoot, p, packet->Length); lootReplies++; }
}
Void SocketDisconnect(SocketRef s, SocketConnectionRef c) { (void)s; (void)c; assert(!"Unexpected disconnect"); }
Void SocketSendAll(SocketRef s, Void* p) { (void)s; (void)p; }
static Void event(RTRuntimeRef r, RTEventRef e, Void* u) { (void)r; (void)e; (void)u; }

static S2C_DATA_LOOT_INVENTORY_ITEM* Loot(UInt32 itemId, UInt16 slot) {
    RTItem item = { .ID = itemId };
    RTWorldItemRef worldItem = RTWorldSpawnItem(runtime, world, character->ID, item, 0, 10, 10);
    assert(worldItem);
    C2S_DATA_LOOT_INVENTORY_ITEM request = {0};
    request.Signature.Length = sizeof(request);
    request.Entity = worldItem->ID;
    request.UniqueKey = worldItem->EntityKey;
    request.InventorySlotIndex = slot;
    Int32 before = lootReplies;
    PROC_LOOT_INVENTORY_ITEM(&server, &clientSocket, &client, client.Connection, runtime, character, &request);
    assert(lootReplies == before + 1);
    return (S2C_DATA_LOOT_INVENTORY_ITEM*)lastLoot;
}

int main(void) {
    runtime = RTRuntimeCreate(event, NULL);
    if (!runtime->Context) runtime->Context = calloc(1, sizeof(*runtime->Context));
    assert(runtime->Context);
    world = &runtime->Worlds[RTRuntimeCreateWorld(runtime)];
    world->WorldIndex = 2;
    server.Runtime = runtime;
    server.ClientSocket = &clientSocket;
    ArrayInitializeEmpty(&clientSocket.Connections, sizeof(struct _SocketConnection), 1);

    /* 101 = equipamento extraivel; 102 = material empilhavel (50) */
    runtime->ItemData[0].ItemID = 101; runtime->ItemData[0].ItemType = RUNTIME_ITEM_TYPE_NORMAL_S; runtime->ItemData[0].MaxStackSize = 1;
    runtime->ItemData[1].ItemID = 102; runtime->ItemData[1].ItemType = RUNTIME_ITEM_TYPE_NORMAL_S; runtime->ItemData[1].MaxStackSize = 50;
    runtime->ItemDataCount = 2;

    RTDataDestroyItemRef rule = &runtime->Context->DestroyItemList[runtime->Context->DestroyItemCount++];
    memset(rule, 0, sizeof(*rule));
    rule->ItemIndex = 101; rule->MinEnchantLevel = 0; rule->MaxEnchantLevel = 20; rule->Slot = -1; rule->Epic = -1;
    rule->EpicLevel[0] = -1; rule->EpicOption[0] = -1; rule->AccountBind = -1; rule->CharacterBind = -1; rule->PoolID = 9;
    RTDataDestroyItemPoolRef pool = &runtime->Context->DestroyItemPoolList[runtime->Context->DestroyItemPoolCount++];
    memset(pool, 0, sizeof(*pool));
    pool->PoolID = 9;
    pool->DestroyItemPoolResultCount = 1;
    pool->DestroyItemPoolResultList[0].ItemKind = 102;
    pool->DestroyItemPoolResultList[0].MinCount = 3;
    pool->DestroyItemPoolResultList[0].MaxCount = 3;

    character = RTRuntimeCreateCharacter(runtime);
    character->CharacterIndex = 16;
    character->Info.Position.WorldID = 2;
    SocketConnectionRef connection = ArrayAppendUninitializedElement(&clientSocket.Connections);
    memset(connection, 0, sizeof(*connection));
    connection->Userdata = &client;
    client.Connection = connection;
    client.CharacterIndex = character->CharacterIndex;
    client.CharacterEntity = character->ID;

    /* 1. Flag desligado: fluxo atual, o item coletado entra como esta */
    client.HelperAutoExtract = false;
    S2C_DATA_LOOT_INVENTORY_ITEM* reply = Loot(101, 0);
    assert(reply->Result == S2C_DATA_LOOT_RESULT_SUCCESS);
    assert((reply->ItemID & RUNTIME_ITEM_MASK_INDEX) == 101 && reply->ItemOptions == 0);
    RTItemSlotRef slot = RTInventoryGetSlot(runtime, &character->InventoryInfo, 0);
    assert(slot && slot->Item.ID == 101);

    /* 2. Flag ligado: item limpo e extraivel vira o material (pilha de 3) no mesmo slot pedido */
    client.HelperAutoExtract = true;
    reply = Loot(101, 1);
    assert(reply->Result == S2C_DATA_LOOT_RESULT_SUCCESS);
    assert((reply->ItemID & RUNTIME_ITEM_MASK_INDEX) == 102 && reply->ItemOptions == 3);
    assert(reply->InventorySlotIndex == 1);
    slot = RTInventoryGetSlot(runtime, &character->InventoryInfo, 1);
    assert(slot && slot->Item.ID == 102 && slot->ItemOptions == 3);

    /* 3. Flag ligado, item aprimorado (+1): preservado, entra como esta */
    reply = Loot(101 | (1u << 13), 2);
    assert((reply->ItemID & RUNTIME_ITEM_MASK_INDEX) == 101);
    slot = RTInventoryGetSlot(runtime, &character->InventoryInfo, 2);
    assert(slot && (slot->Item.ID & RUNTIME_ITEM_MASK_INDEX) == 101 && slot->Item.UpgradeLevel == 1);

    /* 4. Flag ligado, item sem regra (o proprio material): entra como esta */
    reply = Loot(102, 3);
    assert((reply->ItemID & RUNTIME_ITEM_MASK_INDEX) == 102);

    printf("PASS loot auto extract (off, on, protected, no rule)\n");
    return 0;
}
