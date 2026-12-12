#include "ClientCommands.h"
#include "ClientSocket.h"
#include "ClientProcedures.h"
#include "IPCProtocol.h"
#include "Server.h"
#include "Notification.h"
#include "Collection.h"
#include <stdio.h>
#include <unistd.h>

Void ClientSocketOnConnect(
    SocketRef Socket,
    SocketConnectionRef Connection
) {
    ServerContextRef Server = (ServerContextRef)Socket->Userdata;
    ClientContextRef Client = (ClientContextRef)malloc(sizeof(struct _ClientContext));
    if (!Client) FatalError("Memory allocation failed!");

    memset(Client, 0, sizeof(struct _ClientContext));
    Client->Connection = Connection;
    Connection->Binding = &Client->Connection;
    Client->Account.AccountID = -1;

    Connection->Userdata = Client;
    LogMessageFormat(LOG_LEVEL_CONNECTION, "World %u accepted client connection %d", (UInt32)Server->Config->WorldSvr.WorldID, Connection->ID);
}

Void ClientSocketOnDisconnect(
    SocketRef Socket,
    SocketConnectionRef Connection
) {
    ServerContextRef Server = (ServerContextRef)Socket->Userdata;
    ClientContextRef Client = (ClientContextRef)Connection->Userdata;
    assert(Client);

    ServerPartyMemberOffline(Server, Client);

    if ((Client->Flags & CLIENT_FLAGS_VERIFIED) && Client->Account.AccountID > 0 && Client->SessionKey[0] &&
        !Client->SessionHandoffPending && !Client->ChannelTransferNotified && Server->MasterSocket) {
        IPC_DATA_WORLD_NFYLOGOUT* Notification = PacketInit(IPC_DATA_WORLD_NFYLOGOUT);
        Notification->Command = IPC_WORLD_NFYLOGOUT;
        Notification->AccountID = Client->Account.AccountID;
        memcpy(Notification->SessionKey, Client->SessionKey, sizeof(Notification->SessionKey));
        SocketSendAll(Server->MasterSocket, Notification);
    }

    if (Client->CharacterEntity.Serial > 0) {
        RTCharacterRef Character = RTRuntimeGetCharacter(Server->Runtime, Client->CharacterEntity);
        RTWorldRef World = RTRuntimeGetWorldByCharacter(Server->Runtime, Character);

        // TODO: Delete character dungeon instance and respawn to global world

        ServerSaveCharacterOnExit(Server, Client);

        RTWorldDespawnCharacter(
            Server->Runtime,
            World,
            Client->CharacterEntity
        );

        // TODO: Delete Entity from Runtime!
    }

    CollectionUnload(Client);
    free(Client);

    Connection->Userdata = NULL;

    LogMessage(LOG_LEVEL_INFO, "Client disconnected...");
}

Void ClientSocketOnSend(
    SocketRef Socket,
    SocketConnectionRef Connection,
    PacketRef Packet
) {
    ServerContextRef Server = (ServerContextRef)Socket->Userdata;
    ClientContextRef Client = (ClientContextRef)Connection->Userdata;

    struct { S2C_DATA_SIGNATURE; } *Header = (void*)Packet;

    switch (Header->Command) {
#define S2C_COMMAND(__NAME__, __VALUE__)                         \
    case S2C_ ## __NAME__: {                                     \
        LogMessageFormat(LOG_LEVEL_INFO, "SEND: %s", #__NAME__); \
        return;                                                  \
    }
#include "ClientCommands.h"

    default:
        return;
    }
}

Void ClientSocketOnReceived(
    SocketRef Socket,
    SocketConnectionRef Connection,
    PacketRef Packet
) {
    ServerContextRef Server = (ServerContextRef)Socket->Userdata;
    ClientContextRef Client = (ClientContextRef)Connection->Userdata;
    RTRuntimeRef Runtime = Server->Runtime;
    RTCharacterRef Character = NULL;

    if (Client->CharacterEntity.Serial > 0) {
        Character = RTRuntimeGetCharacter(Runtime, Client->CharacterEntity);
    }
    
    struct { C2S_DATA_SIGNATURE; } *Header = (void*)Packet;

    /* Diagnostico: com o arquivo /tmp/cabal-trace-c2s no container, registra todo pedido recebido (fora movimento) com os
       primeiros bytes. Confere o arquivo a cada 2 s. */
    static Int32 TraceC2S = 0;
    static Timestamp TraceCheckedAt = 0;
    Timestamp TraceNow = GetMonotonicMilliseconds();
    if (TraceNow - TraceCheckedAt > 2000) { TraceCheckedAt = TraceNow; TraceC2S = access("/tmp/cabal-trace-c2s", F_OK) == 0; }
    if (TraceC2S && Header->Command != 190 && Header->Command != 191 && Header->Command != 192 && Header->Command != 193 &&
        Header->Command != 194 && Header->Command != 195 && Header->Command != 196 && Header->Command != 197 && Header->Command != 210) {
        Char Hex[97] = { 0 };
        UInt32 Count = MIN((UInt32)Header->Signature.Length, 48u);
        for (UInt32 Index = 0; Index < Count; Index++) snprintf(Hex + Index * 2, 3, "%02x", ((UInt8*)Packet)[Index]);
        LogMessageFormat(LOG_LEVEL_ERROR, "C2S trace: command=%u length=%u %s", (UInt32)Header->Command, (UInt32)Header->Signature.Length, Hex);
    }

    if (Client->PremiumUsePending || Client->BlessingBeadUsePending) return;

    // The character is detached while its final save or channel transition countdown is pending.
    // Do not dispatch queued gameplay requests with a NULL Character during this transition.
    if ((Client->ReturnToSelectionPending || Client->ChannelTransferNotified ||
         Client->ReturnToSelectionCommand == S2C_CHANGE_CHANNEL ||
         Client->ReturnToSelectionCommand == S2C_NFY_CHANGE_CHANNEL_FORCE) &&
        !Character && Header->Command != C2S_LEAVE_WORLD &&
        Header->Command != C2S_RETURN_TO_CHARACTER_SELECTION) return;

    switch (Header->Command) {
#define C2S_COMMAND(__NAME__, __VALUE__)                         \
    case C2S_ ## __NAME__: {                                     \
        LogMessageFormat(LOG_LEVEL_INFO, "RECV: %s", #__NAME__); \
        PROC_ ## __NAME__(                                       \
            Server,                                              \
            Socket,                                              \
            Client,                                              \
            Connection,                                          \
            Runtime,                                             \
            Character,                                           \
            (C2S_DATA_ ## __NAME__ *)Packet                      \
        );                                                       \
        return;                                                  \
    }
#include "ClientCommands.h"

    default: {
        LogMessageFormat(
            LOG_LEVEL_ERROR,
            "Unhandled world request: command=%u length=%u account=%d character=%d connection=%d world=%u version=%d flags=%u",
            (UInt32)Header->Command,
            (UInt32)Header->Signature.Length,
            Client->Account.AccountID, Client->CharacterDatabaseID, Connection->ID,
            (UInt32)Server->Config->WorldSvr.WorldID, Client->ClientVersion, (UInt32)Client->Flags
        );

        if (Client->Flags & CLIENT_FLAGS_VERIFIED) {
            LogPacketSample("world", Header->Command, Connection->ID,
                (const UInt8*)Packet, Header->Signature.Length, sizeof(*Header));
        }

        return;
    }
    }
}
