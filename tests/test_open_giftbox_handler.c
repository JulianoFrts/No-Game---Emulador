#include <stdio.h>
#include "WorldSvr/ClientProtocol.h"
#include "WorldSvr/ClientProcedures.h"
#include "WorldSvr/SpecialBoxRules.h"
#include <assert.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

/* Caixa de Presente (Especial): tamanhos de pacote lidos do cliente EP42 e regras dos dados oficiais (SpecialBox.scp do EP36).
   Regressao antiga mantida: um 2819 curto (cifra dessincronizada) derrubava o World ao ler alem do tamanho. */

static unsigned sends, disconnects;
static UInt8 reply[512];

Void SocketSend(SocketRef socket, SocketConnectionRef connection, Void* packet) {
    (void)socket; (void)connection;
    assert(((PacketRef)packet)->Length <= sizeof(reply));
    memcpy(reply, packet, ((PacketRef)packet)->Length);
    sends++;
}
Void SocketDisconnect(SocketRef socket, SocketConnectionRef connection) { (void)socket; (void)connection; disconnects++; }

/* Dependencias do handler que este teste nao exercita */
Int64 SpecialBoxElapsed(ClientContextRef Client, Int32 Box) { (void)Client; (void)Box; return 0; }
Void SpecialBoxSetElapsed(ClientContextRef Client, Int32 Box, Int64 Elapsed) { (void)Client; (void)Box; (void)Elapsed; }
Void SpecialBoxRestart(ClientContextRef Client, Int32 Box) {
    if (Client && Box >= 0 && Box < SPECIAL_BOX_COUNT) {
        Client->SpecialBoxes[Box].Rolled = false;
    }
}
Bool SpecialBoxSave(ClientContextRef Client, Int32 Box) { (void)Client; (void)Box; return true; }
Bool SpecialBoxSavePoints(ClientContextRef Client) { (void)Client; return true; }
Bool WalletSpendGems(Int32 AccountID, UInt64 Amount, UInt64* Balance) { (void)AccountID; (void)Amount; *Balance = 0; return false; }

static void TestWireSizes(void) {
    // Tamanhos dos emissores/receptores do cliente EP42
    assert(sizeof(C2S_DATA_OPEN_GIFTBOX) == 11);
    assert(sizeof(C2S_DATA_OPEN_GIFTBOX_RECEIVE) == 13 + 4);
    assert(sizeof(C2S_DATA_OPEN_SPECIAL_GIFTBOX) == 10);
    assert(sizeof(C2S_DATA_RECEIVE_SPECIAL_GIFTBOX) == 12);
    assert(sizeof(S2C_DATA_OPEN_GIFTBOX) == 24);
    assert(offsetof(S2C_DATA_OPEN_GIFTBOX, ItemID) == 8);
    assert(offsetof(S2C_DATA_OPEN_GIFTBOX_RECEIVE, ElapsedTime) == 8);
    assert(offsetof(S2C_DATA_OPEN_GIFTBOX_RECEIVE, TotalTime) == 0x10);
    assert(sizeof(S2C_DATA_OPEN_GIFTBOX_RECEIVE) == 0x19);
    assert(sizeof(S2C_DATA_GIFTBOX_ITEM) == 22);
    assert(offsetof(S2C_DATA_OPEN_SPECIAL_GIFTBOX, ItemID) == 7);
    assert(offsetof(S2C_DATA_PURCHASE_PREMIUM_SERVICE, ForceGemCount) == 0xE);
}

static void TestShortReceiveDisconnects(void) {
    sends = 0; disconnects = 0;
    struct _Socket socket = { 0 };
    struct _SocketConnection connection = { 0 };
    struct _RTCharacter character = { 0 };
    struct _ClientContext client = { 0 };
    C2S_DATA_OPEN_GIFTBOX_RECEIVE packet = { 0 };
    packet.Signature.Length = sizeof(packet) - 1;
    packet.Count = 1;
    PROC_OPEN_GIFTBOX_RECEIVE(NULL, &socket, &client, &connection, NULL, &character, &packet);
    assert(disconnects == 1 && sends == 0);

    // Count diz 2 slots mas o pacote so tem 1
    sends = 0; disconnects = 0;
    packet.Signature.Length = sizeof(packet);
    packet.Count = 2;
    PROC_OPEN_GIFTBOX_RECEIVE(NULL, &socket, &client, &connection, NULL, &character, &packet);
    assert(disconnects == 1 && sends == 0);
}

static void TestReceiveWithoutRollIsRefused(void) {
    sends = 0; disconnects = 0;
    struct _Socket socket = { 0 };
    struct _SocketConnection connection = { 0 };
    struct _RTCharacter character = { 0 };
    struct _ClientContext client = { 0 };
    client.SpecialBoxLoaded = true;
    C2S_DATA_OPEN_GIFTBOX_RECEIVE packet = { 0 };
    packet.Signature.Length = sizeof(packet);
    packet.Count = 1;
    PROC_OPEN_GIFTBOX_RECEIVE(NULL, &socket, &client, &connection, NULL, &character, &packet);
    assert(disconnects == 0 && sends == 1);
}

static void TestRules(void) {
    // Tempos: soma das chances 100, faixa 10 min a 90 min
    assert(SpecialBoxPickTimer(0, 0) == 600);
    assert(SpecialBoxPickTimer(0, 2) == 600 && SpecialBoxPickTimer(0, 3) == 900);
    assert(SpecialBoxPickTimer(0, 99) == 5400);
    assert(SpecialBoxPickTimer(1, 4) == 600 && SpecialBoxPickTimer(1, 5) == 900 && SpecialBoxPickTimer(1, 99) == 5400);
    // Caixas liberadas: Normal, Premium, Extra e Superior (o cliente decide quais mostra); PC travada
    assert(SpecialBoxEnabled(0) && SpecialBoxEnabled(1) && SpecialBoxEnabled(2) && SpecialBoxEnabled(3) && !SpecialBoxEnabled(4));
    Int32 RewardCount = 0;
    assert(SpecialBoxRewards(4, &RewardCount) == NULL && RewardCount == 0);
    assert(SpecialBoxPickTimer(3, 0) == 300 && SpecialBoxPickTimer(3, 99) == 3600);
    assert(SpecialBoxCountBonus(3, 6) == 2 && SpecialBoxCountBonus(3, 13) == 2 && SpecialBoxCountBonus(3, 19) == 3);
    // Tempo Bonus da janela: soma das caixas (10 min) + 5 s de tolerancia, igual para todas
    assert(SpecialBoxReady(2, 1214, 1350));                                   // Extra com 2:16 faltando (print 15/11)
    assert(SpecialBoxReady(3, 0, 225));                                        // Superior curta abre a qualquer momento
    assert(SpecialBoxReady(0, 745, 1350) && !SpecialBoxReady(0, 744, 1350));  // 10 min + 5 s antes do fim
    // Premios: os pesos somam 100% (1.000.000) em todas as tabelas
    for (Int32 Box = 0; Box <= 3; Box++) {
        const SpecialBoxReward *Rewards = SpecialBoxRewards(Box, &RewardCount);
        UInt32 Sum = 0;
        for (Int32 i = 0; i < RewardCount; i++) Sum += Rewards[i].Weight;
        assert(Sum == 1000000);
    }
    // Premium: bonus x2 na 10a e na 20a abertura
    assert(SpecialBoxCountBonus(1, 9) == 2 && SpecialBoxCountBonus(1, 19) == 2 && SpecialBoxCountBonus(1, 10) == 1);
    UInt32 Total = 0;
    Total = 0;
    for (size_t i = 0; i < sizeof(kSpecialBoxSpecialRewards) / sizeof(kSpecialBoxSpecialRewards[0]); i++) Total += kSpecialBoxSpecialRewards[i].Weight;
    assert(Total == 1000000);
    assert(SpecialBoxPickReward(kSpecialBoxNormalRewards, 15, 0) == 0);
    assert(SpecialBoxPickReward(kSpecialBoxNormalRewards, 15, 299999) == 0);
    assert(SpecialBoxPickReward(kSpecialBoxNormalRewards, 15, 300000) == 1);
    assert(SpecialBoxPickReward(kSpecialBoxNormalRewards, 15, 999999) == 14);
    // RareBoost x5: Cupom mantem o peso, o resto multiplica (Normal: 930000 de Cupom + 70000*5 = 1.280.000)
    assert(SpecialBoxPickRewardBoosted(kSpecialBoxNormalRewards, 15, 929999, 5) == 4);
    assert(SpecialBoxPickRewardBoosted(kSpecialBoxNormalRewards, 15, 930000, 5) == 5);
    assert(SpecialBoxPickRewardBoosted(kSpecialBoxNormalRewards, 15, 1279999, 5) == 14);
    // Gems pela abertura paga: 3 na 1a, 7 na 25a, nenhuma depois; precos do print de 15/11 (pagas 10/3/1/10)
    assert(SpecialBoxPrice(0, 0) == 3 && SpecialBoxPrice(0, 24) == 7 && SpecialBoxPrice(0, 25) == 0);
    assert(SpecialBoxPrice(0, 10) == 5 && SpecialBoxPrice(1, 3) == 4 && SpecialBoxPrice(2, 1) == 4 && SpecialBoxPrice(3, 10) == 7);
    // Bonus: a 20a abertura dobra a pilha
    assert(SpecialBoxCountBonus(0, 18) == 1 && SpecialBoxCountBonus(0, 19) == 2 && SpecialBoxCountBonus(0, 20) == 1);
    SpecialBoxReward Potion = { 3103, 50, 0, 1, 31 };
    assert(SpecialBoxRewardOptions(&Potion, true, 1) == 50 && SpecialBoxRewardOptions(&Potion, true, 2) == 100);
    SpecialBoxReward Core = { 9, 1, 0, 1, 0 };
    assert(SpecialBoxRewardOptions(&Core, false, 2) == 0);
    // Registro do INITIALIZE: Elapsed em +5 e Total em +13 (0x1402e39dc)
    UInt8 Record[SPECIAL_BOX_RECORD_SIZE];
    SpecialBoxWriteRecord(Record, 0, 3, 1, 120, 600, 1);
    UInt64 Elapsed, TotalTime;
    memcpy(&Elapsed, Record + 5, 8);
    memcpy(&TotalTime, Record + 13, 8);
    assert(Record[0] == 0 && Record[1] == 3 && Record[3] == 1 && Elapsed == 120 && TotalTime == 600 && Record[21] == 1);
}

static void TestPlanDelivery(void) {
    UInt64 opts[16];
    UInt16 stacks[16];

    // Non-stackable core: 1/2/3 slots with opts=0, stack=1
    assert(SpecialBoxPlanDelivery(1, 0, 1, opts, stacks, 16) == 1 && opts[0] == 0 && stacks[0] == 1);
    assert(SpecialBoxPlanDelivery(1, 0, 2, opts, stacks, 16) == 2 &&
           opts[0] == 0 && stacks[0] == 1 && opts[1] == 0 && stacks[1] == 1);
    assert(SpecialBoxPlanDelivery(1, 0, 3, opts, stacks, 16) == 3 &&
           opts[2] == 0 && stacks[2] == 1);

    // Potion 50/50 (BaseCount >= ClientMaxStack): Bonus slots of 50
    assert(SpecialBoxPlanDelivery(50, 50, 1, opts, stacks, 16) == 1 && opts[0] == 50 && stacks[0] == 50);
    assert(SpecialBoxPlanDelivery(50, 50, 2, opts, stacks, 16) == 2 &&
           opts[0] == 50 && stacks[0] == 50 && opts[1] == 50 && stacks[1] == 50);
    assert(SpecialBoxPlanDelivery(50, 50, 3, opts, stacks, 16) == 3 &&
           opts[2] == 50 && stacks[2] == 50);

    // Coupon (ClientMaxStack=999, BaseOptions=5): 1 slot of 5*Bonus
    assert(SpecialBoxPlanDelivery(999, 5, 1, opts, stacks, 16) == 1 && opts[0] == 5 && stacks[0] == 5);
    assert(SpecialBoxPlanDelivery(999, 5, 2, opts, stacks, 16) == 1 && opts[0] == 10 && stacks[0] == 10);
    assert(SpecialBoxPlanDelivery(999, 5, 3, opts, stacks, 16) == 1 && opts[0] == 15 && stacks[0] == 15);

    // Stack overflow split (ClientMaxStack=50, BaseOptions=40, Bonus=2 -> 80 -> 50 + 30)
    assert(SpecialBoxPlanDelivery(50, 40, 2, opts, stacks, 16) == 2 &&
           opts[0] == 50 && stacks[0] == 50 && opts[1] == 30 && stacks[1] == 30);
}

static void AddTestItem(RTRuntimeRef runtime, Int32 id, Int32 clientMaxStack, Int32 serverMaxStack) {
    RTItemDataRef d = &runtime->ItemData[runtime->ItemDataCount++];
    memset(d, 0, sizeof(*d));
    d->ItemID = id;
    d->ClientMaxStackSize = clientMaxStack;
    d->MaxStackSize = serverMaxStack;
}

static void TestMultiSlotReceiveAndCycle20(void) {
    RTRuntimeRef runtime = calloc(1, sizeof(*runtime));
    assert(runtime);
    AddTestItem(runtime, 2, 1, 999);
    AddTestItem(runtime, 3107, 50, 999);
    AddTestItem(runtime, 33556525, 999, 999);

    struct _Socket socket = { 0 };
    struct _SocketConnection connection = { 0 };
    RTCharacterRef character = calloc(1, sizeof(*character));
    ClientContextRef client = calloc(1, sizeof(*client));
    assert(character && client);
    client->SpecialBoxLoaded = true;
    client->CharacterDatabaseID = 1;

    // 1. Box 3, ReceivedCount=13 (14th opening -> Bonus x2), Force Core ID=2
    client->SpecialBoxes[3].ReceivedCount = 13;
    client->SpecialBoxes[3].Rolled = true;
    client->SpecialBoxes[3].RewardItem = 2;
    client->SpecialBoxes[3].RewardOptions = 0;

    UInt8 buf[sizeof(C2S_DATA_OPEN_GIFTBOX_RECEIVE) + 4 * sizeof(C2S_DATA_OPEN_GIFTBOX_ITEMSLOT)];
    C2S_DATA_OPEN_GIFTBOX_RECEIVE* pkt = (C2S_DATA_OPEN_GIFTBOX_RECEIVE*)buf;
    S2C_DATA_OPEN_GIFTBOX_RECEIVE* rsp = (S2C_DATA_OPEN_GIFTBOX_RECEIVE*)reply;

    // Count=1 refused
    memset(buf, 0, sizeof(buf));
    pkt->Signature.Length = sizeof(C2S_DATA_OPEN_GIFTBOX_RECEIVE);
    pkt->SlotIndex = 3;
    pkt->Count = 1;
    pkt->Data[0].InventorySlotIndex = 98;
    pkt->Data[0].StackSize = 1;
    sends = 0; disconnects = 0;
    PROC_OPEN_GIFTBOX_RECEIVE(NULL, &socket, client, &connection, runtime, character, pkt);
    assert(disconnects == 0 && sends == 1 && rsp->Count == 0);
    assert(character->InventoryInfo.Count == 0 && client->SpecialBoxes[3].Rolled && client->SpecialBoxes[3].ReceivedCount == 13);

    // Count=2 with duplicate slot refused
    memset(buf, 0, sizeof(buf));
    pkt->Signature.Length = sizeof(C2S_DATA_OPEN_GIFTBOX_RECEIVE) + sizeof(C2S_DATA_OPEN_GIFTBOX_ITEMSLOT);
    pkt->SlotIndex = 3;
    pkt->Count = 2;
    pkt->Data[0].InventorySlotIndex = 98; pkt->Data[0].StackSize = 1;
    pkt->Data[1].InventorySlotIndex = 98; pkt->Data[1].StackSize = 1;
    PROC_OPEN_GIFTBOX_RECEIVE(NULL, &socket, client, &connection, runtime, character, pkt);
    assert(disconnects == 0 && sends == 2 && rsp->Count == 0 && character->InventoryInfo.Count == 0);

    // Count=2 with second slot occupied refused atomically
    struct _RTItemSlot blocker = { .Item.Serial = 2, .SlotIndex = 99 };
    assert(RTInventorySetSlot(runtime, &character->InventoryInfo, &blocker));
    pkt->Data[1].InventorySlotIndex = 99;
    PROC_OPEN_GIFTBOX_RECEIVE(NULL, &socket, client, &connection, runtime, character, pkt);
    assert(disconnects == 0 && sends == 3 && rsp->Count == 0);
    assert(character->InventoryInfo.Count == 1 && !RTInventoryGetSlot(runtime, &character->InventoryInfo, 98));

    // Count=2 with two free slots (98, 100) succeeds
    pkt->Data[1].InventorySlotIndex = 100;
    PROC_OPEN_GIFTBOX_RECEIVE(NULL, &socket, client, &connection, runtime, character, pkt);
    assert(disconnects == 0 && sends == 4 && rsp->Count == 1 && rsp->ItemCount == 2);
    assert(rsp->Signature.Length == sizeof(S2C_DATA_OPEN_GIFTBOX_RECEIVE) + 2 * sizeof(S2C_DATA_GIFTBOX_ITEM));
    S2C_DATA_GIFTBOX_ITEM* items = (S2C_DATA_GIFTBOX_ITEM*)(reply + sizeof(S2C_DATA_OPEN_GIFTBOX_RECEIVE));
    assert(items[0].ItemID == 2 && items[0].ItemOptions == 0 && items[0].InventorySlotIndex == 98);
    assert(items[1].ItemID == 2 && items[1].ItemOptions == 0 && items[1].InventorySlotIndex == 100);
    assert(RTInventoryGetSlot(runtime, &character->InventoryInfo, 98)->ItemOptions == 0);
    assert(RTInventoryGetSlot(runtime, &character->InventoryInfo, 100)->ItemOptions == 0);
    assert(client->SpecialBoxes[3].ReceivedCount == 14 && !client->SpecialBoxes[3].Rolled);

    // 2. Box 3, ReceivedCount=19 (20th opening -> Bonus x3), Potion 3107 (ClientMaxStack=50, Base=50)
    client->SpecialBoxes[3].ReceivedCount = 19;
    client->SpecialBoxes[3].Rolled = true;
    client->SpecialBoxes[3].RewardItem = 3107;
    client->SpecialBoxes[3].RewardOptions = 50;
    memset(buf, 0, sizeof(buf));
    pkt->Signature.Length = sizeof(C2S_DATA_OPEN_GIFTBOX_RECEIVE) + 2 * sizeof(C2S_DATA_OPEN_GIFTBOX_ITEMSLOT);
    pkt->SlotIndex = 3;
    pkt->Count = 3;
    pkt->Data[0].InventorySlotIndex = 101; pkt->Data[0].StackSize = 50;
    pkt->Data[1].InventorySlotIndex = 102; pkt->Data[1].StackSize = 50;
    pkt->Data[2].InventorySlotIndex = 103; pkt->Data[2].StackSize = 50;
    PROC_OPEN_GIFTBOX_RECEIVE(NULL, &socket, client, &connection, runtime, character, pkt);
    assert(disconnects == 0 && sends == 5 && rsp->Count == 1 && rsp->ItemCount == 3);
    assert(RTInventoryGetSlot(runtime, &character->InventoryInfo, 101)->ItemOptions == 50);
    assert(RTInventoryGetSlot(runtime, &character->InventoryInfo, 102)->ItemOptions == 50);
    assert(RTInventoryGetSlot(runtime, &character->InventoryInfo, 103)->ItemOptions == 50);
    assert(client->SpecialBoxes[3].ReceivedCount == 0);

    // 3. Box 1, ReceivedCount=9 (10th opening -> Bonus x2), Coupon 33556525 (Base=5) -> 1 slot of 10
    client->SpecialBoxes[1].ReceivedCount = 9;
    client->SpecialBoxes[1].Rolled = true;
    client->SpecialBoxes[1].RewardItem = RUNTIME_ITEM_FLAG_NO_ACCOUNT_TRANSFER | 33556525ULL;
    client->SpecialBoxes[1].RewardOptions = 5;
    memset(buf, 0, sizeof(buf));
    pkt->Signature.Length = sizeof(C2S_DATA_OPEN_GIFTBOX_RECEIVE);
    pkt->SlotIndex = 1;
    pkt->Count = 1;
    pkt->Data[0].InventorySlotIndex = 104; pkt->Data[0].StackSize = 10;
    PROC_OPEN_GIFTBOX_RECEIVE(NULL, &socket, client, &connection, runtime, character, pkt);
    assert(disconnects == 0 && sends == 6 && rsp->Count == 1 && rsp->ItemCount == 1);
    RTItemSlotRef coupon = RTInventoryGetSlot(runtime, &character->InventoryInfo, 104);
    assert(coupon && coupon->Item.Serial == (RUNTIME_ITEM_FLAG_NO_ACCOUNT_TRANSFER | 33556525ULL) && coupon->ItemOptions == 10);
    assert(client->SpecialBoxes[1].ReceivedCount == 10);

    free(client); free(character); free(runtime);
}

int main(void) {
    TestWireSizes();
    TestShortReceiveDisconnects();
    TestReceiveWithoutRollIsRefused();
    TestRules();
    TestPlanDelivery();
    TestMultiSlotReceiveAndCycle20();
    puts("open_giftbox: ok");
    return 0;
}
