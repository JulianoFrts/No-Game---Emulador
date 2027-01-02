#include "ClientProtocol.h"
#include "ClientProcs.h"
#include "Server.h"
#include <CoreLib/ServerOptions.h>

CLIENT_PROCEDURE_BINDING(OnConnect, C2S_CONNECT, C2S_DATA_CONNECT) {
    S2C_DATA_CONNECT* Response = PacketInit(S2C_DATA_CONNECT);
    Response->Command = S2C_CONNECT;
    Response->XorKey = (UInt32)rand();
    Response->AuthKey = (UInt32)rand();
    Response->ConnectionID = (UInt16)Connection->ID;
    Response->XorKeyIndex = (UInt16)rand() % KEYCHAIN_XORKEY_COUNT;
    if (ServerOptionsGet()->AuthPacketTrace) {
        LogMessageFormat(LOG_LEVEL_CONNECTION, "Auth CONNECT accepted: connection=%d seed_index=%u",
            Connection->ID, Response->XorKeyIndex);
    }
    Response->Unknown1 = 2;
    Response->Unknown2 = 4;
    Client->Flags |= CLIENT_FLAGS_CONNECTED;
    SocketConnectionKeychainSeed(Socket, Connection, Response->XorKey, Response->XorKeyIndex);
    SocketSend(Socket, Connection, Response);
}