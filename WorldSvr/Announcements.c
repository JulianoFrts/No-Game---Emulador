#include "Announcements.h"
#include "ClientProcedures.h"
#include "DatabaseConnection.h"
#include "GMCommands.h"
#include "IPCProcs.h"
#include "Notification.h"

#define ANNOUNCEMENT_INTERVAL_MS 10000
#define MEGAPHONE_MIN_LEVEL 10

enum {
    MEGAPHONE_OK = 0,
    MEGAPHONE_IN_WAR = 1,
    MEGAPHONE_IN_SHOP = 2,
    MEGAPHONE_INVALID_TEXT = 5,
    MEGAPHONE_INVALID_SLOT = 6,
    MEGAPHONE_INVALID_ITEM = 8,
    MEGAPHONE_INVALID_COUNT = 9,
    MEGAPHONE_LEVEL_LIMIT = 10,
    MEGAPHONE_COOLDOWN,
};

static S2C_DATA_NFY_HUD_MESSAGE* BuildHudMessage(const Char* Text) {
    S2C_DATA_NFY_HUD_MESSAGE* Notice = PacketInit(S2C_DATA_NFY_HUD_MESSAGE);
    Notice->Command = S2C_NFY_HUD_MESSAGE;
    PacketAppendMemoryCopy(Text, strlen(Text) + 1);
    return Notice;
}

static Bool InWarChannel(ServerContextRef Server) {
    return (Server->Config->WorldSvr.WorldType & ANNOUNCEMENT_WAR_CHANNEL) != 0;
}

static Bool QueueAnnouncement(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character,
    UInt8 Type, UInt8 Scope, const UInt8* Text, UInt16 TextLength) {
    if (!(Server->Flags & SERVER_FLAGS_MASTER_CONNECTED) || !Server->MasterSocket || GMChatIsMuted(Client)) return false;
    UInt8 NameLength = (UInt8)strnlen(Client->CharacterName, MAX_CHARACTER_NAME_LENGTH);
    if (!NameLength) return false;

    IPC_DATA_WORLD_ANNOUNCEMENT* Notice = PacketInit(IPC_DATA_WORLD_ANNOUNCEMENT);
    Notice->Command = IPC_WORLD_ANNOUNCEMENT;
    Notice->Sequence = ++Server->AnnouncementSequence;
    Notice->CharacterIndex = Client->CharacterIndex;
    Notice->Type = Type;
    Notice->Scope = Scope;
    Notice->Nation = Character->Nation;
    Notice->SourceChannel = Server->Config->WorldSvr.WorldID;
    Notice->NameLength = NameLength;
    Notice->TextLength = TextLength;
    PacketAppendMemoryCopy(Client->CharacterName, NameLength);
    PacketAppendMemoryCopy(Text, TextLength);
    return AnnouncementPacketValid(Notice, MAX_CHARACTER_NAME_LENGTH) && SocketTrySendAll(Server->MasterSocket, Notice);
}

UInt32 AnnouncementSendMegaphone(ServerContextRef Server, ClientContextRef Client,
    RTRuntimeRef Runtime, RTCharacterRef Character, UInt16 SlotIndex, const UInt8* Payload,
    UInt16 PayloadLength, Bool Shout) {
    if (!Server || !Client || !Character || !Runtime || !Client->CharacterEntity.Serial ||
        Client->ClientVersion != 681) return MEGAPHONE_INVALID_ITEM;
    if (InWarChannel(Server)) return MEGAPHONE_IN_WAR;
    if (Client->RemoteAgentShopOpen) return MEGAPHONE_IN_SHOP;
    if (Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level < MEGAPHONE_MIN_LEVEL) return MEGAPHONE_LEVEL_LIMIT;
    if (SlotIndex >= RUNTIME_INVENTORY_TOTAL_SIZE) return MEGAPHONE_INVALID_SLOT;
    RTItemSlotRef Slot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, SlotIndex);
    if (!Slot) return MEGAPHONE_INVALID_SLOT;

    RTItemDataRef Item = RTRuntimeGetItemDataByIndex(Runtime, Slot->Item.ID);
    if (!Item || Item->ItemType != RUNTIME_ITEM_TYPE_MEGAPHONE || Item->MaxStackSize < 1 ||
        RTItemDurationIsExpired(Slot->ItemDuration, GetTimestamp())) return MEGAPHONE_INVALID_ITEM;
    UInt8 Scope;
    if (Item->ItemID == 3589 || Item->ItemID == 3355) {
        if (Character->Nation == 1 || Character->Nation == 2) {
            Scope = ANNOUNCEMENT_SCOPE_NATION;
        } else if (RTCharacterIsGM(Character)) {
            Scope = ANNOUNCEMENT_SCOPE_NORMAL;
        } else {
            return MEGAPHONE_INVALID_ITEM;
        }
    } else {
        Scope = ANNOUNCEMENT_SCOPE_NORMAL;
    }
    Bool SingleUse = (Item->MaxStackSize == 1 && Slot->ItemOptions == 0);
    if (!SingleUse && (Slot->ItemOptions == 0 || Slot->ItemOptions > (UInt64)Item->MaxStackSize))
        return MEGAPHONE_INVALID_COUNT;
    Timestamp Now = GetMonotonicMilliseconds();
    if (Now < Client->NextMegaphoneTime) return MEGAPHONE_COOLDOWN;

    UInt8 Text[ANNOUNCEMENT_TEXT_MAX];
    UInt16 Length = AnnouncementReadText(Payload, PayloadLength, Shout, true, Text);
    if (!Length) return MEGAPHONE_INVALID_TEXT;
    /* The WorldSvr loop queues the relay and consumes the validated slot before flushing the socket. */
    UInt16 RawLength = 0;
    if (PayloadLength >= sizeof(RawLength)) memcpy(&RawLength, Payload, sizeof(RawLength));
    UInt16 TailOffset = sizeof(RawLength) + RawLength;
    UInt16 TailLength = (TailOffset <= PayloadLength) ? (PayloadLength - TailOffset) : 0;

    Bool Sent = false;
    if (TailLength > 3 && 3 + Length + TailLength <= ANNOUNCEMENT_TEXT_MAX) {
        UInt8 Wrapped[ANNOUNCEMENT_TEXT_MAX];
        Wrapped[0] = 0x00;
        memcpy(Wrapped + 1, &Length, sizeof(Length));
        memcpy(Wrapped + 3, Text, Length);
        memcpy(Wrapped + 3 + Length, Payload + TailOffset, TailLength);
        Sent = QueueAnnouncement(Server, Client, Character, ANNOUNCEMENT_MEGAPHONE, Scope, Wrapped, 3 + Length + TailLength);
    } else {
        Sent = QueueAnnouncement(Server, Client, Character, ANNOUNCEMENT_MEGAPHONE, Scope, Text, Length);
    }
    if (!Sent) return MEGAPHONE_INVALID_ITEM;

    if (Slot->ItemOptions <= 1) RTInventoryClearSlot(Runtime, &Character->InventoryInfo, SlotIndex);
    else Slot->ItemOptions--;
    Client->NextMegaphoneTime = Now + ANNOUNCEMENT_INTERVAL_MS;
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
    return MEGAPHONE_OK;
}

typedef struct {
    UInt8 Type;
    UInt8 Scope;
} AnnouncementPermit;

static AnnouncementPermit FindRolePermit(ServerContextRef Server, ClientContextRef Client,
    RTCharacterRef Character, UInt32 RequestedType, Timestamp Now) {
#ifdef CABAL_DATABASE_POSTGRESQL
    static PGconn* Database;
    static Timestamp RetryAt;
    if (Character->Nation < 1 || Character->Nation > 2 || Client->CharacterDatabaseID < 1)
        return (AnnouncementPermit){0};
    if (!Database || PQstatus(Database) != CONNECTION_OK) {
        if (Now < RetryAt) return (AnnouncementPermit){0};
        RetryAt = Now + 5000;
        if (Database) PQfinish(Database);
        Database = ServerOptionsConnectDatabase("cabal-central-announcements");
        if (!Database || PQstatus(Database) != CONNECTION_OK) return (AnnouncementPermit){0};
    }

    Bool War = InWarChannel(Server);
    Char ID[16], Nation[8], WorldID[8], Type[8];
    snprintf(ID, sizeof(ID), "%d", Client->CharacterDatabaseID);
    snprintf(Nation, sizeof(Nation), "%u", Character->Nation);
    snprintf(WorldID, sizeof(WorldID), "%u", Server->Config->WorldSvr.WorldID);
    snprintf(Type, sizeof(Type), "%u", RequestedType);
    const char* Params[] = { ID, Nation, WorldID, Type, War ? "true" : "false" };
    PGresult* Result = PQexecParams(Database,
        "SELECT role FROM character_announcement_permit "
        "WHERE character_id=$1::int AND nation=$2::smallint AND valid_from<=now() AND expires_at>now() "
        "AND ($4::smallint=0 OR role=$4::smallint) "
        "AND (CASE WHEN $5::boolean THEN role IN (1,2) AND war_channel=$3::smallint "
        "ELSE role IN (1,2) END) ORDER BY role LIMIT 1",
        5, NULL, Params, NULL, NULL, 0);
    AnnouncementPermit Permit = {0};
    if (Result && PQresultStatus(Result) == PGRES_TUPLES_OK && PQntuples(Result) == 1) {
        Permit.Type = (UInt8)(PQgetvalue(Result, 0, 0)[0] - '0');
        Permit.Scope = War ? ANNOUNCEMENT_SCOPE_WAR : ANNOUNCEMENT_SCOPE_NORMAL;
    }
    PQclear(Result);
    return Permit;
#else
    (void)Server;
    (void)Client;
    (void)Character;
    (void)RequestedType;
    (void)Now;
    return (AnnouncementPermit){0};
#endif
}

Bool AnnouncementTryRoleShout(ServerContextRef Server, ClientContextRef Client,
    RTCharacterRef Character, const UInt8* Payload, UInt16 PayloadLength, Bool Shout, UInt32 RequestedType) {
    if (!Server || !Client || !Character || !Client->CharacterEntity.Serial || Client->ClientVersion != 681 ||
        RequestedType > ANNOUNCEMENT_GUARDIAN || !(Server->Flags & SERVER_FLAGS_MASTER_CONNECTED)) return false;

    Timestamp Now = GetMonotonicMilliseconds();
    if (Now < Client->NextAnnouncementLookup) return false;
    UInt8 Text[ANNOUNCEMENT_TEXT_MAX];
    UInt16 Length = AnnouncementReadText(Payload, PayloadLength, Shout, false, Text);
    if (!Length) return false;

    Client->NextAnnouncementLookup = Now + 1000;
    AnnouncementPermit Permit = FindRolePermit(Server, Client, Character, RequestedType, Now);
    if (!Permit.Type || Now < Client->NextAnnouncementTime) return false;
    if (!QueueAnnouncement(Server, Client, Character, Permit.Type, Permit.Scope, Text, Length)) return false;
    Client->NextAnnouncementTime = Now + ANNOUNCEMENT_INTERVAL_MS;
    return true;
}

Bool AnnouncementQueueGMShout(ServerContextRef Server, ClientContextRef Client,
    RTCharacterRef Character, const UInt8* Payload, UInt16 PayloadLength) {
    if (!Server || !Client || !Client->CharacterEntity.Serial || !Character || !RTCharacterIsGM(Character)) return false;

    UInt8 Text[ANNOUNCEMENT_TEXT_MAX];
    UInt16 Length = AnnouncementReadText(Payload, PayloadLength, true, true, Text);
    if (!Length) return false;
    return QueueAnnouncement(Server, Client, Character, ANNOUNCEMENT_GM_SHOUT, ANNOUNCEMENT_SCOPE_GLOBAL, Text, Length);
}

static Void HandleMegaphoneRequest(ServerContextRef Server, SocketRef Socket, ClientContextRef Client,
    SocketConnectionRef Connection, RTRuntimeRef Runtime, RTCharacterRef Character, UInt16 ReplyCommand,
    UInt16 Slot, const UInt8* Payload, UInt16 PayloadLength, UInt16 PacketLength, UInt16 HeaderLength) {
    if (!Client || !Character || PacketLength < HeaderLength) return;
    UInt32 Result = MEGAPHONE_INVALID_TEXT;
    if (PacketLength == HeaderLength + PayloadLength)
        Result = AnnouncementSendMegaphone(Server, Client, Runtime, Character, Slot, Payload, PayloadLength, false);
    /* S2C_DATA_MESSAGE_MEGAPHONE and S2C_DATA_MESSAGE_MEGAPHONE_NATION share an identical wire layout. */
    S2C_DATA_MESSAGE_MEGAPHONE* Reply = PacketInit(S2C_DATA_MESSAGE_MEGAPHONE);
    Reply->Command = ReplyCommand;
    Reply->SlotIndex = Slot;
    Reply->Result = Result == MEGAPHONE_COOLDOWN ? MEGAPHONE_INVALID_ITEM : Result;
    LogMessageFormat(LOG_LEVEL_CONNECTION, "Megaphone result: character=%d cmd=%u slot=%u payload=%u result=%u",
        Client->CharacterDatabaseID, (UInt32)ReplyCommand, (UInt32)Slot, (UInt32)PayloadLength, Result);
    SocketSend(Socket, Connection, Reply);
    if (Result == MEGAPHONE_COOLDOWN) {
        Char Text[96];
        snprintf(Text, sizeof(Text), "Aguarde %d segundos entre envios do Megafone.", ANNOUNCEMENT_INTERVAL_MS / 1000);
        SocketSend(Socket, Connection, BuildHudMessage(Text));
    }
}

CLIENT_PROCEDURE_BINDING(MESSAGE_MEGAPHONE) {
    HandleMegaphoneRequest(Server, Socket, Client, Connection, Runtime, Character, S2C_MESSAGE_MEGAPHONE,
        Packet->SlotIndex, Packet->Payload, Packet->PayloadLength, Packet->Signature.Length, sizeof(*Packet));
}

CLIENT_PROCEDURE_BINDING(MESSAGE_MEGAPHONE_NATION) {
    HandleMegaphoneRequest(Server, Socket, Client, Connection, Runtime, Character, S2C_MESSAGE_MEGAPHONE_NATION,
        Packet->SlotIndex, Packet->Payload, Packet->PayloadLength, Packet->Signature.Length, sizeof(*Packet));
}

CLIENT_PROCEDURE_BINDING(REQUEST_ANNOUNCEMENT) {
    if (!Character || !Client || Packet->Signature.Length < sizeof(*Packet) ||
        Packet->PayloadLength < sizeof(UInt16) ||
        Packet->Signature.Length != sizeof(*Packet) + Packet->PayloadLength ||
        Packet->Type < ANNOUNCEMENT_BRINGER || Packet->Type > ANNOUNCEMENT_GUARDIAN) return;

    UInt16 NameLength;
    memcpy(&NameLength, Packet->Payload, sizeof(NameLength));
    if (NameLength > MAX_CHARACTER_NAME_LENGTH || NameLength > Packet->PayloadLength - sizeof(NameLength)) return;
    UInt16 Offset = sizeof(NameLength) + NameLength;
    AnnouncementTryRoleShout(Server, Client, Character, Packet->Payload + Offset, Packet->PayloadLength - Offset, false, Packet->Type);
}

static Void SendAnnouncementToClients(ServerContextRef Server, const IPC_DATA_WORLD_ANNOUNCEMENT* Packet,
    PacketRef Chat) {
    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
        SocketConnectionRef Target = ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
        ClientContextRef Receiver = Target ? Target->Userdata : NULL;
        if (!Receiver || Receiver->ClientVersion != 681 || !Receiver->CharacterEntity.Serial) continue;
        RTCharacterRef Character = RTRuntimeGetCharacter(Server->Runtime, Receiver->CharacterEntity);
        if (!Character || !AnnouncementCanReceive(Packet->Scope, Packet->Nation, Packet->SourceChannel,
            Server->Config->WorldSvr.WorldType, Server->Config->WorldSvr.WorldID, Character->Nation)) continue;
        SocketTrySendRaw(Server->ClientSocket, Target, (UInt8*)Chat, Chat->Length);
    }
}

static S2C_DATA_SYSTEM_NOTIFICATION* BuildCenterNotice(const Char* Text, UInt16 Length) {
    S2C_DATA_SYSTEM_NOTIFICATION* Notice = PacketInit(S2C_DATA_SYSTEM_NOTIFICATION);
    Notice->Command = S2C_SYSTEM_NOTIFICATION;
    Notice->Type = 0;
    Notice->TextLength = Length;
    if (Length > 0) PacketAppendMemoryCopy(Text, Length);
    return Notice;
}

IPC_PROCEDURE_BINDING(OnWorldAnnouncement, IPC_WORLD_ANNOUNCEMENT, IPC_DATA_WORLD_ANNOUNCEMENT) {
    if (!AnnouncementPacketValid(Packet, MAX_CHARACTER_NAME_LENGTH)) return;
    if (Packet->Type == ANNOUNCEMENT_GM_SHOUT) {
        /* EP42 S2C 241 type 0 (0x140614f50) splits by '`' into banner`subtitle`chat; two trailing backticks show only the center banner. */
        Char Text[MAX_CHARACTER_NAME_LENGTH + ANNOUNCEMENT_TEXT_MAX + sizeof("[GM]  : ``")];
        Int32 FormattedLength = snprintf(Text, sizeof(Text), "[GM] %.*s : %.*s``",
            (int)Packet->NameLength, (const Char*)Packet->Data,
            (int)Packet->TextLength, (const Char*)Packet->Data + Packet->NameLength);
        if (FormattedLength <= 0) return;
        UInt16 NoticeLength = (UInt16)MIN((size_t)FormattedLength, sizeof(Text) - 1);
        SendAnnouncementToClients(Server, Packet, (PacketRef)BuildCenterNotice(Text, NoticeLength));
        return;
    }
    const UInt8* RawText = Packet->Data + Packet->NameLength;
    UInt16 RawTotal = Packet->TextLength;
    UInt16 TextLength = RawTotal;
    const UInt8* TextPtr = RawText;
    UInt8 NoLinks[3] = {0}; // EP42 link reader 0x140561054 consumes three counts.
    const UInt8* TailPtr = NoLinks;
    UInt16 TailLength = sizeof(NoLinks);
    if (RawTotal >= 3 && RawText[0] == 0x00) {
        UInt16 InnerLength = 0;
        memcpy(&InnerLength, RawText + 1, sizeof(InnerLength));
        if (InnerLength > 0 && 3 + InnerLength <= RawTotal) {
            TextPtr = RawText + 3;
            TextLength = InnerLength;
            UInt16 CustomTailLength = RawTotal - (3 + InnerLength);
            if (CustomTailLength > 0) {
                TailPtr = RawText + 3 + InnerLength;
                TailLength = CustomTailLength;
            }
        }
    }
    UInt16 TextDataLength = sizeof(TextLength) + TextLength + TailLength;
    Void* Wire;
    if (Packet->Type == ANNOUNCEMENT_MEGAPHONE) {
        UInt16 NoticeCommand = (Packet->Scope == ANNOUNCEMENT_SCOPE_NATION)
            ? S2C_NFY_MESSAGE_MEGAPHONE_NATION
            : S2C_NFY_MESSAGE_MEGAPHONE;
        S2C_DATA_NFY_MESSAGE_MEGAPHONE* Notice = PacketInit(S2C_DATA_NFY_MESSAGE_MEGAPHONE);
        Notice->Command = NoticeCommand;
        Notice->CharacterIndex = Packet->CharacterIndex;
        Notice->Nation = Packet->Nation;
        Notice->Channel = Packet->SourceChannel;
        Notice->NameLength = (UInt8)Packet->NameLength;
        Notice->PayloadLength = TextDataLength;
        Wire = Notice;
    } else {
        S2C_DATA_NFY_SYSTEM_CHAT* Notice = PacketInit(S2C_DATA_NFY_SYSTEM_CHAT);
        Notice->Command = S2C_NFY_SYSTEM_CHAT;
        Notice->Type = Packet->Type;
        Notice->CharacterIndex = Packet->CharacterIndex;
        Notice->Nation = Packet->Nation;
        Notice->PayloadLength = sizeof(UInt16) + Packet->NameLength + TextDataLength;
        PacketAppendValue(UInt16, Packet->NameLength);
        Wire = Notice;
    }
    PacketAppendMemoryCopy(Packet->Data, Packet->NameLength);
    PacketAppendValue(UInt16, TextLength);
    PacketAppendMemoryCopy(TextPtr, TextLength);
    PacketAppendMemoryCopy(TailPtr, TailLength);
    SendAnnouncementToClients(Server, Packet, Wire);
}
