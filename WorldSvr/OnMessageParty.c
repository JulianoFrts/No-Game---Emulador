#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "Notification.h"
#include "Server.h"
#include "GMCommands.h"

#define MESSAGE_PARTY_MAX_MESSAGE_LENGTH 1000

CLIENT_PROCEDURE_BINDING(MESSAGE_PARTY) {
    if (!Character) goto error;
    if (Packet->Signature.Length < sizeof(*Packet) ||
        Packet->Signature.Length != sizeof(*Packet) + Packet->PayloadLength) goto error;
    if (Packet->PayloadLength < sizeof(UInt16)) goto error;

    UInt16 MessageLength = 0;
    memcpy(&MessageLength, &Packet->Payload[0], sizeof(UInt16));
    if (MessageLength >= MESSAGE_PARTY_MAX_MESSAGE_LENGTH ||
        sizeof(UInt16) + MessageLength > Packet->PayloadLength) goto error;

    if (Client->PartyID == 0 || GMChatIsMuted(Client)) return;

    S2C_DATA_MESSAGE_PARTY* Notification = PacketInit(S2C_DATA_MESSAGE_PARTY);
    Notification->Command = S2C_MESSAGE_PARTY;
    Notification->CharacterIndex = Client->CharacterIndex;
    Notification->PayloadLength = Packet->PayloadLength;
    PacketAppendMemoryCopy(&Packet->Payload[0], Packet->PayloadLength);

    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
        SocketConnectionRef Conn = (SocketConnectionRef)ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
        ClientContextRef TargetClient = Conn ? (ClientContextRef)Conn->Userdata : NULL;
        if (!TargetClient || (Conn->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED) || !TargetClient->CharacterEntity.Serial) continue;
        if (TargetClient->PartyID == Client->PartyID) {
            SocketSend(Server->ClientSocket, TargetClient->Connection, Notification);
        }
    }

    return;

error:
    return SocketDisconnect(Socket, Connection);
}
