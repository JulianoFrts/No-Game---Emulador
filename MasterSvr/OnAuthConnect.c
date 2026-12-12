#include "Server.h"
#include "IPCProcs.h"
#include "Notification.h"

IPC_PROCEDURE_BINDING(OnAuthConnect, IPC_AUTH_ACKCONNECT, IPC_DATA_AUTH_ACKCONNECT) {
	if (!Packet->Success) return;
	Server->Flags |= SERVER_FLAGS_AUTH_CONNECTED;
	BroadcastAuthSessionReset(Server);
	Server->WorldListUpdateTimestamp = Server->Timestamp;
}
