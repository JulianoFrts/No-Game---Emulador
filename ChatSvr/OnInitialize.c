#include "ClientProtocol.h"
#include "ClientProcs.h"
#include "Server.h"

CLIENT_PROCEDURE_BINDING(OnInitialize, C2S_INITIALIZE, C2S_DATA_INITIALIZE) {
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection);

    S2C_DATA_INITIALIZE* Response = PacketInit(S2C_DATA_INITIALIZE);
    Response->Command = S2C_INITIALIZE;
    Response->Result = 0;
    SocketSend(Socket, Connection, Response);
}
