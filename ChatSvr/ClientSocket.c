#include "ClientSocket.h"
#include "ClientProcs.h"
#include "Server.h"

Void ClientSocketOnConnect(
    SocketRef Socket,
    SocketConnectionRef Connection
) {
    ClientContextRef Client = (ClientContextRef)malloc(sizeof(struct _ClientContext));
    if (!Client) FatalError("Memory allocation failed!");

    memset(Client, 0, sizeof(struct _ClientContext));
    Client->Connection = Connection;
    Connection->Binding = &Client->Connection;
    Connection->Userdata = Client;
    LogMessageFormat(LOG_LEVEL_CONNECTION, "Messenger connection %d from %s", Connection->ID, Connection->AddressIP);
}

Void ClientSocketOnDisconnect(
    SocketRef Socket,
    SocketConnectionRef Connection
) {
    ServerContextRef Server = Socket ? (ServerContextRef)Socket->Userdata : NULL;
    ClientContextRef Client = (ClientContextRef)Connection->Userdata;
    LogMessageFormat(LOG_LEVEL_CONNECTION, "Messenger connection %d closed", Connection->ID);

    if (Server && Client && (Client->Flags & CLIENT_FLAGS_AUTHENTICATED) && Client->GuildID > 0) {
        Bool StillConnected = false;
        for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
            SocketConnectionRef Other = (SocketConnectionRef)ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
            if (!Other || Other == Connection || (Other->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED)) continue;
            ClientContextRef OtherClient = (ClientContextRef)Other->Userdata;
            if (OtherClient && (OtherClient->Flags & CLIENT_FLAGS_AUTHENTICATED) && OtherClient->CharacterID == Client->CharacterID) {
                StillConnected = true;
                break;
            }
        }
        if (!StillConnected) {
            GuildBroadcastMemberPresence(Server, Client, 0);
        }
    }

    free(Client);
    Connection->Userdata = NULL;
}

Void ClientSocketOnSend(
    SocketRef Socket,
    SocketConnectionRef Connection,
    PacketRef Packet
) {
    struct { S2C_DATA_SIGNATURE; } *Header = (void*)Packet;
    if (ServerOptionsGet()->ChatPacketTrace) {
        ClientContextRef Client = (ClientContextRef)Connection->Userdata;
        LogPacketTrace("chat", "s2c", Header->Command, Connection->ID, Client ? Client->CharacterID : 0,
            (const UInt8*)Packet, Packet->Length);
    }

    switch (Header->Command) {
#define S2C_COMMAND(__NAME__, __VALUE__)                         \
    case __NAME__: {                                             \
        LogMessageFormat(LOG_LEVEL_INFO, "SEND: %s", #__NAME__); \
        return;                                                  \
    }
#include "ClientCommands.h"

    default: {
        LogMessageFormat(LOG_LEVEL_ERROR, "SEND UNKNOWN: %d", Header->Command);
        return;
    }
    }
}

Void ClientSocketOnReceived(
    SocketRef Socket,
    SocketConnectionRef Connection,
    PacketRef Packet
) {
    ServerContextRef Server = (ServerContextRef)Socket->Userdata;
    ClientContextRef Client = (ClientContextRef)Connection->Userdata;

    struct { C2S_DATA_SIGNATURE; } *Header = (void*)Packet;
    if (ServerOptionsGet()->ChatPacketTrace) {
        LogPacketTrace("chat", "c2s", Header->Command, Connection->ID, Client ? Client->CharacterID : 0,
            (const UInt8*)Packet, Packet->Length);
    }

    switch (Header->Command) {
#define CLIENT_PROCEDURE(__NAME__, __COMMAND__, __PROTOCOL__)                 \
    case __COMMAND__: {                                                       \
        LogMessageFormat(LOG_LEVEL_INFO, "RECV: %s", #__COMMAND__);           \
        __NAME__(Server, Socket, Client, Connection, (__PROTOCOL__ *)Packet); \
        return;                                                               \
    }
#include "ClientProcDefinition.h"

    default: {
        // The messenger protocol is being mapped: every request is reported with its size
        LogMessageFormat(
            LOG_LEVEL_ERROR,
            "Unhandled messenger request: command=%u length=%u character=%d connection=%d flags=%u",
            (UInt32)Header->Command,
            (UInt32)Header->Signature.Length,
            Client->CharacterID, Connection->ID, Client->Flags
        );
        if (Client->Flags & CLIENT_FLAGS_AUTHENTICATED) {
            LogPacketSample("chat", Header->Command, Connection->ID,
                (const UInt8*)Packet, Header->Signature.Length, sizeof(*Header));
        }
        return;
    }
    }
}
