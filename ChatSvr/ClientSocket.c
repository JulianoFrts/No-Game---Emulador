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
    LogMessageFormat(LOG_LEVEL_CONNECTION,
        "Messenger connection %d closed: reason=%s(%d) error=%d detail=\"%s\" flags=0x%X write_buffer=%d",
        Connection->ID, SocketDisconnectReasonName(Connection->DisconnectReason), Connection->DisconnectReason,
        Connection->DisconnectError, Connection->DisconnectDetail, (UInt32)Connection->Flags, Connection->WriteBufferOffset);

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
        /* Cliente ja autenticado: comando sem handler e apenas registrado e ignorado, nunca
           derruba o jogador. Bloqueio + desconexao fica so para conexoes nao autenticadas. */
        if (Client && (Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) {
            LogMessageFormat(
                LOG_LEVEL_WARNING,
                "Ignored unimplemented messenger request: command=%u length=%u character=%d connection=%d",
                (UInt32)Header->Command, (UInt32)Header->Signature.Length,
                Client ? Client->CharacterID : 0, Connection->ID
            );
            return;
        }

        /* Comando fora do protocolo do cliente: registra os dados e fecha a conexao. */
        UInt32 Length = (UInt32)Header->Signature.Length;
        UInt32 SampleCount = MIN(Length, 24u);
        Char Hex[24 * 2 + 1];
        for (UInt32 Byte = 0; Byte < SampleCount; Byte++) {
            snprintf(Hex + Byte * 2, 3, "%02x", ((const UInt8*)Packet)[Byte]);
        }
        Hex[SampleCount * 2] = 0;

        LogMessageFormat(
            LOG_LEVEL_ERROR,
            "Invalid messenger packet blocked: connection=%d ip=%s character=%d flags=%u command=%u length=%u hex=%s",
            Connection->ID, Connection->AddressIP, Client->CharacterID, Client->Flags,
            (UInt32)Header->Command, Length, Hex
        );
        if (Client->Flags & CLIENT_FLAGS_AUTHENTICATED) {
            LogPacketSample("chat", Header->Command, Connection->ID,
                (const UInt8*)Packet, Header->Signature.Length, sizeof(*Header));
        }

        Char Detail[SOCKET_DISCONNECT_DETAIL_LENGTH];
        snprintf(Detail, sizeof(Detail), "command=%u length=%u hex=%s",
            (UInt32)Header->Command, Length, Hex);
        SocketDisconnectWithReason(Socket, Connection,
            SOCKET_DISCONNECT_REASON_UNKNOWN_COMMAND, 0, Detail);
        return;
    }
    }
}
