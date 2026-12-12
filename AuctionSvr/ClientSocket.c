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
    LogMessageFormat(LOG_LEVEL_CONNECTION, "Auction connection %d closed", Connection->ID);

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
        LogMessageFormat(
            LOG_LEVEL_ERROR,
            "Unhandled auction request: command=%u length=%u character=%d connection=%d flags=%u",
            (UInt32)Header->Command,
            (UInt32)Header->Signature.Length,
            Client->CharacterID, Connection->ID, Client->Flags
        );
        if (Client->Flags & CLIENT_FLAGS_AUTHENTICATED) {
            LogPacketSample("auction", Header->Command, Connection->ID,
                (const UInt8*)Packet, Header->Signature.Length, sizeof(*Header));
        }
        return;
    }
    }
}
