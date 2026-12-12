#include "WorldSvr/Announcements.h"
#include "WorldSvr/ClientProcedures.h"
#include "WorldSvr/IPCProcs.h"
#include <assert.h>
#include <stdlib.h>

static Bool RelayReady;
static Int32 RelayCount;
static UInt8 Relay[1200];
static S2C_DATA_MESSAGE_MEGAPHONE Ack;
static UInt8 Hud[1200];
static Int32 HudLength;
static Int32 ChatCount;
static UInt8 Chat[1200];
static Int32 ChatLength;
static UInt16 ChatCommand;

Bool SocketTrySendAll(SocketRef Socket, Void* Data) {
    if (!RelayReady) return false;
    IPC_DATA_WORLD_ANNOUNCEMENT* Packet = Data;
    assert(Packet->Signature.Length <= sizeof(Relay));
    memcpy(Relay, Packet, Packet->Signature.Length);
    RelayCount++;
    return true;
}

Void SocketSend(SocketRef Socket, SocketConnectionRef Connection, Void* Data) {
    const S2C_DATA_MESSAGE_MEGAPHONE* Reply = Data;
    if (Reply->Command == 1075 || Reply->Command == S2C_SYSTEM_NOTIFICATION) {
        assert(Reply->Signature.Length <= sizeof(Hud));
        HudLength = Reply->Signature.Length;
        memcpy(Hud, Data, HudLength);
        return;
    }
    assert((Reply->Command == S2C_MESSAGE_MEGAPHONE || Reply->Command == S2C_MESSAGE_MEGAPHONE_NATION) &&
        Reply->Signature.Length == sizeof(Ack));
    Ack = *Reply;
}
Bool SocketTrySendRaw(SocketRef Socket, SocketConnectionRef Connection, UInt8* Data, Int32 Length) {
    UInt16 Command;
    memcpy(&Command, Data + 4, sizeof(Command));
    if (Command == S2C_NFY_MESSAGE_MEGAPHONE || Command == S2C_NFY_MESSAGE_MEGAPHONE_NATION) {
        assert(Length <= sizeof(Chat));
        memcpy(Chat, Data, Length);
        ChatLength = Length;
        ChatCommand = Command;
        ChatCount++;
    } else {
        assert((Command == 1075 || Command == S2C_SYSTEM_NOTIFICATION) && Length <= sizeof(Hud));
        HudLength = Length;
        memcpy(Hud, Data, Length);
    }
    return true;
}

static Void TestMegaphoneConsumption(Void) {
    ServerContextRef Server = calloc(1, sizeof(*Server));
    RTRuntimeRef Runtime = calloc(1, sizeof(*Runtime));
    RTCharacterRef Character = calloc(1, sizeof(*Character));
    assert(Server && Runtime && Character);
    struct _ClientContext Client = { .ClientVersion = 681, .CharacterIndex = 42 };
    Client.CharacterEntity.Serial = 1;
    strcpy(Client.CharacterName, "Sender");
    Server->Config = &Server->Memory.ConfigMemory;
    Server->Config->WorldSvr.WorldID = 5;
    Server->MasterSocket = &Server->Memory.MasterSocketMemory;
    Server->Flags = SERVER_FLAGS_MASTER_CONNECTED;
    Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level = 120;
    Runtime->ItemDataCount = 2;
    Runtime->ItemData[0] = (struct _RTItemData){ .ItemID = 2318, .ItemType = RUNTIME_ITEM_TYPE_MEGAPHONE, .MaxStackSize = 999 };
    Runtime->ItemData[1] = (struct _RTItemData){ .ItemID = 3589, .ItemType = RUNTIME_ITEM_TYPE_MEGAPHONE, .MaxStackSize = 999 };
    struct _RTItemSlot Item = { .SlotIndex = 12, .ItemOptions = 2 };
    Item.Item.ID = 2318;
    assert(RTInventorySetSlot(Runtime, &Character->InventoryInfo, &Item));
    UInt8 Text[] = {2, 0, 'o', 'i', 0, 0};
    assert(AnnouncementSendMegaphone(Server, &Client, Runtime, Character, 12, Text, sizeof(Text), false) != 0);
    assert(!RelayCount && Character->InventoryInfo.Slots[0].ItemOptions == 2);

    RelayReady = true;
    assert(AnnouncementSendMegaphone(Server, &Client, Runtime, Character, 12, Text, sizeof(Text), false) == 0);
    IPC_DATA_WORLD_ANNOUNCEMENT* Packet = (void*)Relay;
    assert(RelayCount == 1 && Packet->Sequence != 0 && Packet->CharacterIndex == 42 && Packet->TextLength == 2);
    assert(Packet->SourceChannel == 5 && Packet->Scope == ANNOUNCEMENT_SCOPE_NORMAL && Packet->NameLength == 6);
    assert(!memcmp(Packet->Data, "Senderoi", 8));
    assert(Character->InventoryInfo.Slots[0].ItemOptions == 1);
    assert(Character->SyncMask & RUNTIME_CHARACTER_SYNC_INVENTORY);
    assert(AnnouncementSendMegaphone(Server, &Client, Runtime, Character, 12, Text, sizeof(Text), false) != 0);
    assert(RelayCount == 1 && Character->InventoryInfo.Slots[0].ItemOptions == 1);

    Client.NextMegaphoneTime = 0;
    assert(AnnouncementSendMegaphone(Server, &Client, Runtime, Character, 12, Text, sizeof(Text), false) == 0);
    assert(RelayCount == 2 && Character->InventoryInfo.Count == 0);

    Item.Item.ID = 3589;
    assert(RTInventorySetSlot(Runtime, &Character->InventoryInfo, &Item));
    Client.NextMegaphoneTime = 0;
    assert(AnnouncementSendMegaphone(Server, &Client, Runtime, Character, 12, Text, sizeof(Text), false) != 0);
    Character->Nation = 2;
    Server->Config->WorldSvr.WorldType = ANNOUNCEMENT_WAR_CHANNEL;
    assert(AnnouncementSendMegaphone(Server, &Client, Runtime, Character, 12, Text, sizeof(Text), false) != 0);
    assert(RelayCount == 2 && Character->InventoryInfo.Slots[0].ItemOptions == 2);
    Server->Config->WorldSvr.WorldType = 0;
    assert(AnnouncementSendMegaphone(Server, &Client, Runtime, Character, 12, Text, sizeof(Text), false) == 0);
    assert(RelayCount == 3 && Packet->Nation == 2 && Packet->Scope == ANNOUNCEMENT_SCOPE_NATION);
    assert(AnnouncementPacketValid(Packet, MAX_CHARACTER_NAME_LENGTH));
    Packet->Scope = ANNOUNCEMENT_SCOPE_NORMAL;
    Packet->Type = ANNOUNCEMENT_BRINGER;
    assert(AnnouncementPacketValid(Packet, MAX_CHARACTER_NAME_LENGTH));
    Packet->Type = ANNOUNCEMENT_GUARDIAN;
    assert(AnnouncementPacketValid(Packet, MAX_CHARACTER_NAME_LENGTH));
    Packet->Scope = ANNOUNCEMENT_SCOPE_WAR;
    assert(AnnouncementPacketValid(Packet, MAX_CHARACTER_NAME_LENGTH));
    Packet->Type = 3;
    assert(!AnnouncementPacketValid(Packet, MAX_CHARACTER_NAME_LENGTH));
    Item.Item.ID = 2318;
    Item.ItemOptions = 50;
    Item.SlotIndex = 327;
    assert(RTInventorySetSlot(Runtime, &Character->InventoryInfo, &Item));
    Client.NextMegaphoneTime = 0;
    UInt8 RawRequest[28] = { 0xe2, 0xb7, 28, 0, 0, 0, 0, 0, 0x29, 0x08, 0, 0, 0, 0, 0, 0, 0x47, 0x01, 8, 0,
                            3, 0, 'o','l',0xe1, 0, 0, 0 };
    C2S_DATA_MESSAGE_MEGAPHONE* Request = (void*)RawRequest;
    Request->PayloadLength = 9;
    PROC_MESSAGE_MEGAPHONE(Server, NULL, &Client, NULL, Runtime, Character, Request);
    assert(Ack.Result != 0 && RelayCount == 3 && Character->InventoryInfo.Slots[1].ItemOptions == 50);
    Request->PayloadLength = 8;
    PROC_MESSAGE_MEGAPHONE(Server, NULL, &Client, NULL, Runtime, Character, Request);
    assert(Ack.Result == 0 && Ack.SlotIndex == 327 && RelayCount == 4);
    assert(Character->InventoryInfo.Slots[1].ItemOptions == 49);
    assert(!memcmp(Packet->Data + Packet->NameLength, (const UInt8[]){'o', 'l', 0xe1}, 3));

    PROC_MESSAGE_MEGAPHONE(Server, NULL, &Client, NULL, Runtime, Character, Request);
    assert(Ack.Result == 8 && RelayCount == 4 && Character->InventoryInfo.Slots[1].ItemOptions == 49);
    assert(HudLength > 10 && !strncmp((const char*)Hud + 10, "Aguarde ", 8));

    Client.CharacterEntity.EntityType = RUNTIME_ENTITY_TYPE_CHARACTER;
    Client.CharacterEntity.EntityIndex = 1;
    Runtime->Entities[0] = Client.CharacterEntity;
    Runtime->CharacterCount = 1;
    Runtime->Characters[0].ID = Client.CharacterEntity;
    Server->Runtime = Runtime;
    Server->ClientSocket = &Server->Memory.ClientSocketMemory;
    struct _SocketConnection Connection = { .Userdata = &Client };
    ArrayInitialize(&Server->ClientSocket->Connections, sizeof(Connection), &Connection, 1);
    HudLength = 0;
    OnWorldAnnouncement(Server, NULL, NULL, NULL, NULL, NULL, Runtime, NULL, Packet);
    assert(ChatCount == 1 && HudLength == 0);
    const S2C_DATA_NFY_MESSAGE_MEGAPHONE* Message = (const void*)Chat;
    assert(ChatLength == 15 + Packet->NameLength + 8);
    assert(Message->CharacterIndex == Packet->CharacterIndex && Message->Nation == Packet->Nation);
    assert(Message->Channel == Packet->SourceChannel && Message->NameLength == Packet->NameLength);
    assert(Message->PayloadLength == 8);
    assert(!memcmp(Message->Data, Packet->Data, Packet->NameLength));
    assert(!memcmp(Message->Data + Message->NameLength, (const UInt8[]){3, 0, 'o', 'l', 0xe1, 0, 0, 0}, 8));

    Packet->Scope = ANNOUNCEMENT_SCOPE_NATION;
    Packet->Nation = 2;
    HudLength = 0;
    OnWorldAnnouncement(Server, NULL, NULL, NULL, NULL, NULL, Runtime, NULL, Packet);
    assert(ChatCount == 1 && HudLength == 0);

    UInt8 Shout[] = {6, 0, 0xfe, 0xfe, 0xa0, 24, 28, 'a', 0, 0, 0};
    assert(!AnnouncementQueueGMShout(Server, &Client, Character, Shout, sizeof(Shout)));
    Character->Nation = 3;
    assert(AnnouncementQueueGMShout(Server, &Client, Character, Shout, sizeof(Shout)));
    assert(Packet->Type == ANNOUNCEMENT_GM_SHOUT && Packet->Scope == ANNOUNCEMENT_SCOPE_GLOBAL);
    assert(AnnouncementPacketValid(Packet, MAX_CHARACTER_NAME_LENGTH));
    UInt8 Type = Packet->Type;
    Packet->Type = ANNOUNCEMENT_MEGAPHONE;
    assert(!AnnouncementPacketValid(Packet, MAX_CHARACTER_NAME_LENGTH));
    Packet->Type = Type;
    assert(AnnouncementCanReceive(Packet->Scope, 3, 5, 0, 2, 1));
    assert(AnnouncementCanReceive(Packet->Scope, 3, 5, ANNOUNCEMENT_WAR_CHANNEL, 4, 2));
    HudLength = 0;
    OnWorldAnnouncement(Server, NULL, NULL, NULL, NULL, NULL, Runtime, NULL, Packet);
    assert(ChatCount == 1 && HudLength > sizeof(S2C_DATA_SYSTEM_NOTIFICATION));
    const S2C_DATA_SYSTEM_NOTIFICATION* Notice = (const void*)Hud;
    char ExpectedShout[64];
    int ExpectedLength = snprintf(ExpectedShout, sizeof(ExpectedShout), "[GM] %s : a``", Client.CharacterName);
    assert(ExpectedLength > 0);
    assert(Notice->Command == S2C_SYSTEM_NOTIFICATION && Notice->Type == 0);
    assert(Notice->TextLength == (UInt16)ExpectedLength);
    assert(HudLength == (Int32)(sizeof(*Notice) + Notice->TextLength));
    assert(memcmp(Hud + sizeof(*Notice), ExpectedShout, Notice->TextLength) == 0);
    free(Character);
    free(Runtime);
    free(Server);
}

static Void TestMegaphoneExtensions(Void) {
    RelayReady = true;
    RelayCount = 0;
    ChatCount = 0;
    ChatLength = 0;
    ChatCommand = 0;
    HudLength = 0;
    memset(&Ack, 0, sizeof(Ack));

    ServerContextRef Server = calloc(1, sizeof(*Server));
    RTRuntimeRef Runtime = calloc(1, sizeof(*Runtime));
    RTCharacterRef Character = calloc(1, sizeof(*Character));
    assert(Server && Runtime && Character);
    struct _ClientContext Client = { .ClientVersion = 681, .CharacterIndex = 77 };
    Client.CharacterEntity.Serial = 1;
    Client.CharacterEntity.EntityType = RUNTIME_ENTITY_TYPE_CHARACTER;
    Client.CharacterEntity.EntityIndex = 1;
    strcpy(Client.CharacterName, "GMTest");
    Server->Config = &Server->Memory.ConfigMemory;
    Server->Config->WorldSvr.WorldID = 5;
    Server->MasterSocket = &Server->Memory.MasterSocketMemory;
    Server->Flags = SERVER_FLAGS_MASTER_CONNECTED;
    Server->Runtime = Runtime;
    Server->ClientSocket = &Server->Memory.ClientSocketMemory;
    struct _SocketConnection Connection = { .Userdata = &Client };
    ArrayInitialize(&Server->ClientSocket->Connections, sizeof(Connection), &Connection, 1);

    Runtime->Entities[0] = Client.CharacterEntity;
    Runtime->CharacterCount = 1;
    Runtime->Characters[0].ID = Client.CharacterEntity;
    Runtime->Characters[0].Nation = 2;

    Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level = 150;
    Character->Nation = 2;
    Runtime->ItemDataCount = 3;
    Runtime->ItemData[0] = (struct _RTItemData){ .ItemID = 2999, .ItemType = RUNTIME_ITEM_TYPE_MEGAPHONE, .MaxStackSize = 1 };
    Runtime->ItemData[1] = (struct _RTItemData){ .ItemID = 3355, .ItemType = RUNTIME_ITEM_TYPE_MEGAPHONE, .MaxStackSize = 99 };
    Runtime->ItemData[2] = (struct _RTItemData){ .ItemID = 3589, .ItemType = RUNTIME_ITEM_TYPE_MEGAPHONE, .MaxStackSize = 99 };

    /* 1. Nation megaphone 3355 via C2S 2262 -> S2C 2262 ACK + S2C 2263 NFY + item link tail + R$100 */
    struct _RTItemSlot SlotCN = { .SlotIndex = 10, .ItemOptions = 5 };
    SlotCN.Item.ID = 3355;
    assert(RTInventorySetSlot(Runtime, &Character->InventoryInfo, &SlotCN));

    const char* LinkMsg = "$129#[Katana]$ R$100";
    UInt16 LinkMsgLen = (UInt16)strlen(LinkMsg);
    const UInt8 TailBytes[6] = { 0x00, 0x01, 0x01, 0x00, 0x55, 0xaa };
    UInt16 PayloadLen = (UInt16)(2 + LinkMsgLen + sizeof(TailBytes));
    UInt8 ReqBuf[128] = {0};
    C2S_DATA_MESSAGE_MEGAPHONE_NATION* ReqNation = (void*)ReqBuf;
    ReqNation->Signature.Length = (UInt16)(sizeof(*ReqNation) + PayloadLen);
    ReqNation->Command = C2S_MESSAGE_MEGAPHONE_NATION;
    ReqNation->SlotIndex = 10;
    ReqNation->PayloadLength = PayloadLen;
    memcpy(ReqNation->Payload, &LinkMsgLen, sizeof(LinkMsgLen));
    memcpy(ReqNation->Payload + 2, LinkMsg, LinkMsgLen);
    memcpy(ReqNation->Payload + 2 + LinkMsgLen, TailBytes, sizeof(TailBytes));

    PROC_MESSAGE_MEGAPHONE_NATION(Server, NULL, &Client, NULL, Runtime, Character, ReqNation);
    assert(Ack.Command == S2C_MESSAGE_MEGAPHONE_NATION && Ack.Result == 0 && Ack.SlotIndex == 10);
    assert(RelayCount == 1);
    IPC_DATA_WORLD_ANNOUNCEMENT* RelayPkt = (void*)Relay;
    assert(RelayPkt->Scope == ANNOUNCEMENT_SCOPE_NATION && RelayPkt->Nation == 2);
    assert(AnnouncementPacketValid(RelayPkt, MAX_CHARACTER_NAME_LENGTH));
    OnWorldAnnouncement(Server, NULL, NULL, NULL, NULL, NULL, Runtime, NULL, RelayPkt);
    assert(ChatCount == 1 && ChatCommand == S2C_NFY_MESSAGE_MEGAPHONE_NATION);
    const S2C_DATA_NFY_MESSAGE_MEGAPHONE_NATION* NationMsg = (const void*)Chat;
    assert(NationMsg->PayloadLength == PayloadLen);
    assert(ChatLength == (Int32)(sizeof(*NationMsg) + NationMsg->NameLength + PayloadLen));
    assert(memcmp(NationMsg->Data + NationMsg->NameLength, ReqNation->Payload, PayloadLen) == 0);

    /* 2. Custom event type=81 megaphone with MaxStackSize=1, ItemOptions=0 clears slot on consume */
    struct _RTItemSlot SlotEvent = { .SlotIndex = 11, .ItemOptions = 0 };
    SlotEvent.Item.ID = 2999;
    assert(RTInventorySetSlot(Runtime, &Character->InventoryInfo, &SlotEvent));
    Client.NextMegaphoneTime = 0;
    UInt8 SimpleText[] = { 4, 0, 'T', 'e', 's', 't', 0, 0, 0 };
    assert(AnnouncementSendMegaphone(Server, &Client, Runtime, Character, 11, SimpleText, sizeof(SimpleText), false) == 0);
    assert(RelayCount == 2 && RelayPkt->Scope == ANNOUNCEMENT_SCOPE_NORMAL);
    assert(RTInventoryGetSlot(Runtime, &Character->InventoryInfo, 11) == NULL);

    /* 3. GM (Nation == 3) using 3589 and 3355 uses ANNOUNCEMENT_SCOPE_NORMAL -> S2C 2091 */
    Character->Nation = 3;
    struct _RTItemSlot SlotNation = { .SlotIndex = 12, .ItemOptions = 2 };
    SlotNation.Item.ID = 3589;
    assert(RTInventorySetSlot(Runtime, &Character->InventoryInfo, &SlotNation));
    Client.NextMegaphoneTime = 0;
    assert(AnnouncementSendMegaphone(Server, &Client, Runtime, Character, 12, SimpleText, sizeof(SimpleText), false) == 0);
    assert(RelayCount == 3 && RelayPkt->Scope == ANNOUNCEMENT_SCOPE_NORMAL && RelayPkt->Nation == 3);
    OnWorldAnnouncement(Server, NULL, NULL, NULL, NULL, NULL, Runtime, NULL, RelayPkt);
    assert(ChatCount == 2 && ChatCommand == S2C_NFY_MESSAGE_MEGAPHONE);

    Client.NextMegaphoneTime = 0;
    assert(AnnouncementSendMegaphone(Server, &Client, Runtime, Character, 10, SimpleText, sizeof(SimpleText), false) == 0);
    assert(RelayCount == 4 && RelayPkt->Scope == ANNOUNCEMENT_SCOPE_NORMAL && RelayPkt->Nation == 3);

    free(Character);
    free(Runtime);
    free(Server);
}

int main(void) {
    TestMegaphoneConsumption();
    TestMegaphoneExtensions();
    UInt8 Plain[] = {3, 0, 'O', 'l', 0xe1, 0, 0};
    UInt8 Encoded[] = {6, 0, 0xfe, 0xfe, 0xa0, 24, 28, 'a', 0, 0, 0};
    UInt8 Result[ANNOUNCEMENT_TEXT_MAX];
    assert(AnnouncementReadText(Plain, sizeof(Plain), false, false, Result) == 3);
    assert(!memcmp(Result, Plain + 2, 3));
    assert(AnnouncementReadText(Encoded, sizeof(Encoded), true, false, Result) == 1 && Result[0] == 'a');
    assert(!AnnouncementReadText(Plain, 4, false, false, Result));
    Plain[3] = 0;
    assert(!AnnouncementReadText(Plain, sizeof(Plain), false, false, Result));
    UInt8 Colored[] = {9, 0, '$', '2', '#', 'o', '$', '6', '#', 'i', '$'};
    assert(!AnnouncementReadText(Colored, sizeof(Colored), false, false, Result));
    assert(AnnouncementReadText(Colored, sizeof(Colored), false, true, Result) == 9);
    assert(!memcmp(Result, Colored + 2, 9));
    Colored[3] = 'x';
    assert(AnnouncementReadText(Colored, sizeof(Colored), false, true, Result) == 9);
    UInt8 LinkAndPrice[] = {17, 0, '$', '1', '2', '9', '#', '[', 'A', ']', '$', ' ', 'R', '$', '1', '0', '0', '!', '?'};
    assert(!AnnouncementReadText(LinkAndPrice, sizeof(LinkAndPrice), false, false, Result));
    assert(AnnouncementReadText(LinkAndPrice, sizeof(LinkAndPrice), false, true, Result) == 17);
    UInt8 PlainPrice[] = {5, 0, 'R', '$', '1', '0', '0'};
    assert(AnnouncementReadText(PlainPrice, sizeof(PlainPrice), false, false, Result) == 5);
    assert(AnnouncementReadText(PlainPrice, sizeof(PlainPrice), false, true, Result) == 5);
    PlainPrice[3] = '\n';
    assert(!AnnouncementReadText(PlainPrice, sizeof(PlainPrice), false, true, Result));

    assert(AnnouncementCanReceive(ANNOUNCEMENT_SCOPE_NORMAL, 0, 0, 0, 1, 1));
    assert(!AnnouncementCanReceive(ANNOUNCEMENT_SCOPE_NORMAL, 0, 0, 8, 1, 1));
    assert(AnnouncementCanReceive(ANNOUNCEMENT_SCOPE_NATION, 2, 0, 0, 3, 2));
    assert(!AnnouncementCanReceive(ANNOUNCEMENT_SCOPE_NATION, 2, 0, 0, 3, 1));
    assert(!AnnouncementCanReceive(ANNOUNCEMENT_SCOPE_NATION, 2, 0, 8, 3, 2));
    assert(AnnouncementCanReceive(ANNOUNCEMENT_SCOPE_WAR, 2, 5, 8, 5, 2));
    assert(!AnnouncementCanReceive(ANNOUNCEMENT_SCOPE_WAR, 2, 5, 8, 4, 2));
    assert(!AnnouncementCanReceive(ANNOUNCEMENT_SCOPE_WAR, 2, 5, 8, 5, 1));

    assert(sizeof(C2S_DATA_MESSAGE_MEGAPHONE) == 20);
    assert(sizeof(S2C_DATA_MESSAGE_MEGAPHONE) == 12);
    assert(sizeof(S2C_DATA_NFY_MESSAGE_MEGAPHONE) == 15);
    assert(sizeof(C2S_DATA_MESSAGE_MEGAPHONE_NATION) == 20);
    assert(sizeof(S2C_DATA_MESSAGE_MEGAPHONE_NATION) == 12);
    assert(sizeof(S2C_DATA_NFY_MESSAGE_MEGAPHONE_NATION) == 15);
    assert(sizeof(S2C_DATA_SYSTEM_NOTIFICATION) == 9);
    assert(sizeof(C2S_DATA_REQUEST_ANNOUNCEMENT) == 16);
    assert(sizeof(S2C_DATA_NFY_SYSTEM_CHAT) == 17);
    return 0;
}
