#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "Notification.h"
#include "Server.h"
#include "GuildState.h"

enum {
    GUILD_CREATION_ITEM_ID = 3416,
    GUILD_CREATION_COST_ALZ = 10000000ULL,
    GUILD_CREATION_MIN_LEVEL = 40,
};

CLIENT_PROCEDURE_BINDING(GUILD_CREATE) {
    if (!(Client->Flags & CLIENT_FLAGS_VERIFIED) || Client->Account.AccountID < 1 || !Character) {
        return SocketDisconnect(Socket, Connection);
    }

    UInt32 BasicLevel = Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level;
    UInt64 CurrentAlz = Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ];

    // Check basic level
    if (BasicLevel < GUILD_CREATION_MIN_LEVEL) {
        S2C_DATA_GUILD_CREATE* Response = PacketInit(S2C_DATA_GUILD_CREATE);
        Response->Command = S2C_GUILD_CREATE;
        Response->Result = 4; // Requirements not met
        Response->Slot = Packet->Slot;
        memcpy(Response->Name, Packet->Name, sizeof(Response->Name));
        Response->GuildID = 0;
        Response->Alz = CurrentAlz;
        return SocketSend(Socket, Connection, Response);
    }

    // Check if character already belongs to a guild
    if (Character->GuildID > 0) {
        S2C_DATA_GUILD_CREATE* Response = PacketInit(S2C_DATA_GUILD_CREATE);
        Response->Command = S2C_GUILD_CREATE;
        Response->Result = 3; // Already in guild
        Response->Slot = Packet->Slot;
        memcpy(Response->Name, Packet->Name, sizeof(Response->Name));
        Response->GuildID = 0;
        Response->Alz = CurrentAlz;
        return SocketSend(Socket, Connection, Response);
    }

    // Check Alz balance
    if (CurrentAlz < GUILD_CREATION_COST_ALZ) {
        S2C_DATA_GUILD_CREATE* Response = PacketInit(S2C_DATA_GUILD_CREATE);
        Response->Command = S2C_GUILD_CREATE;
        Response->Result = 4; // Insufficient Alz
        Response->Slot = Packet->Slot;
        memcpy(Response->Name, Packet->Name, sizeof(Response->Name));
        Response->GuildID = 0;
        Response->Alz = CurrentAlz;
        return SocketSend(Socket, Connection, Response);
    }

    // Check item if slot is specified (>= 0)
    if (Packet->Slot >= 0) {
        if (Packet->Slot >= RUNTIME_INVENTORY_TOTAL_SIZE) {
            S2C_DATA_GUILD_CREATE* Response = PacketInit(S2C_DATA_GUILD_CREATE);
            Response->Command = S2C_GUILD_CREATE;
            Response->Result = 4;
            Response->Slot = Packet->Slot;
            memcpy(Response->Name, Packet->Name, sizeof(Response->Name));
            Response->GuildID = 0;
            Response->Alz = CurrentAlz;
            return SocketSend(Socket, Connection, Response);
        }
        RTItemSlotRef ItemSlot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, Packet->Slot);
        if (!ItemSlot || (ItemSlot->Item.ID & RUNTIME_ITEM_MASK_INDEX) != GUILD_CREATION_ITEM_ID) {
            S2C_DATA_GUILD_CREATE* Response = PacketInit(S2C_DATA_GUILD_CREATE);
            Response->Command = S2C_GUILD_CREATE;
            Response->Result = 4;
            Response->Slot = Packet->Slot;
            memcpy(Response->Name, Packet->Name, sizeof(Response->Name));
            Response->GuildID = 0;
            Response->Alz = CurrentAlz;
            return SocketSend(Socket, Connection, Response);
        }
    }

    // Validate name
    Int32 NameLen = (Int32)strnlen(Packet->Name, 21);
    if (NameLen < MIN_GUILD_NAME_LENGTH || NameLen > MAX_GUILD_NAME_LENGTH) {
        S2C_DATA_GUILD_CREATE* Response = PacketInit(S2C_DATA_GUILD_CREATE);
        Response->Command = S2C_GUILD_CREATE;
        Response->Result = 3;
        Response->Slot = Packet->Slot;
        memcpy(Response->Name, Packet->Name, sizeof(Response->Name));
        Response->GuildID = 0;
        Response->Alz = CurrentAlz;
        return SocketSend(Socket, Connection, Response);
    }

    Int32 CreatedGuildID = ServerGuildCreate(Client->CharacterDatabaseID, Packet->Name);
    if (CreatedGuildID <= 0) {
        // Name duplicate or creation failed
        S2C_DATA_GUILD_CREATE* Response = PacketInit(S2C_DATA_GUILD_CREATE);
        Response->Command = S2C_GUILD_CREATE;
        Response->Result = 3;
        Response->Slot = Packet->Slot;
        memcpy(Response->Name, Packet->Name, sizeof(Response->Name));
        Response->GuildID = 0;
        Response->Alz = CurrentAlz;
        return SocketSend(Socket, Connection, Response);
    }

    // Deduct Alz
    Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] -= GUILD_CREATION_COST_ALZ;
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;

    // Deduct item if used
    if (Packet->Slot >= 0) {
        RTInventoryClearSlot(Runtime, &Character->InventoryInfo, Packet->Slot);
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
    }

    // Update character state
    Character->GuildID = (UInt32)CreatedGuildID;
    strncpy(Character->GuildName, Packet->Name, sizeof(Character->GuildName) - 1);
    Character->GuildName[sizeof(Character->GuildName) - 1] = 0;

    Client->GuildID = Character->GuildID;
    strncpy(Client->GuildName, Character->GuildName, sizeof(Client->GuildName) - 1);
    Client->GuildName[sizeof(Client->GuildName) - 1] = 0;

    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;

    LogMessageFormat(LOG_LEVEL_INFO, "Guild created successfully: id=%d name='%s' master=%d",
        CreatedGuildID, Character->GuildName, Client->CharacterDatabaseID);

    // Send success response
    S2C_DATA_GUILD_CREATE* Response = PacketInit(S2C_DATA_GUILD_CREATE);
    Response->Command = S2C_GUILD_CREATE;
    Response->Result = 0;
    Response->Slot = Packet->Slot;
    memcpy(Response->Name, Packet->Name, sizeof(Response->Name));
    Response->GuildID = (Int32)CreatedGuildID;
    Response->Alz = Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ];
    SocketSend(Socket, Connection, Response);

    // Broadcast updated nameplate (S2C 323) to nearby players and sender
    ServerBroadcastGuildUpdate323(Server, Character);
}

CLIENT_PROCEDURE_BINDING(GUILD_INITIALIZE) {
    if (!(Client->Flags & CLIENT_FLAGS_VERIFIED) || Client->Account.AccountID < 1) {
        return SocketDisconnect(Socket, Connection);
    }

    S2C_DATA_GUILD_INITIALIZE* Response = PacketInit(S2C_DATA_GUILD_INITIALIZE);
    Response->Command = S2C_GUILD_INITIALIZE;
    Response->Result = 0;
    SocketSend(Socket, Connection, Response);
}
