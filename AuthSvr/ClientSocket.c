#include "ClientSocket.h"
#include "ClientProcs.h"
#include "AuthDB.h"
#include "Server.h"
#include <CoreLib/ServerOptions.h>

Void ClientSocketOnConnect(
    SocketRef Socket,
    SocketConnectionRef Connection
) {
    ServerContextRef Server = (ServerContextRef)Socket->Userdata;
    ClientContextRef Client = (ClientContextRef)malloc(sizeof(struct _ClientContext));
    if (!Client) FatalError("Memory allocation failed!");

    memset(Client, 0, sizeof(*Client));
    Client->Connection = Connection;
    Connection->Binding = &Client->Connection;
    Client->AccountID = -1;
    Client->Flags = 0;
    Client->DisconnectTimestamp = 0;
    Client->RSA = NULL;

    Connection->Userdata = Client;
}

Void ClientSocketOnDisconnect(
    SocketRef Socket,
    SocketConnectionRef Connection
) {
    ServerContextRef Server = (ServerContextRef)Socket->Userdata;
    ClientContextRef Client = (ClientContextRef)Connection->Userdata;

    LogMessageFormat(LOG_LEVEL_CONNECTION,
        "Auth connection %d closed: reason=%s(%d) error=%d detail=\"%s\" account=%d flags=0x%X",
        Connection->ID, SocketDisconnectReasonName(Connection->DisconnectReason), Connection->DisconnectReason,
        Connection->DisconnectError, Connection->DisconnectDetail, Client ? Client->AccountID : -1,
        Client ? (UInt32)Client->Flags : 0u);

    if (Client->SessionClaimPendingWorldVerification && Client->AccountID > 0 && Client->SessionKey[0]) {
        AuthDBReleaseSession(Server->Database, Client->AccountID, Client->SessionKey);
        Client->SessionClaimPendingWorldVerification = false;
    }

    if (Client->RSA) {
        RSA_free(Client->RSA);
    }

    free(Client);
    Connection->Userdata = NULL;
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
    case __NAME__: {                                             \
        LogMessageFormat(LOG_LEVEL_INFO, "SEND: %s", #__NAME__); \
        return;                                                  \
    }
#include "ClientCommands.h"

    default: {                                             \
        LogMessageFormat(LOG_LEVEL_ERROR, "SEND UNKNOWN: %d", Header->Command); \
        return;                                                  \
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
    if (ServerOptionsGet()->AuthPacketTrace) {
        LogMessageFormat(LOG_LEVEL_CONNECTION, "Auth packet trace: connection=%d command=%u length=%u",
            Connection->ID, Header->Command, Packet->Length);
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
           derruba o jogador. O bloqueio + desconexao abaixo fica so para conexoes nao
           autenticadas (anti-scanner / pacote forjado, ex. 31906 de account=-1). */
        if (Client && (Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) {
            LogMessageFormat(
                LOG_LEVEL_WARNING,
                "Ignored unimplemented auth request: command=%u length=%u account=%d connection=%d",
                (UInt32)Header->Command, (UInt32)Header->Signature.Length,
                Client ? Client->AccountID : -1, Connection->ID
            );
            return;
        }

        /* Qualquer comando fora do protocolo do cliente e tratado como pacote invalido/forjado:
           registra os dados para diagnostico e fecha a conexao imediatamente. */
        UInt32 Length = (UInt32)Header->Signature.Length;
        UInt32 SampleCount = MIN(Length, 24u);
        Char Hex[24 * 2 + 1];
        for (UInt32 Index = 0; Index < SampleCount; Index++) {
            snprintf(Hex + Index * 2, 3, "%02x", ((const UInt8*)Packet)[Index]);
        }
        Hex[SampleCount * 2] = 0;

        Char Detail[SOCKET_DISCONNECT_DETAIL_LENGTH];
        snprintf(Detail, sizeof(Detail), "command=%u length=%u hex=%s",
            (UInt32)Header->Command, Length, Hex);

        LogMessageFormat(
            LOG_LEVEL_ERROR,
            "Invalid auth packet blocked: connection=%d ip=%s account=%d command=%u length=%u hex=%s",
            Connection->ID, Connection->AddressIP, Client ? Client->AccountID : -1,
            (UInt32)Header->Command, Length, Hex
        );
        SocketDisconnectWithReason(Socket, Connection,
            SOCKET_DISCONNECT_REASON_UNKNOWN_COMMAND, 0, Detail);
        return;
    }
    }
}
