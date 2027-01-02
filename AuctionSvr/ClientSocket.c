#include "ClientSocket.h"
#include "ClientProcedures.h"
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
    LogMessageFormat(LOG_LEVEL_CONNECTION, "Auction connection %d from %s", Connection->ID, Connection->AddressIP);
}

Void ClientSocketOnDisconnect(
    SocketRef Socket,
    SocketConnectionRef Connection
) {
    ClientContextRef Client = (ClientContextRef)Connection->Userdata;
    LogMessageFormat(LOG_LEVEL_CONNECTION,
        "Auction connection %d closed: reason=%s(%d) error=%d detail=\"%s\" flags=0x%X write_buffer=%d",
        Connection->ID, SocketDisconnectReasonName(Connection->DisconnectReason), Connection->DisconnectReason,
        Connection->DisconnectError, Connection->DisconnectDetail, (UInt32)Connection->Flags, Connection->WriteBufferOffset);

    free(Client);
    Connection->Userdata = NULL;
}

Void ClientSocketOnSend(
    SocketRef Socket,
    SocketConnectionRef Connection,
    PacketRef Packet
) {
    struct { S2C_DATA_SIGNATURE; } *Header = (void*)Packet;

    switch (Header->Command) {
#define S2C_COMMAND(__NAME__, __VALUE__)                         \
    case S2C_ ## __NAME__: {                                     \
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

    switch (Header->Command) {
#define C2S_COMMAND(__NAME__, __VALUE__)                                          \
    case C2S_ ## __NAME__: {                                                      \
        LogMessageFormat(LOG_LEVEL_INFO, "RECV: %s", #__NAME__);                  \
        if (Header->Signature.Length < sizeof(C2S_DATA_ ## __NAME__)) {           \
            LogMessageFormat(LOG_LEVEL_ERROR, "Auction request %s too short: %u", \
                #__NAME__, (UInt32)Header->Signature.Length);                     \
            return SocketDisconnect(Socket, Connection);                          \
        }                                                                         \
        PROC_ ## __NAME__(Server, Socket, Client, Connection,                     \
            (C2S_DATA_ ## __NAME__ *)Packet);                                     \
        return;                                                                   \
    }
#include "ClientCommands.h"

    default: {
        /* Cliente ja autenticado: comando sem handler e apenas registrado e ignorado, nunca
           derruba o jogador. Bloqueio + desconexao fica so para conexoes nao autenticadas. */
        if (Client && (Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) {
            LogMessageFormat(
                LOG_LEVEL_WARNING,
                "Ignored unimplemented auction request: command=%u length=%u character=%d connection=%d",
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
            "Invalid auction packet blocked: connection=%d ip=%s character=%d flags=%u command=%u length=%u hex=%s",
            Connection->ID, Connection->AddressIP, Client->CharacterID, Client->Flags,
            (UInt32)Header->Command, Length, Hex
        );
        if (Client->Flags & CLIENT_FLAGS_AUTHENTICATED) {
            LogPacketSample("auction", Header->Command, Connection->ID,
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
