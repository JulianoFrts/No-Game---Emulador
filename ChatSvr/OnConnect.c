#include "ClientProtocol.h"
#include "ClientProcs.h"
#include "Server.h"

CLIENT_PROCEDURE_BINDING(OnConnect, C2S_CONNECT, C2S_DATA_CONNECT) {
    S2C_DATA_CONNECT* Response = PacketInit(S2C_DATA_CONNECT);
    Response->Command = S2C_CONNECT;
    Response->XorKey = (UInt32)rand();
    Response->AuthKey = (UInt32)rand();
    Response->ConnectionID = (UInt16)Connection->ID;
    Response->XorKeyIndex = (UInt16)rand() % KEYCHAIN_XORKEY_COUNT;
    Response->Unknown2 = 1;

    Client->AuthKey = Response->AuthKey;
    Client->ServerID = Packet->ServerID ? Packet->ServerID : 1;
    Client->ChannelID = Packet->ChannelID ? Packet->ChannelID : 1;
    Client->WorldID = 1;
    Client->Flags |= CLIENT_FLAGS_CONNECTED;

    SocketConnectionKeychainSeed(Socket, Connection, Response->XorKey, Response->XorKeyIndex);
    SocketSend(Socket, Connection, Response);
}
