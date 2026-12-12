#include "WorldSvr/ClientProcedures.h"
#include "WorldSvr/Server.h"
#include "RuntimeLib/Runtime.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>

enum { A, B, C, CLIENT_COUNT };
static struct _ClientContext clients[CLIENT_COUNT];
static struct _Socket clientSocket;
static RTCharacterRef characters[CLIENT_COUNT];
static struct _ServerContext server;
static RTRuntimeRef runtime;
static RTWorldRef world;

typedef struct {
    Int32 Receiver;
    UInt16 Command;
    UInt32 Length;
    UInt8 Bytes[512];
} SentPacket;

static SentPacket sentPackets[64];
static Int32 sentCount;

Void SocketSend(SocketRef s, SocketConnectionRef c, Void* p) {
    (void)s;
    PacketRef packet = p;
    assert(sentCount < 64);
    assert(packet->Length <= sizeof(sentPackets[0].Bytes));
    SentPacket* entry = &sentPackets[sentCount++];
    entry->Receiver = -1;
    for (Int32 i = 0; i < CLIENT_COUNT; i++) {
        if (clients[i].Connection == c) entry->Receiver = i;
    }
    entry->Length = packet->Length;
    memcpy(entry->Bytes, p, packet->Length);
    memcpy(&entry->Command, entry->Bytes + 4, 2);
}

Void SocketDisconnect(SocketRef s, SocketConnectionRef c) { (void)s; (void)c; assert(!"Unexpected disconnect"); }
Void SocketSendAll(SocketRef s, Void* p) { (void)s; (void)p; }
static Int32 soloDespawnCount;
static Bool checkSoloDespawn;
static Void event(RTRuntimeRef r, RTEventRef e, Void* u) {
    (void)r;
    (void)u;
    if (!checkSoloDespawn || e->Type != RUNTIME_EVENT_ITEM_DESPAWN) return;
    assert(sentCount == 1 && sentPackets[0].Command == 154);
    assert(e->SourceID.Serial == characters[C]->ID.Serial);
    soloDespawnCount++;
}

static Void reset_packets(Void) { sentCount = 0; }
static SentPacket* find_packet(Int32 receiver, UInt16 command) {
    for (Int32 i = 0; i < sentCount; i++) {
        if (sentPackets[i].Receiver == receiver && sentPackets[i].Command == command) {
            return &sentPackets[i];
        }
    }
    return NULL;
}

int main(void) {
    runtime = RTRuntimeCreate(event, NULL);
    world = &runtime->Worlds[RTRuntimeCreateWorld(runtime)];
    world->WorldIndex = 2;
    server.Runtime = runtime;
    server.ClientSocket = &clientSocket;
    ArrayInitializeEmpty(&clientSocket.Connections, sizeof(struct _SocketConnection), CLIENT_COUNT);

    for (Int32 i = 0; i < 10; i++) {
        runtime->ItemData[i].ItemID = 101 + i;
        runtime->ItemData[i].ItemType = RUNTIME_ITEM_TYPE_NORMAL_S;
    }
    runtime->ItemDataCount = 10;

    for (Int32 i = 0; i < CLIENT_COUNT; i++) {
        characters[i] = RTRuntimeCreateCharacter(runtime);
        characters[i]->CharacterIndex = 16 * (i + 1);
        characters[i]->Info.Position.WorldID = 2;
        characters[i]->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] = 1000;
        SocketConnectionRef connection = ArrayAppendUninitializedElement(&clientSocket.Connections);
        memset(connection, 0, sizeof(*connection));
        connection->Userdata = &clients[i];
        clients[i].Connection = connection;
        clients[i].CharacterIndex = characters[i]->CharacterIndex;
        clients[i].CharacterEntity = characters[i]->ID;
        clients[i].PartyID = (i == C) ? 0 : 0x1000;
        characters[i]->PartyID = clients[i].PartyID;
        clients[i].PartyLeaderIndex = 16;
    }

    /* 1. Solo Loot (PartyID == 0) */
    clients[A].PartyID = 0;
    characters[A]->PartyID = 0;
    RTItem item1 = { .ID = 101 };
    RTWorldItemRef worldItem1 = RTWorldSpawnItem(runtime, world, characters[A]->ID, item1, 0, 10, 10);
    C2S_DATA_LOOT_INVENTORY_ITEM req1 = {0};
    req1.Signature.Length = sizeof(req1);
    req1.Entity = worldItem1->ID;
    req1.UniqueKey = worldItem1->EntityKey;
    req1.InventorySlotIndex = 0;
    reset_packets();
    PROC_LOOT_INVENTORY_ITEM(&server, &clientSocket, &clients[A], clients[A].Connection, runtime, characters[A], &req1);
    assert(find_packet(A, 153) && ((S2C_DATA_LOOT_INVENTORY_ITEM*)find_packet(A, 153)->Bytes)->Result == S2C_DATA_LOOT_RESULT_SUCCESS);
    assert(characters[A]->InventoryInfo.Slots[0].Item.ID == 101);

    /* 2. Party Saques Livres (PartyItemRule == 1) */
    clients[A].PartyID = 0x1000;
    clients[B].PartyID = 0x1000;
    characters[A]->PartyID = clients[A].PartyID;
    clients[A].PartyItemRule = 1;
    clients[B].PartyItemRule = 1;
    RTItem item2 = { .ID = 102 };
    RTWorldItemRef worldItem2 = RTWorldSpawnItem(runtime, world, characters[A]->ID, item2, 0, 10, 10);
    C2S_DATA_LOOT_INVENTORY_ITEM req2 = {0};
    req2.Signature.Length = sizeof(req2);
    req2.Entity = worldItem2->ID;
    req2.UniqueKey = worldItem2->EntityKey;
    req2.InventorySlotIndex = 1;
    reset_packets();
    PROC_LOOT_INVENTORY_ITEM(&server, &clientSocket, &clients[B], clients[B].Connection, runtime, characters[B], &req2);
    assert(find_packet(B, 153) && ((S2C_DATA_LOOT_INVENTORY_ITEM*)find_packet(B, 153)->Bytes)->Result == S2C_DATA_LOOT_RESULT_SUCCESS);
    assert(characters[B]->InventoryInfo.Slots[0].Item.ID == 102);
    assert(!find_packet(A, 2036) && !find_packet(B, 2036)); /* local announcement comes from 197 */

    /* 3. Party Apenas o Lider (PartyItemRule == 3) */
    clients[A].PartyItemRule = 3;
    clients[B].PartyItemRule = 3;
    RTItem item3 = { .ID = 103 };
    RTWorldItemRef worldItem3 = RTWorldSpawnItem(runtime, world, characters[A]->ID, item3, 0, 10, 10);
    C2S_DATA_LOOT_INVENTORY_ITEM req3 = {0};
    req3.Signature.Length = sizeof(req3);
    req3.Entity = worldItem3->ID;
    req3.UniqueKey = worldItem3->EntityKey;
    req3.InventorySlotIndex = 2;
    reset_packets();
    PROC_LOOT_INVENTORY_ITEM(&server, &clientSocket, &clients[B], clients[B].Connection, runtime, characters[B], &req3);
    assert(find_packet(B, 153) && ((S2C_DATA_LOOT_INVENTORY_ITEM*)find_packet(B, 153)->Bytes)->Result == 0x68);
    assert(find_packet(A, 2036) && find_packet(B, 2036));
    assert(((S2C_DATA_PARTY_LOOT_ITEM_NOTIFY*)find_packet(A, 2036)->Bytes)->TargetCharacterIndex == 16);
    /* Leader A confirms with C2S 2037 */
    C2S_DATA_PARTY_LOOT_ITEM_CONFIRM conf3 = {0};
    conf3.Signature.Length = sizeof(conf3);
    conf3.Area = 0;
    conf3.InventorySlotIndex = 5;
    conf3.ItemID = item3.Serial;
    conf3.ItemOptions = 0;
    conf3.Duration = 0;
    reset_packets();
    PROC_PARTY_LOOT_ITEM_CONFIRM(&server, &clientSocket, &clients[A], clients[A].Connection, runtime, characters[A], &conf3);
    assert(find_packet(A, 2037) && ((S2C_DATA_PARTY_LOOT_ITEM_CONFIRM*)find_packet(A, 2037)->Bytes)->Result == 0);
    assert(characters[A]->InventoryInfo.Slots[1].Item.ID == 103 && characters[A]->InventoryInfo.Slots[1].SlotIndex == 5);

    /* 4. Party Por Ordem (PartyItemRule == 2) */
    clients[A].PartyItemRule = 2;
    clients[B].PartyItemRule = 2;
    server.PartyLootTurn[0x1000 % 64] = 0;
    /* Drop 4 looted by A: target must be A */
    RTItem item4 = { .ID = 104 };
    RTWorldItemRef worldItem4 = RTWorldSpawnItem(runtime, world, characters[A]->ID, item4, 0, 10, 10);
    C2S_DATA_LOOT_INVENTORY_ITEM req4 = {0};
    req4.Signature.Length = sizeof(req4);
    req4.Entity = worldItem4->ID;
    req4.UniqueKey = worldItem4->EntityKey;
    req4.InventorySlotIndex = 0;
    reset_packets();
    PROC_LOOT_INVENTORY_ITEM(&server, &clientSocket, &clients[A], clients[A].Connection, runtime, characters[A], &req4);
    assert(find_packet(A, 153) && ((S2C_DATA_LOOT_INVENTORY_ITEM*)find_packet(A, 153)->Bytes)->Result == 0x68);
    assert(((S2C_DATA_PARTY_LOOT_ITEM_NOTIFY*)find_packet(A, 2036)->Bytes)->TargetCharacterIndex == 16);
    /* Drop 5 looted by A: target must be B (round-robin) */
    RTItem item5 = { .ID = 105 };
    RTWorldItemRef worldItem5 = RTWorldSpawnItem(runtime, world, characters[A]->ID, item5, 0, 10, 10);
    C2S_DATA_LOOT_INVENTORY_ITEM req5 = {0};
    req5.Signature.Length = sizeof(req5);
    req5.Entity = worldItem5->ID;
    req5.UniqueKey = worldItem5->EntityKey;
    req5.InventorySlotIndex = 0;
    reset_packets();
    PROC_LOOT_INVENTORY_ITEM(&server, &clientSocket, &clients[A], clients[A].Connection, runtime, characters[A], &req5);
    assert(find_packet(A, 153) && ((S2C_DATA_LOOT_INVENTORY_ITEM*)find_packet(A, 153)->Bytes)->Result == 0x68);
    assert(((S2C_DATA_PARTY_LOOT_ITEM_NOTIFY*)find_packet(A, 2036)->Bytes)->TargetCharacterIndex == 32);

    /* 5. Party Alz (C2S 154) */
    RTItem currency = { .ID = RUNTIME_ITEM_ID_CURRENCY };
    RTWorldItemRef worldAlz = RTWorldSpawnItem(runtime, world, characters[A]->ID, currency, 25, 10, 10);
    UInt8 alzBuf[sizeof(C2S_DATA_LOOT_CURRENCY_ITEM) + sizeof(C2S_DATA_LOOT_CURRENCY_ITEM_INDEX)] = {0};
    C2S_DATA_LOOT_CURRENCY_ITEM* alzReq = (Void*)alzBuf;
    alzReq->Signature.Length = sizeof(alzBuf);
    alzReq->Count = 1;
    alzReq->Data[0].Entity = worldAlz->ID;
    alzReq->Data[0].UniqueKey = worldAlz->EntityKey;
    characters[A]->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] = 100;
    characters[B]->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] = 100;
    reset_packets();
    PROC_LOOT_CURRENCY_ITEM(&server, &clientSocket, &clients[A], clients[A].Connection, runtime, characters[A], alzReq);
    assert(find_packet(A, 154) && ((S2C_DATA_LOOT_CURRENCY_ITEM*)find_packet(A, 154)->Bytes)->Result == 0x62);
    assert(find_packet(A, 2035) && ((S2C_DATA_PARTY_ALZ_NOTIFY*)find_packet(A, 2035)->Bytes)->Amount == 13);
    assert(((S2C_DATA_PARTY_ALZ_NOTIFY*)find_packet(A, 2035)->Bytes)->TotalCurrency == 113);
    assert(find_packet(B, 2035) && ((S2C_DATA_PARTY_ALZ_NOTIFY*)find_packet(B, 2035)->Bytes)->Amount == 12);
    assert(((S2C_DATA_PARTY_ALZ_NOTIFY*)find_packet(B, 2035)->Bytes)->TotalCurrency == 112);

    /* Even without a nearby party recipient, use the green Alz notification
       and suppress the white message from the normal 154 success path. */
    clients[A].PartyID = 0;
    characters[A]->PartyID = 0;
    worldAlz = RTWorldSpawnItem(runtime, world, characters[A]->ID, currency, 17, 10, 10);
    alzReq->Data[0].Entity = worldAlz->ID; alzReq->Data[0].UniqueKey = worldAlz->EntityKey;
    reset_packets();
    PROC_LOOT_CURRENCY_ITEM(&server, &clientSocket, &clients[A], clients[A].Connection, runtime, characters[A], alzReq);
    assert(find_packet(A, 2035));
    assert(((S2C_DATA_PARTY_ALZ_NOTIFY*)find_packet(A, 2035)->Bytes)->Amount == 17);
    assert(((S2C_DATA_PARTY_ALZ_NOTIFY*)find_packet(A, 2035)->Bytes)->TotalCurrency == 130);
    assert(((S2C_DATA_LOOT_CURRENCY_ITEM*)find_packet(A, 154)->Bytes)->Result == 0x62);
    assert(!find_packet(B, 2035));
    clients[A].PartyID = 0x1000;
    characters[A]->PartyID = clients[A].PartyID;

    /* 6. Quest Items in Party */
    runtime->ItemData[5].ItemID = 106;
    runtime->ItemData[5].ItemType = RUNTIME_ITEM_TYPE_QUEST_S;
    runtime->ItemData[6].ItemID = 107;
    runtime->ItemData[6].ItemType = RUNTIME_ITEM_TYPE_QUEST_S;
    runtime->ItemData[7].ItemID = 542;
    runtime->ItemData[7].ItemType = RUNTIME_ITEM_TYPE_QUEST_S;

    runtime->QuestDataCount = 3;
    // Quest 1: requires item 106, count 3
    runtime->QuestData[0].Index = 1;
    runtime->QuestData[0].ID = 1;
    runtime->QuestData[0].MissionItemCount = 1;
    runtime->QuestData[0].MissionItems[0].Value[0] = 106;
    runtime->QuestData[0].MissionItems[0].Value[1] = 0;
    runtime->QuestData[0].MissionItems[0].Value[2] = 3;

    // Quest 2: requires item 107, count 3
    runtime->QuestData[1].Index = 2;
    runtime->QuestData[1].ID = 2;
    runtime->QuestData[1].MissionItemCount = 1;
    runtime->QuestData[1].MissionItems[0].Value[0] = 107;
    runtime->QuestData[1].MissionItems[0].Value[1] = 0;
    runtime->QuestData[1].MissionItems[0].Value[2] = 3;

    // Quest 3: requires item 542, count 3 (unassigned)
    runtime->QuestData[2].Index = 3;
    runtime->QuestData[2].ID = 3;
    runtime->QuestData[2].MissionItemCount = 1;
    runtime->QuestData[2].MissionItems[0].Value[0] = 542;
    runtime->QuestData[2].MissionItems[0].Value[1] = 0;
    runtime->QuestData[2].MissionItems[0].Value[2] = 3;

    // Only Member B has Quest 1 (needs item 106)
    characters[B]->QuestSlotInfo.Count = 1;
    characters[B]->QuestSlotInfo.QuestSlot[0].QuestIndex = 1;
    characters[B]->QuestSlotInfo.QuestSlot[0].Counter[0] = 0;
    characters[A]->QuestSlotInfo.Count = 0;

    // 6.1. Single quest holder (B) under Party Rule 3 (Leader Only, Leader is A):
    // Leader A loots item 106 -> server routes to sole quest owner B!
    clients[A].PartyItemRule = 3;
    clients[B].PartyItemRule = 3;
    RTItem qitem1 = { .ID = 106 };
    RTWorldItemRef worldQItem1 = RTWorldSpawnItem(runtime, world, characters[A]->ID, qitem1, 0, 10, 10);
    worldQItem1->IsQuestDrop = true;
    C2S_DATA_LOOT_INVENTORY_ITEM qreq1 = {0};
    qreq1.Signature.Length = sizeof(qreq1);
    qreq1.Entity = worldQItem1->ID;
    qreq1.UniqueKey = worldQItem1->EntityKey;
    qreq1.InventorySlotIndex = 10;
    reset_packets();
    PROC_LOOT_INVENTORY_ITEM(&server, &clientSocket, &clients[A], clients[A].Connection, runtime, characters[A], &qreq1);
    // Leader A gets 0x68 acknowledgment
    assert(find_packet(A, 153) && ((S2C_DATA_LOOT_INVENTORY_ITEM*)find_packet(A, 153)->Bytes)->Result == 0x68);
    // Notification 2036 targets Member B (32), NOT Leader A (16)!
    assert(find_packet(A, 2036) && ((S2C_DATA_PARTY_LOOT_ITEM_NOTIFY*)find_packet(A, 2036)->Bytes)->TargetCharacterIndex == 32);
    // Member B confirms via 2037:
    C2S_DATA_PARTY_LOOT_ITEM_CONFIRM qconf1 = {0};
    qconf1.Signature.Length = sizeof(qconf1);
    qconf1.InventorySlotIndex = 8;
    qconf1.ItemID = qitem1.Serial;
    reset_packets();
    PROC_PARTY_LOOT_ITEM_CONFIRM(&server, &clientSocket, &clients[B], clients[B].Connection, runtime, characters[B], &qconf1);
    assert(find_packet(B, 2037) && ((S2C_DATA_PARTY_LOOT_ITEM_CONFIRM*)find_packet(B, 2037)->Bytes)->Result == 0);
    // B's quest counter incremented:
    assert(characters[B]->QuestSlotInfo.QuestSlot[0].Counter[0] == 1);

    // 6.2. Single quest holder (B) loots item 106 directly under Rule 3 (Leader Only):
    // B gets it directly into inventory (Result = 0x60), bypassing leader rule!
    RTWorldItemRef worldQItem2 = RTWorldSpawnItem(runtime, world, characters[A]->ID, qitem1, 0, 10, 10);
    worldQItem2->IsQuestDrop = true;
    C2S_DATA_LOOT_INVENTORY_ITEM qreq2 = {0};
    qreq2.Signature.Length = sizeof(qreq2);
    qreq2.Entity = worldQItem2->ID;
    qreq2.UniqueKey = worldQItem2->EntityKey;
    qreq2.InventorySlotIndex = 9;
    reset_packets();
    PROC_LOOT_INVENTORY_ITEM(&server, &clientSocket, &clients[B], clients[B].Connection, runtime, characters[B], &qreq2);
    assert(find_packet(B, 153) && ((S2C_DATA_LOOT_INVENTORY_ITEM*)find_packet(B, 153)->Bytes)->Result == S2C_DATA_LOOT_RESULT_SUCCESS);
    assert(characters[B]->QuestSlotInfo.QuestSlot[0].Counter[0] == 2);

    // 6.3. Multiple quest holders (both A and B have Quest 2 for item 107) under Rule 3 (Leader Only):
    // Drop is FREE LOOT for members who have the quest!
    characters[A]->QuestSlotInfo.Count = 1;
    characters[A]->QuestSlotInfo.QuestSlot[0].QuestIndex = 2;
    characters[A]->QuestSlotInfo.QuestSlot[0].Counter[0] = 0;
    characters[B]->QuestSlotInfo.Count = 2;
    characters[B]->QuestSlotInfo.QuestSlot[1].QuestIndex = 2;
    characters[B]->QuestSlotInfo.QuestSlot[1].Counter[0] = 0;

    RTItem qitem2 = { .ID = 107 };
    RTWorldItemRef worldQItem3 = RTWorldSpawnItem(runtime, world, characters[A]->ID, qitem2, 0, 10, 10);
    worldQItem3->IsQuestDrop = true;
    C2S_DATA_LOOT_INVENTORY_ITEM qreq3 = {0};
    qreq3.Signature.Length = sizeof(qreq3);
    qreq3.Entity = worldQItem3->ID;
    qreq3.UniqueKey = worldQItem3->EntityKey;
    qreq3.InventorySlotIndex = 11;
    reset_packets();
    // Non-leader B loots it directly: free loot among quest members!
    PROC_LOOT_INVENTORY_ITEM(&server, &clientSocket, &clients[B], clients[B].Connection, runtime, characters[B], &qreq3);
    assert(find_packet(B, 153) && ((S2C_DATA_LOOT_INVENTORY_ITEM*)find_packet(B, 153)->Bytes)->Result == S2C_DATA_LOOT_RESULT_SUCCESS);
    assert(characters[B]->QuestSlotInfo.QuestSlot[1].Counter[0] == 1);

    // 6.4. Member without quest (C has no quest for item 107, while A and B need it):
    // Refused because C has no active quest for this quest item!
    clients[C].PartyID = 0x1000;
    characters[C]->PartyID = 0x1000;
    RTWorldItemRef worldQItem4 = RTWorldSpawnItem(runtime, world, characters[A]->ID, qitem2, 0, 10, 10);
    worldQItem4->IsQuestDrop = true;
    C2S_DATA_LOOT_INVENTORY_ITEM qreq4 = {0};
    qreq4.Signature.Length = sizeof(qreq4);
    qreq4.Entity = worldQItem4->ID;
    qreq4.UniqueKey = worldQItem4->EntityKey;
    qreq4.InventorySlotIndex = 12;
    reset_packets();
    PROC_LOOT_INVENTORY_ITEM(&server, &clientSocket, &clients[C], clients[C].Connection, runtime, characters[C], &qreq4);
    assert(find_packet(C, 153) && ((S2C_DATA_LOOT_INVENTORY_ITEM*)find_packet(C, 153)->Bytes)->Result == S2C_DATA_LOOT_RESULT_OWNERSHIP_ERROR);

    // 6.5. No member in party has Quest 3 for item 542:
    // Any member looting it gets OWNERSHIP_ERROR.
    RTItem qitem3 = { .ID = 542 };
    RTWorldItemRef worldQItem5 = RTWorldSpawnItem(runtime, world, characters[A]->ID, qitem3, 0, 10, 10);
    worldQItem5->IsQuestDrop = true;
    C2S_DATA_LOOT_INVENTORY_ITEM qreq5 = {0};
    qreq5.Signature.Length = sizeof(qreq5);
    qreq5.Entity = worldQItem5->ID;
    qreq5.UniqueKey = worldQItem5->EntityKey;
    qreq5.InventorySlotIndex = 13;
    reset_packets();
    PROC_LOOT_INVENTORY_ITEM(&server, &clientSocket, &clients[A], clients[A].Connection, runtime, characters[A], &qreq5);
    assert(find_packet(A, 153) && ((S2C_DATA_LOOT_INVENTORY_ITEM*)find_packet(A, 153)->Bytes)->Result == S2C_DATA_LOOT_RESULT_OWNERSHIP_ERROR);

    // The same item ID from an ordinary mob drop can be collected without a quest.
    clients[A].PartyID = 0;
    characters[A]->PartyID = 0;
    RTWorldItemRef ordinaryDrop = RTWorldSpawnItem(runtime, world, characters[A]->ID, qitem3, 129, 10, 10);
    qreq5.Entity = ordinaryDrop->ID;
    qreq5.UniqueKey = ordinaryDrop->EntityKey;
    reset_packets();
    PROC_LOOT_INVENTORY_ITEM(&server, &clientSocket, &clients[B], clients[B].Connection, runtime, characters[B], &qreq5);
    assert(((S2C_DATA_LOOT_INVENTORY_ITEM*)find_packet(B, 153)->Bytes)->Result == S2C_DATA_LOOT_RESULT_OWNERSHIP_ERROR);
    // The reserved character can still collect after being assigned a new world entity.
    ordinaryDrop->Owner = characters[C]->ID;
    reset_packets();
    PROC_LOOT_INVENTORY_ITEM(&server, &clientSocket, &clients[A], clients[A].Connection, runtime, characters[A], &qreq5);
    assert(((S2C_DATA_LOOT_INVENTORY_ITEM*)find_packet(A, 153)->Bytes)->Result == S2C_DATA_LOOT_RESULT_SUCCESS);
    assert(RTInventoryGetSlot(runtime, &characters[A]->InventoryInfo, 13)->Item.ID == qitem3.ID);
    clients[A].PartyID = 0x1000;
    characters[A]->PartyID = 0x1000;

    /* 7. Full Inventory / Full Alz & 1-Minute Cooldown Fallback */
    // 7.1. Direct Loot with Full Inventory:
    UInt32 savedACount = characters[A]->InventoryInfo.Count;
    characters[A]->InventoryInfo.Count = RUNTIME_INVENTORY_PAGE_SIZE * RUNTIME_INVENTORY_PAGE_COUNT;
    RTItem itemFull1 = { .ID = 109 };
    RTWorldItemRef worldItemFull1 = RTWorldSpawnItem(runtime, world, characters[A]->ID, itemFull1, 0, 10, 10);
    C2S_DATA_LOOT_INVENTORY_ITEM reqFull1 = {0};
    reqFull1.Signature.Length = sizeof(reqFull1);
    reqFull1.Entity = worldItemFull1->ID;
    reqFull1.UniqueKey = worldItemFull1->EntityKey;
    reqFull1.InventorySlotIndex = 20;
    reset_packets();
    PROC_LOOT_INVENTORY_ITEM(&server, &clientSocket, &clients[A], clients[A].Connection, runtime, characters[A], &reqFull1);
    // Returns SLOTINUSE_ERROR (0x63):
    assert(find_packet(A, 153) && ((S2C_DATA_LOOT_INVENTORY_ITEM*)find_packet(A, 153)->Bytes)->Result == S2C_DATA_LOOT_RESULT_SLOTINUSE_ERROR);
    // Item remains on the ground:
    assert(RTWorldGetItem(runtime, world, worldItemFull1->ID, worldItemFull1->EntityKey) != NULL);
    characters[A]->InventoryInfo.Count = savedACount;

    // 7.2. Party Rule 3 (Leader Only) when Leader's Inventory is Full:
    // Leader is A, Teammate B loots item. Within 1 minute cooldown, item must remain on the ground waiting for the Leader!
    characters[A]->InventoryInfo.Count = RUNTIME_INVENTORY_PAGE_SIZE * RUNTIME_INVENTORY_PAGE_COUNT;
    clients[A].PartyItemRule = 3;
    clients[B].PartyItemRule = 3;
    RTItem itemFull2 = { .ID = 110 };
    RTWorldItemRef worldItemFull2 = RTWorldSpawnItem(runtime, world, characters[A]->ID, itemFull2, 0, 10, 10);
    C2S_DATA_LOOT_INVENTORY_ITEM reqFull2 = {0};
    reqFull2.Signature.Length = sizeof(reqFull2);
    reqFull2.Entity = worldItemFull2->ID;
    reqFull2.UniqueKey = worldItemFull2->EntityKey;
    reqFull2.InventorySlotIndex = 21;
    reset_packets();
    PROC_LOOT_INVENTORY_ITEM(&server, &clientSocket, &clients[B], clients[B].Connection, runtime, characters[B], &reqFull2);
    // Collector B receives SLOTINUSE_ERROR (0x63):
    assert(find_packet(B, 153) && ((S2C_DATA_LOOT_INVENTORY_ITEM*)find_packet(B, 153)->Bytes)->Result == S2C_DATA_LOOT_RESULT_SLOTINUSE_ERROR);
    // Item is NOT despawned:
    assert(RTWorldGetItem(runtime, world, worldItemFull2->ID, worldItemFull2->EntityKey) != NULL);
    // No notify 2036 sent:
    assert(!find_packet(A, 2036) && !find_packet(B, 2036));

    // 7.3. 1-Minute Cooldown Expiration on Leader-Full Item:
    // 60 seconds have elapsed. Item is now free for any party member!
    worldItemFull2->OwnershipExpiration = 1;
    reset_packets();
    PROC_LOOT_INVENTORY_ITEM(&server, &clientSocket, &clients[B], clients[B].Connection, runtime, characters[B], &reqFull2);
    // Collector B successfully loots it directly into B's inventory:
    assert(find_packet(B, 153) && ((S2C_DATA_LOOT_INVENTORY_ITEM*)find_packet(B, 153)->Bytes)->Result == S2C_DATA_LOOT_RESULT_SUCCESS);
    assert(RTWorldGetItem(runtime, world, worldItemFull2->ID, worldItemFull2->EntityKey) == NULL);
    characters[A]->InventoryInfo.Count = savedACount;

    // 7.4. Currency (Alz) Full:
    characters[A]->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] = RUNTIME_CHARACTER_MAX_ALZ;
    RTItem currencyFull = { .ID = RUNTIME_ITEM_ID_CURRENCY };
    RTWorldItemRef worldAlzFull = RTWorldSpawnItem(runtime, world, characters[A]->ID, currencyFull, 5000, 10, 10);
    UInt8 alzFullBuf[sizeof(C2S_DATA_LOOT_CURRENCY_ITEM) + sizeof(C2S_DATA_LOOT_CURRENCY_ITEM_INDEX)] = {0};
    C2S_DATA_LOOT_CURRENCY_ITEM* alzFullReq = (Void*)alzFullBuf;
    alzFullReq->Signature.Length = sizeof(alzFullBuf);
    alzFullReq->Count = 1;
    alzFullReq->Data[0].Entity = worldAlzFull->ID;
    alzFullReq->Data[0].UniqueKey = worldAlzFull->EntityKey;
    reset_packets();
    PROC_LOOT_CURRENCY_ITEM(&server, &clientSocket, &clients[A], clients[A].Connection, runtime, characters[A], alzFullReq);
    // Returns SLOTINUSE_ERROR (0x63):
    assert(find_packet(A, 154) && ((S2C_DATA_LOOT_CURRENCY_ITEM*)find_packet(A, 154)->Bytes)->Result == S2C_DATA_LOOT_RESULT_SLOTINUSE_ERROR);
    // Alz item remains on the ground:
    assert(RTWorldGetItem(runtime, world, worldAlzFull->ID, worldAlzFull->EntityKey) != NULL);

    // After 1 minute cooldown expires, teammate B (whose Alz is not full) loots it:
    worldAlzFull->OwnershipExpiration = 1;
    characters[B]->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] = 100;
    reset_packets();
    PROC_LOOT_CURRENCY_ITEM(&server, &clientSocket, &clients[B], clients[B].Connection, runtime, characters[B], alzFullReq);
    // Successfully collected and despawned from the ground:
    assert(RTWorldGetItem(runtime, world, worldAlzFull->ID, worldAlzFull->EntityKey) == NULL);

    // 8. Party Chat / Item Loot Announcement (C2S 197 -> S2C 236)
    // Wire packet matching real official capture from user log (61 bytes):
    // e2 b7 3d 00 00 00 00 00 c5 00 31 00 2c 00 fe fe a3 [Juliano] obteve $12#Espada de Damascus$. 00 00 00
    clients[C].PartyID = 0; // Put C outside the party to test isolation
    characters[C]->PartyID = 0;
    clients[C].ClientVersion = 681;
    characters[C]->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] = 100;
    UInt8 soloBuf[sizeof(C2S_DATA_LOOT_CURRENCY_ITEM) + 3 * sizeof(C2S_DATA_LOOT_CURRENCY_ITEM_INDEX)] = {0};
    C2S_DATA_LOOT_CURRENCY_ITEM* solo = (Void*)soloBuf;
    solo->Signature.Length = sizeof(soloBuf);
    solo->Count = 3;
    for (Int32 I = 0; I < 2; I++) {
        RTWorldItemRef Pile = RTWorldSpawnItem(runtime, world, characters[C]->ID, currency, 10 + I, 10, 10);
        solo->Data[I].Entity = Pile->ID;
        solo->Data[I].UniqueKey = Pile->EntityKey;
    }
    solo->Data[2] = solo->Data[0];
    checkSoloDespawn = true;
    reset_packets();
    PROC_LOOT_CURRENCY_ITEM(&server, &clientSocket, &clients[C], clients[C].Connection, runtime, characters[C], solo);
    checkSoloDespawn = false;
    assert(soloDespawnCount == 2);
    SentPacket* SoloResult = find_packet(C, 154);
    assert(SoloResult && SoloResult->Length == 35 && SoloResult->Bytes[6] == 3);
    assert(SoloResult->Bytes[8] == 0x60 && SoloResult->Bytes[17] == 0x60 && SoloResult->Bytes[26] == 0x62);
    UInt64 FirstBalance, SecondBalance;
    memcpy(&FirstBalance, SoloResult->Bytes + 9, sizeof(FirstBalance));
    memcpy(&SecondBalance, SoloResult->Bytes + 18, sizeof(SecondBalance));
    assert(FirstBalance == 110 && SecondBalance == 121);

    RTWorldItemRef expiredItem = RTWorldSpawnItem(runtime, world, characters[C]->ID, item1, 0, 10, 10);
    RTWorldItemRef expiredAlz = RTWorldSpawnItem(runtime, world, characters[C]->ID, currency, 10, 10, 10);
    RTWorldItemRef freshDrop = RTWorldSpawnItem(runtime, world, characters[C]->ID, item1, 0, 10, 10);
    RTEntity itemEntity = expiredItem->ID, alzEntity = expiredAlz->ID, freshEntity = freshDrop->ID;
    UInt16 itemKey = expiredItem->EntityKey, alzKey = expiredAlz->EntityKey, freshKey = freshDrop->EntityKey;
    expiredItem->Timestamp = expiredAlz->Timestamp = GetMonotonicMilliseconds() - 60000;
    Int32 entityCountBeforeExpiration = runtime->EntityCount;
    RTWorldUpdate(runtime, world);
    assert(!RTWorldGetItem(runtime, world, itemEntity, itemKey));
    assert(!RTWorldGetItem(runtime, world, alzEntity, alzKey));
    assert(RTWorldGetItem(runtime, world, freshEntity, freshKey));
    assert(runtime->EntityCount == entityCountBeforeExpiration - 2);

    UInt8 rawPartyMsg[61] = {
        0xe2, 0xb7, 0x3d, 0x00, 0x00, 0x00, 0x00, 0x00, 0xc5, 0x00, 0x31, 0x00, 0x2c, 0x00,
        0xfe, 0xfe, 0xa3, '[', 'J', 'u', 'l', 'i', 'a', 'n', 'o', ']', ' ', 'o', 'b', 't', 'e', 'v', 'e', ' ',
        '$', '1', '2', '#', 'E', 's', 'p', 'a', 'd', 'a', ' ', 'd', 'e', ' ', 'D', 'a', 'm', 'a', 's', 'c', 'u', 's', '$', '.',
        0x00, 0x00, 0x00
    };
    C2S_DATA_MESSAGE_PARTY* partyReq = (Void*)rawPartyMsg;
    reset_packets();
    PROC_MESSAGE_PARTY(&server, &clientSocket, &clients[A], clients[A].Connection, runtime, characters[A], partyReq);

    // Both party members (A and B) must receive S2C 236 (MESSAGE_PARTY):
    SentPacket* pktA = find_packet(A, 236);
    SentPacket* pktB = find_packet(B, 236);
    assert(pktA != NULL);
    assert(pktB != NULL);
    // Receiver C (no party) must NOT receive it:
    assert(find_packet(C, 236) == NULL);

    S2C_DATA_MESSAGE_PARTY* nfyA = (Void*)pktA->Bytes;
    assert(nfyA->Command == 236);
    assert(nfyA->CharacterIndex == characters[A]->CharacterIndex);
    assert(nfyA->PayloadLength == 49);
    assert(pktA->Length == sizeof(S2C_DATA_MESSAGE_PARTY) + 49);
    assert(memcmp(nfyA->Payload, rawPartyMsg + 12, 49) == 0);

    // Sending from client with no party (C) does not broadcast:
    reset_packets();
    PROC_MESSAGE_PARTY(&server, &clientSocket, &clients[C], clients[C].Connection, runtime, characters[C], partyReq);
    assert(find_packet(A, 236) == NULL);
    assert(find_packet(B, 236) == NULL);
    assert(find_packet(C, 236) == NULL);

    return 0;
}
