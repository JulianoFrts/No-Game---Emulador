#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "IPCProcs.h"
#include "Notification.h"
#include "Server.h"

CLIENT_PROCEDURE_BINDING(GET_SERVER_TIME) {
	// Only the server time: on a channel switch EP35 asks for it before the session is transferred
	if (!(Client->Flags & CLIENT_FLAGS_CONNECTED)) goto error;
	
	S2C_DATA_GET_SERVER_TIME* Response = PacketInit(S2C_DATA_GET_SERVER_TIME);
	Response->Command = S2C_GET_SERVER_TIME;
	Response->Timestamp = Server->Timestamp;
	// Official EP42 sends 180 (0xB4) for the Brazilian server: minutes west of UTC (UTC-03:00)
	Response->Timezone = 180;
	return SocketSend(Socket, Connection, Response);

error:
	return SocketDisconnect(Socket, Connection);
}
